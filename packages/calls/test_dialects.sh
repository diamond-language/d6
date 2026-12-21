#!/usr/bin/env bash
set -euo pipefail

# Opt-in: runs test/sql_dialect.d6 against live MariaDB, MySQL and PostgreSQL servers in throwaway podman containers
# (the same shape as packages/mjolnir/test_dialects.sh). test.sh covers SQLite in every run.
#
# Usage: bash test_dialects.sh [mariadb|mysql|postgres ...]   (default: all three)
#   (or DIAMOND_BIN=../../build/d6 bash test_dialects.sh)

diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
test_file="$root/packages/calls/test/sql_dialect.d6"
# The check requires the calls cut, so run it from a project that has the local cuts installed.
test_project="$(mktemp -d)"
"$root/tools/install_local_cuts.sh" "$test_project" >/dev/null
cd "$test_project"

if ! command -v podman >/dev/null 2>&1; then
    echo "podman not found -- skipping the calls cut's database tests" >&2
    exit 0
fi

wanted=("$@")
[[ ${#wanted[@]} -gt 0 ]] || wanted=(mariadb mysql postgres)
container="diamond-calls-dialect-test"
cleanup() { podman stop "$container" >/dev/null 2>&1 || true; }
trap 'cleanup; cd /; rm -rf "$test_project"' EXIT

wait_for() { # command...
    for _ in $(seq 1 60); do
        if "$@" >/dev/null 2>&1; then return 0; fi
        sleep 1
    done
    return 1
}

container_gone() { ! podman container inspect "$container"; }

# The runtime picks a free host port: a fixed one can collide with a client socket from the ephemeral range.
published_port() { podman port "$container" "$1/tcp" | head -n1 | sed "s/.*://"; }

expected="$(cat "$root/packages/calls/test/sql_dialect.expected")"
for dialect in "${wanted[@]}"; do
    cleanup
    podman rm -f "$container" >/dev/null 2>&1 || true
    # A --rm container is removed asynchronously after it stops, so the name can still be taken here.
    wait_for container_gone || { echo "container $container was not removed" >&2; exit 1; }
    case "$dialect" in
        mariadb|mysql)
            if [[ "$dialect" == mariadb ]]; then image=docker.io/library/mariadb:11; client=mariadb; else image=docker.io/library/mysql:8.4; client=mysql; fi
            podman run --rm -d --name "$container" -e MARIADB_ROOT_PASSWORD=diamondtest -e MYSQL_ROOT_PASSWORD=diamondtest \
                -e MARIADB_DATABASE=diamond_calls_test -e MYSQL_DATABASE=diamond_calls_test \
                -p "127.0.0.1::3306" "$image" >/dev/null
            port="$(published_port 3306)"
            wait_for podman exec "$container" "$client" -uroot -pdiamondtest -h127.0.0.1 diamond_calls_test -e "SELECT 1" \
                || { echo "$dialect did not become ready" >&2; exit 1; }
            export DIAMOND_MYSQL_TEST_HOST=127.0.0.1 DIAMOND_MYSQL_TEST_USER=root DIAMOND_MYSQL_TEST_PASSWORD=diamondtest
            export DIAMOND_MYSQL_TEST_DATABASE=diamond_calls_test DIAMOND_MYSQL_TEST_PORT="$port"
            ;;
        postgres)
            podman run --rm -d --name "$container" -e POSTGRES_PASSWORD=diamondtest -e POSTGRES_DB=diamond_calls_test \
                -p "127.0.0.1::5432" docker.io/library/postgres:16-alpine >/dev/null
            port="$(published_port 5432)"
            wait_for podman exec "$container" psql -h 127.0.0.1 -U postgres -d diamond_calls_test -c "SELECT 1" \
                || { echo "postgres did not become ready" >&2; exit 1; }
            sleep 2
            export DIAMOND_PG_TEST_CONNINFO="host=127.0.0.1 port=${port} dbname=diamond_calls_test user=postgres password=diamondtest"
            ;;
        *) echo "unknown dialect '$dialect'" >&2; exit 64 ;;
    esac
    actual="$(DIAMOND_CALLS_DIALECT="$dialect" "$diamond" "$test_file" 2>&1 | grep -v '^NOTICE:')" || true
    [[ "$actual" == "$expected" ]] || { echo "$dialect: got"; echo "$actual"; exit 1; }
    echo "== $dialect: calls SQL ok"
done
echo "calls cut database tests passed"
