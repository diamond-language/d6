#!/bin/sh
# Runs once while the d6-ci-debian-gcc14 image is built: Debian 13's GCC 14 and the libraries.
set -eu
sh /setup/apt_seed.sh gcc-14 libc6-dev make git diffutils findutils ripgrep libssl-dev \
    libsqlite3-dev libpq-dev zlib1g-dev libmariadb-dev libcrypt-dev libffi-dev bc openssl curl procps \
    util-linux
