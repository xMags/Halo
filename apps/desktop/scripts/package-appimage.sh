#!/usr/bin/env bash
# Builds the Linux release (an AppImage with Velopack's update packages) in
# Docker: the build image in packaging/linux, on Ubuntu 22.04, so the result
# runs on older distributions than the one building it. It publishes nothing.
#   scripts/package-appimage.sh               check, then package
#   scripts/package-appimage.sh --no-check    package without the checks
# build/package-linux/releases holds what a GitHub release of the app carries
# for Linux. The first run builds Qt and libmpv into the image (most of an
# hour); later runs reuse it, and the build tree is kept in the Docker volume
# halo-linux-build.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
repo="$(cd "$root/../.." && pwd)"
image=halo-linux-build:dev
out="$root/build/package-linux"

docker build -t "$image" "$root/packaging/linux"
mkdir -p "$out"
docker run --rm \
    -v "$repo:/src:ro" \
    -v halo-linux-build:/build \
    -v "$out:/out" \
    -e HALO_OUT_OWNER="$(id -u):$(id -g)" \
    "$image" bash /src/apps/desktop/packaging/linux/package.sh "$@"
echo "Linux release files: $out/releases"
