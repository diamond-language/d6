#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"
DIAMOND_BIN="${DIAMOND_BIN:-../../build/d6}" cuts/div/bin/divc_all.sh lib/views
