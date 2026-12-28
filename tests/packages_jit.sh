#!/usr/bin/env bash
# Every cut's tests with each function compiled on its first call, four cuts at a time. The JIT is
# off by default and a function normally compiles after 50 calls, so the ordinary runs barely reach
# compiled code. Usage: DIAMOND_BIN=build/d6 FACET_BIN=build/facet tests/packages_jit.sh [CUT...]
# The cuts that open windows (gtk4, window) and the browser components (accounts and ui, no d6 code) have their own CI jobs.
set -euo pipefail
cd "$(dirname "$0")/.."
export DIAMOND_BIN="${DIAMOND_BIN:-$PWD/build/d6}" FACET_BIN="${FACET_BIN:-$PWD/build/facet}"
export DIAMOND_JIT=1 DIAMOND_JIT_THRESHOLD=1
logs="$(mktemp -d)"
export logs
trap 'rm -rf "$logs"' EXIT

run_cut() {
    local cut="$1" started=$SECONDS
    if timeout 300 bash "packages/$cut/test.sh" >"$logs/$cut" 2>&1; then
        echo "ok   $cut ($((SECONDS - started))s)"
    else
        echo "FAIL $cut ($((SECONDS - started))s)"
        touch "$logs/$cut.failed"
    fi
}
export -f run_cut

cuts=("$@")
if [[ ${#cuts[@]} == 0 ]]; then
    for script in packages/*/test.sh; do
        cut="$(basename "$(dirname "$script")")"
        case "$cut" in
            gtk4 | window | accounts | ui) ;;
            *) cuts+=("$cut") ;;
        esac
    done
fi
printf '%s\n' "${cuts[@]}" | xargs -P 4 -I{} bash -c 'run_cut {}'

status=0
for marker in "$logs"/*.failed; do
    [[ -e "$marker" ]] || continue
    status=1
    cut="$(basename "$marker" .failed)"
    printf '\n==== %s ====\n' "$cut"
    tail -n 60 "$logs/$cut"
done
exit "$status"
