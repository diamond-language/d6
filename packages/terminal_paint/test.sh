#!/usr/bin/env bash
set -euo pipefail

# Requires d6 on PATH, or DIAMOND_BIN pointing at one
# (`make test-terminal-paint-package` from the repo root sets this up).
d6="${DIAMOND_BIN:-d6}"
cd "$(dirname "$0")"

"$d6" test/terminal_paint_test.d6
