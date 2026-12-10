#!/bin/sh
set -eu
# Apple Clang handles the host runtime. The game-data readers use the GCC
# bridge selected by CMake (Homebrew gcc, or an explicit GCC_BIN).
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
build="$root/build/macos"
CC=clang CXX=clang++ cmake -S "$root" -B "$build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DAURORA_SDL3_PROVIDER=vendor -DAURORA_SDL3_LINKAGE=shared \
  -DAURORA_DAWN_PROVIDER=package -DAURORA_NOD_PROVIDER=package \
  -DAURORA_ENABLE_TESTS=OFF "$@"
cmake --build "$build" --target melee --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(sysctl -n hw.ncpu)}"
