#!/bin/sh
# Runs once while the d6-ci-window image is built. test-window builds a minimal d6 and the
# d6-window helper (GTK 4 + WebKitGTK 6.0), then opens a real window on a virtual X server.
set -eu
sh /setup/apt_seed.sh gcc libc6-dev make git diffutils findutils libcrypt-dev pkg-config \
    libwebkitgtk-6.0-dev xvfb xauth dbus-x11
