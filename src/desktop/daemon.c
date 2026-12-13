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
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "litemusic/dsp.h"
#include "litemusic/innertube.h"
#include "litemusic/innertube_config.h"
#include "litemusic/json.h"
#include "litemusic/player.h"
#include "litemusic/player_engine.h"
#include "litemusic/search_suggest.h"
#include "litemusic/stream_resolver.h"
#include "litemusic/ytdlp.h"

#define DAEMON_PROTOCOL 1
#define TICK_MS 250

typedef struct daemon {
    lm_innertube *client;
    lm_stream_resolver *resolver;
    lm_stream_resolver *prefetch;
    lm_player_engine *engine;
    lm_player *player;
    lm_suggest *suggest;
    lm_queue display_queue;
    lm_dsp_settings dsp;
    char dsp_path[1024];
    char cache_dir[1024];
    char cookies_path[1024];  /* optional cookies.txt for yt-dlp */

    pthread_mutex_t out_lock;
    pthread_mutex_t state_lock;
    pthread_mutex_t prefetch_lock;
    char prefetching_id[64];
    pthread_t tick_thread;
    atomic_int stop;
    int tick_started;

    int64_t resume_ms;     /* saved spot of the restored song */
    int resume_pending;    /* 1 until mpv can take the seek and pause */

    lm_player_state last_state;
    size_t last_index;
    size_t last_count;
    int have_last;
} daemon;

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
                  "{\"event\":\"dsp\",\"bass_db\":%.2f,\"gain_db\":%.2f,"
                  "\"normalize\":%d,\"speed\":%.3f,\"pitch_semitones\":%d}",
                  d->dsp.bass_db, d->dsp.gain_db, d->dsp.normalize,
                  d->dsp.speed, d->dsp.pitch_semitones);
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

static void replace_display_queue(daemon *d, lm_queue *queue)
{
    lm_queue_free(&d->display_queue);
    d->display_queue = *queue;
    lm_queue_init(queue);
    emit_queue(d);
}

static void emit_play_error(daemon *d, int64_t id, int has_id,
                            const char *message, const char *video_id)
{
    emit_error(d, id, has_id, error_code_for(message), message, video_id);
}

/* Fetch the radio queue for track, set it, and start at index 0. The queue
 * is retained for the UI queue pane. */
/* When a prefetch for this track is already running, wait for it instead of
 * resolving the same URL a second time. The click then feels quick. */
static void wait_for_prefetch(daemon *d, const char *video_id)
{
    int i;

    if (d->resolver == NULL || video_id == NULL) {
        return;
    }
    for (i = 0; i < 400; i++) {
        if (lm_stream_resolver_is_cached(d->resolver, video_id)) {
            return;
        }
        (void)pthread_mutex_lock(&d->prefetch_lock);
        if (strcmp(d->prefetching_id, video_id) != 0) {
            (void)pthread_mutex_unlock(&d->prefetch_lock);
            return;
        }
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        (void)usleep(50000);
    }
}

static void start_track(daemon *d, int64_t id, int has_id, lm_track *track,
                        int use_radio, int64_t start_ms, int paused)
{
    char err[LM_ERR_BUF] = "";
    char playlist_id[64];
    lm_queue queue;
    lm_status status;

    lm_queue_init(&queue);
    wait_for_prefetch(d, track->video_id);
    if (use_radio) {
        (void)snprintf(playlist_id, sizeof(playlist_id), "RD%s",
                       track->video_id);
        emit_status(d, "Loading queue...");
        status = lm_innertube_watch_queue(d->client, track->video_id,
                                          playlist_id, &queue, err);
        if (status != LM_OK || queue.count == 0) {
            lm_queue_free(&queue);
            lm_queue_init(&queue);
        }
    }
    if (queue.count == 0) {
        if (lm_queue_push_copy(&queue, track) != 0) {
            emit_error(d, id, has_id, "out_of_memory",
                       "cannot allocate the queue", track->video_id);
            return;
        }
    }

    status = lm_player_set_queue(d->player, &queue, err);
    if (status != LM_OK) {
        emit_error(d, id, has_id, "player", err, track->video_id);
        lm_queue_free(&queue);
        return;
    }
    replace_display_queue(d, &queue);

    emit_status(d, "Resolving audio...");
    status = lm_player_play_index(d->player, 0, err);
    if (status != LM_OK) {
        emit_play_error(d, id, has_id, err, track->video_id);
    }
    /* Restored song: mpv refuses a seek before the stream opens, so the tick
     * thread jumps and pauses once playback really starts. */
    if (paused) {
        d->resume_ms = start_ms;
        d->resume_pending = 1;
    }
    prefetch_next_track(d);
    emit_snapshot(d, 1);
}

static void handle_search(daemon *d, yyjson_val *root, int64_t id, int has_id)
{
    const char *query = lm_json_get_str(root, "query", NULL);
    lm_queue results;
    char err[LM_ERR_BUF] = "";
    lm_status status;

    if (query == NULL || query[0] == '\0') {
        emit_error(d, id, has_id, "invalid_query", "query is empty", NULL);
        return;
    }
    emit_status(d, "Searching...");
    lm_queue_init(&results);
    status = lm_innertube_search(d->client, query, NULL, &results, NULL, err);
    if (status != LM_OK) {
        emit_error(d, id, has_id, "search_failed", err, NULL);
        lm_queue_free(&results);
        return;
    }
    emit_track_list(d, id, has_id, query, &results);
    /* Warm the URL of the top result, so a click on it starts at once. */
    {
        const lm_track *first = lm_queue_at(&results, 0);
        if (first != NULL) {
            prefetch_track_id(d, first->video_id);
        }
    }
    lm_queue_free(&results);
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
    emit_status(d, "Resolving audio...");
    status = lm_player_play_index(d->player, (size_t)index, err);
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
    const char *home = getenv("HOME");

    if (home == NULL || home[0] == '\0') {
        emit_status(job->d, "Download failed: HOME is not set");
        free(job);
        return NULL;
    }
    (void)snprintf(dir, sizeof(dir), "%s/Music/Lite Music", home);
    (void)mkdir(dir, 0755);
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
    if (pthread_create(&thread, NULL, download_main, job) != 0) {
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
    char video_id[64];
} prefetch_job;

/* Resolve one track on a private resolver, then seed the main cache. */
static void *prefetch_main(void *arg)
{
    prefetch_job *job = arg;
    lm_track track;
    lm_stream stream;
    char err[LM_ERR_BUF] = "";

    lm_track_init(&track);
    lm_stream_init(&stream);
    if (job->d->prefetch != NULL &&
        lm_track_set_video_id(&track, job->video_id) == 0 &&
        lm_stream_resolver_resolve(job->d->prefetch, &track, &stream, err) ==
            LM_OK) {
        (void)lm_stream_resolver_seed(job->d->resolver, job->video_id,
                                      stream.url,
                                      stream.expires_at_unix_ms);
    }
    lm_stream_free(&stream);
    lm_track_free(&track);
    (void)pthread_mutex_lock(&job->d->prefetch_lock);
    job->d->prefetching_id[0] = '\0';
    (void)pthread_mutex_unlock(&job->d->prefetch_lock);
    free(job);
    return NULL;
}

/* Warm the stream URL cache for one video id, in the background. */
static void prefetch_track_id(daemon *d, const char *video_id)
{
    prefetch_job *job;
    pthread_t thread;

    if (d->resolver == NULL || d->prefetch == NULL || video_id == NULL ||
        video_id[0] == '\0') {
        return;
    }
    if (lm_stream_resolver_is_cached(d->resolver, video_id)) {
        return;
    }
    (void)pthread_mutex_lock(&d->prefetch_lock);
    if (strcmp(d->prefetching_id, video_id) == 0) {
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        return;
    }
    (void)snprintf(d->prefetching_id, sizeof(d->prefetching_id), "%s",
                   video_id);
    (void)pthread_mutex_unlock(&d->prefetch_lock);

    job = calloc(1, sizeof(*job));
    if (job == NULL) {
        return;
    }
    job->d = d;
    (void)snprintf(job->video_id, sizeof(job->video_id), "%s", video_id);
    if (pthread_create(&thread, NULL, prefetch_main, job) != 0) {
        free(job);
        (void)pthread_mutex_lock(&d->prefetch_lock);
        d->prefetching_id[0] = '\0';
        (void)pthread_mutex_unlock(&d->prefetch_lock);
        return;
    }
    (void)pthread_detach(thread);
}

/* Warm the stream URL cache for the track that Next will play. */
static void prefetch_next_track(daemon *d)
{
    size_t next;
    const lm_track *track;

    if (d->display_queue.count == 0) {
        return;
    }
    next = lm_queue_next_index(&d->display_queue, current_queue_index(d));
    track = lm_queue_at(&d->display_queue, next);
    if (track != NULL) {
        prefetch_track_id(d, track->video_id);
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
            lm_suggest_query(d->suggest, lm_json_get_str(root, "query", ""));
        }
    } else if (strcmp(cmd, "play") == 0) {
        handle_play(d, root, id, has_id);
    } else if (strcmp(cmd, "play_index") == 0) {
        handle_play_index(d, root, id, has_id);
    } else if (strcmp(cmd, "download") == 0) {
        handle_download(d, root, id, has_id);
    } else if (strcmp(cmd, "prefetch") == 0) {
        const char *video_id = lm_json_get_str(root, "video_id", NULL);
        if (video_id != NULL) {
            prefetch_track_id(d, video_id);
        }
    } else if (strcmp(cmd, "toggle") == 0) {
        status = lm_player_toggle(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "resume") == 0) {
        status = lm_player_play(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "pause") == 0) {
        status = lm_player_pause(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "stop") == 0) {
        status = lm_player_stop(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err, NULL);
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "next") == 0) {
        size_t target = lm_queue_next_index(&d->display_queue,
                                            current_queue_index(d));
        emit_status(d, "Resolving audio...");
        status = lm_player_next(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err,
                            queue_video_at(d, target));
        }
        prefetch_next_track(d);
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "prev") == 0) {
        size_t target = lm_queue_prev_index(&d->display_queue,
                                            current_queue_index(d));
        emit_status(d, "Resolving audio...");
        status = lm_player_prev(d->player, err);
        if (status != LM_OK) {
            emit_play_error(d, id, has_id, err,
                            queue_video_at(d, target));
        }
        emit_snapshot(d, 1);
    } else if (strcmp(cmd, "seek") == 0) {
        int64_t position = lm_json_get_i64(root, "position_ms", 0);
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
    } else if (strcmp(cmd, "state") == 0) {
        emit_snapshot(d, 1);
        emit_queue(d);
        emit_dsp(d);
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
    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec = (milliseconds % 1000) * 1000000L;
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR) {
    }
}

static void *tick_thread(void *arg)
{
    daemon *d = arg;
    lm_suggest_result suggestion;

    lm_suggest_result_init(&suggestion);
    while (!atomic_load(&d->stop)) {
        lm_player_tick(d->player);
        if (d->resume_pending) {
            lm_player_state state;
            size_t index = 0, count = 0;
            char err[LM_ERR_BUF] = "";
            lm_player_state_init(&state);
            /* Wait for real progress: mpv rejects a seek while it opens
             * the stream, even after it reports PLAYING. */
            if (lm_player_snapshot(d->player, &state, &index, &count, err) ==
                    LM_OK &&
                state.status == LM_PLAYBACK_PLAYING &&
                state.position_ms > 200) {
                if (d->resume_ms > 0) {
                    (void)lm_player_seek(d->player, d->resume_ms, err);
                }
                (void)lm_player_pause(d->player, err);
                d->resume_pending = 0;
            }
            lm_player_state_free(&state);
        }
        emit_snapshot(d, 0);
        if (d->suggest != NULL &&
            lm_suggest_poll(d->suggest, &suggestion)) {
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
    const char *home = getenv("HOME");
    char *dsp_path;

    (void)snprintf(d->cache_dir, sizeof(d->cache_dir),
                   "%s/.cache/litemusic/audio", home != NULL ? home : ".");
    dsp_path = lm_dsp_default_path();
    if (dsp_path != NULL) {
        (void)snprintf(d->dsp_path, sizeof(d->dsp_path), "%s", dsp_path);
        free(dsp_path);
    } else {
        (void)snprintf(d->dsp_path, sizeof(d->dsp_path),
                       "%s/.config/litemusic/audio.conf",
                       home != NULL ? home : ".");
    }
    (void)snprintf(d->cookies_path, sizeof(d->cookies_path),
                   "%s/.config/litemusic/cookies.txt", home != NULL ? home : ".");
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
    return LM_OK;
}

static void teardown_daemon(daemon *d)
{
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
    if (d->resolver != NULL) {
        lm_stream_resolver_close(d->resolver);
        d->resolver = NULL;
    }
    if (d->suggest != NULL) {
        lm_suggest_close(d->suggest);
        d->suggest = NULL;
    }
    if (d->client != NULL) {
        lm_innertube_close(d->client);
        d->client = NULL;
    }
}

int main(void)
{
    daemon d;
    char *line = NULL;
    size_t line_cap = 0;
    ssize_t line_len;
    char err[LM_ERR_BUF] = "";
    lm_status status;

    memset(&d, 0, sizeof(d));
    lm_queue_init(&d.display_queue);
    lm_player_state_init(&d.last_state);
    pthread_mutex_init(&d.out_lock, NULL);
    pthread_mutex_init(&d.state_lock, NULL);
    pthread_mutex_init(&d.prefetch_lock, NULL);
    atomic_init(&d.stop, 0);
    (void)signal(SIGPIPE, SIG_IGN);

    setup_paths(&d);
    status = setup_daemon(&d, err);
    if (status != LM_OK) {
        emit_error(&d, 0, 0, "startup", err, NULL);
        teardown_daemon(&d);
        lm_queue_free(&d.display_queue);
        pthread_mutex_destroy(&d.state_lock);
        pthread_mutex_destroy(&d.out_lock);
        return 1;
    }

    emit_ready(&d);
    emit_snapshot(&d, 1);
    emit_queue(&d);
    emit_dsp(&d);

    if (pthread_create(&d.tick_thread, NULL, tick_thread, &d) != 0) {
        emit_error(&d, 0, 0, "startup", "cannot start the tick thread", NULL);
        teardown_daemon(&d);
        lm_queue_free(&d.display_queue);
        pthread_mutex_destroy(&d.state_lock);
        pthread_mutex_destroy(&d.out_lock);
        return 1;
    }
    d.tick_started = 1;

    while (!atomic_load(&d.stop) &&
           (line_len = getline(&line, &line_cap, stdin)) >= 0) {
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
    atomic_store(&d.stop, 1);
    if (d.tick_started) {
        (void)pthread_join(d.tick_thread, NULL);
    }
    teardown_daemon(&d);
    lm_queue_free(&d.display_queue);
    lm_player_state_free(&d.last_state);
    pthread_mutex_destroy(&d.state_lock);
    pthread_mutex_destroy(&d.out_lock);
    return 0;
}
