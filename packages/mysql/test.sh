#!/usr/bin/env bash
set -euo pipefail

# Requires `d6` on PATH, or DIAMOND_BIN pointing at one. Needs no database: see test_live.sh.
d6="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
mkdir "$project/cuts"
cp -r "$root/packages/mysql" "$root/packages/minitest" "$project/cuts/"
cd "$project"
"$d6" "$root/packages/mysql/test/mysql_test.d6"

# A server that stops answering must not hold up Supervisor#stop.
for case in "$root"/packages/mysql/test/cases/*.d6; do
    cp "$case" .
    output="$(DIAMOND_PRINT_RESULT=1 timeout 60 "$d6" "$(basename "$case")" 2>&1)" || true
    if [[ "$output" != "$(cat "${case%.d6}.expected")" ]]; then
        printf 'FAIL %s\n%s\n' "$case" "$output" >&2
        exit 1
    fi
done
