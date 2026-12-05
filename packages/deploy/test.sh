#!/usr/bin/env bash
set -euo pipefail

# Requires the diamond binary on PATH, or DIAMOND_BIN pointing at one
# (`make test-deploy-package` from the repo root sets this up). Runs the config and
# rendering tests, host.sh against a fake root, and a real `deploy build`.
diamond="${DIAMOND_BIN:-diamond}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
package_root="$root/packages/deploy"
work="$(mktemp -d)"
trap 'chmod -R u+w "$work"; rm -rf "$work"' EXIT
"$root/tools/install_local_cuts.sh" "$work/project" >/dev/null

(cd "$work/project" && "$diamond" "$package_root/test/deploy_test.d6")
bash "$package_root/test/host_test.sh"

# deploy build from a commit: a fake runtime tarball, a step, copies and a removal.
app="$work/app"
mkdir -p "$app/backend/test" "$work/runtime/d6-test/bin"
cp -r "$work/project/cuts" "$app/cuts"
printf '#!/usr/bin/env bash\necho "d6 0.0.0-test"\n' > "$work/runtime/d6-test/bin/d6"
chmod +x "$work/runtime/d6-test/bin/d6"
tar -czf "$work/runtime/d6-test.tar.gz" -C "$work/runtime" d6-test
(cd "$work/runtime" && sha256sum d6-test.tar.gz > SHA256SUMS)
echo 'puts("hi")' > "$app/backend/main.d6"
echo 'test' > "$app/backend/test/a_test.d6"
cat > "$app/deploy.toml" <<'TOML'
name = "shop"
host = "root@example.com"
domain = "shop.example.com"
port = 18300

[runtime]
archive = "d6-test.tar.gz"

[build]
steps = ["mkdir -p frontend/dist && d6 --version > frontend/dist/index.html && echo \"$SITE_URL\" >> frontend/dist/index.html && echo \"$DEPLOY_REVISION $DEPLOY_REPOSITORY\" > frontend/dist/source.txt"]
remove = ["app/test"]

[build.env]
SITE_URL = "https://{domain}"

[build.copy]
app = "backend"
site = "frontend/dist"

[service]
directory = "app"
command = "main.d6"

[web]
root = "site"
TOML
git -C "$app" init -q
git -C "$app" add deploy.toml backend
git -C "$app" -c user.name=test -c user.email=test@example.com commit -q -m app
deploy="$app/cuts/deploy/bin/deploy"
export DIAMOND_BIN="$diamond"
if (cd "$app" && "$deploy" build "$work/release-0" --runtime "$work/runtime" > "$work/out" 2>&1); then
    echo "built from a commit not on a main branch"; exit 1
fi
grep -q "pass --allow-unmerged" "$work/out" || { cat "$work/out"; exit 1; }
(cd "$app" && "$deploy" build "$work/release" --runtime "$work/runtime" --allow-unmerged > "$work/out" 2>&1) || { cat "$work/out"; exit 1; }
release="$work/release"
[[ "$(cat "$release/site/index.html")" == $'d6 0.0.0-test\nhttps://shop.example.com' ]] || { echo "the step did not run with the release's d6 and env"; exit 1; }
[[ -f "$release/app/main.d6" && ! -e "$release/app/test" ]] || { echo "copy or remove went wrong"; exit 1; }
[[ "$(cat "$release/site/source.txt")" == "$(git -C "$app" rev-parse HEAD) $(cd "$app" && pwd -P)" ]] ||
    { echo "steps did not get DEPLOY_REVISION and DEPLOY_REPOSITORY: $(cat "$release/site/source.txt")"; exit 1; }
[[ "$(cat "$release/REVISION")" == "$(git -C "$app" rev-parse HEAD)" ]] || { echo "wrong REVISION"; exit 1; }
[[ "$(head -1 "$release/RUNTIME")" == "d6 0.0.0-test" && "$(tail -1 "$release/RUNTIME")" == "$(cat "$work/runtime/SHA256SUMS")" ]] || { echo "wrong RUNTIME"; exit 1; }
for file in deploy/host.sh deploy/shop.service deploy/nginx.conf deploy/settings.sh; do
    [[ -f "$release/$file" ]] || { echo "missing $file"; exit 1; }
done
(cd "$release" && sha256sum --quiet -c SHA256SUMS) || { echo "the manifest does not match"; exit 1; }
echo "change" >> "$app/backend/main.d6"
if (cd "$app" && "$deploy" build "$work/release-2" --runtime "$work/runtime" --allow-unmerged > "$work/out" 2>&1); then
    echo "built with uncommitted changes"; exit 1
fi
grep -q "commit tracked changes first" "$work/out" || { cat "$work/out"; exit 1; }
echo "deploy: config, host and build tests passed"
