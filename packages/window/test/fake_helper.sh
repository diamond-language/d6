#!/usr/bin/env bash
# Stands in for d6-window in the tests: logs every line it gets to
# $WINDOW_TEST_LOG, plays a page once told to show, and closes after three
# calls are answered.
set -euo pipefail
log="${WINDOW_TEST_LOG:?}"
: > "$log"
settled=0
while IFS= read -r line; do
  printf '%s\n' "$line" >> "$log"
  case "$line" in
    *'"op":"show"'*)
      printf '%s\n' '{"event":"loaded","url":"about:blank"}'
      printf '%s\n' '{"event":"call","id":1,"name":"add","args":[2,3]}'
      printf '%s\n' '{"event":"call","id":2,"name":"fail","args":[]}'
      printf '%s\n' '{"event":"call","id":3,"name":"missing","args":["x"]}'
      ;;
    *'window.d6._settle('*)
      settled=$((settled + 1))
      if [ "$settled" -eq 3 ]; then
        printf '%s\n' '{"event":"closed"}'
        exit 0
      fi
      ;;
  esac
done
