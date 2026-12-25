#!/usr/bin/env bash
# off_desktop.sh COMMAND...: runs a GUI test where nobody can see it.
#
# In CI it only runs the command, which has xvfb's display. Anywhere else someone may be using
# the desktop, so the command gets a private Broadway display and no way to reach the real one:
# no X11 or Wayland display, and no session bus, because GTK asks the desktop over that bus to
# show file dialogs. Without gtk4-broadwayd the test is skipped.
set -euo pipefail

if [[ -n ${CI:-} ]]; then exec "$@"; fi

if ! command -v gtk4-broadwayd >/dev/null; then
  echo "skipped: needs gtk4-broadwayd, to keep its windows off your desktop: $*" >&2
  exit 0
fi
unset DISPLAY
export WAYLAND_DISPLAY=none DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent GDK_DEBUG=no-portals
display=$(( 40 + RANDOM % 50 ))
gtk4-broadwayd ":$display" >/dev/null 2>&1 &
broadway=$!
trap 'kill "$broadway" 2>/dev/null' EXIT
sleep 1
GDK_BACKEND=broadway BROADWAY_DISPLAY=":$display" "$@"
