#!/usr/bin/env bash
# Checks out every repository in applications/registry/external-cuts.json at its pinned commit,
# under build/external-cuts (or EXTERNAL_CUTS_DIR), for the docs site and the doc example checks.
# A checkout already at the right commit is left alone.
#
#   tools/fetch_external_cuts.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
base="${EXTERNAL_CUTS_DIR:-$root/build/external-cuts}"
d6="${DIAMOND_BIN:-$root/build/d6}"
mkdir -p "$base"
"$d6" "$root/tools/list_external_cuts.d6" |
    while read -r name url ref; do
        checkout="$base/$name"
        if [[ -d $checkout/.git ]] && [[ $(git -C "$checkout" rev-parse HEAD) == "$ref" ]]; then
            continue
        fi
        rm -rf -- "$checkout"
        git init -q "$checkout"
        git -C "$checkout" fetch -q --depth 1 "$url" "$ref"
        git -C "$checkout" checkout -q FETCH_HEAD
        echo "fetched $name at ${ref:0:12}"
    done
