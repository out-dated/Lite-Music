/* test_suggest: Google suggest parsing and limit handling, no network. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "litemusic/innertube_config.h"
#include "litemusic/search_suggest.h"
#include "test_util.h"

static void free_queries(char **queries, size_t count)
{
    size_t i;

    for (i = 0; i < count; i++) {
        free(queries[i]);
    }
    free(queries);
}

static void test_basic(void)
{
    const char *json = "[\"cat\",[\"cat stevens\",\"cat power\"],[]]";
    char err[LM_ERR_BUF] = "";
    char **queries = NULL;
    size_t count = 0;

    CHECK(lm_suggest_parse_queries(json, strlen(json), &queries, &count,
                                   err) == LM_OK);
    CHECK(count == 2);
    CHECK_STR_EQ(queries[0], "cat stevens");
    CHECK_STR_EQ(queries[1], "cat power");
    free_queries(queries, count);
}

static void test_empty_list(void)
{
    const char *json = "[\"x\",[]]";
    char err[LM_ERR_BUF] = "";
    char **queries = NULL;
    size_t count = 99;

    CHECK(lm_suggest_parse_queries(json, strlen(json), &queries, &count,
                                   err) == LM_OK);
    CHECK(count == 0);
    free(queries);
}

static void test_skips_non_strings(void)
{
    const char *json = "[\"q\",[\"a\",\"\",1,null,\"b\"]]";
    char err[LM_ERR_BUF] = "";
    char **queries = NULL;
    size_t count = 0;

    CHECK(lm_suggest_parse_queries(json, strlen(json), &queries, &count,
                                   err) == LM_OK);
    CHECK(count == 2);
    CHECK_STR_EQ(queries[0], "a");
    CHECK_STR_EQ(queries[1], "b");
    free_queries(queries, count);
}

static void test_limit(void)
{
    char json[1024];
    size_t used;
    int i;
    char err[LM_ERR_BUF] = "";
    char **queries = NULL;
    size_t count = 0;

    used = (size_t)snprintf(json, sizeof(json), "[\"q\",[");
    for (i = 0; i < 15; i++) {
        used += (size_t)snprintf(json + used, sizeof(json) - used,
                                 "%s\"s%d\"", i == 0 ? "" : ",", i);
    }
    (void)snprintf(json + used, sizeof(json) - used, "]]");

    CHECK(lm_suggest_parse_queries(json, strlen(json), &queries, &count,
                                   err) == LM_OK);
    CHECK(count == LM_SUGGEST_MAX_QUERIES);
    CHECK_STR_EQ(queries[0], "s0");
    CHECK_STR_EQ(queries[LM_SUGGEST_MAX_QUERIES - 1], "s9");
    free_queries(queries, count);
}

static void test_bad_shapes(void)
{
    char err[LM_ERR_BUF] = "";
    char **queries = NULL;
    size_t count = 0;
    const char *bad[] = {
        "[\"x\"]",          /* no list */
        "[\"x\",{}]",       /* list is not an array */
        "{\"a\":1}",        /* root is not an array */
        "not json",         /* parse error */
    };
    size_t i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        err[0] = '\0';
        queries = NULL;
        count = 0;
        CHECK(lm_suggest_parse_queries(bad[i], strlen(bad[i]), &queries,
                                       &count, err) != LM_OK);
        CHECK(queries == NULL);
        CHECK(count == 0);
    }

    CHECK(lm_suggest_parse_queries(NULL, 0, &queries, &count, err) ==
          LM_ERR_INVALID_ARG);
}

static void test_worker_empty(void)
{
    lm_innertube_config cfg;
    lm_suggest *suggest = NULL;
    lm_suggest_result result;
    char err[LM_ERR_BUF] = "";
    struct timespec pause = {0, 50000000L};
    int waited;
    int ready = 0;

    lm_suggest_result_init(&result);
    if (lm_innertube_config_init(&cfg) != LM_OK) {
        CHECK(0);
        return;
    }
    if (lm_suggest_open(&suggest, &cfg, err) != LM_OK) {
        (void)fprintf(stderr, "suggest worker: %s\n", err);
        CHECK(0);
        lm_innertube_config_free(&cfg);
        return;
    }
    lm_innertube_config_free(&cfg);

    lm_suggest_query(suggest, "");
    for (waited = 0; waited < 100 && !ready; waited++) {
        ready = lm_suggest_poll(suggest, &result);
        if (!ready) {
            (void)nanosleep(&pause, NULL);
        }
    }
    CHECK(ready);
    CHECK(result.query_count == 0);
    CHECK(result.tracks.count == 0);
    CHECK_STR_EQ(result.query, "");
    lm_suggest_result_free(&result);
    lm_suggest_close(suggest);
}

static void test_live_smoke(void)
{
    const char *enabled = getenv("LM_LIVE_SMOKE");
    lm_innertube_config cfg;
    lm_suggest *suggest = NULL;
    lm_suggest_result result;
    char err[LM_ERR_BUF] = "";
    struct timespec pause = {0, 100000000L};
    int waited;
    int ready = 0;

    if (enabled == NULL || strcmp(enabled, "1") != 0) {
        (void)printf("test_suggest: live smoke skipped (set LM_LIVE_SMOKE=1)\n");
        return;
    }
    lm_suggest_result_init(&result);
    if (lm_innertube_config_init(&cfg) != LM_OK) {
        CHECK(0);
        return;
    }
    if (lm_suggest_open(&suggest, &cfg, err) != LM_OK) {
        (void)fprintf(stderr, "live suggest: %s\n", err);
        CHECK(0);
        lm_innertube_config_free(&cfg);
        return;
    }
    lm_innertube_config_free(&cfg);

    lm_suggest_set_debounce(suggest, 50);
    lm_suggest_query(suggest, "daft punk");
    for (waited = 0; waited < 150 && !ready; waited++) {
        ready = lm_suggest_poll(suggest, &result);
        if (!ready) {
            (void)nanosleep(&pause, NULL);
        }
    }
    CHECK(ready);
    CHECK(result.query_count > 0);
    CHECK(result.tracks.count > 0);
    if (result.query_count > 0) {
        (void)printf("live suggest: %zu related queries, first \"%s\", "
                     "%zu tracks\n",
                     result.query_count, result.queries[0],
                     result.tracks.count);
    }
    lm_suggest_result_free(&result);
    lm_suggest_close(suggest);
}

int main(void)
{
    test_basic();
    test_empty_list();
    test_skips_non_strings();
    test_limit();
    test_bad_shapes();
    test_worker_empty();
    test_live_smoke();
    return TEST_RESULT("test_suggest");
}
