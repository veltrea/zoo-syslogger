#!/usr/bin/env bash
#
# run.sh — configure, build and run the FileMaker-free unit tests via CMake/ctest.
# No FileMaker, no external dependencies (only OS sockets).
#
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
BUILD="$ROOT/build"

cmake -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD" >/dev/null
ctest --test-dir "$BUILD" --output-on-failure
