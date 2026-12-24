#!/bin/sh
# Runs once while the d6-ci-fedora-cross image is built: the host toolchain and qemu-user, and
# an aarch64 sysroot at /sysroot. The aarch64 rpms are downloaded and unpacked, not installed,
# so no foreign-architecture scriptlet runs.
set -eu
dnf install -y --setopt=retries=5 gcc make git diffutils findutils file bc clang lld \
    qemu-user-static openssl-devel sqlite-devel libpq-devel mariadb-connector-c-devel \
    zlib-devel libxcrypt-devel libffi-devel dnf-plugins-core cpio
mkdir /dl /sysroot
dnf download --use-host-config --releasever="$(rpm -E %fedora)" \
    --installroot=/dl --forcearch=aarch64 --resolve --alldeps --destdir=/dl/rpms \
    glibc-devel gcc libgcc openssl-devel sqlite-devel libpq-devel \
    mariadb-connector-c-devel zlib-devel libxcrypt-devel libffi-devel
cd /sysroot
for rpm in /dl/rpms/*.aarch64.rpm /dl/rpms/*.noarch.rpm; do
    [ -e "$rpm" ] || continue
    rpm2cpio "$rpm" | cpio -idmu --quiet
done
rm -rf /dl
dnf clean all
