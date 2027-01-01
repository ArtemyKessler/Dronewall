#!/usr/bin/env bash
# Cross-compiles the plugin and its tests for Windows into build-win/.
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DDW_TESTS=ON -DCMAKE_TOOLCHAIN_FILE="$PWD/mingw.cmake"
cmake --build build-win
