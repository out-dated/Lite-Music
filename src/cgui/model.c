#include "model.h"

#include "yyjson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define APP_DIR "LiteMusic"

static void copy_json_str(char *dst, size_t size, yyjson_val *obj,
                          const char *key)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    const char *s = (v != NULL && yyjson_is_str(v)) ? yyjson_get_str(v) : "";
    lm_copy(dst, size, s != NULL ? s : "");
}

static int64_t get_i64(yyjson_val *obj, const char *key, int64_t fallback)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    if (v == NULL || !yyjson_is_num(v)) {
        return fallback;
    }
    return yyjson_get_sint(v);
}

static double get_num(yyjson_val *obj, const char *key, double fallback)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    if (v == NULL || !yyjson_is_num(v)) {
        return fallback;
    }
    return yyjson_get_real(v);
}

static void parse_track(yyjson_val *obj, Track *t)
{
    memset(t, 0, sizeof(*t));
    if (obj == NULL || !yyjson_is_obj(obj)) {
        return;
    }
    copy_json_str(t->video_id, sizeof(t->video_id), obj, "video_id");
    copy_json_str(t->title, sizeof(t->title), obj, "title");
    copy_json_str(t->artists, sizeof(t->artists), obj, "artists");
    copy_json_str(t->album, sizeof(t->album), obj, "album");
    copy_json_str(t->thumb, sizeof(t->thumb), obj, "thumbnail_url");
    t->duration_ms = get_i64(obj, "duration_ms", 0);
}

static int parse_tracks(yyjson_val *arr, Track *out, int max)
{
    int n = 0;
    size_t i, m;
    yyjson_val *v;

    if (arr == NULL || !yyjson_is_arr(arr)) {
        return 0;
    }
    yyjson_arr_foreach(arr, i, m, v)
    {
        if (n >= max) {
            break;
        }
        parse_track(v, &out[n]);
        if (out[n].video_id[0] != '\0') {
            n++;
        }
    }
    return n;
}

static void app_dir(char *out, size_t size, const char *file)
{
    const char *home = getenv("HOME");

    snprintf(out, size, "%s/Library/Application Support/%s/%s",
             home != NULL ? home : ".", APP_DIR, file);
}

static void ensure_dirs(void)
{
    const char *home = getenv("HOME");
    char path[1024];

    snprintf(path, sizeof(path), "%s/Library/Application Support", home);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Library/Application Support/%s", home,
             APP_DIR);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Library/Caches/%s", home, APP_DIR);
    mkdir(path, 0755);
    snprintf(path, sizeof(path), "%s/Library/Caches/%s/covers", home, APP_DIR);
    mkdir(path, 0755);
}

static void add_uniq(Track *list, int *count, int max, const Track *t,
                     bool front)
{
    int i;

    if (t == NULL || t->video_id[0] == '\0') {
        return;
    }
    for (i = 0; i < *count; i++) {
        if (strcmp(list[i].video_id, t->video_id) == 0) {
            if (front && i > 0) {
                Track tmp = list[i];
                memmove(list + 1, list, sizeof(Track) * (size_t)i);
                list[0] = tmp;
            }
            return;
        }
    }
    if (*count < max) {
        if (front) {
            memmove(list + 1, list, sizeof(Track) * (size_t)*count);
            list[0] = *t;
        } else {
            list[*count] = *t;
        }
        (*count)++;
    } else if (front) {
        memmove(list + 1, list, sizeof(Track) * (size_t)(max - 1));
        list[0] = *t;
    }
}

static void save_tracks(const char *file, const Track *list, int count)
{
    char path[1024];
    yyjson_mut_doc *doc;
    yyjson_mut_val *arr;
    char *json;
    FILE *f;
    int i;

    app_dir(path, sizeof(path), file);
    doc = yyjson_mut_doc_new(NULL);
    arr = yyjson_mut_arr(doc);
    yyjson_mut_doc_set_root(doc, arr);
    for (i = 0; i < count; i++) {
        yyjson_mut_val *o = yyjson_mut_obj(doc);
        yyjson_mut_obj_add_str(doc, o, "video_id", list[i].video_id);
        yyjson_mut_obj_add_str(doc, o, "title", list[i].title);
        yyjson_mut_obj_add_str(doc, o, "artists", list[i].artists);
        yyjson_mut_obj_add_str(doc, o, "album", list[i].album);
        yyjson_mut_obj_add_str(doc, o, "thumbnail_url", list[i].thumb);
        yyjson_mut_obj_add_int(doc, o, "duration_ms", list[i].duration_ms);
        yyjson_mut_arr_append(arr, o);
    }
    json = yyjson_mut_write(doc, 0, NULL);
    if (json != NULL) {
        f = fopen(path, "wb");
        if (f != NULL) {
            fputs(json, f);
            fclose(f);
        }
        free(json);
    }
    yyjson_mut_doc_free(doc);
}

static int load_tracks(const char *file, Track *list, int max)
{
    char path[1024];
    FILE *f;
    long size;
    char *buf;
    yyjson_doc *doc;
    int n = 0;

    app_dir(path, sizeof(path), file);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 4 * 1024 * 1024) {
        fclose(f);
        return 0;
    }
    buf = malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return 0;
    }
    if (fread(buf, 1, (size_t)size, f) == (size_t)size) {
        buf[size] = '\0';
        doc = yyjson_read(buf, (size_t)size, 0);
        if (doc != NULL) {
            n = parse_tracks(yyjson_doc_get_root(doc), list, max);
            yyjson_doc_free(doc);
        }
    }
    free(buf);
    fclose(f);
    return n;
}

void model_init(Model *m)
{
    memset(m, 0, sizeof(*m));
    ensure_dirs();
    m->favorite_count = load_tracks("favorites.json", m->favorites, LM_FAV_MAX);
    m->history_count = load_tracks("history.json", m->history,
                                   LM_HISTORY_MAX);
    m->feed_count = load_tracks("feed.json", m->feed, LM_FEED_MAX);
    m->volume = 80;
    m->dsp.speed = 1.0;
    m->dsp.gain_db = 0.0;
    m->status = LM_ST_IDLE;
}

void model_free(Model *m)
{
    (void)m;
}

void model_tick(Model *m, double now)
{
    m->now = now;
}

static const char *status_of(const char *s)
{
    return s != NULL ? s : "";
}

/* ------------------------------------------------------------------ */
/* For You feed: an endless list of songs suggested by YouTube          */
/* ------------------------------------------------------------------ */

static void feed_norm(char *out, size_t size, const char *raw)
{
    size_t o = 0;
    const char *p = raw;
    bool space = false;

    if (raw == NULL) {
        if (size > 0) {
            out[0] = '\0';
        }
        return;
    }
    while (*p != '\0' && o + 1 < size) {
        unsigned char c = (unsigned char)*p++;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            space = o > 0;
            continue;
        }
        if (space) {
            out[o++] = ' ';
            space = false;
        }
        out[o++] = (char)c;
    }
    out[o] = '\0';
}

static bool feed_seed_seen(const Model *m, const char *seed)
{
    int i;
    for (i = 0; i < m->feed_seen_count; i++) {
        if (strcmp(m->feed_seen[i], seed) == 0) {
            return true;
        }
    }
    return false;
}

static void feed_add_seed(Model *m, const char *raw)
{
    char seed[LM_FEED_SEED_LEN];

    feed_norm(seed, sizeof(seed), raw);
    if (strlen(seed) <= 3 || m->feed_queue_count >= LM_FEED_SEEDS ||
        m->feed_seen_count >= LM_FEED_SEEDS) {
        return;
    }
    if (feed_seed_seen(m, seed)) {
        return;
    }
    lm_copy(m->feed_seen[m->feed_seen_count++], LM_FEED_SEED_LEN, seed);
    lm_copy(m->feed_queue[m->feed_queue_count++], LM_FEED_SEED_LEN, seed);
}

static void feed_refill(Model *m)
{
    static const char *prompts[] = {"Phonk", "Funk", "Daft Punk", "Nujabes",
                                    "Tame Impala", "Lo-fi"};
    char line[LM_FEED_SEED_LEN];
    int i;

    if (m->feed_queue_count > 0) {
        return;
    }
    for (i = 0; i < m->history_count && i < 40; i++) {
        snprintf(line, sizeof(line), "%s %s", m->history[i].title,
                 m->history[i].artists);
        feed_add_seed(m, line);
    }
    for (i = m->feed_count - 1; i >= 0 && i >= m->feed_count - 40; i--) {
        snprintf(line, sizeof(line), "%s %s", m->feed[i].title,
                 m->feed[i].artists);
        feed_add_seed(m, line);
    }
    for (i = 0; i < 6; i++) {
        feed_add_seed(m, prompts[i]);
    }
    /* Every seed was used in this round: start the round again. */
    if (m->feed_queue_count == 0) {
        m->feed_seen_count = 0;
        for (i = 0; i < m->history_count && i < 8; i++) {
            snprintf(line, sizeof(line), "%s %s", m->history[i].title,
                     m->history[i].artists);
            feed_add_seed(m, line);
        }
        for (i = 0; i < 6; i++) {
            feed_add_seed(m, prompts[i]);
        }
    }
}

static bool feed_has_track(const Model *m, const char *video_id)
{
    int i;
    for (i = 0; i < m->feed_count; i++) {
        if (strcmp(m->feed[i].video_id, video_id) == 0) {
            return true;
        }
    }
    return false;
}

static bool history_has_track(const Model *m, const char *video_id)
{
    int i;
    for (i = 0; i < m->history_count; i++) {
        if (strcmp(m->history[i].video_id, video_id) == 0) {
            return true;
        }
    }
    return false;
}

static void feed_absorb(Model *m, yyjson_val *root, const char *query)
{
    yyjson_val *arr;
    yyjson_val *v;
    size_t i, n;
    int added = 0;
    int queries = 0;
    char line[LM_FEED_SEED_LEN];

    arr = yyjson_obj_get(root, "queries");
    if (arr != NULL && yyjson_is_arr(arr)) {
        yyjson_arr_foreach(arr, i, n, v)
        {
            if (yyjson_is_str(v)) {
                const char *q = yyjson_get_str(v);
                if (q != NULL && q[0] != '\0') {
                    feed_add_seed(m, q);
                    queries++;
                }
            }
        }
    }
    arr = yyjson_obj_get(root, "tracks");
    if (arr != NULL && yyjson_is_arr(arr)) {
        yyjson_arr_foreach(arr, i, n, v)
        {
            Track t;
            if (m->feed_count >= LM_FEED_MAX) {
                break;
            }
            parse_track(v, &t);
            if (t.video_id[0] == '\0' ||
                history_has_track(m, t.video_id) ||
                feed_has_track(m, t.video_id)) {
                continue;
            }
            m->feed[m->feed_count++] = t;
            added++;
        }
    }
    /* Song names also make good seeds, so the feed keeps going even when
     * YouTube returns no related searches. */
    for (i = 0; i < 8 && i < (size_t)m->feed_count; i++) {
        const Track *t = &m->feed[m->feed_count - 1 - (int)i];
        snprintf(line, sizeof(line), "%s %s", t->title, t->artists);
        feed_add_seed(m, line);
    }
    if (added > 0) {
        save_tracks("feed.json", m->feed, m->feed_count);
    } else if (queries == 0) {
        m->feed_backoff = m->now + 1.5;
    }
    (void)query;
}

/* Called once per frame. It asks for one new page only when the previous
 * answer arrived and the back-off passed, so it never floods the server. */
void model_feed_pump(Model *m, Ipc *ipc)
{
    char seed[LM_FEED_SEED_LEN];
    int i;

    if (!m->ready || !ipc->running) {
        return;
    }
    if (m->feed_loading) {
        if (m->now - m->feed_pending_at > 8.0) {
            m->feed_loading = false;
            m->feed_pending[0] = '\0';
            m->feed_backoff = m->now + 1.5;
        }
        return;
    }
    if (m->now < m->feed_backoff) {
        return;
    }
    feed_refill(m);
    if (m->feed_queue_count <= 0) {
        return;
    }
    lm_copy(seed, sizeof(seed), m->feed_queue[0]);
    for (i = 1; i < m->feed_queue_count; i++) {
        lm_copy(m->feed_queue[i - 1], LM_FEED_SEED_LEN, m->feed_queue[i]);
    }
    m->feed_queue_count--;
    lm_copy(m->feed_pending, sizeof(m->feed_pending), seed);
    m->feed_pending_at = m->now;
    m->feed_loading = true;
    ipc_suggest(ipc, seed);
}

void model_apply(Model *m, const char *line)
{
    yyjson_doc *doc = yyjson_read(line, strlen(line), 0);
    yyjson_val *root;
    const char *event;

    if (doc == NULL) {
        return;
    }
    root = yyjson_doc_get_root(doc);
    event = yyjson_get_str(yyjson_obj_get(root, "event"));
    if (event == NULL) {
        yyjson_doc_free(doc);
        return;
    }

    if (strcmp(event, "ready") == 0) {
        m->ready = true;
        m->online = true;
    } else if (strcmp(event, "snapshot") == 0) {
        const char *st = status_of(yyjson_get_str(
            yyjson_obj_get(root, "status")));
        Track t;
        yyjson_val *tv = yyjson_obj_get(root, "track");

        m->position_ms = get_i64(root, "position_ms", m->position_ms);
        m->duration_ms = get_i64(root, "duration_ms", m->duration_ms);
        m->volume = (int)get_i64(root, "volume", m->volume);
        m->index = (int)get_i64(root, "index", m->index);
        m->daemon_queue_count = (int)get_i64(root, "queue_count", 0);
        m->snapshot_time = m->now;
        copy_json_str(m->error, sizeof(m->error), root, "error");

        if (strcmp(st, "playing") == 0) {
            m->status = LM_ST_PLAYING;
        } else if (strcmp(st, "paused") == 0) {
            m->status = LM_ST_PAUSED;
        } else if (strcmp(st, "loading") == 0) {
            m->status = LM_ST_LOADING;
        } else if (strcmp(st, "stopped") == 0) {
            m->status = LM_ST_STOPPED;
        } else if (strcmp(st, "error") == 0) {
            m->status = LM_ST_ERROR;
        } else {
            m->status = LM_ST_IDLE;
        }

        parse_track(tv, &t);
        if (t.video_id[0] != '\0') {
            if (!m->has_current ||
                strcmp(m->current.video_id, t.video_id) != 0) {
                m->changed_track = true;
                m->current = t;
                m->has_current = true;
                add_uniq(m->history, &m->history_count, LM_HISTORY_MAX, &t,
                         true);
                save_tracks("history.json", m->history, m->history_count);
            } else {
                m->current = t;
            }
        }
    } else if (strcmp(event, "queue") == 0) {
        m->queue_len = parse_tracks(yyjson_obj_get(root, "tracks"), m->queue,
                                    LM_QUEUE_MAX);
        m->daemon_queue_count = (int)get_i64(root, "count", m->queue_len);
        m->index = (int)get_i64(root, "index", m->index);
    } else if (strcmp(event, "track_list") == 0) {
        int64_t id = get_i64(root, "id", -1);
        if (id == m->search_id) {
            m->result_count = parse_tracks(yyjson_obj_get(root, "tracks"),
                                           m->results, LM_MAX_TRACKS);
            m->searching = false;
        }
    } else if (strcmp(event, "suggest") == 0) {
        const char *q = yyjson_get_str(yyjson_obj_get(root, "query"));
        if (m->feed_pending[0] != '\0' && q != NULL &&
            strcmp(q, m->feed_pending) == 0) {
            feed_absorb(m, root, q);
            m->feed_loading = false;
            m->feed_pending[0] = '\0';
        } else {
            yyjson_val *arr = yyjson_obj_get(root, "queries");
            size_t i, n;
            yyjson_val *v;
            m->suggestion_count = 0;
            if (arr != NULL && yyjson_is_arr(arr)) {
                yyjson_arr_foreach(arr, i, n, v)
                {
                    if (m->suggestion_count < LM_SUGGEST_MAX &&
                        yyjson_is_str(v)) {
                        lm_copy(m->suggestions[m->suggestion_count], 128,
                                yyjson_get_str(v));
                        m->suggestion_count++;
                    }
                }
            }
        }
    } else if (strcmp(event, "dsp") == 0) {
        m->dsp.bass_db = get_num(root, "bass_db", m->dsp.bass_db);
        m->dsp.treble_db = get_num(root, "treble_db", m->dsp.treble_db);
        m->dsp.gain_db = get_num(root, "gain_db", m->dsp.gain_db);
        m->dsp.speed = get_num(root, "speed", m->dsp.speed);
        m->dsp.pitch_semitones =
            (int)get_i64(root, "pitch_semitones", m->dsp.pitch_semitones);
        m->dsp.normalize =
            (int)get_i64(root, "normalize", m->dsp.normalize);
    } else if (strcmp(event, "lyrics") == 0) {
        char vid[LM_VIDEO_ID];
        yyjson_val *lines;
        yyjson_val *v;
        size_t i, n;
        copy_json_str(vid, sizeof(vid), root, "video_id");
        if (m->lyrics_for[0] == '\0' || strcmp(vid, m->lyrics_for) == 0) {
            lm_copy(m->lyrics_for, sizeof(m->lyrics_for), vid);
            lm_copy(m->lyrics_source, sizeof(m->lyrics_source),
                    yyjson_get_str(yyjson_obj_get(root, "source")) != NULL
                        ? yyjson_get_str(yyjson_obj_get(root, "source"))
                        : "");
            {
                yyjson_val *sy = yyjson_obj_get(root, "synced");
                m->lyrics_synced = sy != NULL && yyjson_is_bool(sy) &&
                                   yyjson_get_bool(sy);
            }
            m->lyric_count = 0;
            lines = yyjson_obj_get(root, "lines");
            if (lines != NULL && yyjson_is_arr(lines)) {
                yyjson_arr_foreach(lines, i, n, v)
                {
                    if (m->lyric_count >= LM_LYRIC_MAX) {
                        break;
                    }
                    lm_copy(m->lyrics[m->lyric_count].text,
                            sizeof(m->lyrics[m->lyric_count].text),
                            yyjson_get_str(yyjson_obj_get(v, "text")) != NULL
                                ? yyjson_get_str(yyjson_obj_get(v, "text"))
                                : "");
                    m->lyrics[m->lyric_count].t =
                        get_i64(v, "t", -1);
                    m->lyric_count++;
                }
            }
            m->lyrics_found = m->lyric_count > 0;
            m->lyrics_loading = false;
        }
    } else if (strcmp(event, "status") == 0) {
        copy_json_str(m->status_msg, sizeof(m->status_msg), root, "message");
        m->status_time = m->now;
    } else if (strcmp(event, "error") == 0) {
        copy_json_str(m->error, sizeof(m->error), root, "message");
        m->status_time = m->now;
    }
    yyjson_doc_free(doc);
}

void model_drain(Model *m, Ipc *ipc)
{
    int guard = 0;
    char *line;

    while ((line = ipc_poll(ipc)) != NULL && guard++ < 64) {
        model_apply(m, line);
        free(line);
    }
}

int64_t model_position(const Model *m)
{
    double extra = 0.0;
    if (m->status == LM_ST_PLAYING) {
        extra = (m->now - m->snapshot_time) * 1000.0 *
                (m->dsp.speed > 0.1 ? m->dsp.speed : 1.0);
    }
    if (extra < 0.0) {
        extra = 0.0;
    }
    return m->position_ms + (int64_t)extra;
}

void model_search(Model *m, Ipc *ipc, const char *query)
{
    m->search_id++;
    m->searching = true;
    /* Keep the previous rows on screen while the new query runs, so the
     * page never blanks between keystrokes. */
    lm_copy(m->query, sizeof(m->query), query);
    ipc_search(ipc, m->search_id, query);
}

void model_play(Model *m, Ipc *ipc, const Track *track)
{
    m->current = *track;
    m->has_current = true;
    m->status = LM_ST_LOADING;
    m->position_ms = 0;
    m->duration_ms = track->duration_ms;
    m->error[0] = '\0';
    add_uniq(m->history, &m->history_count, LM_HISTORY_MAX, track, true);
    save_tracks("history.json", m->history, m->history_count);
    ipc_play(ipc, track);
}

void model_play_index(Model *m, Ipc *ipc, int index)
{
    if (index >= 0 && index < m->queue_len) {
        m->current = m->queue[index];
        m->has_current = true;
        m->status = LM_ST_LOADING;
    }
    ipc_play_index(ipc, index);
}

void model_toggle(Model *m, Ipc *ipc)
{
    (void)m;
    ipc_toggle(ipc);
}

void model_next(Model *m, Ipc *ipc)
{
    (void)m;
    ipc_next(ipc);
}

void model_prev(Model *m, Ipc *ipc)
{
    (void)m;
    ipc_prev(ipc);
}

void model_seek(Model *m, Ipc *ipc, int64_t ms)
{
    m->position_ms = ms;
    m->snapshot_time = m->now;
    ipc_seek(ipc, ms);
}

void model_volume(Model *m, Ipc *ipc, int volume)
{
    m->volume = volume;
    ipc_volume(ipc, volume);
}

void model_dsp(Model *m, Ipc *ipc)
{
    ipc_dsp(ipc, &m->dsp);
}

void model_lyrics(Model *m, Ipc *ipc, const Track *track)
{
    if (track == NULL || track->video_id[0] == '\0') {
        return;
    }
    if (m->lyrics_for[0] != '\0' &&
        strcmp(m->lyrics_for, track->video_id) == 0 &&
        !m->lyrics_loading) {
        return;
    }
    lm_copy(m->lyrics_for, sizeof(m->lyrics_for), track->video_id);
    m->lyric_count = 0;
    m->lyrics_found = false;
    m->lyrics_loading = true;
    m->lyrics_synced = false;
    m->lyrics_source[0] = '\0';
    ipc_lyrics(ipc, track);
}

int model_lyric_at(const Model *m)
{
    int64_t pos = model_position(m);
    int active = -1;
    int i;
    if (!m->lyrics_synced) {
        return -1;
    }
    for (i = 0; i < m->lyric_count; i++) {
        if (m->lyrics[i].t >= 0 && m->lyrics[i].t <= pos) {
            active = i;
        } else if (m->lyrics[i].t > pos) {
            break;
        }
    }
    return active;
}

void model_favorite(Model *m, const Track *track)
{
    int i;
    for (i = 0; i < m->favorite_count; i++) {
        if (strcmp(m->favorites[i].video_id, track->video_id) == 0) {
            memmove(m->favorites + i, m->favorites + i + 1,
                    sizeof(Track) * (size_t)(m->favorite_count - i - 1));
            m->favorite_count--;
            save_tracks("favorites.json", m->favorites, m->favorite_count);
            return;
        }
    }
    add_uniq(m->favorites, &m->favorite_count, LM_FAV_MAX, track, true);
    save_tracks("favorites.json", m->favorites, m->favorite_count);
}

bool model_is_favorite(const Model *m, const char *video_id)
{
    int i;
    for (i = 0; i < m->favorite_count; i++) {
        if (strcmp(m->favorites[i].video_id, video_id) == 0) {
            return true;
        }
    }
    return false;
}

void model_clear_history(Model *m)
{
    m->history_count = 0;
    save_tracks("history.json", m->history, 0);
}

const char *model_status_text(const Model *m)
{
    if (m->error[0] != '\0') {
        return m->error;
    }
    if (m->status_msg[0] != '\0' && m->now - m->status_time < 4.0) {
        return m->status_msg;
    }
    if (!m->online) {
        return "Server offline";
    }
    switch (m->status) {
    case LM_ST_LOADING:
        return "Resolving audio...";
    case LM_ST_PLAYING:
        return "Playing";
    case LM_ST_PAUSED:
        return "Paused";
    case LM_ST_ERROR:
        return "Playback error";
    default:
        return "Ready";
    }
}
