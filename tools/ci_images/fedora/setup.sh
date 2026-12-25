#!/bin/sh
# Runs once while the d6-ci-fedora image is built: everything the Fedora test-all jobs need.
set -eu
dnf install -y --setopt=retries=5 gcc clang make git diffutils findutils ripgrep compiler-rt \
    libasan libubsan libtsan openssl-devel sqlite-devel zlib-devel \
    libxcrypt-devel libffi-devel bc nmap-ncat openssl nodejs redis tzdata
dnf clean all
