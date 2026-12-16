#!/usr/bin/env bash
set -euo pipefail

# Requires a d6 built with FFI=1 on PATH, or DIAMOND_BIN pointing at one
# (`make FFI=1 BUILD_DIR=build-ffi test-ffi-package` from the repo root).
d6="${DIAMOND_BIN:-d6}"
cd "$(dirname "$0")"

# With a C compiler, ffi_test.d6 also checks structs and unions by value against C
# functions built here, so the platform's ABI is checked and not only libffi's view of it.
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
compiler="${CC:-cc}"
abi_lib=""
if command -v "$compiler" >/dev/null 2>&1; then
  "$compiler" -shared -fPIC -o "$work/libabi_helper.so" test/abi_helper.c
  abi_lib="$work/libabi_helper.so"
else
  echo "ffi: no C compiler ($compiler); skipping the C ABI checks" >&2
fi

FFI_TEST_VALUE=set FFI_ABI_LIB="$abi_lib" "$d6" test/ffi_test.d6
# The foreign-thread case warns on stderr by design; keep any other output.
"$d6" test/callback_threads_test.d6 2> >(grep -v '^d6: an FFI callback was called outside' >&2 || true)
