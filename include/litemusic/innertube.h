/*
 * innertube.h - InnerTube client: search, browse and watch queue requests.
 *
 * Ownership:
 *  - lm_innertube is opaque. It owns its HTTP session, a deep copy of the
 *    config, and the visitorData string learned from responses.
 *  - Results are written into caller supplied lm_queue values, which own
 *    their tracks. `continuation` (when requested) is a new heap string
 *    owned by the caller.
 *  - lm_browse_info owns title, subtitle, thumbnail_url and tracks.
 *
 * Parse functions are exported so tests can replay saved responses without
 * a network connection. They never touch the global state.
 */
#ifndef LITEMUSIC_INNERTUBE_H
#define LITEMUSIC_INNERTUBE_H

#include <stddef.h>

#include "litemusic/innertube_config.h"
#include "litemusic/queue.h"
#include "litemusic/status.h"

#define LM_INNERTUBE_BASE_URL "https://music.youtube.com"

/* Search filter from the YouTube Music "Songs" chip. */
#define LM_INNERTUBE_SEARCH_SONGS_PARAMS "EgWKAQIIAWoKEAkQBRAKEAMQBA%3D%3D"
/* "Albums" chip; useful for finding MPREb browse ids. */
#define LM_INNERTUBE_SEARCH_ALBUMS_PARAMS "EgWKAQIYAWoKEAkQChAFEAMQBA%3D%3D"

typedef struct lm_innertube lm_innertube;

typedef struct lm_browse_info {
    char *title;         /* owned, may be NULL */
    char *subtitle;      /* owned, may be NULL */
    char *thumbnail_url; /* owned, may be NULL */
    lm_queue tracks;     /* owned */
} lm_browse_info;

void lm_browse_info_init(lm_browse_info *info);
void lm_browse_info_free(lm_browse_info *info);
lm_status lm_browse_info_copy(lm_browse_info *dst, const lm_browse_info *src);

/* Open a session. The config is deep copied and validated. */
lm_status lm_innertube_open(lm_innertube **out, const lm_innertube_config *cfg,
                            char err[LM_ERR_BUF]);
void lm_innertube_close(lm_innertube *client);

/* Borrowed visitorData string, or NULL. Sent on later requests. */
const char *lm_innertube_visitor_data(const lm_innertube *client);

/* Search for tracks. params may be NULL (defaults to the songs filter).
 * out must be initialised; it is appended to. continuation may be NULL;
 * when not NULL it receives a new string or stays NULL. */
lm_status lm_innertube_search(lm_innertube *client, const char *query,
                              const char *params, lm_queue *out,
                              char **continuation, char err[LM_ERR_BUF]);

/* Fetch the next page with a token from lm_innertube_search(). */
lm_status lm_innertube_search_continue(lm_innertube *client,
                                       const char *continuation,
                                       lm_queue *out,
                                       char **next_continuation,
                                       char err[LM_ERR_BUF]);

/* Browse an album, playlist or artist (MPREb…, VLPL…, UC… ids). */
lm_status lm_innertube_browse(lm_innertube *client, const char *browse_id,
                              lm_browse_info *out, char err[LM_ERR_BUF]);

/* Fetch the radio/automix queue for a video. playlist_id may be NULL. */
lm_status lm_innertube_watch_queue(lm_innertube *client, const char *video_id,
                                   const char *playlist_id, lm_queue *out,
                                   char err[LM_ERR_BUF]);

/* Parse saved responses. out must be initialised and is appended to. */
lm_status lm_innertube_parse_search(const char *json, size_t len,
                                    lm_queue *out, char **continuation,
                                    char err[LM_ERR_BUF]);
lm_status lm_innertube_parse_browse(const char *json, size_t len,
                                    lm_browse_info *out, char err[LM_ERR_BUF]);
lm_status lm_innertube_parse_watch_queue(const char *json, size_t len,
                                         lm_queue *out, char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_INNERTUBE_H */
