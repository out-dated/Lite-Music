/*
 * gui_daemon.c - Daemon process management and JSON line protocol.
 */
#define _POSIX_C_SOURCE 200809L
#include "gui_daemon.h"
#include "gui_state.h"
#include <yyjson.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

struct lm_gui_daemon {
    pid_t pid;
    int stdin_fd;
    int stdout_fd;
    pthread_t reader_thread;
    bool running;
    lm_gui_state *state;
    pthread_mutex_t send_lock;
};

/* Forward decl */
static void *reader_thread(void *arg);

/* Safe JSON string append to buffer */
static void json_append_str(char **buf, size_t *len, size_t *cap, const char *s)
{
    size_t need = strlen(s);
    while (*len + need + 1 >= *cap) {
        *cap *= 2;
        *buf = realloc(*buf, *cap);
    }
    memcpy(*buf + *len, s, need);
    *len += need;
    (*buf)[*len] = '\0';
}

static void json_append_fmt(char **buf, size_t *len, size_t *cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int need = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (need < 0) return;
    while (*len + need + 1 >= *cap) {
        *cap *= 2;
        *buf = realloc(*buf, *cap);
    }
    va_start(ap, fmt);
    vsnprintf(*buf + *len, *cap - *len, fmt, ap);
    va_end(ap);
    *len += need;
}

static char *json_escape(const char *src)
{
    size_t slen = strlen(src);
    char *dst = malloc(slen * 2 + 1);
    size_t di = 0;
    for (size_t i = 0; i < slen; i++) {
        unsigned char c = src[i];
        switch (c) {
            case '"': dst[di++] = '\\'; dst[di++] = '"'; break;
            case '\\': dst[di++] = '\\'; dst[di++] = '\\'; break;
            case '\b': dst[di++] = '\\'; dst[di++] = 'b'; break;
            case '\f': dst[di++] = '\\'; dst[di++] = 'f'; break;
            case '\n': dst[di++] = '\\'; dst[di++] = 'n'; break;
            case '\r': dst[di++] = '\\'; dst[di++] = 'r'; break;
            case '\t': dst[di++] = '\\'; dst[di++] = 't'; break;
            default:
                if (c < 0x20) {
                    di += snprintf(dst + di, 7, "\\u%04x", c);
                } else {
                    dst[di++] = c;
                }
        }
    }
    dst[di] = '\0';
    return dst;
}

lm_gui_daemon *lm_gui_daemon_start(const char *daemon_path, lm_gui_state *state, char err[256])
{
    int stdin_pipe[2], stdout_pipe[2];
    if (pipe(stdin_pipe) != 0 || pipe(stdout_pipe) != 0) {
        snprintf(err, 256, "pipe() failed: %s", strerror(errno));
        return NULL;
    }

    pid_t pid = fork();
    if (pid < 0) {
        snprintf(err, 256, "fork() failed: %s", strerror(errno));
        close(stdin_pipe[0]); close(stdin_pipe[1]);
        close(stdout_pipe[0]); close(stdout_pipe[1]);
        return NULL;
    }

    if (pid == 0) {
        /* Child: exec daemon */
        dup2(stdin_pipe[0], STDIN_FILENO);
        dup2(stdout_pipe[1], STDOUT_FILENO);
        close(stdin_pipe[0]); close(stdin_pipe[1]);
        close(stdout_pipe[0]); close(stdout_pipe[1]);
        execl(daemon_path, "litemusic-daemon", (char *)NULL);
        _exit(127);
    }

    /* Parent */
    close(stdin_pipe[0]);
    close(stdout_pipe[1]);

    lm_gui_daemon *d = calloc(1, sizeof(*d));
    d->pid = pid;
    d->stdin_fd = stdin_pipe[1];
    d->stdout_fd = stdout_pipe[0];
    d->state = state;
    d->running = true;
    pthread_mutex_init(&d->send_lock, NULL);

    if (pthread_create(&d->reader_thread, NULL, reader_thread, d) != 0) {
        snprintf(err, 256, "pthread_create failed: %s", strerror(errno));
        close(d->stdin_fd);
        close(d->stdout_fd);
        kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        pthread_mutex_destroy(&d->send_lock);
        free(d);
        return NULL;
    }

    return d;
}

static void send_json_locked(lm_gui_daemon *d, const char *json)
{
    pthread_mutex_lock(&d->send_lock);
    size_t len = strlen(json);
    ssize_t written = 0;
    while (written < (ssize_t)len) {
        ssize_t n = write(d->stdin_fd, json + written, len - written);
        if (n <= 0) {
            if (errno == EINTR) continue;
            break;
        }
        written += n;
    }
    /* Newline delimiter */
    write(d->stdin_fd, "\n", 1);
    pthread_mutex_unlock(&d->send_lock);
}

bool lm_gui_daemon_send(lm_gui_daemon *d, const char *json)
{
    if (!d || !d->running) return false;
    send_json_locked(d, json);
    return true;
}

bool lm_gui_daemon_cmd_search(lm_gui_daemon *d, int id, const char *query)
{
    char *escaped = json_escape(query);
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "{\"id\":%d,\"cmd\":\"search\",\"query\":\"%s\"}", id, escaped);
    free(escaped);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_suggest(lm_gui_daemon *d, const char *query)
{
    char *escaped = json_escape(query);
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"suggest\",\"query\":\"%s\"}", escaped);
    free(escaped);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_play(lm_gui_daemon *d, int id, const lm_gui_track *track)
{
    char *escaped_vid = json_escape(track->video_id);
    char *escaped_title = json_escape(track->title);
    char *escaped_artists = json_escape(track->artists);
    char *escaped_album = json_escape(track->album);
    char *escaped_thumb = json_escape(track->thumbnail_url);

    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
        "{\"id\":%d,\"cmd\":\"play\",\"video_id\":\"%s\",\"track\":{"
        "\"video_id\":\"%s\",\"title\":\"%s\",\"artists\":\"%s\",\"album\":\"%s\","
        "\"thumbnail_url\":\"%s\",\"duration_ms\":%lld}}",
        id, escaped_vid, escaped_vid, escaped_title, escaped_artists, escaped_album,
        escaped_thumb, (long long)track->duration_ms);

    free(escaped_vid);
    free(escaped_title);
    free(escaped_artists);
    free(escaped_album);
    free(escaped_thumb);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_play_index(lm_gui_daemon *d, int index)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"play_index\",\"index\":%d}", index);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_toggle(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"toggle\"}");
}

bool lm_gui_daemon_cmd_stop(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"stop\"}");
}

bool lm_gui_daemon_cmd_next(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"next\"}");
}

bool lm_gui_daemon_cmd_prev(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"prev\"}");
}

bool lm_gui_daemon_cmd_seek(lm_gui_daemon *d, int64_t position_ms)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"seek\",\"position_ms\":%lld}", (long long)position_ms);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_volume(lm_gui_daemon *d, int volume)
{
    char cmd[128];
    snprintf(cmd, sizeof(cmd), "{\"cmd\":\"volume\",\"volume\":%d}", volume);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_dsp(lm_gui_daemon *d, const lm_gui_dsp *dsp)
{
    char cmd[512];
    snprintf(cmd, sizeof(cmd),
        "{\"cmd\":\"dsp\",\"bass_db\":%.2f,\"gain_db\":%.2f,\"normalize\":%d,\"speed\":%.3f,\"pitch_semitones\":%d}",
        dsp->bass_db, dsp->gain_db, dsp->normalize, dsp->speed, dsp->pitch_semitones);
    return lm_gui_daemon_send(d, cmd);
}

bool lm_gui_daemon_cmd_state(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"state\"}");
}

bool lm_gui_daemon_cmd_quit(lm_gui_daemon *d)
{
    return lm_gui_daemon_send(d, "{\"cmd\":\"quit\"}");
}

/* JSON parsing helpers */
static inline const char *json_get_str(yyjson_val *obj, const char *key, const char *def)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    return (v && yyjson_is_str(v)) ? yyjson_get_str(v) : def;
}

static inline int64_t json_get_int(yyjson_val *obj, const char *key, int64_t def)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    return (v && yyjson_is_int(v)) ? yyjson_get_int(v) : def;
}

static inline double json_get_double(yyjson_val *obj, const char *key, double def)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    return (v && yyjson_is_real(v)) ? yyjson_get_real(v) : def;
}

static inline bool json_get_bool(yyjson_val *obj, const char *key, bool def)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    return (v && yyjson_is_bool(v)) ? yyjson_get_bool(v) : def;
}

static void parse_track(yyjson_val *obj, lm_gui_track *track)
{
    memset(track, 0, sizeof(*track));
    const char *vid = json_get_str(obj, "video_id", "");
    strncpy(track->video_id, vid, sizeof(track->video_id) - 1);
    const char *title = json_get_str(obj, "title", "");
    strncpy(track->title, title, sizeof(track->title) - 1);
    const char *artists = json_get_str(obj, "artists", "");
    strncpy(track->artists, artists, sizeof(track->artists) - 1);
    const char *album = json_get_str(obj, "album", "");
    strncpy(track->album, album, sizeof(track->album) - 1);
    const char *thumb = json_get_str(obj, "thumbnail_url", "");
    strncpy(track->thumbnail_url, thumb, sizeof(track->thumbnail_url) - 1);
    track->duration_ms = json_get_int(obj, "duration_ms", 0);
}

static void handle_snapshot(lm_gui_state *state, yyjson_val *evt)
{
    const char *status_str = json_get_str(evt, "status", "idle");
    if (strcmp(status_str, "playing") == 0) state->status = LM_GUI_PLAYBACK_PLAYING;
    else if (strcmp(status_str, "paused") == 0) state->status = LM_GUI_PLAYBACK_PAUSED;
    else if (strcmp(status_str, "loading") == 0) state->status = LM_GUI_PLAYBACK_LOADING;
    else if (strcmp(status_str, "stopped") == 0) state->status = LM_GUI_PLAYBACK_STOPPED;
    else if (strcmp(status_str, "error") == 0) state->status = LM_GUI_PLAYBACK_ERROR;
    else state->status = LM_GUI_PLAYBACK_IDLE;

    state->position_ms = json_get_int(evt, "position_ms", 0);
    state->duration_ms = json_get_int(evt, "duration_ms", 0);
    state->volume = (int)json_get_int(evt, "volume", 0);
    state->queue_index = (int)json_get_int(evt, "index", 0);
    state->queue_count = (int)json_get_int(evt, "queue_count", 0);

    const char *err = json_get_str(evt, "error", "");
    strncpy(state->error_msg, err, sizeof(state->error_msg) - 1);
    state->error = err[0] != '\0';

    yyjson_val *track_obj = yyjson_obj_get(evt, "track");
    if (track_obj && yyjson_is_obj(track_obj)) {
        parse_track(track_obj, &state->current_track);
    } else {
        memset(&state->current_track, 0, sizeof(state->current_track));
    }
}

static void handle_queue(lm_gui_state *state, yyjson_val *evt)
{
    yyjson_val *tracks = yyjson_obj_get(evt, "tracks");
    state->queue_count = 0;
    if (tracks && yyjson_is_arr(tracks)) {
        size_t idx, max;
        yyjson_val *track_obj;
        yyjson_arr_foreach(tracks, idx, max, track_obj) {
            if (state->queue_count < LM_GUI_MAX_TRACKS) {
                parse_track(track_obj, &state->queue[state->queue_count++]);
            }
        }
    }
    state->queue_index = (int)json_get_int(evt, "index", 0);
}

static void handle_track_list(lm_gui_state *state, yyjson_val *evt)
{
    const char *query = json_get_str(evt, "query", "");
    strncpy(state->results_query, query, sizeof(state->results_query) - 1);
    state->results_count = 0;
    state->selected_index = 0;
    state->search_state = 2; /* ready */

    yyjson_val *tracks = yyjson_obj_get(evt, "tracks");
    if (tracks && yyjson_is_arr(tracks)) {
        size_t idx, max;
        yyjson_val *track_obj;
        yyjson_arr_foreach(tracks, idx, max, track_obj) {
            if (state->results_count < LM_GUI_MAX_TRACKS) {
                parse_track(track_obj, &state->results[state->results_count++]);
            }
        }
    }
}

static void handle_suggest(lm_gui_state *state, yyjson_val *evt)
{
    const char *query = json_get_str(evt, "query", "");
    strncpy(state->suggestions.current_query, query, sizeof(state->suggestions.current_query) - 1);
    state->suggestions.query_count = 0;
    state->suggestions.track_count = 0;

    yyjson_val *queries = yyjson_obj_get(evt, "queries");
    if (queries && yyjson_is_arr(queries)) {
        size_t idx, max;
        yyjson_val *q;
        yyjson_arr_foreach(queries, idx, max, q) {
            if (state->suggestions.query_count < LM_GUI_MAX_SUGGESTIONS && yyjson_is_str(q)) {
                const char *s = yyjson_get_str(q);
                strncpy(state->suggestions.queries[state->suggestions.query_count++], s,
                        LM_GUI_MAX_QUERY_LEN - 1);
            }
        }
    }

    yyjson_val *tracks = yyjson_obj_get(evt, "tracks");
    if (tracks && yyjson_is_arr(tracks)) {
        size_t idx, max;
        yyjson_val *track_obj;
        yyjson_arr_foreach(tracks, idx, max, track_obj) {
            if (state->suggestions.track_count < LM_GUI_MAX_SUGGESTIONS) {
                parse_track(track_obj, &state->suggestions.tracks[state->suggestions.track_count++]);
            }
        }
    }
}

static void handle_dsp(lm_gui_state *state, yyjson_val *evt)
{
    state->dsp.bass_db = json_get_double(evt, "bass_db", 0);
    state->dsp.gain_db = json_get_double(evt, "gain_db", 0);
    state->dsp.normalize = json_get_int(evt, "normalize", 0);
    state->dsp.speed = json_get_double(evt, "speed", 1.0);
    state->dsp.pitch_semitones = (int)json_get_int(evt, "pitch_semitones", 0);
}

static void handle_status(lm_gui_state *state, yyjson_val *evt)
{
    const char *msg = json_get_str(evt, "message", "");
    strncpy(state->bridge_message, msg, sizeof(state->bridge_message) - 1);
}

static void handle_error(lm_gui_state *state, yyjson_val *evt)
{
    const char *code = json_get_str(evt, "code", "error");
    const char *msg = json_get_str(evt, "message", "unknown error");
    strncpy(state->error_msg, msg, sizeof(state->error_msg) - 1);
    state->error = 1;
    if (strcmp(code, "resolve_failed") == 0) {
        state->search_state = 3; /* error */
        strncpy(state->search_error, msg, sizeof(state->search_error) - 1);
    }
}

static void handle_ready(lm_gui_state *state, yyjson_val *evt)
{
    (void)evt;
    state->bridge_state = 1; /* online */
    state->bridge_message[0] = '\0';
}

static void *reader_thread(void *arg)
{
    lm_gui_daemon *d = arg;
    FILE *fp = fdopen(d->stdout_fd, "r");
    if (!fp) {
        d->running = false;
        return NULL;
    }

    char line[8192];
    while (d->running && fgets(line, sizeof(line), fp)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0) continue;

        yyjson_doc *doc = yyjson_read(line, len, 0);
        if (!doc) continue;
        yyjson_val *root = yyjson_doc_get_root(doc);
        if (!root || !yyjson_is_obj(root)) {
            yyjson_doc_free(doc);
            continue;
        }

        const char *event = json_get_str(root, "event", "");
        if (strcmp(event, "snapshot") == 0) handle_snapshot(d->state, root);
        else if (strcmp(event, "queue") == 0) handle_queue(d->state, root);
        else if (strcmp(event, "track_list") == 0) handle_track_list(d->state, root);
        else if (strcmp(event, "suggest") == 0) handle_suggest(d->state, root);
        else if (strcmp(event, "dsp") == 0) handle_dsp(d->state, root);
        else if (strcmp(event, "status") == 0) handle_status(d->state, root);
        else if (strcmp(event, "error") == 0) handle_error(d->state, root);
        else if (strcmp(event, "ready") == 0) handle_ready(d->state, root);

        yyjson_doc_free(doc);
    }

    fclose(fp);
    d->running = false;
    return NULL;
}

void lm_gui_daemon_stop(lm_gui_daemon *d)
{
    if (!d) return;
    d->running = false;
    lm_gui_daemon_cmd_quit(d);
    close(d->stdin_fd);
    pthread_join(d->reader_thread, NULL);
    close(d->stdout_fd);
    int status;
    waitpid(d->pid, &status, 0);
    pthread_mutex_destroy(&d->send_lock);
    free(d);
}