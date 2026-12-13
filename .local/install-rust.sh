#!/usr/bin/env bash
# Install rustup locally in .local/rustup

set -e

LITEMUSIC_ROOT="/Users/apple/Documents/Projects/Lite-Music"
export RUSTUP_HOME="$LITEMUSIC_ROOT/.local/rustup"
export CARGO_HOME="$LITEMUSIC_ROOT/.local/cargo"

mkdir -p "$RUSTUP_HOME" "$CARGO_HOME/bin"

if [ ! -f "$CARGO_HOME/bin/rustup" ]; then
    echo "Installing rustup to $CARGO_HOME/bin/rustup..."
    curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y --no-modify-path --profile minimal --default-toolchain stable
else
    echo "rustup already installed at $CARGO_HOME/bin/rustup"
fi

# Ensure cargo is in PATH for this session
export PATH="$CARGO_HOME/bin:$PATH"

# Install tauri-cli if not present
if ! command -v cargo-tauri &> /dev/null; then
    echo "Installing tauri-cli..."
    cargo install tauri-cli --locked
else
    echo "tauri-cli already installed"
fi

echo "Done. Run 'source $LITEMUSIC_ROOT/.local/env.sh' to use the local toolchain."