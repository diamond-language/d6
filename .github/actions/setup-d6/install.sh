#!/usr/bin/env bash
# The setup-d6 action: installs a d6 release .deb on a Debian or Ubuntu runner or container.
#
# D6_PACKAGE names the .deb (d6-lang_2.3.0-1_amd64.deb); when empty, it is the `package = "..."`
# line of D6_CONFIG's [binary] section (default deploy.toml). The download must match its line in
# digests.txt beside this script, which is committed after each release, so a release asset that
# changed later is refused. Writes the installed version to $GITHUB_OUTPUT as `version`.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)

# Root in a container, sudo on a hosted runner.
as_root() { if [[ $(id -u) -eq 0 ]]; then "$@"; else sudo "$@"; fi; }

package=${D6_PACKAGE:-}
if [[ -z $package ]]; then
    config=${D6_CONFIG:-deploy.toml}
    [[ -f $config ]] || { echo "setup-d6: no package input and no $config" >&2; exit 1; }
    # The package line inside [binary], up to the next section.
    package=$(awk '/^\[/ { section = $0 } section == "[binary]" && /^package *=/ { sub(/^package *= *"/, ""); sub(/".*$/, ""); print; exit }' "$config")
    [[ -n $package ]] || { echo "setup-d6: $config has no package = \"...\" in [binary]" >&2; exit 1; }
fi
if [[ ! $package =~ ^d6-lang_([0-9]+\.[0-9]+\.[0-9]+(-(rc|beta)[0-9]+)?)-[0-9]+(\.[a-z0-9.]+)?_(amd64|arm64)\.deb$ ]]; then
    echo "setup-d6: '$package' is not a d6-lang release .deb name" >&2
    exit 1
fi
version=${BASH_REMATCH[1]}

expected=$(awk -v name="$package" '!/^#/ && $2 == name { print $1 }' "$here/digests.txt")
if [[ -z $expected ]]; then
    echo "setup-d6: no digest for $package in .github/actions/setup-d6/digests.txt of diamond-language/d6; add the release's lines there" >&2
    exit 1
fi

# A fresh container has no package lists, and the .deb's dependencies come from them.
as_root apt-get update -qq
if ! command -v curl > /dev/null; then
    as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq ca-certificates curl > /dev/null
fi
work=${RUNNER_TEMP:-$(mktemp -d)}
curl -fsSL --retry 5 -o "$work/$package" "https://github.com/diamond-language/d6/releases/download/v$version/$package"
echo "$expected  $work/$package" | sha256sum -c --quiet -
as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq "$work/$package" > /dev/null
d6 --version
echo "version=$version" >> "${GITHUB_OUTPUT:-/dev/null}"
