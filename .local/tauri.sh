#!/usr/bin/env bash
# Run Tauri commands with local toolchain

set -e

LITEMUSIC_ROOT="/Users/apple/Documents/Projects/Lite-Music"
source "$LITEMUSIC_ROOT/.local/env.sh"

cd "$LITEMUSIC_ROOT/desktop"
exec "$@"