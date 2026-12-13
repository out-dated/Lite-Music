/* test_core: data structs, ownership helpers and queue behaviour. */
#include <stdlib.h>
#include <string.h>

#include "litemusic/innertube_config.h"
#include "litemusic/player_state.h"
#include "litemusic/queue.h"
#include "litemusic/track.h"
#include "test_util.h"

static void fill_track(lm_track *track, const char *id)
{
    lm_track_init(track);
    CHECK(lm_track_set_video_id(track, id) == 0);
    CHECK(lm_track_set_title(track, "Title") == 0);
    CHECK(lm_track_set_artists(track, "Artist") == 0);
    track->duration_ms = 123000;
}

static void test_track(void)
{
    lm_track a;
    lm_track b;

    fill_track(&a, "vid-1");
    CHECK(lm_track_is_valid(&a));
    lm_track_init(&b);
    CHECK(lm_track_copy(&b, &a) == 0);
    CHECK_STR_EQ(b.video_id, "vid-1");
    CHECK(b.video_id != a.video_id); /* deep copy, not shared */
    lm_track_free(&a);
    CHECK(b.title != NULL);
    CHECK(b.duration_ms == 123000);
    lm_track_free(&b);
    CHECK(b.video_id == NULL);
    CHECK(!lm_track_is_valid(&b));
}

static void test_queue(void)
{
    lm_queue queue;
    lm_track track;
    lm_track moved;
    int i;

    lm_queue_init(&queue);
    CHECK(lm_queue_is_empty(&queue));
    for (i = 0; i < 10; i++) {
        char id[16];
        (void)snprintf(id, sizeof(id), "v%d", i);
        fill_track(&track, id);
        CHECK(lm_queue_push_owned(&queue, &track) == 0);
        CHECK(track.video_id == NULL); /* ownership moved */
    }
    CHECK(queue.count == 10);
    CHECK_STR_EQ(lm_queue_at(&queue, 3)->video_id, "v3");
    CHECK(lm_queue_at(&queue, 10) == NULL);
    CHECK(lm_queue_next_index(&queue, 9) == 0);
    CHECK(lm_queue_prev_index(&queue, 0) == 9);
    CHECK(lm_queue_next_index(&queue, 0) == 1);

    lm_track_init(&moved);
    CHECK(lm_queue_pop_owned(&queue, 0, &moved) == 0);
    CHECK_STR_EQ(moved.video_id, "v0");
    CHECK(queue.count == 9);
    CHECK_STR_EQ(lm_queue_at(&queue, 0)->video_id, "v1");
    lm_track_free(&moved);

    CHECK(lm_queue_remove(&queue, 4) == 0);
    CHECK(queue.count == 8);
    CHECK(lm_queue_remove(&queue, 99) != 0);

    fill_track(&track, "copy");
    CHECK(lm_queue_push_copy(&queue, &track) == 0);
    lm_track_free(&track);
    CHECK(queue.count == 9);

    lm_queue_clear(&queue);
    CHECK(queue.count == 0);
    CHECK(queue.capacity > 0); /* capacity reused, not freed */
    fill_track(&track, "after-clear");
    CHECK(lm_queue_push_owned(&queue, &track) == 0);
    CHECK(queue.count == 1);
    lm_queue_free(&queue);
    CHECK(queue.items == NULL);
}

static void test_player_state(void)
{
    lm_player_state state;
    lm_track track;

    lm_player_state_init(&state);
    CHECK(state.status == LM_PLAYBACK_IDLE);
    CHECK(state.volume == 100);

    fill_track(&track, "play-1");
    CHECK(lm_player_state_set_track(&state, &track) == 0);
    CHECK(state.duration_ms == 123000);
    lm_track_free(&track);

    lm_player_state_set_volume(&state, 150);
    CHECK(state.volume == 100);
    lm_player_state_set_volume(&state, -5);
    CHECK(state.volume == 0);

    lm_player_state_set_position(&state, 999999);
    CHECK(state.position_ms == 123000);
    lm_player_state_set_position(&state, -1);
    CHECK(state.position_ms == 0);

    lm_player_state_set_error(&state, "stream failed");
    CHECK(state.status == LM_PLAYBACK_ERROR);
    CHECK_STR_EQ(state.error, "stream failed");
    lm_player_state_set_status(&state, LM_PLAYBACK_PLAYING);
    CHECK(state.error[0] == '\0');
    lm_player_state_free(&state);
    CHECK(state.current_track.video_id == NULL);
}

static void test_config(void)
{
    lm_innertube_config cfg;
    lm_innertube_config copy;
    char err[LM_ERR_BUF];

    CHECK(lm_innertube_config_init(&cfg) == LM_OK);
    CHECK(lm_innertube_config_validate(&cfg, err) == LM_OK);
    CHECK_STR_EQ(cfg.client_name, "ANDROID_MUSIC");
    CHECK(cfg.api_key != NULL && cfg.api_key[0] != '\0');
    CHECK_STR_EQ(cfg.os_name, "Android");
    CHECK(cfg.os_version != NULL);
    CHECK(cfg.android_sdk_version > 0);
    CHECK(strstr(cfg.user_agent, "Android") != NULL);

    CHECK(lm_innertube_config_copy(&copy, &cfg) == LM_OK);
    CHECK(copy.client_version != cfg.client_version);
    CHECK(copy.max_body_bytes == cfg.max_body_bytes);

    free(copy.hl);
    copy.hl = NULL;
    CHECK(lm_innertube_config_validate(&copy, err) == LM_ERR_INVALID_ARG);
    CHECK(err[0] != '\0');

    /* An Android client needs OS fields; a web-style client does not. */
    lm_innertube_config_free(&copy);
    CHECK(lm_innertube_config_init(&copy) == LM_OK);
    free(copy.os_name);
    copy.os_name = NULL;
    CHECK(lm_innertube_config_validate(&copy, err) == LM_ERR_INVALID_ARG);
    copy.android_sdk_version = 0;
    CHECK(lm_innertube_config_validate(&copy, err) == LM_OK);

    lm_innertube_config_free(&copy);
    lm_innertube_config_free(&cfg);
    CHECK(cfg.client_name == NULL);
}

int main(void)
{
    test_track();
    test_queue();
    test_player_state();
    test_config();
    return TEST_RESULT("test_core");
}
