#!/usr/bin/env bash
set -euo pipefail

# Requires the d6 binary on PATH, or DIAMOND_BIN pointing at one
# (`make test-opentelemetry-package` from the repo root sets this up). The tests send to a
# stand-in service; test_collector.sh sends to the real OpenTelemetry Collector.
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
"$root/tools/install_local_cuts.sh" "$project" >/dev/null
cp "$root/packages/opentelemetry/test/"*.d6 "$project"
cd "$project"

"$diamond" opentelemetry_test.d6 2>errors || { cat errors; exit 1; }
"$diamond" traces_test.d6 2>traces || { cat traces; exit 1; }
"$diamond" names_test.d6 2>names && ! grep "the program's" names || { cat names; exit 1; }
if grep -q "hunter2\|abc" errors; then echo "a key was printed"; exit 1; fi
grep -q "metrics were not sent: the service answered HTTP 400" errors
echo "opentelemetry tests passed"
