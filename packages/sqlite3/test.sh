#!/usr/bin/env bash
set -euo pipefail

# Requires a d6 built with FFI=1 on PATH, or DIAMOND_BIN pointing at one.
# The built-in driver's own test cases (tests/cases/sqlite3_*) run unchanged against this
# cut, which defines the same names, and then this cut's tests.
d6="${DIAMOND_BIN:-d6}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
mkdir "$project/cuts"
cp -r "$root/packages/ffi" "$root/packages/sqlite3" "$project/cuts/"
cd "$project"

failed=0
count=0
for case in "$root"/tests/cases/sqlite3_*.d6 "$root"/tests/cases/supervisor_stop_interrupts_blocked_sqlite.d6; do
  base="${case%.d6}"
  name="${base##*/}"
  { echo 'require_cut "sqlite3"'; cat "$case"; } > "$name.d6"
  settings=(DIAMOND_PRINT_RESULT=1)
  if [[ -f "$base.env" ]]; then
    while IFS= read -r line; do
      if [[ -n "$line" ]]; then settings+=("$line"); fi
    done < "$base.env"
  fi
  output="$(env "${settings[@]}" "$d6" "$name.d6" 2>&1)" || true
  if [[ -f "$base.expected_error" ]]; then
    expected="$(cat "$base.expected_error")"
    if [[ "$output" == *"$expected"* ]]; then ok=1; else ok=0; fi
  else
    expected="$(cat "$base.expected")"
    if [[ "$output" == "$expected" ]]; then ok=1; else ok=0; fi
  fi
  count=$((count + 1))
  if [[ $ok == 0 ]]; then
    printf 'FAIL %s\n  expected: %s\n  got: %s\n' "$name" "$expected" "$output" >&2
    failed=1
  fi
done
[[ $failed == 0 ]]
echo "sqlite3: $count built-in driver cases passed"

"$d6" "$root/packages/sqlite3/test/sqlite3_test.d6"
DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1 "$d6" "$root/packages/sqlite3/test/sqlite3_test.d6"
