#!/usr/bin/env bash
# Builds a package in one container and installs it into a fresh container of
# the same distribution, then runs packaging/smoke_test.sh there. The second
# container starts with none of the build dependencies.
#
#   bash packaging/ci.sh deb|rpm [IMAGE]
#   bash packaging/ci.sh tar
#
# `tar` builds the release tarball in ubuntu:26.04 like the .deb, then unpacks it in clean
# Ubuntu, Fedora (44 with OpenSSL 3, 45 with OpenSSL 4) and Arch (x86-64 only) containers that have only
# the runtime libraries and what `d6 build` needs, and runs packaging/tarball_smoke.sh there.
# None of them has OpenSSL's development package: the tarball and its kit carry OpenSSL.
#
# No step installs from a distribution mirror. Every container runs a seeded
# image from ghcr.io (tools/ci_image.sh): pulled when it exists, else built
# once and pushed when CI_IMAGE_PUSH=true. The image key hashes the base image
# and the setup script, so a changed list of packages gets a new image.
# - Build images hold the build dependencies.
# - Install images are the distribution plus every Depends/Requires,
#   Recommends and Suggests the built package declares, read from the package itself
#   (Suggests holds what `d6 build --link` needs, which the smoke test exercises).
#   The install step then runs with no package lists (apt) or repositories
#   (dnf), so the package must install from what it declares: a dependency it
#   leaves out is missing from the image too, and the install fails.
#
# Defaults: ubuntu:26.04 for deb, fedora:44 for rpm (the release also builds .debs in debian:13
# and ubuntu:24.04, and an .rpm in fedora:45). CONTAINER selects the runtime (default podman, else docker).
# Packages land in build/packages/FORMAT (one directory each: on a CI runner
# the container may write them as root, so a later run in the same job could
# not clear the other format's files).
set -euo pipefail

format="${1:-}"
case "$format" in
    deb) image="${2:-ubuntu:26.04}" ;;
    rpm) image="${2:-fedora:44}" ;;
    tar) image=ubuntu:26.04 ;;
    *) echo "usage: packaging/ci.sh deb|rpm [IMAGE] | tar" >&2; exit 64 ;;
esac
repo="$(cd "$(dirname "$0")/.." && pwd)"
runtime="${CONTAINER:-$(command -v podman || command -v docker || true)}"
if [[ -z "$runtime" ]]; then
    echo "packaging/ci.sh: needs podman or docker" >&2
    exit 1
fi
# tools/ci_image.sh builds and pulls with the same runtime the containers run on.
export CI_IMAGE_ENGINE="$runtime"
source "$repo/tools/ci_image.sh"
version="$(sed -n 's/.*DIAMOND_VERSION\[\] = "\(.*\)";/\1/p' "$repo/src/main.c")"

# seed NAME BASE SCRIPT: sets CI_IMAGE to BASE with SCRIPT run once at build time.
seed() {
    seed_base=$2
    seed_script=$3
    local key
    key="$(basename "$seed_base" | tr ':' '-')-$(printf '%s\n%s\n' "$seed_base" "$seed_script" |
        cat - "$repo/tools/ci_apt.sh" "$repo/tools/ci_images/apt_seed.sh" | sha256sum | cut -c1-16)"
    ci_image "$1" "$key" prepare_seed
}
# The context also carries the apt helpers, which fall back to another mirror (tools/ci_images/apt_seed.sh).
prepare_seed() {
    cp "$repo/tools/ci_apt.sh" "$repo/tools/ci_images/apt_seed.sh" "$1/"
    printf 'set -e\n%s\n' "$seed_script" > "$1/setup.sh"
    printf '%s\n' "FROM $seed_base" \
        "LABEL org.opencontainers.image.source=https://github.com/diamond-language/d6" \
        "COPY . /setup/" "RUN sh /setup/setup.sh && rm -rf /setup" > "$1/Containerfile"
}

apt_install='sh /setup/apt_seed.sh'
if [[ "$format" == deb || "$format" == tar ]]; then
    build_deps="$apt_install gcc make git dpkg-dev libssl-dev libsqlite3-dev libpq-dev zlib1g-dev libmariadb-dev libcrypt-dev libzstd-dev"
    # d6-lang-window (packaging/build.sh) needs the WebKitGTK headers; the tarball has no helper.
    [[ "$format" == deb ]] && build_deps="$build_deps pkg-config libwebkitgtk-6.0-dev"
    # The static OpenSSL link (the tarball, built on 26.04) needs libjitterentropy, which
    # Debian 13 and Ubuntu 24.04 don't package. Ubuntu 24.04's gcc is 13; d6 needs gcc-14.
    case "$image" in
        ubuntu:26.04) build_deps="$build_deps libjitterentropy3-dev" ;;
        ubuntu:24.04) build_deps="$build_deps gcc-14" ;;
    esac
else
    build_deps='dnf install -y gcc make git rpm-build openssl-devel sqlite-devel libpq-devel mariadb-connector-c-devel libxcrypt-devel zlib-devel pkgconf webkitgtk6.0-devel && dnf clean all'
fi
seed d6-package-build "$image" "$build_deps"
build_image="$CI_IMAGE"

out="$repo/build/packages/$format"
rm -rf "$out"
mkdir -p "$out"
# Build from a copy so the clean build cannot touch the checkout's own build
# outputs (build/, reginold's objects).
"$runtime" run --rm --security-opt label=disable -v "$repo:/src:ro" -v "$out:/out" "$build_image" \
    bash -c "set -e; mkdir /work
        tar -C /src --exclude=./build --exclude='./reginold/*.o' --exclude='./reginold/*.a' -cf - . | tar -C /work -xf -
        bash /work/packaging/build.sh $format /out"

if [[ "$format" == tar ]]; then
    images="ubuntu:26.04 fedora:44 fedora:45"
    # Arch publishes no arm64 image, so it is checked on x86-64 only.
    [[ "$(uname -m)" == x86_64 ]] && images="$images archlinux:latest"
    for smoke_image in $images; do
        case "$smoke_image" in
            ubuntu:*) setup="$apt_install ca-certificates curl git gcc libc6-dev libsqlite3-dev libpq-dev libmariadb-dev libcrypt-dev zlib1g-dev" ;;
            fedora:*) setup='dnf install -y curl git gcc glibc-devel sqlite-devel libpq-devel mariadb-connector-c-devel libxcrypt-devel zlib-devel && dnf clean all' ;;
            archlinux:*) setup='pacman -Syu --noconfirm curl git gcc sqlite postgresql-libs mariadb-libs libxcrypt zlib && pacman -Scc --noconfirm' ;;
        esac
        seed d6-tarball-smoke "$smoke_image" "$setup"
        "$runtime" run --rm --security-opt label=disable -v "$out:/packages:ro" -v "$repo/packaging:/packaging:ro" \
            -v "$repo/packaging/portable_smoke.d6:/smoke.d6:ro" "$CI_IMAGE" \
            bash -c "set -e; sh /packaging/tarball_smoke.sh $version"
        echo "tarball smoke passed on $smoke_image"
    done
    exit 0
fi

# Until 0.22.0 the package was called diamond-lang. Installing d6-lang over the
# last release under that name must replace it, not sit beside it. Only the
# default images on x86-64 match those release files: 0.22.0 had no arm64 build.
# The release file is fetched here, with retries and an API fallback
# (tools/fetch_release_asset.sh), and mounted read-only at /former.
former="$repo/build/packages/former"
former_file=""
if [[ "$(uname -m)" == x86_64 && "$format" == deb && "$image" == ubuntu:26.04 ]]; then
    former_file=diamond-lang_0.22.0-1_amd64.deb
elif [[ "$(uname -m)" == x86_64 && "$format" == rpm && "$image" == fedora:44 ]]; then
    former_file=diamond-lang-0.22.0-1.fc44.x86_64.rpm
fi
rm -rf "$former"
mkdir -p "$former"
[[ -z "$former_file" ]] || sh "$repo/tools/fetch_release_asset.sh" diamond-language/d6 v0.22.0 "$former_file" "$former/$former_file"

# The dependencies the packages declare, one installable name per line, read in the build image
# (it has dpkg-deb or rpm). For a .deb: the first of each `a | b` choice, without version bounds.
# For an .rpm: its requirements as dnf takes them (sonames and paths included), less rpmlib().
if [[ "$format" == deb ]]; then
    list_deps='for f in /packages/*.deb /former/*.deb; do [ -e "$f" ] || continue
        dpkg-deb -f "$f" Depends Recommends Suggests; done | sed "s/^[A-Za-z-]*: //" | tr "," "\n" |
        sed "s/|.*//; s/(.*)//; s/[[:space:]]//g" | grep -v "^diamond-lang$\|^d6-lang$\|^$" | sort -u'
else
    list_deps='for f in /packages/*.rpm /former/*.rpm; do [ -e "$f" ] || continue
        rpm -qp --requires --recommends --suggests "$f"; done | grep -v "^rpmlib(" | sed "s/ [<>=].*//" |
        grep -v "^diamond-lang$\|^d6-lang$\|^$" | sort -u'
fi
deps="$("$runtime" run --rm --security-opt label=disable -v "$out:/packages:ro" -v "$former:/former:ro" "$build_image" \
    sh -c "$list_deps" | sed "s/.*/'&'/" | tr '\n' ' ')"
if [[ "$format" == deb ]]; then
    install_deps="$apt_install $deps"
    install_from() { echo "DEBIAN_FRONTEND=noninteractive apt-get install -y --install-recommends $1"; }
    former_gone='! dpkg-query -W -f="\${Status}" diamond-lang 2>/dev/null | grep -q "ok installed"'
else
    install_deps="dnf upgrade -y && dnf install -y $deps && dnf clean all"
    install_from() { echo "dnf install -y --disablerepo='*' --setopt=install_weak_deps=True $1"; }
    former_gone='! rpm -q diamond-lang'
fi
seed d6-package-install "$image" "$install_deps"
install_image="$CI_IMAGE"
package_glob=$([[ "$format" == deb ]] && echo '/packages/d6-lang_*.deb' || echo '/packages/d6-lang-*.rpm')

"$runtime" run --rm --security-opt label=disable -v "$out:/packages:ro" -v "$repo/packaging:/packaging:ro" "$install_image" \
    bash -c "set -e; $(install_from "$package_glob") >/dev/null; bash /packaging/smoke_test.sh $version"

# d6-lang-window installs beside d6-lang from what it declares (the install image holds its
# dependencies too: list_deps reads every package built), and the helper starts.
window_glob=$([[ "$format" == deb ]] && echo '/packages/d6-lang-window_*.deb' || echo '/packages/d6-lang-window-*.rpm')
"$runtime" run --rm --security-opt label=disable -v "$out:/packages:ro" "$install_image" \
    bash -c "set -e; $(install_from "$package_glob $window_glob") >/dev/null
        [ \"\$(readlink -f \"\$(command -v d6-window)\")\" = /usr/bin/d6-window ]
        d6-window --version
        [ ! -e /usr/bin/diamond-window ]
        echo 'window package smoke test passed'"

[[ -n "$former_file" ]] || exit 0
"$runtime" run --rm --security-opt label=disable -v "$out:/packages:ro" -v "$repo/packaging:/packaging:ro" -v "$former:/former:ro" "$install_image" \
    bash -c "set -e; $(install_from "/former/$former_file") >/dev/null; $(install_from "$package_glob") >/dev/null; $former_gone
        bash /packaging/smoke_test.sh $version; echo 'replaced diamond-lang 0.22.0'"
