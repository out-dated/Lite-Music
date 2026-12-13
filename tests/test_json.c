/* test_json: path lookups and defensive access on an InnerTube-like body. */
#include <stdlib.h>
#include <string.h>

#include "litemusic/json.h"
#include "test_util.h"

static const char *SAMPLE =
    "{\"responseContext\":{\"visitorData\":\"visitor-123\"},\"contents\":{\"sectionLis"
    "tRenderer\":{\"contents\":[{\"musicShelfRenderer\":{\"contents\":[{\"musicRespon"
    "siveListItemRenderer\":{\"playlistItemData\":{\"videoId\":\"dQw4w9WgXcQ\"},\"fle"
    "xColumns\":[{\"musicResponsiveListItemFlexColumnRenderer\":{\"text\":{\"runs\":"
    "[{\"text\":\"Never Gonna Give You Up\"}]}}},{\"musicResponsiveListItemFlexCol"
    "umnRenderer\":{\"text\":{\"runs\":[{\"text\":\"Rick Astley\"},{\"text\":\" \\u2022 \"}"
    ",{\"text\":\"Whenever You Need Somebody\"}]}}}],\"overlay\":{\"musicItemThumbna"
    "ilOverlayRenderer\":{\"content\":{\"musicThumbnailRenderer\":{\"thumbnail\":{\"t"
    "humbnails\":[{\"url\":\"https://img.example/small.jpg\",\"width\":60},{\"url\":\"h"
    "ttps://img.example/large.jpg\",\"width\":544}]}}}}},\"lengthText\":{\"runs\":[{"
    "\"text\":\"3:33\"}]}}}]}}],\"shelfCount\":2,\"enabled\":true,\"ratio\":0.75}},\"tra"
    "ckingParams\":\"track-me\"}";

static void test_lookup(void)
{
    lm_json json;
    yyjson_val *root;
    yyjson_val *shelf;
    char err[LM_ERR_BUF];

    CHECK(lm_json_parse(&json, SAMPLE, strlen(SAMPLE), 0, err) == LM_OK);
    root = lm_json_root_of(&json);
    CHECK(root != NULL);

    CHECK_STR_EQ(lm_json_get_str(root, "responseContext.visitorData", NULL),
                 "visitor-123");
    shelf = lm_json_get(root,
                        "contents.sectionListRenderer.contents[0]."
                        "musicShelfRenderer.contents");
    CHECK(lm_json_arr_size(shelf) == 1);

    CHECK_STR_EQ(lm_json_get_str(
                     root,
                     "contents.sectionListRenderer.contents[0]."
                     "musicShelfRenderer.contents[0]."
                     "musicResponsiveListItemRenderer.playlistItemData.videoId",
                     NULL),
                 "dQw4w9WgXcQ");
    CHECK_STR_EQ(lm_json_get_str(
                     root,
                     "contents.sectionListRenderer.contents[0]."
                     "musicShelfRenderer.contents[0]."
                     "musicResponsiveListItemRenderer.flexColumns[0]."
                     "musicResponsiveListItemFlexColumnRenderer.text.runs[0].text",
                     NULL),
                 "Never Gonna Give You Up");
    CHECK_STR_EQ(lm_json_get_str(
                     root,
                     "contents.sectionListRenderer.contents[0]."
                     "musicShelfRenderer.contents[0]."
                     "musicResponsiveListItemRenderer.overlay."
                     "musicItemThumbnailOverlayRenderer.content."
                     "musicThumbnailRenderer.thumbnail.thumbnails[1].url",
                     NULL),
                 "https://img.example/large.jpg");

    CHECK(lm_json_get_i64(root, "contents.sectionListRenderer.shelfCount", -1) == 2);
    CHECK(lm_json_get_double(root, "contents.sectionListRenderer.ratio", -1) == 0.75);
    CHECK(lm_json_get_bool(root, "contents.sectionListRenderer.enabled", false) == true);

    /* missing and wrong-typed paths fall back to the default */
    CHECK_STR_EQ(lm_json_get_str(root, "no.such.path", "fallback"), "fallback");
    CHECK(lm_json_get_str(root, "contents.sectionListRenderer", "x") != NULL);
    CHECK_STR_EQ(lm_json_get_str(root, "contents.sectionListRenderer", "x"), "x");
    CHECK(lm_json_get_i64(root, "contents.sectionListRenderer.shelfCount.zero", 7) == 7);
    CHECK(lm_json_get_i64(root, "contents.sectionListRenderer.contents[9]", 7) == 7);
    CHECK(lm_json_get(root, "contents..bad") == NULL);
    CHECK(lm_json_get(root, "contents[0") == NULL);
    CHECK(lm_json_get(root, "contents.sectionListRenderer.contents[x]") == NULL);

    /* string to number coercion, as used for duration text later */
    {
        lm_json coerced;
        CHECK(lm_json_parse(&coerced, "{\"n\":\"230000\"}", 14, 0, err) == LM_OK);
        CHECK(lm_json_get_i64(lm_json_root_of(&coerced), "n", -1) == 230000);
        lm_json_free(&coerced);
    }

    {
        char *dup = lm_json_dup_str(root, "trackingParams", err);
        CHECK(dup != NULL);
        CHECK_STR_EQ(dup, "track-me");
        free(dup);
        CHECK(lm_json_dup_str(root, "missing", err) == NULL);
        CHECK(err[0] != '\0');
    }
    lm_json_free(&json);
    CHECK(json.doc == NULL);
}

static void test_bad_input(void)
{
    lm_json json;
    char err[LM_ERR_BUF];

    CHECK(lm_json_parse(&json, "{\"a\":", 5, 0, err) == LM_ERR_PARSE);
    CHECK(err[0] != '\0');
    CHECK(json.doc == NULL);
    lm_json_free(&json);

    CHECK(lm_json_parse(&json, "", 0, 0, err) == LM_ERR_PARSE);
    CHECK(lm_json_parse(NULL, "{}", 2, 0, err) == LM_ERR_INVALID_ARG);
}

/* Accept a few common InnerTube quirks (comments / trailing commas). */
static void test_lenient_flags(void)
{
    lm_json json;
    char err[LM_ERR_BUF];
    const char *text = "{\"a\":1,/*note*/}";

    CHECK(lm_json_parse(&json, text, strlen(text),
                        YYJSON_READ_ALLOW_COMMENTS |
                            YYJSON_READ_ALLOW_TRAILING_COMMAS,
                        err) == LM_OK);
    if (json.doc != NULL) {
        lm_json_free(&json);
    }
    CHECK(lm_json_parse(&json, text, strlen(text), 0, err) == LM_ERR_PARSE);
}

int main(void)
{
    test_lookup();
    test_bad_input();
    test_lenient_flags();
    return TEST_RESULT("test_json");
}
