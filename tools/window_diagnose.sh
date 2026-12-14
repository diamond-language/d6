#!/usr/bin/env bash
# Prints what d6-window needs from the machine it runs on, then drives the helper by hand
# with GLib's debug output on, so an abort shows its message. CI's test-window job runs it
# after the window test; run it under xvfb-run on a machine without a display.
#
#   tools/window_diagnose.sh [HELPER]   default: build/d6-window
helper="${1:-build/d6-window}"
unshare --user true && echo "user namespaces: ok" || echo "user namespaces: refused"
bwrap --unshare-user --ro-bind / / true && echo "bubblewrap: ok" || echo "bubblewrap: refused"
df -h /dev/shm | tail -1 | awk '{print "/dev/shm: " $2 " total, " $4 " free"}'
echo "display: ${DISPLAY:-none}, wayland: ${WAYLAND_DISPLAY:-none}"
{
    echo '{"op":"show"}'
    echo '{"op":"html","html":"<p>hi</p><script>d6.call(\"x\")</script>"}'
    sleep 5
    echo '{"op":"close"}'
} | G_MESSAGES_DEBUG=all timeout 20 "$helper" 2>&1 \
    | grep -v -E 'Vulkan: Loader Message|portal setting' | tail -60
echo "helper exit status: ${PIPESTATUS[1]}"
