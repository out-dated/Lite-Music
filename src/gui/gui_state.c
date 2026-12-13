/*
 * gui_state.c - UI state initialization.
 */
#include "gui_state.h"
#include <string.h>

void lm_gui_state_init(lm_gui_state *state)
{
    if (!state) return;
    memset(state, 0, sizeof(*state));

    state->status = LM_GUI_PLAYBACK_IDLE;
    state->volume = 60;
    state->queue_width = 320;
    state->queue_open = true;
    state->theme_id = 0; /* Midnight */
    strcpy(state->accent, "Blue");
    state->density = 0; /* Comfortable */
    state->reduce_motion = 0;
    state->prefs_open = false;
    state->dsp_open = false;
    state->bridge_state = 0; /* starting */

    state->dsp.bass_db = 0;
    state->dsp.gain_db = 0;
    state->dsp.normalize = 0;
    state->dsp.speed = 1.0;
    state->dsp.pitch_semitones = 0;
}

void lm_gui_state_reset_search(lm_gui_state *state)
{
    if (!state) return;
    state->search_query[0] = '\0';
    state->results_query[0] = '\0';
    state->results_count = 0;
    state->selected_index = 0;
    state->search_state = 0;
    state->search_error[0] = '\0';
    state->suggestions.query_count = 0;
    state->suggestions.track_count = 0;
    state->suggestions.current_query[0] = '\0';
}