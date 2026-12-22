/*
 * img.h - small image helpers (decode, resize, square cover, PNG write).
 */
#ifndef LM_IMG_H
#define LM_IMG_H

#include <stdbool.h>
#include <stddef.h>

/* Decode PNG, JPEG, BMP, GIF or TGA. Returns RGBA (top row first).
 * The result is scaled down to max_side pixels on its long edge. */
unsigned char *lm_img_load_rgba(const char *path, int max_side, int *w, int *h);

/* Decode from memory. Same rules as lm_img_load_rgba. */
unsigned char *lm_img_load_rgba_mem(const unsigned char *data, size_t len,
                                    int max_side, int *w, int *h);

/* Resample RGBA with bilinear filtering. */
unsigned char *lm_img_resize(const unsigned char *src, int sw, int sh, int dw,
                             int dh);

/* Cut the square cover out of a YouTube thumbnail and scale it to size. */
unsigned char *lm_img_cover_square(const unsigned char *rgba, int sw, int sh,
                                   int size);

/* Write a PNG. Rows are bottom-up (OpenGL order) and alpha is dropped. */
bool lm_img_write_png(const char *path, int w, int h, unsigned char *rgba);

/* Write RGBA pixels as they are (first row is the top row). */
bool lm_img_write_png_topdown(const char *path, int w, int h,
                              const unsigned char *rgba);

#endif
