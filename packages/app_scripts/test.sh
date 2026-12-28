#!/usr/bin/env bash
# Runs a small app's stack and tests through the scripts. The web app here is a second d6 server, so
# this needs neither npm nor a network.
set -euo pipefail

diamond="$(command -v "${DIAMOND_BIN:-diamond}")"
export DIAMOND_BIN="$diamond"
root="$(cd "$(dirname "$0")/../.." && pwd)"
scripts="$root/packages/app_scripts/lib/app_scripts/scripts"
app="$(mktemp -d)"
trap '"$app/dev.sh" stop >/dev/null 2>&1 || true; rm -rf "$app"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

mkdir -p "$app"/{shared,backend/lib,backend/test,frontend/node_modules}
cp "$scripts"/{dev_stack.sh,backend_tests.sh} "$app/shared/"
"$root/tools/install_local_cuts.sh" "$app/backend" >/dev/null
cat > "$app/backend/main.d6" <<'D6'
require_cut "http"
class Hello
  def self.call(request) = [200, {"Content-Type": "text/plain"}, "hello from #{ENV["NAME"]}"]
end
http_serve(ENV["PORT"].to_i(), Hello.call)
D6
echo '{"dependencies": {}}' > "$app/backend/Cutfile"
echo '{}' > "$app/backend/Cutfile.lock"
echo '{}' > "$app/frontend/package-lock.json"
touch "$app/backend/cuts" "$app/frontend/node_modules"
cat > "$app/dev.sh" <<'SH'
#!/usr/bin/env bash
# Runs the sample app.
#
#   ./dev.sh start

# Not part of the usage.
SERVICES=(backend web)
HEALTH_PATH=/health
BACKEND_LOG=backend/log/development.log
PORT=${PORT:-18631}
WEB_PORT=${WEB_PORT:-18632}
port_of() { if [[ $1 == backend ]]; then echo "$PORT"; else echo "$WEB_PORT"; fi; }
launch() { cd backend && exec env NAME="$1" PORT="$(port_of "$1")" "$DIAMOND_BIN" main.d6; }
seed() { echo "seeded $*"; }
source "$(dirname "$0")/shared/dev_stack.sh"
SH
chmod +x "$app/dev.sh"

cd /
started="$("$app/dev.sh" start)"
[[ "$started" == *"backend: up at http://127.0.0.1:18631 "* && "$started" == *"web: up at http://127.0.0.1:18632/"* ]] || fail "start said: $started"
[[ "$(curl -fs http://127.0.0.1:18632/)" == "hello from web" ]] || fail "the web app did not answer"
[[ "$("$app/dev.sh" start backend)" == *"already running"* ]] || fail "a second start should leave it running"
sleep 1.1
touch "$app/backend/main.d6"
[[ "$("$app/dev.sh" status)" == *"STALE"* ]] || fail "status should notice changed code"
"$app/dev.sh" restart backend >/dev/null
[[ "$("$app/dev.sh" status)" != *"STALE"* ]] || fail "a restart should pick the change up"
[[ "$("$app/dev.sh" seed one two)" == "seeded one two" ]] || fail "seed did not run"
for command in start stop logs restart; do
    "$app/dev.sh" "$command" nothing >/dev/null 2>&1 && fail "$command should refuse an unknown service"
done
usage="$("$app/dev.sh" || true)"
[[ "$usage" == *"./dev.sh start"* && "$usage" != *"Not part"* ]] || fail "usage said: $usage"
"$app/dev.sh" stop >/dev/null
[[ "$("$app/dev.sh" status)" == *"backend    stopped"* ]] || fail "stop left it running"
curl -fs -m 2 http://127.0.0.1:18631/ >/dev/null 2>&1 && fail "the backend still answers"

cat > "$app/backend/test.sh" <<'SH'
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
prepare() { export SAMPLE_ENV=test; }
source ../shared/backend_tests.sh
SH
echo 'if ENV["SAMPLE_ENV"] != "test" || ENV["LOG_LEVEL"] != "off" then exit(1) end' > "$app/backend/test/good_test.d6"
bash "$app/backend/test.sh" >/dev/null || fail "a passing test failed"
echo 'exit(1)' > "$app/backend/test/bad_test.d6"
said="$(bash "$app/backend/test.sh" 2>&1)" && fail "a failing test passed"
[[ "$said" == *"failed: test/bad_test.d6"* && "$said" == *"== test/good_test.d6"* ]] || fail "the suite said: $said"
bash "$app/backend/test.sh" test/good_test.d6 >/dev/null || fail "naming one file should run only that one"

echo "app_scripts tests passed"
