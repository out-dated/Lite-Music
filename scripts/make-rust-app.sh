#!/bin/sh
# Build the Rust "Lite Music.app" bundle from universal binaries.
#   ./scripts/make-rust-app.sh [build-dir] [output-app]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-"$ROOT/build"}
APP=${2:-"$ROOT/dist/LiteMusic.app"}

for f in litemusic-gui litemusic-server; do
    if [ ! -x "$BUILD/$f" ]; then
        echo "$f is missing in $BUILD; build it first" >&2
        exit 1
    fi
done
if [ ! -d "$ROOT/third_party/mpv/Frameworks" ]; then
    echo "third_party/mpv/Frameworks is missing" >&2
    exit 1
fi
if [ ! -f "$ROOT/packaging/icon.icns" ]; then
    echo "packaging/icon.icns is missing" >&2
    exit 1
fi

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"
cp "$BUILD/litemusic-gui" "$APP/Contents/MacOS/litemusic-gui"
cp "$BUILD/litemusic-server" "$APP/Contents/MacOS/litemusic-server"
if [ -x "$BUILD/litemusic-cli" ]; then
    cp "$BUILD/litemusic-cli" "$APP/Contents/MacOS/litemusic-cli"
fi
cp -R "$ROOT/third_party/mpv/Frameworks/"*.framework "$APP/Contents/Frameworks/"
cp "$ROOT/packaging/icon.icns" "$APP/Contents/Resources/icon.icns"
cp "$ROOT/packaging/Info.plist" "$APP/Contents/Info.plist"

chmod +x "$APP/Contents/MacOS/litemusic-gui" "$APP/Contents/MacOS/litemusic-server"
[ -x "$APP/Contents/MacOS/litemusic-cli" ] && chmod +x "$APP/Contents/MacOS/litemusic-cli"
install_name_tool -add_rpath "@loader_path/../Frameworks" "$APP/Contents/MacOS/litemusic-server" 2>/dev/null || true

touch "$APP"
echo "made $APP"
