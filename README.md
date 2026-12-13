# Lite-Music

Small music player in C17. It asks the YouTube Music InnerTube endpoints for
search, browse and playback queues, resolves an audio URL, and plays it with
a small engine. There is no bundled browser and no heavy runtime.

Status: Phase 4 Step 1 is done. The skeleton, HTTP/JSON, InnerTube, stream
resolution, the playback controller, a terminal UI, live search suggestions
and libmpv DSP controls work. Caching, the graphical shell and hardening
are still open.

## Layout

```
include/litemusic/   public headers, with ownership rules in comments
src/core/            data structs and the thread-safe player controller
src/net/             libcurl session, yyjson helpers, InnerTube, stream resolver
src/cli/             headless search / album / queue / stream tool
src/audio/           engine dispatch and the libmpv backend (optional)
src/ui/              ncurses terminal player
tests/               standalone test programs and recorded fixtures
third_party/yyjson/  vendored JSON library 0.13.0
third_party/mpv/     audio-only libmpv 0.41.0 (8.1 MB, one dylib)
```

## Build

Needs a C17 compiler, CMake 3.16 or newer, libcurl with headers, and pthreads.
libmpv is optional: without it the rest builds, and the playback factory
returns `LM_ERR_UNSUPPORTED`.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The project carries its own libmpv 0.41.0, built with audio only: one
`third_party/mpv/lib/libmpv.2.dylib` of 8.1 MB, plus the mpv client header
in `third_party/mpv/include`. CMake finds both automatically. It links only
macOS system libraries, so the app needs no other installed mpv.

To use an installed mpv instead:

```sh
sudo port install mpv      # MacPorts, then reconfigure with pkg-config
```

Override the bundled build with
`-DLITEMUSIC_MPV_INCLUDE_DIR=...` and `-DLITEMUSIC_MPV_LIBRARY=...`.
The bundled dylib is LGPL-2.1-or-later; check the licences before you share
a binary.

## Test

All eight tests run offline:

```sh
ctest --test-dir build --output-on-failure
```

`test_http` and `test_suggest` also check the real network when
`LM_LIVE_SMOKE=1` is set. The suggest smoke opens the worker, queries
"daft punk", and expects related queries and matching tracks:

```sh
LM_LIVE_SMOKE=1 ./build/tests/test_suggest
```

`test_dsp` checks the filter chain, clamping and the saved audio profile.

## Try the network and resolver

```sh
./build/litemusic-cli search "never gonna give you up"
./build/litemusic-cli album MPREb_dcYZhAh5urI
./build/litemusic-cli queue dQw4w9WgXcQ
./build/litemusic-cli stream dQw4w9WgXcQ
```

Output columns: index, video id, title, artists, album, duration.
`queue` uses the automix radio id `RD<videoId>` when no playlist id is given.
`stream` prints the resolved audio URL, MIME type, itag and expiry. It does
not play anything.

## Play

```sh
./build/litemusic-ui                # then press / and type a search
./build/litemusic-ui "daft punk"    # start with results
./build/litemusic-ui --play dQw4w9WgXcQ   # play one video and its radio
```

Keys: `/` live search, Enter play, arrows or `j`/`k` move, space pause,
`n` next, `p` previous, `s` stop, `a` audio/DSP, `+`/`-` volume, `q` quit.

### Live search

Press `/` and type. Related queries and matching tracks appear without
pressing Enter after a 250 ms debounce. The fetch runs on a worker thread,
so audio keeps playing. Up/Down selects a related query or track, Enter
searches the query or plays the track, Esc closes, Ctrl-U clears.

### Audio / DSP

Press `a` for the popover. Bass (`[`/`]`), gain (`;`/`'`), normalization
(`m`), speed (`,`/`.`), pitch (`<`/`>`), presets (`1`–`4`) and Reset All
(`0`) are applied live through libmpv `af`/`speed`, clamped, and saved to
`~/.config/litemusic/audio.conf` (or `$XDG_CONFIG_HOME/litemusic/audio.conf`).

### Videos that need a login

Some songs answer `/player` with `LOGIN_REQUIRED` ("Sign in to confirm
you're not a bot"). For those, the UI asks for 15 seconds whether to
download the song with `yt-dlp`. If you press nothing, it downloads
automatically and plays the file. `n` skips the track.

Needs yt-dlp on the machine. Install the current binary:

```sh
curl -L -o ~/.local/bin/yt-dlp \
  https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_macos
chmod +x ~/.local/bin/yt-dlp
```

Downloads go to `~/.cache/litemusic/audio` and stay there, so the next
play starts from the file with no prompt.

## App bundle

```sh
cmake --build build --target litemusic-app
open "build/Lite Music.app"
```

This makes a macOS app bundle with the icon from `icon.png`. The bundle
opens Terminal and runs the terminal UI there, because the player needs a
TTY. Size is about 11 MB, including the bundled libmpv.
