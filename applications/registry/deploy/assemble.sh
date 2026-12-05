#!/usr/bin/env bash
# Lay out the registry app in OUT: its files and every cut in packages/, installed through
# facet's checks. Run from the repository root. tools/build_registry_vm.sh and the deploy
# cut's build both use it, and tools/registry_needs_upgrade.d6 reads the file list from
# the cp line below, so keep that list on one line.
#
#   applications/registry/deploy/assemble.sh OUT
set -euo pipefail
[[ $# == 1 ]] || { echo "usage: applications/registry/deploy/assemble.sh OUT" >&2; exit 64; }
out=$1
mkdir -p "$out"
cp applications/registry/{app.d6,catalog.d6,catalog.html,catalog.js,catalog.css,cut.html,cut.js,markdown.js,credentials.d6,scrub.d6,backup.d6,monitor.d6} "$out/"
FACET_BIN=${FACET_BIN:-$(command -v facet)} tools/install_local_cuts.sh "$out"
