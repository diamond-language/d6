#!/usr/bin/env bash
# The setup-d6 action's script (.github/actions/setup-d6/install.sh), with curl, apt-get, sudo and d6
# replaced by stand-ins on PATH, so it runs without the network or root: the package comes from
# deploy.toml's [binary] section or the input, a download must match digests.txt, and a name that
# is not a release .deb, or has no digest, is refused before anything is fetched.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# A copy of the action whose digests.txt knows one made-up package.
cp -r "$root/.github/actions/setup-d6" "$work/action"
printf 'pretend deb\n' > "$work/payload"
digest=$(sha256sum "$work/payload" | cut -d' ' -f1)
printf '# test digests\n%s  d6-lang_9.8.7-1_amd64.deb\n%s  d6-lang_9.9.0-rc1-1_amd64.deb\n' "$digest" "$digest" > "$work/action/digests.txt"

# Stand-ins: curl "downloads" the payload (or garbage, with BAD_DOWNLOAD), apt-get and sudo record
# what they were asked, d6 prints a version.
mkdir "$work/bin"
cat > "$work/bin/curl" <<'EOF'
#!/usr/bin/env bash
while [[ $# -gt 0 ]]; do
    case $1 in -o) out=$2; shift 2 ;; -*) shift ;; *) echo "$1" >> "$LOG"; shift ;; esac
done
if [[ -n ${BAD_DOWNLOAD:-} ]]; then echo tampered > "$out"; else cp "$PAYLOAD" "$out"; fi
EOF
cat > "$work/bin/apt-get" <<'EOF'
#!/usr/bin/env bash
echo "apt-get $*" >> "$LOG"
EOF
cat > "$work/bin/sudo" <<'EOF'
#!/usr/bin/env bash
"$@"
EOF
cat > "$work/bin/d6" <<'EOF'
#!/usr/bin/env bash
echo "d6 9.8.7"
EOF
chmod +x "$work/bin/"*

run() { # [VAR=value...]: runs the script in $work/app, stdout and stderr to $work/out
    (cd "$work/app" && env PATH="$work/bin:$PATH" LOG="$work/log" PAYLOAD="$work/payload" RUNNER_TEMP="$work/tmp" \
        GITHUB_OUTPUT="$work/github_output" D6_PACKAGE= D6_CONFIG= "$@" bash "$work/action/install.sh") > "$work/out" 2>&1
}
fail() { echo "setup-d6 action test: $*" >&2; cat "$work/out" >&2; exit 1; }
mkdir -p "$work/app" "$work/tmp"

# The package named in [binary], not one in another section.
cat > "$work/app/deploy.toml" <<'EOF'
name = "app"
[runtime]
package = "d6-lang_1.0.0-1_amd64.deb"
[binary]
image = "docker.io/library/ubuntu:26.04"
package = "d6-lang_9.8.7-1_amd64.deb"
[build]
steps = []
EOF
: > "$work/log"
run || fail "the [binary] package did not install"
command grep -qxF "https://github.com/diamond-language/d6/releases/download/v9.8.7/d6-lang_9.8.7-1_amd64.deb" "$work/log" || fail "wrong download URL"
command grep -q "apt-get install -y -qq $work/tmp/d6-lang_9.8.7-1_amd64.deb" "$work/log" || fail "the .deb was not installed"
command grep -qxF "version=9.8.7" "$work/github_output" || fail "no version output"

# A release candidate, whose version has a dash in it.
: > "$work/log"
run D6_PACKAGE=d6-lang_9.9.0-rc1-1_amd64.deb || fail "a release candidate was refused"
command grep -qxF "https://github.com/diamond-language/d6/releases/download/v9.9.0-rc1/d6-lang_9.9.0-rc1-1_amd64.deb" "$work/log" || fail "wrong download URL for a release candidate"

# A download that doesn't match its digest is not installed.
: > "$work/log"
run BAD_DOWNLOAD=1 && fail "a tampered download was accepted"
command grep -q "apt-get install -y -qq $work/tmp" "$work/log" && fail "a tampered download was installed"

# A package with no digest, or a name that is not a release .deb, is refused before any download.
: > "$work/log"
run D6_PACKAGE=d6-lang_9.9.9-1_amd64.deb && fail "a package without a digest was accepted"
command grep -q "no digest for d6-lang_9.9.9-1_amd64.deb" "$work/out" || fail "no message for a missing digest"
run D6_PACKAGE="../evil.deb" && fail "a non-release name was accepted"
command grep -q "github.com" "$work/log" && fail "something was downloaded for a refused package"

# A deploy.toml without a [binary] package says so.
printf 'name = "app"\n[binary]\nimage = "x"\n' > "$work/app/deploy.toml"
run && fail "a deploy.toml without a package was accepted"
command grep -q 'has no package' "$work/out" || fail "no message for a missing package line"

echo "setup-d6 action: 6 checks passed"
