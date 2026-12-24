#!/usr/bin/env bash
set -euo pipefail

# Opt-in: runs test/stealth_test.d6 against live MariaDB, MySQL and PostgreSQL servers in throwaway podman
# containers (or docker's, through a `podman` on PATH). test.sh covers SQLite on every run.
#   make test-database-dialects
#   (or DIAMOND_BIN=../../build/d6 bash test_dialects.sh)
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
if ! command -v podman >/dev/null 2>&1; then
    echo "podman not found -- skipping the stealth cut's database tests" >&2
    exit 0
fi
project="$(mktemp -d)"
container=""
cleanup() {
    if [[ -n "$container" ]]; then podman stop "$container" >/dev/null 2>&1 || true; fi
    rm -rf "$project"
}
trap cleanup EXIT
"$root/tools/install_local_cuts.sh" "$project" >/dev/null
cp "$root/packages/stealth/test/stealth_test.d6" "$project"
cd "$project"

wait_for() {
    for _ in $(seq 1 90); do
        if "$@" >/dev/null 2>&1; then return 0; fi
        sleep 1
    done
    echo "timed out: $*" >&2
    return 1
}
published_port() { podman port "$container" "$1/tcp" | head -n1 | sed "s/.*://"; }

for dialect in mariadb mysql postgres; do
    container="d6-stealth-$dialect-$$"
    if [[ "$dialect" == postgres ]]; then
        podman run --rm -d --name "$container" -e POSTGRES_PASSWORD=diamondtest -e POSTGRES_DB=stealth_test \
            -p "127.0.0.1::5432" docker.io/library/postgres:16-alpine >/dev/null
        wait_for podman exec "$container" psql -h 127.0.0.1 -U postgres -d stealth_test -c "SELECT 1"
        export DIAMOND_PG_TEST_CONNINFO="host=127.0.0.1 port=$(published_port 5432) dbname=stealth_test user=postgres password=diamondtest"
    else
        image=docker.io/library/mariadb:11
        client=mariadb
        if [[ "$dialect" == mysql ]]; then image=docker.io/library/mysql:8.4; client=mysql; fi
        podman run --rm -d --name "$container" -e MARIADB_ROOT_PASSWORD=diamondtest -e MYSQL_ROOT_PASSWORD=diamondtest \
            -e MARIADB_DATABASE=stealth_test -e MYSQL_DATABASE=stealth_test -p "127.0.0.1::3306" "$image" >/dev/null
        wait_for podman exec "$container" "$client" -uroot -pdiamondtest -h127.0.0.1 stealth_test -e "SELECT 1"
        export DIAMOND_MYSQL_TEST_HOST=127.0.0.1 DIAMOND_MYSQL_TEST_USER=root DIAMOND_MYSQL_TEST_PASSWORD=diamondtest
        export DIAMOND_MYSQL_TEST_DATABASE=stealth_test DIAMOND_MYSQL_TEST_PORT="$(published_port 3306)"
    fi
    sleep 2
    echo "== $dialect"
    STEALTH_DIALECT="$dialect" "$diamond" stealth_test.d6 2>&1 | grep -v '^NOTICE:'
    podman stop "$container" >/dev/null
    container=""
done
echo "stealth: MariaDB, MySQL and PostgreSQL passed"
