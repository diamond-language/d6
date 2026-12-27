#!/bin/sh
# Runs once while the builder image is built (tools/ci_images/portable_builder/Containerfile).
# build_portable.sh downloads the source release, which is checked
# against the checksum here before the image build starts.
set -eu
jobs="$(nproc)"

apk add --no-cache bash make gcc musl-dev linux-headers git \
    openssl-dev openssl-libs-static sqlite-dev sqlite-static zlib-dev zlib-static \
    libucontext-dev libgcc file tar perl xz >/dev/null

# musl's crypt() has no bcrypt and Alpine packages no libxcrypt, so build
# libxcrypt's static library from a pinned, checksummed release (its
# configure needs Perl; nothing of it reaches the binary but libcrypt.a).
xcrypt_version=4.5.2
xcrypt_sha256=71513a31c01a428bccd5367a32fd95f115d6dac50fb5b60c779d5c7942aec071
echo "$xcrypt_sha256  /setup/xcrypt.tar.xz" | sha256sum -c - >/dev/null
mkdir /tmp/xcrypt
tar -xJf /setup/xcrypt.tar.xz -C /tmp/xcrypt --strip-components=1
(cd /tmp/xcrypt && ./configure --quiet --prefix=/opt/xcrypt --disable-shared --enable-static \
    --disable-obsolete-api && make -j"$jobs" >/dev/null && make install >/dev/null)

rm -rf /tmp/xcrypt
