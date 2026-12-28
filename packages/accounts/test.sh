#!/usr/bin/env bash
set -euo pipefail

# Checks the browser files: types, lint and tests. Needs Node (.nvmrc) and npm;
# `make test-accounts-package` runs it.
cd "$(dirname "$0")"
npm ci --no-audit --no-fund >/dev/null
npm run lint
npm run typecheck
npm test
