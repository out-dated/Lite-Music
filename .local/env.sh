#!/usr/bin/env bash
# Local development environment for Lite-Music
# Source this file: source .local/env.sh

export LITEMUSIC_ROOT="/Users/apple/Documents/Projects/Lite-Music"
export CARGO_HOME="$LITEMUSIC_ROOT/.local/cargo"
export RUSTUP_HOME="$LITEMUSIC_ROOT/.local/rustup"
export PATH="$CARGO_HOME/bin:$LITEMUSIC_ROOT/.local/node/bin:$PATH"
export NPM_CONFIG_CACHE="$LITEMUSIC_ROOT/.local/npm-cache"
export NPM_CONFIG_PREFIX="$LITEMUSIC_ROOT/.local/node"

# For Tauri to find the local cargo
export TAURI_CLI_CARGO="$CARGO_HOME/bin/cargo"

echo "Lite-Music local env loaded:"
echo "  CARGO_HOME=$CARGO_HOME"
echo "  RUSTUP_HOME=$RUSTUP_HOME"
echo "  NPM_CONFIG_CACHE=$NPM_CONFIG_CACHE"
echo "  NPM_CONFIG_PREFIX=$NPM_CONFIG_PREFIX"