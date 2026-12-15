#!/usr/bin/env bash
set -euo pipefail

# Requires a d6 built with FFI=1 on PATH, or DIAMOND_BIN pointing at one
# (`make FFI=1 BUILD_DIR=build-ffi test-ffi-package` from the repo root).
d6="${DIAMOND_BIN:-d6}"
cd "$(dirname "$0")"

FFI_TEST_VALUE=set "$d6" test/ffi_test.d6
