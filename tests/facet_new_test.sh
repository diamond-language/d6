#!/usr/bin/env bash
# `facet new`: every kind generates a project whose own tests pass and whose
# entry point runs; bad kinds, names and paths are refused; the reserved-name
# list and the templates' dependency versions match the sources they copy.
set -euo pipefail
cd "$(dirname "$0")/.."
root="$PWD"
facet="${FACET_BIN:-$root/build/facet}"
diamond="${DIAMOND_BIN:-$root/build/d6}"
export DIAMOND_BIN="$diamond"
export DIAMOND_NO_CACHE=1
work="$(mktemp -d)"
server_pid=""
cleanup() {
    [[ -n "$server_pid" ]] && kill "$server_pid" 2>/dev/null || true
    rm -rf "$work"
}
trap cleanup EXIT

fail() { echo "FAIL: $*" >&2; exit 1; }
pass=0
ok() { pass=$((pass + 1)); }

client() { "$diamond" "$root/tests/support/facet_new_client.d6" "$@"; }
free_port() { client free-port; }

wait_for_tcp() {
    for _ in $(seq 1 100); do
        if (exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null; then return 0; fi
        sleep 0.1
    done
    return 1
}

stop_server() {
    kill "$server_pid" 2>/dev/null || true
    wait "$server_pid" 2>/dev/null || true
    server_pid=""
}

# Without a usable git identity the lib template falls back to placeholders.
export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null HOME="$work"

cd "$work"

# --- every kind generates a project whose tests pass ---
for kind in cli web graphql tcp udp lib; do
    "$facet" new "$kind" "demo_$kind" >/dev/null || fail "facet new $kind"
    [[ -f "demo_$kind/lib/demo_$kind.d6" && -f "demo_$kind/test/demo_${kind}_test.d6" ]] ||
        fail "$kind: missing lib or test file"
    cmp -s "demo_$kind/Cutfile.dev" "$root/tools/new_templates/common/Cutfile.dev" ||
        fail "$kind: Cutfile.dev differs from the template"
    [[ ! -e "demo_$kind/test/minitest.d6" ]] || fail "$kind: minitest is copied, not a dev dependency"
    [[ -x "demo_$kind/test.sh" ]] || fail "$kind: test.sh is not executable"
    grep -q '{{' -r "demo_$kind" && fail "$kind: unsubstituted placeholder"
    # Before `facet install` the runner points at it instead of failing in require_cut.
    if output="$(bash "demo_$kind/test.sh" 2>&1)"; then fail "$kind: test.sh passed without cuts/"; fi
    [[ "$output" == *"run 'facet install' first"* ]] || fail "$kind: missing-cuts message: $output"
    # The registry is not reachable from tests; install the same cuts from packages/.
    bash "$root/tools/install_local_cuts.sh" "demo_$kind" >/dev/null
    output="$(bash "demo_$kind/test.sh" 2>&1)" || fail "$kind: generated tests failed: $output"
    [[ "$output" == *" 0 failed, 0 errors"* ]] || fail "$kind: unexpected test output: $output"
    ok
done

# --- graphql --auth adds accounts through heimdall ---
"$facet" new graphql demo_auth --auth >/dev/null || fail "facet new graphql --auth"
grep -q '"heimdall"' demo_auth/Cutfile || fail "--auth: no heimdall in the Cutfile"
grep -q '{{' -r demo_auth && fail "--auth: unsubstituted placeholder"
bash "$root/tools/install_local_cuts.sh" demo_auth >/dev/null
output="$(bash demo_auth/test.sh 2>&1)" || fail "--auth: generated tests failed: $output"
[[ "$output" == *" 0 failed, 0 errors"* ]] || fail "--auth: unexpected test output: $output"
"$facet" new --auth graphql before_path >/dev/null 2>&1 && fail "--auth before the kind was accepted"
"$facet" new graphql --auth flag_first >/dev/null || fail "--auth before the path"
[[ -f flag_first/lib/flag_first.d6 ]] || fail "--auth before the path made no project"
ok

# --- -d/--database adds a connection; SQLite's answers without a server ---
# The driver is a cut that the project itself lists and loads.
names_driver() {
    grep -q "\"$2\": {.*\"version\": \"^1\.0\.0\"}" "$1/Cutfile" || fail "$1: no $2 in the Cutfile"
    grep -qx "require_cut \"$2\"" "$1"/lib/*.d6 || fail "$1: the code does not load $2"
}
"$facet" new web demo_db -d sqlite3 >/dev/null || fail "facet new web -d sqlite3"
bash "$root/tools/install_local_cuts.sh" demo_db >/dev/null
output="$(bash demo_db/test.sh 2>&1)" || fail "-d sqlite3: generated tests failed: $output"
[[ "$output" == *"test/database_test.d6"* && "$output" != *skipped:* && -f demo_db/demo_db.db ]] ||
    fail "-d sqlite3: the database test did not run: $output"
names_driver demo_db sqlite3
names_driver demo_auth sqlite3
"$facet" check demo_db/cuts/database_config >/dev/null || fail "-d sqlite3: no database_config"
for adapter in postgresql mysql mariadb; do
    "$facet" new cli "demo_$adapter" "--database=$adapter" >/dev/null || fail "--database=$adapter"
    grep -q '{{' -r "demo_$adapter" && fail "--database=$adapter: unsubstituted placeholder"
    grep -q "\"adapter\": \"$adapter\"" "demo_$adapter/config/database.json" || fail "$adapter: config"
    driver="$adapter"
    if [[ "$adapter" == mariadb ]]; then driver=mysql; fi
    names_driver "demo_$adapter" "$driver"
    mkdir "demo_$adapter/cuts"
    cp -r demo_db/cuts/{minitest,database_config,sqlite3,postgresql,mysql,ffi} "demo_$adapter/cuts/"
    output="$(env -u DATABASE_PASSWORD bash "demo_$adapter/test.sh" 2>&1)" ||
        fail "$adapter: generated tests failed: $output"
    [[ "$output" == *"set DATABASE_PASSWORD"* ]] || fail "$adapter: not skipped: $output"
done
"$facet" new -d postgres tcp demo_order >/dev/null 2>&1 && fail "-d before the kind was accepted"
"$facet" new tcp -d postgres demo_order >/dev/null || fail "-d before the path"
grep -q '"adapter": "postgresql"' demo_order/config/database.json || fail "postgres means postgresql"
"$facet" new graphql demo_auth_db --auth -d sqlite >/dev/null || fail "--auth -d sqlite"
[[ ! -e demo_auth_db/config && ! -e demo_cli/config ]] || fail "config/ in a project without -d"
ok

# --- the entry points run ---
[[ "$("$diamond" demo_cli/main.d6 Ada)" == "Hello, Ada!" ]] || fail "cli greeting"
# --version reads the Cutfile version, from any working directory.
[[ "$(builtin cd / && "$diamond" "$work/demo_cli/main.d6" --version)" == "demo_cli 0.1.0" ]] || fail "cli --version"
set +e
"$diamond" demo_cli/main.d6 --bogus 2>/dev/null
status=$?
set -e
[[ "$status" == 64 ]] || fail "cli usage error exited $status"
ok

port="$(free_port)"
(builtin cd demo_web && PORT="$port" exec "$diamond" main.d6 >/dev/null 2>&1) &
server_pid=$!
wait_for_tcp "$port" || fail "web server did not start"
[[ "$(curl -s --max-time 5 "http://127.0.0.1:$port/")" == "Hello from demo_web!" ]] || fail "web GET /"
[[ "$(curl -s -o /dev/null -w '%{http_code}' --max-time 5 "http://127.0.0.1:$port/nope")" == 404 ]] ||
    fail "web 404"
stop_server
ok

port="$(free_port)"
(builtin cd demo_graphql && PORT="$port" exec "$diamond" main.d6 >/dev/null 2>&1) &
server_pid=$!
wait_for_tcp "$port" || fail "graphql server did not start"
reply="$(curl -s --max-time 5 "http://127.0.0.1:$port/graphql" -d '{"query": "{ hello(name: \"d6\") }"}')"
[[ "$reply" == '{"data":{"hello":"Hello, d6!"}}' ]] || fail "graphql POST /graphql: $reply"
curl -s --max-time 5 "http://127.0.0.1:$port/schema.graphql" | grep -q '^type Note {' ||
    fail "graphql GET /schema.graphql"
stop_server
ok

port="$(free_port)"
(builtin cd demo_auth && PORT="$port" DATABASE="$work/demo_auth.sqlite3" exec "$diamond" main.d6 >"$work/demo_auth.log" 2>&1) &
server_pid=$!
wait_for_tcp "$port" || fail "graphql --auth server did not start"
reply="$(curl -s --max-time 10 "http://127.0.0.1:$port/graphql" \
    -d '{"query": "mutation { signUp(email: \"ada@example.com\", name: \"Ada\", password: \"correct horse\") { token } }"}')"
token="$(grep -oE 'ust_[0-9a-f]{64}' <<<"$reply")" || fail "graphql --auth signUp: $reply"
reply="$(curl -s --max-time 5 "http://127.0.0.1:$port/graphql" -H "authorization: Bearer $token" -d '{"query": "{ me { name } }"}')"
[[ "$reply" == '{"data":{"me":{"name":"Ada"}}}' ]] || fail "graphql --auth me: $reply"
# The mail thread prints the verification message within a couple of seconds.
for _ in {1..50}; do
    grep -q "^mail to ada@example.com" "$work/demo_auth.log" && break
    sleep 0.1
done
grep -q "^mail to ada@example.com" "$work/demo_auth.log" || fail "graphql --auth sent no mail"
stop_server
ok

port="$(free_port)"
(PORT="$port" exec "$diamond" demo_tcp/main.d6 >/dev/null 2>&1) &
server_pid=$!
wait_for_tcp "$port" || fail "tcp server did not start"
reply="$(client tcp "$port")"
[[ "$reply" == $'echo: hello
PONG' ]] || fail "tcp replies: $reply"
stop_server
ok

port="$(free_port)"
(PORT="$port" exec "$diamond" demo_udp/main.d6 >/dev/null 2>&1) &
server_pid=$!
reply="$(client udp "$port")"
[[ "$reply" == PONG ]] || fail "udp reply: $reply"
stop_server
ok

# --- the lib project is publishable, with placeholder maintainer ---
"$facet" check demo_lib >/dev/null || fail "facet check on the lib project"
grep -q '"name": "Your Name", "contact": "you@example.com"' demo_lib/Cutfile ||
    fail "lib placeholder maintainer"
grep -q "Copyright (c) $(date -u +%Y) Your Name" demo_lib/LICENSE || fail "lib LICENSE"
ok

# --- the git identity fills the maintainer when it is usable ---
printf '[user]\n\tname = Ada Lovelace\n\temail = ada@example.com\n' >"$work/gitconfig"
GIT_CONFIG_GLOBAL="$work/gitconfig" "$facet" new lib ada_lib >/dev/null
grep -q '"name": "Ada Lovelace", "contact": "ada@example.com"' ada_lib/Cutfile ||
    fail "lib maintainer from git config"
# git strips bare quotes from config values; escaped ones survive.
printf '[user]\n\tname = Ada \\"quoted\\"\n\temail = ada@example.com\n' >"$work/gitconfig"
GIT_CONFIG_GLOBAL="$work/gitconfig" "$facet" new lib quoted_lib >/dev/null
grep -q '"name": "Your Name", "contact": "ada@example.com"' quoted_lib/Cutfile ||
    fail "a quote in user.name must fall back to the placeholder"
ok

# --- refusals ---
refuses() {
    local expected="$1" message="$2"
    shift 2
    set +e
    output="$("$facet" "$@" 2>&1)"
    status=$?
    set -e
    [[ "$status" == "$expected" && "$output" == *"$message"* ]] ||
        fail "facet $*: expected $expected/'$message', got $status/'$output'"
}
refuses 64 "usage: facet new" new
refuses 64 "(kinds: cli, web, graphql, tcp, udp, lib)"
refuses 64 "usage: facet new" new cli
refuses 64 "unknown project kind 'rails'" new rails app
refuses 64 "not a valid project name" new cli MyApp
refuses 64 "not a valid project name" new cli 1app
refuses 64 "not a valid project name" new cli my-app
refuses 64 "not a valid project name" new cli facet
refuses 65 "already exists" new cli demo_cli
refuses 73 "cannot create" new cli missing_parent/app
refuses 64 "module Rack" new web rack
refuses 64 "module SecurityHeaders" new web security_headers
refuses 64 "already uses" new graphql graphql
refuses 64 "module GraphQL" new graphql graph_q_l
refuses 64 "module Note" new graphql note
refuses 64 "--auth works only with" new web web_auth --auth
refuses 64 "usage: facet new" new graphql one two
refuses 64 "usage: facet new" new graphql only --auth --auth
refuses 64 "unknown database 'oracle'" new web shop -d oracle
refuses 64 "a lib project takes no --database" new lib shop -d sqlite3
refuses 64 "--auth projects use SQLite" new graphql shop --auth -d mysql
refuses 64 "usage: facet new" new web shop -d
refuses 64 "module Database" new web database -d sqlite3
refuses 64 "already uses" new graphql heimdall
refuses 64 "module AppState" new graphql app_state
[[ ! -e app && ! -e missing_parent ]] || fail "a refused command left files behind"
"$facet" new web trailing_slash/ >/dev/null && [[ -f trailing_slash/lib/trailing_slash.d6 ]] ||
    fail "a trailing slash on the path"
ok

# --- the reserved list covers every name a project module could shadow ---
# CamelCase -> snake_case, the inverse of facet's camel_case for these names.
snake() { sed -E 's/([a-z0-9])([A-Z])/\1_\2/g; s/([A-Z]+)([A-Z][a-z])/\1_\2/g' <<<"$1" | tr '[:upper:]' '[:lower:]'; }
camel() { sed -E 's/(^|_)([a-z0-9])/\U\2/g' <<<"$1"; }
check_reserved() {
    local kind="$1" name="$2" lower
    lower="$(snake "$name")"
    # Only a name facet could produce from a project name can collide.
    [[ "$(camel "$lower")" == "$name" ]] || return 0
    refuses 64 "module $name" new "$kind" "$lower"
}
names="$(sed -n '/^builtin_namespace_calls\[\]=/,/^};/p' "$root/src/compiler_names.c" | grep -oE '"[A-Z][A-Za-z0-9]*"' | tr -d '"')"
names+=" $(sed -n '/{"Int",DIAMOND_TYPE_INT}/,/};/p' "$root/src/compiler.c" | grep -oE '"[A-Z][A-Za-z0-9]*"' | tr -d '"')"
names+=" $(grep -oE '\]=\{"[A-Z][A-Za-z0-9]*"' "$root/src/compiler_program.c" | grep -oE '[A-Z][A-Za-z0-9]*')"
# Top-level declarations only: a class nested in a module (URI::Reference) leaves the
# bare name free.
names+=" $(grep -hoE '^(class|module|struct) [A-Z][A-Za-z0-9]*' "$root"/lib/core.d6 "$root"/lib/core/*.d6 "$root/lib/minitest.d6" | awk '{print $2}')"
count=0
for name in $names; do
    for kind in cli web graphql tcp udp lib; do check_reserved "$kind" "$name"; done
    count=$((count + 1))
done
[[ "$count" -gt 50 ]] || fail "reserved-name extraction found only $count names"

# A web project also cannot take its dependencies' names or their top-level classes. A class
# nested in a module can't collide: a project named `app` may define `App` beside `GraphQL::App`.
top_level='^(class|module|struct) [A-Z][A-Za-z0-9]*'
web_deps="gremlin rack http logger"
for dep in $web_deps; do
    refuses 64 "already uses" new web "$dep"
    # Every cut the template pulls in must be in this list.
    for transitive in $(client deps "$root/packages/$dep/Cutfile"); do
        [[ " $web_deps " == *" $transitive "* ]] || fail "web dependency $dep needs $transitive, which is not reserved"
    done
    for name in $(grep -rhoE "$top_level" "$root/packages/$dep/lib" | awk '{print $2}' | sort -u); do
        check_reserved web "$name"
    done
done

# And the classes the web template defines next to the project's own.
for name in $(grep -oE '^(class|module|struct) [A-Z][A-Za-z0-9]*' "$root/tools/new_templates/web/lib.d6" | awk '{print $2}'); do
    check_reserved web "$name"
done

# A graphql project reserves what a web one does, plus the graphql cut and the classes its
# template defines next to the project's own.
graphql_deps="$web_deps graphql"
for dep in $graphql_deps; do
    refuses 64 "already uses" new graphql "$dep"
    for transitive in $(client deps "$root/packages/$dep/Cutfile"); do
        [[ " $graphql_deps " == *" $transitive "* ]] ||
            fail "graphql dependency $dep needs $transitive, which is not reserved"
    done
    for name in $(grep -rhoE "$top_level" "$root/packages/$dep/lib" | awk '{print $2}' | sort -u); do
        check_reserved graphql "$name"
    done
done
for name in $(grep -oE '^(class|module|struct) [A-Z][A-Za-z0-9]*' "$root/tools/new_templates/graphql/lib.d6" | awk '{print $2}'); do
    check_reserved graphql "$name"
done
# --auth adds heimdall and what it needs, and classes of its own.
for dep in heimdall mjolnir arel sqlite3 ffi; do
    refuses 64 "already uses" new graphql "$dep"
    for transitive in $(client deps "$root/packages/$dep/Cutfile"); do
        [[ " $graphql_deps heimdall mjolnir arel sqlite3 ffi " == *" $transitive "* ]] ||
            fail "graphql --auth dependency $dep needs $transitive, which is not reserved"
    done
    for name in $(grep -rhoE '^(class|module|struct) [A-Z][A-Za-z0-9]*' "$root/packages/$dep/lib" | awk '{print $2}' | sort -u); do
        check_reserved graphql "$name"
    done
done
for name in $(grep -oE '^(class|module|struct) [A-Z][A-Za-z0-9]*' "$root/tools/new_templates/graphql_auth/lib.d6" | awk '{print $2}'); do
    check_reserved graphql "$name"
done
ok

# --- the templates' constraints accept the versions in packages/ ---
# Caret on 0.x pins the minor version; on 1.0 and later, the major.
while read -r name wanted; do
    have="$(client version "$root/packages/$name/Cutfile")"
    if [[ "${wanted%%.*}" == 0 ]]; then line="${wanted%.*}"; else line="${wanted%%.*}"; fi
    [[ "$have" == "$line".* ]] || fail "a template wants $name ^$wanted, packages/ has $have"
    [[ "$(printf '%s\n%s\n' "$wanted" "$have" | sort -V | head -1)" == "$wanted" ]] ||
        fail "a template wants $name ^$wanted, packages/ has older $have"
done < <(sed -nE 's/^ *"([a-z_0-9]+)": \{"registry": "[^"]*", "version": "\^([0-9.]+)"\}.*/\1 \2/p' \
    "$root/tools/new_templates/web/Cutfile" "$root/tools/new_templates/graphql/Cutfile" \
    "$root/tools/new_templates/graphql_auth/Cutfile" "$root/tools/new_templates/common/Cutfile.dev" \
    "$work"/demo_{db,postgresql,mysql}/Cutfile)
[[ "$(cat "$root/tools/new_templates/web/Cutfile" "$root/tools/new_templates/graphql/Cutfile" \
    "$root/tools/new_templates/graphql_auth/Cutfile" "$root/tools/new_templates/common/Cutfile.dev" | grep -c '"version": "^')" == 12 ]] ||
    fail "template dependency lines did not parse"
ok

echo "facet new tests passed ($pass checks)"
