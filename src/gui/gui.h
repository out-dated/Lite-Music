/*
 * gui.h - Native C GUI (GLFW + Nuklear) for Lite Music.
 *
 * Pure C11, no external runtime. Windowing via GLFW, immediate-mode UI via Nuklear.
 * Communicates with litemusic-daemon via JSON lines over stdin/stdout pipes.
 */
#ifndef LITEMUSIC_GUI_H
#define LITEMUSIC_GUI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque GUI context */
typedef struct lm_gui lm_gui;

/* Theme identifier */
typedef enum {
    LM_GUI_THEME_MIDNIGHT = 0,
    LM_GUI_THEME_GRAPHITE,
    LM_GUI_THEME_PAPER,
    LM_GUI_THEME_EMBER,
    LM_GUI_THEME_FOREST,
    LM_GUI_THEME_COUNT
} lm_gui_theme_id;

/* Initialize GUI: creates window, GL context, Nuklear context, spawns daemon.
 * Returns NULL on failure (sets err). */
lm_gui *lm_gui_init(const char *title, int width, int height, char err[256]);

/* Run main loop: blocks until window close. Returns exit code. */
int lm_gui_run(lm_gui *gui);

/* Clean shutdown: stops daemon, destroys window/context. */
void lm_gui_shutdown(lm_gui *gui);

/* Theme management */
void lm_gui_set_theme(lm_gui *gui, lm_gui_theme_id theme);
lm_gui_theme_id lm_gui_get_theme(const lm_gui *gui);
const char *lm_gui_theme_name(lm_gui_theme_id theme);

/* Settings persistence (delegates to daemon) */
void lm_gui_save_settings(lm_gui *gui);
void lm_gui_load_settings(lm_gui *gui);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_H */
