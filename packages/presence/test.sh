#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
"${DIAMOND_BIN:-d6}" test.d6
