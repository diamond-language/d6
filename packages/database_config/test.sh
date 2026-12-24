#!/usr/bin/env bash
set -euo pipefail

# Requires d6 on PATH, or DIAMOND_BIN pointing at one.
d6="$(realpath "$(command -v "${DIAMOND_BIN:-d6}")")"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
"$root/tools/install_local_cuts.sh" "$project" >/dev/null
cp "$root"/packages/database_config/test/* "$project/"
cd "$project"
DIAMOND_DATABASE_CONFIG_TEST_PASSWORD="test-secret" "$d6" config_test.d6
