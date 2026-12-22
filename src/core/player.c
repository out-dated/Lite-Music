#include "litemusic/player.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "litemusic/util.h"

struct lm_player {
    pthread_mutex_t lock;
    lm_player_engine *engine;
    lm_stream_resolver *resolver;
    lm_queue queue;
    size_t current;
    int has_current;
    lm_player_state state;
    lm_stream stream;
    int pending_end;
    int pending_error;
    int retries_done; /* fresh-URL retries after the player failed to load */
    char pending_error_msg[LM_ERR_BUF];
    lm_engine_listener listener; /* registered with the engine, lifetime here */
};

static void player_on_engine_event(void *userdata, lm_engine_event event,
                                   const char *message)
{
    lm_player *player = userdata;

    pthread_mutex_lock(&player->lock);
    if (event == LM_ENGINE_EVENT_ENDED) {
        player->pending_end = 1;
    } else {
        player->pending_error = 1;
        (void)snprintf(player->pending_error_msg,
                       sizeof(player->pending_error_msg), "%s",
                       message != NULL ? message : "playback failed");
    }
    pthread_mutex_unlock(&player->lock);
}

static void player_set_error_locked(lm_player *player, const char *message)
{
    lm_player_state_set_error(&player->state, message);
    player->pending_end = 0;
    player->pending_error = 0;
    player->pending_error_msg[0] = '\0';
}

/* Resolve and load one track. Caller holds the lock. refresh_mode: 0 = use
 * any resolved URL, 1 = drop it and resolve fresh, 2 = resolve fresh with
 * yt-dlp only. */
static lm_status start_track_locked(lm_player *player, size_t index,
                                    int refresh_mode, char err[LM_ERR_BUF])
{
    const lm_track *track = lm_queue_at(&player->queue, index);
    lm_stream stream;
    lm_status status = LM_ERR_STATE;
    char last_err[LM_ERR_BUF];
    int attempt;
    int attempts = refresh_mode != 0 ? 1 : 2;

    if (track == NULL) {
        lm_err_set(err, "track index %zu is out of range", index);
        return LM_ERR_INVALID_ARG;
    }
    last_err[0] = '\0';
    lm_stream_init(&stream);
    lm_player_state_set_status(&player->state, LM_PLAYBACK_LOADING);
    player->state.error[0] = '\0';

    /* One retry for transient resolution failures. */
    for (attempt = 0; attempt < attempts; attempt++) {
        if (refresh_mode == 2) {
            status = lm_stream_resolver_refresh_fallback(
                player->resolver, track, &stream, last_err);
        } else if (refresh_mode == 1) {
            status = lm_stream_resolver_refresh(player->resolver, track,
                                                &stream, last_err);
        } else {
            status = lm_stream_resolver_resolve(player->resolver, track,
                                                &stream, last_err);
        }
        if (status == LM_OK) {
            break;
        }
    }
    if (status != LM_OK) {
        lm_err_set(err, "cannot resolve '%s': %s", track->video_id,
                   last_err);
        player_set_error_locked(player, err);
        lm_stream_free(&stream);
        return status;
    }

    status = lm_player_engine_load(player->engine, stream.url, 0, err);
    if (status == LM_OK) {
        status = lm_player_engine_play(player->engine, err);
    }
    if (status != LM_OK) {
        player_set_error_locked(player, err);
        lm_stream_free(&stream);
        return status;
    }

    lm_stream_free(&player->stream);
    player->stream = stream;
    player->current = index;
    player->has_current = 1;
    lm_player_state_set_status(&player->state, LM_PLAYBACK_PLAYING);
    if (lm_player_state_set_track(&player->state, track) != 0) {
        lm_err_set(err, "cannot copy the current track into the state");
        player_set_error_locked(player, err);
        return LM_ERR_NOMEM;
    }
    lm_player_state_set_volume(&player->state, player->state.volume);
    return LM_OK;
}

lm_status lm_player_create(lm_player **out, lm_player_engine *engine,
                           lm_stream_resolver *resolver, char err[LM_ERR_BUF])
{
    lm_player *player;

    if (out == NULL || engine == NULL || resolver == NULL) {
        lm_err_set(err, "player_create: out, engine or resolver is NULL");
        return LM_ERR_INVALID_ARG;
    }
    *out = NULL;
    player = calloc(1, sizeof(*player));
    if (player == NULL) {
        lm_err_set(err, "player_create: out of memory");
        return LM_ERR_NOMEM;
    }
    if (pthread_mutex_init(&player->lock, NULL) != 0) {
        free(player);
        lm_err_set(err, "player_create: cannot init the lock");
        return LM_ERR_NOMEM;
    }
    player->engine = engine;
    player->resolver = resolver;
    lm_queue_init(&player->queue);
    lm_player_state_init(&player->state);
    lm_stream_init(&player->stream);
    player->listener.on_event = player_on_engine_event;
    player->listener.userdata = player;
    lm_player_engine_set_listener(engine, &player->listener);
    *out = player;
    return LM_OK;
}

void lm_player_destroy(lm_player *player)
{
    if (player == NULL) {
        return;
    }
    /* The caller must have stopped the engine event thread already. */
    lm_queue_free(&player->queue);
    lm_stream_free(&player->stream);
    lm_player_state_free(&player->state);
    pthread_mutex_destroy(&player->lock);
    free(player);
}

lm_status lm_player_replace_queue(lm_player *player, const lm_queue *tracks,
                                  char err[LM_ERR_BUF])
{
    lm_queue copy;
    size_t i;
    size_t keep = 0;

    if (player == NULL || tracks == NULL) {
        lm_err_set(err, "replace_queue: player or tracks is NULL");
        return LM_ERR_INVALID_ARG;
    }
    lm_queue_init(&copy);
    for (i = 0; i < tracks->count; i++) {
        if (lm_queue_push_copy(&copy, &tracks->items[i]) != 0) {
            lm_queue_free(&copy);
            lm_err_set(err, "replace_queue: out of memory");
            return LM_ERR_NOMEM;
        }
    }
    pthread_mutex_lock(&player->lock);
    if (player->has_current &&
        player->state.current_track.video_id != NULL) {
        for (i = 0; i < copy.count; i++) {
            const lm_track *item = lm_queue_at(&copy, i);
            if (item != NULL && item->video_id != NULL &&
                strcmp(item->video_id,
                       player->state.current_track.video_id) == 0) {
                keep = i;
                break;
            }
        }
    } else if (player->current < copy.count) {
        keep = player->current;
    }
    lm_queue_free(&player->queue);
    player->queue = copy;
    player->current = keep;
    pthread_mutex_unlock(&player->lock);
    return LM_OK;
}

lm_status lm_player_set_queue(lm_player *player, const lm_queue *tracks,
                              char err[LM_ERR_BUF])
{
    lm_queue copy;
    size_t i;

    if (player == NULL || tracks == NULL) {
        lm_err_set(err, "set_queue: player or tracks is NULL");
        return LM_ERR_INVALID_ARG;
    }
    lm_queue_init(&copy);
    for (i = 0; i < tracks->count; i++) {
        if (lm_queue_push_copy(&copy, &tracks->items[i]) != 0) {
            lm_queue_free(&copy);
            lm_err_set(err, "set_queue: out of memory");
            return LM_ERR_NOMEM;
        }
    }
    pthread_mutex_lock(&player->lock);
    if (player->state.status == LM_PLAYBACK_PLAYING ||
        player->state.status == LM_PLAYBACK_LOADING) {
        (void)lm_player_engine_pause(player->engine, err);
    }
    lm_queue_free(&player->queue);
    player->queue = copy;
    player->current = 0;
    player->has_current = 0;
    player->pending_end = 0;
    player->pending_error = 0;
    player->pending_error_msg[0] = '\0';
    player->retries_done = 0;
    lm_stream_free(&player->stream);
    lm_player_state_set_track(&player->state, NULL);
    lm_player_state_set_status(&player->state, LM_PLAYBACK_IDLE);
    pthread_mutex_unlock(&player->lock);
    return LM_OK;
}

lm_status lm_player_begin_index(lm_player *player, size_t index,
                                char err[LM_ERR_BUF])
{
    const lm_track *track;

    if (player == NULL) {
        lm_err_set(err, "begin_index: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    track = lm_queue_at(&player->queue, index);
    if (track == NULL) {
        pthread_mutex_unlock(&player->lock);
        lm_err_set(err, "track index %zu is out of range", index);
        return LM_ERR_INVALID_ARG;
    }
    player->retries_done = 0;
    player->pending_end = 0;
    player->pending_error = 0;
    player->pending_error_msg[0] = '\0';
    player->current = index;
    player->has_current = 1;
    player->state.error[0] = '\0';
    lm_player_state_set_status(&player->state, LM_PLAYBACK_LOADING);
    if (lm_player_state_set_track(&player->state, track) != 0) {
        pthread_mutex_unlock(&player->lock);
        lm_err_set(err, "cannot copy the current track into the state");
        return LM_ERR_NOMEM;
    }
    pthread_mutex_unlock(&player->lock);
    return LM_OK;
}

lm_status lm_player_begin_url(lm_player *player, size_t index,
                              const char *video_id, const lm_stream *stream,
                              char err[LM_ERR_BUF])
{
    return lm_player_begin_url_paused(player, index, video_id, stream, -1,
                                      err);
}

lm_status lm_player_begin_url_paused(lm_player *player, size_t index,
                                     const char *video_id,
                                     const lm_stream *stream, int paused,
                                     char err[LM_ERR_BUF])
{
    lm_status status;
    int was_paused;
    int stay_paused;

    if (player == NULL || stream == NULL || stream->url == NULL) {
        lm_err_set(err, "begin_url: player or stream is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    /* A newer play request moved on while this URL resolved. */
    if (!player->has_current || player->current != index ||
        player->state.current_track.video_id == NULL ||
        (video_id != NULL &&
         strcmp(player->state.current_track.video_id, video_id) != 0)) {
        pthread_mutex_unlock(&player->lock);
        lm_err_set(err, "begin_url: this track is no longer current");
        return LM_ERR_STATE;
    }
    was_paused = player->state.status == LM_PLAYBACK_PAUSED;
    stay_paused = paused > 0 || (paused < 0 && was_paused);
    player->pending_end = 0;
    player->pending_error = 0;
    player->pending_error_msg[0] = '\0';
    player->state.error[0] = '\0';

    /* The engine loads paused, so no sound leaks before a restored track is
     * moved to its saved spot. Play now only when sound is wanted. */
    status = lm_player_engine_load(player->engine, stream->url, 0, err);
    if (status == LM_OK && !stay_paused) {
        status = lm_player_engine_play(player->engine, err);
    }
    if (status != LM_OK) {
        player_set_error_locked(player, err);
        pthread_mutex_unlock(&player->lock);
        return status;
    }
    if (lm_stream_copy(&player->stream, stream) != 0) {
        lm_err_set(err, "begin_url: out of memory copying the stream");
        player_set_error_locked(player, err);
        pthread_mutex_unlock(&player->lock);
        return LM_ERR_NOMEM;
    }
    player->current = index;
    player->has_current = 1;
    lm_player_state_set_status(
        &player->state,
        stay_paused ? LM_PLAYBACK_PAUSED : LM_PLAYBACK_PLAYING);
    pthread_mutex_unlock(&player->lock);
    return LM_OK;
}

lm_status lm_player_play_index(lm_player *player, size_t index,
                               char err[LM_ERR_BUF])
{
    lm_status status;

    if (player == NULL) {
        lm_err_set(err, "play_index: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    player->retries_done = 0;
    status = start_track_locked(player, index, 0, err);
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_play(lm_player *player, char err[LM_ERR_BUF])
{
    lm_status status = LM_OK;

    if (player == NULL) {
        lm_err_set(err, "play: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    if (!player->has_current) {
        if (lm_queue_is_empty(&player->queue)) {
            lm_err_set(err, "play: the queue is empty");
            status = LM_ERR_STATE;
        } else {
            player->retries_done = 0;
            status = start_track_locked(player, 0, 0, err);
        }
    } else if (player->state.status == LM_PLAYBACK_PAUSED ||
               player->state.status == LM_PLAYBACK_STOPPED ||
               player->state.status == LM_PLAYBACK_ERROR) {
        if (player->state.position_ms == 0 &&
            player->state.status == LM_PLAYBACK_ERROR) {
            /* Play after an error resolves a fresh URL, never the one that
             * just failed. */
            player->retries_done = 1;
            status = start_track_locked(player, player->current, 1, err);
        } else {
            status = lm_player_engine_play(player->engine, err);
            if (status == LM_OK) {
                lm_player_state_set_status(&player->state,
                                           LM_PLAYBACK_PLAYING);
            } else {
                player_set_error_locked(player, err);
            }
        }
    }
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_pause(lm_player *player, char err[LM_ERR_BUF])
{
    lm_status status;

    if (player == NULL) {
        lm_err_set(err, "pause: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    if (player->state.status != LM_PLAYBACK_PLAYING &&
        player->state.status != LM_PLAYBACK_LOADING) {
        pthread_mutex_unlock(&player->lock);
        return LM_OK;
    }
    status = lm_player_engine_pause(player->engine, err);
    if (status == LM_OK) {
        lm_player_state_set_status(&player->state, LM_PLAYBACK_PAUSED);
    } else {
        player_set_error_locked(player, err);
    }
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_toggle(lm_player *player, char err[LM_ERR_BUF])
{
    lm_playback_status status;

    if (player == NULL) {
        lm_err_set(err, "toggle: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    status = player->state.status;
    pthread_mutex_unlock(&player->lock);
    return status == LM_PLAYBACK_PLAYING ? lm_player_pause(player, err)
                                         : lm_player_play(player, err);
}

lm_status lm_player_next(lm_player *player, char err[LM_ERR_BUF])
{
    size_t next;

    if (player == NULL) {
        lm_err_set(err, "next: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    if (lm_queue_is_empty(&player->queue)) {
        pthread_mutex_unlock(&player->lock);
        lm_err_set(err, "next: the queue is empty");
        return LM_ERR_STATE;
    }
    next = lm_queue_next_index(&player->queue, player->current);
    pthread_mutex_unlock(&player->lock);
    return lm_player_play_index(player, next, err);
}

lm_status lm_player_prev(lm_player *player, char err[LM_ERR_BUF])
{
    size_t prev;

    if (player == NULL) {
        lm_err_set(err, "prev: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    if (lm_queue_is_empty(&player->queue)) {
        pthread_mutex_unlock(&player->lock);
        lm_err_set(err, "prev: the queue is empty");
        return LM_ERR_STATE;
    }
    prev = lm_queue_prev_index(&player->queue, player->current);
    pthread_mutex_unlock(&player->lock);
    return lm_player_play_index(player, prev, err);
}

lm_status lm_player_stop(lm_player *player, char err[LM_ERR_BUF])
{
    lm_status status;

    if (player == NULL) {
        lm_err_set(err, "stop: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    status = lm_player_engine_pause(player->engine, err);
    if (status == LM_OK && player->has_current) {
        /* Pause alone keeps the engine at its old position. Seek back so
         * "stop then play" starts the same track from the beginning. */
        status = lm_player_engine_seek(player->engine, 0, err);
    }
    if (status == LM_OK) {
        lm_player_state_set_status(&player->state, LM_PLAYBACK_STOPPED);
        lm_player_state_set_position(&player->state, 0);
        player->pending_end = 0;
        player->pending_error = 0;
    } else {
        player_set_error_locked(player, err);
    }
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_seek(lm_player *player, int64_t position_ms,
                         char err[LM_ERR_BUF])
{
    lm_status status;

    if (player == NULL) {
        lm_err_set(err, "seek: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    {
        int64_t previous = player->state.position_ms;
        lm_player_state_set_position(&player->state, position_ms);
        status = lm_player_engine_seek(player->engine,
                                       player->state.position_ms, err);
        /* Seek can fail while the stream is still opening (a restored song
         * starts paused right after loadfile). Keep the status and the old
         * position so the caller can retry; a failed seek must never turn a
         * loaded song into a playback error. */
        if (status != LM_OK) {
            lm_player_state_set_position(&player->state, previous);
        }
    }
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_set_volume(lm_player *player, int volume,
                               char err[LM_ERR_BUF])
{
    lm_status status;

    if (player == NULL) {
        lm_err_set(err, "set_volume: player is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    lm_player_state_set_volume(&player->state, volume);
    status = lm_player_engine_set_volume(player->engine, player->state.volume,
                                         err);
    if (status != LM_OK) {
        player_set_error_locked(player, err);
    }
    pthread_mutex_unlock(&player->lock);
    return status;
}

lm_status lm_player_apply_dsp(lm_player *player, const lm_dsp_settings *dsp,
                              char err[LM_ERR_BUF])
{
    lm_dsp_settings values;
    char af[512];
    char speed[32];
    lm_status status;

    if (player == NULL || dsp == NULL) {
        lm_err_set(err, "apply_dsp: player or settings is NULL");
        return LM_ERR_INVALID_ARG;
    }
    values = *dsp;
    lm_dsp_clamp(&values);
    if (lm_dsp_build_af(&values, af, sizeof(af)) != 0) {
        lm_err_set(err, "apply_dsp: filter chain is too long");
        return LM_ERR_INVALID_ARG;
    }
    (void)snprintf(speed, sizeof(speed), "%.3f", values.speed);

    pthread_mutex_lock(&player->lock);
    status = lm_player_engine_set_property(player->engine, "af", af, err);
    if (status == LM_OK) {
        status = lm_player_engine_set_property(player->engine, "speed", speed,
                                               err);
    }
    /* A filter chain the engine cannot use (for example in a build without
     * audio filters) is a sound-setting problem, not a playback failure:
     * keep the current status and the playing track intact. */
    pthread_mutex_unlock(&player->lock);
    return status;
}

void lm_player_tick(lm_player *player)
{
    int64_t position = 0;
    int64_t duration = 0;

    if (player == NULL) {
        return;
    }
    pthread_mutex_lock(&player->lock);
    if (player->pending_error) {
        /* A URL can stop working before its expiry time, and a fresh one can
         * fail on a busy network. Before we show an error, drop the URL and
         * try once with a fresh resolve, then once with yt-dlp only. */
        if (player->retries_done < 2 && player->has_current &&
            player->current < player->queue.count) {
            char retry_err[LM_ERR_BUF];
            int mode = player->retries_done == 0 ? 1 : 2;
            retry_err[0] = '\0';
            player->retries_done++;
            player->pending_error = 0;
            player->pending_error_msg[0] = '\0';
            if (start_track_locked(player, player->current, mode,
                                   retry_err) == LM_OK) {
                pthread_mutex_unlock(&player->lock);
                return;
            }
        } else {
            player_set_error_locked(player, player->pending_error_msg);
        }
        pthread_mutex_unlock(&player->lock);
        return;
    }
    if (player->pending_end) {
        player->pending_end = 0;
        if (player->current + 1 < player->queue.count) {
            char err[LM_ERR_BUF];
            err[0] = '\0';
            player->retries_done = 0;
            (void)start_track_locked(player, player->current + 1, 0, err);
        } else {
            lm_player_state_set_status(&player->state, LM_PLAYBACK_STOPPED);
            if (player->state.duration_ms > 0) {
                lm_player_state_set_position(&player->state,
                                             player->state.duration_ms);
            }
        }
        pthread_mutex_unlock(&player->lock);
        return;
    }
    if (player->state.status == LM_PLAYBACK_PLAYING ||
        player->state.status == LM_PLAYBACK_PAUSED) {
        lm_player_engine_get_time(player->engine, &position, &duration);
        if (duration > 0) {
            player->state.duration_ms = duration;
        }
        if (position >= 0) {
            lm_player_state_set_position(&player->state, position);
        }
    }
    pthread_mutex_unlock(&player->lock);
}

lm_status lm_player_snapshot(lm_player *player, lm_player_state *out,
                             size_t *index, size_t *queue_count,
                             char err[LM_ERR_BUF])
{
    lm_player_state snapshot;

    if (player == NULL || out == NULL) {
        lm_err_set(err, "snapshot: player or out is NULL");
        return LM_ERR_INVALID_ARG;
    }
    pthread_mutex_lock(&player->lock);
    lm_player_state_init(&snapshot);
    snapshot.status = player->state.status;
    snapshot.position_ms = player->state.position_ms;
    snapshot.duration_ms = player->state.duration_ms;
    snapshot.volume = player->state.volume;
    (void)snprintf(snapshot.error, sizeof(snapshot.error), "%s",
                   player->state.error);
    if (player->state.current_track.video_id != NULL &&
        lm_track_copy(&snapshot.current_track,
                      &player->state.current_track) != 0) {
        pthread_mutex_unlock(&player->lock);
        lm_player_state_free(&snapshot);
        lm_err_set(err, "snapshot: cannot copy the current track");
        return LM_ERR_NOMEM;
    }
    if (index != NULL) {
        *index = player->has_current ? player->current : 0;
    }
    if (queue_count != NULL) {
        *queue_count = player->queue.count;
    }
    pthread_mutex_unlock(&player->lock);
    lm_player_state_free(out);
    *out = snapshot;
    return LM_OK;
}
