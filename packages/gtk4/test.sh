#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
result=$(timeout 30 "${DIAMOND_BIN:-d6}" packages/gtk4/example/greet.d6 --test)
[[ "$result" == 'Hello, Ada!' ]]
lifetimes=$(timeout 60 "${DIAMOND_BIN:-d6}" packages/gtk4/test/lifetimes_test.d6)
[[ "$lifetimes" == 'gtk4 lifetimes ok' ]]
