# Lite-Music

A tiny, fast music player for macOS. Built with **pure Rust (egui/eframe)** GUI + **C daemon** (libmpv + InnerTube). No Electron, no Tauri, no web tech — native metal all the way.

## ✨ Features

- **Frosted glass look, nine themes** — Obsidian, Graphite, Paper, Ember, Forest, White Frost, Frost Night, Glacier, Noir
- **YouTube Music via InnerTube** — search, browse, radio queues, no API key needed
- **For You feed** — suggestions built from the tracks you played, cached on disk
- **Local folder** — point Settings at a folder on this Mac and play those files in the same queue
- **Downloads to MP3** — uses ffmpeg when it is installed, keeps the original file when it is not
- **High-quality playback** — libmpv with DSP: bass/treble, gain, loudness norm, speed, pitch
- **Smart caching** — reuses cached audio instead of downloading again
- **Tiny footprint** — 17 MB app bundle, no telemetry

## 📸 Screenshot

![Lite Music](docs/screenshot.jpg)

## 🚀 Quick Start

### Download (macOS 12+)

[**Download Lite Music 0.5.0**](https://github.com/out-dated/Lite-Music/releases/latest) — drag to Applications, run.

> ⚠️ First run: right-click → Open (unsigned binary). Requires macOS 12+ (Monterey). This build is x86_64 and runs through Rosetta on Apple Silicon.

### Build from Source

**Prerequisites:**
- Rust 1.75+ (`rustup install stable`)
- C17 compiler + CMake 3.16+ (`xcode-select --install`)
- libcurl (included in Xcode CLI tools)

```bash
# Clone
git clone https://github.com/out-dated/Lite-Music.git
cd Lite-Music

# Build C daemon (libmpv + InnerTube)
cmake -S . -B build
cmake --build build

# Build Rust GUI
cd gui && cargo build --release

# Run
./gui/target/release/litemusic-gui
```

## 🏗 Architecture

```
Lite-Music/
├── gui/                    # Pure Rust GUI (egui/eframe)
│   ├── src/
│   │   ├── main.rs         # App entry, state, daemon IPC
│   │   ├── theme.rs        # Liquid glass theme (THEME_MIDNIGHT)
│   │   ├── glass.rs        # Blur/frost utilities
│   │   ├── views/          # Stage, queue, player bar, overlays
│   │   └── model.rs        # Track, queue, playback state
│   └── Cargo.toml
├── src/
│   ├── core/               # Player controller, queue, DSP, track
│   ├── net/                # libcurl, yyjson, InnerTube, stream resolver
│   ├── audio/              # Engine dispatch + mpv backend
│   ├── cli/                # Headless search/queue/stream tool
│   └── ui/                 # ncurses terminal player (legacy)
├── third_party/
│   ├── mpv/                # Audio-only libmpv 0.41.0 (8 MB dylib)
│   └── yyjson/             # Vendored JSON parser
└── build/                  # CMake output (daemon binary)
```

**Communication:** Rust GUI ↔ C daemon via **JSON Lines** over stdin/stdout.
- GUI sends commands: `{"cmd":"search","query":"..."}`, `{"cmd":"play","video_id":"..."}`
- Daemon emits events: `{"event":"snapshot",...}`, `{"event":"track_list",...}`

## 🎨 GUI Highlights

| Feature | Implementation |
|---------|----------------|
| Liquid glass | `egui` custom theme + `NSVisualEffectView` blur (macOS) |
| Animated transitions | Per-frame interpolation, 60 FPS |
| Search bar | Live debounced (250ms), related queries + tracks |
| Player bar | Transport, seek slider, volume, DSP popover |
| Queue | Drag-reorder, radio mode, now-playing highlight |
| Preferences | Theme picker, audio profile persistence |

## 🔧 Build Details

### C Daemon (libmpv + InnerTube)

```bash
cmake -S . -B build
cmake --build build
# Binary: build/litemusic-daemon
```

- Bundled audio-only libmpv (LGPL-2.1) in `third_party/mpv/`
- Vendored yyjson for JSON parsing
- 8 test binaries, all passing

### Rust GUI

```bash
cd gui
cargo build --release
# Binary: gui/target/release/litemusic-gui
```

- Dependencies: `eframe`, `egui`, `serde`, `tokio`, `anyhow`
- Theme: `THEME_MIDNIGHT` — dark liquid glass palette

## 📦 Release Artifacts

| File | Description |
|------|-------------|
| `LiteMusic.app` | Complete macOS app bundle (GUI + daemon + icon) |
| `litemusic-daemon` | C daemon standalone |
| `litemusic-gui` | Rust GUI standalone |

## 📄 License

- C daemon: MIT (your code) + LGPL-2.1 (libmpv) + ISC (yyjson)
- Rust GUI: MIT
- Bundled libmpv built from source: LGPL-2.1-or-later

---

**Built with 🦀 Rust + C • Designed for macOS • Zero bloat**