# The portable builder image (tools/ci_images/portable_builder/), shared by
# tools/build_portable.sh and tools/musl_sysroot.sh. Source this file from the repository root,
# then call portable_builder_image: it sets PORTABLE_BUILDER_IMAGE to
# ghcr.io/diamond-language/d6-portable-builder:<recipe hash>-ARCH, pulled, or built when no image
# has that tag yet, which is the only time it downloads packages and source releases
# (tools/ci_image.sh; CI_IMAGE_PUSH=true pushes it).

source tools/ci_image.sh

# The builder image's build context: the recipe and the two pinned source
# releases, downloaded with retries (setup.sh checks their checksums).
prepare_portable_builder() {
    local context=$1 recipe=tools/ci_images/portable_builder setup=tools/ci_images/portable_builder/setup.sh
    cp "$recipe/Containerfile" "$setup" "$context/"
    local xcrypt_version xcrypt_sha256 mariadb_version
    xcrypt_version="$(sed -n "s/^xcrypt_version=//p" "$setup")"
    xcrypt_sha256="$(sed -n "s/^xcrypt_sha256=//p" "$setup")"
    mariadb_version="$(sed -n "s/^mariadb_version=//p" "$setup")"
    # GitHub release downloads need retries and an API fallback (tools/fetch_release_asset.sh).
    sh tools/fetch_release_asset.sh besser82/libxcrypt "v$xcrypt_version" \
        "libxcrypt-$xcrypt_version.tar.xz" "$context/xcrypt.tar.xz" "$xcrypt_sha256"
    curl -fsSL --retry 6 --retry-all-errors --retry-delay 10 -o "$context/mariadb.tar.gz" \
        "https://archive.mariadb.org/connector-c-$mariadb_version/mariadb-connector-c-$mariadb_version-src.tar.gz"
}

# The image tag's recipe hash (the architecture follows it).
portable_builder_key() {
    ci_image_hash tools/ci_images/portable_builder/Containerfile tools/ci_images/portable_builder/setup.sh
}

portable_builder_image() {
    ci_image d6-portable-builder "$(portable_builder_key)" prepare_portable_builder
    PORTABLE_BUILDER_IMAGE="$CI_IMAGE"
}
