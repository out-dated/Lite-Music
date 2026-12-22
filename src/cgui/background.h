/*
 * background.h - window background photo, blur and dim settings.
 *
 * Two images ship inside the app: a light one and a dark one. By default
 * the image follows the theme (light theme -> light image, dark theme ->
 * dark image). The user can also pick either image, a custom photo, or
 * turn the background off.
 */
#ifndef LM_BACKGROUND_H
#define LM_BACKGROUND_H

#include "lm.h"

typedef enum {
    BG_MODE_AUTO = 0,
    BG_MODE_LIGHT,
    BG_MODE_DARK,
    BG_MODE_CUSTOM,
    BG_MODE_NONE
} BgMode;

typedef struct Background {
    unsigned int tex;
    int width, height;
    char name[160];
    float blur; /* 0..1 */
    float dim;  /* 0..1 */
    bool dirty; /* settings need to be saved */
    int mode;        /* BgMode chosen by the user */
    int loaded_mode; /* mode of the texture currently loaded */
} Background;

void background_init(Background *b);
void background_load(Background *b);
void background_free(Background *b);
void background_sync(Background *b, bool dark);
void background_set_mode(Background *b, int mode);
bool background_set_image(Background *b, const char *src_path);
void background_remove(Background *b);
void background_save(Background *b);

#endif
