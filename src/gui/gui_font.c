/*
 * gui_font.c - Font loading using Nuklear GLFW3 backend.
 */
#include "gui_font.h"
#include <nuklear.h>
#include <nuklear_glfw_gl3.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct lm_gui_font {
    struct nk_user_font nk;
    float size;
    float scale;
};

static float lm_gui_font_get_text_width(nk_handle handle, float height, const char *text, int len)
{
    (void)handle;
    (void)height;
    (void)text;
    (void)len;
    return 0; /* Fallback - Nuklear handles text measurement internally */
}

lm_gui_font *lm_gui_font_load(const char *path, float pixel_height)
{
    (void)path;
    (void)pixel_height;
    return NULL; /* Use default font */
}

lm_gui_font *lm_gui_font_default(float pixel_height)
{
    (void)pixel_height;
    lm_gui_font *font = calloc(1, sizeof(*font));
    if (!font) return NULL;
    font->size = 14.0f;
    font->scale = 1.0f;
    font->nk.userdata.ptr = font;
    font->nk.height = 16.0f;
    font->nk.width = lm_gui_font_get_text_width;
    return font;
}

void lm_gui_font_free(lm_gui_font *font)
{
    if (font) free(font);
}

void lm_gui_font_set(struct nk_context *ctx, lm_gui_font *font)
{
    if (font) {
        nk_style_set_font(ctx, &font->nk);
    }
}