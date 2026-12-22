#!/bin/sh
# Build "LiteMusic-C.app" from an existing C GUI build.
#   ./scripts/make-c-app.sh [build-dir]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${1:-"$ROOT/build"}
APP="$ROOT/dist/LiteMusic-C.app"

if [ ! -x "$BUILD/litemusic-c" ]; then
    echo "litemusic-c is missing in $BUILD; run: sh scripts/build-c-gui.sh app" >&2
    exit 1
fi
if [ ! -x "$BUILD/litemusic-server" ]; then
    echo "litemusic-server is missing in $BUILD; build the server first" >&2
    exit 1
fi
if [ ! -d "$ROOT/third_party/mpv/Frameworks" ]; then
    echo "third_party/mpv/Frameworks is missing" >&2
    exit 1
fi
if [ ! -f "$ROOT/packaging/icon-c.icns" ]; then
    echo "packaging/icon-c.icns is missing; run packaging/make-icon.c first" >&2
    exit 1
fi

rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"

# Copy executables and libraries
cp "$BUILD/litemusic-c" "$APP/Contents/MacOS/litemusic-c"
cp "$BUILD/litemusic-server" "$APP/Contents/MacOS/litemusic-server"
cp -R "$ROOT/third_party/mpv/Frameworks/"*.framework "$APP/Contents/Frameworks/"

# Copy icon
cp "$ROOT/packaging/icon-c.icns" "$APP/Contents/Resources/icon-c.icns"

# Copy bundled UI font (Inter, SIL Open Font License).
if [ -d "$ROOT/packaging/fonts" ]; then
    mkdir -p "$APP/Contents/Resources/fonts"
    cp "$ROOT/packaging/fonts/"*.ttf "$APP/Contents/Resources/fonts/"
    cp "$ROOT/packaging/fonts/Inter-LICENSE.txt" "$APP/Contents/Resources/fonts/"
fi

# Copy bundled default background images (light and dark).
if [ -d "$ROOT/packaging/backgrounds" ]; then
    mkdir -p "$APP/Contents/Resources/backgrounds"
    cp "$ROOT/packaging/backgrounds/"*.jpg "$APP/Contents/Resources/backgrounds/"
fi

# Copy bundled example plugins. User plugins live in Application Support.
mkdir -p "$APP/Contents/Resources/plugins"
if [ -d "$BUILD/plugins" ]; then
    for plugin in "$BUILD/plugins/"*.dylib; do
        [ -f "$plugin" ] || continue
        cp "$plugin" "$APP/Contents/Resources/plugins/"
    done
fi

# Copy Info.plist
cp "$ROOT/packaging/Info.plist-c" "$APP/Contents/Info.plist"

# Launcher: launch the GUI. The GUI starts the bundled server itself and
# talks to it over localhost TCP, so no separate start step is needed.
# NOTE: the launcher is named "LiteMusic" (no suffix) because the volume
# is case-insensitive and "LiteMusic-C" would collide with "litemusic-c".
cat > "$APP/Contents/MacOS/LiteMusic" <<'LAUNCHER'
#!/bin/sh
# LiteMusic-C launcher: runs the GUI, which starts the bundled server.
DIR=$(cd "$(dirname "$0")" && pwd)
export DYLD_FALLBACK_LIBRARY_PATH="$DIR${DYLD_FALLBACK_LIBRARY_PATH:+:$DYLD_FALLBACK_LIBRARY_PATH}"
exec "$DIR/litemusic-c" "$@"
LAUNCHER

chmod +x "$APP/Contents/MacOS/litemusic-c" \
         "$APP/Contents/MacOS/litemusic-server" \
         "$APP/Contents/MacOS/LiteMusic"

# Let the GUI and daemon find libmpv next to themselves.
install_name_tool -add_rpath "@loader_path" "$APP/Contents/MacOS/litemusic-c" 2>/dev/null || true
install_name_tool -add_rpath "@loader_path/../Frameworks" "$APP/Contents/MacOS/litemusic-server" 2>/dev/null || true

touch "$APP"
echo "made $APP"
