/*
 * player_state.h - snapshot of what the player engine is doing.
 *
 * Ownership: lm_player_state owns current_track (deep copy). The UI must
 * never read this struct directly from another thread; Phase 3 moves it
 * behind a mutex and exposes lm_player_snapshot() copies.
 *
 * Times are milliseconds. volume is 0..100. position_ms is clamped to
 * [0, duration_ms] when duration_ms > 0.
 */
#ifndef LITEMUSIC_PLAYER_STATE_H
#define LITEMUSIC_PLAYER_STATE_H

#include <stdint.h>
#include "litemusic/track.h"

typedef enum lm_playback_status {
    LM_PLAYBACK_IDLE = 0,
    LM_PLAYBACK_LOADING,
    LM_PLAYBACK_PLAYING,
    LM_PLAYBACK_PAUSED,
    LM_PLAYBACK_STOPPED,
    LM_PLAYBACK_ERROR
} lm_playback_status;

typedef struct lm_player_state {
    lm_playback_status status;
    lm_track current_track; /* owned deep copy; zeroed when nothing loaded */
    int64_t position_ms;
    int64_t duration_ms;
    int volume; /* 0..100 */
    char error[256]; /* last error, empty when status != LM_PLAYBACK_ERROR */
} lm_player_state;

void lm_player_state_init(lm_player_state *state);
void lm_player_state_free(lm_player_state *state);

/* Set status. Any status other than LM_PLAYBACK_ERROR clears error. */
void lm_player_state_set_status(lm_player_state *state, lm_playback_status status);

/* Store an error message and switch to LM_PLAYBACK_ERROR. */
void lm_player_state_set_error(lm_player_state *state, const char *message);

/* Deep-copy the current track. Returns 0 on success. */
int lm_player_state_set_track(lm_player_state *state, const lm_track *track);

/* Clamp volume to 0..100. */
void lm_player_state_set_volume(lm_player_state *state, int volume);

/* Clamp position to [0, duration_ms] when duration is known. */
void lm_player_state_set_position(lm_player_state *state, int64_t position_ms);

const char *lm_playback_status_str(lm_playback_status status);

#endif /* LITEMUSIC_PLAYER_STATE_H */
