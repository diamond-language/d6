#!/usr/bin/env bash
set -euo pipefail

# Requires the diamond binary on PATH, or DIAMOND_BIN pointing at one
# (`make test-stealth-package` from the repo root sets this up). Runs the unit tests, then
# visits a real two-worker gremlin server with curl.
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
tests="$root/packages/stealth/test"
project="$(mktemp -d)"
server_pid=""
cleanup() {
    if [[ -n "$server_pid" ]]; then kill "$server_pid" 2>/dev/null || true; fi
    rm -rf "$project"
}
trap cleanup EXIT
"$root/tools/install_local_cuts.sh" "$project" >/dev/null
cp "$tests"/*.d6 "$project"
cd "$project"

"$diamond" stealth_test.d6

export STEALTH_PORT=19490 STEALTH_DB="$project/guests.sqlite3" STEALTH_SECRET="an example secret of 32 characters or more"
"$diamond" server.d6 >server.log 2>&1 &
server_pid=$!
site="http://127.0.0.1:$STEALTH_PORT"
for _ in $(seq 1 100); do
    if curl -sf "$site/health" >/dev/null 2>&1; then break; fi
    sleep 0.1
done

check() { # WHAT WANTED GOT
    if [[ "$3" != *"$2"* ]]; then
        echo "$1: wanted $2, got $3"
        cat server.log
        exit 1
    fi
}
visit() { curl -s -b jar -c jar -H 'Accept: text/html' "$@"; }

check "outside" "Coming soon" "$(visit "$site/")"
check "an invite" "on the list" "$(visit -L -d 'email=ada@example.com' "$site/stealth/invite")"
check "the waitlist" "ada@example.com" "$("$diamond" admin.d6 waiting)"
key="$("$diamond" admin.d6 approve ada@example.com --uses 1 | awk '{print $2}')"
check "a wrong key" "work. Check it" "$(visit -d 'key=wrong-key-1' "$site/stealth/key")"
check "the key" "the app" "$(visit -L -d "key=$key" -d 'to=/library' "$site/stealth/key")"
# Several connections, so both workers see the cookie.
for _ in 1 2 3 4 5 6; do check "inside" "the app" "$(visit "$site/library")"; done
check "used up" "422" "$(curl -s -o /dev/null -w '%{http_code}' -d "key=$key" "$site/stealth/key")"
"$diamond" admin.d6 revoke ada@example.com >/dev/null
for _ in 1 2 3 4 5 6; do check "revoked" "Coming soon" "$(visit "$site/library")"; done
echo "stealth: unit tests and a two-worker server passed"
