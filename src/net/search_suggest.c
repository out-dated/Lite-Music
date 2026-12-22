#include "litemusic/search_suggest.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "litemusic/http.h"
#include "litemusic/innertube.h"
#include "litemusic/json.h"
#include "litemusic/util.h"
#include "litemusic/win_compat.h"

#define LM_SUGGEST_URL \
    "https://suggestqueries.google.com/complete/search?client=firefox&ds=yt&hl=en&q="
#define LM_SUGGEST_UA \
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) " \
    "AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0 Safari/537.36"

#define LM_SUGGEST_CACHE 32

typedef struct lm_suggest_cache_entry {
    char query[256];
    lm_suggest_result result;
    uint64_t stamp;
} lm_suggest_cache_entry;

struct lm_suggest {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    int stop;
    int debounce_ms;

    char query[256];
    uint64_t generation;
    int pending;
    int fast; /* skip the debounce wait for this query */

    lm_suggest_result ready;
    int has_ready;

    /* Recent answers by query text. Feed seeds repeat from round to round
     * and typing back over a word is common, so a hit skips the network. */
    lm_suggest_cache_entry cache[LM_SUGGEST_CACHE];
    int cache_count;
    int cache_next;
    uint64_t cache_stamp;

    lm_http *http;
    lm_innertube *client;
};

void lm_suggest_result_init(lm_suggest_result *result)
{
    if (result == NULL) {
        return;
    }
    memset(result, 0, sizeof(*result));
    lm_queue_init(&result->tracks);
}

void lm_suggest_result_free(lm_suggest_result *result)
{
    size_t i;

    if (result == NULL) {
        return;
    }
    for (i = 0; i < result->query_count; i++) {
        free(result->queries[i]);
    }
    free(result->queries);
    lm_queue_free(&result->tracks);
    memset(result, 0, sizeof(*result));
    lm_queue_init(&result->tracks);
}

/* Deep copy a result. The copy owns its own query strings and tracks. */
static int result_copy(lm_suggest_result *out, const lm_suggest_result *src)
{
    size_t i;

    lm_suggest_result_init(out);
    (void)snprintf(out->query, sizeof(out->query), "%s", src->query);
    out->generation = src->generation;
    if (src->query_count > 0) {
        out->queries = calloc(src->query_count, sizeof(*out->queries));
        if (out->queries == NULL) {
            return -1;
        }
        for (i = 0; i < src->query_count; i++) {
            if (lm_str_replace(&out->queries[i], src->queries[i]) != 0) {
                lm_suggest_result_free(out);
                return -1;
            }
            out->query_count++;
        }
    }
    for (i = 0; i < src->tracks.count; i++) {
        if (lm_queue_push_copy(&out->tracks, &src->tracks.items[i]) != 0) {
            lm_suggest_result_free(out);
            return -1;
        }
    }
    return 0;
}

/* Caller holds suggest->lock. */
static void cache_store(lm_suggest *suggest, const lm_suggest_result *result)
{
    lm_suggest_cache_entry *entry = NULL;
    int i;

    if (result->query[0] == '\0') {
        return;
    }
    for (i = 0; i < suggest->cache_count; i++) {
        if (strcmp(suggest->cache[i].query, result->query) == 0) {
            entry = &suggest->cache[i];
            break;
        }
    }
    if (entry == NULL) {
        if (suggest->cache_count < LM_SUGGEST_CACHE) {
            entry = &suggest->cache[suggest->cache_count++];
        } else {
            entry = &suggest->cache[suggest->cache_next];
            suggest->cache_next =
                (suggest->cache_next + 1) % LM_SUGGEST_CACHE;
        }
    } else {
        lm_suggest_result_free(&entry->result);
    }
    (void)snprintf(entry->query, sizeof(entry->query), "%s", result->query);
    if (result_copy(&entry->result, result) != 0) {
        entry->query[0] = '\0';
        return;
    }
    entry->stamp = ++suggest->cache_stamp;
}

/* Caller holds suggest->lock. */
static lm_suggest_cache_entry *cache_find(lm_suggest *suggest,
                                          const char *query)
{
    int i;

    for (i = 0; i < suggest->cache_count; i++) {
        if (suggest->cache[i].query[0] != '\0' &&
            strcmp(suggest->cache[i].query, query) == 0) {
            return &suggest->cache[i];
        }
    }
    return NULL;
}

static int append_char(char *buf, size_t size, size_t *used, char c)
{
    if (*used + 1 >= size) {
        return -1;
    }
    buf[(*used)++] = c;
    buf[*used] = '\0';
    return 0;
}

static int url_encode(const char *input, char *buf, size_t size)
{
    size_t used = 0;

    buf[0] = '\0';
    for (; *input != '\0'; input++) {
        unsigned char c = (unsigned char)*input;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            if (append_char(buf, size, &used, (char)c) != 0) {
                return -1;
            }
        } else if (c == ' ') {
            if (append_char(buf, size, &used, '+') != 0) {
                return -1;
            }
        } else {
            char hex[8];
            (void)snprintf(hex, sizeof(hex), "%%%02X", c);
            if (used + 3 >= size) {
                return -1;
            }
            memcpy(buf + used, hex, 3);
            used += 3;
            buf[used] = '\0';
        }
    }
    return 0;
}

lm_status lm_suggest_parse_queries(const char *json, size_t len,
                                   char ***queries, size_t *count,
                                   char err[LM_ERR_BUF])
{
    lm_json doc;
    yyjson_val *root;
    yyjson_val *list;
    yyjson_val *item;
    char **items = NULL;
    size_t used = 0;
    size_t total;
    size_t index;
    size_t max;
    lm_status status;

    if (json == NULL || queries == NULL || count == NULL) {
        lm_err_set(err, "suggest: missing arguments");
        return LM_ERR_INVALID_ARG;
    }
    *queries = NULL;
    *count = 0;
    status = lm_json_parse(&doc, json, len, 0, err);
    if (status != LM_OK) {
        return status;
    }
    root = lm_json_root_of(&doc);
    if (root == NULL || !yyjson_is_arr(root)) {
        lm_json_free(&doc);
        lm_err_set(err, "suggest: unexpected response shape");
        return LM_ERR_PARSE;
    }
    list = yyjson_arr_get(root, 1);
    if (list == NULL || !yyjson_is_arr(list)) {
        lm_json_free(&doc);
        lm_err_set(err, "suggest: unexpected response shape");
        return LM_ERR_PARSE;
    }
    total = yyjson_arr_size(list);
    max = total < LM_SUGGEST_MAX_QUERIES ? total : LM_SUGGEST_MAX_QUERIES;
    if (max > 0) {
        items = calloc(max, sizeof(*items));
        if (items == NULL) {
            lm_json_free(&doc);
            lm_err_set(err, "suggest: out of memory");
            return LM_ERR_NOMEM;
        }
    }
    yyjson_arr_iter iter;
    yyjson_arr_iter_init(list, &iter);
    while ((item = yyjson_arr_iter_next(&iter)) != NULL && used < max) {
        const char *text = yyjson_get_str(item);
        if (text == NULL || text[0] == '\0') {
            continue;
        }
        if (lm_str_replace(&items[used], text) != 0) {
            for (index = 0; index < used; index++) {
                free(items[index]);
            }
            free(items);
            lm_json_free(&doc);
            lm_err_set(err, "suggest: out of memory");
            return LM_ERR_NOMEM;
        }
        used++;
    }
    lm_json_free(&doc);
    *queries = items;
    *count = used;
    return LM_OK;
}

static void fetch_queries(lm_suggest *suggest, const char *query,
                          lm_suggest_result *result)
{
    char encoded[1024];
    char url[1400];
    char ua_header[512];
    const char *headers[3];
    lm_http_response response;
    char err[LM_ERR_BUF] = "";
    char **items = NULL;
    size_t count = 0;

    if (url_encode(query, encoded, sizeof(encoded)) != 0) {
        return;
    }
    if ((size_t)snprintf(url, sizeof(url), "%s%s", LM_SUGGEST_URL, encoded) >=
        sizeof(url)) {
        return;
    }
    if ((size_t)snprintf(ua_header, sizeof(ua_header), "User-Agent: %s",
                         LM_SUGGEST_UA) >= sizeof(ua_header)) {
        return;
    }
    headers[0] = "Accept: application/json";
    headers[1] = ua_header;
    headers[2] = NULL;
    lm_http_response_init(&response);
    if (lm_http_get(suggest->http, url, headers, &response, err) == LM_OK) {
        if (lm_suggest_parse_queries(response.body, response.len, &items,
                                     &count, err) == LM_OK) {
            result->queries = items;
            result->query_count = count;
        }
    }
    lm_http_response_free(&response);
}

static void fetch_tracks(lm_suggest *suggest, const char *query,
                         lm_suggest_result *result)
{
    lm_queue found;
    char err[LM_ERR_BUF] = "";
    size_t i;

    lm_queue_init(&found);
    if (lm_innertube_search(suggest->client, query, NULL, &found, NULL, err) !=
        LM_OK) {
        lm_queue_free(&found);
        return;
    }
    for (i = 0; i < found.count && i < LM_SUGGEST_MAX_TRACKS; i++) {
        const lm_track *track = lm_queue_at(&found, i);
        if (track == NULL || lm_queue_push_copy(&result->tracks, track) != 0) {
            break;
        }
    }
    lm_queue_free(&found);
}

/* Wait for the debounce window. Returns the query to fetch, or an empty
 * string when a newer query replaced it or the worker stops. */
static void wait_for_query(lm_suggest *suggest, char *query, size_t size,
                           uint64_t *generation, int *fast, int *stop)
{
    while (!suggest->stop && !suggest->pending) {
        pthread_cond_wait(&suggest->wake, &suggest->lock);
    }
    *stop = suggest->stop;
    if (suggest->stop) {
        return;
    }
    (void)snprintf(query, size, "%s", suggest->query);
    *generation = suggest->generation;
    *fast = suggest->fast;
    suggest->pending = 0;
    if (*fast) {
        return;
    }

    {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME, &deadline);
        deadline.tv_nsec += (long)suggest->debounce_ms * 1000000L;
        if (deadline.tv_nsec >= 1000000000L) {
            deadline.tv_sec += deadline.tv_nsec / 1000000000L;
            deadline.tv_nsec %= 1000000000L;
        }
        while (!suggest->stop) {
            if (pthread_cond_timedwait(&suggest->wake, &suggest->lock,
                                       &deadline) == ETIMEDOUT) {
                break;
            }
            if (suggest->pending) {
                (void)snprintf(query, size, "%s", suggest->query);
                *generation = suggest->generation;
                *fast = suggest->fast;
                suggest->pending = 0;
                if (*fast) {
                    break;
                }
                clock_gettime(CLOCK_REALTIME, &deadline);
                deadline.tv_nsec +=
                    (long)suggest->debounce_ms * 1000000L;
                if (deadline.tv_nsec >= 1000000000L) {
                    deadline.tv_sec += deadline.tv_nsec / 1000000000L;
                    deadline.tv_nsec %= 1000000000L;
                }
            }
        }
        *stop = suggest->stop;
    }
}

typedef struct query_job {
    lm_suggest *suggest;
    const char *query;
    lm_suggest_result *result;
} query_job;

static void *queries_thread(void *arg)
{
    query_job *job = arg;

    fetch_queries(job->suggest, job->query, job->result);
    return NULL;
}

static void *suggest_thread(void *arg)
{
    lm_suggest *suggest = arg;
    char query[256];
    uint64_t generation;
    int fast;
    int stop;

    pthread_mutex_lock(&suggest->lock);
    for (;;) {
        lm_suggest_result result;

        wait_for_query(suggest, query, sizeof(query), &generation, &fast,
                       &stop);
        if (stop) {
            break;
        }
        pthread_mutex_unlock(&suggest->lock);

        lm_suggest_result_init(&result);
        (void)snprintf(result.query, sizeof(result.query), "%s", query);
        result.generation = generation;
        if (query[0] != '\0') {
            /* Related queries use the plain HTTP session and tracks use the
             * InnerTube client, so both requests run side by side. One round
             * trip then costs one wait, not two. */
            pthread_t qt;
            query_job qj;
            qj.suggest = suggest;
            qj.query = query;
            qj.result = &result;
            if (pthread_create(&qt, NULL, queries_thread, &qj) == 0) {
                fetch_tracks(suggest, query, &result);
                (void)pthread_join(qt, NULL);
            } else {
                fetch_queries(suggest, query, &result);
                fetch_tracks(suggest, query, &result);
            }
        }

        pthread_mutex_lock(&suggest->lock);
        cache_store(suggest, &result);
        if (generation == suggest->generation) {
            lm_suggest_result_free(&suggest->ready);
            suggest->ready = result;
            suggest->has_ready = 1;
        } else {
            lm_suggest_result_free(&result);
        }
    }
    pthread_mutex_unlock(&suggest->lock);
    return NULL;
}

lm_status lm_suggest_open(lm_suggest **out, const lm_innertube_config *cfg,
                          char err[LM_ERR_BUF])
{
    lm_suggest *suggest;
    lm_status status;

    if (out == NULL || cfg == NULL) {
        lm_err_set(err, "suggest: missing arguments");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    suggest = calloc(1, sizeof(*suggest));
    if (suggest == NULL) {
        lm_err_set(err, "suggest: out of memory");
        return LM_ERR_NOMEM;
    }
    lm_suggest_result_init(&suggest->ready);
    suggest->debounce_ms = LM_SUGGEST_DEBOUNCE_MS;
    if (pthread_mutex_init(&suggest->lock, NULL) != 0) {
        free(suggest);
        lm_err_set(err, "suggest: cannot create the lock");
        return LM_ERR_NOMEM;
    }
    if (pthread_cond_init(&suggest->wake, NULL) != 0) {
        pthread_mutex_destroy(&suggest->lock);
        free(suggest);
        lm_err_set(err, "suggest: cannot create the condition");
        return LM_ERR_NOMEM;
    }
    status = lm_http_open(&suggest->http, 8000, 256 * 1024, err);
    if (status == LM_OK) {
        status = lm_innertube_open(&suggest->client, cfg, err);
    }
    if (status != LM_OK) {
        if (suggest->http != NULL) {
            lm_http_close(suggest->http);
        }
        pthread_mutex_destroy(&suggest->lock);
        pthread_cond_destroy(&suggest->wake);
        free(suggest);
        return status;
    }
    if (pthread_create(&suggest->thread, NULL, suggest_thread, suggest) != 0) {
        lm_innertube_close(suggest->client);
        lm_http_close(suggest->http);
        pthread_mutex_destroy(&suggest->lock);
        pthread_cond_destroy(&suggest->wake);
        free(suggest);
        lm_err_set(err, "suggest: cannot start the worker");
        return LM_ERR_NOMEM;
    }
    *out = suggest;
    return LM_OK;
}

void lm_suggest_set_debounce(lm_suggest *suggest, int milliseconds)
{
    if (suggest == NULL) {
        return;
    }
    if (milliseconds < 0) {
        milliseconds = 0;
    }
    pthread_mutex_lock(&suggest->lock);
    suggest->debounce_ms = milliseconds;
    pthread_mutex_unlock(&suggest->lock);
}

void lm_suggest_query(lm_suggest *suggest, const char *query)
{
    lm_suggest_query_ex(suggest, query, 0);
}

void lm_suggest_query_ex(lm_suggest *suggest, const char *query, int fast)
{
    lm_suggest_cache_entry *hit;
    lm_suggest_result copy;

    if (suggest == NULL) {
        return;
    }
    pthread_mutex_lock(&suggest->lock);
    (void)snprintf(suggest->query, sizeof(suggest->query), "%s",
                   query != NULL ? query : "");
    suggest->generation++;
    suggest->fast = fast ? 1 : 0;
    /* A recent answer is returned at once, without touching the network. */
    hit = suggest->query[0] != '\0'
              ? cache_find(suggest, suggest->query)
              : NULL;
    if (hit != NULL && result_copy(&copy, &hit->result) == 0) {
        suggest->pending = 0;
        copy.generation = suggest->generation;
        lm_suggest_result_free(&suggest->ready);
        suggest->ready = copy;
        suggest->has_ready = 1;
        pthread_mutex_unlock(&suggest->lock);
        return;
    }
    suggest->pending = 1;
    pthread_cond_signal(&suggest->wake);
    pthread_mutex_unlock(&suggest->lock);
}

int lm_suggest_poll(lm_suggest *suggest, lm_suggest_result *out)
{
    int ready = 0;

    if (suggest == NULL || out == NULL) {
        return 0;
    }
    pthread_mutex_lock(&suggest->lock);
    if (suggest->has_ready) {
        lm_suggest_result_free(out);
        *out = suggest->ready;
        lm_suggest_result_init(&suggest->ready);
        suggest->has_ready = 0;
        ready = 1;
    }
    pthread_mutex_unlock(&suggest->lock);
    return ready;
}

void lm_suggest_close(lm_suggest *suggest)
{
    if (suggest == NULL) {
        return;
    }
    pthread_mutex_lock(&suggest->lock);
    suggest->stop = 1;
    pthread_cond_signal(&suggest->wake);
    pthread_mutex_unlock(&suggest->lock);
    (void)pthread_join(suggest->thread, NULL);
    lm_suggest_result_free(&suggest->ready);
    for (int i = 0; i < suggest->cache_count; i++) {
        lm_suggest_result_free(&suggest->cache[i].result);
    }
    lm_innertube_close(suggest->client);
    lm_http_close(suggest->http);
    pthread_mutex_destroy(&suggest->lock);
    pthread_cond_destroy(&suggest->wake);
    free(suggest);
}
