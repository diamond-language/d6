#!/bin/sh
# Runs once while the d6-ci-ubuntu image is built: everything the Ubuntu CI jobs need.
set -eu
sh /setup/apt_seed.sh gcc libc6-dev clang make git diffutils findutils ripgrep libssl-dev \
    libsqlite3-dev libpq-dev zlib1g-dev libmariadb-dev libcrypt-dev bc netcat-openbsd openssl \
    curl util-linux procps nodejs redis-server nginx ca-certificates tzdata libffi-dev pkg-config
