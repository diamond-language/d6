#!/usr/bin/env bash
set -euo pipefail

# Opt-in: the cut against live MySQL and MariaDB servers in throwaway podman containers (or docker's,
# through a `podman` on PATH). While the core still has its own driver, both run the same script and
# must print the same; then the older MySQL suites run on the cut.
#   make test-database-dialects
#   (or DIAMOND_BIN=../../build/d6 bash test_live.sh)
d6="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
if ! command -v podman >/dev/null 2>&1; then
    echo "podman not found -- skipping the mysql cut's live tests" >&2
    exit 0
fi
project="$(mktemp -d)"
container=""
cleanup() {
    if [[ -n "$container" ]]; then podman stop "$container" >/dev/null 2>&1 || true; fi
    rm -rf "$project"
}
trap cleanup EXIT

mkdir -p "$project/built-in" "$project/cut/cuts" "$project/cut/packages" "$project/cut/tests"
cd "$project"
cp "$root"/packages/mysql/test/{behaviour,run}.d6 built-in
cp "$root"/packages/mysql/test/{behaviour,cut_only,dropped,logins}.d6 cut
cp -r "$root/packages/mysql" "$root/packages/arel" cut/cuts/
cp -r "$root/packages/arel" cut/packages/
cp -r "$root/lib" cut/
# The cut goes in front of each program that knows only the driver's names.
with_cut() { { echo 'require_cut "mysql"'; cat "$1"; } > "$2"; }
with_cut built-in/run.d6 cut/run.d6
with_cut "$root/tests/database_prepared.d6" cut/tests/database_prepared.d6
for dialect in mysql mariadb; do
    with_cut "$root/packages/arel/test_${dialect}_dialect.d6" "cut/packages/arel/test_${dialect}_dialect.d6"
done
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 2 -subj "/CN=localhost" \
    -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" >/dev/null 2>&1

# Runs what stdin holds in the server's own client.
client() { podman exec -i "$container" "$dialect" -uroot -pdiamondtest -h127.0.0.1 d6_test 2>/dev/null; }

for server in mysql:8.4 mariadb:11; do
    dialect="${server%%:*}"
    container="d6-mysql-cut-$dialect-$$"
    # The certificate goes in before the server starts: in CI the server is not on this filesystem.
    podman create --rm --name "$container" -e MYSQL_ROOT_PASSWORD=diamondtest -e MARIADB_ROOT_PASSWORD=diamondtest \
        -e MYSQL_DATABASE=d6_test -e MARIADB_DATABASE=d6_test -p "127.0.0.1::3306" "docker.io/library/$server" \
        --ssl-cert=/etc/d6-cert.pem --ssl-key=/etc/d6-key.pem --ssl-ca=/etc/d6-cert.pem \
        $([[ "$dialect" == mysql ]] && echo --mysql-native-password=ON) >/dev/null
    chmod 644 key.pem
    podman cp cert.pem "$container:/etc/d6-cert.pem"
    podman cp key.pem "$container:/etc/d6-key.pem"
    podman start "$container" >/dev/null
    for attempt in $(seq 1 90); do
        if echo "SELECT 1" | client >/dev/null; then break; fi
        [[ "$attempt" -lt 90 ]] || { echo "$server did not become ready in time" >&2; exit 1; }
        sleep 1
    done
    port="$(podman port "$container" 3306/tcp | head -n1 | sed "s/.*://")"
    client <<'SQL'
DELIMITER //
CREATE PROCEDURE d6_several() BEGIN SELECT 1 AS a; SELECT 2 AS b UNION SELECT 3; DO 1; END//
CREATE PROCEDURE d6_failing() BEGIN SELECT 1 AS a; SELECT nope FROM growing; END//
CREATE PROCEDURE d6_prepared_results() BEGIN SELECT 10 AS n; SELECT 20 AS n; END//
DELIMITER ;
SQL
    if [[ "$dialect" == mysql ]]; then native="WITH mysql_native_password BY"; else native="BY"; fi
    client <<SQL
SET NAMES utf8mb4;
CREATE USER d6_native IDENTIFIED $native 'pâss';
CREATE USER d6_open IDENTIFIED $native '';
CREATE USER d6_tls IDENTIFIED BY 's' REQUIRE SSL;
SQL
    if [[ "$dialect" == mysql ]]; then
        client <<'SQL'
SET NAMES utf8mb4;
CREATE USER d6_sha2 IDENTIFIED WITH caching_sha2_password BY 'pâss';
CREATE USER d6_sha256 IDENTIFIED WITH sha256_password BY 'pâss';
SQL
    else
        client <<'SQL'
INSTALL SONAME 'auth_ed25519';
CREATE USER d6_ed25519 IDENTIFIED VIA ed25519 USING PASSWORD('pass');
SQL
    fi
    echo "GRANT ALL ON *.* TO $([[ "$dialect" == mysql ]] && echo d6_sha2, d6_sha256, || echo d6_ed25519,) d6_native, d6_open, d6_tls;" | client

    echo "== $server"
    (cd built-in && "$d6" run.d6 127.0.0.1 "$port" diamondtest) > built-in.out 2>&1 || true
    (cd cut && "$d6" run.d6 127.0.0.1 "$port" diamondtest) > cut.out 2>&1 || true
    if ! diff built-in.out cut.out; then
        echo "mysql: the built-in driver (<) and the cut (>) differ on $server" >&2
        exit 1
    fi
    grep -q '^statement of a closed connection: ' cut.out
    grep -q '^several results: \[\[{"a": 1}\], -1, \[{"n": 7}\]\]$' cut.out
    echo "mysql: both drivers print the same $(wc -l < cut.out) lines"
    cd cut
    "$d6" logins.d6 127.0.0.1 "$port" "$dialect" "$project/cert.pem"
    "$d6" cut_only.d6 127.0.0.1 "$port" diamondtest
    DIAMOND_STRESS_GC=1 "$d6" dropped.d6 127.0.0.1 "$port" diamondtest
    export DIAMOND_MYSQL_TEST_HOST=127.0.0.1 DIAMOND_MYSQL_TEST_PORT="$port" DIAMOND_MYSQL_TEST_USER=root
    export DIAMOND_MYSQL_TEST_PASSWORD=diamondtest DIAMOND_MYSQL_TEST_DATABASE=d6_test
    DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1 "$d6" "packages/arel/test_${dialect}_dialect.d6"
    DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1 "$d6" tests/database_prepared.d6 mysql
    cd ..
    podman stop "$container" >/dev/null
    container=""
done
echo "mysql: live tests passed"
