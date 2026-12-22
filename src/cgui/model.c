#include "model.h"

#include "litemusic/os_paths.h"
#include "yyjson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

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

static bool get_bool(yyjson_val *obj, const char *key, bool fallback)
{
    yyjson_val *v = yyjson_obj_get(obj, key);
    if (v == NULL || !yyjson_is_bool(v)) {
        return fallback;
    }
    return yyjson_get_bool(v);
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
    char base[1024];

    lm_os_app_data(base, sizeof(base));
    snprintf(out, size, "%s/%s", base, file);
}

static void ensure_dirs(void)
{
    char path[1024];

    lm_os_app_data(path, sizeof(path));
    lm_os_mkdirs(path);
    lm_os_cache(path, sizeof(path));
    lm_os_mkdirs(path);
    snprintf(path, sizeof(path), "%s/covers", path);
    lm_os_mkdir(path);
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

static int model_create_playlist_empty(Model *m)
{
    if (m->playlist_count >= LM_PLAYLIST_MAX) {
        return -1;
    }
    if (m->playlist_count >= m->playlist_cap) {
        int want = m->playlist_cap == 0 ? 4 : m->playlist_cap * 2;
        Playlist *grown;
        if (want > LM_PLAYLIST_MAX) {
            want = LM_PLAYLIST_MAX;
        }
        grown = realloc(m->playlists, sizeof(Playlist) * (size_t)want);
        if (grown == NULL) {
            return -1;
        }
        m->playlists = grown;
        m->playlist_cap = want;
    }
    {
        Playlist *p = &m->playlists[m->playlist_count];
        memset(p, 0, sizeof(*p));
        return m->playlist_count++;
    }
}

static void save_playlists(Model *m)
{
    char path[1024];
    yyjson_mut_doc *doc;
    yyjson_mut_val *arr;
    char *json;
    FILE *f;
    int i;
    int k;

    app_dir(path, sizeof(path), "playlists.json");
    doc = yyjson_mut_doc_new(NULL);
    arr = yyjson_mut_arr(doc);
    yyjson_mut_doc_set_root(doc, arr);
    for (i = 0; i < m->playlist_count; i++) {
        const Playlist *p = &m->playlists[i];
        yyjson_mut_val *po = yyjson_mut_obj(doc);
        yyjson_mut_val *tracks = yyjson_mut_arr(doc);
        yyjson_mut_obj_add_str(doc, po, "name", p->name);
        for (k = 0; k < p->track_count; k++) {
            const Track *t = &p->tracks[k];
            yyjson_mut_val *to = yyjson_mut_obj(doc);
            yyjson_mut_obj_add_str(doc, to, "video_id", t->video_id);
            yyjson_mut_obj_add_str(doc, to, "title", t->title);
            yyjson_mut_obj_add_str(doc, to, "artists", t->artists);
            yyjson_mut_obj_add_str(doc, to, "album", t->album);
            yyjson_mut_obj_add_str(doc, to, "thumbnail_url", t->thumb);
            yyjson_mut_obj_add_int(doc, to, "duration_ms", t->duration_ms);
            yyjson_mut_arr_append(tracks, to);
        }
        yyjson_mut_obj_add_val(doc, po, "tracks", tracks);
        yyjson_mut_arr_append(arr, po);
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

static void load_playlists(Model *m)
{
    char path[1024];
    FILE *f;
    long size;
    char *buf;
    yyjson_doc *doc;
    yyjson_val *root;
    size_t i;
    size_t n;
    yyjson_val *v;

    app_dir(path, sizeof(path), "playlists.json");
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    (void)fseek(f, 0, SEEK_END);
    size = ftell(f);
    (void)fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 8 * 1024 * 1024) {
        fclose(f);
        return;
    }
    buf = malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return;
    }
    if (fread(buf, 1, (size_t)size, f) == (size_t)size) {
        buf[size] = '\0';
        doc = yyjson_read(buf, (size_t)size, 0);
        if (doc != NULL) {
            root = yyjson_doc_get_root(doc);
            if (yyjson_is_arr(root)) {
                yyjson_arr_foreach(root, i, n, v)
                {
                    Playlist *p;
                    const char *name;
                    int idx;
                    if (m->playlist_count >= LM_PLAYLIST_MAX ||
                        !yyjson_is_obj(v)) {
                        continue;
                    }
                    idx = model_create_playlist_empty(m);
                    if (idx < 0) {
                        break;
                    }
                    p = &m->playlists[idx];
                    name = yyjson_get_str(yyjson_obj_get(v, "name"));
                    if (name != NULL && name[0] != '\0') {
                        lm_copy(p->name, sizeof(p->name), name);
                    }
                    p->track_count = parse_tracks(
                        yyjson_obj_get(v, "tracks"), p->tracks,
                        LM_PLAYLIST_TRACKS);
                }
            }
            yyjson_doc_free(doc);
        }
    }
    free(buf);
    fclose(f);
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

static void load_session(Model *m)
{
    char path[1024];
    FILE *f;
    long size;
    char *buf;
    yyjson_doc *doc;
    yyjson_val *root;
    yyjson_val *track;

    m->saved_volume = -1;
    m->restore_pending = false;
    m->restore_waiting = false;
    app_dir(path, sizeof(path), "playback.json");
    f = fopen(path, "rb");
    if (f == NULL) {
        return;
    }
    (void)fseek(f, 0, SEEK_END);
    size = ftell(f);
    (void)fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > 65536) {
        fclose(f);
        return;
    }
    buf = malloc((size_t)size + 1);
    if (buf == NULL) {
        fclose(f);
        return;
    }
    if (fread(buf, 1, (size_t)size, f) == (size_t)size) {
        buf[size] = '\0';
        doc = yyjson_read(buf, (size_t)size, 0);
        if (doc != NULL) {
            root = yyjson_doc_get_root(doc);
            track = yyjson_obj_get(root, "track");
            if (track != NULL && yyjson_is_obj(track)) {
                Track t;
                parse_track(track, &t);
                if (t.video_id[0] != '\0') {
                    int64_t pos = get_i64(root, "position_ms", 0);
                    if (pos < 0) {
                        pos = 0;
                    }
                    if (t.duration_ms > 0 && pos > t.duration_ms) {
                        pos = t.duration_ms;
                    }
                    m->current = t;
                    m->has_current = true;
                    m->position_ms = pos;
                    m->restore_ms = pos;
                    m->duration_ms = t.duration_ms;
                    m->restore_pending = true;
                    m->status = LM_ST_PAUSED;
                }
            }
            if (yyjson_obj_get(root, "volume") != NULL) {
                int64_t vol = get_i64(root, "volume", -1);
                if (vol >= 0 && vol <= 100) {
                    m->saved_volume = (int)vol;
                    m->volume = m->saved_volume;
                }
            }
            yyjson_doc_free(doc);
        }
    }
    free(buf);
    fclose(f);
}

void model_init(Model *m)
{
    memset(m, 0, sizeof(*m));
    ensure_dirs();
    m->favorite_count = load_tracks("favorites.json", m->favorites, LM_FAV_MAX);
    m->history_count = load_tracks("history.json", m->history,
                                   LM_HISTORY_MAX);
    load_playlists(m);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    m->feed_count = 0;
    m->volume = 80;
    m->dsp.speed = 1.0;
    m->dsp.gain_db = 0.0;
    m->discord_enabled = true;
    m->status = LM_ST_IDLE;
    load_session(m);
}

void model_free(Model *m)
{
    free(m->playlists);
    m->playlists = NULL;
    m->playlist_count = 0;
    m->playlist_cap = 0;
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
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || (unsigned char)c == 0xa0) {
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

static void feed_add_seed(Model *m, const char *raw, bool personal)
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
    lm_copy(m->feed_queue[m->feed_queue_count], LM_FEED_SEED_LEN, seed);
    m->feed_queue_personal[m->feed_queue_count] = personal;
    m->feed_queue_count++;
}

/* Queries built from what this listener plays and likes. Used first in
 * every feed round, and their results fill "Recommended For You". */
static int feed_taste_seeds(const Model *m, char out[][LM_FEED_SEED_LEN],
                            int max)
{
    int n = 0;
    int i;
    int j;
    char line[LM_FEED_SEED_LEN];

    for (i = 0; i < m->history_count && i < 8 && n < max; i++) {
        snprintf(line, sizeof(line), "%s %s", m->history[i].title,
                 m->history[i].artists);
        for (j = 0; j < n; j++) {
            if (strcmp(out[j], line) == 0) {
                break;
            }
        }
        if (j == n) {
            lm_copy(out[n++], LM_FEED_SEED_LEN, line);
        }
    }
    for (i = 0; i < m->favorite_count && i < 10 && n < max; i++) {
        if (m->favorites[i].artists[0] == '\0') {
            continue;
        }
        snprintf(line, sizeof(line), "%s songs", m->favorites[i].artists);
        for (j = 0; j < n; j++) {
            if (strcmp(out[j], line) == 0) {
                break;
            }
        }
        if (j == n) {
            lm_copy(out[n++], LM_FEED_SEED_LEN, line);
        }
    }
    for (i = 0; i < m->history_count && i < 8 && n < max; i++) {
        if (m->history[i].artists[0] == '\0') {
            continue;
        }
        snprintf(line, sizeof(line), "%s songs", m->history[i].artists);
        for (j = 0; j < n; j++) {
            if (strcmp(out[j], line) == 0) {
                break;
            }
        }
        if (j == n) {
            lm_copy(out[n++], LM_FEED_SEED_LEN, line);
        }
    }
    return n;
}

/* The feed comes only from what the listener plays and likes. Every seed
 * is a history or favorite track/artist, so no random genres or prompts
 * enter the feed. */
static void feed_refill(Model *m)
{
    char taste[24][LM_FEED_SEED_LEN];
    int taste_n;
    int i;
    int j;

    if (m->feed_queue_count > 0) {
        return;
    }
    taste_n = feed_taste_seeds(m, taste, 24);
    if (taste_n <= 0) {
        return;
    }
    for (i = taste_n - 1; i > 0; i--) {
        char tmp[LM_FEED_SEED_LEN];
        j = rand() % (i + 1);
        lm_copy(tmp, sizeof(tmp), taste[i]);
        lm_copy(taste[i], LM_FEED_SEED_LEN, taste[j]);
        lm_copy(taste[j], LM_FEED_SEED_LEN, tmp);
    }
    for (i = 0; i < taste_n; i++) {
        feed_add_seed(m, taste[i], true);
    }
    /* Every seed was used in this round: start a fresh round. */
    if (m->feed_queue_count == 0) {
        m->feed_seen_count = 0;
        for (i = 0; i < taste_n; i++) {
            feed_add_seed(m, taste[i], true);
        }
    }
}

/* Lowercase letters and digits only, stopping before a bracketed or " - "
 * version tag, so "Song (Slowed)" and "Song - Remix" share one key. */
static void feed_key(char *out, size_t size, const char *text)
{
    size_t o = 0;
    const char *p = text != NULL ? text : "";

    if (size == 0) {
        return;
    }
    while (*p != '\0' && o + 1 < size) {
        unsigned char c;

        if (*p == '(' || *p == '[') {
            break;
        }
        if (*p == ' ' && p[1] == '-' && p[2] == ' ') {
            break;
        }
        c = (unsigned char)*p++;
        if (c >= 'A' && c <= 'Z') {
            c = (unsigned char)(c - 'A' + 'a');
        }
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out[o++] = (char)c;
        } else if (o > 0 && out[o - 1] != ' ') {
            out[o++] = ' ';
        }
    }
    while (o > 0 && out[o - 1] == ' ') {
        o--;
    }
    out[o] = '\0';
}

static void feed_track_key(char *out, size_t size, const Track *t)
{
    feed_key(out, size, t->title);
}

/* True for long mixes, full albums and playlists. The feed should hold
 * songs, not one-hour compilations. */
static bool feed_is_mix(const Track *t)
{
    static const char *const bad[] = {
        "playlist",       "full album",   "greatest hits", "compilation",
        "nonstop",        "non stop",     "non-stop",      "megamix",
        "mega mix",       " 1 hour",      " 2 hours",      " 3 hours",
        " 4 hours",       " 5 hours",     "hours of",      "hour mix",
        "the best of",    "top 100",      "top hits",      "all songs",
        "jukebox",        "album mix",    "hits mix",      " 1hour",
        " 2hour",         " 3hour"
    };
    char low[512];
    size_t o = 0;
    const char *p;
    size_t i;

    if (t->duration_ms > 12 * 60 * 1000) {
        return true;
    }
    for (p = t->title; p != NULL && *p != '\0' && o + 1 < sizeof(low); p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 'A' && c <= 'Z') {
            c = (unsigned char)(c - 'A' + 'a');
        }
        low[o++] = (char)c;
    }
    low[o] = '\0';
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (strstr(low, bad[i]) != NULL) {
            return true;
        }
    }
    return false;
}

static void feed_lower(char *out, size_t size, const char *src)
{
    size_t o = 0;
    const char *p = src != NULL ? src : "";

    while (*p != '\0' && o + 1 < size) {
        unsigned char c = (unsigned char)*p++;
        if (c >= 'A' && c <= 'Z') {
            c = (unsigned char)(c - 'A' + 'a');
        }
        out[o++] = (char)c;
    }
    out[o] = '\0';
}

static bool feed_artist_match(const char *a, const char *b)
{
    if (a == NULL || b == NULL || a[0] == '\0' || b[0] == '\0') {
        return false;
    }
    if (strlen(a) >= 3 && strstr(b, a) != NULL) {
        return true;
    }
    if (strlen(b) >= 3 && strstr(a, b) != NULL) {
        return true;
    }
    return false;
}

/* True when the track is by an artist in the listener's history or
 * favorites. Songs by artists the listener never plays stay out of the
 * feed. */
static bool feed_artist_known(const Model *m, const Track *t)
{
    char cand[LM_ARTIST];
    char known[LM_ARTIST];
    int i;

    feed_lower(cand, sizeof(cand), t->artists);
    if (cand[0] == '\0') {
        return false;
    }
    for (i = 0; i < m->history_count; i++) {
        feed_lower(known, sizeof(known), m->history[i].artists);
        if (feed_artist_match(cand, known)) {
            return true;
        }
    }
    for (i = 0; i < m->favorite_count; i++) {
        feed_lower(known, sizeof(known), m->favorites[i].artists);
        if (feed_artist_match(cand, known)) {
            return true;
        }
    }
    return false;
}

/* True when the track is by an artist the listener liked. */
static bool feed_artist_favorite(const Model *m, const Track *t)
{
    char cand[LM_ARTIST];
    char known[LM_ARTIST];
    int i;

    feed_lower(cand, sizeof(cand), t->artists);
    if (cand[0] == '\0') {
        return false;
    }
    for (i = 0; i < m->favorite_count; i++) {
        feed_lower(known, sizeof(known), m->favorites[i].artists);
        if (feed_artist_match(cand, known)) {
            return true;
        }
    }
    return false;
}

/* True for clips that are not songs: reactions, talk and how-to videos. */
static bool feed_is_junk(const Track *t)
{
    static const char *const bad[] = {
        "reaction", "reacts to", "podcast", "interview", "tutorial",
        "unboxing", "behind the scenes", "making of", "how to",
        "explained", "speech", "lecture", "asmr"
    };
    char low[256];
    size_t i;

    if (t->duration_ms > 0 && t->duration_ms < 25 * 1000) {
        return true;
    }
    feed_lower(low, sizeof(low), t->title);
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (strstr(low, bad[i]) != NULL) {
            return true;
        }
    }
    return false;
}

static bool feed_track_known(const Model *m, const Track *t)
{
    char key[400];
    char other[400];
    int i;

    feed_track_key(key, sizeof(key), t);
    for (i = 0; i < m->feed_count; i++) {
        if (strcmp(m->feed[i].video_id, t->video_id) == 0) {
            return true;
        }
        if (key[0] == '\0') {
            continue;
        }
        feed_track_key(other, sizeof(other), &m->feed[i]);
        if (strcmp(other, key) == 0) {
            return true;
        }
    }
    for (i = 0; i < m->history_count; i++) {
        if (strcmp(m->history[i].video_id, t->video_id) == 0) {
            return true;
        }
        if (key[0] == '\0') {
            continue;
        }
        feed_track_key(other, sizeof(other), &m->history[i]);
        if (strcmp(other, key) == 0) {
            return true;
        }
    }
    return false;
}

static void feed_absorb(Model *m, yyjson_val *root, const char *query,
                        bool personal)
{
    yyjson_val *arr;
    yyjson_val *v;
    size_t i, n;
    int added = 0;
    int queries = 0;

    arr = yyjson_obj_get(root, "queries");
    if (arr != NULL && yyjson_is_arr(arr)) {
        yyjson_arr_foreach(arr, i, n, v)
        {
            if (yyjson_is_str(v)) {
                const char *q = yyjson_get_str(v);
                if (q != NULL && q[0] != '\0') {
                    feed_add_seed(m, q, personal);
                    queries++;
                }
            }
        }
    }
    arr = yyjson_obj_get(root, "tracks");
    if (arr != NULL && yyjson_is_arr(arr)) {
        char last_artist[LM_ARTIST] = "";
        int same_run = 0;
        int pass;

        /* Two passes: songs by liked artists come first, then the rest of
         * the known artists. This makes the top of the feed match taste
         * more closely while keeping the full list. */
        for (pass = 0; pass < 2; pass++) {
            yyjson_arr_foreach(arr, i, n, v)
            {
                Track t;
                char artist[LM_ARTIST];
                bool fav;

                if (m->feed_count >= LM_FEED_MAX) {
                    break;
                }
                parse_track(v, &t);
                if (t.video_id[0] == '\0' || feed_is_mix(&t) ||
                    feed_is_junk(&t) || !feed_artist_known(m, &t) ||
                    feed_track_known(m, &t)) {
                    continue;
                }
                fav = feed_artist_favorite(m, &t);
                if ((pass == 0) != fav) {
                    continue;
                }
                /* Keep the list varied: no artist runs more than twice in
                 * a row when the search has other results to offer. */
                feed_lower(artist, sizeof(artist), t.artists);
                if (strcmp(artist, last_artist) == 0 && same_run >= 2) {
                    continue;
                }
                if (strcmp(artist, last_artist) == 0) {
                    same_run++;
                } else {
                    lm_copy(last_artist, sizeof(last_artist), artist);
                    same_run = 1;
                }
                m->feed_personal[m->feed_count] = personal;
                m->feed[m->feed_count++] = t;
                added++;
            }
        }
    }
    if (added == 0 && queries == 0) {
        m->feed_backoff = m->now + 1.0;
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
        if (m->now - m->feed_pending_at > 6.0) {
            m->feed_loading = false;
            m->feed_pending[0] = '\0';
            m->feed_backoff = m->now + 0.5;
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
    m->feed_pending_personal = m->feed_queue_personal[0];
    for (i = 1; i < m->feed_queue_count; i++) {
        lm_copy(m->feed_queue[i - 1], LM_FEED_SEED_LEN, m->feed_queue[i]);
        m->feed_queue_personal[i - 1] = m->feed_queue_personal[i];
    }
    m->feed_queue_count--;
    lm_copy(m->feed_pending, sizeof(m->feed_pending), seed);
    m->feed_pending_at = m->now;
    m->feed_loading = true;
    ipc_suggest(ipc, seed);
    /* The server answers one seed at a time. Start the next one right away
     * when the answer arrives, with a small gap so a failing search does not
     * spin at full speed. */
    m->feed_backoff = m->now + 0.12;
}

void model_refresh_feed(Model *m)
{
    /* Clear the list and start a new seed round, so the feed is built again
     * from the current taste and the button visibly changes it. */
    model_reset_feed(m);
}

void model_reset_feed(Model *m)
{
    m->feed_count = 0;
    m->feed_queue_count = 0;
    m->feed_seen_count = 0;
    m->feed_pending[0] = '\0';
    m->feed_loading = false;
    m->feed_pending_personal = false;
    m->feed_backoff = m->now;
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
            if (m->restore_waiting &&
                strcmp(m->current.video_id, t.video_id) == 0) {
                if (m->status == LM_ST_PLAYING ||
                    (m->status == LM_ST_PAUSED &&
                     (m->restore_ms <= 1500 || m->position_ms > 0 ||
                      m->now - m->restore_sent_at > 4.0))) {
                    m->restore_waiting = false;
                }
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
            feed_absorb(m, root, q, m->feed_pending_personal);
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
    } else if (strcmp(event, "discord") == 0) {
        m->discord_enabled = get_bool(root, "enabled", m->discord_enabled);
        m->discord_connected =
            get_bool(root, "connected", m->discord_connected);
        copy_json_str(m->discord_client_id, sizeof(m->discord_client_id),
                      root, "client_id");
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
        if (strstr(m->status_msg, "Download") != NULL ||
            strstr(m->status_msg, "download") != NULL) {
            lm_copy(m->notice, sizeof(m->notice), m->status_msg);
            m->notice_new = true;
        }
    } else if (strcmp(event, "error") == 0) {
        copy_json_str(m->error, sizeof(m->error), root, "message");
        m->status_time = m->now;
        if (strstr(m->error, "yt-dlp") != NULL ||
            strstr(m->error, "download") != NULL) {
            lm_copy(m->notice, sizeof(m->notice), m->error);
            m->notice_new = true;
        }
    }
    yyjson_doc_free(doc);
}

int model_drain(Model *m, Ipc *ipc)
{
    int guard = 0;
    char *line;

    while ((line = ipc_poll(ipc)) != NULL && guard++ < 64) {
        model_apply(m, line);
        free(line);
    }
    return guard;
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
    Track copy;

    if (track == NULL) {
        return;
    }
    /* track can point into m->history (sidebar, search history). Moving the
     * song to the front of history shifts that memory, so work on a copy. */
    copy = *track;
    m->restore_pending = false;
    m->restore_waiting = false;
    m->current = copy;
    m->has_current = true;
    m->status = LM_ST_LOADING;
    m->position_ms = 0;
    m->duration_ms = copy.duration_ms;
    m->error[0] = '\0';
    add_uniq(m->history, &m->history_count, LM_HISTORY_MAX, &copy, true);
    save_tracks("history.json", m->history, m->history_count);
    ipc_play(ipc, &copy);
}

void model_play_index(Model *m, Ipc *ipc, int index)
{
    m->restore_pending = false;
    m->restore_waiting = false;
    if (index >= 0 && index < m->queue_len) {
        m->current = m->queue[index];
        m->has_current = true;
        m->status = LM_ST_LOADING;
        m->position_ms = 0;
        m->duration_ms = m->current.duration_ms;
    }
    ipc_play_index(ipc, index);
}

void model_restore_session(Model *m, Ipc *ipc)
{
    if (!m->restore_pending || !m->has_current) {
        return;
    }
    m->restore_pending = false;
    if (m->saved_volume >= 0) {
        m->volume = m->saved_volume;
        ipc_volume(ipc, m->saved_volume);
    }
    m->position_ms = m->restore_ms;
    m->status = LM_ST_LOADING;
    m->restore_waiting = true;
    m->restore_sent_at = m->now;
    ipc_play_restore(ipc, &m->current, m->restore_ms);
}

void model_save_session(Model *m)
{
    char path[1024];
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    yyjson_mut_val *track;
    char *json;
    FILE *f;
    int64_t pos;

    if (m->restore_pending || m->restore_waiting || !m->has_current ||
        m->current.video_id[0] == '\0') {
        return;
    }
    pos = m->status == LM_ST_PLAYING ? model_position(m) : m->position_ms;
    if (pos < 0) {
        pos = 0;
    }
    if (m->duration_ms > 0 && pos > m->duration_ms) {
        pos = m->duration_ms;
    }
    doc = yyjson_mut_doc_new(NULL);
    if (doc == NULL) {
        return;
    }
    root = yyjson_mut_obj(doc);
    yyjson_mut_doc_set_root(doc, root);
    track = yyjson_mut_obj(doc);
    yyjson_mut_obj_add_str(doc, track, "video_id", m->current.video_id);
    yyjson_mut_obj_add_str(doc, track, "title", m->current.title);
    yyjson_mut_obj_add_str(doc, track, "artists", m->current.artists);
    yyjson_mut_obj_add_str(doc, track, "album", m->current.album);
    yyjson_mut_obj_add_str(doc, track, "thumbnail_url", m->current.thumb);
    yyjson_mut_obj_add_int(doc, track, "duration_ms", m->current.duration_ms);
    yyjson_mut_obj_add_val(doc, root, "track", track);
    yyjson_mut_obj_add_int(doc, root, "position_ms", pos);
    yyjson_mut_obj_add_int(doc, root, "volume", m->volume);
    yyjson_mut_obj_add_bool(doc, root, "was_playing",
                            m->status == LM_ST_PLAYING);
    yyjson_mut_obj_add_int(doc, root, "saved_at", (int64_t)time(NULL));
    json = yyjson_mut_write(doc, 0, NULL);
    if (json != NULL) {
        app_dir(path, sizeof(path), "playback.json");
        f = fopen(path, "wb");
        if (f != NULL) {
            fputs(json, f);
            fclose(f);
        }
        free(json);
    }
    yyjson_mut_doc_free(doc);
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
    /* Leave a small gap before the end: a seek to the exact end makes the
     * engine report end-of-file and start the next song. */
    if (ms < 0) {
        ms = 0;
    }
    if (m->duration_ms > 0 && ms > m->duration_ms - 250) {
        ms = m->duration_ms > 250 ? m->duration_ms - 250 : 0;
    }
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

void model_download(Model *m, Ipc *ipc, const Track *track)
{
    if (track == NULL || track->video_id[0] == '\0') {
        return;
    }
    ipc_download(ipc, track);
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

int model_create_playlist(Model *m, const char *name)
{
    int idx = model_create_playlist_empty(m);
    char auto_name[64];

    if (idx < 0) {
        return -1;
    }
    if (name == NULL || name[0] == '\0') {
        snprintf(auto_name, sizeof(auto_name), "My Playlist %d",
                 m->playlist_count);
        lm_copy(m->playlists[idx].name, sizeof(m->playlists[idx].name),
                auto_name);
    } else {
        lm_copy(m->playlists[idx].name, sizeof(m->playlists[idx].name), name);
    }
    m->playlists[idx].track_count = 0;
    save_playlists(m);
    return idx;
}

bool model_playlist_add(Model *m, int playlist, const Track *track)
{
    Playlist *p;
    int i;

    if (track == NULL || track->video_id[0] == '\0' || playlist < 0 ||
        playlist >= m->playlist_count) {
        return false;
    }
    p = &m->playlists[playlist];
    for (i = 0; i < p->track_count; i++) {
        if (strcmp(p->tracks[i].video_id, track->video_id) == 0) {
            return false;
        }
    }
    if (p->track_count >= LM_PLAYLIST_TRACKS) {
        return false;
    }
    p->tracks[p->track_count++] = *track;
    save_playlists(m);
    return true;
}

void model_playlist_remove(Model *m, int playlist, int track_index)
{
    Playlist *p;
    if (playlist < 0 || playlist >= m->playlist_count) {
        return;
    }
    p = &m->playlists[playlist];
    if (track_index < 0 || track_index >= p->track_count) {
        return;
    }
    memmove(p->tracks + track_index, p->tracks + track_index + 1,
            sizeof(Track) * (size_t)(p->track_count - track_index - 1));
    p->track_count--;
    save_playlists(m);
}

void model_playlist_delete(Model *m, int playlist)
{
    if (playlist < 0 || playlist >= m->playlist_count) {
        return;
    }
    memmove(m->playlists + playlist, m->playlists + playlist + 1,
            sizeof(Playlist) * (size_t)(m->playlist_count - playlist - 1));
    m->playlist_count--;
    save_playlists(m);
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
