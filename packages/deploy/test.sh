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
revision="$(git -C "$app" rev-parse HEAD)"
grep -qF "OTEL_RESOURCE_ATTRIBUTES=service.version=$revision,process.runtime.name=d6,process.runtime.version=0.0.0-test\"" "$release/deploy/shop.service" ||
    { echo "the unit does not say the versions"; exit 1; }

# deploy ship and rollback against a stand-in host: each sends one trace of what it did.
mkdir "$work/bin"
cat > "$work/bin/ssh" <<'SH'
#!/usr/bin/env bash
command=${!#}
case "$command" in
    *mktemp*) echo /opt/shop/.incoming.Abc12345 ;;
    *"host.sh install"*) printf '== checks\nok\n== install 0123456789ab\n'; [[ ! -f "$HOST/broken" ]] ;;
    *"host.sh rollback"*) printf '== roll back to 0123456789ab-20260101T000000Z\n' ;;
    "cat "*) printf '%s\nd6 2.6.2 (built)\nsum\n' "$(printf '%040d' 7)" ;;
    *"host.sh report"*) cat > "$HOST/trace"; if [[ -f "$HOST/silent" ]]; then echo "STOP: it broke" >&2; exit 1; fi; echo "reported to the monitoring service" ;;
esac
SH
printf '#!/bin/sh\n' > "$work/bin/rsync"
printf '#!/bin/sh\nprintf "\\n200"\n' > "$work/bin/curl"
chmod +x "$work/bin/"*
export HOST="$work/host"
mkdir "$HOST"
git -C "$app" checkout -q -- backend
printf '\n[telemetry]\nservice = "storefront"\n\n[[check]]\npath = "/"\n' >> "$app/deploy.toml"
on_host() { (cd "$app" && PATH="$work/bin:$PATH" "$deploy" "$@" > "$work/out" 2>&1); }
in_trace() { local word; for word; do grep -qaF -- "$word" "$HOST/trace" || { echo "the trace lacks $word"; exit 1; }; done; }

on_host ship "$release" || { cat "$work/out"; echo "ship failed"; exit 1; }
in_trace storefront production "$revision" 0.0.0-test deployment.status succeeded verify upload checks install "checks from outside"
grep -q "^reported to the monitoring service" "$work/out" || { cat "$work/out"; exit 1; }
touch "$HOST/broken"
if on_host ship "$release"; then echo "a failed install passed"; exit 1; fi
in_trace "$revision" failed Deploy::Failure
grep -q "the install on root@example.com stopped (exit 1)" "$work/out" || { cat "$work/out"; exit 1; }
rm "$HOST/broken"
on_host rollback || { cat "$work/out"; echo "rollback failed"; exit 1; }
in_trace rollback "$(printf '%040d' 7)" 2.6.2 "roll back to" succeeded
# A monitoring service that fails doesn't fail the deploy.
touch "$HOST/silent"
on_host ship "$release" || { cat "$work/out"; echo "an unreported ship failed"; exit 1; }
grep -q "^not reported to the monitoring service: STOP: it broke" "$work/out" || { cat "$work/out"; exit 1; }
echo "deploy: config, host, build and ship tests passed"
