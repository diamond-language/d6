#!/usr/bin/env bash
# Makes sure the CI job images (tools/ci_images/<recipe>/) for this machine's architecture
# are on ghcr.io, building and pushing any whose recipe changed, and prints `<recipe>=<image>`
# for each. In CI it also writes those lines to GITHUB_OUTPUT, for the jobs that run in them.
# Each image is ghcr.io/diamond-language/d6-ci-<recipe>:<recipe hash>-ARCH (tools/ci_image.sh).
# The registry check needs skopeo; pushing needs a ghcr.io login and CI_IMAGE_PUSH=true.
#
#   tools/ci_images.sh [RECIPE...]   default: every recipe CI runs on this architecture
set -euo pipefail
cd "$(dirname "$0")/.."
source tools/ci_image.sh

if [[ $# -gt 0 ]]; then
    recipes=("$@")
elif [[ "$(uname -m)" == x86_64 ]]; then
    recipes=(ubuntu ubuntu_minimal fedora fedora_cross debian_gcc14 dialects window)
else
    recipes=(ubuntu dialects)
fi

# The build context: the recipe's files, plus the apt helpers an apt-based setup.sh calls.
prepare_recipe() {
    cp "tools/ci_images/$recipe/"* "$1/"
    cp tools/ci_apt.sh tools/ci_images/apt_seed.sh "$1/"
}

for recipe in "${recipes[@]}"; do
    [[ -f "tools/ci_images/$recipe/Containerfile" ]] || { echo "ci_images: no recipe $recipe" >&2; exit 1; }
    key="$(ci_image_hash tools/ci_images/"$recipe"/* tools/ci_apt.sh tools/ci_images/apt_seed.sh)"
    # Checking the registry without pulling needs skopeo; without it the image is pulled.
    check_only="${CI_IMAGE_CHECK_ONLY:-$(command -v skopeo >/dev/null && echo true || echo false)}"
    CI_IMAGE_CHECK_ONLY="$check_only" ci_image "d6-ci-${recipe//_/-}" "$key" prepare_recipe
    echo "$recipe=$CI_IMAGE"
    if [[ -n "${GITHUB_OUTPUT:-}" ]]; then echo "$recipe=$CI_IMAGE" >> "$GITHUB_OUTPUT"; fi
done
