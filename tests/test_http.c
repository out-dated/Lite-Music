/* test_http: session lifecycle, argument checks and transport errors.
 * Set LM_LIVE_SMOKE=1 to also fetch https://example.com over the network. */
#include <stdlib.h>
#include <string.h>

#include "litemusic/http.h"
#include "test_util.h"

static void test_invalid_calls(void)
{
    lm_http *http = NULL;
    lm_http_response response;
    char err[LM_ERR_BUF];
    const char *headers[] = {"X-Test: 1", NULL};

    CHECK(lm_http_open(NULL, 0, 0, err) == LM_ERR_INVALID_ARG);

    CHECK(lm_http_open(&http, 5000, 1024 * 1024, err) == LM_OK);
    CHECK(http != NULL);

    lm_http_response_init(&response);
    err[0] = '\0';
    CHECK(lm_http_get(http, "ftp://example.com/file", NULL, &response, err) ==
          LM_ERR_INVALID_ARG);
    CHECK(response.body == NULL);
    lm_http_response_free(&response);

    err[0] = '\0';
    CHECK(lm_http_get(http, NULL, headers, &response, err) == LM_ERR_INVALID_ARG);
    CHECK(err[0] != '\0');
    lm_http_response_free(&response);

    lm_http_close(http);
    lm_http_close(NULL); /* must be a no-op */
}

static void test_transport_error(void)
{
    lm_http *http = NULL;
    lm_http_response response;
    char err[LM_ERR_BUF];
    lm_status status;

    err[0] = '\0';
    CHECK(lm_http_open(&http, 2000, 64 * 1024, err) == LM_OK);
    lm_http_response_init(&response);
    /* Nothing listens on port 9 ("discard"): a fast connection refusal. */
    status = lm_http_get(http, "http://127.0.0.1:9/", NULL, &response, err);
    CHECK(status == LM_ERR_NETWORK);
    CHECK(err[0] != '\0');
    CHECK(response.body == NULL);
    CHECK(response.status == 0);
    lm_http_response_free(&response);
    lm_http_close(http);
}

static void test_live_smoke(void)
{
    lm_http *http = NULL;
    lm_http_response response;
    char err[LM_ERR_BUF];

    lm_http_response_init(&response);
    CHECK(lm_http_open(&http, 15000, 1024 * 1024, err) == LM_OK);
    if (http == NULL) {
        return;
    }
    if (lm_http_get(http, "https://example.com/", NULL, &response, err) != LM_OK) {
        CHECK(0);
    } else {
        CHECK(response.status == 200);
        CHECK(response.len > 0);
        CHECK(response.body != NULL);
        CHECK(strstr(response.body, "<html") != NULL);
    }
    lm_http_response_free(&response);
    lm_http_close(http);
}

int main(void)
{
    test_invalid_calls();
    test_transport_error();
    if (getenv("LM_LIVE_SMOKE") != NULL) {
        test_live_smoke();
    } else {
        (void)printf("test_http: live smoke skipped (set LM_LIVE_SMOKE=1)\n");
    }
    return TEST_RESULT("test_http");
}
