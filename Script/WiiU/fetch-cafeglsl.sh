#!/usr/bin/env bash
# Extracts the prebuilt CafeGLSL Wii U static library from the project's official image
# (ghcr.io/exzap/cafeglsl-wiiu) into the layout expected by gx2gl's GX2GL_CAFEGLSL_ROOT:
#   <out>/cafecompiler/CafeGLSLCompiler.h and <out>/build-cafe/cafecompiler/libcafeglsl.a
# The image is amd64 only, so it is pulled with --platform and never executed, only copied from.
set -euo pipefail
OUT="${1:?usage: fetch-cafeglsl.sh <output-dir>}"
IMAGE="${CAFEGLSL_IMAGE:-ghcr.io/exzap/cafeglsl-wiiu:latest}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
docker pull --platform linux/amd64 "$IMAGE" >/dev/null
CID="$(docker create --platform linux/amd64 "$IMAGE" /unused)"
docker cp "$CID":/artifacts/. "$TMP/" >/dev/null
docker rm "$CID" >/dev/null
mkdir -p "$OUT/cafecompiler" "$OUT/build-cafe/cafecompiler"
cp "$TMP"/portlibs/wiiu/include/cafeglsl/*.h "$OUT/cafecompiler/"
cp "$TMP"/portlibs/wiiu/lib/libcafeglsl.a "$OUT/build-cafe/cafecompiler/"
cp "$TMP"/portlibs/wiiu/LICENSE "$OUT/LICENSE.cafeglsl"
echo "CafeGLSL ready in $OUT"
