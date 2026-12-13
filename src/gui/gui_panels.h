/*
 * gui_panels.h - Panel rendering declarations.
 */
#ifndef LITEMUSIC_GUI_PANELS_H
#define LITEMUSIC_GUI_PANELS_H

#include "gui_state.h"
#include "gui_daemon.h"
#include <nuklear.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Render all panels for current frame */
void lm_gui_render_panels(struct nk_context *ctx, lm_gui_state *state,
                          lm_gui_daemon *daemon, int *search_id_counter);

/* Individual panel renderers (for testing/layout flexibility) */
void lm_gui_panel_hero(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);
void lm_gui_panel_search(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon, int *search_id_counter);
void lm_gui_panel_library(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);
void lm_gui_panel_queue(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);
void lm_gui_panel_player(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);
void lm_gui_panel_dsp(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);
void lm_gui_panel_prefs(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_PANELS_H */

