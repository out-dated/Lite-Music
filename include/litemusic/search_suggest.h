/*
 * search_suggest.h - live, debounced search suggestions.
 *
 * The UI calls lm_suggest_query() on every keystroke. A worker thread waits
 * for the debounce interval, fetches related queries (Google suggest, music
 * vertical) and matching tracks (InnerTube search), then publishes the
 * result. The UI polls with lm_suggest_poll() and never blocks on network.
 *
 * Staleness: every query bumps a generation counter. A result is published
 * only when the generation still matches, so fast typing never shows an old
 * answer. Empty queries clear the pending work.
 *
 * Ownership: lm_suggest owns its thread, HTTP session and InnerTube client.
 * A result owns its query strings and tracks; release it with
 * lm_suggest_result_free(). The worker is one thread per module; use one
 * instance per window.
 */
#ifndef LITEMUSIC_SEARCH_SUGGEST_H
#define LITEMUSIC_SEARCH_SUGGEST_H

#include <stddef.h>
#include <stdint.h>

#include "litemusic/innertube_config.h"
#include "litemusic/queue.h"
#include "litemusic/status.h"

#define LM_SUGGEST_MAX_QUERIES 10
#define LM_SUGGEST_MAX_TRACKS 100
#define LM_SUGGEST_DEBOUNCE_MS 250

typedef struct lm_suggest lm_suggest;

typedef struct lm_suggest_result {
    char query[256];       /* input that produced this result */
    uint64_t generation;   /* request id, useful for debugging */
    char **queries;        /* owned strings, live related queries */
    size_t query_count;
    lm_queue tracks;       /* owned tracks from a matching search */
} lm_suggest_result;

void lm_suggest_result_init(lm_suggest_result *result);
void lm_suggest_result_free(lm_suggest_result *result);

/* Open the worker. cfg is copied by the InnerTube client. */
lm_status lm_suggest_open(lm_suggest **out, const lm_innertube_config *cfg,
                          char err[LM_ERR_BUF]);
void lm_suggest_close(lm_suggest *suggest);

/* Change the debounce delay (default 250 ms). For tests and tuning. */
void lm_suggest_set_debounce(lm_suggest *suggest, int milliseconds);

/* Queue a new input. Never blocks on the network. An empty string cancels
 * pending work and publishes an empty result. */
void lm_suggest_query(lm_suggest *suggest, const char *query);

/* Queue a complete query (for example a feed seed, not live typing). When
 * fast is not zero the debounce wait is skipped, so the answer comes back as
 * soon as the network allows. */
void lm_suggest_query_ex(lm_suggest *suggest, const char *query, int fast);

/* Returns 1 and moves the newest finished result into out when one is
 * ready, 0 otherwise. out must be initialised; it is overwritten. */
int lm_suggest_poll(lm_suggest *suggest, lm_suggest_result *out);

/* Parse a Google suggest JSON body: ["input",["a","b"],...]. Exported for
 * tests. On success *queries is an owned array of owned strings. */
lm_status lm_suggest_parse_queries(const char *json, size_t len,
                                   char ***queries, size_t *count,
                                   char err[LM_ERR_BUF]);

#endif /* LITEMUSIC_SEARCH_SUGGEST_H */
