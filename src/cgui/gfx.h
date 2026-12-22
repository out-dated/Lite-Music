/*
 * gfx.h - immediate-mode 2D renderer on OpenGL 3.2.
 *
 * Shapes are rounded boxes evaluated from a signed distance field, so any
 * radius, hairline border or soft shadow is one quad and stays smooth.
 */
#ifndef LM_GFX_H
#define LM_GFX_H

#include "lm.h"

typedef struct Gfx Gfx;

bool gfx_init(Gfx *g, char *err, size_t err_size);
void gfx_shutdown(Gfx *g);
Gfx *gfx_create(char *err, size_t err_size);
void gfx_destroy(Gfx *g);

void gfx_begin(Gfx *g, int width, int height, float scale);
void gfx_clear(Gfx *g, Col c);
void gfx_end(Gfx *g);
void gfx_flush(Gfx *g);

void gfx_rect(Gfx *g, LRect r, float radius, Col c);
void gfx_rect4(Gfx *g, LRect r, float tl, float tr, float br, float bl, Col c);
void gfx_border(Gfx *g, LRect r, float radius, float width, Col c);
void gfx_shadow(Gfx *g, LRect r, float radius, float softness, float dy, Col c);

void gfx_image(Gfx *g, unsigned int tex, LRect r, float radius, bool mask,
               Col tint);
void gfx_image_uv(Gfx *g, unsigned int tex, LRect r, float radius, bool mask,
                  V2 uv0, V2 uv1, Col tint);

void gfx_push_clip(Gfx *g, LRect r);
void gfx_pop_clip(Gfx *g);

/* Ambient backdrop: render the cover wash at low resolution, blur it, then
 * draw it full screen. Panels sit translucent on top, which is the glass. */
void gfx_backdrop(Gfx *g, unsigned int cover, float cover_aspect,
                  Col top, Col bottom, float cover_mix, float time);
void gfx_backdrop_draw(Gfx *g);
/* Custom full-window background photo. Set tex to 0 to turn it off. */
void gfx_set_background(Gfx *g, unsigned int tex, float aspect, float blur,
                        float dim);
bool gfx_has_background(const Gfx *g);

#endif
