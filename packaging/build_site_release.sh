#!/usr/bin/env bash
# Build the curated docs with the same runtime shipped in the package release.
#
# Run from the release tag, or for a docs refresh from a later commit that adds only documentation
# to the tag (tools/docs_only_change.d6): RUNTIME_REVISION is then the tag and DOCS_REVISION the
# commit. See docs/site-release.md.
set -euo pipefail

if [[ $# != 2 || ! $1 =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "usage: $0 vX.Y.Z RUNTIME_TARBALL" >&2
    exit 64
fi
version=${1#v}
archive=$(realpath "$2")
cd "$(dirname "$0")/.."
source_revision=$(git -c safe.directory="$PWD" rev-parse HEAD)
source_version=$(sed -n 's/.*DIAMOND_VERSION\[\] = "\(.*\)";/\1/p' src/main.c)
if [[ $source_version != "$version" ]]; then
    echo "site release tag $1 does not match src/main.c ($source_version)" >&2
    exit 1
fi
# Fail before compiling if the Getting Started examples still name old packages: Ubuntu 26.04
# (x86-64 and ARM), Debian 13, and Fedora 45 (x86-64 and ARM).
guide=docs/getting-started.md
if [[ $(grep -Ec "Downloads/d6-lang[-_]${version//./\\.}-1[_.]" "$guide") != 5 ||
      $(grep -Ec 'Downloads/d6-lang[-_]' "$guide") != 5 ]] ||
   ! grep -Fq "d6 --version     # d6 $version" "$guide"; then
    echo "update the package examples and d6 --version in $guide for $version" >&2
    exit 1
fi

runtime=$(mktemp -d)
mkdir -p build
site_build=$(mktemp -d build/site-docs.XXXXXXXX)
trap 'rm -rf "$runtime" "$site_build"' EXIT
tar -xzf "$archive" --strip-components=1 -C "$runtime"
test "$("$runtime/bin/d6" --version)" = "d6 $version"

# A docs refresh builds a later commit with the released runtime; everything it adds must be docs.
runtime_revision=$source_revision
tag_revision=$(git -c safe.directory="$PWD" rev-parse -q --verify "refs/tags/$1^{commit}" || true)
if [[ -n $tag_revision && $tag_revision != "$source_revision" ]]; then
    if ! git -c safe.directory="$PWD" merge-base --is-ancestor "$tag_revision" "$source_revision"; then
        echo "HEAD does not contain $1; build a docs refresh from a branch of the tag" >&2
        exit 1
    fi
    if ! "$runtime/bin/d6" tools/docs_only_change.d6 "$tag_revision" "$source_revision"; then
        echo "HEAD changes more than documentation since $1" >&2
        exit 1
    fi
    runtime_revision=$tag_revision
    # The homepage keeps the release's browser module, and a local build of it need not match
    # CI's byte for byte, so the artifact carries the release's files.
    if [[ -z ${BROWSER_MODULE_FROM:-} || ! -f $BROWSER_MODULE_FROM/diamond.wasm || ! -f $BROWSER_MODULE_FROM/diamond-wasm.js ]]; then
        echo "a docs refresh needs BROWSER_MODULE_FROM: the release's site artifact (docs/site-release.md)" >&2
        exit 1
    fi
fi

# Build WASM first: the host compiler produces its embedded prelude. The docs
# then use the packaged runtime via a separate make target path.
make -j4 MINIMAL=1 build/compiled_prelude.bin
JOBS=4 make test-wasm
FACET_BIN="$runtime/bin/facet" bash tools/install_local_cuts.sh .
ln -s "$runtime/bin/d6" "$site_build/diamond"
DIAMOND_BIN="$runtime/bin/d6" make -o "$site_build/diamond" BUILD_DIR="$site_build" test-docs test-docsite

output="build/site-release-$version"
mkdir -p "$output"
tar -C "$site_build/docsite" -czf "$output/docs.tar.gz" .
if [[ $runtime_revision == "$source_revision" ]]; then
    cp build/wasm/diamond.wasm wasm/web/diamond-wasm.js "$output/"
else
    cp "$BROWSER_MODULE_FROM/diamond.wasm" "$BROWSER_MODULE_FROM/diamond-wasm.js" "$output/"
fi
printf '%s\n' "$version" > "$output/RELEASE"
printf '%s\n' "$runtime_revision" > "$output/RUNTIME_REVISION"
printf '%s\n' "$source_revision" > "$output/DOCS_REVISION"
(cd "$output" && sha256sum docs.tar.gz diamond.wasm diamond-wasm.js RELEASE RUNTIME_REVISION DOCS_REVISION > SHA256SUMS)
