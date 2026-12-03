#!/usr/bin/env bash
# Builds Source/WiiU inside the devkitPPC container with a persistent build directory.
# usage: build.sh <build-dir> [cmake targets...]   (default target: all)
# env:   CAFEGLSL_ROOT (default: <build-dir>/../cafeglsl-root, fetched on demand)
#        CMAKE_EXTRA_ARGS extra cmake options, for example -DRMG_WIIU_PROBES=ON
set -euo pipefail
BUILD="$(mkdir -p "${1:?build dir}" && cd "$1" && pwd)"; shift || true
RMG="$(cd "$(dirname "$0")/../.." && pwd)"
CAFE="${CAFEGLSL_ROOT:-$BUILD/../cafeglsl-root}"
[[ -f "$CAFE/build-cafe/cafecompiler/libcafeglsl.a" ]] || "$RMG/Script/WiiU/fetch-cafeglsl.sh" "$CAFE"
CAFE="$(cd "$CAFE" && pwd)"
TARGETS=("$@")
docker run --rm -e CMAKE_EXTRA_ARGS="${CMAKE_EXTRA_ARGS:-}" -v "$RMG":/rmg -v "$BUILD":/build -v "$CAFE":/cafeglsl:ro -w /rmg/Source/WiiU devkitpro/devkitppc bash -c '
set -e
cmake -S . -B /build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/WiiU.cmake -DGX2GL_CAFEGLSL_ROOT=/cafeglsl $CMAKE_EXTRA_ARGS >/dev/null
if [ "$#" -gt 0 ]; then cmake --build /build --target "$@"; else cmake --build /build; fi' _ "${TARGETS[@]+"${TARGETS[@]}"}"
