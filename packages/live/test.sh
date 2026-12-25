#!/usr/bin/env bash
set -euo pipefail

# Requires the diamond binary on PATH, or DIAMOND_BIN pointing at one
# (`make test-live-package` from the repo root sets this up). Runs the doc
# examples' unit checks, then a real two-worker gremlin server with a client.
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
package_root="$root/packages/live"
test_project="$(mktemp -d)"
server_pid=""
cleanup() {
    if [[ -n "$server_pid" ]]; then kill "$server_pid" 2>/dev/null || true; fi
    rm -rf "$test_project"
}
trap cleanup EXIT
"$root/tools/install_local_cuts.sh" "$test_project" >/dev/null
cd "$test_project"

# Revisions on their own.
cat >"$test_project/revisions.d6" <<'D6EOF'
require_cut "live"
require_cut "sqlite3"
db = SQLite3.open(":memory:")
Live::Revisions.statements().each() do |sql| db.execute(sql) end
Live::Revisions.bump(db, "a")
Live::Revisions.bump(db, "a")
Live::Revisions.bump(db, "b")
puts(JSON.stringify(Live::Revisions.read(db, ["a", "b", "c"])))
puts(JSON.stringify(Live::Revisions.read(db, [])))
begin
  Live::Revisions.statements("bad name; DROP")
rescue error: ArgumentError
  puts("bad table refused")
end
D6EOF
actual="$("$diamond" "$test_project/revisions.d6")"
expected='{"a":2,"b":1,"c":0}
{}
bad table refused'
[[ "$actual" == "$expected" ]] || { echo "revisions: got"; echo "$actual"; exit 1; }

# The server and a client over real sockets.
port=19470
export LIVE_PORT="$port" LIVE_DB="$test_project/live.sqlite3"
"$diamond" "$package_root/test/server.d6" >"$test_project/server.log" 2>&1 &
server_pid=$!
for _ in $(seq 1 100); do
    if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then break; fi
    sleep 0.1
done
actual="$(timeout 60 "$diamond" "$package_root/test/client.d6" 2>&1)" || true
if [[ "$actual" == *FAIL* || "$(grep -c '^ok ' <<<"$actual")" -ne 12 ]]; then
    echo "live server: got"; echo "$actual"; echo "--- server log"; cat "$test_project/server.log"; exit 1
fi
echo "live: revisions and 12 server checks passed"
