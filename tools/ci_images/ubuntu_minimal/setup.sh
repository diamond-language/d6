#!/bin/sh
# Runs once while the d6-ci-ubuntu-minimal image is built. test-minimal checks the build with
# no optional libraries, so this image holds only the compiler and the tools make needs.
set -eu
sh /setup/apt_seed.sh gcc libc6-dev make git diffutils findutils libcrypt-dev bc curl util-linux
