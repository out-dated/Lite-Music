#!/bin/sh
# Build the native C GUI and (optionally) the app bundle.
# Usage: scripts/build-c-gui.sh [run|app]
set -e
cd "$(dirname "$0")/.."

ROOT=$(pwd)
BUILD="$ROOT/build"
GLFW_INC="$BUILD/_deps/glfw-src/include"
GLFW_LIB="$BUILD/_deps/glfw-build/src/libglfw3.a"

if [ ! -f "$GLFW_LIB" ]; then
    echo "GLFW is not built yet: $GLFW_LIB is missing" >&2
    echo "Run the CMake build once, or install GLFW." >&2
    exit 1
fi

mkdir -p "$BUILD/obj-cgui"
CFLAGS="-std=c17 -O2 -g -Wall -Wextra -Wno-unused-parameter \
-Wno-missing-field-initializers -DGL_SILENCE_DEPRECATION \
-I$ROOT/include -I$ROOT/third_party/yyjson -I$ROOT/third_party/stb \
-I$ROOT/src/cgui -I$GLFW_INC"

OBJS=""
for src in "$ROOT"/src/cgui/*.c; do
    obj="$BUILD/obj-cgui/$(basename "$src" .c).o"
    case "$src" in
        */main.c) ;;
    esac
    clang $CFLAGS -c "$src" -o "$obj"
    OBJS="$OBJS $obj"
done
clang $CFLAGS -c "$ROOT/third_party/yyjson/yyjson.c" -o "$BUILD/obj-cgui/yyjson.o"
OBJS="$OBJS $BUILD/obj-cgui/yyjson.o"

clang $CFLAGS $OBJS "$GLFW_LIB" \
    -framework Cocoa -framework OpenGL -framework IOKit \
    -framework CoreVideo -framework CoreGraphics -framework ImageIO \
    -framework CoreFoundation \
    -lcurl -lpthread -lm -o "$BUILD/litemusic-c"

echo "built $BUILD/litemusic-c"

if [ "$1" = "app" ]; then
    sh "$ROOT/scripts/make-c-app.sh"
fi
