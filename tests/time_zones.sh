#!/usr/bin/env bash
# tests/time_zones.sh ZONED_BINARY PLAIN_BINARY: named time zones (`make TZ=1`).
# ZONED_BINARY was built with TZ=1 and must match tests/time_zones/zones.expected;
# PLAIN_BINARY was built without it and must refuse with the "not available" error.
set -uo pipefail
zoned="$1"; plain="$2"
here="$(cd "$(dirname "$0")" && pwd)"
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
fail=0

if [[ ! -f /usr/share/zoneinfo/America/New_York && -z "${TZDIR:-}" ]]; then
    echo "time zones: no zoneinfo files (install tzdata)" >&2; exit 1
fi

"$zoned" "$here/time_zones/zones.d6" > "$work/out" 2>&1
if ! diff -u "$here/time_zones/zones.expected" "$work/out"; then
    echo "time zones: TZ=1 output differs" >&2; fail=1
fi

# TZDIR names the zoneinfo directory; one without the zone makes it unknown.
TZDIR="$work" "$zoned" -e 'Time.utc(2026, 1, 1, 0, 0, 0).in_zone("Europe/Paris")' > "$work/tzdir" 2>&1
if ! grep -qF "unknown time zone 'Europe/Paris'" "$work/tzdir"; then
    echo "time zones: TZDIR was not used:" >&2; cat "$work/tzdir" >&2; fail=1
fi

# A file that is not TZif is not a zone.
printf 'not a zone\n' > "$work/Fake"
TZDIR="$work" "$zoned" -e 'Time.utc(2026, 1, 1, 0, 0, 0).in_zone("Fake")' > "$work/fake" 2>&1
if ! grep -qF "unknown time zone 'Fake'" "$work/fake"; then
    echo "time zones: a non-TZif file was accepted:" >&2; cat "$work/fake" >&2; fail=1
fi

for call in 'Time.utc(2026, 1, 1, 0, 0, 0).in_zone("Europe/Paris")' \
            'Time.zoned("Europe/Paris", 2026, 1, 1, 0, 0, 0)'; do
    "$plain" -e "$call" > "$work/plain" 2>&1
    if ! grep -qF "named time zones are not available in this build of d6 (build it with \`make TZ=1\`)" "$work/plain"; then
        echo "time zones: the plain build did not refuse $call:" >&2; cat "$work/plain" >&2; fail=1
    fi
done

[[ $fail == 0 ]] && echo "time zone tests passed"
exit $fail
