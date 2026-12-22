#!/bin/sh
# Build the Windows package: litemusic-c.exe (C GUI), litemusic-server.exe,
# the runtime DLLs and the resources. Output: dist/LiteMusic-C-win64/.
#
# Run from an MSYS2 MinGW-w64 shell on Windows (the CI uses this script).
# Dependencies live in deps/windows/ by default:
#   deps/windows/curl/   curl.se win64-mingw zip (include/, lib/, bin/)
#   deps/windows/mpv/    libmpv dev package (libmpv-2.dll, libmpv.dll.a, include/)
# Override with CURL_ROOT / MPV_ROOT.
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)
BUILD=${BUILD_DIR:-"$ROOT/build-win"}
CURL_ROOT=${CURL_ROOT:-"$ROOT/deps/windows/curl"}
MPV_ROOT=${MPV_ROOT:-"$ROOT/deps/windows/mpv"}
OUT="$ROOT/dist/LiteMusic-C-win64"

if [ ! -f "$CURL_ROOT/include/curl/curl.h" ]; then
    echo "curl headers are missing in $CURL_ROOT" >&2
    exit 1
fi
if [ ! -f "$MPV_ROOT/libmpv-2.dll" ]; then
    echo "libmpv-2.dll is missing in $MPV_ROOT" >&2
    exit 1
fi

JOB_COUNT=${JOBS:-4}
cmake -S "$ROOT" -B "$BUILD" -G "MinGW Makefiles" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCURL_INCLUDE_DIR="$CURL_ROOT/include" \
    -DCURL_LIBRARY="$CURL_ROOT/lib/libcurl.dll.a" \
    -DLITEMUSIC_MPV_INCLUDE_DIR="$MPV_ROOT/include" \
    -DLITEMUSIC_MPV_LIBRARY="$MPV_ROOT/libmpv.dll.a" \
    -DLITEMUSIC_MPV_DLL="$MPV_ROOT/libmpv-2.dll" \
    -DLITEMUSIC_BUILD_TESTS=OFF \
    -DLITEMUSIC_ENABLE_MPV=ON
cmake --build "$BUILD" --target litemusic-c litemusic-server -j "$JOB_COUNT"

rm -rf "$OUT"
mkdir -p "$OUT/resources/fonts" "$OUT/resources/backgrounds" \
         "$OUT/resources/plugins"
cp "$BUILD/litemusic-c.exe" "$OUT/"
cp "$BUILD/litemusic-server.exe" "$OUT/"
cp "$MPV_ROOT/libmpv-2.dll" "$OUT/"
cp "$CURL_ROOT/bin/libcurl-x64.dll" "$OUT/"
cp packaging/fonts/*.ttf packaging/fonts/Inter-LICENSE.txt "$OUT/resources/fonts/"
cp packaging/backgrounds/*.jpg "$OUT/resources/backgrounds/"
cp packaging/icons-atlas.png "$OUT/resources/icons-atlas.png"

# Example plugins for the Windows build.
for src in plugins/examples/*.c; do
    [ -f "$src" ] || continue
    name=$(basename "$src" .c)
    gcc -std=c17 -O2 -shared -Wall -Wextra -I"$ROOT/include" \
        "$src" -o "$OUT/resources/plugins/$name.dll" || true
done

{
    echo "Lite Music ${LITEMUSIC_VERSION:-0.6.0} for Windows"
    echo ""
    echo "Bundled third-party parts:"
    echo "- libmpv 2 (LGPL-2.1-or-later): https://mpv.io"
    echo "  Windows build: https://github.com/eko5624/mpv-win64 (release 2024-04-29, last Win7 build)"
    echo "- libcurl (curl licence): https://curl.se"
    echo "- GLFW 3.4 (zlib/libpng licence): https://www.glfw.org"
    echo "- yyjson (MIT): https://github.com/ibireme/yyjson"
    echo "- stb_image / stb_image_write (public domain / MIT): https://github.com/nothings/stb"
    echo "- Inter font (SIL Open Font License 1.1)"
    echo ""
    echo "Source code: https://github.com/out-dated/Lite-Music"
} > "$OUT/LICENSES.txt"

echo "made $OUT"
ls -la "$OUT"
