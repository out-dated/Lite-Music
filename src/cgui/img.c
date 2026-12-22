/*
 * img.c - image decode, resize and cover crop for the Windows build.
 * macOS uses ImageIO and CoreGraphics for the same jobs; the PNG writer is
 * also used on macOS to dump the icon atlas.
 */
#include "img.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

static unsigned char *resize_impl(const unsigned char *src, int sw, int sh,
                                  int dw, int dh)
{
    unsigned char *dst;
    int x;
    int y;

    if (src == NULL || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) {
        return NULL;
    }
    dst = malloc((size_t)dw * (size_t)dh * 4);
    if (dst == NULL) {
        return NULL;
    }
    for (y = 0; y < dh; y++) {
        float fy = (((float)y + 0.5f) * (float)sh / (float)dh) - 0.5f;
        int y0 = (int)floorf(fy);
        float wy = fy - (float)y0;
        int y1;
        if (y0 < 0) {
            y0 = 0;
            wy = 0.0f;
        }
        y1 = y0 + 1;
        if (y1 >= sh) {
            y1 = sh - 1;
        }
        if (y0 >= sh) {
            y0 = sh - 1;
        }
        for (x = 0; x < dw; x++) {
            float fx = (((float)x + 0.5f) * (float)sw / (float)dw) - 0.5f;
            int x0 = (int)floorf(fx);
            float wx = fx - (float)x0;
            int x1;
            const unsigned char *p00;
            const unsigned char *p10;
            const unsigned char *p01;
            const unsigned char *p11;
            unsigned char *d = dst + ((size_t)y * (size_t)dw + (size_t)x) * 4;
            int c;
            if (x0 < 0) {
                x0 = 0;
                wx = 0.0f;
            }
            x1 = x0 + 1;
            if (x1 >= sw) {
                x1 = sw - 1;
            }
            if (x0 >= sw) {
                x0 = sw - 1;
            }
            p00 = src + ((size_t)y0 * (size_t)sw + (size_t)x0) * 4;
            p10 = src + ((size_t)y0 * (size_t)sw + (size_t)x1) * 4;
            p01 = src + ((size_t)y1 * (size_t)sw + (size_t)x0) * 4;
            p11 = src + ((size_t)y1 * (size_t)sw + (size_t)x1) * 4;
            for (c = 0; c < 4; c++) {
                float top = (float)p00[c] + ((float)p10[c] - (float)p00[c]) * wx;
                float bot = (float)p01[c] + ((float)p11[c] - (float)p01[c]) * wx;
                float v = top + (bot - top) * wy;
                if (v < 0.0f) {
                    v = 0.0f;
                }
                if (v > 255.0f) {
                    v = 255.0f;
                }
                d[c] = (unsigned char)(v + 0.5f);
            }
        }
    }
    return dst;
}

unsigned char *lm_img_resize(const unsigned char *src, int sw, int sh, int dw,
                             int dh)
{
    return resize_impl(src, sw, sh, dw, dh);
}

static unsigned char *decode_mem(const unsigned char *data, size_t len,
                                 int max_side, int *w, int *h)
{
    int sw = 0;
    int sh = 0;
    unsigned char *px;
    unsigned char *out;

    if (data == NULL || len == 0 || len > (size_t)0x7fffffff) {
        return NULL;
    }
    px = stbi_load_from_memory(data, (int)len, &sw, &sh, NULL, 4);
    if (px == NULL || sw <= 0 || sh <= 0) {
        stbi_image_free(px);
        return NULL;
    }
    if (max_side > 0 && (sw > max_side || sh > max_side)) {
        int dw = sw;
        int dh = sh;
        if (sw >= sh) {
            dw = max_side;
            dh = (int)((double)sh * (double)max_side / (double)sw + 0.5);
        } else {
            dh = max_side;
            dw = (int)((double)sw * (double)max_side / (double)sh + 0.5);
        }
        if (dw < 1) {
            dw = 1;
        }
        if (dh < 1) {
            dh = 1;
        }
        out = resize_impl(px, sw, sh, dw, dh);
        stbi_image_free(px);
        if (out == NULL) {
            return NULL;
        }
        *w = dw;
        *h = dh;
        return out;
    }
    *w = sw;
    *h = sh;
    return px;
}

unsigned char *lm_img_load_rgba_mem(const unsigned char *data, size_t len,
                                    int max_side, int *w, int *h)
{
    return decode_mem(data, len, max_side, w, h);
}

unsigned char *lm_img_load_rgba(const char *path, int max_side, int *w, int *h)
{
    FILE *f;
    long size;
    unsigned char *buf;
    size_t got;
    unsigned char *out;

    if (path == NULL) {
        return NULL;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    size = ftell(f);
    if (size <= 0 || size > 64L * 1024L * 1024L) {
        fclose(f);
        return NULL;
    }
    rewind(f);
    buf = malloc((size_t)size);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    got = fread(buf, 1, (size_t)size, f);
    fclose(f);
    if (got != (size_t)size) {
        free(buf);
        return NULL;
    }
    out = decode_mem(buf, got, max_side, w, h);
    free(buf);
    return out;
}

/* Same idea as cover_crop in thumbs.c: find the sharp square cover in the
 * middle of a padded YouTube thumbnail. */
unsigned char *lm_img_cover_square(const unsigned char *rgba, int sw, int sh,
                                   int size)
{
    enum { AW = 128 };
    unsigned char *small;
    double diff[AW];
    int ah;
    int x;
    int y;
    int first = -1;
    int last = -1;
    bool padded = false;
    double side;
    double cx;
    double cy;
    double scale;
    unsigned char *out;
    int max_all;
    double dummy;

    if (rgba == NULL || sw <= 0 || sh <= 0 || size <= 0) {
        return NULL;
    }
    side = (double)(sw < sh ? sw : sh);
    max_all = (sw > sh ? sw : sh);
    cx = ((double)sw - side) * 0.5;
    cy = ((double)sh - side) * 0.5;
    ah = (int)lround((double)AW * (double)sh / (double)sw);
    if (ah < 8) {
        ah = 8;
    }
    small = resize_impl(rgba, sw, sh, AW, ah);
    if (small != NULL) {
        for (x = 1; x < AW; x++) {
            double d = 0.0;
            for (y = 0; y < ah; y++) {
                const unsigned char *c = small + ((size_t)y * AW + (size_t)x) * 4;
                const unsigned char *p = c - 4;
                double l1 = ((double)c[0] + c[1] + c[2]) / 3.0;
                double l2 = ((double)p[0] + p[1] + p[2]) / 3.0;
                d += fabs(l1 - l2);
            }
            diff[x] = d / (double)ah;
        }
        free(small);
        for (x = 1; x < AW; x++) {
            if (diff[x] > 1.0) {
                if (first < 0) {
                    first = x;
                }
                last = x;
            }
        }
        if (first >= 6 && last > first && AW - 1 - last >= 6) {
            double band = (double)(last - first);
            double mid = (double)(first + last) * 0.5 - (double)AW * 0.5;
            double tail = 0.0;
            bool flat = true;
            for (x = 1; x < first; x++) {
                if (diff[x] > tail) {
                    tail = diff[x];
                }
            }
            for (x = last + 1; x < AW; x++) {
                if (diff[x] > tail) {
                    tail = diff[x];
                }
            }
            if (tail >= 0.75) {
                flat = false;
            }
            if (flat && band >= 0.30 * AW && band <= 0.88 * AW &&
                fabs(mid) <= 0.05 * AW) {
                padded = true;
            }
        }
        if (padded) {
            side = (double)(last - first) * (double)sw / (double)AW;
            if (side > (double)sh) {
                side = (double)sh;
            }
            cx = (double)first * (double)sw / (double)AW;
            cy = ((double)sh - side) * 0.5;
        }
    }
    if (cx < 0.0) {
        cx = 0.0;
    }
    if (cy < 0.0) {
        cy = 0.0;
    }
    (void)max_all;
    (void)dummy;
    scale = side / (double)size;
    out = malloc((size_t)size * (size_t)size * 4);
    if (out == NULL) {
        return NULL;
    }
    for (y = 0; y < size; y++) {
        float sy = (float)(cy + ((double)y + 0.5) * scale - 0.5);
        int y0 = (int)floorf(sy);
        float wy = sy - (float)y0;
        int y1;
        if (y0 < 0) {
            y0 = 0;
            wy = 0.0f;
        }
        y1 = y0 + 1;
        if (y1 >= sh) {
            y1 = sh - 1;
        }
        if (y0 >= sh) {
            y0 = sh - 1;
        }
        for (x = 0; x < size; x++) {
            float sx = (float)(cx + ((double)x + 0.5) * scale - 0.5);
            int x0 = (int)floorf(sx);
            float wx = sx - (float)x0;
            int x1;
            const unsigned char *p00;
            const unsigned char *p10;
            const unsigned char *p01;
            const unsigned char *p11;
            unsigned char *d = out + ((size_t)y * (size_t)size + (size_t)x) * 4;
            int c;
            if (x0 < 0) {
                x0 = 0;
                wx = 0.0f;
            }
            x1 = x0 + 1;
            if (x1 >= sw) {
                x1 = sw - 1;
            }
            if (x0 >= sw) {
                x0 = sw - 1;
            }
            p00 = rgba + ((size_t)y0 * (size_t)sw + (size_t)x0) * 4;
            p10 = rgba + ((size_t)y0 * (size_t)sw + (size_t)x1) * 4;
            p01 = rgba + ((size_t)y1 * (size_t)sw + (size_t)x0) * 4;
            p11 = rgba + ((size_t)y1 * (size_t)sw + (size_t)x1) * 4;
            for (c = 0; c < 4; c++) {
                float top = (float)p00[c] + ((float)p10[c] - (float)p00[c]) * wx;
                float bot = (float)p01[c] + ((float)p11[c] - (float)p01[c]) * wx;
                float v = top + (bot - top) * wy;
                if (v < 0.0f) {
                    v = 0.0f;
                }
                if (v > 255.0f) {
                    v = 255.0f;
                }
                d[c] = (unsigned char)(v + 0.5f);
            }
        }
    }
    return out;
}

bool lm_img_write_png_topdown(const char *path, int w, int h,
                              const unsigned char *rgba)
{
    if (path == NULL || w <= 0 || h <= 0 || rgba == NULL) {
        return false;
    }
    return stbi_write_png(path, w, h, 4, rgba, w * 4) != 0;
}

bool lm_img_write_png(const char *path, int w, int h, unsigned char *rgba)
{
    unsigned char *fixed;
    int row;
    int col;
    int ok;

    if (path == NULL || w <= 0 || h <= 0 || rgba == NULL) {
        return false;
    }
    fixed = malloc((size_t)w * (size_t)h * 4);
    if (fixed == NULL) {
        return false;
    }
    for (row = 0; row < h; row++) {
        const unsigned char *src = rgba + (size_t)(h - 1 - row) * (size_t)w * 4;
        unsigned char *dst = fixed + (size_t)row * (size_t)w * 4;
        for (col = 0; col < w; col++) {
            dst[col * 4 + 0] = src[col * 4 + 0];
            dst[col * 4 + 1] = src[col * 4 + 1];
            dst[col * 4 + 2] = src[col * 4 + 2];
            dst[col * 4 + 3] = 255;
        }
    }
    ok = stbi_write_png(path, w, h, 4, fixed, w * 4);
    free(fixed);
    return ok != 0;
}
