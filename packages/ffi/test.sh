#!/usr/bin/env bash
set -euo pipefail

# Requires a d6 built with FFI=1 on PATH, or DIAMOND_BIN pointing at one
# (`make FFI=1 BUILD_DIR=build-ffi test-ffi-package` from the repo root).
d6="${DIAMOND_BIN:-d6}"
cd "$(dirname "$0")"

FFI_TEST_VALUE=set "$d6" test/ffi_test.d6
# The foreign-thread case warns on stderr by design; keep any other output.
"$d6" test/callback_threads_test.d6 2> >(grep -v '^d6: an FFI callback was called outside' >&2 || true)
