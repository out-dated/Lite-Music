/*
 * litemusic-daemon - headless JSON bridge for the Tauri desktop UI.
 *
 * One JSON object per line on stdin, one JSON event per line on stdout. The
 * daemon owns the real InnerTube clients, resolver, mpv engine and player
 * controller, so the Rust side stays thin and all playback logic remains in
 * the existing C core.
 *
 * Threading:
 *   - the main thread reads and executes commands (search, play, ...);
 *   - a tick thread refreshes the player at 4 Hz and emits snapshots only
 *     when something changed. Slow network commands therefore never freeze
 *     the progress bar.
 *   - stdout writes are serialised with a mutex.
 *
 * Lifetime: stop and join the tick thread, free the engine, destroy the
 * player, then close the resolver and clients. This mirrors player.h.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <ctype.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <fcntl.h>
typedef SOCKET daemon_sock;
#define DAEMON_BAD_SOCK INVALID_SOCKET
#define daemon_close closesocket
#define daemon_shutdown(fd) shutdown((fd), SD_BOTH)
#else
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int daemon_sock;
#define DAEMON_BAD_SOCK (-1)
#define daemon_close close
#define daemon_shutdown(fd) shutdown((fd), SHUT_RDWR)
#endif

#ifdef _WIN32
static void lm_win_clock_gettime(int kind, struct timespec *ts)
{
    if (kind == CLOCK_MONOTONIC) {
        LARGE_INTEGER f;
        LARGE_INTEGER c;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&c);
        ts->tv_sec = (time_t)(c.QuadPart / f.QuadPart);
        ts->tv_nsec = (long)(((c.QuadPart % f.QuadPart) * 1000000000LL) /
                             f.QuadPart);
    } else {
        FILETIME ft;
        ULARGE_INTEGER u;
        GetSystemTimeAsFileTime(&ft);
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        /* 100 ns ticks since 1601-01-01 -> split into seconds and nanos. */
        u.QuadPart -= 116444736000000000ULL;
        ts->tv_sec = (time_t)(u.QuadPart / 10000000ULL);
        ts->tv_nsec = (long)((u.QuadPart % 10000000ULL) * 100ULL);
    }
}
#define clock_gettime(kind, ts) lm_win_clock_gettime((kind), (ts))
#endif

#include "litemusic/os_paths.h"

#include "litemusic/discord_rpc.h"
#include "litemusic/dsp.h"
#include "litemusic/innertube.h"
#include "litemusic/innertube_config.h"
#include "litemusic/json.h"
#include "litemusic/lyrics.h"
#include "litemusic/player.h"
#include "litemusic/player_engine.h"
#include "litemusic/search_suggest.h"
#include "litemusic/stream_resolver.h"
#include "litemusic/ytdlp.h"

#define DAEMON_PROTOCOL 2
#define SERVER_PORT 52023
#define SERVER_ACCEPT_TIMEOUT_S 15
#define TICK_MS 120
#define SEARCH_CACHE 8

typedef struct search_cache_entry {
    char query[256];
    lm_queue results;
} search_cache_entry;

/* One async playback request. The command thread only selects the track and
 * queues this job; the play thread resolves the URL and loads it. */
typedef struct play_job {
    int64_t generation;
    int64_t id;
    int has_id;
    lm_track track;
    size_t index;
    int64_t start_ms;
    int paused;
    int mode; /* 0 = resolve, 1 = fresh resolve, 2 = yt-dlp only */
    int slot;
} play_job;

typedef struct daemon {
    lm_innertube *client;
    lm_innertube *search_client; /* search runs off the command thread */
    lm_stream_resolver *resolver;
    lm_stream_resolver *prefetch;
    lm_stream_resolver *prefetch2;
    lm_stream_resolver *play_resolver[2]; /* two slots so a skip never waits
                                           * for the resolve it replaced */
    pthread_t play_thread;
    int play_started;
    pthread_mutex_t play_lock;
    pthread_cond_t play_cond;
    int play_stop;
    int play_has_job;
    int play_slot_next;
    play_job play_job;
    lm_player_engine *engine;
    lm_player *player;
    lm_suggest *suggest;
    lm_queue display_queue;
    lm_dsp_settings dsp;
    char dsp_path[1024];
    char cache_dir[1024];
    char cookies_path[1024];  /* optional cookies.txt for yt-dlp */
    char lyrics_dir[1024];    /* cached lyrics, one JSON file per track */

    pthread_mutex_t out_lock;
    pthread_mutex_t state_lock;
    pthread_mutex_t prefetch_lock;
    pthread_mutex_t worker_lock; /* guards detached background workers */
    pthread_cond_t worker_cond;
    int workers;
    char prefetching_id[2][64]; /* two neighbours resolve side by side */
    char prefetch_want[16][64]; /* extra ids queued behind them */
    int prefetch_want_count;
    pthread_t tick_thread;
    pthread_t search_thread;
    pthread_mutex_t search_lock;
    pthread_cond_t search_cond;
    atomic_int stop;
    int tick_started;
    int search_started;
    int search_stop;
    int search_pending;
    int search_has_id;
    int64_t search_id;
    char search_query[256];
    search_cache_entry search_cache[SEARCH_CACHE];
    int search_cache_count;
    int search_cache_next;

    int64_t resume_ms;     /* saved spot of the restored song */
    int resume_pending;    /* 1 until mpv can take the seek */
    int resume_pause;      /* also pause once the seek is applied */
    int64_t play_generation; /* incremented on every play/next/prev so a
                              * stale background resolve can't load a track
                              * the user already skipped past */
    int pending_skip;      /* +1 = Next, -1 = Prev pressed while the radio
                            * queue was still a single track; applied when
                            * the queue arrives */
    pthread_mutex_t display_lock; /* guards d->display_queue for the
                                   * background radio-fetch thread */

    lm_player_state last_state;
    size_t last_index;
    size_t last_count;
    int have_last;

    /* Discord Rich Presence. The worker thread owns the IPC socket; this
     * struct keeps the saved settings and the last activity sent. */
    lm_discord_rpc *discord;
    pthread_mutex_t discord_lock;
    int discord_enabled;
    char discord_client_id[64];
    char discord_path[1024];
    int discord_connected_last;
    int discord_shown_active;
    int discord_shown_playing;
    int64_t discord_shown_pos_ms;
    int64_t discord_shown_mono_ms;
    int64_t discord_shown_duration_ms;
    char discord_shown_video[64];
    char discord_shown_details[160];
    char discord_shown_state[160];
} daemon;

static void discord_sync(daemon *d, int force);

/* ------------------------------------------------------------------ */
/* JSON output helpers                                                 */
/* ------------------------------------------------------------------ */

static void write_json_string(FILE *out, const char *text)
{
    const unsigned char *p;

    if (text == NULL) {
        (void)fputs("null", out);
        return;
    }
    (void)fputc('"', out);
    for (p = (const unsigned char *)text; *p != '\0'; p++) {
        switch (*p) {
        case '"':
            (void)fputs("\\\"", out);
            break;
        case '\\':
            (void)fputs("\\\\", out);
            break;
        case '\b':
            (void)fputs("\\b", out);
            break;
        case '\f':
            (void)fputs("\\f", out);
            break;
        case '\n':
            (void)fputs("\\n", out);
            break;
        case '\r':
            (void)fputs("\\r", out);
            break;
        case '\t':
            (void)fputs("\\t", out);
            break;
        default:
            if (*p < 0x20) {
                (void)fprintf(out, "\\u%04x", *p);
            } else {
                (void)fputc(*p, out);
            }
            break;
        }
    }
    (void)fputc('"', out);
}

static void write_track(FILE *out, const lm_track *track)
{
    (void)fputc('{', out);
    (void)fputs("\"video_id\":", out);
    write_json_string(out, track != NULL ? track->video_id : NULL);
    (void)fputs(",\"title\":", out);
    write_json_string(out, track != NULL ? track->title : NULL);
    (void)fputs(",\"artists\":", out);
    write_json_string(out, track != NULL ? track->artists : NULL);
    (void)fputs(",\"album\":", out);
    write_json_string(out, track != NULL ? track->album : NULL);
    (void)fputs(",\"thumbnail_url\":", out);
    write_json_string(out, track != NULL ? track->thumbnail_url : NULL);
    (void)fprintf(out, ",\"duration_ms\":%" PRId64 "}",
                  track != NULL ? track->duration_ms : 0);
}

static void write_tracks(FILE *out, const lm_queue *queue)
{
    size_t i;

    (void)fputc('[', out);
    for (i = 0; i < queue->count; i++) {
        if (i > 0) {
            (void)fputc(',', out);
        }
        write_track(out, lm_queue_at(queue, i));
    }
    (void)fputc(']', out);
}

static void write_id(FILE *out, int64_t id, int has_id)
{
    if (has_id) {
        (void)fprintf(out, "\"id\":%" PRId64 ",", id);
    }
}

static void out_begin(daemon *d)
{
    pthread_mutex_lock(&d->out_lock);
}

static void out_end(daemon *d)
{
    (void)fputc('\n', stdout);
    (void)fflush(stdout);
    pthread_mutex_unlock(&d->out_lock);
}

static void emit_ready(daemon *d)
{
    out_begin(d);
    (void)fprintf(stdout, "{\"event\":\"ready\",\"protocol\":%d}",
                  DAEMON_PROTOCOL);
    out_end(d);
}

static void emit_status(daemon *d, const char *message)
{
    out_begin(d);
    (void)fputs("{\"event\":\"status\",\"message\":", stdout);
    write_json_string(stdout, message);
    (void)fputc('}', stdout);
    out_end(d);
}

static void emit_error(daemon *d, int64_t id, int has_id, const char *code,
                       const char *message, const char *video_id)
{
    out_begin(d);
    (void)fputs("{\"event\":\"error\",", stdout);
    write_id(stdout, id, has_id);
    (void)fputs("\"code\":", stdout);
    write_json_string(stdout, code != NULL ? code : "error");
    (void)fputs(",\"message\":", stdout);
    write_json_string(stdout, message != NULL ? message : "unknown error");
    if (video_id != NULL) {
        (void)fputs(",\"video_id\":", stdout);
        write_json_string(stdout, video_id);
    }
    (void)fputc('}', stdout);
    out_end(d);
}

static void emit_dsp(daemon *d)
{
    out_begin(d);
    (void)fprintf(stdout,
                  "{\"event\":\"dsp\",\"bass_db\":%.2f,\"treble_db\":%.2f,"
                  "\"gain_db\":%.2f,\"normalize\":%d,\"speed\":%.3f,"
                  "\"pitch_semitones\":%d}",
                  d->dsp.bass_db, d->dsp.treble_db, d->dsp.gain_db,
                  d->dsp.normalize, d->dsp.speed, d->dsp.pitch_semitones);
    out_end(d);
}

static void emit_discord(daemon *d)
{
    int enabled;
    int connected;
    char client_id[64];

    pthread_mutex_lock(&d->discord_lock);
    enabled = d->discord_enabled;
    (void)snprintf(client_id, sizeof(client_id), "%s",
                   d->discord_client_id);
    connected = d->discord != NULL && lm_discord_rpc_is_connected(d->discord);
    pthread_mutex_unlock(&d->discord_lock);

    out_begin(d);
    (void)fprintf(stdout,
                  "{\"event\":\"discord\",\"enabled\":%s,"
                  "\"connected\":%s,\"client_id\":",
                  enabled ? "true" : "false", connected ? "true" : "false");
    write_json_string(stdout, client_id);
    (void)fputc('}', stdout);
    out_end(d);
}

static void emit_track_list(daemon *d, int64_t id, int has_id,
                            const char *query, const lm_queue *tracks)
{
    out_begin(d);
    (void)fputs("{\"event\":\"track_list\",", stdout);
    write_id(stdout, id, has_id);
    (void)fputs("\"query\":", stdout);
    write_json_string(stdout, query);
    (void)fputs(",\"tracks\":", stdout);
    write_tracks(stdout, tracks);
    (void)fputc('}', stdout);
    out_end(d);
}

static void emit_suggest(daemon *d, const lm_suggest_result *result)
{
    size_t i;

    out_begin(d);
    (void)fputs("{\"event\":\"suggest\",\"query\":", stdout);
    write_json_string(stdout, result->query);
    (void)fputs(",\"queries\":[", stdout);
    for (i = 0; i < result->query_count; i++) {
        if (i > 0) {
            (void)fputc(',', stdout);
        }
        write_json_string(stdout, result->queries[i]);
    }
    (void)fputs("],\"tracks\":", stdout);
    write_tracks(stdout, &result->tracks);
    (void)fputc('}', stdout);
    out_end(d);
}

/* ------------------------------------------------------------------ */
/* Lyrics from public services (LRCLIB, lyrics.ovh)                    */
/* ------------------------------------------------------------------ */

static void lyrics_cache_path(const daemon *d, const char *video_id,
                              char *out, size_t cap)
{
    char safe[64];
    size_t used = 0;
    const char *p;

    for (p = video_id; p != NULL && *p != '\0' && used < sizeof(safe) - 1;
         p++) {
        unsigned char c = (unsigned char)*p;
        safe[used++] = (isalnum(c) || c == '-' || c == '_') ? (char)c : '_';
    }
    safe[used] = '\0';
    (void)snprintf(out, cap, "%s/%s.json", d->lyrics_dir,
                   used > 0 ? safe : "track");
}

static void emit_lyrics(daemon *d, const char *video_id,
                        const lm_lyrics *lyrics)
{
    size_t i;

    out_begin(d);
    (void)fputs("{\"event\":\"lyrics\",\"video_id\":", stdout);
    write_json_string(stdout, video_id);
    (void)fputs(",\"source\":", stdout);
    write_json_string(stdout, lyrics != NULL ? lyrics->source : NULL);
    (void)fprintf(stdout, ",\"synced\":%s,\"lines\":[",
                  lyrics != NULL && lyrics->synced ? "true" : "false");
    if (lyrics != NULL) {
        for (i = 0; i < lyrics->count; i++) {
            if (i > 0) {
                (void)fputc(',', stdout);
            }
            (void)fprintf(stdout, "{\"t\":%" PRId64 ",\"text\":",
                          lyrics->lines[i].start_ms);
            write_json_string(stdout, lyrics->lines[i].text);
            (void)fputc('}', stdout);
        }
    }
    (void)fputs("]}", stdout);
    out_end(d);
}

static int lyrics_push(lm_lyrics *lyrics, int64_t start_ms, const char *text)
{
    char *copy;

    if (text == NULL || text[0] == '\0') {
        return -1;
    }
    if (lyrics->count % 64 == 0) {
        size_t cap = lyrics->count + 64;
        lm_lyric_line *grown =
            realloc(lyrics->lines, cap * sizeof(lm_lyric_line));
        if (grown == NULL) {
            return -1;
        }
        lyrics->lines = grown;
    }
    copy = malloc(strlen(text) + 1);
    if (copy == NULL) {
        return -1;
    }
    (void)snprintf(copy, strlen(text) + 1, "%s", text);
    lyrics->lines[lyrics->count].start_ms = start_ms;
    lyrics->lines[lyrics->count].text = copy;
    lyrics->count++;
    return 0;
}

/* Read a cached answer. Returns LM_OK when at least one line is present. */
static lm_status lyrics_load_cache(const char *path, lm_lyrics *lyrics)
{
    FILE *fp;
    long size;
    char *raw;
    lm_json doc;
    memset(&doc, 0, sizeof(doc));
    yyjson_val *root;
    yyjson_val *lines;
    size_t i;
    size_t count;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        return LM_ERR_NOT_FOUND;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        (void)fclose(fp);
        return LM_ERR_IO;
    }
    size = ftell(fp);
    if (size <= 0 || size > 512L * 1024L) {
        (void)fclose(fp);
        return LM_ERR_IO;
    }
    rewind(fp);
    raw = malloc((size_t)size + 1);
    if (raw == NULL) {
        (void)fclose(fp);
        return LM_ERR_NOMEM;
    }
    if (fread(raw, 1, (size_t)size, fp) != (size_t)size) {
        free(raw);
        (void)fclose(fp);
        return LM_ERR_IO;
    }
    (void)fclose(fp);
    raw[size] = '\0';
    if (lm_json_parse(&doc, raw, (size_t)size, 0, NULL) != LM_OK) {
        free(raw);
        return LM_ERR_PARSE;
    }
    free(raw);

    root = lm_json_root_of(&doc);
    (void)snprintf(lyrics->source, sizeof(lyrics->source), "%s",
                   lm_json_get_str(root, "source", ""));
    lyrics->synced = lm_json_get_bool(root, "synced", false) ? 1 : 0;
    lines = lm_json_get(root, "lines");
    count = lm_json_arr_size(lines);
    for (i = 0; i < count; i++) {
        yyjson_val *item = lm_json_arr_get(lines, i);
        (void)lyrics_push(lyrics, lm_json_get_i64(item, "t", -1),
                          lm_json_get_str(item, "text", NULL));
    }
    lm_json_free(&doc);
    return lyrics->count > 0 ? LM_OK : LM_ERR_NOT_FOUND;
}

static void lyrics_save_cache(const char *path, const lm_lyrics *lyrics)
{
    FILE *fp = fopen(path, "w");
    size_t i;

    if (fp == NULL) {
        return;
    }
    (void)fputs("{\"source\":", fp);
    write_json_string(fp, lyrics->source);
    (void)fprintf(fp, ",\"synced\":%s,\"lines\":[",
                  lyrics->synced ? "true" : "false");
    for (i = 0; i < lyrics->count; i++) {
        if (i > 0) {
            (void)fputc(',', fp);
        }
        (void)fprintf(fp, "{\"t\":%" PRId64 ",\"text\":",
                      lyrics->lines[i].start_ms);
        write_json_string(fp, lyrics->lines[i].text);
        (void)fputc('}', fp);
    }
    (void)fputs("]}", fp);
    (void)fclose(fp);
}

/* Detached worker threads register here, so shutdown can wait for them
 * before it frees the clients and resolvers they use. */
static void worker_begin(daemon *d)
{
    pthread_mutex_lock(&d->worker_lock);
    d->workers++;
    pthread_mutex_unlock(&d->worker_lock);
}

static void worker_end(daemon *d)
{
    pthread_mutex_lock(&d->worker_lock);
    d->workers--;
    if (d->workers <= 0) {
        d->workers = 0;
        pthread_cond_broadcast(&d->worker_cond);
    }
    pthread_mutex_unlock(&d->worker_lock);
}

typedef struct lyrics_job {
    daemon *d;
    char video_id[64];
    char title[256];
    char artists[256];
    char album[256];
    int64_t duration_ms;
} lyrics_job;

/* Runs off the command thread: a slow lyric lookup never blocks playback. */
static void *lyrics_main(void *arg)
{
    lyrics_job *job = arg;
    lm_lyrics lyrics;
    char err[LM_ERR_BUF] = "";
    char path[1200];

    lm_lyrics_init(&lyrics);
    lyrics_cache_path(job->d, job->video_id, path, sizeof(path));
    if (lyrics_load_cache(path, &lyrics) == LM_OK) {
        emit_lyrics(job->d, job->video_id, &lyrics);
    } else if (lm_lyrics_fetch(job->title, job->artists, job->album,
                               job->duration_ms, &lyrics, err) == LM_OK) {
        lyrics_save_cache(path, &lyrics);
        emit_lyrics(job->d, job->video_id, &lyrics);
    } else {
        /* An empty answer lets the window say there are no lyrics. */
        emit_lyrics(job->d, job->video_id, NULL);
    }
    lm_lyrics_free(&lyrics);
    worker_end(job->d);
    free(job);
    return NULL;
}

static void handle_lyrics(daemon *d, yyjson_val *root, int64_t id,
                          int has_id)
{
    const char *video_id = lm_json_get_str(root, "video_id", NULL);
    lyrics_job *job;
    pthread_t thread;

    if (video_id == NULL || video_id[0] == '\0') {
        emit_error(d, id, has_id, "invalid_track",
                   "lyrics needs a video_id", NULL);
        return;
    }
    job = calloc(1, sizeof(*job));
    if (job == NULL) {
        emit_error(d, id, has_id, "lyrics_failed", "out of memory", NULL);
        return;
    }
    job->d = d;
    (void)snprintf(job->video_id, sizeof(job->video_id), "%s", video_id);
    (void)snprintf(job->title, sizeof(job->title), "%s",
                   lm_json_get_str(root, "title", ""));
    (void)snprintf(job->artists, sizeof(job->artists), "%s",
                   lm_json_get_str(root, "artists", ""));
    (void)snprintf(job->album, sizeof(job->album), "%s",
                   lm_json_get_str(root, "album", ""));
    job->duration_ms = lm_json_get_i64(root, "duration_ms", 0);
    worker_begin(d);
    if (pthread_create(&thread, NULL, lyrics_main, job) != 0) {
        worker_end(d);
        free(job);
        emit_error(d, id, has_id, "lyrics_failed",
                   "cannot start the lyrics thread", NULL);
        return;
    }
    (void)pthread_detach(thread);
}

static void emit_queue(daemon *d)
{
    lm_player_state state;
    size_t index = 0;
    size_t count = 0;
    char err[LM_ERR_BUF] = "";

    lm_player_state_init(&state);
    (void)lm_player_snapshot(d->player, &state, &index, &count, err);
    out_begin(d);
    (void)fputs("{\"event\":\"queue\",\"tracks\":", stdout);
    write_tracks(stdout, &d->display_queue);
    (void)fprintf(stdout, ",\"count\":%zu,\"index\":%zu}", count, index);
    out_end(d);
    lm_player_state_free(&state);
}

static int state_matches(const daemon *d, const lm_player_state *state,
                         size_t index, size_t count)
{
    const char *a;
    const char *b;

    if (!d->have_last) {
        return 0;
    }
    if (state->status != d->last_state.status ||
        state->position_ms != d->last_state.position_ms ||
        state->duration_ms != d->last_state.duration_ms ||
        state->volume != d->last_state.volume ||
        index != d->last_index || count != d->last_count ||
        strcmp(state->error, d->last_state.error) != 0) {
        return 0;
    }
    a = state->current_track.video_id;
    b = d->last_state.current_track.video_id;
    if ((a == NULL) != (b == NULL)) {
        return 0;
    }
    if (a != NULL && strcmp(a, b) != 0) {
        return 0;
    }
    return 1;
}

static void emit_snapshot(daemon *d, int force)
{
    lm_player_state state;
    size_t index = 0;
    size_t count = 0;
    char err[LM_ERR_BUF] = "";

    lm_player_state_init(&state);
    if (lm_player_snapshot(d->player, &state, &index, &count, err) != LM_OK) {
        lm_player_state_free(&state);
        return;
    }

    pthread_mutex_lock(&d->state_lock);
    if (!force && state_matches(d, &state, index, count)) {
        pthread_mutex_unlock(&d->state_lock);
        lm_player_state_free(&state);
        return;
    }

    out_begin(d);
    (void)fprintf(stdout,
                  "{\"event\":\"snapshot\",\"status\":\"%s\","
                  "\"position_ms\":%" PRId64 ",\"duration_ms\":%" PRId64 ","
                  "\"volume\":%d,\"index\":%zu,\"queue_count\":%zu,"
                  "\"error\":",
                  lm_playback_status_str(state.status), state.position_ms,
                  state.duration_ms, state.volume, index, count);
    write_json_string(stdout, state.error);
    (void)fputs(",\"track\":", stdout);
    if (state.current_track.video_id != NULL) {
        write_track(stdout, &state.current_track);
    } else {
        (void)fputs("null", stdout);
    }
    (void)fputc('}', stdout);
    out_end(d);

    lm_player_state_free(&d->last_state);
    d->last_state = state;
    d->last_index = index;
    d->last_count = count;
    d->have_last = 1;
    pthread_mutex_unlock(&d->state_lock);
}

/* ------------------------------------------------------------------ */
/* Input helpers                                                       */
/* ------------------------------------------------------------------ */

static int parse_id(yyjson_val *root, int64_t *id)
{
    yyjson_val *value = yyjson_obj_get(root, "id");

    if (value == NULL || !yyjson_is_int(value)) {
        return 0;
    }
    *id = yyjson_get_sint(value);
    return 1;
}

static int track_from_json(yyjson_val *root, lm_track *track)
{
    const char *video_id = lm_json_get_str(root, "track.video_id", NULL);
    const char *title = lm_json_get_str(root, "track.title", NULL);
    const char *artists = lm_json_get_str(root, "track.artists", NULL);
    const char *album = lm_json_get_str(root, "track.album", NULL);
    const char *thumb = lm_json_get_str(root, "track.thumbnail_url", NULL);

    lm_track_init(track);
    if (video_id == NULL) {
        video_id = lm_json_get_str(root, "video_id", NULL);
    }
    if (video_id == NULL || video_id[0] == '\0') {
        return 0;
    }
    if (lm_track_set_video_id(track, video_id) != 0) {
        lm_track_free(track);
        return 0;
    }
    if (title != NULL) {
        (void)lm_track_set_title(track, title);
    }
    if (artists != NULL) {
        (void)lm_track_set_artists(track, artists);
    }
    if (album != NULL) {
        (void)lm_track_set_album(track, album);
    }
    if (thumb != NULL) {
        (void)lm_track_set_thumbnail_url(track, thumb);
    }
    track->duration_ms = lm_json_get_i64(root, "track.duration_ms", 0);
    return 1;
}

static const char *error_code_for(const char *message)
{
    if (message == NULL) {
        return "playback";
    }
    if (strstr(message, "LOGIN_REQUIRED") != NULL ||
        strstr(message, "Sign in") != NULL ||
        strstr(message, "not a bot") != NULL) {
        return "login_required";
    }
    if (strstr(message, "yt-dlp is not installed") != NULL) {
        return "ytdlp_missing";
    }
    if (strstr(message, "cannot resolve") != NULL) {
        return "resolve_failed";
    }
    return "playback";
}

/* ------------------------------------------------------------------ */
/* Queue and playback commands                                         */
/* ------------------------------------------------------------------ */

static void prefetch_next_track(daemon *d);
static void prefetch_track_id(daemon *d, const char *video_id);
static lm_status schedule_play(daemon *d, int64_t id, int has_id, size_t index,
                               int mode, int64_t start_ms, int paused,
                               char err[LM_ERR_BUF]);
static size_t current_queue_index(const daemon *d);
static const char *queue_video_at(const daemon *d, size_t index);

/* Drop a pending resume seek. A new user action must never be paused or
 * seeked by a restore that was meant for the previous song. */
static void forget_resume(daemon *d)
{
    pthread_mutex_lock(&d->play_lock);
    d->resume_pending = 0;
    d->resume_pause = 0;
    d->resume_ms = 0;
    pthread_mutex_unlock(&d->play_lock);
}

static void replace_display_queue(daemon *d, lm_queue *queue)
{
    pthread_mutex_lock(&d->display_lock);
    lm_queue_free(&d->display_queue);
    d->display_queue = *queue;
    lm_queue_init(queue);
    pthread_mutex_unlock(&d->display_lock);
    emit_queue(d);
}

static void emit_play_error(daemon *d, int64_t id, int has_id,
                            const char *message, const char *video_id)
{
    emit_error(d, id, has_id, error_code_for(message), message, video_id);
}

typedef struct radio_fetch_job {
    daemon *d;
    char video_id[64];
} radio_fetch_job;

/* Fetch the radio/watch queue in the background. When it arrives, replace
 * the player's queue and the display queue, then prefetch the neighbours so
 * Next/Prev are warm almost immediately. Runs on its own thread so it never
 * blocks the command thread while the current track resolves. */
static void *radio_fetch_main(void *arg)
{
    radio_fetch_job *job = arg;
    char err[LM_ERR_BUF] = "";
    char playlist_id[64];
    lm_queue radio;
    lm_status rs;

    lm_queue_init(&radio);
    (void)snprintf(playlist_id, sizeof(playlist_id), "RD%s", job->video_id);
    rs = lm_innertube_watch_queue(job->d->client, job->video_id,
                                   playlist_id, &radio, err);
    if (rs == LM_OK && radio.count > 0) {
        int skip;

        (void)lm_player_replace_queue(job->d->player, &radio, err);
        replace_display_queue(job->d, &radio);
        pthread_mutex_lock(&job->d->display_lock);
        skip = job->d->pending_skip;
        job->d->pending_skip = 0;
        pthread_mutex_unlock(&job->d->display_lock);
        if (skip != 0) {
            size_t cur = current_queue_index(job->d);
            size_t target =
                skip > 0 ? lm_queue_next_index(&job->d->display_queue, cur)
                         : lm_queue_prev_index(&job->d->display_queue, cur);
            char skip_err[LM_ERR_BUF] = "";

            emit_status(job->d, "Resolving audio...");
            if (schedule_play(job->d, -1, 0, target, 0, 0, 0, skip_err) !=
                LM_OK) {
                emit_play_error(job->d, -1, 0, skip_err,
                                queue_video_at(job->d, target));
            }
            emit_snapshot(job->d, 1);
        }
        prefetch_next_track(job->d);
    } else {
        lm_queue_free(&radio);
    }
    worker_end(job->d);
    free(job);
    return NULL;
}

/* Select a queue index and queue its URL resolve on the play thread. The
 * call returns at once; a newer call makes the older resolve obsolete. */
static lm_status schedule_play(daemon *d, int64_t id, int has_id, size_t index,
                               int mode, int64_t start_ms, int paused,
                               char err[LM_ERR_BUF])
{
    lm_track track;
    const lm_track *src;
    lm_status status;

    if (!d->play_started) {
        return lm_player_play_index(d->player, index, err);
    }
    lm_track_init(&track);
    pthread_mutex_lock(&d->display_lock);
    src = lm_queue_at(&d->display_queue, index);
    if (src == NULL || lm_track_copy(&track, src) != 0) {
        pthread_mutex_unlock(&d->display_lock);
        lm_err_set(err, "track index %zu is out of range", index);
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_unlock(&d->display_lock);

    status = lm_player_begin_index(d->player, index, err);
    if (status != LM_OK) {
        lm_track_free(&track);
        return status;
    }

    pthread_mutex_lock(&d->play_lock);
    d->play_generation++;
    if (d->play_has_job) {
        lm_track_free(&d->play_job.track);
    }
    d->play_job.generation = d->play_generation;
    d->play_job.id = id;
    d->play_job.has_id = has_id;
    d->play_job.track = track; /* ownership moves into the job */
    d->play_job.index = index;
    d->play_job.start_ms = start_ms;
    d->play_job.paused = paused;
    d->play_job.mode = mode;
    d->play_job.slot = d->play_slot_next;
    d->play_slot_next = (d->play_slot_next + 1) % 2;
    d->play_has_job = 1;
    pthread_cond_signal(&d->play_cond);
    pthread_mutex_unlock(&d->play_lock);
    return LM_OK;
}

/* Resolve URLs off the command thread, so Next/Prev/Queue/Seek are read at
 * once and a quick skip drops the resolve it replaced. */
static void *play_thread_main(void *arg)
{
    daemon *d = arg;

    for (;;) {
        play_job job;
        lm_stream stream;
        lm_stream_resolver *resolver;
        char err[LM_ERR_BUF] = "";
        lm_status status;
        int current;

        pthread_mutex_lock(&d->play_lock);
        while (!d->play_stop && !d->play_has_job) {
            pthread_cond_wait(&d->play_cond, &d->play_lock);
        }
        if (d->play_stop) {
            pthread_mutex_unlock(&d->play_lock);
            break;
        }
        job = d->play_job;
        d->play_has_job = 0;
        lm_track_init(&d->play_job.track);
        pthread_mutex_unlock(&d->play_lock);

        lm_stream_init(&stream);
        if (job.mode == 0 &&
            lm_stream_resolver_is_cached(d->resolver,
                                         job.track.video_id)) {
            /* Warm URL: load it at once, on the main resolver. */
            status = lm_stream_resolver_resolve(d->resolver, &job.track,
                                                &stream, err);
        } else {
            resolver = d->play_resolver[job.slot] != NULL
                           ? d->play_resolver[job.slot]
                           : d->resolver;
            if (job.mode == 2) {
                status = lm_stream_resolver_refresh_fallback(
                    resolver, &job.track, &stream, err);
            } else if (job.mode == 1) {
                status = lm_stream_resolver_refresh(resolver, &job.track,
                                                    &stream, err);
            } else {
                status = lm_stream_resolver_resolve(resolver, &job.track,
                                                    &stream, err);
            }
            if (status == LM_OK && resolver != d->resolver &&
                stream.url != NULL) {
                (void)lm_stream_resolver_seed(
                    d->resolver, job.track.video_id, stream.url,
                    stream.expires_at_unix_ms);
            }
        }

        pthread_mutex_lock(&d->play_lock);
        current = !d->play_stop && job.generation == d->play_generation;
        pthread_mutex_unlock(&d->play_lock);

        if (current) {
            if (status != LM_OK) {
                char message[LM_ERR_BUF];
                (void)snprintf(message, sizeof(message),
                               "cannot resolve '%s': %s", job.track.video_id,
                               err);
                emit_play_error(d, job.id, job.has_id, message,
                                job.track.video_id);
                emit_snapshot(d, 1);
            } else {
                char load_err[LM_ERR_BUF] = "";
                if (lm_player_begin_url_paused(d->player, job.index,
                                               job.track.video_id, &stream,
                                               job.paused, load_err) !=
                    LM_OK) {
                    pthread_mutex_lock(&d->play_lock);
                    current = !d->play_stop &&
                              job.generation == d->play_generation;
                    pthread_mutex_unlock(&d->play_lock);
                    if (current) {
                        emit_play_error(d, job.id, job.has_id, load_err,
                                        job.track.video_id);
                    }
                } else if (job.paused) {
                    pthread_mutex_lock(&d->play_lock);
                    d->resume_ms = job.start_ms;
                    d->resume_pending = 1;
                    d->resume_pause = 1;
                    pthread_mutex_unlock(&d->play_lock);
                }
                emit_snapshot(d, 1);
            }
        }
        lm_stream_free(&stream);
        lm_track_free(&job.track);
    }
    return NULL;
}

static void start_track(daemon *d, int64_t id, int has_id, lm_track *track,
                        int use_radio, int64_t start_ms, int paused)
{
    char err[LM_ERR_BUF] = "";
    lm_queue queue;
    lm_status status;

    lm_queue_init(&queue);
    /* Pause the old track at once. */
    {
        char pause_err[LM_ERR_BUF] = "";
        (void)lm_player_pause(d->player, pause_err);
    }
    if (lm_queue_push_copy(&queue, track) != 0) {
        emit_error(d, id, has_id, "out_of_memory",
                   "cannot allocate the queue", track->video_id);
        return;
    }
    status = lm_player_set_queue(d->player, &queue, err);
    if (status != LM_OK) {
        emit_error(d, id, has_id, "player", err, track->video_id);
        lm_queue_free(&queue);
        return;
    }
    replace_display_queue(d, &queue);
    pthread_mutex_lock(&d->display_lock);
    d->pending_skip = 0;
    pthread_mutex_unlock(&d->display_lock);
    /* Start the radio fetch in parallel with play resolution. It takes ~3s
     * — about the same as the yt-dlp resolve — so by the time the current
     * track starts playing, the neighbour URLs are already being cached. */
    if (use_radio) {
        radio_fetch_job *rjob = calloc(1, sizeof(*rjob));
        if (rjob != NULL) {
            rjob->d = d;
            (void)snprintf(rjob->video_id, sizeof(rjob->video_id), "%s",
                           track->video_id);
            pthread_t radio_thread;
            worker_begin(d);
            if (pthread_create(&radio_thread, NULL, radio_fetch_main, rjob) ==
                0) {
                (void)pthread_detach(radio_thread);
            } else {
                worker_end(d);
                free(rjob);
            }
        }
    }
    forget_resume(d);
    emit_status(d, "Resolving audio...");
    status = schedule_play(d, id, has_id, 0, 0, start_ms, paused, err);
    if (status != LM_OK) {
        emit_play_error(d, id, has_id, err, track->video_id);
    }
    /* The radio thread calls prefetch_next_track again when the queue is in. */
    prefetch_next_track(d);
    emit_snapshot(d, 1);
}

/* Typing a query twice is common: keep the last few result sets so backspace
 * and repeated searches answer instantly. Only the search worker touches
 * this cache, so it needs no lock. */
static search_cache_entry *search_cache_find(daemon *d, const char *query)
{
    int i;

    for (i = 0; i < d->search_cache_count; i++) {
        if (strcmp(d->search_cache[i].query, query) == 0) {
            return &d->search_cache[i];
        }
    }
    return NULL;
}

static void search_cache_put(daemon *d, const char *query,
                             const lm_queue *results)
{
    search_cache_entry *entry;
    size_t i;

    entry = search_cache_find(d, query);
    if (entry == NULL) {
        if (d->search_cache_count < SEARCH_CACHE) {
            entry = &d->search_cache[d->search_cache_count++];
        } else {
            entry = &d->search_cache[d->search_cache_next];
            d->search_cache_next = (d->search_cache_next + 1) % SEARCH_CACHE;
        }
    } else {
        lm_queue_free(&entry->results);
    }
    (void)snprintf(entry->query, sizeof(entry->query), "%s", query);
    lm_queue_init(&entry->results);
    for (i = 0; i < results->count; i++) {
        if (lm_queue_push_copy(&entry->results, &results->items[i]) != 0) {
            lm_queue_free(&entry->results);
            lm_queue_init(&entry->results);
            entry->query[0] = '\0';
            return;
        }
    }
}

static void run_search(daemon *d, int64_t id, int has_id, const char *query)
{
    lm_queue results;
    char err[LM_ERR_BUF] = "";
    lm_status status;
    const lm_track *first;
    search_cache_entry *cached;
    size_t i;

    emit_status(d, "Searching...");
    lm_queue_init(&results);
    cached = search_cache_find(d, query);
    if (cached != NULL && cached->results.count > 0) {
        emit_track_list(d, id, has_id, query, &cached->results);
        for (i = 0; i < cached->results.count && i < 5; i++) {
            first = lm_queue_at(&cached->results, i);
            if (first != NULL) {
                prefetch_track_id(d, first->video_id);
            }
        }
        return;
    }
    status = lm_innertube_search(d->search_client != NULL ? d->search_client
                                                          : d->client,
                                 query, NULL, &results, NULL, err);
    if (status != LM_OK) {
        emit_error(d, id, has_id, "search_failed", err, NULL);
        lm_queue_free(&results);
        return;
    }
    emit_track_list(d, id, has_id, query, &results);
    search_cache_put(d, query, &results);
    /* Warm the first rows, so the song the user clicks is usually ready. */
    for (i = 0; i < results.count && i < 5; i++) {
        first = lm_queue_at(&results, i);
        if (first != NULL) {
            prefetch_track_id(d, first->video_id);
        }
    }
    lm_queue_free(&results);
}

/* One worker thread consumes the newest request, so a slow lookup never
 * blocks playback and two searches never share a client. */
static void *search_thread_main(void *arg)
{
    daemon *d = arg;

    for (;;) {
        char query[256];
        int64_t id;
        int has_id;

        (void)pthread_mutex_lock(&d->search_lock);
        while (!d->search_stop && !d->search_pending) {
            (void)pthread_cond_wait(&d->search_cond, &d->search_lock);
        }
        if (d->search_stop) {
            (void)pthread_mutex_unlock(&d->search_lock);
            break;
        }
        (void)snprintf(query, sizeof(query), "%s", d->search_query);
        id = d->search_id;
        has_id = d->search_has_id;
        d->search_pending = 0;
        (void)pthread_mutex_unlock(&d->search_lock);

        run_search(d, id, has_id, query);
    }
    return NULL;
}

static void handle_search(daemon *d, yyjson_val *root, int64_t id, int has_id)
{
    const char *query = lm_json_get_str(root, "query", NULL);

    if (query == NULL || query[0] == '\0') {
        emit_error(d, id, has_id, "invalid_query", "query is empty", NULL);
        return;
    }
    if (!d->search_started) {
        run_search(d, id, has_id, query);
        return;
    }
    (void)pthread_mutex_lock(&d->search_lock);
    (void)snprintf(d->search_query, sizeof(d->search_query), "%s", query);
    d->search_id = id;
    d->search_has_id = has_id;
    d->search_pending = 1;
    (void)pthread_cond_signal(&d->search_cond);
    (void)pthread_mutex_unlock(&d->search_lock);
}

static void handle_play(daemon *d, yyjson_val *root, int64_t id, int has_id)
{
    lm_track track;

    if (!track_from_json(root, &track)) {
        emit_error(d, id, has_id, "invalid_track",
                   "play needs a video_id or track.video_id", NULL);
        return;
    }
    start_track(d, id, has_id, &track, 1,
                lm_json_get_i64(root, "start_ms", 0),
                lm_json_get_bool(root, "paused", 0) ? 1 : 0);
    lm_track_free(&track);
}

static void handle_play_index(daemon *d, yyjson_val *root, int64_t id,
                              int has_id)
{
    int64_t index = lm_json_get_i64(root, "index", -1);
    char err[LM_ERR_BUF] = "";
    const lm_track *track;
    lm_status status;

    if (index < 0 || (size_t)index >= d->display_queue.count) {
        emit_error(d, id, has_id, "invalid_index",
                   "play_index is out of range", NULL);
        return;
    }
    track = lm_queue_at(&d->display_queue, (size_t)index);
    pthread_mutex_lock(&d->display_lock);
    d->pending_skip = 0;
    pthread_mutex_unlock(&d->display_lock);
    forget_resume(d);
    emit_status(d, "Resolving audio...");
    status = schedule_play(d, id, has_id, (size_t)index, 0, 0, 0, err);
    if (status != LM_OK) {
        emit_play_error(d, id, has_id, err,
                        track != NULL ? track->video_id : NULL);
    }
    prefetch_next_track(d);
    emit_snapshot(d, 1);
}

typedef struct download_job {
    daemon *d;
    char video_id[64];
} download_job;

/* Runs off the command thread, so playback and the UI stay responsive. */
static void *download_main(void *arg)
{
    download_job *job = arg;
    char dir[1024];
    char message[1600];
    char err[LM_ERR_BUF] = "";
    char *path = NULL;
    char home[1024];

    lm_os_home(home, sizeof(home));
    if (home[0] == '\0' || strcmp(home, ".") == 0) {
        emit_status(job->d, "Download failed: HOME is not set");
        worker_end(job->d);
        free(job);
        return NULL;
    }
#ifdef _WIN32
    (void)snprintf(dir, sizeof(dir), "%s/Music/Lite Music", home);
#else
    (void)snprintf(dir, sizeof(dir), "%s/Music/Lite Music", home);
#endif
    lm_os_mkdirs(dir);
    if (lm_ytdlp_download_audio(job->video_id, dir, job->d->cookies_path,
                                &path, err) == LM_OK) {
        const char *name = strrchr(path, '/');
        /* Remember the file, so this song later plays from disk at once. */
        char map_path[1200];
        FILE *map;
        (void)snprintf(map_path, sizeof(map_path), "%s/downloads.txt",
                       job->d->cache_dir);
        map = fopen(map_path, "a");
        if (map != NULL) {
            (void)fprintf(map, "%s\t%s\n", job->video_id, path);
            (void)fclose(map);
        }
        (void)snprintf(message, sizeof(message),
                       "Downloaded %s to ~/Music/Lite Music",
                       name != NULL ? name + 1 : path);
        emit_status(job->d, message);
        free(path);
    } else {
        (void)snprintf(message, sizeof(message), "Download failed: %s",
                       err[0] != '\0' ? err : "unknown error");
        emit_status(job->d, message);
    }
    worker_end(job->d);
    free(job);
    return NULL;
}

static void handle_download(daemon *d, yyjson_val *root, int64_t id,
                            int has_id)
{
    lm_track track;
    download_job *job;
    pthread_t thread;

    if (!track_from_json(root, &track)) {
        emit_error(d, id, has_id, "invalid_track",
                   "download needs a video_id or track.video_id", NULL);
        return;
    }
    if (!lm_ytdlp_available()) {
        emit_error(d, id, has_id, "ytdlp_missing",
                   "yt-dlp is not installed", track.video_id);
        lm_track_free(&track);
        return;
    }
    job = calloc(1, sizeof(*job));
    if (job == NULL) {
        emit_error(d, id, has_id, "download_failed", "out of memory", NULL);
        lm_track_free(&track);
        return;
    }
    job->d = d;
    (void)snprintf(job->video_id, sizeof(job->video_id), "%s",
                   track.video_id);
    emit_status(d, "Download started. Playback keeps streaming.");
    worker_begin(d);
    if (pthread_create(&thread, NULL, download_main, job) != 0) {
        worker_end(d);
        free(job);
        emit_error(d, id, has_id, "download_failed",
                   "cannot start the download thread", NULL);
    } else {
        (void)pthread_detach(thread);
    }
    lm_track_free(&track);
}

static void handle_dsp(daemon *d, yyjson_val *root, int64_t id, int has_id)
{
    char err[LM_ERR_BUF] = "";
    lm_status status;

    if (yyjson_obj_get(root, "bass_db") != NULL) {
        d->dsp.bass_db = lm_json_get_double(root, "bass_db", d->dsp.bass_db);
    }
    if (yyjson_obj_get(root, "treble_db") != NULL) {
        d->dsp.treble_db =
            lm_json_get_double(root, "treble_db", d->dsp.treble_db);
    }
    if (yyjson_obj_get(root, "gain_db") != NULL) {
        d->dsp.gain_db = lm_json_get_double(root, "gain_db", d->dsp.gain_db);
    }
    if (yyjson_obj_get(root, "normalize") != NULL) {
        d->dsp.normalize = lm_json_get_bool(root, "normalize", 0) ? 1 : 0;
    }
    if (yyjson_obj_get(root, "speed") != NULL) {
        d->dsp.speed = lm_json_get_double(root, "speed", d->dsp.speed);
    }
    if (yyjson_obj_get(root, "pitch_semitones") != NULL) {
        d->dsp.pitch_semitones = (int)lm_json_get_i64(
            root, "pitch_semitones", d->dsp.pitch_semitones);
    }
    lm_dsp_clamp(&d->dsp);
    status = lm_player_apply_dsp(d->player, &d->dsp, err);
    if (status != LM_OK) {
        emit_error(d, id, has_id, "dsp_failed", err, NULL);
        return;
    }
    if (d->dsp_path[0] != '\0' &&
        lm_dsp_save(&d->dsp, d->dsp_path, err) != LM_OK) {
        emit_status(d, "Audio applied, but the profile was not saved");
    }
    emit_dsp(d);
}

static void discord_trim_copy(char *dst, size_t size, const char *src)
{
    size_t len;

    if (dst == NULL || size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') {
        src++;
    }
    len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\r' || src[len - 1] == '\n')) {
        len--;
    }
    if (len >= size) {
        len = size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void discord_load_config(daemon *d)
{
    int enabled = 1;
    char id[64] = "";
    FILE *file = fopen(d->discord_path, "rb");

    if (file != NULL) {
        char buffer[4096];
        size_t size = fread(buffer, 1, sizeof(buffer) - 1, file);
        yyjson_doc *doc;

        (void)fclose(file);
        buffer[size] = '\0';
        doc = yyjson_read(buffer, size, 0);
        if (doc != NULL) {
            yyjson_val *root = yyjson_doc_get_root(doc);
            if (yyjson_is_obj(root)) {
                yyjson_val *v = yyjson_obj_get(root, "enabled");
                if (v != NULL && yyjson_is_bool(v)) {
                    enabled = yyjson_get_bool(v) ? 1 : 0;
                }
                v = yyjson_obj_get(root, "client_id");
                if (v != NULL && yyjson_is_str(v)) {
                    discord_trim_copy(id, sizeof(id), yyjson_get_str(v));
                }
            }
            yyjson_doc_free(doc);
        }
    }
    {
        const char *env = getenv("LITEMUSIC_DISCORD_CLIENT_ID");
        if (env != NULL && env[0] != '\0') {
            discord_trim_copy(id, sizeof(id), env);
        }
        env = getenv("LITEMUSIC_DISCORD");
        if (env != NULL) {
            if (strcmp(env, "0") == 0) {
                enabled = 0;
            } else if (strcmp(env, "1") == 0) {
                enabled = 1;
            }
        }
    }
    d->discord_enabled = enabled;
    (void)snprintf(d->discord_client_id, sizeof(d->discord_client_id), "%s",
                   id);
}

static void discord_save_config(const daemon *d, int enabled,
                                const char *client_id)
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    char *json;
    FILE *file;

    if (d->discord_path[0] == '\0') {
        return;
    }
    doc = yyjson_mut_doc_new(NULL);
    if (doc == NULL) {
        return;
    }
    root = yyjson_mut_obj(doc);
    if (root == NULL) {
        yyjson_mut_doc_free(doc);
        return;
    }
    yyjson_mut_doc_set_root(doc, root);
    (void)yyjson_mut_obj_add_bool(doc, root, "enabled", enabled != 0);
    (void)yyjson_mut_obj_add_strcpy(doc, root, "client_id",
                                    client_id != NULL ? client_id : "");
    json = yyjson_mut_write(doc, YYJSON_WRITE_PRETTY, NULL);
    yyjson_mut_doc_free(doc);
    if (json == NULL) {
        return;
    }
    file = fopen(d->discord_path, "wb");
    if (file != NULL) {
        (void)fputs(json, file);
        (void)fclose(file);
    }
    free(json);
}

static void handle_discord(daemon *d, yyjson_val *root)
{
    int enabled;
    char id[64];
    yyjson_val *value;

    pthread_mutex_lock(&d->discord_lock);
    enabled = d->discord_enabled;
    (void)snprintf(id, sizeof(id), "%s", d->discord_client_id);
    pthread_mutex_unlock(&d->discord_lock);

    value = yyjson_obj_get(root, "enabled");
    if (value != NULL && yyjson_is_bool(value)) {
        enabled = yyjson_get_bool(value) ? 1 : 0;
    }
    value = yyjson_obj_get(root, "client_id");
    if (value != NULL && yyjson_is_str(value)) {
        discord_trim_copy(id, sizeof(id), yyjson_get_str(value));
    }

    pthread_mutex_lock(&d->discord_lock);
    d->discord_enabled = enabled;
    (void)snprintf(d->discord_client_id, sizeof(d->discord_client_id), "%s",
                   id);
    d->discord_shown_active = 0;
    pthread_mutex_unlock(&d->discord_lock);

    discord_save_config(d, enabled, id);
    if (d->discord != NULL) {
        if (!enabled || id[0] == '\0') {
            lm_discord_rpc_set_activity(d->discord, NULL);
        }
        lm_discord_rpc_configure(d->discord, enabled, id);
    }
    emit_discord(d);
}

static int64_t discord_mono_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
}

static int64_t discord_wall_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000 + (int64_t)ts.tv_nsec / 1000000;
}

static void discord_clamp(char *dst, size_t dst_size, const char *src,
                          size_t max_bytes)
{
    size_t max = max_bytes;
    size_t n;

    if (dst_size == 0) {
        return;
    }
    if (max > dst_size - 1) {
        max = dst_size - 1;
    }
    if (src == NULL) {
        src = "";
    }
    n = strlen(src);
    if (n > max) {
        n = max;
        while (n > 0 && ((unsigned char)src[n] & 0xC0u) == 0x80u) {
            n--;
        }
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
    if (n == 1 && dst_size >= 3) {
        dst[1] = ' ';
        dst[2] = '\0';
    }
}

static void discord_sync(daemon *d, int force)
{
    lm_player_state state;
    size_t index = 0;
    char err[LM_ERR_BUF] = "";
    char details[160];
    char artist[160];
    char state_text[180];
    const char *title;
    const char *artists;
    int active;
    int playing;
    int changed;
    int64_t now_mono;

    if (d->discord == NULL) {
        return;
    }
    if (!d->discord_enabled || d->discord_client_id[0] == '\0') {
        lm_discord_rpc_set_activity(d->discord, NULL);
        d->discord_shown_active = 0;
        return;
    }
    lm_player_state_init(&state);
    if (lm_player_snapshot(d->player, &state, &index, NULL, err) != LM_OK) {
        return;
    }
    active = state.current_track.video_id != NULL &&
             (state.status == LM_PLAYBACK_PLAYING ||
              state.status == LM_PLAYBACK_PAUSED);
    if (!active) {
        if (d->discord_shown_active || force) {
            lm_discord_rpc_set_activity(d->discord, NULL);
        }
        d->discord_shown_active = 0;
        lm_player_state_free(&state);
        return;
    }
    playing = state.status == LM_PLAYBACK_PLAYING;
    title = state.current_track.title != NULL ? state.current_track.title : "";
    artists =
        state.current_track.artists != NULL ? state.current_track.artists : "";
    discord_clamp(details, sizeof(details),
                  title[0] != '\0' ? title : "Unknown title", 128);
    if (details[0] == '\0') {
        (void)snprintf(details, sizeof(details), "Unknown title");
    }
    discord_clamp(artist, sizeof(artist),
                  artists[0] != '\0' ? artists : "Unknown artist",
                  playing ? 128 : 100);
    if (artist[0] == '\0') {
        (void)snprintf(artist, sizeof(artist), "Unknown artist");
    }
    if (playing) {
        (void)snprintf(state_text, sizeof(state_text), "%s", artist);
    } else {
        (void)snprintf(state_text, sizeof(state_text), "%s - Paused", artist);
    }
    now_mono = discord_mono_ms();
    changed = force || !d->discord_shown_active ||
              d->discord_shown_playing != playing ||
              d->discord_shown_duration_ms != state.duration_ms ||
              strcmp(d->discord_shown_video,
                     state.current_track.video_id) != 0 ||
              strcmp(d->discord_shown_details, details) != 0 ||
              strcmp(d->discord_shown_state, state_text) != 0;
    if (!changed) {
        int64_t drift = state.position_ms - d->discord_shown_pos_ms;
        if (playing) {
            drift = state.position_ms -
                    (d->discord_shown_pos_ms +
                     (now_mono - d->discord_shown_mono_ms));
        }
        if (drift < 0) {
            drift = -drift;
        }
        if (drift > (playing ? 1500 : 1000)) {
            changed = 1;
        }
    }
    if (changed) {
        lm_discord_activity activity;

        memset(&activity, 0, sizeof(activity));
        activity.details = details;
        activity.state = state_text;
        activity.listening = 1;
        if (playing) {
            int64_t position = state.position_ms;
            if (state.duration_ms > 0 && position > state.duration_ms) {
                position = state.duration_ms;
            }
            if (position < 0) {
                position = 0;
            }
            activity.start_ms = discord_wall_ms() - position;
            activity.end_ms = state.duration_ms > 0
                                  ? activity.start_ms + state.duration_ms
                                  : 0;
            activity.has_timestamps = 1;
        }
        lm_discord_rpc_set_activity(d->discord, &activity);
        d->discord_shown_active = 1;
        d->discord_shown_playing = playing;
        d->discord_shown_pos_ms = state.position_ms;
        d->discord_shown_mono_ms = now_mono;
        d->discord_shown_duration_ms = state.duration_ms;
        (void)snprintf(d->discord_shown_video,
                       sizeof(d->discord_shown_video), "%s",
                       state.current_track.video_id);
        (void)snprintf(d->discord_shown_details,
                       sizeof(d->discord_shown_details), "%s", details);
        (void)snprintf(d->discord_shown_state,
                       sizeof(d->discord_shown_state), "%s", state_text);
    }
    lm_player_state_free(&state);
}

static size_t current_queue_index(const daemon *d)
{
    lm_player_state state;
    size_t index = 0;
    char err[LM_ERR_BUF] = "";

    lm_player_state_init(&state);
    (void)lm_player_snapshot(d->player, &state, &index, NULL, err);
    lm_player_state_free(&state);
    return index;
}

typedef struct prefetch_job {
    daemon *d;
    int slot;
    char video_id[64];
} prefetch_job;

static void prefetch_spawn(daemon *d, const char *video_id);

/* Resolve one track on a private resolver, then seed the main cache. */
static void *prefetch_main(void *arg)
{
    prefetch_job *job = arg;
    lm_stream_resolver *resolver =
        job->slot == 0 ? job->d->prefetch : job->d->prefetch2;
    lm_track track;
    lm_stream stream;
    char err[LM_ERR_BUF] = "";

    lm_track_init(&track);
    lm_stream_init(&stream);
    if (resolver != NULL &&
        lm_track_set_video_id(&track, job->video_id) == 0 &&
        lm_stream_resolver_resolve(resolver, &track, &stream, err) == LM_OK) {
        (void)lm_stream_resolver_seed(job->d->resolver, job->video_id,
                                      stream.url, stream.expires_at_unix_ms);
    }
    lm_stream_free(&stream);
    lm_track_free(&track);
    {
        char next[64];
        next[0] = '\0';
        (void)pthread_mutex_lock(&job->d->prefetch_lock);
        if (strcmp(job->d->prefetching_id[job->slot], job->video_id) == 0) {
            job->d->prefetching_id[job->slot][0] = '\0';
        }
        if (job->d->prefetch_want_count > 0) {
            (void)snprintf(next, sizeof(next), "%s",
                           job->d->prefetch_want[0]);
            for (int i = 1; i < job->d->prefetch_want_count; i++) {
                (void)snprintf(job->d->prefetch_want[i - 1],
                               sizeof(job->d->prefetch_want[0]), "%s",
                               job->d->prefetch_want[i]);
            }
            job->d->prefetch_want_count--;
            (void)snprintf(job->d->prefetching_id[job->slot],
                           sizeof(job->d->prefetching_id[0]), "%s", next);
        }
        (void)pthread_mutex_unlock(&job->d->prefetch_lock);
        if (next[0] != '\0') {
            prefetch_spawn(job->d, next);
        }
    }
    worker_end(job->d);
    free(job);
    return NULL;
}

/* Spawn the worker for one slot. The caller owns prefetching_id[slot]. */
static void prefetch_spawn_slot(daemon *d, int slot, const char *video_id)
{
    prefetch_job *job;
    pthread_t thread;

    job = calloc(1, sizeof(*job));
    if (job == NULL) {
        (void)pthread_mutex_lock(&d->prefetch_lock);
        d->prefetching_id[slot][0] = '\0';
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        return;
    }
    job->d = d;
    job->slot = slot;
    (void)snprintf(job->video_id, sizeof(job->video_id), "%s", video_id);
    worker_begin(d);
    if (pthread_create(&thread, NULL, prefetch_main, job) != 0) {
        worker_end(d);
        free(job);
        (void)pthread_mutex_lock(&d->prefetch_lock);
        d->prefetching_id[slot][0] = '\0';
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        return;
    }
    (void)pthread_detach(thread);
}

static void prefetch_spawn(daemon *d, const char *video_id)
{
    prefetch_spawn_slot(d, 0, video_id);
}

/* Warm the stream URL cache for one video id, in the background. If a
 * different track is already resolving, remember this one and start it as
 * soon as the worker is free, so Next and Previous both arrive warm. */
static void prefetch_track_id(daemon *d, const char *video_id)
{
    int i;
    int slot;

    if (d->resolver == NULL || d->prefetch == NULL || video_id == NULL ||
        video_id[0] == '\0') {
        return;
    }
    if (lm_stream_resolver_is_cached(d->resolver, video_id)) {
        return;
    }
    (void)pthread_mutex_lock(&d->prefetch_lock);
    if (strcmp(d->prefetching_id[0], video_id) == 0 ||
        strcmp(d->prefetching_id[1], video_id) == 0) {
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        return;
    }
    for (i = 0; i < d->prefetch_want_count; i++) {
        if (strcmp(d->prefetch_want[i], video_id) == 0) {
            (void)pthread_mutex_unlock(&d->prefetch_lock);
            return;
        }
    }
    for (slot = 0; slot < 2; slot++) {
        if (d->prefetching_id[slot][0] == '\0' &&
            (slot == 0 || d->prefetch2 != NULL)) {
            (void)snprintf(d->prefetching_id[slot],
                           sizeof(d->prefetching_id[slot]), "%s", video_id);
            (void)pthread_mutex_unlock(&d->prefetch_lock);
            prefetch_spawn_slot(d, slot, video_id);
            return;
        }
    }
    if (d->prefetch_want_count < 4) {
        (void)snprintf(d->prefetch_want[d->prefetch_want_count],
                       sizeof(d->prefetch_want[0]), "%s", video_id);
        d->prefetch_want_count++;
    }
    (void)pthread_mutex_unlock(&d->prefetch_lock);
}

/* Warm both neighbours, so Next and Previous are ready before the click. */
static void prefetch_next_track(daemon *d)
{
    static const int offsets[] = {1, -1, 2, -2};
    size_t cur;
    size_t i;

    if (d->display_queue.count == 0) {
        return;
    }
    cur = current_queue_index(d);
    for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        size_t index;
        const lm_track *track;

        if (offsets[i] > 0) {
            index = lm_queue_next_index(&d->display_queue, cur);
            if (offsets[i] == 2) {
                index = lm_queue_next_index(&d->display_queue, index);
            }
        } else {
            index = lm_queue_prev_index(&d->display_queue, cur);
            if (offsets[i] == -2) {
                index = lm_queue_prev_index(&d->display_queue, index);
            }
        }
        track = lm_queue_at(&d->display_queue, index);
        if (track != NULL && index != cur) {
            prefetch_track_id(d, track->video_id);
        }
    }
}

static const char *queue_video_at(const daemon *d, size_t index)
{
    const lm_track *track = lm_queue_at(&d->display_queue, index);
    return track != NULL ? track->video_id : NULL;
}

static void handle_command(daemon *d, yyjson_val *root)
{
    const char *cmd = lm_json_get_str(root, "cmd", NULL);
    int64_t id = 0;
    int has_id = parse_id(root, &id);
    char err[LM_ERR_BUF] = "";
    lm_status status = LM_OK;

    if (cmd == NULL) {
        emit_error(d, id, has_id, "invalid_command", "missing cmd", NULL);
        return;
    }
    if (strcmp(cmd, "search") == 0) {
        handle_search(d, root, id, has_id);
    } else if (strcmp(cmd, "suggest") == 0) {
        if (d->suggest != NULL) {
            /* Feed seeds are complete queries: skip the typing debounce. */
            lm_suggest_query_ex(d->suggest, lm_json_get_str(root, "query", ""),
                                lm_json_get_bool(root, "fast", false) ? 1 : 0);
        }
    } else if (strcmp(cmd, "play") == 0) {
        handle_play(d, root, id, has_id);
    } else if (strcmp(cmd, "play_index") == 0) {
        handle_play_index(d, root, id, has_id);
    } else if (strcmp(cmd, "download") == 0) {
        handle_download(d, root, id, has_id);
    } else if (strcmp(cmd, "lyrics") == 0) {
        handle_lyrics(d, root, id, has_id);
    } else if (strcmp(cmd, "prefetch") == 0) {
        const char *video_id = lm_json_get_str(root, "video_id", NULL);
        if (video_id != NULL) {
            prefetch_track_id(d, video_id);
        }
    } else if (strcmp(cmd, "toggle") == 0) {
        /* The user presses play: keep the restored position, but never pause. */
        d->resume_pause = 0;
        status = lm_player_toggle(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "resume") == 0) {
        d->resume_pause = 0;
        status = lm_player_play(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "pause") == 0) {
        d->resume_pause = 0;
        status = lm_player_pause(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "stop") == 0) {
        forget_resume(d);
        status = lm_player_stop(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "next") == 0 || strcmp(cmd, "prev") == 0) {
        int forward = strcmp(cmd, "next") == 0;
        size_t target;
        const char *video_id;
        pthread_mutex_lock(&d->display_lock);
        if (d->display_queue.count <= 1) {
            /* The radio queue is still loading. Remember the skip, so the
             * track changes when it arrives. Never reload the same song. */
            d->pending_skip = forward ? 1 : -1;
            pthread_mutex_unlock(&d->display_lock);
            emit_snapshot(d, 1);
            return;
        }
        target = forward
                     ? lm_queue_next_index(&d->display_queue,
                                           current_queue_index(d))
                     : lm_queue_prev_index(&d->display_queue,
                                           current_queue_index(d));
        d->pending_skip = 0;
        video_id = queue_video_at(d, target);
        pthread_mutex_unlock(&d->display_lock);
        forget_resume(d);
        emit_status(d, "Resolving audio...");
        status = schedule_play(d, id, has_id, target, 0, 0, 0, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, video_id);
        }
        prefetch_next_track(d);
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "seek") == 0) {
        int64_t position = lm_json_get_i64(root, "position_ms", 0);
        forget_resume(d);
        status = lm_player_seek(d->player, position, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "volume") == 0) {
        int volume = (int)lm_json_get_i64(root, "volume", 0);
        status = lm_player_set_volume(d->player, volume, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "dsp") == 0) {
        handle_dsp(d, root, id, has_id);
    } else if (strcmp(cmd, "discord") == 0) {
        handle_discord(d, root);
    } else if (strcmp(cmd, "state") == 0) {
        emit_snapshot(d, 1);
        emit_queue(d);
        emit_dsp(d);
        emit_discord(d);
    } else if (strcmp(cmd, "quit") == 0) {
        atomic_store(&d->stop, 1);
    } else {
        emit_error(d, id, has_id, "unknown_command", "unknown cmd", NULL);
    }
}

/* ------------------------------------------------------------------ */
/* Tick thread                                                         */
/* ------------------------------------------------------------------ */

static void sleep_ms(long milliseconds)
{
#ifdef _WIN32
    Sleep((DWORD)milliseconds);
#else
    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec = (milliseconds % 1000) * 1000000L;
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR) {
    }
#endif
}

static void *tick_thread(void *arg)
{
    daemon *d = arg;
    lm_suggest_result suggestion;

    lm_suggest_result_init(&suggestion);
    while (!atomic_load(&d->stop)) {
        lm_player_tick(d->player);
        pthread_mutex_lock(&d->play_lock);
        if (d->resume_pending) {
            lm_player_state state;
            size_t index = 0, count = 0;
            char err[LM_ERR_BUF] = "";
            lm_player_state_init(&state);
            /* A restored track loads paused. Move it to the saved spot as
             * soon as the seek is accepted; if mpv is still opening the
             * stream, keep the request and try again on the next tick. */
            if (lm_player_snapshot(d->player, &state, &index, &count, err) ==
                    LM_OK &&
                (state.status == LM_PLAYBACK_PLAYING ||
                 state.status == LM_PLAYBACK_PAUSED)) {
                int seeked = 1;
                if (d->resume_ms > 0) {
                    seeked = lm_player_seek(d->player, d->resume_ms, err) ==
                             LM_OK;
                }
                if (seeked) {
                    if (d->resume_pause) {
                        (void)lm_player_pause(d->player, err);
                    }
                    d->resume_pending = 0;
                    d->resume_pause = 0;
                }
            }
            lm_player_state_free(&state);
        }
        pthread_mutex_unlock(&d->play_lock);
        emit_snapshot(d, 0);
        {
            int connected;
            int notify;

            pthread_mutex_lock(&d->discord_lock);
            discord_sync(d, 0);
            connected = d->discord != NULL &&
                        lm_discord_rpc_is_connected(d->discord);
            notify = connected != d->discord_connected_last;
            if (notify) {
                d->discord_connected_last = connected;
            }
            pthread_mutex_unlock(&d->discord_lock);
            if (notify) {
                emit_discord(d);
            }
        }
        if (d->suggest != NULL &&
            lm_suggest_poll(d->suggest, &suggestion)) {
            /* Only hand the suggestions to the GUI. Resolving a stream URL
             * for every suggested track here floods YouTube while the Home
             * feed loads, and a blocked client then cannot play anything.
             * Stream URLs are resolved when a track is chosen or queued. */
            emit_suggest(d, &suggestion);
        }
        sleep_ms(TICK_MS);
    }
    lm_suggest_result_free(&suggestion);
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Setup and teardown                                                  */
/* ------------------------------------------------------------------ */

static int setup_paths(daemon *d)
{
    char cfg[1024];
    char cache[1024];
    char dir[1200];
    char *dsp_path;

    lm_os_config(cfg, sizeof(cfg));
    lm_os_mkdirs(cfg);
    lm_os_server_cache(cache, sizeof(cache));
    lm_os_mkdirs(cache);

    (void)snprintf(d->cache_dir, sizeof(d->cache_dir), "%s/audio", cache);
    dsp_path = lm_dsp_default_path();
    if (dsp_path != NULL) {
        (void)snprintf(d->dsp_path, sizeof(d->dsp_path), "%s", dsp_path);
        free(dsp_path);
    } else {
        (void)snprintf(d->dsp_path, sizeof(d->dsp_path), "%s/audio.conf",
                       cfg);
    }
    (void)snprintf(d->cookies_path, sizeof(d->cookies_path), "%s/cookies.txt",
                   cfg);
    (void)snprintf(d->discord_path, sizeof(d->discord_path), "%s/discord.json",
                   cfg);
    (void)snprintf(dir, sizeof(dir), "%s/lyrics", cache);
    (void)snprintf(d->lyrics_dir, sizeof(d->lyrics_dir), "%s", dir);
    lm_os_mkdirs(d->lyrics_dir);
    return 0;
}

static lm_status setup_daemon(daemon *d, char err[LM_ERR_BUF])
{
    lm_innertube_config cfg;
    lm_status status;
    char dsp_err[LM_ERR_BUF] = "";

    if (lm_innertube_config_init_vr(&cfg) != LM_OK) {
        lm_err_set(err, "cannot create the player client config");
        return LM_ERR_NOMEM;
    }
    /* Use the new resolver with yt-dlp fallback and optional cookies */
    status = lm_stream_resolver_open(&d->resolver, &cfg, d->cookies_path, err);
    if (status == LM_OK) {
        char prefetch_err[LM_ERR_BUF] = "";
        /* A second resolver is used only by the prefetch thread, so a slow
         * background resolve never blocks playback. */
        if (lm_stream_resolver_open(&d->prefetch, &cfg, d->cookies_path,
                                    prefetch_err) != LM_OK) {
            d->prefetch = NULL;
        }
        if (lm_stream_resolver_open(&d->prefetch2, &cfg, d->cookies_path,
                                    prefetch_err) != LM_OK) {
            d->prefetch2 = NULL;
        }
        for (int i = 0; i < 2; i++) {
            if (lm_stream_resolver_open(&d->play_resolver[i], &cfg,
                                        d->cookies_path,
                                        prefetch_err) != LM_OK) {
                d->play_resolver[i] = NULL;
            }
        }
    }
    lm_innertube_config_free(&cfg);
    if (status != LM_OK) {
        return status;
    }

    if (lm_innertube_config_init(&cfg) != LM_OK) {
        lm_err_set(err, "cannot create the music client config");
        return LM_ERR_NOMEM;
    }
    status = lm_innertube_open(&d->client, &cfg, err);
    if (status != LM_OK) {
        lm_innertube_config_free(&cfg);
        return status;
    }
    {
        char search_err[LM_ERR_BUF] = "";
        /* A private client means a search can never race a queue lookup. */
        if (lm_innertube_open(&d->search_client, &cfg, search_err) != LM_OK) {
            d->search_client = NULL;
        }
    }
    if (lm_suggest_open(&d->suggest, &cfg, err) != LM_OK) {
        /* Suggestions are a convenience; search and playback still work. */
        d->suggest = NULL;
    }
    lm_innertube_config_free(&cfg);

    status = lm_player_engine_mpv_create(&d->engine, NULL, err);
    if (status != LM_OK) {
        return status;
    }
    status = lm_player_create(&d->player, d->engine, d->resolver, err);
    if (status != LM_OK) {
        return status;
    }

    lm_dsp_init(&d->dsp);
    status = lm_dsp_load(&d->dsp, d->dsp_path, dsp_err);
    if (status != LM_OK && status != LM_ERR_NOT_FOUND) {
        lm_err_set(err, "cannot load audio settings: %s", dsp_err);
    }
    (void)lm_player_apply_dsp(d->player, &d->dsp, dsp_err);
    (void)lm_player_set_volume(d->player, 60, dsp_err);
    d->discord = lm_discord_rpc_create();
    if (d->discord != NULL) {
        lm_discord_rpc_configure(d->discord, d->discord_enabled,
                                 d->discord_client_id);
    }
    return LM_OK;
}

static void teardown_daemon(daemon *d)
{
    if (d->discord != NULL) {
        lm_discord_rpc_destroy(d->discord);
        d->discord = NULL;
    }
    if (d->player != NULL) {
        char err[LM_ERR_BUF] = "";
        (void)lm_player_stop(d->player, err);
    }
    if (d->engine != NULL) {
        lm_player_engine_free(d->engine);
        d->engine = NULL;
    }
    if (d->player != NULL) {
        lm_player_destroy(d->player);
        d->player = NULL;
    }
    if (d->prefetch != NULL) {
        lm_stream_resolver_close(d->prefetch);
        d->prefetch = NULL;
    }
    if (d->prefetch2 != NULL) {
        lm_stream_resolver_close(d->prefetch2);
        d->prefetch2 = NULL;
    }
    for (int i = 0; i < 2; i++) {
        if (d->play_resolver[i] != NULL) {
            lm_stream_resolver_close(d->play_resolver[i]);
            d->play_resolver[i] = NULL;
        }
    }
    if (d->resolver != NULL) {
        lm_stream_resolver_close(d->resolver);
        d->resolver = NULL;
    }
    if (d->suggest != NULL) {
        lm_suggest_close(d->suggest);
        d->suggest = NULL;
    }
    if (d->search_client != NULL) {
        lm_innertube_close(d->search_client);
        d->search_client = NULL;
    }
    if (d->client != NULL) {
        lm_innertube_close(d->client);
        d->client = NULL;
    }
}

/* The backend is a small TCP server on the loopback interface. The GUI
 * connects, sends one JSON command per line, and reads one JSON event per
 * line. No files, no pipes: other local tools can use the same port. */
static daemon_sock open_listener(void)
{
    daemon_sock fd;
    int yes = 1;
    struct sockaddr_in addr;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == DAEMON_BAD_SOCK) {
        return DAEMON_BAD_SOCK;
    }
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes,
                     sizeof(yes));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(0x7f000001u); /* 127.0.0.1 */
    addr.sin_port = htons(SERVER_PORT);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 ||
        listen(fd, 4) != 0) {
        (void)fprintf(stderr, "[server] cannot use 127.0.0.1:%d: %s\n",
                      SERVER_PORT, strerror(errno));
        daemon_close(fd);
        return DAEMON_BAD_SOCK;
    }
    return fd;
}

static daemon_sock accept_client(daemon_sock listen_fd)
{
    fd_set set;
    struct timeval timeout;
    int ready;

    FD_ZERO(&set);
    FD_SET(listen_fd, &set);
    timeout.tv_sec = SERVER_ACCEPT_TIMEOUT_S;
    timeout.tv_usec = 0;
    ready = select((int)listen_fd + 1, &set, NULL, NULL, &timeout);
    if (ready <= 0) {
        return DAEMON_BAD_SOCK;
    }
    return accept(listen_fd, NULL, NULL);
}

#ifdef _WIN32
/* Windows sockets are not stdio streams. stdout goes into a pipe, and a
 * small thread forwards the bytes to the GUI socket. Commands come back
 * through recv() in lm_getline. */
typedef struct WinBridge {
    intptr_t sock;
    int read_fd;
} WinBridge;

static void *win_writer_main(void *arg)
{
    WinBridge *b = arg;
    char buf[8192];

    for (;;) {
        int n = _read(b->read_fd, buf, (unsigned int)sizeof(buf));
        int off = 0;
        if (n <= 0) {
            break;
        }
        while (off < n) {
            int sent = send((SOCKET)b->sock, buf + off, n - off, 0);
            if (sent <= 0) {
                return NULL;
            }
            off += sent;
        }
    }
    return NULL;
}

static ssize_t lm_getline(char **line, size_t *cap, intptr_t sock)
{
    static char inbuf[16384];
    static size_t in_len;
    static size_t in_pos;
    size_t used = 0;

    if (*line == NULL || *cap == 0) {
        *cap = 4096;
        *line = malloc(*cap);
        if (*line == NULL) {
            return -1;
        }
    }
    for (;;) {
        char c;
        if (in_pos >= in_len) {
            int n = recv((SOCKET)sock, inbuf, (int)sizeof(inbuf), 0);
            if (n <= 0) {
                break;
            }
            in_len = (size_t)n;
            in_pos = 0;
        }
        c = inbuf[in_pos++];
        if (used + 2 > *cap) {
            size_t want = *cap * 2;
            char *grown = realloc(*line, want);
            if (grown == NULL) {
                return -1;
            }
            *line = grown;
            *cap = want;
        }
        (*line)[used++] = c;
        if (c == '\n') {
            break;
        }
    }
    if (used == 0) {
        return -1;
    }
    (*line)[used] = '\0';
    return (ssize_t)used;
}
#endif

int main(int argc, char **argv)
{
    daemon d;
    char *line = NULL;
    size_t line_cap = 0;
    ssize_t line_len;
    char err[LM_ERR_BUF] = "";
    lm_status status;
    daemon_sock listen_fd = DAEMON_BAD_SOCK;
    daemon_sock client_fd = DAEMON_BAD_SOCK;
    FILE *input = NULL;
    int use_tcp = 1;
#ifdef _WIN32
    WinBridge bridge;
    pthread_t bridge_thread;
    int bridge_started = 0;
#endif

    /* The old C GUI launches litemusic-daemon and talks over pipes. Keep
     * that path working; the new litemusic-server listens on TCP. */
    if (argc > 0 && argv[0] != NULL) {
        const char *name = strrchr(argv[0], '/');
        name = name != NULL ? name + 1 : argv[0];
        if (strcmp(name, "litemusic-daemon") == 0) {
            use_tcp = 0;
        }
    }

    memset(&d, 0, sizeof(d));
    lm_queue_init(&d.display_queue);
    lm_player_state_init(&d.last_state);
    pthread_mutex_init(&d.out_lock, NULL);
    pthread_mutex_init(&d.state_lock, NULL);
    pthread_mutex_init(&d.discord_lock, NULL);
    pthread_mutex_init(&d.prefetch_lock, NULL);
    pthread_mutex_init(&d.worker_lock, NULL);
    pthread_cond_init(&d.worker_cond, NULL);
    pthread_mutex_init(&d.search_lock, NULL);
    pthread_mutex_init(&d.display_lock, NULL);
    pthread_cond_init(&d.search_cond, NULL);
    pthread_mutex_init(&d.play_lock, NULL);
    pthread_cond_init(&d.play_cond, NULL);
    lm_track_init(&d.play_job.track);
    atomic_init(&d.stop, 0);
#ifndef _WIN32
    (void)signal(SIGPIPE, SIG_IGN);
#else
    {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            (void)fprintf(stderr, "[server] Winsock failed\n");
            return 1;
        }
    }
#endif

    setup_paths(&d);
    discord_load_config(&d);

    if (!use_tcp) {
        input = stdin;
    } else {
        /* Listen first, so the GUI can connect while the audio starts. */
        listen_fd = open_listener();
        if (listen_fd == DAEMON_BAD_SOCK) {
            teardown_daemon(&d);
            lm_queue_free(&d.display_queue);
            return 1;
        }
        (void)fprintf(stderr, "[server] listening on 127.0.0.1:%d\n",
                      SERVER_PORT);
        client_fd = accept_client(listen_fd);
        daemon_close(listen_fd);
        if (client_fd == DAEMON_BAD_SOCK) {
            (void)fprintf(stderr, "[server] no GUI connected in time\n");
            teardown_daemon(&d);
            lm_queue_free(&d.display_queue);
            return 1;
        }
        {
            int yes = 1;
            (void)setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY,
                             (const char *)&yes, sizeof(yes));
        }
#ifdef _WIN32
        /* stdout now writes into a pipe; the bridge thread sends it to
         * the GUI. Input is read with recv() in lm_getline. */
        {
            int pfd[2];
            if (_pipe(pfd, 65536, _O_BINARY) < 0 ||
                _dup2(pfd[1], 1) < 0) {
                if (client_fd != DAEMON_BAD_SOCK) {
                    daemon_close(client_fd);
                }
                teardown_daemon(&d);
                lm_queue_free(&d.display_queue);
                return 1;
            }
            _close(pfd[1]);
            bridge.sock = (intptr_t)client_fd;
            bridge.read_fd = pfd[0];
            if (pthread_create(&bridge_thread, NULL, win_writer_main,
                               &bridge) == 0) {
                bridge_started = 1;
            }
            input = NULL;
        }
#else
        /* stdout now writes straight to the client socket. */
        if (dup2((int)client_fd, STDOUT_FILENO) < 0) {
            daemon_close(client_fd);
            teardown_daemon(&d);
            lm_queue_free(&d.display_queue);
            return 1;
        }
        input = fdopen((int)client_fd, "r");
        if (input == NULL) {
            daemon_close(client_fd);
            teardown_daemon(&d);
            lm_queue_free(&d.display_queue);
            return 1;
        }
#endif
    }

    status = setup_daemon(&d, err);
    if (status != LM_OK) {
        emit_error(&d, 0, 0, "startup", err, NULL);
#ifndef _WIN32
        if (use_tcp) {
            (void)fclose(input);
        }
#else
        (void)input;
#endif
        teardown_daemon(&d);
        lm_queue_free(&d.display_queue);
        pthread_mutex_destroy(&d.prefetch_lock);
        pthread_mutex_destroy(&d.state_lock);
        pthread_mutex_destroy(&d.out_lock);
        pthread_mutex_destroy(&d.display_lock);
        return 1;
    }

    emit_ready(&d);
    emit_snapshot(&d, 1);
    emit_queue(&d);
    emit_dsp(&d);
    emit_discord(&d);

    if (pthread_create(&d.tick_thread, NULL, tick_thread, &d) != 0) {
        emit_error(&d, 0, 0, "startup", "cannot start the tick thread", NULL);
        teardown_daemon(&d);
        lm_queue_free(&d.display_queue);
        pthread_mutex_destroy(&d.state_lock);
        pthread_mutex_destroy(&d.out_lock);
        return 1;
    }
    d.tick_started = 1;

    if (pthread_create(&d.search_thread, NULL, search_thread_main, &d) != 0) {
        /* Search still works on the command thread without the worker. */
        d.search_started = 0;
    } else {
        d.search_started = 1;
    }

    if (pthread_create(&d.play_thread, NULL, play_thread_main, &d) != 0) {
        /* Without the worker, play falls back to a blocking resolve. */
        d.play_started = 0;
        emit_error(&d, 0, 0, "startup", "cannot start the play thread", NULL);
    } else {
        d.play_started = 1;
    }

#ifdef _WIN32
    while (!atomic_load(&d.stop) &&
           (line_len = lm_getline(&line, &line_cap, (intptr_t)client_fd)) >= 0) {
#else
    while (!atomic_load(&d.stop) &&
           (line_len = getline(&line, &line_cap, input)) >= 0) {
#endif
        lm_json doc;
        yyjson_val *root;

        while (line_len > 0 &&
               (line[line_len - 1] == '\n' || line[line_len - 1] == '\r')) {
            line[--line_len] = '\0';
        }
        if (line_len == 0) {
            continue;
        }
        memset(&doc, 0, sizeof(doc));
        if (lm_json_parse(&doc, line, (size_t)line_len, 0, err) != LM_OK) {
            emit_error(&d, 0, 0, "invalid_json", err, NULL);
            lm_json_free(&doc);
            continue;
        }
        root = lm_json_root_of(&doc);
        if (root == NULL || !yyjson_is_obj(root)) {
            emit_error(&d, 0, 0, "invalid_json",
                       "command must be a JSON object", NULL);
            lm_json_free(&doc);
            continue;
        }
        handle_command(&d, root);
        lm_json_free(&doc);
    }

    free(line);
#ifndef _WIN32
    if (use_tcp) {
        (void)fclose(input);
    }
#else
    (void)input;
    (void)bridge_started;
#endif
    atomic_store(&d.stop, 1);
    if (d.tick_started) {
        (void)pthread_join(d.tick_thread, NULL);
    }
    if (d.search_started) {
        (void)pthread_mutex_lock(&d.search_lock);
        d.search_stop = 1;
        (void)pthread_cond_signal(&d.search_cond);
        (void)pthread_mutex_unlock(&d.search_lock);
        (void)pthread_join(d.search_thread, NULL);
        d.search_started = 0;
    }
    if (d.play_started) {
        (void)pthread_mutex_lock(&d.play_lock);
        d.play_stop = 1;
        (void)pthread_cond_signal(&d.play_cond);
        (void)pthread_mutex_unlock(&d.play_lock);
        (void)pthread_join(d.play_thread, NULL);
        d.play_started = 0;
    }
    /* Let detached workers (lyrics, radio, downloads, prefetch) finish
     * before their clients and resolvers go away. A slow network job must
     * not hold Quit for long; exit without freeing instead of racing it. */
    {
        struct timespec deadline;
        int busy;
        pthread_mutex_lock(&d.worker_lock);
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_sec += 1;
        while (d.workers > 0) {
            if (pthread_cond_timedwait(&d.worker_cond, &d.worker_lock,
                                       &deadline) != 0) {
                break;
            }
        }
        busy = d.workers;
        pthread_mutex_unlock(&d.worker_lock);
        if (busy > 0) {
            (void)fflush(stdout);
            _exit(0);
        }
    }
    pthread_cond_destroy(&d.worker_cond);
    pthread_mutex_destroy(&d.worker_lock);
    teardown_daemon(&d);
    lm_queue_free(&d.display_queue);
    for (int i = 0; i < d.search_cache_count; i++) {
        lm_queue_free(&d.search_cache[i].results);
    }
    lm_player_state_free(&d.last_state);
    pthread_mutex_destroy(&d.discord_lock);
    pthread_mutex_destroy(&d.state_lock);
    pthread_mutex_destroy(&d.out_lock);
    lm_track_free(&d.play_job.track);
    pthread_mutex_destroy(&d.display_lock);
    pthread_cond_destroy(&d.search_cond);
    pthread_mutex_destroy(&d.search_lock);
    pthread_cond_destroy(&d.play_cond);
    pthread_mutex_destroy(&d.play_lock);
    return 0;
}
