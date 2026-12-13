/*
 * gui_state.h - UI state mirror shared between daemon reader and main loop.
 *
 * All fields updated by daemon thread (JSON events), read by render thread.
 * Single-writer (daemon), single-reader (main) — no locks needed for
 * individual fields if updated atomically (use _Atomic for scalars).
 */
#ifndef LITEMUSIC_GUI_STATE_H
#define LITEMUSIC_GUI_STATE_H

#include <stdbool.h>
#include <stdint.h>

#define LM_GUI_MAX_TRACKS 200
#define LM_GUI_MAX_SUGGESTIONS 10
#define LM_GUI_MAX_QUERY_LEN 256
#define LM_GUI_MAX_STATUS_LEN 256

typedef enum {
    LM_GUI_PLAYBACK_IDLE = 0,
    LM_GUI_PLAYBACK_LOADING,
    LM_GUI_PLAYBACK_PLAYING,
    LM_GUI_PLAYBACK_PAUSED,
    LM_GUI_PLAYBACK_STOPPED,
    LM_GUI_PLAYBACK_ERROR
} lm_gui_playback_status;

typedef struct {
    char video_id[64];
    char title[128];
    char artists[128];
    char album[128];
    char thumbnail_url[256];
    int64_t duration_ms;
} lm_gui_track;

typedef struct {
    double bass_db;
    double gain_db;
    int normalize;
    double speed;
    int pitch_semitones;
} lm_gui_dsp;

typedef struct {
    char queries[LM_GUI_MAX_SUGGESTIONS][LM_GUI_MAX_QUERY_LEN];
    int query_count;
    lm_gui_track tracks[LM_GUI_MAX_SUGGESTIONS];
    int track_count;
    char current_query[LM_GUI_MAX_QUERY_LEN];
} lm_gui_suggestions;

typedef struct {
    /* Playback */
    _Atomic lm_gui_playback_status status;
    _Atomic int64_t position_ms;
    _Atomic int64_t duration_ms;
    _Atomic int volume;
    _Atomic int error;
    char error_msg[LM_GUI_MAX_STATUS_LEN];
    lm_gui_track current_track;

    /* Queue */
    lm_gui_track queue[LM_GUI_MAX_TRACKS];
    int queue_count;
    int queue_index;

    /* Search/Library */
    lm_gui_track results[LM_GUI_MAX_TRACKS];
    int results_count;
    int selected_index;
    char search_query[LM_GUI_MAX_QUERY_LEN];
    char results_query[LM_GUI_MAX_QUERY_LEN];
    int search_state; /* 0=idle, 1=loading, 2=ready, 3=error */
    char search_error[LM_GUI_MAX_STATUS_LEN];

    /* Suggestions */
    lm_gui_suggestions suggestions;

    /* DSP */
    lm_gui_dsp dsp;

    /* Settings */
    int theme_id;
    char accent[8];
    int density; /* 0=comfortable, 1=compact */
    int reduce_motion;
    int queue_open;
    int queue_width;
    int prefs_open;
    int dsp_open;

    /* Bridge status */
    int bridge_state; /* 0=starting, 1=online, 2=offline, 3=error */
    char bridge_message[LM_GUI_MAX_STATUS_LEN];
} lm_gui_state;

/* Initialize to defaults */
void lm_gui_state_init(lm_gui_state *state);

/* Reset search-related fields */
void lm_gui_state_reset_search(lm_gui_state *state);

#endif /* LITEMUSIC_GUI_STATE_H */
