#!/bin/sh
# Checks the unpacked release tarball (tools/build_portable.sh: static musl tools) in a clean
# distribution container that has only what d6 expects of any host: CA certificates, plus curl
# and bash for facet. tools/test_portable_distros.sh mounts the tarball, unpacked, read-only at
# /opt/somewhere-else, a path nothing was built at. It is POSIX sh: not every image has bash.
#
#   sh /packaging/tarball_smoke.sh VERSION
#
# It runs packaging/portable_tools_smoke.sh (d6, `d6 build`, and a facet project installed from
# the registry).
set -eu

version="${1:?usage: tarball_smoke.sh VERSION}"
prefix="/opt/somewhere-else"
PATH="$prefix/bin:$PATH"
export PATH

[ "$(d6 --version)" = "d6 $version" ]
echo "ok d6 --version"
for tool in facet d6-lsp d6-dap diamond diamond-lsp diamond-dap; do
    command -v "$tool" > /dev/null
done
[ -f "$prefix/LICENSE" ] && [ -f "$prefix/README.md" ]
echo "ok tools on PATH"

sh /packaging/portable_tools_smoke.sh

# The tarball carries no kit, so `d6 build --link` must stop with a clear message.
work="$(mktemp -d)"
printf '%s\n' 'puts("hi")' > "$work/hello.d6"
if (cd "$work" && d6 build hello.d6 --link > "$work/out" 2>&1); then
    echo "d6 build --link should fail without a kit" >&2
    exit 1
fi
grep -q "cannot locate d6 build files" "$work/out"
echo "ok d6 build --link refused"
