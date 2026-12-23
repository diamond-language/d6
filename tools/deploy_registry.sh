#!/usr/bin/env bash
# Deploy the cuts registry with the deploy cut, from applications/registry/deploy.toml.
#
#   tools/deploy_registry.sh build OUT [--runtime DIR]
#   tools/deploy_registry.sh ship RELEASE
#   tools/deploy_registry.sh status | rollback | backup | check | render DIR
#   tools/deploy_registry.sh run [NAME=value...] PROGRAM ARGS...   e.g. run bin/credentials list
#
# The deploy cut and its dependencies come from this checkout's packages/, installed
# through facet's checks into a temporary directory, so the tool matches the code it
# deploys. build reads the d6 package named in deploy.toml's [binary] from --runtime (default
# ~/diamond-registry-backups/runtime; download the release's d6-lang .deb there with a
# SHA256SUMS listing its digest). ship first takes a verified offline snapshot with
# tools/fetch_registry_backup.sh (the newest one is kept) and runs
# tools/verify_registry_launch.d6 afterwards. tools/registry_needs_upgrade.d6 says whether
# a new revision needs shipping at all.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
backups=${REGISTRY_BACKUP_DIR:-$HOME/diamond-registry-backups}
host=$(sed -n 's/^host = "\(.*\)"$/\1/p' "$repo/applications/registry/deploy.toml")
case "$backups" in "$repo"/*) echo "backup directory must be outside the source tree" >&2; exit 64 ;; esac
[[ $# -gt 0 ]] || { sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 64; }

# A plain make is the debug build, and any new commit makes it replace a release build/d6.
[[ -x $repo/build/d6 ]] || make -s -C "$repo" >/dev/null
make -s -C "$repo" -o build/d6 facet >/dev/null
tool=$(mktemp -d)
trap 'rm -rf -- "$tool"' EXIT
FACET_BIN=$repo/build/facet "$repo/tools/install_local_cuts.sh" "$tool" >/dev/null
deploy() { (cd "$tool" && cuts/deploy/bin/deploy --config "$repo/applications/registry/deploy.toml" "$@"); }

case "$1" in
    build)
        args=("$@")
        [[ " ${args[*]} " == *" --runtime "* ]] || args+=(--runtime "$backups/runtime")
        deploy "${args[@]}" ;;
    ship)
        echo "== verified snapshot of the live registry"
        mkdir -p -m 700 "$backups"
        snapshot="$backups/cutbackup-$(date -u +%F-%H%M%S)-pre-ship"
        "$repo/tools/fetch_registry_backup.sh" "$snapshot" --host "$host" \
            --app /opt/diamond-registry/current/app --data /var/lib/diamond-registry
        deploy "$@"
        echo "== verify the public registry"
        (cd "$repo" && build/d6 tools/verify_registry_launch.d6 https://cuts.rolld6.codes)
        for old in "$backups"/cutbackup-*; do [[ "$old" == "$snapshot" ]] || rm -rf -- "$old"; done ;;
    *) deploy "$@" ;;
esac
