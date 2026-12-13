#!/bin/sh
# Build "Lite Music.app" from an existing build. Usage:
#   ./packaging/make-app.sh [build-dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-"$ROOT/build"}
APP="$BUILD/Lite Music.app"

if [ ! -x "$BUILD/litemusic-ui" ]; then
    echo "litemusic-ui is missing in $BUILD; build first" >&2
    exit 1
fi
if [ ! -f "$ROOT/third_party/mpv/lib/libmpv.2.dylib" ]; then
    echo "third_party/mpv/lib/libmpv.2.dylib is missing" >&2
    exit 1
fi
if [ ! -f "$ROOT/packaging/icon.icns" ]; then
    echo "packaging/icon.icns is missing" >&2
    exit 1
fi

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BUILD/litemusic-ui" "$APP/Contents/MacOS/litemusic-ui"
cp "$ROOT/third_party/mpv/lib/libmpv.2.dylib" "$APP/Contents/MacOS/"
cp "$ROOT/packaging/start-ui" "$APP/Contents/MacOS/start-ui"
cp "$ROOT/packaging/launcher" "$APP/Contents/MacOS/LiteMusic"
cp "$ROOT/packaging/Info.plist" "$APP/Contents/Info.plist"
cp "$ROOT/packaging/icon.icns" "$APP/Contents/Resources/icon.icns"
chmod +x "$APP/Contents/MacOS/litemusic-ui" \
         "$APP/Contents/MacOS/start-ui" \
         "$APP/Contents/MacOS/LiteMusic"
# Let the copied binary find the copied dylib next to itself.
install_name_tool -add_rpath "@loader_path" "$APP/Contents/MacOS/litemusic-ui" \
    2>/dev/null || true
touch "$APP"
echo "made $APP"
