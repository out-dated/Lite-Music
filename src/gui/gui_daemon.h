/*
 * gui_daemon.h - Spawn and communicate with litemusic-daemon.
 *
 * Daemon speaks JSON lines on stdin/stdout. We run a reader thread
 * that parses events and updates lm_gui_state.
 */
#ifndef LITEMUSIC_GUI_DAEMON_H
#define LITEMUSIC_GUI_DAEMON_H

#include <stdbool.h>
#include "gui_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lm_gui_daemon lm_gui_daemon;

/* Start daemon process and reader thread. Returns NULL on failure. */
lm_gui_daemon *lm_gui_daemon_start(const char *daemon_path, lm_gui_state *state, char err[256]);

/* Send a command to daemon (JSON line). Thread-safe. */
bool lm_gui_daemon_send(lm_gui_daemon *d, const char *json);

/* Convenience command builders */
bool lm_gui_daemon_cmd_search(lm_gui_daemon *d, int id, const char *query);
bool lm_gui_daemon_cmd_suggest(lm_gui_daemon *d, const char *query);
bool lm_gui_daemon_cmd_play(lm_gui_daemon *d, int id, const lm_gui_track *track);
bool lm_gui_daemon_cmd_play_index(lm_gui_daemon *d, int index);
bool lm_gui_daemon_cmd_toggle(lm_gui_daemon *d);
bool lm_gui_daemon_cmd_stop(lm_gui_daemon *d);
bool lm_gui_daemon_cmd_next(lm_gui_daemon *d);
bool lm_gui_daemon_cmd_prev(lm_gui_daemon *d);
bool lm_gui_daemon_cmd_seek(lm_gui_daemon *d, int64_t position_ms);
bool lm_gui_daemon_cmd_volume(lm_gui_daemon *d, int volume);
bool lm_gui_daemon_cmd_dsp(lm_gui_daemon *d, const lm_gui_dsp *dsp);
bool lm_gui_daemon_cmd_state(lm_gui_daemon *d);
bool lm_gui_daemon_cmd_quit(lm_gui_daemon *d);

/* Stop daemon and join thread */
void lm_gui_daemon_stop(lm_gui_daemon *d);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_DAEMON_H */
