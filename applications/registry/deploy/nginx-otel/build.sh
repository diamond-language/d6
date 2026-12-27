#!/usr/bin/env bash
# Builds nginx's OpenTelemetry module for the droplet's nginx (Ubuntu 26.04, nginx 1.28.3), without
# the visitor's address, browser or query string in its spans. It prints where it put ngx_otel_module.so.
#   bash build.sh [DIRECTORY]   about eight minutes; needs podman; DIRECTORY (default: a new one) gets the module
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
out=$(realpath "${1:-$(mktemp -d)}")
podman run --rm --memory=5g --cpus=6 -v "$here:/recipe:ro,z" -v "$out:/out:z" docker.io/library/ubuntu:24.04 bash -euc '
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  apt-get install -y -qq build-essential cmake git curl ca-certificates pkg-config libssl-dev zlib1g-dev libpcre2-dev libc-ares-dev >/dev/null
  cd /tmp
  curl -sfL https://nginx.org/download/nginx-1.28.3.tar.gz | tar xz
  cd nginx-1.28.3 && ./configure --with-compat --with-http_ssl_module --with-http_v2_module --with-http_realip_module >/dev/null
  git clone -q --depth 1 --branch v0.1.2 https://github.com/nginxinc/nginx-otel.git /tmp/module 2>/dev/null
  cd /tmp/module && git apply /recipe/no-visitor-details.patch && mkdir build && cd build
  cmake -DNGX_OTEL_NGINX_BUILD_DIR=/tmp/nginx-1.28.3/objs -DCMAKE_BUILD_TYPE=Release .. >/dev/null
  make -j5 ngx_otel_module 2>&1 | grep -E "error|Built target ngx|Error" || true
  strip ngx_otel_module.so && cp ngx_otel_module.so /out/
'
sha256sum "$out/ngx_otel_module.so"
