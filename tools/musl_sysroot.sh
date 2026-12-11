#!/usr/bin/env bash
# Writes a musl sysroot for a static kit (make aot-kit-cross ... STATIC=1) into a new
# directory: the file tree of the portable builder image (tools/ci_images/portable_builder/).
# That image is Alpine with musl, OpenSSL, SQLite, libpq, zlib and libucontext as static
# archives, plus MariaDB Connector/C (with its authentication plugins linked in) and
# libxcrypt built from pinned sources in /opt, so a kit built against it leaves nothing out.
#
#   tools/musl_sysroot.sh DESTINATION
#
# The sysroot is for this machine's architecture (uname -m), the one the image is pulled or
# built for. DESTINATION must not exist. Needs podman or docker; PORTABLE_BUILDER names
# another image, as for tools/build_portable.sh.
set -euo pipefail
cd "$(dirname "$0")/.."

[[ $# == 1 ]] || { echo "usage: $0 DESTINATION" >&2; exit 64; }
destination=$1
[[ ! -e "$destination" ]] || { echo "musl_sysroot: $destination already exists" >&2; exit 1; }

builder="${PORTABLE_BUILDER:-}"
if [[ -z "$builder" ]]; then
    # The same image, and the same way of getting it, as tools/build_portable.sh.
    source tools/build_portable_builder.sh
    portable_builder_image
    builder="$PORTABLE_BUILDER_IMAGE"
fi
engine="${CI_IMAGE_ENGINE:-$(command -v podman || command -v docker || true)}"

# A stopped container's file system, exported and unpacked. What /dev, /proc and /sys hold
# can't be made without root, and a sysroot needs none of it, so their contents are left out
# (--anchored, so usr/include/sys stays).
container="$("$engine" create "$builder" true)"
trap '"$engine" rm -f "$container" > /dev/null' EXIT
mkdir -p "$destination"
"$engine" export "$container" |
    tar -x -C "$destination" --no-same-owner --no-same-permissions \
        --anchored --exclude='dev/*' --exclude='proc/*' --exclude='sys/*'
chmod -R u+rwX "$destination"
echo "musl_sysroot: wrote $destination from $builder"
