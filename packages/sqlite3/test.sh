#!/usr/bin/env bash
set -euo pipefail

# Requires d6 on PATH, or DIAMOND_BIN pointing at one.
# test/cases were the built-in driver's own test cases until 3.0; their expected output has not
# changed.
d6="${DIAMOND_BIN:-d6}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT
mkdir "$project/cuts"
cp -r "$root/packages/ffi" "$root/packages/sqlite3" "$project/cuts/"
cd "$project"

failed=0
count=0
for case in "$root"/packages/sqlite3/test/cases/*.d6; do
  base="${case%.d6}"
  name="${base##*/}"
  cp "$case" "$name.d6"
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
echo "sqlite3: $count cases passed"

"$d6" "$root/packages/sqlite3/test/sqlite3_test.d6"
DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1 "$d6" "$root/packages/sqlite3/test/sqlite3_test.d6"

# Statement reuse after failed bindings and rollbacks, under both collectors and compiled code.
for mode in DIAMOND_STRESS_GC=1 DIAMOND_STRESS_MINOR_GC=1 'DIAMOND_JIT=1 DIAMOND_JIT_THRESHOLD=1'; do
  # shellcheck disable=SC2086
  env DIAMOND_PRINT_RESULT=1 $mode "$d6" sqlite3_workflow_recovery.d6 |
    diff "$root/packages/sqlite3/test/cases/sqlite3_workflow_recovery.expected" -
done
echo "sqlite3: statement recovery passed"
