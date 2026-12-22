# Lite-Music

A small, fast music player for macOS and Windows. Built with a **native C17 GUI**
(GLFW + OpenGL 3.2) and a **C server** (libmpv + InnerTube). No Electron, no web
view, no telemetry.

## ✨ Features

- **Native C GUI** — one C17 window on GLFW and OpenGL 3.2, nine themes, Glass theme with a blurred wallpaper
- **YouTube Music via InnerTube** — search, browse, radio queues, no API key needed
- **Home feed** — now playing card, Recommended For You, Recently Played and mood chips
- **Library** — Liked Songs, Recently Played, Playlists and a local folder in the same queue
- **Download from the player** — the download button in Now Playing saves the current song to `~/Music/Lite Music` (MP3 when ffmpeg is installed)
- **High-quality playback** — libmpv with DSP: bass/treble, gain, loudness norm, speed, pitch
- **Command palette** — Cmd+K on macOS, Ctrl+K on Windows: play, skip, shuffle, themes, sleep timer
- **Media keys** — F7 previous, F8 play/pause, F9 next
- **Plugins** — sidebar buttons and panels built with the host controls
- **Discord Rich Presence** — optional, on macOS
- **Smart caching** — reuses cached audio instead of downloading again
- **No telemetry** — settings, history and feed are plain JSON files in your user folder

## 📸 Screenshot

![Lite Music](docs/screenshot-cgui.jpg)

## 🚀 Quick Start

### Download

- **macOS 12+:** unzip `LiteMusic-C-0.6.0.app.zip`, move `LiteMusic-C.app` to Applications, then right-click → Open on the first run (unsigned build). The app is x86_64 and runs through Rosetta on Apple Silicon.
- **Windows 7 SP1 – Windows 11 (64-bit):** run `LiteMusic-0.6.0-Windows-Setup.exe`, or unzip `LiteMusic-0.6.0-Windows-Portable.zip` and start `litemusic-c.exe`.

[**All releases**](https://github.com/out-dated/Lite-Music/releases)

### Build from Source (macOS)

**Prerequisites:** C17 compiler + CMake 3.16+ (`xcode-select --install`), libcurl (included with the command line tools).

```bash
git clone https://github.com/out-dated/Lite-Music.git
cd Lite-Music

# server (libmpv + InnerTube) and native C GUI
cmake -S . -B build
cmake --build build --target litemusic-server -j8
sh scripts/build-c-gui.sh
sh scripts/make-c-app.sh

open dist/LiteMusic-C.app
```

### Build from Source (Windows)

Use an MSYS2 MinGW-w64 shell with `gcc`, `make` and `cmake`. Put the dependency
files in `deps/windows/`:

```
deps/windows/curl/   curl.se win64-mingw zip (include/, lib/, bin/)
deps/windows/mpv/    libmpv dev package (libmpv-2.dll, libmpv.dll.a, include/)
```

The libmpv build from `eko5624/mpv-win64` release `2024-04-29` is the last one
that runs on Windows 7. Then run:

```bash
sh scripts/build-windows.sh
```

The result is in `dist/LiteMusic-C-win64/`. Build the installer with Inno Setup 6:

```
ISCC.exe /DAppVersion=0.6.0 packaging\win\litemusic.iss
```

You can also cross-compile from macOS or Linux with
[zig](https://ziglang.org) 0.15:

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-zig.cmake \
  -DCURL_INCLUDE_DIR=<curl>/include -DCURL_LIBRARY=<curl>/lib/libcurl.dll.a \
  -DLITEMUSIC_MPV_INCLUDE_DIR=<mpv>/include \
  -DLITEMUSIC_MPV_LIBRARY=<mpv>/libmpv.dll.a \
  -DLITEMUSIC_MPV_DLL=<mpv>/libmpv-2.dll \
  -DLITEMUSIC_BUILD_TESTS=OFF -DLITEMUSIC_ENABLE_MPV=ON
cmake --build build-win --target litemusic-c litemusic-server -j4
```

## 🖥 Native C GUI

The GUI in `src/cgui/` is a C17 program on GLFW and OpenGL 3.2. The macOS app
bundle is `LiteMusic-C.app`; on Windows it is `litemusic-c.exe`. Both start the
bundled `litemusic-server` themselves.

Highlights:

- **Glass theme** — a blurred wallpaper behind your covers and panels. Pick a
  light or dark background image in Settings. The blur is made once, so it costs
  nothing per frame.
- **Home feed** with cover-first cards. A card appears only when its real cover
  is ready, and the list keeps its position when new songs load.
- **Command palette** with `Cmd+K` / `Ctrl+K`.
- **Media keys**: F7 previous, F8 play/pause, F9 next. On macOS the song also
  shows in Control Center.
- Quick picks, mood shortcuts, sound presets, sleep timer and session restore.
- **Nine themes**: Crystal, White Frost, Glacier, Paper, Ember, Forest,
  Graphite, Noir and Glass.

## 🔌 Plugins

Lite Music loads plugin libraries at startup and on **Settings → Reload plugins**.
A plugin is a macOS `.dylib` or a Windows `.dll` that exports one symbol:

```c
const LmPluginInfo *lm_plugin_info(const LmHost *host);
```

The full C ABI is in [`include/litemusic/lm_plugin.h`](include/litemusic/lm_plugin.h).
A plugin declares its name, version, up to 8 buttons and a `panel(index, ui)`
callback. Each button appears in the sidebar and in **Settings → Plugins**.
A click opens a panel sheet made by the plugin. The callback runs every frame
and draws its controls with the host `LmUi` helpers: headings, sections,
text, buttons, button rows, sliders, toggles, option chips, text fields and
dividers. The host handles layout, input, scroll, clipping and theme colours.

Plugin folders, checked in this order:

1. `$LM_PLUGIN_DIR` (optional)
2. `~/Library/Application Support/LiteMusic/plugins` (macOS) or
   `%APPDATA%\LiteMusic\plugins` (Windows)
3. `Contents/Resources/plugins` inside the app bundle (macOS) or
   `resources\plugins` next to the exe (Windows)

Two example plugins ship with the app: **Studio Pack** adds a **Sound Lab**
panel with sound presets, tone sliders and a theme picker. **Focus Timer** adds
a **Focus Timer** panel with focus sessions, a custom timer, now-playing
information and playback buttons. Build your own the same way the app builds
them:

```bash
# macOS
clang -std=c17 -O2 -fPIC -dynamiclib -Iinclude plugins/examples/studio_pack.c \
  -o "$HOME/Library/Application Support/LiteMusic/plugins/studio_pack.dylib"

# Windows (MSYS2 MinGW-w64)
gcc -std=c17 -O2 -shared -Iinclude plugins/examples/studio_pack.c \
  -o resources/plugins/studio_pack.dll
```

Then open Settings → Plugins and click **Reload plugins**.

## 🏗 Architecture

```
Lite-Music/
├── src/
│   ├── cgui/               # Native C17 GUI (GLFW + OpenGL 3.2)
│   │   ├── main.c          # Window, event loop, input
│   │   ├── model.c         # Tracks, queue, playback state, IPC client
│   │   ├── view_*.c        # Home, Search, Library, Player, Queue, Settings
│   │   ├── gfx.c           # OpenGL renderer (GLAD on Windows)
│   │   ├── thumbs.c       # Cover download, decode and cache
│   │   ├── background.c    # Blurred wallpaper for the Glass theme
│   │   ├── plugins.c       # Plugin loader (dlopen / LoadLibrary)
│   │   └── platform_win.c  # Windows image picker, media keys, title bar
│   ├── core/               # Player controller, queue, DSP, paths
│   ├── net/                # libcurl, yyjson, InnerTube, stream resolver
│   ├── audio/              # Engine dispatch + mpv backend
│   ├── desktop/            # litemusic-server (daemon)
│   └── cli/                # Headless search/queue/stream tool
├── third_party/
│   ├── glad/               # OpenGL loader (Windows)
│   ├── stb/                # Image decode and write (Windows)
│   ├── mpv/                # Audio-only libmpv framework (macOS)
│   └── yyjson/             # Vendored JSON parser
├── packaging/
│   ├── win/                # Inno Setup script, icon and version resource
│   ├── fonts/              # Inter font
│   ├── backgrounds/        # Default light and dark wallpaper images
│   └── icons-atlas.png     # Icon atlas used by the Windows build
├── plugins/examples/       # Studio Pack and Focus Timer
├── scripts/                # build-c-gui.sh, make-c-app.sh, build-windows.sh
└── .github/workflows/      # macOS build and Windows installer CI
```

**Communication:** GUI ↔ server via **JSON lines** on a local TCP socket
(`127.0.0.1:52023`).
- GUI sends commands: `{"cmd":"search","query":"..."}`, `{"cmd":"play","video_id":"..."}`
- Server emits events: `{"event":"snapshot",...}`, `{"event":"track_list",...}`

## 🎧 Discord Rich Presence

The server shows the song title, the artist and a live progress bar in the
Discord desktop app on macOS. Pausing shows a paused state with no timer.
Closing the app or stopping playback clears the presence. The Windows server
keeps the same API but does not connect to Discord.

One setup step needs a Discord Application ID:

1. Open <https://discord.com/developers/applications> and create a new app.
2. Copy its **Application ID** from the General Information page.
3. Open Settings in Lite Music. Go to **Discord Rich Presence**.
4. Paste the Application ID and click **Apply**.

The setting is saved in `~/.config/litemusic/discord.json`. You can also set
`LITEMUSIC_DISCORD_CLIENT_ID` in the environment.

## 📦 Release Artifacts

| File | Description |
|------|-------------|
| `LiteMusic-C-0.6.0.app.zip` | macOS app bundle (C GUI + server + libmpv) |
| `LiteMusic-0.6.0-Windows-Setup.exe` | Windows installer (Windows 7 SP1 – 11, x64) |
| `LiteMusic-0.6.0-Windows-Portable.zip` | Windows portable folder with `litemusic-c.exe` |

## 📄 License

- App code: MIT
- Bundled libmpv: LGPL-2.1-or-later
- yyjson: MIT · GLFW: zlib/libpng · libcurl: curl licence · stb: public domain / MIT · Inter font: SIL OFL 1.1
