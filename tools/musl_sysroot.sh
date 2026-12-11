#!/usr/bin/env bash
# Writes a musl sysroot for a static kit (make aot-kit-cross ... STATIC=1) into a new
# directory: the file tree of the portable builder image (tools/ci_images/portable_builder/).
# That image is Alpine with musl, OpenSSL, SQLite, libpq, zlib and libucontext as static
# archives, plus MariaDB Connector/C (with its authentication plugins linked in) and
# libxcrypt built from pinned sources in /opt, so a kit built against it leaves nothing out.
#
#   tools/musl_sysroot.sh [--arch ARCH] DESTINATION
#
# ARCH is x86_64 or aarch64, by default this machine's (uname -m). For this machine's
# architecture the image is pulled, or built when no image has its tag yet, as for
# tools/build_portable.sh. For another architecture it is only pulled: CI pushes both, and
# nothing in it is run, so no emulator is needed. DESTINATION must not exist. Needs podman or
# docker; PORTABLE_BUILDER names another image.
set -euo pipefail
cd "$(dirname "$0")/.."

usage() { echo "usage: $0 [--arch x86_64|aarch64] DESTINATION" >&2; exit 64; }
arch="$(uname -m)"
if [[ "${1:-}" == --arch ]]; then
    [[ $# -ge 2 ]] || usage
    arch=$2
    shift 2
fi
[[ $# == 1 ]] || usage
case "$arch" in
    x86_64) platform=linux/amd64 ;;
    aarch64) platform=linux/arm64 ;;
    *) echo "musl_sysroot: no builder image for $arch (x86_64 or aarch64)" >&2; exit 64 ;;
esac
destination=$1
[[ ! -e "$destination" ]] || { echo "musl_sysroot: $destination already exists" >&2; exit 1; }

source tools/build_portable_builder.sh
engine="${CI_IMAGE_ENGINE:-$(command -v podman || command -v docker || true)}"
builder="${PORTABLE_BUILDER:-}"
if [[ -z "$builder" && "$arch" == "$(uname -m)" ]]; then
    # The same image, and the same way of getting it, as tools/build_portable.sh.
    portable_builder_image
    builder="$PORTABLE_BUILDER_IMAGE"
elif [[ -z "$builder" ]]; then
    builder="ghcr.io/diamond-language/d6-portable-builder:$(portable_builder_key)-$arch"
    "$engine" image inspect "$builder" > /dev/null 2>&1 ||
        "$engine" pull -q --platform "$platform" "$builder" > /dev/null || {
            echo "musl_sysroot: can't pull $builder; build it on an $arch machine (tools/build_portable.sh)" >&2
            exit 1
        }
fi

# A stopped container's file system, exported and unpacked. What /dev, /proc and /sys hold
# can't be made without root, and a sysroot needs none of it, so their contents are left out
# (--anchored, so usr/include/sys stays).
container="$("$engine" create --platform "$platform" "$builder" true)"
trap '"$engine" rm -f "$container" > /dev/null' EXIT
mkdir -p "$destination"
"$engine" export "$container" |
    tar -x -C "$destination" --no-same-owner --no-same-permissions \
        --anchored --exclude='dev/*' --exclude='proc/*' --exclude='sys/*'
chmod -R u+rwX "$destination"
echo "musl_sysroot: wrote $destination from $builder"
