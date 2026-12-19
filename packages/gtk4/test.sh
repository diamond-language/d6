#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
result=$(timeout 10 "${DIAMOND_BIN:-d6}" packages/gtk4/example/greet.d6 --test)
[[ "$result" == 'Hello, Ada!' ]]
