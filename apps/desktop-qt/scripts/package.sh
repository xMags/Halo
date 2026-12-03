#!/usr/bin/env bash
# Builds the Linux package (.deb): checks the build, then runs cpack.
#   scripts/package.sh
# HALO_BUILD_DIR moves the build folder, as for check.sh.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${HALO_BUILD_DIR:-$root/build/linux-gcc-release}"

"$root/scripts/check.sh"
cpack --config "$build_dir/CPackConfig.cmake" -B "$build_dir/package"
ls -1 "$build_dir/package"/*.deb
