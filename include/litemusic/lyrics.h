/*
 * lyrics.h - timed lyrics from public, keyless services.
 *
 * Lookup order:
 *   1. LRCLIB /api/get with artist, title, album and duration (best match).
 *   2. LRCLIB /api/search by text (covers a duration mismatch).
 *   3. lyrics.ovh plain text (covers tracks LRCLIB does not hold).
 *
 * Ownership:
 *  - lm_lyrics owns its lines and their text. Release it with
 *    lm_lyrics_free(); the struct is safe to free twice.
 *  - Input strings are borrowed for the call only.
 *
 * A synced result has start_ms >= 0 on every line. A plain result has
 * start_ms == -1, so the UI shows the text without a moving highlight.
 */
#ifndef LITEMUSIC_LYRICS_H
#define LITEMUSIC_LYRICS_H

#include <stddef.h>
#include <stdint.h>

#include "litemusic/status.h"

typedef struct lm_lyric_line {
    int64_t start_ms; /* -1 when the service has no timestamps */
    char *text;       /* owned, never NULL */
} lm_lyric_line;

typedef struct lm_lyrics {
    char source[16]; /* "lrclib", "lyrics.ovh", or empty */
    int synced;      /* 1 when the lines carry timestamps */
    lm_lyric_line *lines;
    size_t count;
} lm_lyrics;

void lm_lyrics_init(lm_lyrics *lyrics);
void lm_lyrics_free(lm_lyrics *lyrics);

/* Find lyrics for one track. Returns LM_OK when at least one line was found.
 * On failure err holds a short reason. title and artists must not be empty;
 * album and duration_ms may be empty or zero. Network calls time out in a
 * few seconds, so call this off the playback thread. */
lm_status lm_lyrics_fetch(const char *title, const char *artists,
                          const char *album, int64_t duration_ms,
                          lm_lyrics *out, char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_LYRICS_H */
