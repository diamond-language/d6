#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
d6="${DIAMOND_BIN:-d6}"

# On a desktop, the test windows would take keyboard focus from whoever is using
# it, and keys typed there would reach the tests. Outside CI (which uses xvfb-run)
# they go to a private Broadway display instead, when GTK's broadwayd is installed.
# Set GDK_BACKEND to choose a display yourself.
if [[ -z ${CI:-} && -z ${GDK_BACKEND:-} ]] && command -v gtk4-broadwayd >/dev/null; then
  display=$(( 40 + RANDOM % 50 ))
  gtk4-broadwayd ":$display" >/dev/null 2>&1 &
  broadway=$!
  trap 'kill "$broadway" 2>/dev/null' EXIT
  sleep 1
  export GDK_BACKEND=broadway BROADWAY_DISPLAY=":$display"
fi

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
