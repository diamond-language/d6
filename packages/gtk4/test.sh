#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d6="${DIAMOND_BIN:-d6}"

# Never on the screen of whoever is using this machine.
if [[ -z ${OFF_DESKTOP:-} ]]; then OFF_DESKTOP=1 exec tools/off_desktop.sh bash packages/gtk4/test.sh; fi

# Runs a program and compares its output, showing the output when it differs.
expect() {
  local wanted="$1"; shift
  local output status=0
  output=$(timeout 60 "$d6" "$@") || status=$?
  if [[ $status -ne 0 || "$output" != "$wanted" ]]; then
    echo "gtk4: $* exited $status, printing:" >&2
    echo "$output" >&2
    exit 1
  fi
}

expect 'Hello, Ada!' packages/gtk4/example/greet.d6 --test
expect 'gtk4 lifetimes ok' packages/gtk4/test/lifetimes_test.d6
expect 'gtk4 widgets ok' packages/gtk4/test/widgets_test.d6
expect 'gtk4 editor ok' packages/gtk4/test/editor_test.d6
