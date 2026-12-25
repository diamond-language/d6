#!/usr/bin/env bash
set -euo pipefail

# Requires the diamond binary on PATH, or DIAMOND_BIN pointing at one
# (`make test-calls-package` from the repo root sets this up). Runs the doc
# examples' unit checks, then a real two-worker gremlin server with a client.
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
package_root="$root/packages/calls"
test_project="$(mktemp -d)"
server_pid=""
cleanup() {
    if [[ -n "$server_pid" ]]; then kill "$server_pid" 2>/dev/null || true; fi
    rm -rf "$test_project"
}
trap cleanup EXIT
"$root/tools/install_local_cuts.sh" "$test_project" >/dev/null
cd "$test_project"

# Rooms on their own.
cat >"$test_project/rooms.d6" <<'D6EOF'
require_cut "calls"
require_cut "sqlite3"
db = SQLite3.open(":memory:")
Calls::Rooms.statements().each() do |sql| db.execute(sql) end
Calls::Rooms.statements("voice").each() do |sql| db.execute(sql) end
puts(JSON.stringify(Calls::Rooms.participants(db, ["a", "b"])))
puts(JSON.stringify(Calls::Rooms.participants(db, [])))
db.execute("INSERT INTO call_participants (id, room, user_id, name, muted, deafened, video, screen, joined_at, expires_at) VALUES ('x', 'a', 'u', 'U', 1, 0, 0, 0, 1, 1)")
puts(JSON.stringify(Calls::Rooms.active(db, ["a"])))
Calls::Rooms.sweep(db)
puts(db.query("SELECT COUNT(*) AS n FROM call_participants")[0]["n"])
begin
  Calls::Rooms.statements("bad name; DROP")
rescue error: ArgumentError
  puts("bad prefix refused")
end
D6EOF
actual="$("$diamond" "$test_project/rooms.d6")"
expected='{"a":[],"b":[]}
{}
[]
0
bad prefix refused'
[[ "$actual" == "$expected" ]] || { echo "rooms: got"; echo "$actual"; exit 1; }

# The hub's SQL without sockets, as test_dialects.sh runs it on the other databases.
actual="$(DIAMOND_CALLS_DIALECT=sqlite "$diamond" "$package_root/test/sql_dialect.d6")"
[[ "$actual" == "$(cat "$package_root/test/sql_dialect.expected")" ]] || { echo "sql: got"; echo "$actual"; exit 1; }

# The server and a client over real sockets.
port=19480
export CALLS_PORT="$port" CALLS_DB="$test_project/calls.sqlite3"
"$diamond" "$package_root/test/server.d6" >"$test_project/server.log" 2>&1 &
server_pid=$!
for _ in $(seq 1 100); do
    if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then break; fi
    sleep 0.1
done
if ! actual="$(timeout 60 "$diamond" "$package_root/test/client.d6" 2>&1)" ||
    [[ "$actual" == *FAIL* || "$(grep -c '^ok ' <<<"$actual")" -ne 23 ]]; then
    echo "calls server: got"; echo "$actual"; echo "--- server log"; cat "$test_project/server.log"; exit 1
fi
echo "calls: rooms, SQL and 23 server checks passed"
