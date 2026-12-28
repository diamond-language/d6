# app_scripts

Three scripts for an app with a d6 backend in `backend/` and a web app in `frontend/`. Copy them into the app, so they
work before anything is installed:

```bash
mkdir -p shared
cp backend/cuts/app_scripts/lib/app_scripts/scripts/{dev_stack,backend_tests}.sh shared/
cp backend/cuts/app_scripts/lib/app_scripts/scripts/codegen.mjs frontend/scripts/
```

To keep the copies from drifting, let CI compare them with `diff` after `facet install`.

## `dev_stack.sh`: run the local stack

The app's own `dev.sh` says what to run, then sources it:

```bash
#!/usr/bin/env bash
# Runs the shop. This comment is what ./dev.sh prints without a command.
#
#   ./dev.sh start | stop | restart | status | logs [service] | seed | run

SERVICES=(backend web)
HEALTH_PATH=/health
BACKEND_LOG=backend/log/development.log
PORT=${PORT:-8080}
WEB_PORT=${WEB_PORT:-5173}
port_of() { if [[ $1 == backend ]]; then echo "$PORT"; else echo "$WEB_PORT"; fi; }
launch() {
    case $1 in
        backend) cd backend && exec env PORT="$PORT" "$DIAMOND_BIN" main.d6 ;;
        web) cd frontend && exec npx vite --port "$WEB_PORT" --strictPort --host "$DEV_HOST" ;;
    esac
}
seed() { cd backend && exec "$DIAMOND_BIN" script/seed.d6 "$@"; }
source "$(dirname "$0")/shared/dev_stack.sh"
```

`start` waits until each service answers, and installs cuts and npm packages that are missing or out of date.
`status` says when the backend's code changed after it started. `run` stays in the foreground, and Ctrl-C stops
everything. Pid files and logs are in `.run/`.

`DIAMOND_BIN` picks a d6 other than the one on `PATH`, and `DEV_HOST=0.0.0.0` opens the web app to other machines.

## `backend_tests.sh`: run the tests

It runs every `test/*_test.d6` in a process of its own, or the files named. `backend/test.sh` sets up their environment:

```bash
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
prepare() { export SHOP_ENV=test; }
source ../shared/backend_tests.sh
```

## `codegen.mjs`: typed GraphQL operations

`node scripts/codegen.mjs ../backend/lib/schema.graphql`, run in `frontend/`, writes typed documents for every
`` graphql(`...`) `` in `src/` to `src/gql/`. It needs `graphql`, `@graphql-codegen/core` and
`@graphql-codegen/client-preset` from npm.
