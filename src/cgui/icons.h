/*
 * icons.h - one line-icon set, baked once with CoreGraphics.
 */
#ifndef LM_ICONS_H
#define LM_ICONS_H

#include "lm.h"
#include "gfx.h"

typedef struct Icons {
    unsigned int tex;
    V2 uv[ICO_COUNT][2];
} Icons;

bool icons_init(Icons *ic, char *err, size_t err_size);
void icons_shutdown(Icons *ic);
void icon_draw(Gfx *g, Icons *ic, Ico id, LRect box, Col c);
void icon_draw_centered(Gfx *g, Icons *ic, Ico id, float cx, float cy,
                        float size, Col c);

#endif
