#!/usr/bin/env bash
set -euo pipefail

# Requires d6 on PATH, or DIAMOND_BIN pointing at one
# (`make test-window-package` from the repo root sets this up).
d6="${DIAMOND_BIN:-d6}"
cd "$(dirname "$0")"

WINDOW_TEST_LOG="$(mktemp)"
export WINDOW_TEST_LOG
trap 'rm -f "$WINDOW_TEST_LOG"' EXIT
"$d6" test/window_test.d6
