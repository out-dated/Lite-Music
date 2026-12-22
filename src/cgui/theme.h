/*
 * theme.h - palettes and the one rhythm the whole UI uses.
 */
#ifndef LM_THEME_H
#define LM_THEME_H

#include "lm.h"

typedef struct Theme {
    bool dark;
    const char *name;
    Col bg_top, bg_bottom, bg_ambient;
    Col panel, panel_hi, panel_solid;
    Col stroke, stroke_hi;
    Col text, text_dim, text_mute, text_faint;
    Col accent, accent_dim, accent_soft, accent_border;
    Col ink, danger, ok;
    Col cover_tint;
    Col shadow;
    float glass; /* 0 = normal panels, 1 = clear glass over the wallpaper */
} Theme;

extern Theme TH;

/* Panel fill alpha for the current theme. The Glass theme lowers the alpha
 * so the blurred wallpaper shows through every card and bar. */
Col theme_fill(Col c, float alpha);
void theme_init(void);
void theme_step(float dt);
bool theme_animating(void);
void theme_set(int preset);
void theme_next(void);
int theme_count(void);
int theme_preset(void);
const char *theme_name(int preset);
bool theme_is_light(void);

#endif
