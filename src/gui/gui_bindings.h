/*
 * gui_bindings.h - Keyboard shortcut handling.
 */
#ifndef LITEMUSIC_GUI_BINDINGS_H
#define LITEMUSIC_GUI_BINDINGS_H

#include <stdbool.h>
#include "gui_state.h"
#include "gui_daemon.h"

/* Forward declaration for Nuklear context */
struct nk_context;

#ifdef __cplusplus
extern "C" {
#endif

/* Handle a GLFW key event. Returns true if consumed. */
bool lm_gui_handle_key(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon,
                       int key, int scancode, int action, int mods);

/* Check if a key combo matches (for config UI) */
const char *lm_gui_binding_name(int key, int mods);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_BINDINGS_H */

