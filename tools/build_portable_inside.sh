#!/bin/sh
# The container half of tools/build_portable.sh: builds the tools in the
# builder image (tools/ci_images/portable_builder/Containerfile), which already holds the
# packages and the static libraries in /opt. Runs as root.
set -eu

mkdir /work
tar -xf /in/source.tar -C /work
cd /work

# The baseline ISA: the binary has to run on any CPU of its architecture.
case "$ARCH" in
    x86_64) march="-march=x86-64" ;;
    *) march="" ;;
esac

# libpq's static archive needs its two helper archives; musl implements no
# ucontext, which libucontext supplies. facet, diamond-lsp and diamond-dap
# compile and link in one step with CFLAGS_DEBUG (as packaging/build.sh does),
# so their static flags ride there. Two runs, as there: `release` drives its
# own sub-make, which races with the tool targets in one parallel make.
static_libs="-L/opt/xcrypt/lib -L/opt/mariadb/lib/mariadb"
set -- CC=gcc \
    CPPFLAGS_EXTRA="-I/opt/xcrypt/include -I/opt/mariadb/include/mariadb" \
    LDFLAGS_EXTRA="-static $static_libs" \
    LDLIBS_EXTRA="-lpgcommon_shlib -lpgport_shlib -lucontext" \
    FFI_BUILTIN=1 \
    CFLAGS_DEBUG="-O2 -DNDEBUG $march -static $static_libs"
# A release tarball reports exactly its version, never a git revision (tools/version_suffix.sh).
export D6_VERSION_SUFFIX=
make -j"$JOBS" "$@" CFLAGS_RELEASE="-O3 -DNDEBUG $march" release
make -j"$JOBS" "$@" facet lsp dap

# The release tarball's layout, the same as the glibc tarball it replaced: one top-level
# directory holding bin/ (the four tools, and the former diamond names as links), LICENSE and
# README.md. mise and packaging/build_site_release.sh run bin/d6 from it. There is no
# lib/diamond/aot kit: a static d6's `d6 build` only appends.
version="$(build/d6 --version | cut -d' ' -f2)"
root="d6-$version-linux-$ARCH"
dir="/out/$root"
rm -rf "$dir"
mkdir -p "$dir/bin"
cp build/d6 build/facet build/d6-lsp build/d6-dap "$dir/bin/"
strip "$dir"/bin/*
for tool in "$dir"/bin/*; do
    if ! file "$tool" | grep -q "static"; then
        echo "build_portable: $tool is not statically linked" >&2
        exit 1
    fi
done
ln -s d6 "$dir/bin/diamond"
ln -s d6-lsp "$dir/bin/diamond-lsp"
ln -s d6-dap "$dir/bin/diamond-dap"
cp LICENSE README.md "$dir/"
tar -czf "/out/$root.tar.gz" -C /out --owner=0 --group=0 "$root"
