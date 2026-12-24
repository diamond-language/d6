#!/bin/sh
# Runs once while the d6-ci-dialects image is built (tools/ci_database_dialects.sh). The docker
# client stands in for podman, which the dialect scripts call, and reaches the host's daemon.
set -eu
sh /setup/apt_seed.sh gcc make git diffutils findutils ripgrep libssl-dev libsqlite3-dev \
    libpq-dev zlib1g-dev libmariadb-dev libcrypt-dev libffi-dev bc curl docker.io
ln -s /usr/bin/docker /usr/local/bin/podman
