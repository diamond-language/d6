#!/usr/bin/env bash
set -euo pipefail

# Requires `d6` on PATH, or DIAMOND_BIN pointing at one. Needs no database: see test_live.sh.
d6="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
mkdir "$project/cuts"
cp -r "$root/packages/postgresql" "$root/packages/minitest" "$project/cuts/"
cd "$project"
"$d6" "$root/packages/postgresql/test/postgresql_test.d6"
