#!/usr/bin/env bash
# The deploy cut's host side. `deploy ship` uploads a release and runs this from it as root:
#
#   host.sh install STAGE     install the uploaded release in STAGE and switch to it
#   host.sh rollback          switch back to the release before the current one
#   host.sh backup [nightly]  back up the SQLite databases now (the timer passes nightly)
#   host.sh status            what runs, what it would roll back to, the newest backup
#   host.sh report            send the trace on standard input to the monitoring service
#
# Layout: releases in /opt/NAME/releases, /opt/NAME/current and /opt/NAME/previous link
# to two of them, state in /var/lib/NAME (systemd's StateDirectory), log files in
# /var/log/NAME (its LogsDirectory), which each release links to as log/, backups in
# /var/backups/NAME, secrets in /etc/NAME. install stops before changing anything when a
# check fails, backs up before switching, and puts the previous release back when the new
# one doesn't pass its health check; nginx changes only after the service is healthy, and
# only when `nginx -t` accepts the new site.
#
# DEPLOY_ROOT prefixes every path this script changes, for tests (with systemctl, nginx
# and the rest stubbed on PATH).
set -euo pipefail
R=${DEPLOY_ROOT:-}

say() { printf '== %s\n' "$*"; }
stop() { printf 'STOP: %s\n' "$*" >&2; exit 1; }
stamp() { date -u +%Y%m%dT%H%M%SZ; }

load_settings() { # release directory
    [[ -f "$1/deploy/settings.sh" ]] || stop "$1 is not a release made by the deploy cut"
    BACKUP_DIRECTORIES=()   # absent from settings written by deploy 0.1
    ALIASES=()              # absent before deploy 0.3
    LOG_LINK=""             # absent before deploy 0.5.2
    # shellcheck source=/dev/null
    . "$1/deploy/settings.sh"
    base=$R/opt/$NAME
    releases=$base/releases
    current=$base/current
    previous=$base/previous
    units=$R/etc/systemd/system
    site=$R/etc/nginx/conf.d/$NAME.conf
    backups=$R/var/backups/$NAME
    certificate=$R/etc/letsencrypt/live/$DOMAIN/fullchain.pem
}

# The site's names the existing certificate does not cover, one per line. Names are
# compared whole: app.example.co is not covered by DNS:app.example.com.
uncovered_names() {
    local names name
    names=$(openssl x509 -in "$certificate" -noout -ext subjectAltName 2>/dev/null |
        tr ',' '\n' | sed -n 's/^[[:space:]]*DNS://p' || true)
    for name in "$DOMAIN" "${ALIASES[@]}"; do
        grep -qxF -- "$name" <<< "$names" || echo "$name"
    done
}

# Whether a secret is safe to hand the service: owned by root (on a real host) and neither
# readable nor writable by others, nor writable by its group.
secret_guarded() { # path
    local mode owner
    mode=$(stat -c %a "$1")
    owner=$(stat -c %u "$1")
    (( (8#$mode & 8#027) == 0 )) && { [[ -n "$R" ]] || [[ "$owner" == 0 ]]; }
}

# Links the log directory beside the release's program to /var/log/NAME, so the log files
# outlive the release. A release that ships its own log directory keeps it.
link_logs() { # release
    [[ -n "$LOG_LINK" ]] || return 0
    local link=$1/${LOG_LINK#"/opt/$NAME/current/"}
    [[ -e "$link" || -L "$link" ]] || ln -s "/var/log/$NAME" "$link"
}

# Rotates the service's log files, on a host that has logrotate.
install_logrotate() { # release
    [[ -f "$1/deploy/logrotate.conf" ]] || return 0
    if [[ -d "$R/etc/logrotate.d" ]]; then
        install -m 0644 "$1/deploy/logrotate.conf" "$R/etc/logrotate.d/$NAME"
    else
        echo "logrotate is not installed: the files in /var/log/$NAME will only grow"
    fi
}

healthy() {
    local _
    for _ in $(seq 1 "${DEPLOY_HEALTH_TRIES:-60}"); do
        curl -fsS --max-time 2 -o /dev/null "http://127.0.0.1:$PORT$HEALTH" 2>/dev/null && return 0
        sleep 0.5
    done
    return 1
}

switch_link() { # link target
    ln -sfn "$2" "$1.next"
    mv -T "$1.next" "$1"
}

resident_memory() {
    local pid
    pid=$(systemctl show -p MainPID --value "$NAME" 2>/dev/null || echo 0)
    if [[ "$pid" =~ ^[1-9][0-9]*$ ]]; then
        ps -o rss= -p "$pid" | awk '{ print int($1 / 1024) " MB" }'
    else
        echo "unknown"
    fi
}

# The backups this script made, newest first. Anything else in the directory, such as
# copies made by hand before the app moved to the deploy cut, is never listed, counted or
# removed.
own_backups() {
    local entry
    [[ -d "$backups" ]] || return 0
    find "$backups" -mindepth 1 -maxdepth 1 -type d -printf '%f\n' | sort -r |
        while read -r entry; do
            if [[ "$entry" =~ ^[0-9]{8}T[0-9]{6}Z-(before-[0-9a-f]{12}|manual|nightly)$ ]]; then
                echo "$entry"
            fi
        done
}

# Whether any database or directory the backups cover exists yet.
has_data() {
    local path
    for path in "${SQLITE_FILES[@]}"; do [[ -f "$R$path" ]] && return 0; done
    for path in "${BACKUP_DIRECTORIES[@]}"; do [[ -d "$R$path" ]] && return 0; done
    return 1
}

backup_now() { # label
    (( ${#SQLITE_FILES[@]} + ${#BACKUP_DIRECTORIES[@]} > 0 )) || { echo "nothing to back up"; return 0; }
    local dir file copy check directory
    dir=$backups/$(stamp)-$1
    install -d -m 0700 "$backups" "$dir"
    # Full copies, never hard links, which would change with a file rewritten in place.
    # --reflink shares blocks on file systems that copy on write.
    for directory in "${BACKUP_DIRECTORIES[@]}"; do
        if [[ ! -d "$R$directory" ]]; then
            echo "skipped $directory: it doesn't exist yet"
            continue
        fi
        cp -a --reflink=auto -- "$R$directory" "$dir/$(basename "$directory")"
    done
    for file in "${SQLITE_FILES[@]}"; do
        if [[ ! -f "$R$file" ]]; then
            echo "skipped $file: it doesn't exist yet"
            continue
        fi
        copy=$dir/$(basename "$file")
        sqlite3 "$R$file" ".backup '$copy'"
        check=$(sqlite3 "$copy" 'PRAGMA integrity_check')
        [[ "$check" == ok ]] || stop "the backup of $file fails its integrity check: $check"
        gzip -9 "$copy"
    done
    echo "backup: ${dir#"$R"}"
    # Newest first; everything past BACKUP_KEEP goes, but never the backup just made, which
    # can sort below an older one taken in the same second.
    own_backups | tail -n +"$((BACKUP_KEEP + 1))" |
        while read -r old; do
            [[ "$old" == "$(basename "$dir")" ]] || rm -rf -- "${backups:?}/$old"
        done
}

# Installs the release's unit files, keeping copies of the ones they replace in $1.
install_units() { # save_dir release
    local unit name
    for unit in "$2"/deploy/*.service "$2"/deploy/*.timer; do
        [[ -f "$unit" ]] || continue
        name=$(basename "$unit")
        if [[ -f "$units/$name" ]]; then cp -p "$units/$name" "$1/$name"; else : > "$1/$name.absent"; fi
        install -m 0644 "$unit" "$units/$name"
    done
    systemctl daemon-reload
}

restore_units() { # save_dir
    local saved
    for saved in "$1"/*; do
        [[ -e "$saved" ]] || continue
        case "$saved" in
            *.absent) rm -f -- "$units/$(basename "$saved" .absent)" ;;
            *) cp -p "$saved" "$units/$(basename "$saved")" ;;
        esac
    done
    systemctl daemon-reload
}

# Installs an nginx site file, putting the old one back if nginx refuses the new one.
install_site() { # file
    local before=""
    if [[ -f "$site" ]]; then before=$(mktemp); cp -p "$site" "$before"; fi
    install -m 0644 "$1" "$site"
    if ! nginx -t > "$work/nginx-test.log" 2>&1; then
        tail -5 "$work/nginx-test.log" >&2
        if [[ -n "$before" ]]; then cp -p "$before" "$site"; else rm -f -- "$site"; fi
        stop "nginx refused the new site; the previous one is back and nginx was not reloaded"
    fi
    [[ -z "$before" ]] || rm -f -- "$before"
    systemctl reload nginx
}

checks() { # release
    say "checks"
    nginx -T > "$work/nginx-T.log" 2>&1 || stop "nginx's current configuration does not pass nginx -T"
    grep -q "configuration file $R/etc/nginx/conf.d/" "$work/nginx-T.log" || stop "nginx does not read /etc/nginx/conf.d"
    command -v certbot > /dev/null || stop "certbot is not installed"
    [[ -d "$R$ACME_WEBROOT" ]] || stop "the ACME webroot $ACME_WEBROOT does not exist"
    if (( ${#SQLITE_FILES[@]} > 0 )); then command -v sqlite3 > /dev/null || stop "backups need the sqlite3 program"; fi
    local file
    for file in "${CREDENTIAL_FILES[@]}"; do
        [[ -f "$R$file" ]] || stop "the service reads the secret $file: create it (root-owned, mode 0600) and ship again"
        secret_guarded "$R$file" || stop "the secret $file must be owned by root and unreadable by others: chown root:root $file && chmod 600 $file"
    done
    file=/etc/$NAME/$NAME.env
    if [[ -e "$R$file" ]]; then
        secret_guarded "$R$file" || stop "$file holds the service's settings and must be owned by root and unreadable by others: chown root:root $file && chmod 600 $file"
    fi
    if [[ -x "$1/runtime/bin/d6" ]]; then
        "$1/runtime/bin/d6" --version > /dev/null || stop "the release's d6 does not run on this host"
    fi
    if ! systemctl is-active --quiet "$NAME" && ss -ltn | grep -q ":$PORT "; then
        stop "something else listens on port $PORT"
    fi
    if [[ ! -f "$certificate" ]]; then
        # Without a certificate, certbot needs every name to reach this host's ACME webroot.
        local token answer name
        token=deploy-probe-$RANDOM$RANDOM
        install -d "$R$ACME_WEBROOT/.well-known/acme-challenge"
        printf '%s' "$token" > "$R$ACME_WEBROOT/.well-known/acme-challenge/$token"
        for name in "$DOMAIN" "${ALIASES[@]}"; do
            answer=$(curl -s --max-time 10 "http://$name/.well-known/acme-challenge/$token" || true)
            [[ "$answer" == "$token" ]] || { rm -f -- "$R$ACME_WEBROOT/.well-known/acme-challenge/$token"; stop "http://$name does not reach this host's ACME webroot yet: check its DNS"; }
        done
        rm -f -- "$R$ACME_WEBROOT/.well-known/acme-challenge/$token"
    elif (( ${#ALIASES[@]} )); then
        # An existing certificate must already cover the aliases: expanding it is left to the operator.
        local missing
        missing=$(uncovered_names)
        [[ -z "$missing" ]] || stop "the certificate for $DOMAIN does not cover: $(echo $missing); expand it first (certbot certonly --cert-name $DOMAIN --expand -d ...)"
    fi
    echo "ok"
}

install_release() { # stage
    local stage revision release old saved
    stage=$(realpath "$1")
    [[ -f "$stage/SHA256SUMS" && -f "$stage/REVISION" ]] || stop "$stage is not a release"
    load_settings "$stage"
    (cd "$stage" && sha256sum --quiet -c SHA256SUMS) || stop "the uploaded release does not match its checksums"
    revision=$(<"$stage/REVISION")
    [[ "$revision" =~ ^[0-9a-f]{40}$ ]] || stop "REVISION is not a commit id"
    checks "$stage"

    old=""
    if [[ -L "$current" ]]; then old=$(readlink "$current"); fi
    # Back up whatever data is already there, including an app's first release from the cut
    # when it ran before under another layout. A truly first install has nothing to save.
    if has_data; then
        say "backup before switching"
        backup_now "before-${revision:0:12}"
    fi

    say "install ${revision:0:12}"
    release=$releases/${revision:0:12}-$(stamp)
    install -d -m 0755 "$base" "$releases"
    mv -T "$stage" "$release"
    if [[ $EUID == 0 ]]; then chown -R root:root "$release"; fi
    chmod -R u+rwX,go+rX,go-w "$release"
    link_logs "$release"
    install -d -m 0755 "$R/etc/$NAME"
    saved=$work/units
    mkdir "$saved"
    install_units "$saved" "$release"
    switch_link "$current" "$release"
    systemctl enable --quiet "$NAME"
    if ! systemctl restart "$NAME" || ! healthy; then
        journalctl -u "$NAME" -n 20 --no-pager -o cat 2>/dev/null | cut -c1-200 >&2 || true
        restore_units "$saved"
        if [[ -n "$old" ]]; then
            switch_link "$current" "$old"
            systemctl restart "$NAME" || true
            healthy && echo "the previous release is serving again" >&2 || echo "the previous release is not healthy either" >&2
        else
            systemctl disable --now --quiet "$NAME" || true
            rm -f -- "$current"
        fi
        mv -T "$release" "$release.failed"
        stop "${revision:0:12} did not pass its health check at $HEALTH; it is set aside as ${release#"$R"}.failed and nginx was not changed"
    fi
    if [[ -n "$old" && "$old" != "$release" ]]; then switch_link "$previous" "$old"; fi
    echo "healthy"

    if [[ ! -f "$certificate" ]]; then
        say "certificate"
        sed -n '/^server {/,/^}/p' "$release/deploy/nginx.conf" | sed -n '1,/^}/p' > "$work/http.conf"
        install_site "$work/http.conf"
        local domains=(-d "$DOMAIN") alias
        for alias in "${ALIASES[@]}"; do domains+=(-d "$alias"); done
        certbot certonly --webroot -w "$R$ACME_WEBROOT" --cert-name "$DOMAIN" "${domains[@]}" --non-interactive --agree-tos \
            --register-unsafely-without-email --quiet
        [[ -f "$certificate" ]] || stop "certbot did not issue a certificate for $DOMAIN"
    fi

    install_logrotate "$release"

    say "nginx"
    install_site "$release/deploy/nginx.conf"

    if [[ -f "$release/deploy/$NAME-backup.timer" ]]; then
        systemctl enable --now --quiet "$NAME-backup.timer"
    fi

    say "prune"
    local keep_current keep_previous entry
    keep_current=$(readlink "$current")
    keep_previous=$(readlink "$previous" 2>/dev/null || true)
    for entry in "$releases"/*; do
        [[ -e "$entry" ]] || continue
        [[ "$entry" == "$keep_current" || "$entry" == "$keep_previous" ]] || rm -rf -- "$entry"
    done
    echo "resident memory: $(resident_memory)"
    echo "$NAME ${revision:0:12} is live at https://$DOMAIN"
}

rollback() {
    local here target now saved
    here=$(realpath "$(dirname "${BASH_SOURCE[0]}")/..")
    load_settings "$here"
    [[ -L "$previous" ]] || stop "there is no previous release to go back to"
    target=$(readlink "$previous")
    now=$(readlink "$current")
    [[ -d "$target" ]] || stop "the previous release $target is gone"
    say "roll back to $(basename "$target")"
    saved=$work/units
    mkdir "$saved"
    install_units "$saved" "$target"
    switch_link "$current" "$target"
    switch_link "$previous" "$now"
    systemctl restart "$NAME"
    healthy || stop "$(basename "$target") is not healthy at $HEALTH either; check journalctl -u $NAME"
    install_site "$target/deploy/nginx.conf"
    echo "rolled back from $(basename "$now") to $(basename "$target"); databases were not touched"
}

status() {
    local here backup
    here=$(realpath "$(dirname "${BASH_SOURCE[0]}")/..")
    load_settings "$here"
    echo "current:  $(basename "$(readlink "$current")") ($(systemctl is-active "$NAME" 2>/dev/null || true), $(resident_memory))"
    if [[ -L "$previous" ]]; then echo "previous: $(basename "$(readlink "$previous")")"; else echo "previous: none"; fi
    # The whole list, then its first line: head would close the pipe early, and under
    # pipefail the writer's SIGPIPE would fail the script.
    backup=$(own_backups)
    backup=${backup%%$'\n'*}
    echo "backup:   ${backup:-none}"
    if [[ -f "$certificate" ]]; then
        echo "certificate: $(openssl x509 -enddate -noout -in "$certificate" | cut -d= -f2)"
    fi
}

# Run the current release's d6 with the given arguments as the service runs: same user,
# state directory, working directory, settings, credentials and sandbox, for operator
# commands. The state directory of a dynamic user is not reachable from a plain shell.
run_in_service() { # args...
    local unit=$current/deploy/$NAME.service properties=() line in_service=false
    [[ -f "$unit" ]] || stop "no current release of $NAME"
    while IFS= read -r line; do
        case "$line" in
            "[Service]") in_service=true; continue ;;
            "["*) in_service=false; continue ;;
        esac
        $in_service || continue
        case "$line" in
            ""|"#"*|ExecStart=*|Restart=*|RestartSec=*) ;;
            *) properties+=(-p "$line") ;;
        esac
    done < "$unit"
    # Leading NAME=value words set more environment variables, as in a shell.
    while [[ $# -gt 0 && "$1" =~ ^[A-Za-z_][A-Za-z0-9_]*= ]]; do
        properties+=(-E "$1")
        shift
    done
    [[ $# -gt 0 ]] || stop "usage: host.sh run [NAME=value...] ARGS..."
    local program=("/opt/$NAME/current/runtime/bin/d6")
    if [[ ! -x "$R/opt/$NAME/current/runtime/bin/d6" ]]; then
        # A release without a runtime runs one of its own programs: run bin/tool ARGS.
        case "$1" in
            /*|*..*|"") stop "this release has no d6; name a program in it, such as bin/tool" ;;
        esac
        [[ -f "$R/opt/$NAME/current/$1" && -x "$R/opt/$NAME/current/$1" ]] || stop "the release has no program $1"
        program=("/opt/$NAME/current/$1")
        shift
    fi
    systemd-run --quiet --wait --pipe --collect --service-type=exec "${properties[@]}" \
        -- "${program[@]}" "$@"
}

# Sends an OTLP trace, given on standard input, where the service sends its own. systemd reads
# the settings the way it does for the service, so the key is in no argument or output here.
report() {
    local unit properties=() line
    load_settings "$(realpath "$(dirname "${BASH_SOURCE[0]}")/..")"
    unit=$current/deploy/$NAME.service
    while IFS= read -r line; do
        case "$line" in Environment=*|EnvironmentFile=*) properties+=(-p "$line") ;; esac
    done < "$unit"
    systemd-run --quiet --wait --pipe --collect --service-type=exec -p DynamicUser=yes "${properties[@]}" \
        -- /bin/bash "/opt/$NAME/current/deploy/host.sh" post
}

# The other half of report, which runs without root and with the service's settings.
post() {
    local url=${OTEL_EXPORTER_OTLP_TRACES_ENDPOINT:-} pairs pair value code
    if [[ -z "$url" && -n "${OTEL_EXPORTER_OTLP_ENDPOINT:-}" ]]; then url=${OTEL_EXPORTER_OTLP_ENDPOINT%/}/v1/traces; fi
    if [[ -z "$url" || "${OTEL_SDK_DISABLED:-}" == true || "${OTEL_TRACES_EXPORTER:-}" == none ]]; then
        echo "no monitoring service to report to"
        return 0
    fi
    # "a=1,b=two%20words", as the opentelemetry cut reads it.
    IFS=, read -ra pairs <<< "${OTEL_EXPORTER_OTLP_HEADERS:-},${OTEL_EXPORTER_OTLP_TRACES_HEADERS:-}"
    for pair in "${pairs[@]}"; do
        [[ "$pair" == *=* ]] || continue
        value=${pair#*=}
        value=${value//\\/\\\\}
        printf '%s: %b\n' "${pair%%=*}" "${value//%/\\x}"
    done > "$work/headers"
    code=$(curl -sS --max-time 15 --retry 2 -o /dev/null -w '%{http_code}' -H 'Content-Type: application/x-protobuf' \
        -H "@$work/headers" --data-binary @- "$url") || stop "can't reach the monitoring service"
    [[ "$code" == 2* ]] || stop "the monitoring service answered HTTP $code"
    echo "reported to the monitoring service"
}
[[ $EUID == 0 || -n "$R" || "${1:-}" == post ]] || stop "run host.sh as root"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
case "${1:-}" in
    install) [[ $# == 2 ]] || stop "usage: host.sh install STAGE"; install_release "$2" ;;
    rollback) rollback ;;
    backup)
        load_settings "$(realpath "$(dirname "${BASH_SOURCE[0]}")/..")"
        if [[ "${2:-}" == nightly ]]; then backup_now nightly; else backup_now manual; fi ;;
    status) status ;;
    report) report ;;
    post) post ;;
    run)
        load_settings "$(realpath "$(dirname "${BASH_SOURCE[0]}")/..")"
        shift; run_in_service "$@" ;;
    *) echo "usage: host.sh install STAGE | rollback | backup [nightly] | status | report | run ARGS..." >&2; exit 64 ;;
esac
