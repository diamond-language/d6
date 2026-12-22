#!/usr/bin/env bash
# Seed reproducibility and failure checks; no network or credentials.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
diamond="${DIAMOND_BIN:-$root/build/d6}"
tool="$root/tools/prepare_registry_seed.d6"
expected="$root/docs/registry-launch-inventory.json"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

prepare() { # DESTINATION [options]: prints stderr, returns the tool's status
    "$diamond" "$tool" "$@" 2>&1 >/dev/null
}

prepare "$work/first" --expect "$expected"
prepare "$work/second" --expect "$expected"
diff -r "$work/first" "$work/second" > /dev/null

# An existing destination is rejected and left alone.
saved="$(cat "$work/first/inventory.json")"
if prepare "$work/first" > /dev/null; then echo "an existing destination was overwritten" >&2; exit 1; fi
[[ "$(cat "$work/first/inventory.json")" == "$saved" ]]

# A reviewed inventory that differs is rejected, and no directory is left behind.
awk 'BEGIN { done = 0 } !done && /"sha256":/ { sub(/"sha256": "[0-9a-f]+"/, "\"sha256\": \"0000000000000000000000000000000000000000000000000000000000000000\""); done = 1 } { print }' \
    "$work/first/inventory.json" > "$work/changed.json"
if prepare "$work/failed" --expect "$work/changed.json" > /dev/null; then echo "a changed inventory was accepted" >&2; exit 1; fi
[[ ! -e "$work/failed" ]]

# A selection naming only a cut that has dependencies fails on the missing dependency.
registry_version="$("$diamond" -e "puts(JSON.parse(File.read(\"$root/applications/registry/launch-cuts.json\"))[\"registry\"]); exit(0)")"
printf '{"registry": "%s"}\n' "$registry_version" > "$work/selection.json"
message="$(prepare "$work/failed" --selection "$work/selection.json" || true)"
[[ "$message" == *"dependency missing"* ]] || { echo "unexpected: $message" >&2; exit 1; }
[[ ! -e "$work/failed" ]]

# With --external naming an inventory that publishes its dependencies, the same selection
# seeds just that cut, as for cuts from another repository.
prepare "$work/external" --selection "$work/selection.json" --external "$expected" > /dev/null
[[ "$(command grep -c '"name":' "$work/external/inventory.json")" == 1 ]] || { echo "--external seeded more than the selection" >&2; exit 1; }

# A selection naming a version that is not the one in the tree fails on identity.
printf '{"registry": "99.0.0"}\n' > "$work/selection.json"
message="$(prepare "$work/failed" --selection "$work/selection.json" || true)"
[[ "$message" == *"identity changed"* ]] || { echo "unexpected: $message" >&2; exit 1; }
[[ ! -e "$work/failed" ]]

# A docs-only change keeps the published archive; a code change needs a version bump.
mkdir "$work/packages"
cp -R "$root/packages/toml" "$work/packages/toml"
toml_version="$("$diamond" -e "puts(JSON.parse(File.read(\"$work/packages/toml/Cutfile\"))[\"version\"]); exit(0)")"
printf '{"toml": "%s"}\n' "$toml_version" > "$work/toml.json"
prepare_toml() { # DESTINATION BASELINE: like prepare, for the copied toml cut
    prepare "$1" --selection "$work/toml.json" --packages "$work/packages" --baseline "$2"
}
prepare_toml "$work/published" /nonexistent
printf '\nMore docs.\n' >> "$work/packages/toml/README.md"
sed -i 's|^## Reads and writes TOML 1.0 configuration files.|## Reads and writes TOML 1.0 files.\n## (A new doc line.)|' "$work/packages/toml/lib/toml.d6"
prepare_toml "$work/docs" "$work/published/inventory.json"
"$diamond" -e '
published = JSON.parse(File.read(ARGV[0]))["cuts"][0]
docs = JSON.parse(File.read(ARGV[1]))["cuts"][0]
raise "the archive did not change" if docs["sha256"] == published["sha256"]
raise "published digest not kept" unless docs["published_sha256"] == published["sha256"] && docs["published_size"] == published["size"]
raise "code digest changed" unless docs["code_sha256"] == published["code_sha256"]
exit(0)' "$work/published/inventory.json" "$work/docs/inventory.json"
# A seed holding it cannot be trimmed for publishing.
message="$("$diamond" "$root/tools/trim_seed_to.d6" "$work/docs" "$work/trimmed" toml 2>&1 || true)"
[[ "$message" == *"already published"* ]] || { echo "unexpected: $message" >&2; exit 1; }
[[ ! -e "$work/trimmed" ]]
# Its entry carries forward from a docs-only baseline.
prepare_toml "$work/docs2" "$work/docs/inventory.json"
diff "$work/docs/inventory.json" "$work/docs2/inventory.json" > /dev/null
# A code change without a bump fails, against either baseline.
sed -i '0,/^module TOML/s//module TOML\n  CHANGED = 1/' "$work/packages/toml/lib/toml.d6"
message="$(prepare_toml "$work/failed" "$work/docs/inventory.json" || true)"
[[ "$message" == *"bump its Cutfile version"* ]] || { echo "unexpected: $message" >&2; exit 1; }
[[ ! -e "$work/failed" ]]
# With the bump it is a new version again.
sed -i "s/\"version\": \"$toml_version\"/\"version\": \"99.0.0\"/" "$work/packages/toml/Cutfile"
printf '{"toml": "99.0.0"}\n' > "$work/toml.json"
prepare_toml "$work/bumped" "$work/docs/inventory.json"
! grep -q published_sha256 "$work/bumped/inventory.json"

echo "seed reproducibility, reviewed digest, destination preservation, dependency and docs-only checks passed"
