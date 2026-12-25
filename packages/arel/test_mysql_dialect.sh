#!/usr/bin/env bash
set -euo pipefail

# Opt-in conformance test for Arel::MySQLVisitor -- same reasoning as
# test_mariadb_dialect.sh: needs an already-running server Diamond can't
# spin up itself, so it lives here rather than in tests/cases/ and is never
# run by `make test`/CI. Manages its own throwaway podman container;
# requires podman (skips, not fails, if it isn't installed).
#
# Usage: bash test_mysql_dialect.sh
#   (or DIAMOND_BIN=../../build/d6 bash test_mysql_dialect.sh)

diamond="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
cd "$(dirname "$0")"
here="$PWD"

if ! command -v podman >/dev/null 2>&1; then
    echo "podman not found -- skipping Arel::MySQLVisitor conformance test" >&2
    exit 0
fi

container_name="diamond-arel-mysql-dialect-test"

cleanup() {
    podman stop "$container_name" >/dev/null 2>&1 || true
    if [[ -n "${project:-}" ]]; then rm -rf -- "$project"; fi
}
trap cleanup EXIT

podman rm -f "$container_name" >/dev/null 2>&1 || true
podman run --rm -d --name "$container_name" \
    -e MYSQL_ROOT_PASSWORD=diamondtest \
    -e MYSQL_DATABASE=diamond_arel_test \
    -p "127.0.0.1::3306" \
    docker.io/library/mysql:8 >/dev/null
# The runtime picks a free host port: a fixed one can collide with a client socket from the ephemeral range.
port="$(podman port "$container_name" 3306/tcp | head -n1 | sed "s/.*://")"

ready=0
for _ in $(seq 1 60); do
    if podman exec "$container_name" mysql -h127.0.0.1 -uroot -pdiamondtest -e "SELECT 1" >/dev/null 2>&1; then
        ready=1
        break
    fi
    sleep 1
done
if [[ "$ready" != "1" ]]; then
    echo "MySQL container did not become ready in time" >&2
    exit 1
fi

# MySQL.open takes discrete arguments rather than a single conninfo String
# (see docs/io.md) -- same native class test_mariadb_dialect.sh's own
# fixture already uses, so the exported env var names are identical to
# that script's own.
export DIAMOND_MYSQL_TEST_HOST="127.0.0.1"
export DIAMOND_MYSQL_TEST_USER="root"
export DIAMOND_MYSQL_TEST_PASSWORD="diamondtest"
export DIAMOND_MYSQL_TEST_DATABASE="diamond_arel_test"
export DIAMOND_MYSQL_TEST_PORT="${port}"
export DIAMOND_STRESS_GC=1
export DIAMOND_STRESS_MINOR_GC=1

# The driver is a cut, so run from a project that has the local cuts installed.
project="$(mktemp -d)"
../../tools/install_local_cuts.sh "$project" >/dev/null
(cd "$project" && "$diamond" "$here/test_mysql_dialect.d6")

podman exec "$container_name" mysql -uroot -pdiamondtest diamond_arel_test --delimiter="//" -e \
    'CREATE PROCEDURE d6_prepared_results() BEGIN SELECT 10 AS n; SELECT 20 AS n; END//
     CREATE PROCEDURE d6_failing() BEGIN SELECT 1 AS a; SELECT nope FROM growing; END//'
(cd "$project" && "$diamond" "$here/../../tests/database_prepared.d6" mysql)
