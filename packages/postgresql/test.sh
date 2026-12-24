#!/usr/bin/env bash
set -euo pipefail

# Requires d6 on PATH, or DIAMOND_BIN pointing at one.
d6="${DIAMOND_BIN:-d6}"
cut="$(cd "$(dirname "$0")" && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
mkdir "$project/cuts"
cp -r "$cut" "$project/cuts/"
cp "$cut"/test/*.d6 "$project/"
cd "$project"
"$d6" postgresql_test.d6
