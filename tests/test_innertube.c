/* test_innertube: replay saved InnerTube responses, no network needed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/innertube.h"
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

static void test_search_fixture(void)
{
    char err[LM_ERR_BUF];
    char *json;
    size_t len = 0;
    lm_queue results;
    char *continuation = NULL;

    err[0] = '\0';
    json = read_fixture("search_songs.json", &len);
    CHECK(json != NULL);
    if (json == NULL) {
        return;
    }
    lm_queue_init(&results);
    CHECK(lm_innertube_parse_search(json, len, &results, &continuation, err) == LM_OK);
    CHECK(results.count == 4);
    if (results.count > 0) {
        const lm_track *first = lm_queue_at(&results, 0);
        CHECK_STR_EQ(first->video_id, "lYBUbBu4W08");
        CHECK_STR_EQ(first->title, "Never Gonna Give You Up");
        CHECK_STR_EQ(first->artists, "Rick Astley");
        CHECK(first->duration_ms == 214000);
        CHECK(first->thumbnail_url != NULL);
        if (first->thumbnail_url != NULL) {
            CHECK(strstr(first->thumbnail_url, "googleusercontent.com") != NULL);
        }
    }
    CHECK(continuation != NULL);
    if (continuation != NULL) {
        CHECK(continuation[0] != '\0');
    }
    free(continuation);
    lm_queue_free(&results);
    free(json);
}

static void test_search_continuation_fixture(void)
{
    char err[LM_ERR_BUF];
    char *json;
    size_t len = 0;
    lm_queue results;
    char *continuation = NULL;

    json = read_fixture("search_songs_page2.json", &len);
    CHECK(json != NULL);
    if (json == NULL) {
        return;
    }
    lm_queue_init(&results);
    CHECK(lm_innertube_parse_search(json, len, &results, &continuation, err) == LM_OK);
    CHECK(results.count == 2);
    if (results.count == 2) {
        CHECK_STR_EQ(lm_queue_at(&results, 0)->video_id, "wl2HJ3bTYM0");
        CHECK_STR_EQ(lm_queue_at(&results, 0)->title, "Waiting On You");
    }
    CHECK(continuation != NULL);
    free(continuation);
    lm_queue_free(&results);
    free(json);
}

static void test_queue_fixture(void)
{
    char err[LM_ERR_BUF];
    char *json;
    size_t len = 0;
    lm_queue queue;

    json = read_fixture("watch_queue.json", &len);
    CHECK(json != NULL);
    if (json == NULL) {
        return;
    }
    lm_queue_init(&queue);
    CHECK(lm_innertube_parse_watch_queue(json, len, &queue, err) == LM_OK);
    CHECK(queue.count == 4);
    if (queue.count > 0) {
        CHECK_STR_EQ(lm_queue_at(&queue, 0)->video_id, "dQw4w9WgXcQ");
        CHECK_STR_EQ(lm_queue_at(&queue, 0)->title, "Never Gonna Give You Up");
        CHECK_STR_EQ(lm_queue_at(&queue, 0)->artists, "Rick Astley");
        CHECK(lm_queue_at(&queue, 0)->duration_ms == 214000);
    }
    if (queue.count > 1) {
        CHECK_STR_EQ(lm_queue_at(&queue, 1)->video_id, "BeyEGebJ1l4");
    }
    lm_queue_free(&queue);
    free(json);
}

static void test_browse_fixture(void)
{
    char err[LM_ERR_BUF];
    char *json;
    size_t len = 0;
    lm_browse_info info;
    lm_browse_info copy;

    json = read_fixture("browse_album.json", &len);
    CHECK(json != NULL);
    if (json == NULL) {
        return;
    }
    lm_browse_info_init(&info);
    CHECK(lm_innertube_parse_browse(json, len, &info, err) == LM_OK);
    CHECK_STR_EQ(info.title, "Whenever You Need Somebody");
    CHECK(info.tracks.count == 4);
    if (info.tracks.count > 0) {
        const lm_track *first = lm_queue_at(&info.tracks, 0);
        CHECK_STR_EQ(first->video_id, "dQw4w9WgXcQ");
        CHECK_STR_EQ(first->title, "Never Gonna Give You Up");
        CHECK_STR_EQ(first->artists, "Rick Astley");
        CHECK(first->duration_ms == 214000);
    }

    lm_browse_info_init(&copy);
    CHECK(lm_browse_info_copy(&copy, &info) == LM_OK);
    CHECK(copy.tracks.count == info.tracks.count);
    CHECK(copy.title != info.title);
    CHECK_STR_EQ(copy.title, "Whenever You Need Somebody");
    lm_browse_info_free(&copy);
    lm_browse_info_free(&info);
    free(json);
}

static void test_legacy_responsive(void)
{
    const char *json =
        "{\"contents\":{\"sectionListRenderer\":{\"contents\":["
        "{\"musicShelfRenderer\":{\"contents\":["
        "{\"musicResponsiveListItemRenderer\":{"
        "\"playlistItemData\":{\"videoId\":\"song-a\"},"
        "\"flexColumns\":["
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":["
        "{\"text\":\"Song A\"}]}}},"
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":["
        "{\"text\":\"Artist A\"},{\"text\":\" \\u2022 \"},"
        "{\"text\":\"Album A\"},{\"text\":\" \\u2022 \"},"
        "{\"text\":\"2:05\"}]}}}],"
        "\"lengthText\":{\"simpleText\":\"2:05\"},"
        "\"overlay\":{\"musicItemThumbnailOverlayRenderer\":{\"content\":{"
        "\"musicThumbnailRenderer\":{\"thumbnail\":{\"thumbnails\":["
        "{\"url\":\"https://img/60.jpg\",\"width\":60},"
        "{\"url\":\"https://img/500.jpg\",\"width\":500}]}}}}}}},"
        "{\"musicResponsiveListItemRenderer\":{\"flexColumns\":["
        "{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":["
        "{\"text\":\"No video id\"}]}}}]}}"
        "]}}]}}}";
    char err[LM_ERR_BUF];
    lm_queue results;

    lm_queue_init(&results);
    CHECK(lm_innertube_parse_search(json, strlen(json), &results, NULL, err) == LM_OK);
    CHECK(results.count == 1);
    if (results.count == 1) {
        CHECK_STR_EQ(lm_queue_at(&results, 0)->video_id, "song-a");
        CHECK_STR_EQ(lm_queue_at(&results, 0)->artists, "Artist A");
        CHECK_STR_EQ(lm_queue_at(&results, 0)->album, "Album A");
        CHECK(lm_queue_at(&results, 0)->duration_ms == 125000);
        CHECK_STR_EQ(lm_queue_at(&results, 0)->thumbnail_url, "https://img/500.jpg");
    }
    lm_queue_free(&results);
}

static void test_video_fallback(void)
{
    const char *json =
        "{\"contents\":{\"twoColumnSearchResultsRenderer\":{\"primaryContents\":{"
        "\"sectionListRenderer\":{\"contents\":[{\"itemSectionRenderer\":{"
        "\"contents\":[{\"videoRenderer\":{"
        "\"videoId\":\"vid1\","
        "\"title\":{\"runs\":[{\"text\":\"Video Song\"}]},"
        "\"longBylineText\":{\"runs\":[{\"text\":\"Channel\"}]},"
        "\"lengthText\":{\"simpleText\":\"4:05\"},"
        "\"thumbnail\":{\"thumbnails\":[{\"url\":\"https://i.ytimg/1.jpg\",\"width\":120}]}"
        "}}]}}]}}}}}";
    char err[LM_ERR_BUF];
    lm_queue results;

    lm_queue_init(&results);
    CHECK(lm_innertube_parse_search(json, strlen(json), &results, NULL, err) == LM_OK);
    CHECK(results.count == 1);
    if (results.count == 1) {
        CHECK_STR_EQ(lm_queue_at(&results, 0)->video_id, "vid1");
        CHECK_STR_EQ(lm_queue_at(&results, 0)->title, "Video Song");
        CHECK_STR_EQ(lm_queue_at(&results, 0)->artists, "Channel");
        CHECK(lm_queue_at(&results, 0)->duration_ms == 245000);
    }
    lm_queue_free(&results);
}

static void test_errors(void)
{
    char err[LM_ERR_BUF];
    lm_queue results;
    lm_browse_info info;
    const char *api_error =
        "{\"error\":{\"code\":400,\"message\":\"Invalid value at client_name\"}}";

    lm_queue_init(&results);
    err[0] = '\0';
    CHECK(lm_innertube_parse_search(api_error, strlen(api_error), &results, NULL,
                                    err) == LM_ERR_HTTP);
    CHECK(strstr(err, "Invalid value") != NULL);
    CHECK(results.count == 0);

    err[0] = '\0';
    CHECK(lm_innertube_parse_search("not json", 8, &results, NULL, err) ==
          LM_ERR_PARSE);
    CHECK(err[0] != '\0');

    CHECK(lm_innertube_parse_search("{\"responseContext\":{}}", 21, &results,
                                    NULL, err) == LM_ERR_PARSE);
    CHECK(lm_innertube_parse_search("{\"contents\":{}}", 15, &results, NULL,
                                    err) == LM_OK);
    CHECK(results.count == 0);

    err[0] = '\0';
    CHECK(lm_innertube_parse_watch_queue("{\"contents\":{}}", 15, &results,
                                         err) == LM_ERR_NOT_FOUND);
    CHECK(err[0] != '\0');

    lm_browse_info_init(&info);
    CHECK(lm_innertube_parse_browse(api_error, strlen(api_error), &info, err) ==
          LM_ERR_HTTP);
    CHECK(info.tracks.count == 0);
    lm_browse_info_free(&info);
    lm_queue_free(&results);

    CHECK(lm_innertube_parse_search(NULL, 0, &results, NULL, err) ==
          LM_ERR_INVALID_ARG);
}

int main(void)
{
    test_search_fixture();
    test_search_continuation_fixture();
    test_queue_fixture();
    test_browse_fixture();
    test_legacy_responsive();
    test_video_fallback();
    test_errors();
    return TEST_RESULT("test_innertube");
}
