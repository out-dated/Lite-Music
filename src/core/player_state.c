#include "litemusic/player_state.h"

#include <stdio.h>
#include <string.h>

void lm_player_state_init(lm_player_state *state)
{
    if (state == NULL) {
        return;
    }
    memset(state, 0, sizeof(*state));
    lm_track_init(&state->current_track);
    state->status = LM_PLAYBACK_IDLE;
    state->volume = 100;
}

void lm_player_state_free(lm_player_state *state)
{
    if (state == NULL) {
        return;
    }
    lm_track_free(&state->current_track);
    memset(state, 0, sizeof(*state));
}

void lm_player_state_set_status(lm_player_state *state, lm_playback_status status)
{
    if (state == NULL) {
        return;
    }
    state->status = status;
    if (status != LM_PLAYBACK_ERROR) {
        state->error[0] = '\0';
    }
}

void lm_player_state_set_error(lm_player_state *state, const char *message)
{
    if (state == NULL) {
        return;
    }
    state->status = LM_PLAYBACK_ERROR;
    if (message == NULL) {
        state->error[0] = '\0';
        return;
    }
    (void)snprintf(state->error, sizeof(state->error), "%s", message);
}

int lm_player_state_set_track(lm_player_state *state, const lm_track *track)
{
    if (state == NULL) {
        return -1;
    }
    if (track == NULL) {
        lm_track_free(&state->current_track);
        state->position_ms = 0;
        state->duration_ms = 0;
        return 0;
    }
    if (lm_track_copy(&state->current_track, track) != 0) {
        return -1;
    }
    state->position_ms = 0;
    state->duration_ms = track->duration_ms;
    return 0;
}

void lm_player_state_set_volume(lm_player_state *state, int volume)
{
    if (state == NULL) {
        return;
    }
    if (volume < 0) {
        volume = 0;
    } else if (volume > 100) {
        volume = 100;
    }
    state->volume = volume;
}

void lm_player_state_set_position(lm_player_state *state, int64_t position_ms)
{
    if (state == NULL) {
        return;
    }
    if (position_ms < 0) {
        position_ms = 0;
    }
    if (state->duration_ms > 0 && position_ms > state->duration_ms) {
        position_ms = state->duration_ms;
    }
    state->position_ms = position_ms;
}

const char *lm_playback_status_str(lm_playback_status status)
{
    switch (status) {
    case LM_PLAYBACK_IDLE: return "idle";
    case LM_PLAYBACK_LOADING: return "loading";
    case LM_PLAYBACK_PLAYING: return "playing";
    case LM_PLAYBACK_PAUSED: return "paused";
    case LM_PLAYBACK_STOPPED: return "stopped";
    case LM_PLAYBACK_ERROR: return "error";
    }
    return "unknown";
}
