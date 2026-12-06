#!/usr/bin/env bash
# Configures, builds and tests the app. "Checks pass" means this exits 0.
#   scripts/check.sh            release build
#   scripts/check.sh --debug    debug build
# HALO_BUILD_DIR moves the build folder, which is worth doing when the
# source sits on a slow mount (a Windows drive seen from WSL).
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
preset="linux-gcc-release"
if [[ "${1:-}" == "--debug" ]]; then
    preset="linux-gcc-debug"
fi
build_dir="${HALO_BUILD_DIR:-$root/build/$preset}"

cmake -S "$root" --preset "$preset" -B "$build_dir"
# Keep going past a failed target, so every test that did build still runs;
# the run fails if either the build or the tests did.
built=0
cmake --build "$build_dir" -- -k 0 || built=$?
tested=0
ctest --test-dir "$build_dir" --output-on-failure || tested=$?
if [[ $built -ne 0 ]]; then
    echo "The build failed: the tests above ran on what did build." >&2
    exit "$built"
fi
exit "$tested"
