#!/bin/sh
# Build universal (arm64 + x86_64) macOS apps, with a 10.15+ x86_64 slice
# and a 11.0+ arm64 slice. Works on a clean checkout and in GitHub Actions.
# Usage: scripts/build-universal.sh [apps|all]
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
BUILD="$ROOT/build"
UNI="$ROOT/build-uni"
OBJ="$ROOT/build/obj-cgui-universal"
CMAKE=${CMAKE:-cmake}
JOBS=${JOBS:-4}

# ---- 1. Universal libmpv frameworks --------------------------------------
if [ ! -d "$ROOT/third_party/mpv/Frameworks/Mpv.framework" ]; then
    echo "Downloading universal libmpv..."
    TMP=$(mktemp -d)
    URL="https://github.com/gungun974/melodink-libmpv-darwin-build/releases/download/v0.39.0/libmpv-xcframeworks_v0.39.0_macos-universal-audio-default.tar.gz"
    curl -L --fail -sS -o "$TMP/mpv.tar.gz" "$URL"
    tar xzf "$TMP/mpv.tar.gz" -C "$TMP"
    mkdir -p "$ROOT/third_party/mpv/Frameworks" "$ROOT/third_party/mpv/lib"
    for f in "$TMP"/libmpv-*/[A-Z]*.xcframework; do
        n=$(basename "$f" .xcframework)
        cp -R "$f/macos-arm64_x86_64/$n.framework" "$ROOT/third_party/mpv/Frameworks/"
    done
    cp "$TMP"/libmpv-*/Mpv.xcframework/macos-arm64_x86_64/Mpv.framework/Versions/A/Mpv \
       "$ROOT/third_party/mpv/lib/libmpv.2.dylib"
    rm -rf "$TMP"
fi

# ---- 2. Universal GLFW ---------------------------------------------------
GLFW_SRC="$ROOT/build/_deps/glfw-src"
if [ ! -d "$GLFW_SRC" ]; then
    mkdir -p "$ROOT/build/_deps"
    git clone --depth 1 --branch 3.4 https://github.com/glfw/glfw.git "$GLFW_SRC"
fi
if [ ! -f "$ROOT/build/glfw-universal/src/libglfw3.a" ]; then
    $CMAKE -S "$GLFW_SRC" -B "$ROOT/build/glfw-universal" \
        -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DGLFW_BUILD_EXAMPLES=OFF -DGLFW_BUILD_TESTS=OFF \
        -DGLFW_BUILD_DOCS=OFF -DGLFW_INSTALL=OFF -DBUILD_SHARED_LIBS=OFF
    $CMAKE --build "$ROOT/build/glfw-universal" -j"$JOBS"
fi

# ---- 3. Universal C server and CLI --------------------------------------
if [ ! -x "$UNI/litemusic-server" ] || [ "${REBUILD_SERVER:-0}" = "1" ]; then
    $CMAKE -S "$ROOT" -B "$UNI" \
        -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DLITEMUSIC_BUILD_TESTS=OFF -DLITEMUSIC_ENABLE_GUI=OFF \
        -DFETCHCONTENT_SOURCE_DIR_GLFW="$GLFW_SRC"
    $CMAKE --build "$UNI" --target litemusic-server litemusic-cli -j"$JOBS"
fi
mkdir -p "$BUILD"
cp "$UNI/litemusic-server" "$BUILD/litemusic-server"
cp "$UNI/litemusic-cli" "$BUILD/litemusic-cli"

# ---- 4. Universal C GUI --------------------------------------------------
mkdir -p "$OBJ"
CFLAGS="-std=c17 -O2 -g -Wall -Wextra -Wno-unused-parameter \
-Wno-missing-field-initializers -DGL_SILENCE_DEPRECATION \
-mmacosx-version-min=10.15 -arch x86_64 -arch arm64 \
-I$ROOT/include -I$ROOT/third_party/yyjson -I$ROOT/third_party/stb \
-I$ROOT/src/cgui -I$GLFW_SRC/include"
for src in "$ROOT"/src/cgui/*.c "$ROOT"/third_party/yyjson/yyjson.c; do
    obj="$OBJ/$(basename "$src" .c).o"
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        clang $CFLAGS -c "$src" -o "$obj"
    fi
done
MOBJ="$OBJ/media_keys.o"
if [ ! -f "$MOBJ" ] || [ "$ROOT/src/cgui/media_keys.m" -nt "$MOBJ" ] || \
   [ "$ROOT/src/cgui/media_keys.h" -nt "$MOBJ" ]; then
    clang -O2 -g -Wall -Wextra -fobjc-arc -fblocks \
        -mmacosx-version-min=10.15 -arch x86_64 -arch arm64 \
        -I"$ROOT/include" -I"$ROOT/src/cgui" -I"$GLFW_SRC/include" \
        -c "$ROOT/src/cgui/media_keys.m" -o "$MOBJ"
fi
clang $CFLAGS "$OBJ"/*.o "$ROOT/build/glfw-universal/src/libglfw3.a" \
    -framework Cocoa -framework OpenGL -framework IOKit \
    -framework CoreVideo -framework CoreGraphics -framework ImageIO \
    -framework CoreFoundation -framework MediaPlayer \
    -lcurl -lpthread -lm -o "$BUILD/litemusic-c"
sh "$ROOT/scripts/make-c-app.sh" "$BUILD"

# ---- 5. Universal Rust GUI ----------------------------------------------
if [ "${SKIP_RUST:-0}" != "1" ]; then
    export MACOSX_DEPLOYMENT_TARGET=10.15
    (cd "$ROOT/gui" && cargo build --release --target x86_64-apple-darwin)
    (cd "$ROOT/gui" && cargo build --release --target aarch64-apple-darwin)
    lipo -create \
        "$ROOT/gui/target/x86_64-apple-darwin/release/litemusic-gui" \
        "$ROOT/gui/target/aarch64-apple-darwin/release/litemusic-gui" \
        -output "$BUILD/litemusic-gui"
    sh "$ROOT/scripts/make-rust-app.sh" "$BUILD"
fi

echo "Universal build finished."
