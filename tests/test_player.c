/* test_player: queue control, engine commands and end-of-track advance. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/player.h"
#include "test_util.h"

typedef struct mock_engine {
    int load_calls;
    int play_calls;
    int pause_calls;
    int seek_calls;
    int volume;
    int64_t position;
    int64_t duration;
    char last_url[512];
    char last_property[256];
    lm_engine_listener listener;
    int has_listener;
} mock_engine;

static lm_status mock_load(void *impl, const char *url, int64_t start_ms,
                           char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;

    (void)start_ms;
    (void)err;
    mock->load_calls++;
    (void)snprintf(mock->last_url, sizeof(mock->last_url), "%s", url);
    return LM_OK;
}

static lm_status mock_play(void *impl, char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;
    (void)err;
    mock->play_calls++;
    return LM_OK;
}

static lm_status mock_pause(void *impl, char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;
    (void)err;
    mock->pause_calls++;
    return LM_OK;
}

static lm_status mock_seek(void *impl, int64_t position_ms,
                           char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;
    (void)err;
    mock->seek_calls++;
    mock->position = position_ms;
    return LM_OK;
}

static lm_status mock_set_volume(void *impl, int volume, char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;
    (void)err;
    mock->volume = volume;
    return LM_OK;
}

static lm_status mock_get_time(void *impl, int64_t *position_ms,
                               int64_t *duration_ms)
{
    mock_engine *mock = impl;

    if (position_ms != NULL) {
        *position_ms = mock->position;
    }
    if (duration_ms != NULL) {
        *duration_ms = mock->duration;
    }
    return LM_OK;
}

static void mock_set_listener(void *impl, const lm_engine_listener *listener)
{
    mock_engine *mock = impl;

    if (listener == NULL) {
        mock->has_listener = 0;
        memset(&mock->listener, 0, sizeof(mock->listener));
    } else {
        mock->listener = *listener;
        mock->has_listener = 1;
    }
}

static lm_status mock_set_property(void *impl, const char *name,
                                   const char *value, char err[LM_ERR_BUF])
{
    mock_engine *mock = impl;
    (void)err;
    (void)snprintf(mock->last_property, sizeof(mock->last_property), "%s=%s",
                   name, value);
    return LM_OK;
}

static void mock_destroy(void *impl)
{
    free(impl);
}

static const lm_player_engine_ops mock_ops = {
    mock_load,         mock_play,        mock_pause,
    mock_seek,         mock_set_volume,  mock_get_time,
    mock_set_listener, mock_set_property, mock_destroy
};

typedef struct mock_resolver {
    int calls;
    int fail;
} mock_resolver;

static lm_status mock_resolve(void *impl, const lm_track *track,
                              lm_stream *out, char err[LM_ERR_BUF])
{
    mock_resolver *mock = impl;

    mock->calls++;
    if (mock->fail) {
        lm_err_set(err, "mock resolver failure");
        return LM_ERR_NETWORK;
    }
    lm_stream_init(out);
    out->url = malloc(strlen(track->video_id) + 8);
    if (out->url == NULL) {
        lm_err_set(err, "out of memory");
        return LM_ERR_NOMEM;
    }
    (void)sprintf(out->url, "mock://%s", track->video_id);
    out->mime_type = malloc(14);
    if (out->mime_type != NULL) {
        (void)memcpy(out->mime_type, "audio/mp4", 10);
    }
    out->expires_at_unix_ms = 0;
    return LM_OK;
}

static void mock_resolve_destroy(void *impl)
{
    (void)impl;
}

static const lm_stream_resolver_ops mock_resolver_ops = {
    mock_resolve, mock_resolve_destroy
};

static void fill_track(lm_track *track, const char *id, int64_t duration_ms)
{
    lm_track_init(track);
    CHECK(lm_track_set_video_id(track, id) == 0);
    CHECK(lm_track_set_title(track, id) == 0);
    track->duration_ms = duration_ms;
}

typedef struct fixture {
    mock_engine *engine;
    mock_resolver *resolver_impl;
    lm_stream_resolver resolver;
    lm_player_engine *wrapped;
    lm_player *player;
} fixture;

static int fixture_init(fixture *fx)
{
    char err[LM_ERR_BUF];
    mock_engine *engine = calloc(1, sizeof(*engine));
    mock_resolver *resolver = calloc(1, sizeof(*resolver));

    if (engine == NULL || resolver == NULL) {
        free(engine);
        free(resolver);
        return -1;
    }
    engine->volume = 100;
    if (lm_player_engine_wrap(&fx->wrapped, &mock_ops, engine, err) != LM_OK) {
        free(engine);
        free(resolver);
        return -1;
    }
    fx->engine = engine;
    fx->resolver_impl = resolver;
    fx->resolver.ops = &mock_resolver_ops;
    fx->resolver.impl = resolver;
    if (lm_player_create(&fx->player, fx->wrapped, &fx->resolver, err) !=
        LM_OK) {
        lm_player_engine_free(fx->wrapped);
        free(resolver);
        return -1;
    }
    return 0;
}

static void fixture_free(fixture *fx)
{
    /* Engine first: it owns the only callback path into the player. */
    lm_player_engine_free(fx->wrapped);
    lm_player_destroy(fx->player);
    free(fx->resolver_impl);
}

static void load_three_tracks(lm_player *player)
{
    lm_queue queue;
    lm_track track;
    char err[LM_ERR_BUF];

    lm_queue_init(&queue);
    fill_track(&track, "aaa", 180000);
    CHECK(lm_queue_push_owned(&queue, &track) == 0);
    fill_track(&track, "bbb", 200000);
    CHECK(lm_queue_push_owned(&queue, &track) == 0);
    fill_track(&track, "ccc", 220000);
    CHECK(lm_queue_push_owned(&queue, &track) == 0);
    CHECK(lm_player_set_queue(player, &queue, err) == LM_OK);
    lm_queue_free(&queue);
}

static void test_playback_controls(void)
{
    fixture fx;
    lm_player_state state;
    char err[LM_ERR_BUF];
    size_t index = 99;
    size_t count = 0;

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    load_three_tracks(fx.player);
    lm_player_state_init(&state);
    CHECK(lm_player_snapshot(fx.player, &state, &index, &count, err) == LM_OK);
    CHECK(count == 3);
    CHECK(state.status == LM_PLAYBACK_IDLE);
    CHECK(state.volume == 100);

    CHECK(lm_player_play_index(fx.player, 0, err) == LM_OK);
    CHECK(fx.engine->load_calls == 1);
    CHECK(fx.engine->play_calls == 1);
    CHECK_STR_EQ(fx.engine->last_url, "mock://aaa");
    CHECK(lm_player_snapshot(fx.player, &state, &index, &count, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_PLAYING);
    CHECK(index == 0);
    CHECK_STR_EQ(state.current_track.video_id, "aaa");
    CHECK(state.duration_ms == 180000);

    /* position updates from the engine */
    fx.engine->position = 42000;
    fx.engine->duration = 180000;
    lm_player_tick(fx.player);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.position_ms == 42000);

    CHECK(lm_player_seek(fx.player, 10000, err) == LM_OK);
    CHECK(fx.engine->seek_calls == 1);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.position_ms == 10000);

    CHECK(lm_player_seek(fx.player, 999999, err) == LM_OK);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.position_ms == 180000);

    CHECK(lm_player_set_volume(fx.player, 150, err) == LM_OK);
    CHECK(fx.engine->volume == 100);
    CHECK(lm_player_set_volume(fx.player, 55, err) == LM_OK);
    CHECK(fx.engine->volume == 55);

    CHECK(lm_player_pause(fx.player, err) == LM_OK);
    CHECK(fx.engine->pause_calls == 1);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_PAUSED);
    CHECK(lm_player_toggle(fx.player, err) == LM_OK);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_PLAYING);

    CHECK(lm_player_stop(fx.player, err) == LM_OK);
    CHECK(fx.engine->pause_calls == 2);
    CHECK(fx.engine->seek_calls == 3); /* seek back to 0, not just pause */
    CHECK(fx.engine->position == 0);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_STOPPED);
    CHECK(state.position_ms == 0);

    lm_player_state_free(&state);
    fixture_free(&fx);
}

static void test_advance_and_end(void)
{
    fixture fx;
    lm_player_state state;
    char err[LM_ERR_BUF];
    size_t index = 0;

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    load_three_tracks(fx.player);
    lm_player_state_init(&state);
    CHECK(lm_player_play_index(fx.player, 0, err) == LM_OK);
    fx.engine->duration = 180000;
    fx.engine->position = 180000;

    /* Natural end moves to the next track. */
    fx.engine->listener.on_event(fx.engine->listener.userdata,
                                 LM_ENGINE_EVENT_ENDED, NULL);
    lm_player_tick(fx.player);
    CHECK(lm_player_snapshot(fx.player, &state, &index, NULL, err) == LM_OK);
    CHECK(index == 1);
    CHECK_STR_EQ(fx.engine->last_url, "mock://bbb");
    CHECK(state.status == LM_PLAYBACK_PLAYING);

    /* next wraps from the last track to the first. */
    CHECK(lm_player_play_index(fx.player, 2, err) == LM_OK);
    CHECK(lm_player_next(fx.player, err) == LM_OK);
    CHECK(lm_player_snapshot(fx.player, &state, &index, NULL, err) == LM_OK);
    CHECK(index == 0);

    /* prev from track 0 wraps to the last track. */
    CHECK(lm_player_prev(fx.player, err) == LM_OK);
    CHECK(lm_player_snapshot(fx.player, &state, &index, NULL, err) == LM_OK);
    CHECK(index == 2);

    /* A natural end on the last track stops instead of wrapping. */
    fx.engine->listener.on_event(fx.engine->listener.userdata,
                                 LM_ENGINE_EVENT_ENDED, NULL);
    lm_player_tick(fx.player);
    CHECK(lm_player_snapshot(fx.player, &state, &index, NULL, err) == LM_OK);
    CHECK(index == 2);
    CHECK(state.status == LM_PLAYBACK_STOPPED);
    CHECK(state.position_ms == state.duration_ms);

    lm_player_state_free(&state);
    fixture_free(&fx);
}

static void test_resolve_failure(void)
{
    fixture fx;
    lm_player_state state;
    char err[LM_ERR_BUF];

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    load_three_tracks(fx.player);
    fx.resolver_impl->fail = 1;
    lm_player_state_init(&state);

    CHECK(lm_player_play_index(fx.player, 0, err) == LM_ERR_NETWORK);
    CHECK(fx.resolver_impl->calls == 2); /* one retry */
    CHECK(strstr(err, "mock resolver failure") != NULL);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_ERROR);
    CHECK(strstr(state.error, "mock resolver failure") != NULL);
    CHECK(fx.engine->load_calls == 0);

    lm_player_state_free(&state);
    fixture_free(&fx);
}

static void test_empty_queue(void)
{
    fixture fx;
    lm_queue empty;
    lm_player_state state;
    char err[LM_ERR_BUF];

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    lm_queue_init(&empty);
    CHECK(lm_player_set_queue(fx.player, &empty, err) == LM_OK);
    lm_queue_free(&empty);
    lm_player_state_init(&state);
    CHECK(lm_player_play(fx.player, err) == LM_ERR_STATE);
    CHECK(lm_player_next(fx.player, err) == LM_ERR_STATE);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_IDLE);
    lm_player_state_free(&state);
    fixture_free(&fx);
}

static void test_engine_error_event(void)
{
    fixture fx;
    lm_player_state state;
    char err[LM_ERR_BUF];

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    load_three_tracks(fx.player);
    lm_player_state_init(&state);
    CHECK(lm_player_play_index(fx.player, 0, err) == LM_OK);
    fx.engine->listener.on_event(fx.engine->listener.userdata,
                                 LM_ENGINE_EVENT_ERROR,
                                 "decoder stopped");
    lm_player_tick(fx.player);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_ERROR);
    CHECK_STR_EQ(state.error, "decoder stopped");
    lm_player_state_free(&state);
    fixture_free(&fx);
}

static void test_set_queue_clears_pending(void)
{
    fixture fx;
    lm_player_state state;
    lm_queue queue;
    lm_track track;
    char err[LM_ERR_BUF];

    if (fixture_init(&fx) != 0) {
        CHECK(0);
        return;
    }
    load_three_tracks(fx.player);
    lm_player_state_init(&state);
    CHECK(lm_player_play_index(fx.player, 0, err) == LM_OK);

    /* The engine reports the end, but the UI replaces the queue before the
     * next tick. The stale event must not start a track in the new queue. */
    fx.engine->listener.on_event(fx.engine->listener.userdata,
                                 LM_ENGINE_EVENT_ENDED, NULL);
    lm_queue_init(&queue);
    fill_track(&track, "zzz", 1000);
    CHECK(lm_queue_push_owned(&queue, &track) == 0);
    CHECK(lm_player_set_queue(fx.player, &queue, err) == LM_OK);
    lm_queue_free(&queue);

    lm_player_tick(fx.player);
    CHECK(lm_player_snapshot(fx.player, &state, NULL, NULL, err) == LM_OK);
    CHECK(state.status == LM_PLAYBACK_IDLE);
    CHECK(state.current_track.video_id == NULL);
    lm_player_state_free(&state);
    fixture_free(&fx);
}

int main(void)
{
    test_playback_controls();
    test_advance_and_end();
    test_resolve_failure();
    test_empty_queue();
    test_engine_error_event();
    test_set_queue_clears_pending();
    return TEST_RESULT("test_player");
}
