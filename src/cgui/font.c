#include "font.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <OpenGL/gl3.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS_W 2048
#define ATLAS_H 2048
#define MAP_SIZE 8192

typedef struct Glyph {
    float u0, v0, u1, v1;
    float xoff, yoff, adv;
    int w, h;
    bool ready;
} Glyph;

typedef struct Entry {
    uint64_t key;
    Glyph glyph;
} Entry;

struct Font {
    unsigned char *ttf;
    size_t ttf_size;
    stbtt_fontinfo info;
    float pixel_scale;
    float ascent, descent, gap;

    unsigned char *atlas;
    int pen_x, pen_y, row_h;
    unsigned int tex;
    bool dirty;
    bool has_tex;

    Entry map[MAP_SIZE];
    char path[512];
};

static uint32_t utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t cp;
    int n;

    if (*p == 0) {
        return 0;
    }
    if (p[0] < 0x80) {
        *s += 1;
        return p[0];
    }
    if ((p[0] & 0xE0) == 0xC0) {
        cp = p[0] & 0x1F;
        n = 1;
    } else if ((p[0] & 0xF0) == 0xE0) {
        cp = p[0] & 0x0F;
        n = 2;
    } else if ((p[0] & 0xF8) == 0xF0) {
        cp = p[0] & 0x07;
        n = 3;
    } else {
        *s += 1;
        return 0xFFFD;
    }
    {
        int i;
        for (i = 1; i <= n; i++) {
            if ((p[i] & 0xC0) != 0x80) {
                *s += 1;
                return 0xFFFD;
            }
            cp = (cp << 6) | (p[i] & 0x3F);
        }
    }
    *s += n + 1;
    return cp;
}

static bool read_file(const char *path, unsigned char **data, size_t *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    unsigned char *buf;

    if (f == NULL) {
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    n = ftell(f);
    if (n <= 0) {
        fclose(f);
        return false;
    }
    rewind(f);
    buf = malloc((size_t)n);
    if (buf == NULL) {
        fclose(f);
        return false;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return false;
    }
    fclose(f);
    *data = buf;
    *size = (size_t)n;
    return true;
}

bool font_init(Font *f, float pixel_scale)
{
    static const char *candidates[] = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Helvetica.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
    };
    const char *env = getenv("LITE_FONT");
    int offset = 0;
    float scale;
    size_t i;

    memset(f, 0, sizeof(*f));
    f->pixel_scale = pixel_scale > 0.0f ? pixel_scale : 1.0f;

    if (env != NULL && env[0] != '\0') {
        if (read_file(env, &f->ttf, &f->ttf_size)) {
            lm_copy(f->path, sizeof(f->path), env);
        }
    }
    if (f->ttf == NULL) {
        for (i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
            if (read_file(candidates[i], &f->ttf, &f->ttf_size)) {
                lm_copy(f->path, sizeof(f->path), candidates[i]);
                break;
            }
        }
    }
    if (f->ttf == NULL) {
        (void)fprintf(stderr, "font: no system font found\n");
        return false;
    }
    if (stbtt_InitFont(&f->info, f->ttf, offset) == 0) {
        (void)fprintf(stderr, "font: cannot parse %s\n", f->path);
        free(f->ttf);
        f->ttf = NULL;
        return false;
    }
    {
        int asc = 0;
        int desc = 0;
        int gap = 0;
        stbtt_GetFontVMetrics(&f->info, &asc, &desc, &gap);
        scale = stbtt_ScaleForPixelHeight(&f->info, 16.0f);
        f->ascent = (float)asc * scale;
        f->descent = (float)desc * scale;
        f->gap = (float)gap * scale;
    }

    f->atlas = calloc((size_t)ATLAS_W * ATLAS_H, 4);
    if (f->atlas == NULL) {
        return false;
    }
    f->pen_x = 2;
    f->pen_y = 2;
    f->row_h = 0;
    f->dirty = true;
    return true;
}

void font_shutdown(Font *f)
{
    if (f->has_tex) {
        glDeleteTextures(1, &f->tex);
    }
    free(f->ttf);
    free(f->atlas);
    memset(f, 0, sizeof(*f));
}

Font *font_create(float pixel_scale)
{
    Font *f = calloc(1, sizeof(*f));
    if (f == NULL) {
        return NULL;
    }
    if (!font_init(f, pixel_scale)) {
        free(f);
        return NULL;
    }
    return f;
}

void font_destroy(Font *f)
{
    if (f == NULL) {
        return;
    }
    font_shutdown(f);
    free(f);
}

unsigned font_texture(Font *f)
{
    return f->tex;
}

void font_begin_frame(Font *f)
{
    if (!f->has_tex) {
        glGenTextures(1, &f->tex);
        glBindTexture(GL_TEXTURE_2D, f->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS_W, ATLAS_H, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        f->has_tex = true;
        f->dirty = true;
    }
    if (f->dirty) {
        glBindTexture(GL_TEXTURE_2D, f->tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ATLAS_W, ATLAS_H, GL_RGBA,
                        GL_UNSIGNED_BYTE, f->atlas);
        f->dirty = false;
    }
}

static Entry *map_find(Font *f, uint64_t key, bool insert)
{
    uint32_t slot = (uint32_t)(key % MAP_SIZE);
    uint32_t i;

    for (i = 0; i < MAP_SIZE; i++) {
        Entry *e = &f->map[(slot + i) % MAP_SIZE];
        if (e->key == key) {
            return e;
        }
        if (e->key == 0) {
            if (!insert) {
                return NULL;
            }
            e->key = key;
            e->glyph.ready = false;
            return e;
        }
    }
    return NULL;
}

static bool atlas_alloc(Font *f, int w, int h, int *x, int *y)
{
    if (w + 2 > ATLAS_W) {
        return false;
    }
    if (f->pen_x + w + 2 > ATLAS_W) {
        f->pen_x = 2;
        f->pen_y += f->row_h + 2;
        f->row_h = 0;
    }
    if (f->pen_y + h + 2 > ATLAS_H) {
        return false;
    }
    *x = f->pen_x;
    *y = f->pen_y;
    f->pen_x += w + 2;
    if (h > f->row_h) {
        f->row_h = h;
    }
    return true;
}

static Glyph *glyph_get(Font *f, uint32_t cp, float size)
{
    int px = (int)lroundf(size * f->pixel_scale);
    uint64_t key;
    Entry *e;
    float scale;
    int w = 0, h = 0, xo = 0, yo = 0;
    int adv = 0, lsb = 0;
    unsigned char *bmp;
    float advance;

    if (px < 1) {
        px = 1;
    }
    if (px > 96) {
        px = 96;
    }
    key = ((uint64_t)(uint32_t)px << 32) | cp;
    e = map_find(f, key, true);
    if (e == NULL) {
        return NULL;
    }
    if (e->glyph.ready) {
        return &e->glyph;
    }

    scale = stbtt_ScaleForPixelHeight(&f->info, (float)px);
    stbtt_GetCodepointHMetrics(&f->info, (int)cp, &adv, &lsb);
    advance = (float)adv * scale;

    bmp = stbtt_GetCodepointBitmapSubpixel(&f->info, scale, scale, 0.0f, 0.0f,
                                           (int)cp, &w, &h, &xo, &yo);
    if (bmp == NULL || w == 0 || h == 0) {
        if (bmp != NULL) {
            stbtt_FreeBitmap(bmp, NULL);
        }
        e->glyph.u0 = e->glyph.v0 = e->glyph.u1 = e->glyph.v1 = 0.0f;
        e->glyph.xoff = 0.0f;
        e->glyph.yoff = 0.0f;
        e->glyph.adv = advance;
        e->glyph.w = 0;
        e->glyph.h = 0;
        e->glyph.ready = true;
        return &e->glyph;
    }
    {
        int ax = 0, ay = 0;
        int row;
        if (!atlas_alloc(f, w, h, &ax, &ay)) {
            stbtt_FreeBitmap(bmp, NULL);
            return NULL;
        }
        for (row = 0; row < h; row++) {
            unsigned char *dst =
                f->atlas + (((size_t)(ay + row) * ATLAS_W) + ax) * 4;
            const unsigned char *src = bmp + (size_t)row * (size_t)w;
            int col;
            for (col = 0; col < w; col++) {
                unsigned char a = src[col];
                dst[col * 4 + 0] = 255;
                dst[col * 4 + 1] = 255;
                dst[col * 4 + 2] = 255;
                dst[col * 4 + 3] = a;
            }
        }
        f->dirty = true;
        e->glyph.u0 = (float)ax / (float)ATLAS_W;
        e->glyph.v0 = (float)ay / (float)ATLAS_H;
        e->glyph.u1 = (float)(ax + w) / (float)ATLAS_W;
        e->glyph.v1 = (float)(ay + h) / (float)ATLAS_H;
        e->glyph.xoff = (float)xo / f->pixel_scale;
        e->glyph.yoff = (float)yo / f->pixel_scale;
        e->glyph.adv = advance / f->pixel_scale;
        e->glyph.w = w;
        e->glyph.h = h;
        e->glyph.ready = true;
        stbtt_FreeBitmap(bmp, NULL);
    }
    return &e->glyph;
}

static float metrics_scale(Font *f, float size)
{
    int px = (int)lroundf(size * f->pixel_scale);
    if (px < 1) {
        px = 1;
    }
    return stbtt_ScaleForPixelHeight(&f->info, (float)px) / f->pixel_scale;
}

float font_line_height(Font *f, float size)
{
    float s = metrics_scale(f, size);
    return (f->ascent - f->descent + f->gap) * s;
}

static float ascent_px(Font *f, float size)
{
    return f->ascent * metrics_scale(f, size);
}

static float descent_px(Font *f, float size)
{
    return -f->descent * metrics_scale(f, size);
}

static float advance_at(Font *f, float size, const char **s, uint32_t *out_cp)
{
    const char *p = *s;
    uint32_t cp = utf8_next(&p);
    Glyph *gl;
    float adv = 0.0f;

    *s = p;
    if (out_cp != NULL) {
        *out_cp = cp;
    }
    if (cp == 0) {
        return 0.0f;
    }
    gl = glyph_get(f, cp, size);
    if (gl == NULL) {
        gl = glyph_get(f, '?', size);
    }
    if (gl != NULL) {
        adv = gl->adv;
    }
    return adv;
}

float font_measure(Font *f, float size, const char *text)
{
    const char *s = text;
    float width = 0.0f;
    uint32_t cp = 0;

    if (text == NULL) {
        return 0.0f;
    }
    while (*s != '\0') {
        const char *before = s;
        uint32_t next_cp;
        width += advance_at(f, size, &s, &cp);
        if (*s != '\0') {
            const char *save = s;
            next_cp = utf8_next(&save);
            width += stbtt_GetCodepointKernAdvance(&f->info, (int)cp,
                                                   (int)next_cp) *
                     metrics_scale(f, size);
        }
        (void)before;
    }
    return width;
}

void font_draw(Gfx *g, Font *f, float x, float baseline, float size, Col c,
               const char *text)
{
    const char *s = text;
    float pen = x;
    float ms = metrics_scale(f, size);
    uint32_t prev = 0;

    if (text == NULL) {
        return;
    }
    while (*s != '\0') {
        const char *save = s;
        uint32_t cp = utf8_next(&s);
        Glyph *gl;

        if (cp == 0) {
            break;
        }
        if (prev != 0) {
            pen += stbtt_GetCodepointKernAdvance(&f->info, (int)prev, (int)cp) *
                   ms;
        }
        gl = glyph_get(f, cp, size);
        if (gl == NULL) {
            gl = glyph_get(f, '?', size);
        }
        if (gl != NULL && gl->w > 0) {
            gfx_image_uv(g, f->tex,
                         rect(pen + gl->xoff, baseline + gl->yoff,
                              (float)gl->w, (float)gl->h),
                         0.0f, false, v2(gl->u0, gl->v0), v2(gl->u1, gl->v1),
                         col_rgba(c.r * 255.0f, c.g * 255.0f, c.b * 255.0f,
                                  c.a));
        }
        if (gl != NULL) {
            pen += gl->adv;
        }
        prev = cp;
        (void)save;
    }
}

/* Copy at most max_w worth of UTF-8 text plus an ellipsis into out. */
static void ellipsize(Font *f, float size, const char *text, float max_w,
                      char *out, size_t out_size)
{
    const char *s = text;
    float width = 0.0f;
    size_t used = 0;
    float ell_w = font_measure(f, size, "\xE2\x80\xA6");

    if (text == NULL) {
        if (out_size > 0) {
            out[0] = '\0';
        }
        return;
    }
    if (max_w <= 0.0f) {
        out[0] = '\0';
        return;
    }
    if (font_measure(f, size, text) <= max_w) {
        lm_copy(out, out_size, text);
        return;
    }
    if (max_w < ell_w + 1.0f) {
        out[0] = '\0';
        return;
    }
    while (*s != '\0') {
        const char *start = s;
        uint32_t cp = utf8_next(&s);
        float adv;
        size_t bytes = (size_t)(s - start);
        char tmp[8];
        memcpy(tmp, start, bytes);
        tmp[bytes] = '\0';
        adv = font_measure(f, size, tmp);
        if (width + adv > max_w - ell_w) {
            break;
        }
        if (used + bytes + 4 >= out_size) {
            break;
        }
        memcpy(out + used, start, bytes);
        used += bytes;
        width += adv;
        (void)cp;
    }
    out[used] = '\0';
    strncat(out, "\xE2\x80\xA6", out_size - strlen(out) - 1);
}

void font_text(Gfx *g, Font *f, LRect box, float size, Col c, int align,
               const char *text)
{
    font_text_weight(g, f, box, size, c, align, text, 0.0f);
}

void font_text_weight(Gfx *g, Font *f, LRect box, float size, Col c, int align,
                      const char *text, float weight)
{
    char buf[2048];
    float w;
    float x;
    float asc = ascent_px(f, size);
    float desc = descent_px(f, size);
    float baseline = box.y + box.h * 0.5f + (asc - desc) * 0.5f;

    if (text == NULL || text[0] == '\0') {
        return;
    }
    ellipsize(f, size, text, box.w, buf, sizeof(buf));
    if (buf[0] == '\0') {
        return;
    }
    w = font_measure(f, size, buf);
    if (align == 1) {
        x = box.x + (box.w - w) * 0.5f;
    } else if (align == 2) {
        x = box.x + box.w - w;
    } else {
        x = box.x;
    }
    font_draw(g, f, x, baseline, size, c, buf);
    if (weight > 0.0f) {
        font_draw(g, f, x + weight, baseline, size, c, buf);
    }
}
