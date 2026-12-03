#!/usr/bin/env bash
# Extracts the prebuilt CafeGLSL Wii U static library from the project's official image
# (ghcr.io/exzap/cafeglsl-wiiu) into the layout expected by gx2gl's GX2GL_CAFEGLSL_ROOT:
#   <out>/cafecompiler/*.h and <out>/build-cafe/cafecompiler/libcafeglsl.a
#
# The library is linked into the application, so it is treated as a supply chain input:
#   * the image is pinned by digest, not by the mutable :latest tag;
#   * the extracted files are checked against Script/WiiU/cafeglsl.sha256 and the script fails on any mismatch.
# To move to a newer build, change IMAGE_DIGEST, run the script with CAFEGLSL_UPDATE_CHECKSUMS=1 on a build you
# reviewed, and commit the new cafeglsl.sha256 together with the new digest.
#
# The image is amd64 only, so it is pulled with --platform and never executed, only copied from.
set -euo pipefail

OUT="${1:?usage: fetch-cafeglsl.sh <output-dir>}"
HERE="$(cd "$(dirname "$0")" && pwd)"
IMAGE_DIGEST="sha256:1042929c7ca565c274a522e171589e13d4f4b9f43befb013d7d9d22c20419a56"
IMAGE="${CAFEGLSL_IMAGE:-ghcr.io/exzap/cafeglsl-wiiu@${IMAGE_DIGEST}}"
CHECKSUMS="$HERE/cafeglsl.sha256"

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

FILES=(build-cafe/cafecompiler/libcafeglsl.a cafecompiler/cafe_gx2.h cafecompiler/CafeGLSLCompiler.h
       cafecompiler/gfd.h LICENSE.cafeglsl)
if [[ "${CAFEGLSL_UPDATE_CHECKSUMS:-0}" == "1" ]]; then
    (cd "$OUT" && shasum -a 256 "${FILES[@]}") > "$CHECKSUMS"
    echo "CafeGLSL checksums rewritten in $CHECKSUMS, review and commit them" >&2
fi
if ! (cd "$OUT" && shasum -a 256 -c "$CHECKSUMS" >/dev/null); then
    echo "ERROR: the extracted CafeGLSL files do not match $CHECKSUMS" >&2
    echo "Refusing to use them. If you meant to update the pinned build, see the header of this script." >&2
    rm -rf "$OUT/cafecompiler" "$OUT/build-cafe" "$OUT/LICENSE.cafeglsl"
    exit 1
fi
echo "CafeGLSL ready in $OUT (verified against $(basename "$CHECKSUMS"))"
