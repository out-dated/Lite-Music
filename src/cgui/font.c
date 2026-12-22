#include "font.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gl3.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "litemusic/os_paths.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS_W 2048
#define ATLAS_H 2048
#define MAP_SIZE 4096
#define FACE_COUNT 3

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

#define KERN_CACHE 2048

typedef struct KernEntry {
    uint64_t key;
    int value;
} KernEntry;

typedef struct Face {
    unsigned char *ttf;
    size_t ttf_size;
    stbtt_fontinfo info;
    float ascent, descent, gap;
    unsigned char *atlas;
    int pen_x, pen_y, row_h;
    unsigned int tex;
    bool dirty;
    /* Bounds of the new atlas pixels since the last upload. Only this part
     * is sent to the GPU, not the whole 16 MB atlas. */
    int dirty_x0, dirty_y0, dirty_x1, dirty_y1;
    bool has_tex;
    bool ok;
    Entry map[MAP_SIZE];
    KernEntry kern[KERN_CACHE];
    char path[512];
} Face;

struct Font {
    float pixel_scale;
    bool synthetic; /* fake bold only: no real bold face is loaded */
    Face faces[FACE_COUNT];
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

static bool face_load(Face *fc, const char *path)
{
    int asc = 0;
    int desc = 0;
    int gap = 0;
    float scale;

    memset(fc, 0, sizeof(*fc));
    if (!read_file(path, &fc->ttf, &fc->ttf_size)) {
        return false;
    }
    if (stbtt_InitFont(&fc->info, fc->ttf, 0) == 0) {
        free(fc->ttf);
        fc->ttf = NULL;
        return false;
    }
    stbtt_GetFontVMetrics(&fc->info, &asc, &desc, &gap);
    scale = stbtt_ScaleForPixelHeight(&fc->info, 16.0f);
    fc->ascent = (float)asc * scale;
    fc->descent = (float)desc * scale;
    fc->gap = (float)gap * scale;
    fc->atlas = calloc((size_t)ATLAS_W * ATLAS_H, 4);
    if (fc->atlas == NULL) {
        free(fc->ttf);
        fc->ttf = NULL;
        return false;
    }
    fc->pen_x = 2;
    fc->pen_y = 2;
    fc->row_h = 0;
    fc->dirty = true;
    fc->ok = true;
    lm_copy(fc->path, sizeof(fc->path), path);
    return true;
}

static void face_free(Face *fc)
{
    if (fc->has_tex) {
        glDeleteTextures(1, &fc->tex);
    }
    free(fc->ttf);
    free(fc->atlas);
    memset(fc, 0, sizeof(*fc));
}

static bool try_faces(Font *f, const char *dir, const char *const *names)
{
    char path[1024];
    int i;

    for (i = 0; i < FACE_COUNT; i++) {
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        if (!face_load(&f->faces[i], path)) {
            return false;
        }
    }
    f->synthetic = false;
    return true;
}

bool font_init(Font *f, float pixel_scale)
{
    static const char *const inter[] = {
        "Inter-Regular.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf"};
    static const char *candidates[] = {
#ifdef _WIN32
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/tahoma.ttf",
#else
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/HelveticaNeue.ttc",
        "/System/Library/Fonts/Helvetica.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
#endif
    };
    const char *env = getenv("LITE_FONT");
    char dirs[4][1024];
    int dir_count = 0;
    int i;
    bool loaded = false;

    memset(f, 0, sizeof(*f));
    f->pixel_scale = pixel_scale > 0.0f ? pixel_scale : 1.0f;

    /* Bundled Inter: next to the executable (Windows: resources/fonts) or
     * inside the .app (macOS: Contents/Resources/fonts). */
    {
        char exe[1024];
        lm_os_exe_dir(exe, sizeof(exe));
#ifdef _WIN32
        snprintf(dirs[dir_count], sizeof(dirs[dir_count]), "%s/resources/fonts",
                 exe);
        dir_count++;
        snprintf(dirs[dir_count], sizeof(dirs[dir_count]),
                 "%s/../resources/fonts", exe);
        dir_count++;
#else
        snprintf(dirs[dir_count], sizeof(dirs[dir_count]),
                 "%s/../Resources/fonts", exe);
        dir_count++;
#endif
    }
    /* Running the dev build straight from the source tree. */
    snprintf(dirs[dir_count++], sizeof(dirs[0]), "packaging/fonts");
    snprintf(dirs[dir_count++], sizeof(dirs[0]), "../packaging/fonts");

    for (i = 0; i < dir_count && !loaded; i++) {
        loaded = try_faces(f, dirs[i], inter);
    }
    if (loaded) {
        return true;
    }

    /* Fallback: one system face, with bold made by drawing twice. */
    f->synthetic = true;
    if (env != NULL && env[0] != '\0') {
        (void)face_load(&f->faces[0], env);
    }
    if (!f->faces[0].ok) {
        for (i = 0; i < (int)(sizeof(candidates) / sizeof(candidates[0]));
             i++) {
            if (face_load(&f->faces[0], candidates[i])) {
                break;
            }
        }
    }
    if (!f->faces[0].ok) {
        (void)fprintf(stderr, "font: no font found\n");
        return false;
    }
    return true;
}

void font_shutdown(Font *f)
{
    int i;
    for (i = 0; i < FACE_COUNT; i++) {
        face_free(&f->faces[i]);
    }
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
    return f->faces[0].tex;
}

static void face_begin_frame(Face *fc)
{
    if (!fc->ok) {
        return;
    }
    if (!fc->has_tex) {
        glGenTextures(1, &fc->tex);
        glBindTexture(GL_TEXTURE_2D, fc->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS_W, ATLAS_H, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        fc->has_tex = true;
        fc->dirty = true;
    }
    if (fc->dirty) {
        int x0 = fc->dirty_x0;
        int y0 = fc->dirty_y0;
        int x1 = fc->dirty_x1;
        int y1 = fc->dirty_y1;
        glBindTexture(GL_TEXTURE_2D, fc->tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (x1 <= x0 || y1 <= y0) {
            x0 = 0;
            y0 = 0;
            x1 = ATLAS_W;
            y1 = ATLAS_H;
        }
        glPixelStorei(GL_UNPACK_ROW_LENGTH, ATLAS_W);
        glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, x1 - x0, y1 - y0, GL_RGBA,
                        GL_UNSIGNED_BYTE,
                        fc->atlas + ((size_t)y0 * ATLAS_W + (size_t)x0) * 4);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        fc->dirty = false;
        fc->dirty_x0 = 0;
        fc->dirty_y0 = 0;
        fc->dirty_x1 = 0;
        fc->dirty_y1 = 0;
    }
}

void font_begin_frame(Font *f)
{
    int i;
    for (i = 0; i < FACE_COUNT; i++) {
        face_begin_frame(&f->faces[i]);
    }
}

static Entry *map_find(Face *fc, uint64_t key, bool insert)
{
    /* Mix the pixel size and the code point: the low bits of the key are
     * only the code point, so a plain modulo would pile every size of one
     * glyph into the same slot. */
    uint32_t slot =
        (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 52) & (MAP_SIZE - 1);
    uint32_t i;

    for (i = 0; i < MAP_SIZE; i++) {
        Entry *e = &fc->map[(slot + i) % MAP_SIZE];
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

/* Kerning between two code points, in font units. The stbtt lookup walks
 * the kern table for every pair, and the UI redraws its text every frame, so
 * remember each answer in a small direct-mapped cache. */
static int face_kern(Face *fc, uint32_t a, uint32_t b)
{
    uint64_t key = ((uint64_t)a << 32) | b;
    uint32_t slot =
        (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 53) & (KERN_CACHE - 1);
    KernEntry *e = &fc->kern[slot];

    if (e->key == key) {
        return e->value;
    }
    e->value = stbtt_GetCodepointKernAdvance(&fc->info, (int)a, (int)b);
    e->key = key;
    return e->value;
}

static bool atlas_alloc(Face *fc, int w, int h, int *x, int *y)
{
    if (w + 2 > ATLAS_W) {
        return false;
    }
    if (fc->pen_x + w + 2 > ATLAS_W) {
        fc->pen_x = 2;
        fc->pen_y += fc->row_h + 2;
        fc->row_h = 0;
    }
    if (fc->pen_y + h + 2 > ATLAS_H) {
        return false;
    }
    *x = fc->pen_x;
    *y = fc->pen_y;
    fc->pen_x += w + 2;
    if (h > fc->row_h) {
        fc->row_h = h;
    }
    return true;
}

static Glyph *glyph_get(Face *fc, uint32_t cp, float size, float ps)
{
    int px = (int)lroundf(size * ps);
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
    e = map_find(fc, key, true);
    if (e == NULL) {
        return NULL;
    }
    if (e->glyph.ready) {
        return &e->glyph;
    }

    scale = stbtt_ScaleForPixelHeight(&fc->info, (float)px);
    stbtt_GetCodepointHMetrics(&fc->info, (int)cp, &adv, &lsb);
    advance = (float)adv * scale;

    bmp = stbtt_GetCodepointBitmapSubpixel(&fc->info, scale, scale, 0.0f, 0.0f,
                                           (int)cp, &w, &h, &xo, &yo);
    if (bmp == NULL || w == 0 || h == 0) {
        if (bmp != NULL) {
            stbtt_FreeBitmap(bmp, NULL);
        }
        memset(&e->glyph, 0, sizeof(e->glyph));
        e->glyph.adv = advance / ps;
        e->glyph.ready = true;
        return &e->glyph;
    }
    {
        int ax = 0, ay = 0;
        int row;
        if (!atlas_alloc(fc, w, h, &ax, &ay)) {
            stbtt_FreeBitmap(bmp, NULL);
            return NULL;
        }
        for (row = 0; row < h; row++) {
            unsigned char *dst =
                fc->atlas + (((size_t)(ay + row) * ATLAS_W) + ax) * 4;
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
        fc->dirty = true;
        if (ax < fc->dirty_x0) {
            fc->dirty_x0 = ax;
        }
        if (ay < fc->dirty_y0) {
            fc->dirty_y0 = ay;
        }
        if (ax + w > fc->dirty_x1) {
            fc->dirty_x1 = ax + w;
        }
        if (ay + h > fc->dirty_y1) {
            fc->dirty_y1 = ay + h;
        }
        e->glyph.u0 = (float)ax / (float)ATLAS_W;
        e->glyph.v0 = (float)ay / (float)ATLAS_H;
        e->glyph.u1 = (float)(ax + w) / (float)ATLAS_W;
        e->glyph.v1 = (float)(ay + h) / (float)ATLAS_H;
        e->glyph.xoff = (float)xo / ps;
        e->glyph.yoff = (float)yo / ps;
        e->glyph.adv = advance / ps;
        e->glyph.w = w;
        e->glyph.h = h;
        e->glyph.ready = true;
        stbtt_FreeBitmap(bmp, NULL);
    }
    return &e->glyph;
}

static float metrics_scale(Face *fc, float ps, float size)
{
    int px = (int)lroundf(size * ps);
    if (px < 1) {
        px = 1;
    }
    return stbtt_ScaleForPixelHeight(&fc->info, (float)px) / ps;
}

static float advance_at(Face *fc, float ps, float size, const char **s,
                        uint32_t *out_cp)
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
    gl = glyph_get(fc, cp, size, ps);
    if (gl == NULL) {
        gl = glyph_get(fc, '?', size, ps);
    }
    if (gl != NULL) {
        adv = gl->adv;
    }
    return adv;
}

static float face_measure(Face *fc, float ps, float size, const char *text)
{
    const char *s = text;
    float width = 0.0f;
    float ms = metrics_scale(fc, ps, size);
    uint32_t cp = 0;

    if (text == NULL) {
        return 0.0f;
    }
    while (*s != '\0') {
        uint32_t next_cp;
        width += advance_at(fc, ps, size, &s, &cp);
        if (*s != '\0') {
            const char *save = s;
            next_cp = utf8_next(&save);
            width += face_kern(fc, cp, next_cp) * ms;
        }
    }
    return width;
}

float font_measure(Font *f, float size, const char *text)
{
    return face_measure(&f->faces[0], f->pixel_scale, size, text);
}

/* Width in the same face that font_text_weight draws with, so a button
 * label is never ellipsized when it fits its own width. */
float font_measure_weight(Font *f, float size, const char *text, float weight)
{
    int fi = 0;

    if (weight > 0.29f) {
        fi = 2;
    } else if (weight > 0.05f) {
        fi = 1;
    }
    if (!f->faces[fi].ok) {
        fi = 0;
    }
    return face_measure(&f->faces[fi], f->pixel_scale, size, text);
}

float font_line_height(Font *f, float size)
{
    Face *fc = &f->faces[0];
    float s = metrics_scale(fc, f->pixel_scale, size);
    return (fc->ascent - fc->descent + fc->gap) * s;
}

static void face_draw(Gfx *g, Face *fc, float ps, float x, float baseline,
                      float size, Col c, const char *text)
{
    const char *s = text;
    float pen = x;
    float ms = metrics_scale(fc, ps, size);
    uint32_t prev = 0;

    if (text == NULL || !fc->ok) {
        return;
    }
    /* Land the text on the device pixel grid so glyphs stay sharp. */
    pen = roundf(pen * ps) / ps;
    baseline = roundf(baseline * ps) / ps;
    while (*s != '\0') {
        const char *save = s;
        uint32_t cp = utf8_next(&s);
        Glyph *gl;

        if (cp == 0) {
            break;
        }
        if (prev != 0) {
            pen += face_kern(fc, prev, cp) * ms;
        }
        gl = glyph_get(fc, cp, size, ps);
        if (gl == NULL) {
            gl = glyph_get(fc, '?', size, ps);
        }
        if (gl != NULL && gl->w > 0) {
            float gx = roundf((pen + gl->xoff) * ps) / ps;
            float gy = roundf((baseline + gl->yoff) * ps) / ps;
            gfx_image_uv(g, fc->tex,
                         rect(gx, gy, (float)gl->w / ps, (float)gl->h / ps),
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

void font_draw(Gfx *g, Font *f, float x, float baseline, float size, Col c,
               const char *text)
{
    face_draw(g, &f->faces[0], f->pixel_scale, x, baseline, size, c, text);
}

/* Copy at most max_w worth of UTF-8 text plus an ellipsis into out. */
static void ellipsize(Face *fc, float ps, float size, const char *text,
                      float max_w, char *out, size_t out_size)
{
    const char *s = text;
    float width = 0.0f;
    float ms = metrics_scale(fc, ps, size);
    size_t used = 0;
    float ell_w = face_measure(fc, ps, size, "\xE2\x80\xA6");
    uint32_t prev = 0;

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
    if (face_measure(fc, ps, size, text) <= max_w) {
        lm_copy(out, out_size, text);
        return;
    }
    if (max_w < ell_w + 1.0f) {
        out[0] = '\0';
        return;
    }
    /* Walk the string once: advance and kerning come from the caches, so a
     * long title costs no repeated font lookups. */
    while (*s != '\0') {
        const char *start = s;
        uint32_t cp;
        float adv = advance_at(fc, ps, size, &s, &cp);
        size_t bytes = (size_t)(s - start);
        if (prev != 0) {
            adv += face_kern(fc, prev, cp) * ms;
        }
        if (width + adv > max_w - ell_w) {
            break;
        }
        if (used + bytes + 4 >= out_size) {
            break;
        }
        memcpy(out + used, start, bytes);
        used += bytes;
        width += adv;
        prev = cp;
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
    float ps = f->pixel_scale;
    int fi = 0;
    Face *fc;
    float asc;
    float desc;
    float baseline;

    if (text == NULL || text[0] == '\0') {
        return;
    }
    /* Pick a real face by weight: regular, semibold, bold. */
    if (weight > 0.29f) {
        fi = 2;
    } else if (weight > 0.05f) {
        fi = 1;
    }
    if (!f->faces[fi].ok) {
        fi = 0;
    }
    fc = &f->faces[fi];
    asc = fc->ascent * metrics_scale(fc, ps, size);
    desc = -fc->descent * metrics_scale(fc, ps, size);
    baseline = box.y + box.h * 0.5f + (asc - desc) * 0.5f;

    ellipsize(fc, ps, size, text, box.w, buf, sizeof(buf));
    if (buf[0] == '\0') {
        return;
    }
    w = face_measure(fc, ps, size, buf);
    if (align == 1) {
        x = box.x + (box.w - w) * 0.5f;
    } else if (align == 2) {
        x = box.x + box.w - w;
    } else {
        x = box.x;
    }
    face_draw(g, fc, ps, x, baseline, size, c, buf);
    if (f->synthetic && weight > 0.0f) {
        face_draw(g, fc, ps, x + weight, baseline, size, c, buf);
    }
}
