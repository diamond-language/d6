#!/usr/bin/env bash
set -euo pipefail

# Checks the browser files: types, lint, tests and the gallery's build. Needs Node (.nvmrc) and npm;
# `make test-ui-package` runs it.
cd "$(dirname "$0")"
npm ci --no-audit --no-fund >/dev/null
npm run lint
npm test
npm run build
