/*
 * gui_theme.h - Theme definitions for the C GUI.
 *
 * Each theme defines a complete color palette + spacing/radius/font scale.
 * Applied to Nuklear style struct at runtime; can be switched live.
 */
#ifndef LITEMUSIC_GUI_THEME_H
#define LITEMUSIC_GUI_THEME_H

#include <stdbool.h>
#include <nuklear.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    bool dark;

    /* Core colors */
    struct nk_color bg;
    struct nk_color bg2;
    struct nk_color surface;
    struct nk_color surface2;
    struct nk_color panel;
    struct nk_color border;
    struct nk_color border_strong;

    /* Text colors */
    struct nk_color text;
    struct nk_color text_dim;
    struct nk_color text_faint;

    /* Accent & semantic */
    struct nk_color accent;
    struct nk_color accent_soft;
    struct nk_color accent_line;
    struct nk_color danger;
    struct nk_color success;
    struct nk_color warning;

    /* Layout metrics */
    float radius;
    float spacing;
    float font_scale;
    float panel_padding;
    float window_padding;
} lm_gui_theme;

/* Built-in themes */
extern const lm_gui_theme LM_GUI_THEMES[5];

/* Apply theme to Nuklear context */
void lm_gui_apply_theme(struct nk_context *ctx, const lm_gui_theme *theme);

/* Get theme by ID (bounds-checked) */
const lm_gui_theme *lm_gui_theme_by_id(int id);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_THEME_H */

