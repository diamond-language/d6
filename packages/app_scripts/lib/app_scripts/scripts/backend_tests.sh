# Runs each test file in its own d6 process: every test/*_test.d6, or the files given (bash test.sh test/foo_test.d6).
# Every file runs, and the script fails if any of them did. test.sh changes to backend/, defines prepare (its
# environment) and then sources this file.
#
# DIAMOND_BIN picks a d6 other than the one on PATH; it is exported, so tests that start a
# server use the same one. Request logs are off; LOG_LEVEL=info writes them to
# log/test.log, or log/ENVIRONMENT.log for a test that picks its environment.
#
# This is a copy of the app_scripts cut's file; change it there, not here.
d6="${DIAMOND_BIN:-d6}"
export DIAMOND_BIN="$d6"
export LOG_LEVEL="${LOG_LEVEL:-off}"
if [[ ! -d cuts ]]; then
    echo "test.sh: run 'facet install' first; the tests load their cuts from cuts/" >&2
    exit 1
fi
prepare
if (( $# == 0 )); then set -- test/*_test.d6; fi
status=0
failed=()
for test in "$@"; do
    echo "== $test"
    "$d6" "$test" || { status=1; failed+=("$test"); }
done
if (( status != 0 )); then echo "test.sh: failed: ${failed[*]}" >&2; fi
exit "$status"
