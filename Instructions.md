# Lite-Music — Project Instructions

Last updated: Phase 4 Step 1 complete, Rust GUI builds, app bundle created (2026-12-13).

This file records what exists, how it is built, and what must be done next.
Keep it current at the end of every phase.

## Goal

A small, fast music player in C17. It gets search results, metadata and
watch queues from YouTube Music's InnerTube endpoints, resolves audio
streams, and plays them with a small engine. There is no bundled browser
and no heavy runtime. Patterns follow LiMusic (InnerTube + libmpv, separate
layers).

## Rules for this project

- C17 only. Build with `-Wall -Wextra -Wpedantic` and fix all warnings.
  Do not use GNU-only extensions without a guard.
- Core and network modules never call `exit()` or `abort()` on recoverable
  errors. They return `lm_status` and write a message into `char err[256]`.
- Every heap value has an owner. `*_init` / `*_free` pairs are mandatory.
  Do not share owned pointers between structs; copy them.
- No global mutable state except the curl global init, which is reference
  counted with `pthread_once`. Pass state structs as arguments.
- InnerTube client values live in `lm_innertube_config`, not in string
  literals spread across files.
- Stream lookup stays behind the `stream_resolver` interface, playback
  behind the `player_engine` interface, and the UI will talk only to the
  player controller.

## Repository tree

```
Lite-Music/
├── CMakeLists.txt              build: C17, warnings, curl, threads, mpv
├── README.md                   short overview and commands
├── Instructions.md             this file
├── .gitignore
├── include/litemusic/
│   ├── status.h                lm_status enum, LM_ERR_BUF, lm_err_set
│   ├── util.h                  lm_str_dup, lm_str_replace
│   ├── track.h                 lm_track struct and setters
│   ├── queue.h                 lm_queue struct and operations
│   ├── player_state.h          playback status enum and state struct
│   ├── innertube_config.h      client profiles, key, locale, limits
│   ├── innertube.h             search / browse / queue API and parsers
│   ├── stream_resolver.h       lm_stream and resolver interface
│   ├── player_engine.h         engine ops, listener, mpv factory
│   ├── player.h                playback controller and snapshots
│   ├── dsp.h                   audio filter settings, presets, persistence
│   ├── http.h                  lm_http session, request, response
│   ├── json.h                  lm_json document and path helpers
│   └── search_suggest.h        debounced live query/track suggestions
├── src/core/
│   ├── status.c                status names, formatted error messages
│   ├── util.c                  string duplication helpers
│   ├── track.c                 deep copy, free, field setters
│   ├── queue.c                 growable array, push/pop/remove, wrap
│   ├── player_state.c          volume and position clamping, errors
│   ├── innertube_config.c      ANDROID_MUSIC / ANDROID_VR profiles
│   ├── dsp.c                   clamping, mpv af chain, presets, config file
│   └── player.c                queue controller, mutex, tick, advance
├── src/net/
│   ├── http.c                  libcurl easy handle, cookies, size limit
│   ├── json.c                  yyjson DOM wrapper and dot-path lookup
│   ├── innertube.c             request bodies, row parsers, continuation
│   ├── stream_resolver.c       /player calls and audio format choice
│   ├── local_resolver.c        resolver decorator for downloaded files
│   ├── search_suggest.c        worker thread: Google suggest + track hits
│   └── ytdlp.c                 runs yt-dlp to fetch refused videos
├── src/audio/
│   ├── player_engine.c         engine wrapper and dispatch
│   └── mpv_engine.c            libmpv backend, stub when not available
├── src/cli/main.c              search / album / queue / stream tool
├── src/ui/main.c               ncurses player: live search, DSP, transport
├── tests/
│   ├── CMakeLists.txt          builds and registers eight tests
│   ├── test_util.h             CHECK macros, TEST_RESULT
│   ├── test_core.c             track, queue, player state, config
│   ├── test_json.c             JSON paths, bad input, flags
│   ├── test_http.c             argument checks, transport, live smoke
│   ├── test_innertube.c        fixture replay, legacy shapes, errors
│   ├── test_stream.c           player parsing, format choice, errors
│   ├── test_player.c           mock engine/resolver, queue advance
│   ├── test_dsp.c              clamping, af chain, presets, persistence
│   ├── test_suggest.c          suggest parsing, limits, live smoke
│   └── fixtures/
│       ├── search_songs.json          recorded song search page 1
│       ├── search_songs_page2.json    recorded continuation page
│       ├── browse_album.json          recorded album browse (EML layout)
│       ├── watch_queue.json           recorded automix queue
│       ├── player_audio.json          recorded player audio formats
│       └── make_fixtures.py           trims recorded files into fixtures
├── icon.png                    4096 px source image
├── packaging/
│   ├── Info.plist              macOS app bundle settings
│   ├── icon.icns               app icon, made from icon.png (1024 px)
│   ├── launcher                opens Terminal for the app
│   ├── start-ui                runs litemusic-ui with the bundled libmpv
│   └── make-app.sh             builds "Lite Music.app"
├── third_party/yyjson/         yyjson 0.13.0 (yyjson.c, yyjson.h)
└── third_party/mpv/
    ├── include/mpv/client.h    mpv 0.41.0 client header (ISC)
    └── lib/libmpv.2.dylib      audio-only libmpv, 8.1 MB, one file
```

## Build targets

- `yyjson` — static library from the vendored single file.
- `litemusic_core` — `src/core` data structs; links pthreads, no curl/JSON.
- `litemusic_net` — `src/net`; links core, yyjson, `CURL::libcurl`.
- `litemusic_player` — `src/core/player.c`; links net and pthreads.
- `litemusic_audio` — engine wrapper plus mpv backend (or its stub).
- `litemusic-cli` — headless tool on `litemusic_net`.
- `litemusic-ui` — ncurses player on `litemusic_audio` + `litemusic_player`.
- Six test binaries in `tests/`.

`LITEMUSIC_ENABLE_MPV` is ON by default. CMake finds the bundled
`third_party/mpv/lib/libmpv.2.dylib` and `third_party/mpv/include`
automatically. `LITEMUSIC_MPV_INCLUDE_DIR` and `LITEMUSIC_MPV_LIBRARY`
override them, then pkg-config for `mpv` is tried. If nothing is found it
prints `libmpv not found`, sets `LITEMUSIC_HAVE_MPV=0`, and the mpv factory
returns `LM_ERR_UNSUPPORTED`. The explicit path form adds
`-Wl,-rpath,<lib dir>`, because a bundled dylib loads its dependencies
through `@rpath`.

`third_party/mpv/include/mpv/client.h` is the mpv 0.41.0 client header (ISC).
The dylib is a custom audio-only build; see the machine notes below.

`litemusic_player` needs `litemusic_net` only because the controller takes
a resolver pointer; it includes the interface headers, not curl.

## Build and test commands

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
LM_LIVE_SMOKE=1 ./build/tests/test_http
```

Machine notes (this Mac):

- CMake is not installed system-wide. The current build used a portable
  CMake 3.30.5 unpacked under the system temp folder (the exact path
  changes); reinstalling it there or `sudo port install cmake` both work.
  The built binaries run without CMake.
- libcurl 7.85.0 comes from the command line tools SDK.
- libmpv is not installed through MacPorts, and sudo needs a password here.
  `third_party/mpv/lib/libmpv.2.dylib` is a custom build: mpv 0.41.0 +
  FFmpeg 7.1 with audio only. It is one 8.1 MB file that needs only macOS
  system libraries. CMake picks it up with no extra flags.
- How the dylib was built (all static, no video):
  - FFmpeg 7.1 with `--disable-everything --enable-static --enable-pic`,
    protocols file/pipe/http/https/tcp/tls, securetransport, mov/matroska/
    mp3/ogg/flac/wav/aac demuxers, aac/mp3/opus/vorbis/flac/alac/pcm
    decoders, no zlib/bzlib; LGPL 2.1.
  - freetype 2.13.3 (no zlib/png/harfbuzz), fribidi 1.0.15, harfbuzz 10.0.1,
    libass 0.17.4 (no fontconfig), libplacebo 7.349.0 (no GL/Vulkan).
  - mpv `-Dlibmpv=true -Dcplayer=false -Dgl=disabled -Dvulkan=disabled`,
    coreaudio on, all other audio/video outputs and extras off, then
    `strip -x`.
  - One local patch: `osdep/utils-mac.c` moved out of the `cocoa` block in
    `meson.build`, because the coreaudio code calls `cfstr_from_cstr()` and
    that file was not compiled with `-Dcocoa=disabled`.
  - Licence: LGPL-2.1-or-later for mpv and FFmpeg as built, plus the
    dependency licences. Keep the source offer in mind if you share a
    binary.
- Playback checks: `dQw4w9WgXcQ` played through `lm_player` and through
  `litemusic-ui`, status `playing`, position advanced, duration 213089 ms,
  pause worked, automix queue had 25 tracks.

## CLI

```sh
./build/litemusic-cli search "never gonna give you up"
./build/litemusic-cli search "rick astley" EgWKAQIIAWoKEAkQBRAKEAMQBA%3D%3D
./build/litemusic-cli album MPREb_dcYZhAh5urI
./build/litemusic-cli queue dQw4w9WgXcQ
./build/litemusic-cli queue dQw4w9WgXcQ RDdQw4w9WgXcQ
./build/litemusic-cli stream dQw4w9WgXcQ
```

`album` takes a browse id (`MPREb_…`, `VLPL…`, `UC…`). `queue` uses
`RD<videoId>` when no playlist id is given. `stream` prints the resolved
audio URL, MIME, itag and expiry, and plays nothing.

## App bundle

```sh
cmake --build build --target litemusic-app   # makes build/Lite Music.app
```

The bundle is about 11 MB: the UI binary, `libmpv.2.dylib`, the launcher and
`icon.icns`. The icon comes from `icon.png` (4096 px) via `sips` and
`iconutil`; `packaging/icon.icns` holds 16 to 1024 px sizes. The bundle
executable opens Terminal, because the curses UI needs a TTY, then runs
`start-ui`. The copied binary gets `@loader_path` as an rpath and
`DYLD_FALLBACK_LIBRARY_PATH` points at its own folder, so the app works when
moved away from the project. Double-clicking the app was not tested.

## UI

```sh
./build/litemusic-ui                 # start, then press / and type a search
./build/litemusic-ui "daft punk"     # start with results already loaded
./build/litemusic-ui --play dQw4w9WgXcQ   # play one video and its radio
```

Keys: `/` live search, Enter play the selected hit or commit the query,
arrows or `j`/`k` move, space pause/resume, `n` next, `p` previous, `s`
stop, `+`/`-` volume, `a` audio/DSP popover, `q` quit. Enter fetches the
automix radio queue for the hit. The UI renders from `lm_player_snapshot()`
only; a tick runs at 4 Hz.

### Live search (Step 1)

`/` opens the live search panel. Every keystroke calls
`lm_suggest_query()`; the worker in `src/net/search_suggest.c` debounces
for 250 ms, then fetches Google suggest related queries and one InnerTube
search. Results appear without pressing Enter. The UI polls with
`lm_suggest_poll()` each loop, so typing never blocks audio. A generation
counter in the worker plus a query comparison in the UI discard stale
answers, so fast typing cannot flash an old result.
Up/Down move through related queries (`?` rows) and matching tracks (`>`
rows); Enter searches a selected query or plays a selected track, Esc
closes, Ctrl-U clears the input.

### Audio / DSP (Step 1)

`a` opens the popover. It edits `lm_dsp_settings` and applies them through
`lm_player_apply_dsp()`, which sets mpv `af` and `speed` under the player
lock:

- `[` / `]` bass -12..+12 dB (low-shelf `bass=g=`)
- `;` / `'` preamp gain -12..+12 dB (`volume=`)
- `m` loudness normalization (`loudnorm=I=-14:TP=-1.5:LRA=11`)
- `,` / `.` speed 0.75x..1.5x (mpv `speed`)
- `<` / `>` pitch -12..+12 semitones (asetrate/atempo)
- `1` Neutral, `2` Bass Boost, `3` Vocal, `4` Normalized, `0` Reset All

Every change is clamped and saved to `$XDG_CONFIG_HOME/litemusic/audio.conf`
(or `~/.config/litemusic/audio.conf`), then restored at startup before the
first track plays. Non-finite values from the config file are rejected.

When `/player` answers `LOGIN_REQUIRED` (login or bot check), the UI asks
"Download with yt-dlp? [Y/n]" and shows a 15 second countdown. `y` or no
answer downloads the song; `n` skips it. The download goes to
`~/.cache/litemusic/audio/<videoId>.<ext>` with
`yt-dlp -f bestaudio/best --print after_move:filepath`. The file is then
played through `lm_local_resolver_cache()` and stays cached: later plays
use it before any network call. `lm_local_resolver` checks that directory
on every resolve. If yt-dlp is missing, the UI reports it and plays the
next queue track.

yt-dlp lookup order: `$LITEMUSIC_YTDLP`, `yt-dlp` in PATH,
`~/.local/bin/yt-dlp`. The pip version (2025.10) failed with HTTP 403 and
"page needs to be reloaded"; the current release binary (2026.12.06) works.

## Phase 1 (done) — skeleton, HTTP and JSON

Status codes and error buffers, owned string helpers, `lm_track`, `lm_queue`,
`lm_player_state`, one config struct, a reusable libcurl session with
cookies/redirects/timeouts/size cap, and a yyjson wrapper with dotted paths
and typed defaults. Six original unit tests pass.

## Phase 2 (done) — InnerTube search, browse and watch queue

- Default search client is `ANDROID_MUSIC` (web layouts only return videos,
  `WEB_REMOTE` is rejected). Request bodies and headers are built once in
  `innertube.c`; visitorData is captured and reused.
- Search, continuation (including `continuationContents` pages), browse
  (legacy and Element/EML layouts), and watch queue (including wrapper
  primary rows) are parsed defensively. Rows without a video id are
  skipped, duplicates removed, subtitles split into artist/album/duration,
  widest thumbnail chosen.
- Public API: search, search_continue, browse with `lm_browse_info`,
  watch_queue, plus parse-only functions for fixtures.
- Verified live: 20 songs per search page, 20 more per continuation, album
  with 10 tracks, automix radio queue, 4/4 tests then.

## Phase 3 (done) — stream resolution and playback control

### Stream resolver (`src/net/stream_resolver.c`)

- `lm_stream` owns `url`, `mime_type` and stores `expires_at_unix_ms`,
  `itag`, `bitrate`. Init/free/copy provided.
- `lm_stream_resolver` is an ops/impl pair so a different resolver can
  replace it. `lm_stream_resolver_innertube_open(cfg)` deep copies the
  config and opens its own HTTP session.
- The resolver POSTs `videoId`, `contentCheckOk`, `racyCheckOk` and the
  client context to `https://www.youtube.com/youtubei/v1/player`.
- Use `lm_innertube_config_init_vr()`: the plain music client now answers
  `LOGIN_REQUIRED` for `/player`, while `ANDROID_VR` (1.60.19, Android 12,
  Quest 3) returns direct URLs. `lm_innertube_config` gained optional
  `device_make` / `device_model`, sent when set.
- `lm_stream_parse_player()` is the single parsing path used by the live
  call and the tests. It checks `error`, then `playabilityStatus.status`
  (`OK` required), then walks `adaptiveFormats` (falls back to
  `formats`), ignores non-audio mime types, prefers `audio/mp4`, then the
  highest bitrate. A format with only `signatureCipher` returns
  `LM_ERR_UNSUPPORTED` with a clear message. Expiry is computed from
  `streamingData.expiresInSeconds`.
- Verified live: `stream dQw4w9WgXcQ` resolved an audio/mp4 itag 140 URL,
  and a ranged request returned HTTP 206 with `audio/mp4` data.

### Player engine (`src/audio/`)

- `lm_player_engine` wraps an ops table with a caller-owned `impl`.
  Operations: load(url, start_ms), play, pause, seek, set_volume,
  get_time, set_listener, destroy. `lm_player_engine_wrap` takes ownership
  of `impl`; free unregisters and destroys it.
- `lm_player_engine_mpv_create()` is the default backend. It sets
  `vid=no`, `audio-display=no`, `idle=yes`, `terminal=no`, `osc=no`,
  `ytdl=no`, `config=no`, then runs a pthread event loop. `END_FILE` with
  reason EOF sends `LM_ENGINE_EVENT_ENDED`; reason ERROR sends
  `LM_ENGINE_EVENT_ERROR` with the mpv message. Time comes from the
  `time-pos` and `duration` properties.
- Event callbacks run on the engine thread and must only set flags.

### Player controller (`src/core/player.c`)

- Owns a deep-copied queue, current index, current stream, state and a
  mutex. The engine and resolver are injected and not owned.
- One `lm_stream_resolver_resolve()` retry per track on failure, then the
  state goes to `LM_PLAYBACK_ERROR` with the message.
- `lm_player_tick()` processes end/error flags and refreshes position and
  duration. A natural end advances to the next track; after the last track
  it stops and does not wrap. `next()` and `prev()` do wrap.
- `lm_player_snapshot()` returns a deep copy of the state plus index and
  queue count; safe from another thread.
- `lm_player_stop()` pauses and seeks the engine to 0, so stop then play
  restarts the track. `lm_player_set_queue()` clears pending end/error
  flags, so a stale event cannot start the replacement queue.
- Engine lifetime rule: free/stop the engine before `lm_player_destroy()`;
  free the resolver after the player.
- Limitation: resolution runs while the player mutex is held. A slow
  network stalls snapshots for the duration of that call.

## Tests (Phase 1–4 Step 1, all pass)

- `test_core`: ownership, queue operations, clamping, config defaults and
  validation.
- `test_json`: nested paths, defaults, malformed input, lenient flags.
- `test_http`: bad arguments, connection refused, live HTTPS when
  `LM_LIVE_SMOKE=1`.
- `test_innertube`: recorded search, continuation, album, legacy rows,
  web video fallback, API errors, empty and malformed bodies.
- `test_stream`: recorded player response chooses itag 140, webm-only
  choice, expiry, copy, signatureCipher error, LOGIN_REQUIRED error, API
  error, missing streamingData, malformed JSON.
- `test_player`: mock engine and resolver cover play/pause/toggle, seek and
  volume clamping, position polling, natural end advancing, next/prev
  wrap, end of queue stopping, resolve failure with one retry, empty
  queue, engine error event, stop rewinding the engine, and a stale end
  event not starting a replacement queue.
- `test_dsp`: neutral chain, filter construction, clamping (including
  NaN/Inf), presets and save/load round trip.
- `test_suggest`: suggest parsing, empty/non-string entries, the 10-query
  limit, malformed shapes and the worker's empty-query lifecycle; opens
  the real worker when `LM_LIVE_SMOKE=1`.

Result: 8/8 test binaries pass. Build has no warnings on macOS with
AppleClang 14. Real audio playback was run and works (see machine notes).
Live suggestion smoke: 10 related queries and 6 matching tracks for
"daft punk".

## Work left (detailed)

### Phase 4 — Step 1 done, Steps 2–3 and hardening next

1. Done (Step 1): live debounced related-search fetcher in
   `search_suggest.c` (worker thread, 250 ms debounce, generation guard)
   wired into the UI's `/` panel, and DSP controls applied to libmpv
   (`af` + `speed`) with clamping, presets and config persistence.
2. Done: ncurses UI in `src/ui/main.c` and `litemusic-ui`. It wires the
   real resolver (`lm_innertube_config_init_vr`) and the music client
   (`lm_innertube_config_init`), the mpv engine and the controller, and
   runs a 4 Hz loop. It shows a results list, now playing, position bar,
   volume and status, and has search, play, pause, next/prev, stop,
   audio and volume keys. `--play <videoId>` plays one video without a
   search.
3. Done: playback is exercised from the UI. A separate `play` CLI command
   is still missing; `litemusic-cli stream` only prints the URL.
4. Next (Step 2): translucent modern shell, lower-middle search bar with
   slide-up focus animation, theater/mini-player modes, and a graphical
   audio popover. The curses UI already handles the state and keys; a
   compositor-aware frontend would render them.
5. Next (Step 3): seek keys and a queue pane, animation/scroll polish,
   compositor/blur fallbacks, and rapid-skip hardening.
6. Next: caching. Bounded in-memory LRU for search/browse metadata,
   optional disk cache in `$XDG_CACHE_HOME/litemusic` with timestamps,
   cached thumbnail URLs only (never audio).
7. Next: hardening. Retry transport errors with backoff, re-resolve when
   `expires_at_unix_ms` has passed or playback returns 403, reject empty
   queues, handle queue changes while playing, free temporaries on all
   error paths, add malformed JSON corpus tests.
8. Still to check by hand: seek, skip keys with a real queue, natural end
   advancing to the next track, and volume keys. The UI's seek keys are
   not bound yet (the controller supports `lm_player_seek`).
9. yt-dlp fallback (done): see the UI section. Files stay in the cache;
   there is no size limit or eviction yet, and `--play` uses it too.

### Fixes worth doing with Phase 4

- Resolve outside the controller mutex (resolve a copy, then lock and
  load) so UI snapshots never block on the network.
- `lm_player_play()` after an error only restarts when position is 0;
  define one clear retry rule and test it.
- Add an `lm_player_queue_snapshot()` for the UI queue pane instead of
  duplicating the queue in UI code.
- Consider a second playback client (e.g. `IOS` or `TVHTML5`) as a
  fallback when `ANDROID_VR` starts requiring a PoToken. The resolver
  interface already allows a fallback chain inside one implementation.
- Support `signatureCipher` or pick a client that never needs it. Right
  now those formats fail with a clear error.

## Known risks and design notes

- InnerTube payloads and client checks change. Keep paths in one place,
  return partial results, log missing shapes. `/player` is the most
  fragile endpoint: `ANDROID_MUSIC` now needs a login. A PoToken may
  become necessary.
- Stream URLs expire (about 6 hours in the recorded response) and are
  bound to the requesting IP. Re-resolve on expiry or 403.
- The API key and client versions are public but can rotate. They are
  configurable in one struct.
- The UI has no cache, no seek keys and no queue pane. Its search list
  scrolls. Suggestion fetches run on a worker thread, but committing a
  search and starting a track still block the UI for about a second.
- Live suggestions depend on Google's undocumented suggest endpoint
  (`client=firefox&ds=yt`). If it changes, the panel falls back to the
  matching InnerTube tracks. Suggestion tracks use the music client, so a
  login/bot wall does not affect the query list.
- Some videos return `LOGIN_REQUIRED` ("Sign in to confirm you're not a
  bot") from `/player` with every tested client version (1.60.19 to
  1.65.10). It is per video, not IP-wide: `dQw4w9WgXcQ` still resolves.
  The yt-dlp path handles those; a second player client or a PoToken
  would avoid the download.
- The download cache has no limit and no cleanup. Delete
  `~/.cache/litemusic/audio` by hand to free space.
- The `.app` launcher opens Terminal; it does not draw its own window.
  Double-click behaviour was not checked here.
- No global CMake install on this machine; see build notes.

## Next action

Step 1 is done and verified (8/8 tests, live suggest smoke). Next: seek
keys and a queue pane, then Step 2's graphical translucent shell and
theater/mini-player modes, then caching and the hardening list. Add a
second `/player` client as a fallback for the login/bot check.

## Current Rust GUI Status (2026-12-13)

**C daemon**: Fully working and tested. Located at `build/litemusic-daemon` and `LiteMusic.app/Contents/MacOS/`. Communicates via JSON lines over stdin/stdout. Search, suggest, play, queue, and playback all verified.

**Rust GUI (egui/eframe)**: Source at `gui/src/main.rs`. Implements liquid glass aesthetics (THEME_MIDNIGHT), search bar with live suggestions, library results, queue, player bar with transport/seek/volume/DSP, and preferences. **Fixed**: Bracket/brace mismatch in `render_library` (missing closing brace for ScrollArea closure). Theme const converted to function for const compatibility. Slider `.min_width()` replaced. Builds successfully in release mode.

**App bundle**: Complete at `LiteMusic.app/` with:
- `Contents/MacOS/litemusic-daemon` - C daemon
- `Contents/MacOS/litemusic-gui` - Rust GUI binary
- `Contents/Resources/icon.png` - 4096px app icon
- `Contents/Info.plist` - Bundle metadata

**Next priority**: Test full integration by launching the app bundle, verify daemon + GUI communication works end-to-end.
