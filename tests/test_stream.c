/* test_stream: player response parsing and format choice, no network. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "litemusic/stream_resolver.h"
#include "test_util.h"

#ifndef LM_FIXTURE_DIR
#define LM_FIXTURE_DIR "tests/fixtures"
#endif

static char *read_fixture(const char *name, size_t *out_len)
{
    char path[1024];
    FILE *file;
    long size;
    char *data;

    (void)snprintf(path, sizeof(path), "%s/%s", LM_FIXTURE_DIR, name);
    file = fopen(path, "rb");
    if (file == NULL) {
        (void)fprintf(stderr, "cannot open fixture: %s\n", path);
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    size = ftell(file);
    if (size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    data = malloc((size_t)size + 1);
    if (data == NULL) {
        fclose(file);
        return NULL;
    }
    if (fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    data[size] = '\0';
    *out_len = (size_t)size;
    return data;
}

static void test_player_fixture(void)
{
    char err[LM_ERR_BUF];
    char *json;
    size_t len = 0;
    lm_stream stream;

    err[0] = '\0';
    json = read_fixture("player_audio.json", &len);
    CHECK(json != NULL);
    if (json == NULL) {
        return;
    }
    lm_stream_init(&stream);
    CHECK(lm_stream_parse_player(json, len, &stream, err) == LM_OK);
    CHECK(stream.url != NULL);
    if (stream.url != NULL) {
        CHECK(strstr(stream.url, "itag=140") != NULL);
        CHECK(strncmp(stream.url, "https://", 8) == 0);
    }
    CHECK_STR_EQ(stream.mime_type, "audio/mp4; codecs=\"mp4a.40.2\"");
    CHECK(stream.itag == 140);
    CHECK(stream.bitrate == 129000);
    CHECK(stream.expires_at_unix_ms > (int64_t)time(NULL) * 1000);

    {
        lm_stream copy;
        lm_stream_init(&copy);
        CHECK(lm_stream_copy(&copy, &stream) == LM_OK);
        CHECK(copy.url != stream.url);
        CHECK_STR_EQ(copy.url, stream.url);
        lm_stream_free(&copy);
    }
    lm_stream_free(&stream);
    CHECK(stream.url == NULL);
    free(json);
}

static void test_webm_only(void)
{
    const char *json =
        "{\"playabilityStatus\":{\"status\":\"OK\"},"
        "\"streamingData\":{\"adaptiveFormats\":["
        "{\"itag\":249,\"mimeType\":\"audio/webm; codecs=\\\"opus\\\"\","
        "\"bitrate\":50000,\"url\":\"https://rr/a?itag=249\"},"
        "{\"itag\":251,\"mimeType\":\"audio/webm; codecs=\\\"opus\\\"\","
        "\"bitrate\":130000,\"url\":\"https://rr/a?itag=251\"}]}}";
    char err[LM_ERR_BUF];
    lm_stream stream;

    lm_stream_init(&stream);
    CHECK(lm_stream_parse_player(json, strlen(json), &stream, err) == LM_OK);
    CHECK(stream.itag == 251);
    CHECK(strstr(stream.url, "itag=251") != NULL);
    lm_stream_free(&stream);
}

static void test_errors(void)
{
    char err[LM_ERR_BUF];
    lm_stream stream;
    const char *cipher_only =
        "{\"playabilityStatus\":{\"status\":\"OK\"},"
        "\"streamingData\":{\"adaptiveFormats\":["
        "{\"itag\":140,\"mimeType\":\"audio/mp4\","
        "\"signatureCipher\":\"s=abc&url=https%3A%2F%2Frr\"}]}}";
    const char *login_required =
        "{\"playabilityStatus\":{\"status\":\"LOGIN_REQUIRED\","
        "\"reason\":\"Please sign in\"}}";
    const char *api_error = "{\"error\":{\"code\":403,\"message\":\"Forbidden\"}}";
    const char *no_streams = "{\"playabilityStatus\":{\"status\":\"OK\"}}";

    lm_stream_init(&stream);
    err[0] = '\0';
    CHECK(lm_stream_parse_player(cipher_only, strlen(cipher_only), &stream,
                                 err) == LM_ERR_UNSUPPORTED);
    CHECK(strstr(err, "signatureCipher") != NULL);

    err[0] = '\0';
    CHECK(lm_stream_parse_player(login_required, strlen(login_required),
                                 &stream, err) == LM_ERR_UNSUPPORTED);
    CHECK(strstr(err, "LOGIN_REQUIRED") != NULL);
    CHECK(strstr(err, "Please sign in") != NULL);

    CHECK(lm_stream_parse_player(api_error, strlen(api_error), &stream, err) ==
          LM_ERR_HTTP);
    CHECK(lm_stream_parse_player(no_streams, strlen(no_streams), &stream, err) ==
          LM_ERR_NOT_FOUND);
    CHECK(lm_stream_parse_player("not json", 8, &stream, err) == LM_ERR_PARSE);
    CHECK(lm_stream_parse_player(NULL, 0, &stream, err) == LM_ERR_INVALID_ARG);
    CHECK(stream.url == NULL);
}

static void test_resolver_wrap(void)
{
    lm_stream_resolver resolver;
    lm_innertube_config cfg;
    char err[LM_ERR_BUF];

    CHECK(lm_stream_resolver_innertube_open(NULL, NULL, err) ==
          LM_ERR_INVALID_ARG);

    CHECK(lm_innertube_config_init_vr(&cfg) == LM_OK);
    CHECK_STR_EQ(cfg.client_name, "ANDROID_VR");
    CHECK_STR_EQ(cfg.device_model, "Quest 3");
    CHECK(lm_innertube_config_validate(&cfg, err) == LM_OK);
    lm_innertube_config_free(&cfg);

    /* The resolver itself needs the network; the factory is checked here
     * and the live call is done by the CLI. */
    (void)resolver;
}

int main(void)
{
    test_player_fixture();
    test_webm_only();
    test_errors();
    test_resolver_wrap();
    return TEST_RESULT("test_stream");
}
