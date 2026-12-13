#include "litemusic/innertube.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/http.h"
#include "litemusic/json.h"
#include "litemusic/util.h"

#define LM_MAX_JSON_DEPTH 256
#define LM_MAX_TEXT_BYTES 4096

struct lm_innertube {
    lm_http *http;
    lm_innertube_config cfg;
    char *visitor_data;
};

typedef struct parse_ctx {
    lm_queue *tracks;
    char *continuation;
} parse_ctx;

/* ------------------------------------------------------------------------- */
/* Text helpers                                                              */
/* ------------------------------------------------------------------------- */

static char *join_runs(yyjson_val *runs)
{
    size_t count;
    size_t total = 0;
    size_t i;
    size_t used = 0;
    char *out;

    if (!yyjson_is_arr(runs)) {
        return NULL;
    }
    count = yyjson_arr_size(runs);
    for (i = 0; i < count; i++) {
        yyjson_val *run = yyjson_arr_get(runs, i);
        const char *text = lm_json_get_str(run, "text", NULL);
        if (text == NULL) {
            text = lm_json_get_str(run, "simpleText", NULL);
        }
        if (text != NULL) {
            total += strlen(text);
            if (total > LM_MAX_TEXT_BYTES) {
                break;
            }
        }
    }
    if (total == 0) {
        return NULL;
    }
    if (total > LM_MAX_TEXT_BYTES) {
        total = LM_MAX_TEXT_BYTES;
    }
    out = malloc(total + 1);
    if (out == NULL) {
        return NULL;
    }
    out[0] = '\0';
    for (i = 0; i < count && used < total; i++) {
        yyjson_val *run = yyjson_arr_get(runs, i);
        const char *text = lm_json_get_str(run, "text", NULL);
        size_t len;
        size_t room;

        if (text == NULL) {
            text = lm_json_get_str(run, "simpleText", NULL);
        }
        if (text == NULL) {
            continue;
        }
        len = strlen(text);
        room = total - used;
        if (len > room) {
            len = room;
        }
        memcpy(out + used, text, len);
        used += len;
        out[used] = '\0';
    }
    if (used == 0) {
        free(out);
        return NULL;
    }
    return out;
}

/* Turn a value into a string: plain string, {simpleText}, or {runs:[...]}. */
static char *text_of(yyjson_val *node)
{
    const char *text;

    if (node == NULL) {
        return NULL;
    }
    if (yyjson_is_str(node)) {
        text = yyjson_get_str(node);
        return (text != NULL && text[0] != '\0') ? lm_str_dup(text) : NULL;
    }
    if (yyjson_is_obj(node)) {
        text = lm_json_get_str(node, "simpleText", NULL);
        if (text != NULL && text[0] != '\0') {
            return lm_str_dup(text);
        }
        return join_runs(lm_json_get(node, "runs"));
    }
    return NULL;
}

static char *text_at(yyjson_val *root, const char *path)
{
    return text_of(lm_json_get(root, path));
}

static int64_t parse_clock_ms(const char *text)
{
    long long parts[3] = {0, 0, 0};
    int count = 0;
    const char *p = text;

    if (text == NULL) {
        return 0;
    }
    while (*p == ' ') {
        p++;
    }
    while (*p != '\0' && count < 3) {
        long long value = 0;
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            value = value * 10 + (*p - '0');
            p++;
            digits++;
            if (value > 1000000) {
                return 0;
            }
        }
        if (!digits) {
            return 0;
        }
        parts[count++] = value;
        if (*p == ':') {
            p++;
        } else {
            break;
        }
    }
    if (*p != '\0' || count == 0) {
        return 0;
    }
    if (count == 1) {
        return parts[0] * 1000; /* seconds only */
    }
    if (count == 2) {
        return (parts[0] * 60 + parts[1]) * 1000;
    }
    return ((parts[0] * 60 + parts[1]) * 60 + parts[2]) * 1000;
}

static int looks_like_count(const char *text)
{
    return strstr(text, "play") != NULL || strstr(text, "Play") != NULL ||
           strstr(text, "view") != NULL || strstr(text, "View") != NULL;
}

/* Split "Artist • Album • 3:34" style subtitles. The first part is the
 * artist, the clock is the duration, other plain parts may be the album. */
static void apply_subtitle(lm_track *track, char *subtitle)
{
    char *p = subtitle;

    if (subtitle == NULL) {
        return;
    }
    while (p != NULL) {
        char *sep = strstr(p, "\xe2\x80\xa2"); /* UTF-8 bullet */
        char *end;
        char *after;

        if (sep != NULL) {
            *sep = '\0';
            after = sep + 3; /* skip the three-byte bullet */
        } else {
            after = NULL;
        }
        while (*p == ' ') {
            p++;
        }
        end = p + strlen(p);
        while (end > p && end[-1] == ' ') {
            end--;
            *end = '\0';
        }
        if (*p != '\0') {
            if (track->artists == NULL) {
                (void)lm_track_set_artists(track, p);
            } else {
                int64_t ms = parse_clock_ms(p);
                if (ms > 0 && track->duration_ms == 0) {
                    track->duration_ms = ms;
                } else if (!looks_like_count(p) && track->album == NULL) {
                    (void)lm_track_set_album(track, p);
                }
            }
        }
        if (after == NULL) {
            break;
        }
        p = after;
        while (*p == ' ') {
            p++;
        }
    }
}

static char *best_thumbnail_url(yyjson_val *thumbs)
{
    size_t count;
    size_t i;
    char *fallback = NULL;
    char *best = NULL;
    int64_t best_width = -1;

    if (!yyjson_is_arr(thumbs)) {
        return NULL;
    }
    count = yyjson_arr_size(thumbs);
    for (i = 0; i < count; i++) {
        yyjson_val *item = yyjson_arr_get(thumbs, i);
        const char *url = lm_json_get_str(item, "url", NULL);
        int64_t width;
        char *copy;

        if (url == NULL || url[0] == '\0') {
            continue;
        }
        width = lm_json_get_i64(item, "width", 0);
        if (fallback != NULL) {
            free(fallback);
        }
        fallback = lm_str_dup(url);
        if (width > best_width) {
            copy = lm_str_dup(url);
            if (copy != NULL) {
                free(best);
                best = copy;
                best_width = width;
            }
        }
    }
    if (best != NULL) {
        free(fallback);
        return best;
    }
    return fallback;
}

static char *thumb_from_paths(yyjson_val *node, const char *const *paths,
                              size_t count)
{
    size_t i;

    for (i = 0; i < count; i++) {
        char *url = best_thumbnail_url(lm_json_get(node, paths[i]));
        if (url != NULL) {
            return url;
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------------- */
/* Row parsers                                                               */
/* ------------------------------------------------------------------------- */

static int build_responsive_row(yyjson_val *row, lm_track *out)
{
    static const char *const thumb_paths[] = {
        ("overlay.musicItemThumbnailOverlayRenderer.content."
         "musicThumbnailRenderer.thumbnail.thumbnails"),
        "thumbnail.musicThumbnailRenderer.thumbnail.thumbnails",
        "thumbnail.thumbnails",
        "thumbnails"
    };
    const char *id;
    char *title;
    char *subtitle;
    char *duration;
    char *thumb;

    id = lm_json_get_str(row, "playlistItemData.videoId", NULL);
    if (id == NULL || id[0] == '\0') {
        id = lm_json_get_str(row, "navigationEndpoint.watchEndpoint.videoId", NULL);
    }
    if (id == NULL || id[0] == '\0') {
        id = lm_json_get_str(row, "videoId", NULL);
    }
    if (id == NULL || id[0] == '\0') {
        return -1;
    }

    lm_track_init(out);
    if (lm_track_set_video_id(out, id) != 0) {
        lm_track_free(out);
        return -1;
    }
    title = text_at(row, "flexColumns[0].musicResponsiveListItemFlexColumnRenderer.text");
    subtitle = text_at(row, "flexColumns[1].musicResponsiveListItemFlexColumnRenderer.text");
    duration = text_at(row, "lengthText");
    thumb = thumb_from_paths(row, thumb_paths,
                             sizeof(thumb_paths) / sizeof(thumb_paths[0]));

    (void)lm_track_set_title(out, title);
    if (subtitle != NULL) {
        apply_subtitle(out, subtitle);
    }
    if (duration != NULL) {
        out->duration_ms = parse_clock_ms(duration);
    }
    if (thumb != NULL) {
        (void)lm_track_set_thumbnail_url(out, thumb);
    }
    free(title);
    free(subtitle);
    free(duration);
    free(thumb);
    return 0;
}

static int build_two_column_row(yyjson_val *row, lm_track *out)
{
    static const char *const thumb_paths[] = {
        "thumbnail.musicThumbnailRenderer.thumbnail.thumbnails",
        "thumbnail.thumbnails",
        "thumbnails"
    };
    const char *id;
    char *title;
    char *subtitle;
    char *thumb;

    id = lm_json_get_str(row, "navigationEndpoint.watchEndpoint.videoId", NULL);
    if (id == NULL || id[0] == '\0') {
        id = lm_json_get_str(row, "videoId", NULL);
    }
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    lm_track_init(out);
    if (lm_track_set_video_id(out, id) != 0) {
        lm_track_free(out);
        return -1;
    }
    title = text_at(row, "title");
    subtitle = text_at(row, "subtitle");
    thumb = thumb_from_paths(row, thumb_paths,
                             sizeof(thumb_paths) / sizeof(thumb_paths[0]));

    (void)lm_track_set_title(out, title);
    if (subtitle != NULL) {
        apply_subtitle(out, subtitle);
    }
    if (thumb != NULL) {
        (void)lm_track_set_thumbnail_url(out, thumb);
    }
    free(title);
    free(subtitle);
    free(thumb);
    return 0;
}

static int build_video_row(yyjson_val *row, lm_track *out)
{
    const char *id = lm_json_get_str(row, "videoId", NULL);
    char *title;
    char *artists;
    char *duration;
    char *thumb;

    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    lm_track_init(out);
    if (lm_track_set_video_id(out, id) != 0) {
        lm_track_free(out);
        return -1;
    }
    title = text_at(row, "title");
    artists = text_at(row, "longBylineText");
    if (artists == NULL) {
        artists = text_at(row, "ownerText");
    }
    duration = text_at(row, "lengthText");
    thumb = best_thumbnail_url(lm_json_get(row, "thumbnail.thumbnails"));

    (void)lm_track_set_title(out, title);
    if (artists != NULL) {
        apply_subtitle(out, artists);
    }
    if (duration != NULL) {
        out->duration_ms = parse_clock_ms(duration);
    }
    (void)lm_track_set_thumbnail_url(out, thumb);
    free(title);
    free(artists);
    free(duration);
    free(thumb);
    return 0;
}

static yyjson_val *find_key(yyjson_val *val, const char *key, int depth)
{
    yyjson_val *found;

    if (val == NULL || depth > LM_MAX_JSON_DEPTH) {
        return NULL;
    }
    if (yyjson_is_obj(val)) {
        yyjson_obj_iter iter = yyjson_obj_iter_with(val);
        yyjson_val *k;
        while ((k = yyjson_obj_iter_next(&iter)) != NULL) {
            yyjson_val *v = yyjson_obj_iter_get_val(k);
            if (strcmp(yyjson_get_str(k), key) == 0) {
                return v;
            }
            found = find_key(v, key, depth + 1);
            if (found != NULL) {
                return found;
            }
        }
    } else if (yyjson_is_arr(val)) {
        size_t i;
        size_t count = yyjson_arr_size(val);
        for (i = 0; i < count; i++) {
            found = find_key(yyjson_arr_get(val, i), key, depth + 1);
            if (found != NULL) {
                return found;
            }
        }
    }
    return NULL;
}

/* New Android browse layout: musicListItemData with plain strings. */
static int build_element_row(yyjson_val *item, lm_track *out)
{
    const char *id;
    const char *title;
    const char *subtitle;

    id = lm_json_get_str(item, "onTap.innertubeCommand.watchEndpoint.videoId", NULL);
    if (id == NULL || id[0] == '\0') {
        id = lm_json_get_str(item, "onTap.watchEndpoint.videoId", NULL);
    }
    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    title = lm_json_get_str(item, "title", NULL);
    subtitle = lm_json_get_str(item, "subtitle", NULL);
    if ((title == NULL || title[0] == '\0') && subtitle == NULL) {
        return -1;
    }
    lm_track_init(out);
    if (lm_track_set_video_id(out, id) != 0) {
        lm_track_free(out);
        return -1;
    }
    (void)lm_track_set_title(out, title);
    if (subtitle != NULL) {
        char *copy = lm_str_dup(subtitle);
        if (copy != NULL) {
            apply_subtitle(out, copy);
            free(copy);
        }
    }
    return 0;
}

static int build_panel_row(yyjson_val *row, lm_track *out)
{
    const char *id = lm_json_get_str(row, "videoId", NULL);
    char *title;
    char *artists;
    char *duration;
    char *thumb;

    if (id == NULL || id[0] == '\0') {
        return -1;
    }
    lm_track_init(out);
    if (lm_track_set_video_id(out, id) != 0) {
        lm_track_free(out);
        return -1;
    }
    title = text_at(row, "title");
    artists = text_at(row, "longBylineText");
    duration = text_at(row, "lengthText");
    thumb = best_thumbnail_url(lm_json_get(row, "thumbnail.thumbnails"));

    (void)lm_track_set_title(out, title);
    if (artists != NULL) {
        apply_subtitle(out, artists);
    }
    if (duration != NULL) {
        out->duration_ms = parse_clock_ms(duration);
    }
    (void)lm_track_set_thumbnail_url(out, thumb);
    free(title);
    free(artists);
    free(duration);
    free(thumb);
    return 0;
}

/* ------------------------------------------------------------------------- */
/* JSON walking and collection                                               */
/* ------------------------------------------------------------------------- */

static int queue_has_video(const lm_queue *queue, const char *video_id)
{
    size_t i;

    for (i = 0; i < queue->count; i++) {
        const char *existing = queue->items[i].video_id;

        if (existing != NULL && strcmp(existing, video_id) == 0) {
            return 1;
        }
    }
    return 0;
}

static void append_track(parse_ctx *ctx, lm_track *track)
{
    if (!lm_track_is_valid(track)) {
        lm_track_free(track);
        return;
    }
    if (queue_has_video(ctx->tracks, track->video_id)) {
        lm_track_free(track);
        return;
    }
    if (lm_queue_push_owned(ctx->tracks, track) != 0) {
        lm_track_free(track);
    }
}

typedef int (*row_fn)(yyjson_val *row, lm_track *out);

static void walk_rows(yyjson_val *val, const char *key, row_fn fn,
                      parse_ctx *ctx, int depth)
{
    if (val == NULL || depth > LM_MAX_JSON_DEPTH) {
        return;
    }
    if (yyjson_is_obj(val)) {
        yyjson_obj_iter iter = yyjson_obj_iter_with(val);
        yyjson_val *k;
        while ((k = yyjson_obj_iter_next(&iter)) != NULL) {
            yyjson_val *v = yyjson_obj_iter_get_val(k);
            if (strcmp(yyjson_get_str(k), key) == 0 && yyjson_is_obj(v)) {
                lm_track track;
                lm_track_init(&track);
                if (fn(v, &track) == 0) {
                    append_track(ctx, &track);
                } else {
                    lm_track_free(&track);
                }
            }
            walk_rows(v, key, fn, ctx, depth + 1);
        }
    } else if (yyjson_is_arr(val)) {
        size_t i;
        size_t count = yyjson_arr_size(val);
        for (i = 0; i < count; i++) {
            walk_rows(yyjson_arr_get(val, i), key, fn, ctx, depth + 1);
        }
    }
}

static void collect_continuation(yyjson_val *val, parse_ctx *ctx, int depth)
{
    yyjson_val *data;
    const char *token;

    if (val == NULL || depth > LM_MAX_JSON_DEPTH || ctx->continuation != NULL) {
        return;
    }
    if (yyjson_is_obj(val)) {
        yyjson_obj_iter iter = yyjson_obj_iter_with(val);
        yyjson_val *k;
        while ((k = yyjson_obj_iter_next(&iter)) != NULL) {
            yyjson_val *v = yyjson_obj_iter_get_val(k);
            if (strcmp(yyjson_get_str(k), "nextContinuationData") == 0) {
                data = v;
                token = lm_json_get_str(data, "continuation", NULL);
                if (token != NULL && token[0] != '\0') {
                    ctx->continuation = lm_str_dup(token);
                }
            }
            collect_continuation(v, ctx, depth + 1);
            if (ctx->continuation != NULL) {
                return;
            }
        }
    } else if (yyjson_is_arr(val)) {
        size_t i;
        size_t count = yyjson_arr_size(val);
        for (i = 0; i < count; i++) {
            collect_continuation(yyjson_arr_get(val, i), ctx, depth + 1);
            if (ctx->continuation != NULL) {
                return;
            }
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Shared validation                                                         */
/* ------------------------------------------------------------------------- */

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
    lm_err_set(err, "InnerTube error %lld: %s", (long long)code,
               message != NULL ? message : "unknown error");
    return LM_ERR_HTTP;
}

/* Continuation pages use continuationContents instead of contents. */
static lm_status require_search_contents(yyjson_val *root,
                                         char err[LM_ERR_BUF])
{
    yyjson_val *contents = lm_json_get(root, "contents");
    yyjson_val *continuation = lm_json_get(root, "continuationContents");

    if ((contents != NULL && yyjson_is_obj(contents)) ||
        (continuation != NULL && yyjson_is_obj(continuation))) {
        return LM_OK;
    }
    {
        char api[LM_ERR_BUF];
        api[0] = '\0';
        if (check_api_error(root, api) != LM_OK) {
            lm_err_set(err, "InnerTube error: %s", api);
        } else {
            lm_err_set(err, "response has no contents object");
        }
    }
    return LM_ERR_PARSE;
}

static lm_status require_contents(yyjson_val *root, char err[LM_ERR_BUF])
{
    yyjson_val *contents = lm_json_get(root, "contents");
    if (contents == NULL || !yyjson_is_obj(contents)) {
        char api[LM_ERR_BUF];
        api[0] = '\0';
        if (check_api_error(root, api) != LM_OK) {
            lm_err_set(err, "InnerTube error: %s", api);
        } else {
            lm_err_set(err, "response has no contents object");
        }
        return LM_ERR_PARSE;
    }
    return LM_OK;
}

/* ------------------------------------------------------------------------- */
/* Public parse functions                                                    */
/* ------------------------------------------------------------------------- */

lm_status lm_innertube_parse_search(const char *json_text, size_t len,
                                    lm_queue *out, char **continuation,
                                    char err[LM_ERR_BUF])
{
    lm_json json;
    parse_ctx ctx;
    lm_status status;

    if (out == NULL) {
        lm_err_set(err, "parse_search: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    status = lm_json_parse(&json, json_text, len, 0, err);
    if (status != LM_OK) {
        return status;
    }
    status = check_api_error(lm_json_root_of(&json), err);
    if (status == LM_OK) {
        status = require_search_contents(lm_json_root_of(&json), err);
    }
    if (status == LM_OK) {
        ctx.tracks = out;
        ctx.continuation = NULL;
        walk_rows(lm_json_root_of(&json), "musicTwoColumnItemRenderer",
                  build_two_column_row, &ctx, 0);
        walk_rows(lm_json_root_of(&json), "musicResponsiveListItemRenderer",
                  build_responsive_row, &ctx, 0);
        walk_rows(lm_json_root_of(&json), "videoRenderer", build_video_row,
                  &ctx, 0);
        collect_continuation(lm_json_root_of(&json), &ctx, 0);
        if (continuation != NULL) {
            *continuation = ctx.continuation;
            ctx.continuation = NULL;
        }
        free(ctx.continuation);
    }
    lm_json_free(&json);
    return status;
}

static char *header_text(yyjson_val *root, const char *const *paths,
                         size_t count)
{
    size_t i;

    for (i = 0; i < count; i++) {
        char *text = text_at(root, paths[i]);
        if (text != NULL) {
            return text;
        }
    }
    return NULL;
}

/* Replace only the header fields; tracks are appended to by the callers. */
static void clear_browse_header(lm_browse_info *info)
{
    free(info->title);
    free(info->subtitle);
    free(info->thumbnail_url);
    info->title = NULL;
    info->subtitle = NULL;
    info->thumbnail_url = NULL;
}

lm_status lm_innertube_parse_browse(const char *json_text, size_t len,
                                    lm_browse_info *out, char err[LM_ERR_BUF])
{
    static const char *const title_paths[] = {
        "header.musicDetailHeaderRenderer.title",
        "header.musicImmersiveHeaderRenderer.title",
        "header.musicElementHeaderRenderer.title",
        "header.musicResponsiveHeaderRenderer.title",
        "header.musicEditablePlaylistDetailHeaderRenderer.header.title"
    };
    static const char *const subtitle_paths[] = {
        "header.musicDetailHeaderRenderer.subtitle",
        "header.musicImmersiveHeaderRenderer.subtitle",
        "header.musicEditablePlaylistDetailHeaderRenderer.header.subtitle"
    };
    static const char *const thumb_paths[] = {
        "header.musicDetailHeaderRenderer.thumbnail.thumbnails",
        "header.musicImmersiveHeaderRenderer.thumbnail.thumbnails",
        "header.musicElementHeaderRenderer.thumbnail.thumbnails"
    };
    lm_json json;
    parse_ctx ctx;
    lm_status status;

    if (out == NULL) {
        lm_err_set(err, "parse_browse: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    status = lm_json_parse(&json, json_text, len, 0, err);
    if (status != LM_OK) {
        return status;
    }
    status = check_api_error(lm_json_root_of(&json), err);
    if (status == LM_OK) {
        status = require_contents(lm_json_root_of(&json), err);
    }
    if (status == LM_OK) {
        yyjson_val *root = lm_json_root_of(&json);
        ctx.tracks = &out->tracks;
        ctx.continuation = NULL;
        walk_rows(root, "musicResponsiveListItemRenderer",
                  build_responsive_row, &ctx, 0);
        walk_rows(root, "musicTwoColumnItemRenderer", build_two_column_row,
                  &ctx, 0);
        walk_rows(root, "musicListItemData", build_element_row, &ctx, 0);
        free(ctx.continuation);

        clear_browse_header(out);
        out->title = header_text(root, title_paths,
                                 sizeof(title_paths) / sizeof(title_paths[0]));
        out->subtitle = header_text(root, subtitle_paths,
                                    sizeof(subtitle_paths) /
                                        sizeof(subtitle_paths[0]));
        out->thumbnail_url =
            thumb_from_paths(root, thumb_paths,
                             sizeof(thumb_paths) / sizeof(thumb_paths[0]));
    }
    lm_json_free(&json);
    return status;
}

lm_status lm_innertube_parse_watch_queue(const char *json_text, size_t len,
                                         lm_queue *out, char err[LM_ERR_BUF])
{
    lm_json json;
    lm_status status;
    yyjson_val *root;
    yyjson_val *panel;
    yyjson_val *contents;
    size_t i;
    size_t count;

    if (out == NULL) {
        lm_err_set(err, "parse_watch_queue: out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    status = lm_json_parse(&json, json_text, len, 0, err);
    if (status != LM_OK) {
        return status;
    }
    root = lm_json_root_of(&json);
    status = check_api_error(root, err);
    if (status == LM_OK) {
        status = require_contents(root, err);
    }
    if (status != LM_OK) {
        lm_json_free(&json);
        return status;
    }
    panel = find_key(root, "playlistPanelRenderer", 0);
    if (panel == NULL || !yyjson_is_obj(panel)) {
        lm_err_set(err, "queue response has no playlistPanelRenderer");
        lm_json_free(&json);
        return LM_ERR_NOT_FOUND;
    }
    contents = lm_json_get(panel, "contents");
    count = lm_json_arr_size(contents);
    for (i = 0; i < count; i++) {
        yyjson_val *item = lm_json_arr_get(contents, i);
        yyjson_val *row = lm_json_get(item, "playlistPanelVideoRenderer");
        lm_track track;

        if (row == NULL) {
            /* Wrapper holds promoted counterparts; use only the primary. */
            row = lm_json_get(item,
                              "playlistPanelVideoWrapperRenderer."
                              "primaryRenderer.playlistPanelVideoRenderer");
        }
        if (row == NULL || !yyjson_is_obj(row)) {
            continue;
        }
        lm_track_init(&track);
        if (build_panel_row(row, &track) == 0) {
            if (!queue_has_video(out, track.video_id)) {
                if (lm_queue_push_owned(out, &track) != 0) {
                    lm_track_free(&track);
                }
            } else {
                lm_track_free(&track);
            }
        } else {
            lm_track_free(&track);
        }
    }
    lm_json_free(&json);
    return LM_OK;
}

/* ------------------------------------------------------------------------- */
/* Browse info helpers                                                       */
/* ------------------------------------------------------------------------- */

void lm_browse_info_init(lm_browse_info *info)
{
    if (info == NULL) {
        return;
    }
    memset(info, 0, sizeof(*info));
    lm_queue_init(&info->tracks);
}

void lm_browse_info_free(lm_browse_info *info)
{
    if (info == NULL) {
        return;
    }
    free(info->title);
    free(info->subtitle);
    free(info->thumbnail_url);
    lm_queue_free(&info->tracks);
    memset(info, 0, sizeof(*info));
}

lm_status lm_browse_info_copy(lm_browse_info *dst, const lm_browse_info *src)
{
    lm_browse_info tmp;
    size_t i;

    if (dst == NULL || src == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    lm_browse_info_init(&tmp);
    if (lm_str_replace(&tmp.title, src->title) != 0 ||
        lm_str_replace(&tmp.subtitle, src->subtitle) != 0 ||
        lm_str_replace(&tmp.thumbnail_url, src->thumbnail_url) != 0) {
        lm_browse_info_free(&tmp);
        return LM_ERR_NOMEM;
    }
    for (i = 0; i < src->tracks.count; i++) {
        if (lm_queue_push_copy(&tmp.tracks, &src->tracks.items[i]) != 0) {
            lm_browse_info_free(&tmp);
            return LM_ERR_NOMEM;
        }
    }
    lm_browse_info_free(dst);
    *dst = tmp;
    return LM_OK;
}

/* ------------------------------------------------------------------------- */
/* HTTP session and requests                                                 */
/* ------------------------------------------------------------------------- */

lm_status lm_innertube_open(lm_innertube **out, const lm_innertube_config *cfg,
                            char err[LM_ERR_BUF])
{
    lm_innertube *client;
    lm_status status;

    if (out == NULL || cfg == NULL) {
        lm_err_set(err, "innertube_open: out or cfg is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    status = lm_innertube_config_validate(cfg, err);
    if (status != LM_OK) {
        return status;
    }
    client = calloc(1, sizeof(*client));
    if (client == NULL) {
        lm_err_set(err, "innertube_open: out of memory");
        return LM_ERR_NOMEM;
    }
    status = lm_innertube_config_copy(&client->cfg, cfg);
    if (status == LM_OK) {
        status = lm_http_open(&client->http, cfg->timeout_ms,
                              cfg->max_body_bytes, err);
    }
    if (status != LM_OK) {
        lm_innertube_close(client);
        return status;
    }
    *out = client;
    return LM_OK;
}

void lm_innertube_close(lm_innertube *client)
{
    if (client == NULL) {
        return;
    }
    lm_http_close(client->http);
    lm_innertube_config_free(&client->cfg);
    free(client->visitor_data);
    free(client);
}

const char *lm_innertube_visitor_data(const lm_innertube *client)
{
    return client == NULL ? NULL : client->visitor_data;
}

static yyjson_mut_doc *build_body(const lm_innertube *client,
                                  yyjson_mut_val **out_root)
{
    yyjson_mut_doc *doc = yyjson_mut_doc_new(NULL);
    yyjson_mut_val *root;
    yyjson_mut_val *context;
    yyjson_mut_val *client_obj;

    if (doc == NULL) {
        return NULL;
    }
    root = yyjson_mut_obj(doc);
    if (root == NULL) {
        yyjson_mut_doc_free(doc);
        return NULL;
    }
    yyjson_mut_doc_set_root(doc, root);

    context = yyjson_mut_obj_add_obj(doc, root, "context");
    client_obj = yyjson_mut_obj_add_obj(doc, context, "client");
    if (context == NULL || client_obj == NULL) {
        yyjson_mut_doc_free(doc);
        return NULL;
    }
    (void)yyjson_mut_obj_add_str(doc, client_obj, "clientName",
                                 client->cfg.client_name);
    (void)yyjson_mut_obj_add_str(doc, client_obj, "clientVersion",
                                 client->cfg.client_version);
    (void)yyjson_mut_obj_add_str(doc, client_obj, "hl", client->cfg.hl);
    (void)yyjson_mut_obj_add_str(doc, client_obj, "gl", client->cfg.gl);
    if (client->cfg.android_sdk_version > 0) {
        (void)yyjson_mut_obj_add_int(doc, client_obj, "androidSdkVersion",
                                     client->cfg.android_sdk_version);
        (void)yyjson_mut_obj_add_str(doc, client_obj, "osName",
                                     client->cfg.os_name);
        (void)yyjson_mut_obj_add_str(doc, client_obj, "osVersion",
                                     client->cfg.os_version);
    }
    if (client->cfg.device_make != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client_obj, "deviceMake",
                                     client->cfg.device_make);
    }
    if (client->cfg.device_model != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client_obj, "deviceModel",
                                     client->cfg.device_model);
    }
    if (client->visitor_data != NULL) {
        (void)yyjson_mut_obj_add_str(doc, client_obj, "visitorData",
                                     client->visitor_data);
    }
    *out_root = root;
    return doc;
}

static lm_status post_endpoint(lm_innertube *client, const char *endpoint,
                               const char *body, size_t body_len,
                               char **out_body, size_t *out_len,
                               char err[LM_ERR_BUF])
{
    char url[1024];
    char ua_header[1024];
    char visitor_header[1024];
    const char *headers[8];
    size_t header_count = 0;
    int written;
    lm_http_response response;
    lm_status status;

    written = snprintf(url, sizeof(url), "%s/youtubei/v1/%s?key=%s&prettyPrint=false",
                       LM_INNERTUBE_BASE_URL, endpoint, client->cfg.api_key);
    if (written < 0 || (size_t)written >= sizeof(url)) {
        lm_err_set(err, "request url is too long");
        return LM_ERR_INVALID_ARG;
    }
    written = snprintf(ua_header, sizeof(ua_header), "User-Agent: %s",
                       client->cfg.user_agent);
    if (written < 0 || (size_t)written >= sizeof(ua_header)) {
        lm_err_set(err, "User-Agent is too long");
        return LM_ERR_INVALID_ARG;
    }
    headers[header_count++] = "Content-Type: application/json";
    headers[header_count++] = "Accept: application/json";
    headers[header_count++] = ua_header;
    headers[header_count++] = "Origin: https://music.youtube.com";
    headers[header_count++] = "Referer: https://music.youtube.com/";
    if (client->visitor_data != NULL) {
        written = snprintf(visitor_header, sizeof(visitor_header),
                           "X-Goog-Visitor-Id: %s", client->visitor_data);
        if (written > 0 && (size_t)written < sizeof(visitor_header)) {
            headers[header_count++] = visitor_header;
        }
    }
    headers[header_count] = NULL;

    lm_http_response_init(&response);
    status = lm_http_post_json(client->http, url, body, body_len, headers,
                               &response, err);
    if (status == LM_ERR_HTTP && response.body != NULL) {
        lm_json api_json;
        char api_err[LM_ERR_BUF];
        api_err[0] = '\0';
        if (lm_json_parse(&api_json, response.body, response.len, 0, api_err) ==
            LM_OK) {
            (void)check_api_error(lm_json_root_of(&api_json), err);
            lm_json_free(&api_json);
        }
    }
    if (status != LM_OK) {
        lm_http_response_free(&response);
        return status;
    }
    *out_body = response.body;
    *out_len = response.len;
    response.body = NULL;
    lm_http_response_free(&response);
    return LM_OK;
}

static void capture_visitor(lm_innertube *client, yyjson_val *root)
{
    const char *visitor = lm_json_get_str(root, "responseContext.visitorData", NULL);
    char *copy;

    if (visitor == NULL || visitor[0] == '\0') {
        return;
    }
    if (client->visitor_data != NULL &&
        strcmp(client->visitor_data, visitor) == 0) {
        return;
    }
    copy = lm_str_dup(visitor);
    if (copy != NULL) {
        free(client->visitor_data);
        client->visitor_data = copy;
    }
}

/* Send a prepared search document, then fill out and continuation. */
static lm_status search_with_doc(lm_innertube *client, yyjson_mut_doc *doc,
                                 const char *what, lm_queue *out,
                                 char **continuation, char err[LM_ERR_BUF])
{
    char *body = NULL;
    size_t body_len = 0;
    char *response_body = NULL;
    size_t response_len = 0;
    lm_json json;
    lm_status status;

    body = yyjson_mut_write(doc, 0, &body_len);
    yyjson_mut_doc_free(doc);
    if (body == NULL) {
        lm_err_set(err, "%s: cannot serialise request body", what);
        return LM_ERR_NOMEM;
    }
    status = post_endpoint(client, "search", body, body_len, &response_body,
                           &response_len, err);
    free(body);
    if (status != LM_OK) {
        return status;
    }
    status = lm_json_parse(&json, response_body, response_len, 0, err);
    free(response_body);
    if (status != LM_OK) {
        return status;
    }
    capture_visitor(client, lm_json_root_of(&json));
    status = check_api_error(lm_json_root_of(&json), err);
    if (status == LM_OK) {
        status = require_search_contents(lm_json_root_of(&json), err);
    }
    if (status == LM_OK) {
        parse_ctx ctx;
        ctx.tracks = out;
        ctx.continuation = NULL;
        walk_rows(lm_json_root_of(&json), "musicTwoColumnItemRenderer",
                  build_two_column_row, &ctx, 0);
        walk_rows(lm_json_root_of(&json), "musicResponsiveListItemRenderer",
                  build_responsive_row, &ctx, 0);
        walk_rows(lm_json_root_of(&json), "videoRenderer", build_video_row,
                  &ctx, 0);
        collect_continuation(lm_json_root_of(&json), &ctx, 0);
        if (continuation != NULL) {
            *continuation = ctx.continuation;
            ctx.continuation = NULL;
        }
        free(ctx.continuation);
    }
    lm_json_free(&json);
    return status;
}

lm_status lm_innertube_search(lm_innertube *client, const char *query,
                              const char *params, lm_queue *out,
                              char **continuation, char err[LM_ERR_BUF])
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;

    if (client == NULL || out == NULL || query == NULL || query[0] == '\0') {
        lm_err_set(err, "search: client, out or query is missing");
        return LM_ERR_INVALID_ARG;
    }
    if (continuation != NULL) {
        *continuation = NULL;
    }
    doc = build_body(client, &root);
    if (doc == NULL) {
        lm_err_set(err, "search: cannot build request body");
        return LM_ERR_NOMEM;
    }
    (void)yyjson_mut_obj_add_str(doc, root, "query", query);
    (void)yyjson_mut_obj_add_str(doc, root, "params",
                                 params != NULL ? params
                                                : LM_INNERTUBE_SEARCH_SONGS_PARAMS);
    return search_with_doc(client, doc, "search", out, continuation, err);
}

lm_status lm_innertube_search_continue(lm_innertube *client,
                                       const char *continuation,
                                       lm_queue *out,
                                       char **next_continuation,
                                       char err[LM_ERR_BUF])
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;

    if (client == NULL || out == NULL || continuation == NULL ||
        continuation[0] == '\0') {
        lm_err_set(err, "search_continue: client, out or token is missing");
        return LM_ERR_INVALID_ARG;
    }
    if (next_continuation != NULL) {
        *next_continuation = NULL;
    }
    doc = build_body(client, &root);
    if (doc == NULL) {
        lm_err_set(err, "search_continue: cannot build request body");
        return LM_ERR_NOMEM;
    }
    (void)yyjson_mut_obj_add_str(doc, root, "continuation", continuation);
    return search_with_doc(client, doc, "search_continue", out,
                           next_continuation, err);
}

lm_status lm_innertube_browse(lm_innertube *client, const char *browse_id,
                              lm_browse_info *out, char err[LM_ERR_BUF])
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    char *body = NULL;
    size_t body_len = 0;
    char *response_body = NULL;
    size_t response_len = 0;
    lm_json json;
    lm_status status;

    if (client == NULL || out == NULL || browse_id == NULL ||
        browse_id[0] == '\0') {
        lm_err_set(err, "browse: client, out or browse_id is missing");
        return LM_ERR_INVALID_ARG;
    }
    doc = build_body(client, &root);
    if (doc == NULL) {
        lm_err_set(err, "browse: cannot build request body");
        return LM_ERR_NOMEM;
    }
    (void)yyjson_mut_obj_add_str(doc, root, "browseId", browse_id);
    body = yyjson_mut_write(doc, 0, &body_len);
    yyjson_mut_doc_free(doc);
    if (body == NULL) {
        lm_err_set(err, "browse: cannot serialise request body");
        return LM_ERR_NOMEM;
    }

    status = post_endpoint(client, "browse", body, body_len, &response_body,
                           &response_len, err);
    free(body);
    if (status != LM_OK) {
        return status;
    }
    status = lm_json_parse(&json, response_body, response_len, 0, err);
    free(response_body);
    if (status != LM_OK) {
        return status;
    }
    capture_visitor(client, lm_json_root_of(&json));
    status = check_api_error(lm_json_root_of(&json), err);
    if (status == LM_OK) {
        status = require_contents(lm_json_root_of(&json), err);
    }
    if (status == LM_OK) {
        static const char *const title_paths[] = {
            "header.musicDetailHeaderRenderer.title",
            "header.musicImmersiveHeaderRenderer.title",
            "header.musicElementHeaderRenderer.title",
            "header.musicResponsiveHeaderRenderer.title",
            "header.musicEditablePlaylistDetailHeaderRenderer.header.title"
        };
        static const char *const subtitle_paths[] = {
            "header.musicDetailHeaderRenderer.subtitle",
            "header.musicImmersiveHeaderRenderer.subtitle",
            "header.musicEditablePlaylistDetailHeaderRenderer.header.subtitle"
        };
        static const char *const thumb_paths[] = {
            "header.musicDetailHeaderRenderer.thumbnail.thumbnails",
            "header.musicImmersiveHeaderRenderer.thumbnail.thumbnails",
            "header.musicElementHeaderRenderer.thumbnail.thumbnails"
        };
        yyjson_val *json_root = lm_json_root_of(&json);
        parse_ctx ctx;
        ctx.tracks = &out->tracks;
        ctx.continuation = NULL;
        walk_rows(json_root, "musicResponsiveListItemRenderer",
                  build_responsive_row, &ctx, 0);
        walk_rows(json_root, "musicTwoColumnItemRenderer",
                  build_two_column_row, &ctx, 0);
        walk_rows(json_root, "musicListItemData", build_element_row, &ctx, 0);
        free(ctx.continuation);
        clear_browse_header(out);
        out->title = header_text(json_root, title_paths,
                                 sizeof(title_paths) / sizeof(title_paths[0]));
        out->subtitle = header_text(json_root, subtitle_paths,
                                    sizeof(subtitle_paths) /
                                        sizeof(subtitle_paths[0]));
        out->thumbnail_url =
            thumb_from_paths(json_root, thumb_paths,
                             sizeof(thumb_paths) / sizeof(thumb_paths[0]));
    }
    lm_json_free(&json);
    return status;
}

lm_status lm_innertube_watch_queue(lm_innertube *client, const char *video_id,
                                   const char *playlist_id, lm_queue *out,
                                   char err[LM_ERR_BUF])
{
    yyjson_mut_doc *doc;
    yyjson_mut_val *root;
    char *body = NULL;
    size_t body_len = 0;
    char *response_body = NULL;
    size_t response_len = 0;
    lm_json json;
    lm_status status;
    yyjson_val *json_root;
    yyjson_val *panel;
    yyjson_val *contents;
    size_t i;
    size_t count;

    if (client == NULL || out == NULL || video_id == NULL ||
        video_id[0] == '\0') {
        lm_err_set(err, "watch_queue: client, out or video_id is missing");
        return LM_ERR_INVALID_ARG;
    }
    doc = build_body(client, &root);
    if (doc == NULL) {
        lm_err_set(err, "watch_queue: cannot build request body");
        return LM_ERR_NOMEM;
    }
    (void)yyjson_mut_obj_add_str(doc, root, "videoId", video_id);
    if (playlist_id != NULL && playlist_id[0] != '\0') {
        (void)yyjson_mut_obj_add_str(doc, root, "playlistId", playlist_id);
    }
    body = yyjson_mut_write(doc, 0, &body_len);
    yyjson_mut_doc_free(doc);
    if (body == NULL) {
        lm_err_set(err, "watch_queue: cannot serialise request body");
        return LM_ERR_NOMEM;
    }

    status = post_endpoint(client, "next", body, body_len, &response_body,
                           &response_len, err);
    free(body);
    if (status != LM_OK) {
        return status;
    }
    status = lm_json_parse(&json, response_body, response_len, 0, err);
    free(response_body);
    if (status != LM_OK) {
        return status;
    }
    json_root = lm_json_root_of(&json);
    capture_visitor(client, json_root);
    status = check_api_error(json_root, err);
    if (status == LM_OK) {
        status = require_contents(json_root, err);
    }
    if (status != LM_OK) {
        lm_json_free(&json);
        return status;
    }
    panel = find_key(json_root, "playlistPanelRenderer", 0);
    if (panel == NULL || !yyjson_is_obj(panel)) {
        lm_err_set(err, "queue response has no playlistPanelRenderer");
        lm_json_free(&json);
        return LM_ERR_NOT_FOUND;
    }
    contents = lm_json_get(panel, "contents");
    count = lm_json_arr_size(contents);
    for (i = 0; i < count; i++) {
        yyjson_val *item = lm_json_arr_get(contents, i);
        yyjson_val *row = lm_json_get(item, "playlistPanelVideoRenderer");
        lm_track track;

        if (row == NULL) {
            row = lm_json_get(item,
                              "playlistPanelVideoWrapperRenderer."
                              "primaryRenderer.playlistPanelVideoRenderer");
        }
        if (row == NULL || !yyjson_is_obj(row)) {
            continue;
        }
        lm_track_init(&track);
        if (build_panel_row(row, &track) == 0) {
            if (!queue_has_video(out, track.video_id)) {
                if (lm_queue_push_owned(out, &track) != 0) {
                    lm_track_free(&track);
                }
            } else {
                lm_track_free(&track);
            }
        } else {
            lm_track_free(&track);
        }
    }
    lm_json_free(&json);
    return LM_OK;
}
