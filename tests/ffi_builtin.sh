#!/usr/bin/env bash
# Checks a d6 built with FFI_BUILTIN=1 (no libffi, no dlopen): the sqlite3 cut works on the SQLite
# linked in, and everything else FFI is asked for raises.
#
#   tests/ffi_builtin.sh D6
set -euo pipefail
cd "$(dirname "$0")/.."
d6="$(realpath "${1:?usage: ffi_builtin.sh D6}")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

mkdir "$work/cuts"
cp -R packages/ffi "$work/cuts/ffi"
cp tests/ffi_builtin.d6 "$work/"
(cd "$work" && DIAMOND_NO_CACHE=1 "$d6" ffi_builtin.d6)
DIAMOND_BIN="$d6" bash packages/sqlite3/test.sh
