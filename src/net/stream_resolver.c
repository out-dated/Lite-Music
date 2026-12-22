#include "litemusic/stream_resolver.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "litemusic/http.h"
#include "litemusic/innertube_config.h"
#include "litemusic/json.h"
#include "litemusic/os_paths.h"
#include "litemusic/ytdlp.h"
#include "litemusic/util.h"
#include "litemusic/win_compat.h"

#define LM_PLAYER_URL \
    "https://www.youtube.com/youtubei/v1/player?key=%s&prettyPrint=false"

#define LM_RESOLVER_CACHE_SLOTS 64
#define LM_SW_JS_DATA_URL "https://www.youtube.com/sw.js_data"

typedef struct cached_stream {
    char *video_id;
    char *url;
    int64_t expires_at;
} cached_stream;

typedef struct resolver_impl {
    lm_http *http;
    lm_innertube_config cfg;
    char *cookies_path;     /* optional cookies.txt for yt-dlp */
    pthread_mutex_t lock;   /* serialises resolves and guards the cache */
    cached_stream cache[LM_RESOLVER_CACHE_SLOTS];
    int next_slot;
    char cache_path[1024];  /* optional on-disk URL cache */
    char cache_dir[1024];
    char *visitor_data;     /* YouTube visitor id, needed by VISIONOS */
    /* Bounded memo of recent hard failures (bot-check, age wall, gone).
     * Retrying one of these per click only burns seconds, so the same
     * classification is returned for a short window instead. */
    struct {
        char video_id[64];
        char message[LM_ERR_BUF];
        time_t at;
    } fail_memo[64];
    int fail_memo_next;
} resolver_impl;

static lm_status resolver_resolve(void *impl, const lm_track *track,
                                  lm_stream *out, char err[LM_ERR_BUF]);
static lm_status resolver_refresh(void *impl, const lm_track *track,
                                  lm_stream *out, char err[LM_ERR_BUF]);
static lm_status resolver_refresh_fallback(void *impl, const lm_track *track,
                                           lm_stream *out,
                                           char err[LM_ERR_BUF]);
static void resolver_destroy(void *impl);

static const lm_stream_resolver_ops innertube_ops = {
    resolver_resolve, resolver_destroy, resolver_refresh,
    resolver_refresh_fallback};

void lm_stream_init(lm_stream *stream)
{
    if (stream == NULL) {
        return;
    }
    memset(stream, 0, sizeof(*stream));
}

void lm_stream_free(lm_stream *stream)
{
    if (stream == NULL) {
        return;
    }
    free(stream->url);
    free(stream->mime_type);
    memset(stream, 0, sizeof(*stream));
}

lm_status lm_stream_copy(lm_stream *dst, const lm_stream *src)
{
    lm_stream tmp;

    if (dst == NULL || src == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    lm_stream_init(&tmp);
    if (lm_str_replace(&tmp.url, src->url) != 0 ||
        lm_str_replace(&tmp.mime_type, src->mime_type) != 0) {
        lm_stream_free(&tmp);
        return LM_ERR_NOMEM;
    }
    tmp.expires_at_unix_ms = src->expires_at_unix_ms;
    tmp.itag = src->itag;
    tmp.bitrate = src->bitrate;
    tmp.from_cache = src->from_cache;
    lm_stream_free(dst);
    *dst = tmp;
    return LM_OK;
}

/* Prefer an audio/mp4 track over webm, then the highest bitrate. */
static int format_is_better(const char *mime, int bitrate, const char *best_mime,
                            int best_bitrate)
{
    int mp4 = mime != NULL && strncmp(mime, "audio/mp4", 9) == 0;
    int best_mp4 = best_mime != NULL && strncmp(best_mime, "audio/mp4", 9) == 0;

    if (best_mime == NULL) {
        return 1;
    }
    if (mp4 != best_mp4) {
        return mp4;
    }
    return bitrate > best_bitrate;
}

static lm_status check_api_error(yyjson_val *root, char err[LM_ERR_BUF])
{
    yyjson_val *error = lm_json_get(root, "error");
    int64_t code;
    const char *message;

    if (error == NULL || !yyjson_is_obj(error)) {
        return LM_OK;
    }
    code = lm_json_get_i64(error, "code", 0);
    message = lm_json_get_str(error, "message", NULL);
    lm_err_set(err, "player error %lld: %s", (long long)code,
               message != NULL ? message : "unknown error");
    return LM_ERR_HTTP;
}

/* Find a cached URL for video_id. The caller must hold impl->lock. */
static cached_stream *cache_find(resolver_impl *impl, const char *video_id)
{
    int i;

    for (i = 0; i < LM_RESOLVER_CACHE_SLOTS; i++) {
        cached_stream *entry = &impl->cache[i];
        int64_t now_ms;
        if (entry->video_id == NULL || strcmp(entry->video_id, video_id) != 0) {
            continue;
        }
        if (entry->expires_at == 0) {
            return NULL; /* no expiration info, treat as expired */
        }
        now_ms = (int64_t)time(NULL) * 1000;
        /* Consider expired if within 30 seconds of expiration */
        if (now_ms >= entry->expires_at - 30000) {
            return NULL;
        }
        return entry;
    }
    return NULL;
}

/* Remember resolved URLs on disk, so a replay starts at once even after
 * the app restarts. Expired entries are skipped on load. */
static void cache_persist(resolver_impl *impl)
{
    FILE *file;
    char tmp_path[1100];
    int i;
    int64_t now_ms = (int64_t)time(NULL) * 1000;

    if (impl->cache_path[0] == '\0') {
        return;
    }
    (void)snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", impl->cache_path);
    file = fopen(tmp_path, "w");
    if (file == NULL) {
        return;
    }
    for (i = 0; i < LM_RESOLVER_CACHE_SLOTS; i++) {
        cached_stream *entry = &impl->cache[i];
        if (entry->video_id == NULL || entry->url == NULL ||
            entry->expires_at <= now_ms) {
            continue;
        }
        (void)fprintf(file, "%s\t%lld\t%s\n", entry->video_id,
                      (long long)entry->expires_at, entry->url);
    }
    (void)fclose(file);
    (void)rename(tmp_path, impl->cache_path);
}

/* Store a resolved URL. The caller must hold impl->lock. */
static void cache_store(resolver_impl *impl, const char *video_id,
                        const lm_stream *stream)
{
    cached_stream *entry = cache_find(impl, video_id);

    if (entry == NULL) {
        entry = &impl->cache[impl->next_slot];
        impl->next_slot = (impl->next_slot + 1) % LM_RESOLVER_CACHE_SLOTS;
        free(entry->video_id);
        free(entry->url);
        entry->video_id = lm_str_dup(video_id);
        entry->url = NULL;
        entry->expires_at = 0;
    }
    free(entry->url);
    entry->url = lm_str_dup(stream->url);
    entry->expires_at = stream->expires_at_unix_ms;
    cache_persist(impl);
}

static void cache_path_init(resolver_impl *impl)
{
#ifdef _WIN32
    char dir[960];

    impl->cache_path[0] = '\0';
    lm_os_server_cache(dir, sizeof(dir));
    lm_os_mkdirs(dir);
    (void)snprintf(impl->cache_path, sizeof(impl->cache_path),
                   "%s/stream-urls.txt", dir);
    (void)snprintf(impl->cache_dir, sizeof(impl->cache_dir), "%s", dir);
    return;
#else
    const char *xdg = getenv("XDG_CACHE_HOME");
    const char *home = getenv("HOME");
    char dir[960];
    char parent[960];

    impl->cache_path[0] = '\0';
    if (xdg != NULL && xdg[0] != '\0') {
        (void)snprintf(parent, sizeof(parent), "%s", xdg);
        (void)snprintf(dir, sizeof(dir), "%s/litemusic", xdg);
    } else if (home != NULL && home[0] != '\0') {
        (void)snprintf(parent, sizeof(parent), "%s/.cache", home);
        (void)snprintf(dir, sizeof(dir), "%s/.cache/litemusic", home);
    } else {
        return;
    }
    if (mkdir(parent, 0700) != 0 && errno != EEXIST) {
        return;
    }
    if (mkdir(dir, 0700) != 0 && errno != EEXIST) {
        return;
    }
    (void)snprintf(impl->cache_path, sizeof(impl->cache_path),
                   "%s/stream-urls.txt", dir);
    (void)snprintf(impl->cache_dir, sizeof(impl->cache_dir), "%s", dir);
#endif
}

/* A downloaded song plays from disk at once, with no network and no expiry.
 * The daemon writes the video id to file map when a download finishes. */
static int local_download(const resolver_impl *impl, const char *video_id,
                          char *out, size_t out_len)
{
    char map_path[1100];
    char line[4096];
    FILE *file;

    if (impl->cache_dir[0] == '\0') {
        return 0;
    }
    (void)snprintf(map_path, sizeof(map_path), "%s/downloads.txt",
                   impl->cache_dir);
    file = fopen(map_path, "r");
    if (file == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char *tab = strchr(line, '\t');
        char *path;
        char *newline;

        if (tab == NULL) {
            continue;
        }
        *tab++ = '\0';
        path = tab;
        newline = strchr(path, '\n');
        if (newline != NULL) {
            *newline = '\0';
        }
        if (strcmp(line, video_id) == 0 && path[0] != '\0' &&
            access(path, R_OK) == 0) {
            (void)snprintf(out, out_len, "%s", path);
            (void)fclose(file);
            return 1;
        }
    }
    (void)fclose(file);
    return 0;
}

static void cache_load(resolver_impl *impl)
{
    FILE *file;
    char line[4096];
    int64_t now_ms = (int64_t)time(NULL) * 1000;

    if (impl->cache_path[0] == '\0') {
        return;
    }
    file = fopen(impl->cache_path, "r");
    if (file == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char *expires_text = strchr(line, '\t');
        char *url_text;
        char *newline;
        long long expires;
        lm_stream stream;

        if (expires_text == NULL) {
            continue;
        }
        *expires_text++ = '\0';
        url_text = strchr(expires_text, '\t');
        if (url_text == NULL) {
            continue;
        }
        *url_text++ = '\0';
        newline = strchr(url_text, '\n');
        if (newline != NULL) {
            *newline = '\0';
        }
        expires = atoll(expires_text);
        if (expires <= now_ms || line[0] == '\0' || url_text[0] == '\0') {
            continue;
        }
        lm_stream_init(&stream);
        stream.url = url_text;
        stream.expires_at_unix_ms = expires;
        cache_store(impl, line, &stream);
    }
    (void)fclose(file);
}

/* Drop the cached URL for one video. The caller must hold impl->lock. */
static void cache_drop(resolver_impl *impl, const char *video_id)
{
    int i;

    for (i = 0; i < LM_RESOLVER_CACHE_SLOTS; i++) {
        cached_stream *entry = &impl->cache[i];
        if (entry->video_id != NULL && strcmp(entry->video_id, video_id) == 0) {
            free(entry->video_id);
            free(entry->url);
            entry->video_id = NULL;
            entry->url = NULL;
            entry->expires_at = 0;
        }
    }
}

/* Parse player response JSON into a stream (used by both InnerTube and tests) */
lm_status lm_stream_parse_player(const char *json_text, size_t len,
                                 lm_stream *out, char err[LM_ERR_BUF])
{
    lm_json json;
    lm_status status;
    yyjson_val *root;
    yyjson_val *status_node;
    yyjson_val *streaming;
    yyjson_val *formats;
    yyjson_val *chosen = NULL;
    const char *chosen_mime = NULL;
    int chosen_bitrate = -1;
    int saw_cipher = 0;
    size_t i;
    size_t count;
    time_t now;
    int64_t expires_seconds;

    if (out == NULL) {
        lm_err_set(err, "stream: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    status = lm_json_parse(&json, json_text, len, 0, err);
    if (status != LM_OK) {
        return status;
    }
    root = lm_json_root_of(&json);
    status = check_api_error(root, err);
    if (status != LM_OK) {
        lm_json_free(&json);
        return status;
    }
    status_node = lm_json_get(root, "playabilityStatus.status");
    if (status_node != NULL && yyjson_is_str(status_node)) {
        const char *playability = yyjson_get_str(status_node);
        if (playability != NULL && strcmp(playability, "OK") != 0) {
            const char *reason = lm_json_get_str(root,
                                                 "playabilityStatus.reason",
                                                 NULL);
            lm_err_set(err, "stream unavailable (%s): %s", playability,
                       reason != NULL ? reason : "no reason given");
            lm_json_free(&json);
            return LM_ERR_UNSUPPORTED;
        }
    }
    streaming = lm_json_get(root, "streamingData");
    if (streaming == NULL || !yyjson_is_obj(streaming)) {
        lm_err_set(err, "player response has no streamingData");
        lm_json_free(&json);
        return LM_ERR_NOT_FOUND;
    }
    formats = lm_json_get(streaming, "adaptiveFormats");
    if (lm_json_arr_size(formats) == 0) {
        formats = lm_json_get(streaming, "formats");
    }
    count = lm_json_arr_size(formats);
    for (i = 0; i < count; i++) {
        yyjson_val *format = lm_json_arr_get(formats, i);
        const char *mime = lm_json_get_str(format, "mimeType", NULL);
        const char *url = lm_json_get_str(format, "url", NULL);
        int bitrate;

        if (mime == NULL || strncmp(mime, "audio/", 6) != 0) {
            continue;
        }
        bitrate = (int)lm_json_get_i64(format, "bitrate", 0);
        if (url == NULL || url[0] == '\0') {
            if (lm_json_get_str(format, "signatureCipher", NULL) != NULL) {
                saw_cipher = 1;
            }
            continue;
        }
        if (format_is_better(mime, bitrate, chosen_mime, chosen_bitrate)) {
            chosen = format;
            chosen_mime = mime;
            chosen_bitrate = bitrate;
        }
    }
    if (chosen == NULL) {
        lm_err_set(err, saw_cipher
                        ? "only signatureCipher audio formats; not supported yet"
                        : "no direct audio format in player response");
        lm_json_free(&json);
        return LM_ERR_UNSUPPORTED;
    }

    {
        lm_stream tmp;
        char *url;

        lm_stream_init(&tmp);
        url = lm_json_dup_str(chosen, "url", err);
        if (url == NULL) {
            lm_stream_free(&tmp);
            lm_json_free(&json);
            return LM_ERR_NOMEM;
        }
        tmp.url = url;
        tmp.mime_type = lm_json_dup_str(chosen, "mimeType", err);
        tmp.itag = (int)lm_json_get_i64(chosen, "itag", 0);
        tmp.bitrate = (int)lm_json_get_i64(chosen, "bitrate", 0);
        now = time(NULL);
        expires_seconds = lm_json_get_i64(streaming, "expiresInSeconds", 0);
        if (expires_seconds > 0) {
            tmp.expires_at_unix_ms =
                (int64_t)now * 1000 + expires_seconds * 1000;
        }
        lm_stream_free(out);
        *out = tmp;
    }
    lm_json_free(&json);
    return LM_OK;
}

/* Fetch the visitor id from YouTube's service-worker data. VISIONOS needs
 * it: without one, the player answers UNPLAYABLE "confirm you're not a bot".
 * One small GET per resolver; the value then lives for the session. */
static char *fetch_visitor_data(resolver_impl *impl)
{
    lm_http_response response;
    char ua_header[1024];
    char request_err[LM_ERR_BUF] = "";
    const char *headers[3];
    char *found = NULL;
    char *start;
    char *end;
    size_t len;

    (void)snprintf(ua_header, sizeof(ua_header), "User-Agent: %s",
                   impl->cfg.user_agent);
    headers[0] = "Accept: */*";
    headers[1] = ua_header;
    headers[2] = NULL;
    lm_http_response_init(&response);
    if (lm_http_get(impl->http, LM_SW_JS_DATA_URL, headers, &response,
                    request_err) != LM_OK ||
        response.body == NULL) {
        lm_http_response_free(&response);
        return NULL;
    }
    start = strstr(response.body, "\"Cgt");
    if (start == NULL) {
        start = strstr(response.body, "\"Cgs");
    }
    if (start != NULL) {
        start++;
        end = strchr(start, '"');
        if (end != NULL && end > start) {
            len = (size_t)(end - start);
            if (len < 1024) {
                found = malloc(len + 1);
                if (found != NULL) {
                    memcpy(found, start, len);
                    found[len] = '\0';
                }
            }
        }
    }
    lm_http_response_free(&response);
    return found;
}

/* Resolve through the InnerTube player API (VISIONOS client). */
static lm_status try_innertube_resolve(resolver_impl *impl, const lm_track *track,
                                       lm_stream *out, char err[LM_ERR_BUF])
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    yyjson_mut_val *context;
    yyjson_mut_val *client;
    char url[1024];
    char *body;
    size_t body_len = 0;
    lm_http_response response;
    lm_status status;

    (void)snprintf(url, sizeof(url), LM_PLAYER_URL, impl->cfg.api_key);
    doc = yyjson_mut_doc_new(NULL);
    if (doc == NULL) {
        lm_err_set(err, "resolve: out of memory");
        return LM_ERR_NOMEM;
    }
    root = yyjson_mut_obj(doc);
    yyjson_mut_doc_set_root(doc, root);
    context = yyjson_mut_obj_add_obj(doc, root, "context");
    client = yyjson_mut_obj_add_obj(doc, context, "client");
    (void)yyjson_mut_obj_add_str(doc, client, "clientName",
                                 impl->cfg.client_name);
    (void)yyjson_mut_obj_add_str(doc, client, "clientVersion",
                                 impl->cfg.client_version);
    (void)yyjson_mut_obj_add_str(doc, client, "hl", impl->cfg.hl);
    (void)yyjson_mut_obj_add_str(doc, client, "gl", impl->cfg.gl);
    if (impl->cfg.android_sdk_version > 0) {
        (void)yyjson_mut_obj_add_int(doc, client, "androidSdkVersion",
                                     impl->cfg.android_sdk_version);
    }
    if (impl->cfg.os_name != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client, "osName",
                                     impl->cfg.os_name);
    }
    if (impl->cfg.os_version != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client, "osVersion",
                                     impl->cfg.os_version);
    }
    if (impl->visitor_data == NULL) {
        impl->visitor_data = fetch_visitor_data(impl);
    }
    if (impl->visitor_data != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client, "visitorData",
                                     impl->visitor_data);
    }
    if (impl->cfg.device_make != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client, "deviceMake",
                                     impl->cfg.device_make);
    }
    if (impl->cfg.device_model != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client, "deviceModel",
                                     impl->cfg.device_model);
    }
    (void)yyjson_mut_obj_add_str(doc, root, "videoId", track->video_id);
    (void)yyjson_mut_obj_add_bool(doc, root, "contentCheckOk", true);
    (void)yyjson_mut_obj_add_bool(doc, root, "racyCheckOk", true);
    body = yyjson_mut_write(doc, 0, &body_len);
    yyjson_mut_doc_free(doc);
    if (body == NULL) {
        lm_err_set(err, "resolve: cannot serialise player request");
        return LM_ERR_NOMEM;
    }

    {
        char ua_header[1024];
        char visitor_header[1200];
        const char *headers[8];
        size_t n = 0;
        int written = snprintf(ua_header, sizeof(ua_header), "User-Agent: %s",
                               impl->cfg.user_agent);
        if (written < 0 || (size_t)written >= sizeof(ua_header)) {
            free(body);
            lm_err_set(err, "resolve: User-Agent is too long");
            return LM_ERR_INVALID_ARG;
        }
        headers[n++] = "Content-Type: application/json";
        headers[n++] = "Accept: application/json";
        headers[n++] = ua_header;
        headers[n++] = "Origin: https://www.youtube.com";
        headers[n++] = "Referer: https://www.youtube.com/";
        if (impl->visitor_data != NULL) {
            written = snprintf(visitor_header, sizeof(visitor_header),
                               "X-Goog-Visitor-Id: %s", impl->visitor_data);
            if (written > 0 && (size_t)written < sizeof(visitor_header)) {
                headers[n++] = visitor_header;
            }
        }
        headers[n] = NULL;

        lm_http_response_init(&response);
        status = lm_http_post_json(impl->http, url, body, body_len, headers,
                                   &response, err);
    }
    free(body);
    if (status != LM_OK) {
        if (status == LM_ERR_HTTP && response.body != NULL) {
            lm_json api_json;
            char api_err[LM_ERR_BUF];
            api_err[0] = '\0';
            if (lm_json_parse(&api_json, response.body, response.len, 0,
                              api_err) == LM_OK) {
                (void)check_api_error(lm_json_root_of(&api_json), err);
                lm_json_free(&api_json);
            }
        }
        lm_http_response_free(&response);
        return status;
    }
    /* Keep one parsing path for the network and for the tests. */
    status = lm_stream_parse_player(response.body, response.len, out, err);
    lm_http_response_free(&response);
    return status;
}

/* Extract URL using yt-dlp as fallback */
static lm_status try_ytdlp_resolve(resolver_impl *impl, const lm_track *track,
                                   lm_stream *out, char err[LM_ERR_BUF])
{
    char *url = NULL;
    lm_status status = lm_ytdlp_extract_url(track->video_id, impl->cookies_path, &url, err);
    if (status != LM_OK) {
        return status;
    }

    lm_stream tmp;
    lm_stream_init(&tmp);
    tmp.url = url;
    tmp.mime_type = lm_str_dup("audio/mp4");
    tmp.itag = 0;
    tmp.bitrate = 0;
    /* The URL carries its own unix expiry in "expire=". Use that, so a
     * resolved song replays instantly for the whole day instead of being
     * thrown away after a guessed hour. */
    {
        const char *expire = strstr(url, "expire=");
        int64_t expires = 0;
        if (expire != NULL) {
            expires = strtoll(expire + 7, NULL, 10);
        }
        if (expires > 0) {
            tmp.expires_at_unix_ms = expires * 1000;
        } else {
            tmp.expires_at_unix_ms =
                (int64_t)time(NULL) * 1000 + 5LL * 3600 * 1000;
        }
    }

    lm_stream_free(out);
    *out = tmp;
    return LM_OK;
}

/* Resolve with impl->lock held. ytdlp_only skips InnerTube. */
static lm_status resolve_locked(resolver_impl *impl, const lm_track *track,
                                lm_stream *out, char err[LM_ERR_BUF],
                                int ytdlp_only)
{
    cached_stream *cached = cache_find(impl, track->video_id);
    char local_path[2048];
    lm_status status;
    char innertube_err[LM_ERR_BUF];

    /* A track from the user's music folder carries "file:" and plays from
     * disk at once. No network, no yt-dlp. */
    if (strncmp(track->video_id, "file:", 5) == 0) {
        lm_stream tmp;
        lm_stream_init(&tmp);
        tmp.url = lm_str_dup(track->video_id + 5);
        tmp.mime_type = lm_str_dup("audio/mpeg");
        tmp.expires_at_unix_ms =
            (int64_t)time(NULL) * 1000 + 100LL * 365 * 24 * 3600 * 1000;
        if (tmp.url == NULL) {
            lm_stream_free(&tmp);
            lm_err_set(err, "resolve: out of memory copying the file path");
            return LM_ERR_NOMEM;
        }
        lm_stream_free(out);
        *out = tmp;
        return LM_OK;
    }

    if (local_download(impl, track->video_id, local_path, sizeof(local_path))) {
        lm_stream tmp;
        lm_stream_init(&tmp);
        tmp.url = lm_str_dup(local_path);
        tmp.mime_type = lm_str_dup("audio/mpeg");
        tmp.expires_at_unix_ms = (int64_t)time(NULL) * 1000 + 100LL * 365 * 24 * 3600 * 1000;
        if (tmp.url == NULL) {
            lm_stream_free(&tmp);
            lm_err_set(err, "resolve: out of memory copying the local file path");
            return LM_ERR_NOMEM;
        }
        lm_stream_free(out);
        *out = tmp;
        return LM_OK;
    }

    if (cached != NULL) {
        lm_stream tmp;
        lm_stream_init(&tmp);
        tmp.url = lm_str_dup(cached->url);
        tmp.mime_type = lm_str_dup("audio/mp4");
        tmp.itag = 0;
        tmp.bitrate = 0;
        tmp.expires_at_unix_ms = cached->expires_at;
        tmp.from_cache = 1;
        if (tmp.url == NULL) {
            lm_stream_free(&tmp);
            lm_err_set(err, "resolve: out of memory copying the cached URL");
            return LM_ERR_NOMEM;
        }
        lm_stream_free(out);
        *out = tmp;
        return LM_OK;
    }

    /* A recent hard failure (bot-check, age wall) is returned as-is for a
     * short window instead of re-running yt-dlp on every click. */
    {
        int i;
        time_t now = time(NULL);
        for (i = 0; i < 64; i++) {
            if (impl->fail_memo[i].at != 0 &&
                strcmp(impl->fail_memo[i].video_id, track->video_id) == 0 &&
                now - impl->fail_memo[i].at < 90) {
                lm_err_set(err, "%s", impl->fail_memo[i].message);
                return LM_ERR_HTTP;
            }
        }
    }

    /* VISIONOS answers in well under a second with a direct audio URL. Try
     * it first, then fall back to yt-dlp for videos it will not open. */
    if (!ytdlp_only) {
        status = try_innertube_resolve(impl, track, out, err);
        if (status == LM_OK) {
            cache_store(impl, track->video_id, out);
            return LM_OK;
        }
    } else {
        status = LM_ERR_HTTP;
        err[0] = '\0';
    }
    (void)snprintf(innertube_err, sizeof(innertube_err), "%s", err);

    status = try_ytdlp_resolve(impl, track, out, err);
    if (status == LM_OK) {
        cache_store(impl, track->video_id, out);
        return LM_OK;
    }

    /* Remember hard failures so the next click fails fast and clear. */
    {
        lm_ytdlp_error_kind kind = lm_ytdlp_error_kind_of(err);
        if (kind == LM_YTDLP_ERR_LOGIN || kind == LM_YTDLP_ERR_AGE ||
            kind == LM_YTDLP_ERR_MISSING) {
            struct fail_entry {
                char video_id[64];
                char message[LM_ERR_BUF];
                time_t at;
            };
            (void)sizeof(struct fail_entry);
            {
                int slot = impl->fail_memo_next;
                int i;
                for (i = 0; i < 64; i++) {
                    if (impl->fail_memo[i].at != 0 &&
                        strcmp(impl->fail_memo[i].video_id,
                               track->video_id) == 0) {
                        slot = i;
                        break;
                    }
                }
                (void)snprintf(impl->fail_memo[slot].video_id,
                               sizeof(impl->fail_memo[slot].video_id), "%s",
                               track->video_id);
                (void)snprintf(impl->fail_memo[slot].message,
                               sizeof(impl->fail_memo[slot].message), "%s",
                               err);
                impl->fail_memo[slot].at = time(NULL);
                if (slot == impl->fail_memo_next) {
                    impl->fail_memo_next = (slot + 1) % 64;
                }
            }
        }
    }

    /* Both failed. Keep the yt-dlp error when it said something; otherwise
     * report why InnerTube refused. */
    if (err[0] == '\0' && innertube_err[0] != '\0') {
        (void)snprintf(err, LM_ERR_BUF, "%s", innertube_err);
    }
    return status;
}

static lm_status resolver_resolve(void *impl_ptr, const lm_track *track,
                                  lm_stream *out, char err[LM_ERR_BUF])
{
    resolver_impl *impl = impl_ptr;
    lm_status status;

    if (impl == NULL || track == NULL || out == NULL ||
        track->video_id == NULL || track->video_id[0] == '\0') {
        lm_err_set(err, "resolve: track or video id is missing");
        return LM_ERR_INVALID_ARG;
    }

    (void)pthread_mutex_lock(&impl->lock);
    status = resolve_locked(impl, track, out, err, 0);
    (void)pthread_mutex_unlock(&impl->lock);
    return status;
}

/* Drop the cached URL and resolve fresh. The caller does not hold the lock. */
static lm_status resolver_refresh(void *impl_ptr, const lm_track *track,
                                  lm_stream *out, char err[LM_ERR_BUF])
{
    resolver_impl *impl = impl_ptr;
    lm_status status;

    if (impl == NULL || track == NULL || out == NULL) {
        lm_err_set(err, "refresh: track or out is missing");
        return LM_ERR_INVALID_ARG;
    }
    (void)pthread_mutex_lock(&impl->lock);
    if (track->video_id != NULL) {
        cache_drop(impl, track->video_id);
    }
    /* Do not let the failure memo block the retry. */
    {
        int i;
        for (i = 0; i < 64; i++) {
            if (track->video_id != NULL &&
                strcmp(impl->fail_memo[i].video_id, track->video_id) == 0) {
                impl->fail_memo[i].at = 0;
            }
        }
    }
    status = resolve_locked(impl, track, out, err, 0);
    (void)pthread_mutex_unlock(&impl->lock);
    return status;
}

/* Drop the cached URL and resolve with yt-dlp only. The caller does not
 * hold the lock. */
static lm_status resolver_refresh_fallback(void *impl_ptr,
                                           const lm_track *track,
                                           lm_stream *out,
                                           char err[LM_ERR_BUF])
{
    resolver_impl *impl = impl_ptr;
    lm_status status;

    if (impl == NULL || track == NULL || out == NULL) {
        lm_err_set(err, "refresh: track or out is missing");
        return LM_ERR_INVALID_ARG;
    }
    (void)pthread_mutex_lock(&impl->lock);
    if (track->video_id != NULL) {
        cache_drop(impl, track->video_id);
    }
    {
        int i;
        for (i = 0; i < 64; i++) {
            if (track->video_id != NULL &&
                strcmp(impl->fail_memo[i].video_id, track->video_id) == 0) {
                impl->fail_memo[i].at = 0;
            }
        }
    }
    status = resolve_locked(impl, track, out, err, 1);
    (void)pthread_mutex_unlock(&impl->lock);
    return status;
}

typedef struct prefetch_job {
    lm_stream_resolver *resolver;
    char video_id[64];
} prefetch_job;

static void *prefetch_main(void *arg)
{
    prefetch_job *job = arg;
    lm_track track;
    lm_stream stream;
    char err[LM_ERR_BUF] = "";

    lm_track_init(&track);
    lm_stream_init(&stream);
    if (lm_track_set_video_id(&track, job->video_id) == 0) {
        (void)lm_stream_resolver_resolve(job->resolver, &track, &stream, err);
    }
    lm_stream_free(&stream);
    lm_track_free(&track);
    free(job);
    return NULL;
}

lm_status lm_stream_resolver_prefetch(lm_stream_resolver *resolver,
                                      const lm_track *track)
{
    prefetch_job *job;
    pthread_t thread;

    if (resolver == NULL || track == NULL || track->video_id == NULL ||
        track->video_id[0] == '\0') {
        return LM_ERR_INVALID_ARG;
    }
    if (lm_stream_resolver_is_cached(resolver, track->video_id)) {
        return LM_OK;
    }
    job = calloc(1, sizeof(*job));
    if (job == NULL) {
        return LM_ERR_NOMEM;
    }
    job->resolver = resolver;
    (void)snprintf(job->video_id, sizeof(job->video_id), "%s", track->video_id);
    if (pthread_create(&thread, NULL, prefetch_main, job) != 0) {
        free(job);
        return LM_ERR_NOMEM;
    }
    (void)pthread_detach(thread);
    return LM_OK;
}

lm_status lm_stream_resolver_seed(lm_stream_resolver *resolver,
                                  const char *video_id, const char *url,
                                  int64_t expires_at_unix_ms)
{
    resolver_impl *impl;
    lm_stream stream;

    if (resolver == NULL || video_id == NULL || url == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    impl = resolver->impl;
    lm_stream_init(&stream);
    stream.url = (char *)url;
    stream.expires_at_unix_ms = expires_at_unix_ms;
    (void)pthread_mutex_lock(&impl->lock);
    cache_store(impl, video_id, &stream);
    (void)pthread_mutex_unlock(&impl->lock);
    return LM_OK;
}

int lm_stream_resolver_is_cached(lm_stream_resolver *resolver,
                                 const char *video_id)
{
    resolver_impl *impl;
    int cached;

    if (resolver == NULL || video_id == NULL) {
        return 0;
    }
    impl = resolver->impl;
    (void)pthread_mutex_lock(&impl->lock);
    cached = cache_find(impl, video_id) != NULL;
    (void)pthread_mutex_unlock(&impl->lock);
    return cached;
}

static void resolver_destroy(void *impl_ptr)
{
    resolver_impl *resolver = impl_ptr;
    int i;

    if (resolver == NULL) {
        return;
    }
    (void)pthread_mutex_lock(&resolver->lock);
    lm_http_close(resolver->http);
    lm_innertube_config_free(&resolver->cfg);
    free(resolver->cookies_path);
    free(resolver->visitor_data);
    for (i = 0; i < LM_RESOLVER_CACHE_SLOTS; i++) {
        free(resolver->cache[i].video_id);
        free(resolver->cache[i].url);
    }
    (void)pthread_mutex_unlock(&resolver->lock);
    pthread_mutex_destroy(&resolver->lock);
    free(resolver);
}

lm_status lm_stream_resolver_innertube_open(lm_stream_resolver **out,
                                            const lm_innertube_config *cfg,
                                            char err[LM_ERR_BUF])
{
    lm_stream_resolver *resolver;
    resolver_impl *impl;
    lm_status status;

    if (out == NULL || cfg == NULL) {
        lm_err_set(err, "resolver: out or cfg is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    status = lm_innertube_config_validate(cfg, err);
    if (status != LM_OK) {
        return status;
    }
    resolver = calloc(1, sizeof(*resolver));
    impl = calloc(1, sizeof(*impl));
    if (resolver == NULL || impl == NULL) {
        free(resolver);
        free(impl);
        lm_err_set(err, "resolver: out of memory");
        return LM_ERR_NOMEM;
    }
    if (pthread_mutex_init(&impl->lock, NULL) != 0) {
        free(resolver);
        free(impl);
        lm_err_set(err, "resolver: cannot init the cache lock");
        return LM_ERR_NOMEM;
    }
    status = lm_innertube_config_copy(&impl->cfg, cfg);
    if (status == LM_OK) {
        status = lm_http_open(&impl->http, cfg->timeout_ms,
                              cfg->max_body_bytes, err);
    }
    if (status != LM_OK) {
        lm_http_close(impl->http);
        lm_innertube_config_free(&impl->cfg);
        pthread_mutex_destroy(&impl->lock);
        free(impl);
        free(resolver);
        return status;
    }
    cache_path_init(impl);
    cache_load(impl);

    resolver->ops = &innertube_ops;
    resolver->impl = impl;
    *out = resolver;
    return LM_OK;
}

/* Open the resolver with optional cookies for yt-dlp fallback */
lm_status lm_stream_resolver_open(lm_stream_resolver **out,
                                  const lm_innertube_config *cfg,
                                  const char *cookies_path,
                                  char err[LM_ERR_BUF])
{
    lm_status status = lm_stream_resolver_innertube_open(out, cfg, err);
    if (status == LM_OK && cookies_path != NULL) {
        resolver_impl *impl = (*out)->impl;
        if (lm_str_replace(&impl->cookies_path, cookies_path) != 0) {
            lm_stream_resolver_close(*out);
            *out = NULL;
            lm_err_set(err, "resolver: out of memory copying cookies path");
            return LM_ERR_NOMEM;
        }
    }
    return status;
}

/* Refresh the URL for the current video (called when stream expires) */
lm_status lm_stream_resolver_refresh(lm_stream_resolver *resolver,
                                     const lm_track *track,
                                     lm_stream *out, char err[LM_ERR_BUF])
{
    if (resolver == NULL || resolver->ops == NULL ||
        resolver->ops->resolve == NULL) {
        lm_err_set(err, "refresh: resolver is not initialised");
        return LM_ERR_INVALID_ARG;
    }
    if (resolver->ops->refresh != NULL) {
        return resolver->ops->refresh(resolver->impl, track, out, err);
    }
    return lm_stream_resolver_resolve(resolver, track, out, err);
}

/* Refresh the URL with yt-dlp only (see lm_stream_resolver_refresh). */
lm_status lm_stream_resolver_refresh_fallback(lm_stream_resolver *resolver,
                                              const lm_track *track,
                                              lm_stream *out,
                                              char err[LM_ERR_BUF])
{
    if (resolver == NULL || resolver->ops == NULL ||
        resolver->ops->resolve == NULL) {
        lm_err_set(err, "refresh: resolver is not initialised");
        return LM_ERR_INVALID_ARG;
    }
    if (resolver->ops->refresh_fallback != NULL) {
        return resolver->ops->refresh_fallback(resolver->impl, track, out,
                                               err);
    }
    if (resolver->ops->refresh != NULL) {
        return resolver->ops->refresh(resolver->impl, track, out, err);
    }
    return lm_stream_resolver_resolve(resolver, track, out, err);
}

void lm_stream_resolver_close(lm_stream_resolver *resolver)
{
    if (resolver == NULL) {
        return;
    }
    if (resolver->ops != NULL && resolver->ops->destroy != NULL) {
        resolver->ops->destroy(resolver->impl);
    }
    free(resolver);
}

lm_status lm_stream_resolver_resolve(lm_stream_resolver *resolver,
                                     const lm_track *track, lm_stream *out,
                                     char err[LM_ERR_BUF])
{
    if (resolver == NULL || resolver->ops == NULL ||
        resolver->ops->resolve == NULL) {
        lm_err_set(err, "resolve: resolver is not initialised");
        return LM_ERR_INVALID_ARG;
    }
    return resolver->ops->resolve(resolver->impl, track, out, err);
}