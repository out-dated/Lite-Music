/*
 * gui_font.h - Font loading using stb_truetype.
 */
#ifndef LITEMUSIC_GUI_FONT_H
#define LITEMUSIC_GUI_FONT_H

#include <nuklear.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    struct nk_user_font nk;
    float size;
    float scale;
    unsigned char *atlas_data;
    int atlas_w, atlas_h;
} lm_gui_font;

/* Load TTF font from file, bake atlas at given pixel height.
 * Returns NULL on failure. Caller must free with lm_gui_font_free(). */
lm_gui_font *lm_gui_font_load(const char *path, float pixel_height);

/* Load default font (embedded DejaVu Sans or system fallback) */
lm_gui_font *lm_gui_font_default(float pixel_height);

/* Free font and atlas */
void lm_gui_font_free(lm_gui_font *font);

/* Set font on Nuklear context */
void lm_gui_font_set(struct nk_context *ctx, lm_gui_font *font);

#ifdef __cplusplus
}
#endif

#endif /* LITEMUSIC_GUI_FONT_H */

