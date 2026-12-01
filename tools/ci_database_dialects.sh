#!/usr/bin/env bash
# CI helper for `make test-database-dialects`: builds and runs it in an ubuntu:26.04 container (the source needs gcc 15's #embed, which the
# runner's own Ubuntu does not have). The container gets the host's docker socket, so the dialect scripts' `podman` (the docker client) starts
# the throwaway MariaDB, MySQL and PostgreSQL containers beside it, and the host network, so the ports they publish are on 127.0.0.1.
# It runs DIALECTS_IMAGE, the prebuilt image with the build tools and the docker client (tools/ci_images/dialects), so it installs
# nothing from a distribution mirror. Without DIALECTS_IMAGE, tools/ci_images.sh finds or builds it.
set -euo pipefail
cd "$(dirname "$0")/.."
image="${DIALECTS_IMAGE:-$(CI_IMAGE_ENGINE=docker tools/ci_images.sh dialects | sed -n 's/^dialects=//p')}"
exec docker run --rm --network host -v /var/run/docker.sock:/var/run/docker.sock -v "$PWD":/src "$image" bash -c '
set -euo pipefail
cp -r /src /work
cd /work
# Pull the database images up front, with retries: a Docker Hub token or registry timeout otherwise fails the whole job.
for image in mariadb:11 mysql:8 mysql:8.4 postgres:16-alpine; do
  for attempt in 1 2 3 4; do
    docker pull -q "docker.io/library/$image" >/dev/null && break
    [ "$attempt" -lt 4 ] || { echo "could not pull $image" >&2; exit 1; }
    echo "pull of $image failed (attempt $attempt); retrying" >&2
    sleep $((attempt * 10))
  done
done
make test-database-dialects
'
