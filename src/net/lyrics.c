/*
 * lyrics.c - timed lyrics from LRCLIB, with a plain-text fallback.
 *
 * The services are public and need no key. One call uses one HTTP session
 * and at most three requests, so it is safe to run on a worker thread.
 */
#define _POSIX_C_SOURCE 200809L

#include "litemusic/lyrics.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/http.h"
#include "litemusic/json.h"

#define LRCLIB_GET_URL "https://lrclib.net/api/get"
#define LRCLIB_SEARCH_URL "https://lrclib.net/api/search?q="
#define LYRICS_OVH_URL "https://api.lyrics.ovh/v1/"
#define LYRICS_UA "LiteMusic/0.5.0 (+https://github.com/out-dated/Lite-Music)"
#define LYRICS_TIMEOUT_MS 7000
#define LYRICS_MAX_BODY (1024u * 1024u)
#define LINE_MAX_CHARS 600

void lm_lyrics_init(lm_lyrics *lyrics)
{
    if (lyrics == NULL) {
        return;
    }
    memset(lyrics, 0, sizeof(*lyrics));
}

void lm_lyrics_free(lm_lyrics *lyrics)
{
    size_t i;

    if (lyrics == NULL) {
        return;
    }
    for (i = 0; i < lyrics->count; i++) {
        free(lyrics->lines[i].text);
    }
    free(lyrics->lines);
    memset(lyrics, 0, sizeof(*lyrics));
}

/* Percent-encode everything outside the unreserved set. Returns 0 on fit. */
static int url_encode(const char *in, char *out, size_t cap)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;

    if (in == NULL || out == NULL || cap < 2) {
        return -1;
    }
    for (; *in != '\0'; in++) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            if (used + 1 >= cap) {
                return -1;
            }
            out[used++] = (char)c;
        } else {
            if (used + 3 >= cap) {
                return -1;
            }
            out[used++] = '%';
            out[used++] = hex[c >> 4];
            out[used++] = hex[c & 0x0F];
        }
    }
    out[used] = '\0';
    return 0;
}

static char *dup_trimmed(const char *start, size_t len)
{
    char *copy;
    size_t i;

    while (len > 0 && isspace((unsigned char)start[0])) {
        start++;
        len--;
    }
    while (len > 0 && isspace((unsigned char)start[len - 1])) {
        len--;
    }
    if (len == 0) {
        return NULL;
    }
    if (len > LINE_MAX_CHARS) {
        len = LINE_MAX_CHARS;
    }
    copy = malloc(len + 1);
    if (copy == NULL) {
        return NULL;
    }
    for (i = 0; i < len; i++) {
        copy[i] = start[i];
    }
    copy[len] = '\0';
    return copy;
}

static int append_line(lm_lyrics *lyrics, int64_t start_ms, const char *text)
{
    char *copy;

    if (text == NULL || text[0] == '\0') {
        return 0;
    }
    copy = dup_trimmed(text, strlen(text));
    if (copy == NULL) {
        return -1;
    }
    if (lyrics->count > 0 && lyrics->count % 32 == 0) {
        size_t cap = lyrics->count + 32;
        lm_lyric_line *grown =
            realloc(lyrics->lines, cap * sizeof(lm_lyric_line));
        if (grown == NULL) {
            free(copy);
            return -1;
        }
        lyrics->lines = grown;
    } else if (lyrics->lines == NULL) {
        lyrics->lines = malloc(32 * sizeof(lm_lyric_line));
        if (lyrics->lines == NULL) {
            free(copy);
            return -1;
        }
    }
    lyrics->lines[lyrics->count].start_ms = start_ms;
    lyrics->lines[lyrics->count].text = copy;
    lyrics->count++;
    return 0;
}

/* Remove inline word timestamps such as <00:12.30> and keep the words. */
static void strip_word_tags(char *text)
{
    char *src = text;
    char *dst = text;

    while (*src != '\0') {
        if (*src == '<') {
            char *close = strchr(src, '>');
            if (close != NULL) {
                src = close + 1;
                continue;
            }
        }
        *dst++ = *src++;
    }
    *dst = '\0';
}

/* Parse the inside of a timestamp tag: mm:ss, mm:ss.xx or mm:ss.xxx. */
static int parse_stamp(const char *tag, size_t len, int64_t *out_ms)
{
    char buf[32];
    int minutes = 0;
    int seconds = 0;
    int fraction = 0;
    int fields;

    if (len == 0 || len >= sizeof(buf)) {
        return 0;
    }
    memcpy(buf, tag, len);
    buf[len] = '\0';
    fields = sscanf(buf, "%d:%d.%d", &minutes, &seconds, &fraction);
    if (fields >= 2) {
        int digits = fields == 3 ? (int)(strchr(buf, '.') != NULL
                                            ? strlen(strchr(buf, '.') + 1)
                                            : 0)
                                 : 0;
        int64_t ms = (int64_t)fraction;
        if (digits == 2) {
            ms *= 10;
        } else if (digits <= 1) {
            ms *= 100;
        }
        *out_ms = (int64_t)minutes * 60000 + (int64_t)seconds * 1000 + ms;
        return 1;
    }
    return 0;
}

/* Parse "[mm:ss.xx] text" lines. Metadata tags such as [ar:] are skipped. */
static void parse_lrc(const char *text, lm_lyrics *lyrics)
{
    const char *p = text;
    char line_buf[LINE_MAX_CHARS + 1];

    while (*p != '\0') {
        const char *end = strchr(p, '\n');
        size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        size_t i = 0;
        int64_t start_ms = -1;
        int has_stamp = 0;
        int is_meta = 0;

        while (i < len && i < sizeof(line_buf) - 1) {
            line_buf[i] = p[i];
            i++;
        }
        line_buf[i] = '\0';
        if (i > 0 && line_buf[i - 1] == '\r') {
            line_buf[i - 1] = '\0';
        }

        {
            char *cursor = line_buf;
            while (*cursor == '[') {
                char *close = strchr(cursor, ']');
                int64_t stamp = 0;
                if (close == NULL) {
                    break;
                }
                if (parse_stamp(cursor + 1, (size_t)(close - cursor - 1),
                                &stamp)) {
                    if (!has_stamp) {
                        start_ms = stamp;
                        has_stamp = 1;
                    }
                    cursor = close + 1;
                } else {
                    /* [ar:...] [ti:...] [offset:...] carry no lyric. */
                    is_meta = 1;
                    break;
                }
            }
            if (is_meta) {
                p = end != NULL ? end + 1 : p + len;
                continue;
            }
            if (cursor != line_buf) {
                memmove(line_buf, cursor, strlen(cursor) + 1);
            }
        }

        if (has_stamp) {
            strip_word_tags(line_buf);
            (void)append_line(lyrics, start_ms, line_buf);
        } else {
            /* A file may mix stamped and plain lines. Keep the plain ones. */
            (void)append_line(lyrics, -1, line_buf);
        }
        p = end != NULL ? end + 1 : p + len;
    }
}

static int is_noise_line(const char *text)
{
    return strncmp(text, "Paroles de la chanson", 21) == 0 ||
           strstr(text, "Paroles de la chanson par") != NULL;
}

static void parse_plain(const char *text, lm_lyrics *lyrics)
{
    const char *p = text;

    while (*p != '\0') {
        const char *end = strchr(p, '\n');
        size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        char *line = dup_trimmed(p, len);

        if (line != NULL) {
            if (!is_noise_line(line)) {
                (void)append_line(lyrics, -1, line);
            }
            free(line);
        }
        p = end != NULL ? end + 1 : p + len;
    }
}

/* Read syncedLyrics, else plainLyrics, from one LRCLIB object. */
static void take_lrclib_entry(yyjson_val *entry, lm_lyrics *out)
{
    const char *synced;
    const char *plain;

    if (entry == NULL || !yyjson_is_obj(entry)) {
        return;
    }
    synced = lm_json_get_str(entry, "syncedLyrics", NULL);
    if (synced != NULL && synced[0] != '\0') {
        parse_lrc(synced, out);
        if (out->count > 0) {
            out->synced = 1;
            return;
        }
    }
    plain = lm_json_get_str(entry, "plainLyrics", NULL);
    if (plain != NULL && plain[0] != '\0') {
        parse_plain(plain, out);
    }
}

static void request(lm_http *http, const char *url, const char *accept,
                    lm_http_response *response, char err[LM_ERR_BUF])
{
    char ua_header[256];
    const char *headers[3];

    (void)snprintf(ua_header, sizeof(ua_header), "User-Agent: %s", LYRICS_UA);
    headers[0] = accept;
    headers[1] = ua_header;
    headers[2] = NULL;
    lm_http_response_init(response);
    (void)lm_http_get(http, url, headers, response, err);
}

static void fetch_exact(lm_http *http, const char *title, const char *artists,
                        const char *album, int64_t duration_ms,
                        lm_lyrics *out, char err[LM_ERR_BUF])
{
    char enc_title[512];
    char enc_artists[512];
    char enc_album[512];
    char url[2048];
    long seconds = (long)(duration_ms / 1000);
    lm_http_response response;
    lm_json doc;

    if (url_encode(title, enc_title, sizeof(enc_title)) != 0 ||
        url_encode(artists, enc_artists, sizeof(enc_artists)) != 0) {
        lm_err_set(err, "lyrics: query is too long");
        return;
    }
    if (album == NULL || album[0] == '\0') {
        enc_album[0] = '\0';
    } else if (url_encode(album, enc_album, sizeof(enc_album)) != 0) {
        lm_err_set(err, "lyrics: album name is too long");
        return;
    }
    if ((size_t)snprintf(url, sizeof(url),
                         "%s?artist_name=%s&track_name=%s&album_name=%s"
                         "&duration=%ld",
                         LRCLIB_GET_URL, enc_artists, enc_title, enc_album,
                         seconds) >= sizeof(url)) {
        lm_err_set(err, "lyrics: query is too long");
        return;
    }

    memset(&doc, 0, sizeof(doc));
    request(http, url, "Accept: application/json", &response, err);
    if (response.status == 200 && response.body != NULL &&
        lm_json_parse(&doc, response.body, response.len, 0, err) == LM_OK) {
        take_lrclib_entry(lm_json_root_of(&doc), out);
        lm_json_free(&doc);
    }
    lm_http_response_free(&response);
    if (out->count > 0) {
        (void)snprintf(out->source, sizeof(out->source), "lrclib");
    }
}

static void fetch_search(lm_http *http, const char *title, const char *artists,
                         lm_lyrics *out, char err[LM_ERR_BUF])
{
    char query[512];
    char enc_query[1536];
    char url[2048];
    lm_http_response response;
    lm_json doc;
    lm_lyrics plain_match;

    if ((size_t)snprintf(query, sizeof(query), "%s %s", title, artists) >=
        sizeof(query)) {
        return;
    }
    if (url_encode(query, enc_query, sizeof(enc_query)) != 0) {
        return;
    }
    if ((size_t)snprintf(url, sizeof(url), "%s%s", LRCLIB_SEARCH_URL,
                         enc_query) >= sizeof(url)) {
        return;
    }

    lm_lyrics_init(&plain_match);
    memset(&doc, 0, sizeof(doc));
    request(http, url, "Accept: application/json", &response, err);
    if (response.status == 200 && response.body != NULL &&
        lm_json_parse(&doc, response.body, response.len, 0, err) == LM_OK) {
        yyjson_val *root = lm_json_root_of(&doc);
        size_t i;
        size_t count = lm_json_arr_size(root);

        for (i = 0; i < count; i++) {
            lm_lyrics candidate;

            lm_lyrics_init(&candidate);
            take_lrclib_entry(lm_json_arr_get(root, i), &candidate);
            if (candidate.count == 0) {
                lm_lyrics_free(&candidate);
                continue;
            }
            if (candidate.synced) {
                /* A timed version always wins. */
                lm_lyrics_free(out);
                *out = candidate;
                break;
            }
            if (plain_match.count == 0) {
                plain_match = candidate;
            } else {
                lm_lyrics_free(&candidate);
            }
        }
        if (out->count == 0 && plain_match.count > 0) {
            *out = plain_match;
            lm_lyrics_init(&plain_match);
        }
        lm_json_free(&doc);
    }
    lm_lyrics_free(&plain_match);
    lm_http_response_free(&response);
}

/* Use the first artist only: lyrics.ovh wants one name, not a credit list. */
static void primary_artist(const char *artists, char *out, size_t cap)
{
    size_t used = 0;

    while (artists != NULL && artists[used] != '\0' && used + 1 < cap) {
        char c = artists[used];
        if (c == '&' || c == ',' || c == ';' || c == '/') {
            break;
        }
        if (c == ' ' && strncmp(artists + used, " feat", 5) == 0) {
            break;
        }
        if (c == ' ' && strncmp(artists + used, " ft", 3) == 0) {
            break;
        }
        out[used] = c;
        used++;
    }
    while (used > 0 && out[used - 1] == ' ') {
        used--;
    }
    out[used] = '\0';
}

static void fetch_plain_fallback(lm_http *http, const char *title,
                                 const char *artists, lm_lyrics *out,
                                 char err[LM_ERR_BUF])
{
    char artist[256];
    char enc_artist[768];
    char enc_title[768];
    char url[2048];
    lm_http_response response;
    lm_json doc;
    const char *text;

    primary_artist(artists, artist, sizeof(artist));
    if (artist[0] == '\0') {
        return;
    }
    if (url_encode(artist, enc_artist, sizeof(enc_artist)) != 0 ||
        url_encode(title, enc_title, sizeof(enc_title)) != 0) {
        return;
    }
    if ((size_t)snprintf(url, sizeof(url), "%s%s/%s", LYRICS_OVH_URL,
                         enc_artist, enc_title) >= sizeof(url)) {
        return;
    }

    memset(&doc, 0, sizeof(doc));
    request(http, url, "Accept: application/json", &response, err);
    if (response.status == 200 && response.body != NULL &&
        lm_json_parse(&doc, response.body, response.len, 0, err) == LM_OK) {
        text = lm_json_get_str(lm_json_root_of(&doc), "lyrics", NULL);
        if (text != NULL) {
            parse_plain(text, out);
        }
        lm_json_free(&doc);
    }
    lm_http_response_free(&response);
    if (out->count > 0) {
        (void)snprintf(out->source, sizeof(out->source), "lyrics.ovh");
    }
}

lm_status lm_lyrics_fetch(const char *title, const char *artists,
                          const char *album, int64_t duration_ms,
                          lm_lyrics *out, char err[LM_ERR_BUF])
{
    lm_http *http = NULL;
    lm_status status;

    if (out == NULL) {
        return LM_ERR_INVALID_ARG;
    }
    lm_lyrics_init(out);
    if (title == NULL || title[0] == '\0') {
        lm_err_set(err, "lyrics: the track has no title");
        return LM_ERR_INVALID_ARG;
    }
    if (artists == NULL || artists[0] == '\0') {
        artists = "";
    }

    status = lm_http_open(&http, LYRICS_TIMEOUT_MS, LYRICS_MAX_BODY, err);
    if (status != LM_OK) {
        return status;
    }

    if (artists[0] != '\0') {
        fetch_exact(http, title, artists, album, duration_ms, out, err);
    }
    if (out->count == 0) {
        fetch_search(http, title, artists, out, err);
    }
    if (out->count == 0) {
        fetch_plain_fallback(http, title, artists, out, err);
    }
    lm_http_close(http);

    if (out->count == 0) {
        lm_err_set(err, "lyrics: no lyrics found for this track");
        return LM_ERR_NOT_FOUND;
    }
    return LM_OK;
}
