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
PIDS=""
for src in "$ROOT"/src/cgui/*.c; do
    obj="$BUILD/obj-cgui/$(basename "$src" .c).o"
    clang $CFLAGS -c "$src" -o "$obj" &
    PIDS="$PIDS $!"
    OBJS="$OBJS $obj"
done
YY_OBJ="$BUILD/obj-cgui/yyjson.o"
# yyjson.c is large and changes rarely: rebuild it only when its source or
# header is newer than the object.
if [ ! -f "$YY_OBJ" ] || [ "$ROOT/third_party/yyjson/yyjson.c" -nt "$YY_OBJ" ] || \
   [ "$ROOT/third_party/yyjson/yyjson.h" -nt "$YY_OBJ" ]; then
    clang $CFLAGS -c "$ROOT/third_party/yyjson/yyjson.c" -o "$YY_OBJ" &
    PIDS="$PIDS $!"
fi
OBJS="$OBJS $YY_OBJ"
# Shared os path helpers (src/core/os_paths.c).
OS_OBJ="$BUILD/obj-cgui/os_paths.o"
if [ ! -f "$OS_OBJ" ] || [ "$ROOT/src/core/os_paths.c" -nt "$OS_OBJ" ] || \
   [ "$ROOT/include/litemusic/os_paths.h" -nt "$OS_OBJ" ]; then
    clang $CFLAGS -c "$ROOT/src/core/os_paths.c" -o "$OS_OBJ" &
    PIDS="$PIDS $!"
fi
OBJS="$OBJS $OS_OBJ"

# Objective-C helpers: media keys, Now Playing and the image picker.
for src in "$ROOT"/src/cgui/*.m; do
    [ -f "$src" ] || continue
    obj="$BUILD/obj-cgui/$(basename "$src" .m).o"
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        clang -O2 -g -Wall -Wextra -fobjc-arc -fblocks -DGL_SILENCE_DEPRECATION \
            -I"$ROOT/include" -I"$ROOT/src/cgui" -I"$GLFW_INC" \
            -c "$src" -o "$obj" &
        PIDS="$PIDS $!"
    fi
    OBJS="$OBJS $obj"
done
for pid in $PIDS; do
    wait "$pid" || exit 1
done

clang $CFLAGS $OBJS "$GLFW_LIB" \
    -framework Cocoa -framework OpenGL -framework IOKit \
    -framework CoreVideo -framework CoreGraphics -framework ImageIO \
    -framework CoreFoundation -framework MediaPlayer \
    -lcurl -lpthread -lm -o "$BUILD/litemusic-c"

echo "built $BUILD/litemusic-c"

# Example plugins. Custom plugins use the same header and folder rules.
mkdir -p "$BUILD/plugins"
PIDS=""
for src in "$ROOT"/plugins/examples/*.c; do
    [ -f "$src" ] || continue
    name=$(basename "$src" .c)
    out="$BUILD/plugins/$name.dylib"
    if [ ! -f "$out" ] || [ "$src" -nt "$out" ] || \
       [ "$ROOT/include/litemusic/lm_plugin.h" -nt "$out" ]; then
        clang -std=c17 -O2 -fPIC -dynamiclib -Wall -Wextra \
            -I"$ROOT/include" "$src" -o "$out" &
        PIDS="$PIDS $!"
    fi
done
for pid in $PIDS; do
    wait "$pid" || exit 1
done

if [ "$1" = "app" ]; then
    sh "$ROOT/scripts/make-c-app.sh"
fi
