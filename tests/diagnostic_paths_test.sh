#!/usr/bin/env bash
# Error messages name files the way the user did: the entry file as typed on the
# command line, a required file relative to the working directory when it lies
# inside it, and the full path otherwise.
set -euo pipefail
d6="$(realpath "${D6:-build/diamond}")"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/app/lib" "$work/elsewhere"
printf 'x: Int = "a"\n' > "$work/app/entry.d6"
printf 'require "lib/helper"\nputs(helper())\n' > "$work/app/main.d6"
printf 'def helper() -> Int\n  "x"\nend\n' > "$work/app/lib/helper.d6"
printf 'require "lib/missing"\n' > "$work/app/missing.d6"

failures=0
expect() {
    local label="$1" directory="$2" pattern="$3"
    shift 3
    local output
    output="$(cd "$directory" && "$d6" "$@" 2>&1 || true)"
    if ! command grep -qF -- "$pattern" <<<"$output"; then
        echo "diagnostic paths: $label: expected '$pattern' in:" >&2
        echo "$output" >&2
        failures=$((failures + 1))
    fi
}

expect "entry as typed" "$work/app" "entry.d6:1:" entry.d6
expect "entry with ./" "$work/app" "./entry.d6:1:" ./entry.d6
expect "entry from a parent" "$work" "app/entry.d6:1:" app/entry.d6
expect "required file" "$work/app" "lib/helper.d6:1:" main.d6
expect "required file from a parent" "$work" "app/lib/helper.d6:1:" app/main.d6
expect "outside the working directory" "$work/elsewhere" "$work/app/lib/helper.d6:1:" ../app/main.d6
expect "missing require" "$work/app" "missing.d6:1: cannot require 'lib/missing.d6'" missing.d6

if ((failures > 0)); then exit 1; fi
echo 'diagnostic path tests passed'
