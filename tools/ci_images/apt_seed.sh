#!/bin/sh
# Installs Debian or Ubuntu packages while a CI image is built (tools/ci_images.sh copies it
# into each apt-based image's build context, beside tools/ci_apt.sh). Images are built only
# when a recipe changes, but that build should not fail because one distribution's mirror is
# down: after tools/ci_apt.sh's own retries, it switches the sources to the kernel.org mirror
# and tries again (plain http: stock images have no CA certificates, and apt checks
# signatures itself). arm64 Ubuntu (ports.ubuntu.com) has no kernel.org mirror. The package
# lists are removed afterwards, so the image holds no stale indexes.
#
#   sh apt_seed.sh PACKAGE...
set -eu
here=$(dirname "$0")
if ! sh "$here/ci_apt.sh" "$@"; then
    echo "apt_seed: the distribution's mirror failed; retrying from mirrors.edge.kernel.org" >&2
    for sources in /etc/apt/sources.list.d/*.sources /etc/apt/sources.list; do
        [ -f "$sources" ] || continue
        sed -i -e 's|http://archive.ubuntu.com/ubuntu|http://mirrors.edge.kernel.org/ubuntu|g' \
            -e 's|http://security.ubuntu.com/ubuntu|http://mirrors.edge.kernel.org/ubuntu|g' \
            -e 's|http://deb.debian.org/debian|http://mirrors.edge.kernel.org/debian|g' "$sources"
    done
    sh "$here/ci_apt.sh" "$@"
fi
rm -rf /var/lib/apt/lists/*
