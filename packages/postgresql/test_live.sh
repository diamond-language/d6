#!/usr/bin/env bash
set -euo pipefail

# Opt-in: the cut against a live PostgreSQL in a throwaway podman container (or docker's, through a
# `podman` on PATH). While the core still has its own driver, both run the same scripts and must
# print the same; then the older PostgreSQL suites run on the cut.
#   make test-database-dialects
#   (or DIAMOND_BIN=../../build/d6 bash test_live.sh)
d6="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
if ! command -v podman >/dev/null 2>&1; then
    echo "podman not found -- skipping the postgresql cut's live tests" >&2
    exit 0
fi
project="$(mktemp -d)"
container="d6-postgresql-cut-$$"
cleanup() {
    podman stop "$container" >/dev/null 2>&1 || true
    rm -rf "$project"
}
trap cleanup EXIT

mkdir -p "$project/built-in" "$project/cut/cuts" "$project/cut/packages" "$project/cut/tests"
cp "$root"/packages/postgresql/test/{behaviour,logins}.d6 "$project/built-in"
echo 'require "behaviour"
exercise(ARGV[0])' > "$project/built-in/run.d6"
cd "$project"
cp built-in/behaviour.d6 "$root/packages/postgresql/test/setup.d6" cut
cp -r "$root/packages/postgresql" "$root/packages/arel" cut/cuts/
cp -r "$root/packages/arel" "$root/packages/active_record" cut/packages/
cp -r "$root/lib" cut/
# The cut goes in front of each program that knows only the driver's names.
with_cut() { { echo 'require_cut "postgresql"'; cat "$1"; } > "$2"; }
with_cut built-in/run.d6 cut/run.d6
with_cut built-in/logins.d6 cut/logins.d6
with_cut "$root/tests/database_prepared.d6" cut/tests/database_prepared.d6
with_cut "$root/packages/arel/test_postgres_dialect.d6" cut/packages/arel/test_postgres_dialect.d6
with_cut "$root/packages/active_record/test_postgres.d6" cut/packages/active_record/test_postgres.d6

openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 2 -subj "/CN=localhost" \
    -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" >/dev/null 2>&1
# The files are copied in rather than mounted: in CI the server is not on this filesystem.
# The first server only fills the data directory, and answers on no port.
podman run --rm -d --name "$container" -e POSTGRES_PASSWORD=diamondtest -p "127.0.0.1::5432" \
    docker.io/library/postgres:16-alpine >/dev/null
port="$(podman port "$container" 5432/tcp | head -n1 | sed "s/.*://")"
for attempt in $(seq 1 60); do
    if podman exec "$container" psql -h 127.0.0.1 -U postgres -c "SELECT 1" >/dev/null 2>&1; then break; fi
    [[ "$attempt" -lt 60 ]] || { echo "PostgreSQL did not become ready in time" >&2; exit 1; }
    sleep 1
done
conninfo="host=127.0.0.1 port=$port dbname=postgres user=postgres password=diamondtest"
(cd cut && "$d6" setup.d6 "$conninfo sslmode=disable")
{ cat cert.pem; echo ====; cat key.pem; } | podman exec -i "$container" sh -c '
    cd /var/lib/postgresql/data
    awk "/^====\$/{next_file=1;next} {print > (next_file ? \"server.key\" : \"server.crt\")}"
    chown postgres server.key server.crt
    chmod 600 server.key
    printf "%s\n" "host all md5user all md5" "host all plainuser all password" "hostssl all tlsuser all scram-sha-256" \
        "hostnossl all tlsuser all reject" "host all all all scram-sha-256" > pg_hba.conf
    psql -qU postgres -h 127.0.0.1 -c "SELECT 1" >/dev/null 2>&1 || true
    echo "ssl = on" >> postgresql.conf
    kill -HUP 1
'
sleep 1

compare() {
    local name="$1"
    shift
    (cd built-in && "$d6" "$@") > "$name.built-in" 2>&1 || true
    (cd cut && "$d6" "$@") > "$name.cut" 2>&1 || true
    if ! diff "$name.built-in" "$name.cut"; then
        echo "postgresql: $name differs between the built-in driver (<) and the cut (>)" >&2
        exit 1
    fi
    echo "postgresql: $name is the same through both drivers ($(wc -l < "$name.cut") lines)"
}
compare behaviour run.d6 "$conninfo sslmode=disable"
compare logins logins.d6 "127.0.0.1:$port" "$project/cert.pem"
grep -q '^verify-full: .*"tls": true' logins.cut
grep -q '^statement of a closed connection: ' behaviour.cut

cd cut
echo "== the behaviour script over TLS"
"$d6" run.d6 "host=localhost port=$port dbname=postgres user=postgres password=diamondtest sslmode=verify-full sslrootcert=$project/cert.pem" > ../tls.cut 2>&1
diff ../behaviour.cut ../tls.cut
export DIAMOND_PG_TEST_CONNINFO="$conninfo sslmode=disable"
export DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1
"$d6" packages/arel/test_postgres_dialect.d6
"$d6" tests/database_prepared.d6 postgres
unset DIAMOND_STRESS_GC DIAMOND_STRESS_MINOR_GC
"$d6" packages/active_record/test_postgres.d6
echo "postgresql: live tests passed"
