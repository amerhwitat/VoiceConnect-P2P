#!/usr/bin/env bash
# Build the macOS .app bundle and a DMG. Run on macOS with Xcode CLT + CMake.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
build="${1:-build-macos}"

cmake -S "$root" -B "$root/$build" -DCMAKE_BUILD_TYPE=Release -DVOICECONNECT_BUILD_APP=ON \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build "$root/$build" --config Release
ctest --test-dir "$root/$build" --output-on-failure
(cd "$root/$build" && cpack -G DragNDrop)
ls -lh "$root/$build"/*.dmg
