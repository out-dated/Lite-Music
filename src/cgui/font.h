/*
 * font.h - UTF-8 text with a lazily packed glyph atlas.
 */
#ifndef LM_FONT_H
#define LM_FONT_H

#include "lm.h"
#include "gfx.h"

typedef struct Font Font;

bool font_init(Font *f, float pixel_scale);
void font_shutdown(Font *f);
Font *font_create(float pixel_scale);
void font_destroy(Font *f);
void font_begin_frame(Font *f);
unsigned font_texture(Font *f);

float font_measure(Font *f, float size, const char *text);
float font_measure_weight(Font *f, float size, const char *text, float weight);
float font_line_height(Font *f, float size);

void font_draw(Gfx *g, Font *f, float x, float baseline, float size, Col c,
               const char *text);

/* Draw one line inside box, vertically centred, ellipsized to the width.
 * align: 0 left, 1 centre, 2 right. */
void font_text(Gfx *g, Font *f, LRect box, float size, Col c, int align,
               const char *text);
void font_text_weight(Gfx *g, Font *f, LRect box, float size, Col c, int align,
                      const char *text, float weight);

#endif
