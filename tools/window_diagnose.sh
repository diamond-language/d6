#!/usr/bin/env bash
# Prints what d6-window needs from the machine it runs on, then drives the helper by hand
# with GLib's debug output on, so an abort shows its message. CI's test-window job runs it
# after the window test; run it under xvfb-run on a machine without a display.
#
#   tools/window_diagnose.sh [HELPER]   default: build/d6-window
helper="${1:-build/d6-window}"
unshare --user true && echo "user namespaces: ok" || echo "user namespaces: refused"
bwrap --unshare-user --ro-bind / / true && echo "bubblewrap: ok" || echo "bubblewrap: refused"
# WebKit's sandbox asks for more than a user namespace: try each piece alone.
for extra in --unshare-pid --unshare-net --unshare-ipc --unshare-uts --unshare-cgroup-try "--proc /proc" "--unshare-pid --proc /proc"; do
    # shellcheck disable=SC2086
    bwrap --unshare-user $extra --ro-bind / / --dev /dev true 2>/dev/null \
        && echo "bubblewrap $extra: ok" || echo "bubblewrap $extra: refused"
done
# Run as root, bubblewrap skips the user namespace and needs CAP_SYS_ADMIN instead.
bwrap --unshare-pid --ro-bind / / --dev /dev true 2>/dev/null \
    && echo "bubblewrap as $(id -un), no user namespace: ok" \
    || echo "bubblewrap as $(id -un), no user namespace: refused"
df -h /dev/shm | tail -1 | awk '{print "/dev/shm: " $2 " total, " $4 " free"}'
echo "display: ${DISPLAY:-none}, wayland: ${WAYLAND_DISPLAY:-none}"
{
    echo '{"op":"show"}'
    echo '{"op":"html","html":"<p>hi</p><script>d6.call(\"x\")</script>"}'
    sleep 5
    echo '{"op":"close"}'
} | G_MESSAGES_DEBUG=all "$(dirname "$0")/off_desktop.sh" timeout 20 "$helper" 2>&1 \
    | grep -v -E 'Vulkan: Loader Message|portal setting' | tail -60
echo "helper exit status: ${PIPESTATUS[1]}"
