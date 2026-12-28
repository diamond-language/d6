#!/usr/bin/env bash
# Runs assets/host.sh against a fake root (DEPLOY_ROOT) with systemctl, nginx, certbot,
# curl, sqlite3 and the rest replaced by stubs that record what they were asked to do.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
host_script=$here/../assets/host.sh
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export DEPLOY_ROOT=$work/root STUB=$work/stub DEPLOY_HEALTH_TRIES=2
mkdir -p "$DEPLOY_ROOT"/{etc/systemd/system,etc/nginx/conf.d,etc/logrotate.d,var/www/letsencrypt} "$STUB" "$work/bin"
passed=0

fail() { echo "FAIL: $*" >&2; exit 1; }
pass() { passed=$((passed + 1)); echo "ok   $*"; }

stub() { # name body
    printf '#!/usr/bin/env bash\n%s\n' "$2" > "$work/bin/$1"
    chmod +x "$work/bin/$1"
}
stub systemctl '
echo "systemctl $*" >> "$STUB/log"
case "$1" in
    is-active) [[ -f "$STUB/active" ]] ;;
    restart) touch "$STUB/active" ;;
    disable) rm -f "$STUB/active" ;;
    show) echo 0 ;;
esac'
stub nginx '
echo "nginx $*" >> "$STUB/log"
if [[ "$1" == -T ]]; then echo "# configuration file $DEPLOY_ROOT/etc/nginx/conf.d/other.conf:"; exit 0; fi
[[ ! -f "$STUB/nginx-refuses" ]]'
stub certbot '
echo "certbot $*" >> "$STUB/log"
while [[ $# -gt 0 ]]; do
    if [[ "$1" == -d ]]; then mkdir -p "$DEPLOY_ROOT/etc/letsencrypt/live/$2"; touch "$DEPLOY_ROOT/etc/letsencrypt/live/$2/fullchain.pem"; fi
    shift
done'
# Health checks fail while $STUB/unhealthy exists; an ACME probe reads the webroot.
stub curl '
url=${!#}
case "$url" in
    http://127.0.0.1:*) [[ ! -f "$STUB/unhealthy" ]] ;;
    http://*/.well-known/acme-challenge/*) cat "$DEPLOY_ROOT/var/www/letsencrypt/.well-known/acme-challenge/${url##*/}" ;;
    *) exit 7 ;;
esac'
stub sqlite3 '
if [[ "$2" == .backup* ]]; then target=$(printf "%s" "${2#.backup }" | tr -d "\047"); cp "$1" "$target"; else echo ok; fi'
stub ss 'true'
stub systemd-run 'printf "%s\n" "$@" > "$STUB/run"'
stub journalctl 'echo "journal for $*"'
stub ps 'echo 51200'
stub openssl '
if [[ "$*" == *subjectAltName* ]]; then echo "X509v3 Subject Alternative Name:"; echo "    DNS:shop.example.com$(cat "$STUB/san" 2>/dev/null)"
else echo "notAfter=Mar  1 00:00:00 2027 GMT"; fi'
export PATH="$work/bin:$PATH"

# A release as deploy build lays it out, for revision $1.
make_release() {
    local dir=$work/releases/$1
    mkdir -p "$dir/deploy" "$dir/runtime/bin" "$dir/app"
    printf '#!/usr/bin/env bash\necho "d6 test"\n' > "$dir/runtime/bin/d6"
    chmod +x "$dir/runtime/bin/d6"
    echo "app $1" > "$dir/app/main.d6"
    cat > "$dir/deploy/settings.sh" <<SETTINGS
NAME='shop'
DOMAIN='shop.example.com'
PORT=18300
LOG_LINK='/opt/shop/current/app/log'
HEALTH='/health'
ACME_WEBROOT='/var/www/letsencrypt'
CREDENTIAL_FILES=('/etc/shop/api-key')
SQLITE_FILES=('/var/lib/shop/shop.sqlite3')
BACKUP_DIRECTORIES=('/var/lib/shop/uploads')
BACKUP_KEEP=2
BACKUP_DAILY=1
SETTINGS
    printf '[Service]\nExecStart=/opt/shop/current/runtime/bin/d6 main.d6 # %s\n' "$1" > "$dir/deploy/shop.service"
    printf '[Timer]\nOnCalendar=daily\n' > "$dir/deploy/shop-backup.timer"
    printf 'server {\n    listen 80;\n    server_name shop.example.com;\n}\n\nserver {\n    listen 443 ssl;\n    # %s\n}\n' "$1" > "$dir/deploy/nginx.conf"
    printf '/var/log/shop/*.log {\n    # %s\n}\n' "$1" > "$dir/deploy/logrotate.conf"
    cp "$host_script" "$dir/deploy/host.sh"
    printf '%s\n' "$1" > "$dir/REVISION"
    (cd "$dir" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
    # deploy ship uploads into /opt/NAME/.incoming.*, on the same filesystem as the releases.
    mkdir -p "$DEPLOY_ROOT/opt/shop"
    local stage
    stage=$(mktemp -d "$DEPLOY_ROOT/opt/shop/.incoming.XXXXXX")
    cp -a "$dir/." "$stage/"
    echo "$stage"
}
revision() { printf '%040d' "$1" | tr 0 "$2"; }
current() { basename "$(readlink "$DEPLOY_ROOT/opt/shop/current")" | cut -c1-12; }
previous() { basename "$(readlink "$DEPLOY_ROOT/opt/shop/previous")" | cut -c1-12; }
site() { cat "$DEPLOY_ROOT/etc/nginx/conf.d/shop.conf"; }
a=$(revision 0 a) b=$(revision 0 b) c=$(revision 0 c) d=$(revision 0 d)

# A missing secret stops the install before anything changes.
stage=$(make_release "$a")
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then fail "installed without its secret"; fi
grep -q "STOP: the service reads the secret /etc/shop/api-key" "$work/out" || { cat "$work/out"; fail "missing secret message"; }
[[ ! -e "$DEPLOY_ROOT/opt/shop/current" && -d "$stage" ]] || fail "a refused install changed something"
pass "a missing secret stops the install before any change"
mkdir -p "$DEPLOY_ROOT/etc/shop"
echo key > "$DEPLOY_ROOT/etc/shop/api-key"

# A secret others can read, or a settings file its group can write, stops it too.
chmod 644 "$DEPLOY_ROOT/etc/shop/api-key"
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then fail "installed with a world-readable secret"; fi
grep -q "STOP: the secret /etc/shop/api-key must be owned by root and unreadable by others" "$work/out" || { cat "$work/out"; fail "readable secret message"; }
chmod 600 "$DEPLOY_ROOT/etc/shop/api-key"
echo "A=1" > "$DEPLOY_ROOT/etc/shop/shop.env"
chmod 660 "$DEPLOY_ROOT/etc/shop/shop.env"
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then fail "installed with a group-writable settings file"; fi
grep -q "STOP: /etc/shop/shop.env holds the service's settings" "$work/out" || { cat "$work/out"; fail "writable settings message"; }
[[ ! -e "$DEPLOY_ROOT/opt/shop/current" && -d "$stage" ]] || fail "a refused install changed something"
chmod 640 "$DEPLOY_ROOT/etc/shop/shop.env"
pass "secrets others can read or write stop the install before any change"

# The first install: no backup (nothing runs yet), a certificate, then the site.
bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1 || { cat "$work/out"; fail "first install"; }
[[ "$(current)" == aaaaaaaaaaaa ]] || fail "current is $(current)"
[[ ! -e "$DEPLOY_ROOT/opt/shop/previous" ]] || fail "a first install has no previous release"
[[ ! -e "$stage" ]] || fail "the stage was left behind"
grep -q "certbot certonly --webroot -w $DEPLOY_ROOT/var/www/letsencrypt --cert-name shop.example.com -d shop.example.com" "$STUB/log" || fail "no certificate requested"
grep -q "# $a" "$DEPLOY_ROOT/etc/systemd/system/shop.service" || fail "unit not installed"
site | grep -q "# $a" || fail "site not installed"
[[ "$(readlink "$DEPLOY_ROOT/opt/shop/current/app/log")" == /var/log/shop ]] || fail "the log directory is not linked"
grep -q "# $a" "$DEPLOY_ROOT/etc/logrotate.d/shop" || fail "log rotation not installed"
grep -q "systemctl enable --now --quiet shop-backup.timer" "$STUB/log" || fail "backup timer not enabled"
! grep -q "== backup" "$work/out" || fail "backed up before a first install"
pass "a first install switches, gets a certificate and installs the site"

# An upgrade backs up first and keeps the old release as previous.
mkdir -p "$DEPLOY_ROOT/var/lib/shop"
echo "data" > "$DEPLOY_ROOT/var/lib/shop/shop.sqlite3"
mkdir -p "$DEPLOY_ROOT/var/lib/shop/uploads/a"
echo "picture" > "$DEPLOY_ROOT/var/lib/shop/uploads/a/1.png"
stage=$(make_release "$b")
: > "$STUB/log"
bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1 || { cat "$work/out"; fail "upgrade"; }
[[ "$(current)" == bbbbbbbbbbbb && "$(previous)" == aaaaaaaaaaaa ]] || fail "after upgrade: $(current) / $(previous)"
backup=$(find "$DEPLOY_ROOT/var/backups/shop" -name 'shop.sqlite3.gz' | head -1)
[[ -n "$backup" && "$(gzip -dc "$backup")" == data ]] || fail "no backup before the upgrade"
upload="$(dirname "$backup")/uploads/a/1.png"
[[ -f "$upload" && "$(cat "$upload")" == picture ]] || fail "the uploads directory was not backed up"
[[ "$(stat -c %h "$upload")" == 1 ]] || fail "the backup hard-links the live file"
! grep -q certbot "$STUB/log" || fail "asked for a certificate it has"
pass "an upgrade backs up the database and keeps the previous release"

# A release that never turns healthy is set aside, and the previous one serves again.
stage=$(make_release "$c")
touch "$STUB/unhealthy"
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then fail "an unhealthy release was accepted"; fi
rm "$STUB/unhealthy"
[[ "$(current)" == bbbbbbbbbbbb && "$(previous)" == aaaaaaaaaaaa ]] || fail "after a failed health check: $(current) / $(previous)"
grep -q "# $b" "$DEPLOY_ROOT/etc/systemd/system/shop.service" || fail "the previous unit is not back"
site | grep -q "# $b" || fail "nginx changed for a failed release"
ls "$DEPLOY_ROOT/opt/shop/releases" | grep -q "^cccccccccccc-.*\.failed$" || fail "the failed release was not set aside"
grep -q "did not pass its health check" "$work/out" || fail "no health check message"
pass "a release that fails its health check is set aside and the previous one restored"

# nginx refusing the new site leaves the old site in place (the service already switched).
stage=$(make_release "$d")
touch "$STUB/nginx-refuses"
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then fail "a refused site was accepted"; fi
rm "$STUB/nginx-refuses"
site | grep -q "# $b" || fail "the refused site replaced the old one"
grep -q "nginx refused the new site" "$work/out" || fail "no nginx message"
pass "a site nginx refuses leaves the old one in place"

# Rollback swaps current and previous and reinstalls the older units and site.
[[ "$(current)" == dddddddddddd && "$(previous)" == bbbbbbbbbbbb ]] || fail "before rollback: $(current) / $(previous)"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" rollback > "$work/out" 2>&1 || { cat "$work/out"; fail "rollback"; }
[[ "$(current)" == bbbbbbbbbbbb && "$(previous)" == dddddddddddd ]] || fail "after rollback: $(current) / $(previous)"
grep -q "# $b" "$DEPLOY_ROOT/etc/systemd/system/shop.service" || fail "rollback left the newer unit"
site | grep -q "# $b" || fail "rollback left the newer site"
pass "rollback swaps current and previous with their units and site"

# Old releases are pruned down to current and previous; backups down to BACKUP_KEEP.
stage=$(make_release "$a")
bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1 || { cat "$work/out"; fail "reinstall"; }
releases=$(ls "$DEPLOY_ROOT/opt/shop/releases" | wc -l)
[[ "$releases" == 2 ]] || { ls "$DEPLOY_ROOT/opt/shop/releases"; fail "$releases releases kept"; }
# Copies made by hand before the app used the cut sit beside its backups; even one with
# the same timestamp form, older than every backup, must be left alone.
mkdir "$DEPLOY_ROOT/var/backups/shop/20200101T000000Z-pre-1.0" "$DEPLOY_ROOT/var/backups/shop/config-old"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" backup > /dev/null
backups=$(ls "$DEPLOY_ROOT/var/backups/shop" | grep -cE -e '-(before-[0-9a-f]{12}|manual|nightly)$')
[[ "$backups" == 2 ]] || fail "$backups backups kept"
[[ -d "$DEPLOY_ROOT/var/backups/shop/20200101T000000Z-pre-1.0" && -d "$DEPLOY_ROOT/var/backups/shop/config-old" ]] ||
    fail "pruning removed directories the cut didn't make"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" backup nightly > /dev/null
nightly=$(ls "$DEPLOY_ROOT/var/backups/shop" | grep -cE -e '-nightly$' || true)
[[ "$nightly" == 1 ]] || fail "no nightly backup"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" status > "$work/out"
grep -q "^current:  aaaaaaaaaaaa" "$work/out" && grep -q "^previous: bbbbbbbbbbbb" "$work/out" && grep -q "^certificate: Mar  1" "$work/out" || { cat "$work/out"; fail "status"; }
grep -qE -e '^backup:   [0-9]{8}T[0-9]{6}Z-nightly$' "$work/out" || { cat "$work/out"; fail "status names a directory the cut didn't make"; }
pass "pruning keeps two releases and BACKUP_KEEP of the cut's own backups, never other directories; status reports both releases"

# An app that ran under another layout has data but no release from the cut yet: its first
# install still backs up before switching.
rm -rf "$DEPLOY_ROOT/opt/shop"
stage=$(make_release "$a")
bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1 || { cat "$work/out"; fail "first install over existing data"; }
grep -q "== backup before switching" "$work/out" || { cat "$work/out"; fail "no backup on a first install over existing data"; }
made=$(sed -n 's|^ *backup: ||p' "$work/out" | head -1)
[[ -n "$made" && -f "$DEPLOY_ROOT$made/shop.sqlite3.gz" ]] || { cat "$work/out"; fail "the backup it reported is missing"; }
pass "a first install over existing data backs it up first"

# run passes the unit's settings to systemd-run, not its start or restart lines.
printf '[Unit]\nDescription=shop\n\n[Service]\nDynamicUser=yes\nUser=shop\n# note\nEnvironment="A=b c"\nLoadCredential=key:/etc/shop/api-key\nExecStart=/x\nRestart=on-failure\nRestartSec=5s\n\n[Install]\nWantedBy=multi-user.target\n' > "$DEPLOY_ROOT/opt/shop/current/deploy/shop.service"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" run OPERATOR=me credentials.d6 list "two words" > "$work/out" 2>&1 || { cat "$work/out"; fail "run"; }
expected=$(printf '%s\n' --quiet --wait --pipe --collect --service-type=exec -p DynamicUser=yes -p User=shop -p 'Environment="A=b c"' -p LoadCredential=key:/etc/shop/api-key -E OPERATOR=me -- /opt/shop/current/runtime/bin/d6 credentials.d6 list 'two words')
[[ "$(cat "$STUB/run")" == "$expected" ]] || { diff <(echo "$expected") "$STUB/run"; fail "run passed the wrong properties"; }
pass "run starts the release's d6 with the service's settings"

# A release without a runtime runs a program of its own, and only one inside the release.
current=$(readlink -f "$DEPLOY_ROOT/opt/shop/current")
mv "$current/runtime" "$work/runtime-aside"
mkdir -p "$current/bin" && printf '#!/bin/sh\n' > "$current/bin/tool" && chmod 755 "$current/bin/tool"
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" run OPERATOR=me bin/tool list > "$work/out" 2>&1 || { cat "$work/out"; fail "run without a runtime"; }
expected=$(printf '%s\n' --quiet --wait --pipe --collect --service-type=exec -p DynamicUser=yes -p User=shop -p 'Environment="A=b c"' -p LoadCredential=key:/etc/shop/api-key -E OPERATOR=me -- /opt/shop/current/bin/tool list)
[[ "$(cat "$STUB/run")" == "$expected" ]] || { diff <(echo "$expected") "$STUB/run"; fail "run started the wrong program"; }
for bad in ../etc/passwd /bin/sh bin/missing; do
    if bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" run "$bad" > "$work/out" 2>&1; then fail "run accepted $bad"; fi
done
mv "$work/runtime-aside" "$current/runtime"
pass "a release without d6 runs its own programs, and nothing outside the release"

# An alias the existing certificate does not cover stops the install before anything changes.
stage=$(make_release "$b")
echo "ALIASES=('shop.example.org')" >> "$stage/deploy/settings.sh"
(cd "$stage" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
live=$(readlink "$DEPLOY_ROOT/opt/shop/current")
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then cat "$work/out"; fail "installed with an uncovered alias"; fi
grep -q "does not cover: shop.example.org" "$work/out" || { cat "$work/out"; fail "no message for the uncovered alias"; }
[[ "$(readlink "$DEPLOY_ROOT/opt/shop/current")" == "$live" ]] || fail "current moved"
printf ', DNS:shop.example.org' > "$STUB/san"
bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1 || { cat "$work/out"; fail "an alias the certificate covers"; }
pass "an alias must be covered by the existing certificate"

# Names are compared whole: DNS:shop.example.com does not cover shop.example.co.
stage=$(make_release "$c")
echo "ALIASES=('shop.example.co')" >> "$stage/deploy/settings.sh"
(cd "$stage" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
if bash "$stage/deploy/host.sh" install "$stage" > "$work/out" 2>&1; then cat "$work/out"; fail "a name prefix counted as covered"; fi
grep -q "does not cover: shop.example.co;" "$work/out" || { cat "$work/out"; fail "no message for the prefix alias"; }
pass "certificate names are compared whole"


# report starts itself without root, with the service's settings and nothing else of its unit.
bash "$DEPLOY_ROOT/opt/shop/current/deploy/host.sh" report < /dev/null > "$work/out" 2>&1 || { cat "$work/out"; fail "report"; }
sent=$(cat "$STUB/run")
[[ "$sent" == *$'--\n/bin/bash\n/opt/shop/current/deploy/host.sh\npost' && "$sent" == *DynamicUser=yes* && "$sent" != *ExecStart* && "$sent" != *LoadCredential* ]] ||
    { echo "$sent"; fail "report passed the wrong properties"; }
# post sends standard input where the service sends its traces, with its headers decoded and not shown.
stub curl '
printf "%s\n" "$*" > "$STUB/curl"
for argument; do if [[ "$argument" == @/* ]]; then cat "${argument#@}" > "$STUB/headers"; fi; done
cat > "$STUB/body"
printf "%s" "$(cat "$STUB/code")"'
echo 202 > "$STUB/code"
post() { printf 'a trace' | env "$@" bash "$host_script" post > "$work/out" 2>&1; }
post OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com/ OTEL_EXPORTER_OTLP_HEADERS='api-key=a%20secret,x-team=dice' || { cat "$work/out"; fail "post"; }
[[ "$(cat "$STUB/headers")" == $'api-key: a secret\nx-team: dice' && "$(cat "$STUB/body")" == "a trace" ]] || fail "post sent the wrong headers or body"
grep -q "https://otlp.example.com/v1/traces$" "$STUB/curl" || fail "post used the wrong address"
! grep -q "secret" "$STUB/curl" "$work/out" || fail "post showed the key"
echo 403 > "$STUB/code"
if post OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com OTEL_EXPORTER_OTLP_HEADERS=api-key=secret; then fail "a refused report counted as sent"; fi
grep -q "answered HTTP 403" "$work/out" || { cat "$work/out"; fail "no message for a refused report"; }
rm "$STUB/curl"
post OTEL_EXPORTER_OTLP_ENDPOINT= && post OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com OTEL_TRACES_EXPORTER=none || fail "post without a service"
[[ ! -e "$STUB/curl" ]] || fail "sent a report nobody asked for"
pass "a deploy's trace goes where the service sends its own, and the key stays out of sight"
echo "$passed host checks passed"
