#include "icons.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gl3.h"

#ifndef _WIN32
#include <CoreGraphics/CoreGraphics.h>
#endif

#include "img.h"
#include "litemusic/os_paths.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL 64
#define COLS 8
#define ROWS 8
#define ATLAS (CELL * COLS)

typedef struct IconDef {
    const char *path;
    bool fill;
} IconDef;

/* 24x24 grid. M/L/C/Z build a path, O is a stroked circle, D is a filled
 * dot and R a filled rounded rectangle. */
static const IconDef DEFS[ICO_COUNT] = {
    [ICO_NONE] = {NULL, false},
    [ICO_SEARCH] = {"O 11 11 7.2 M 16.1 16.1 L 20.5 20.5", false},
    [ICO_HOME] = {"M 3.6 10.9 L 12 3.8 L 20.4 10.9 "
                  "M 5.6 9.6 L 5.6 20.2 L 18.4 20.2 L 18.4 9.6 "
                  "M 9.8 20.2 L 9.8 14.2 L 14.2 14.2 L 14.2 20.2",
                  false},
    [ICO_LIBRARY] = {"M 5.2 4.4 C 5.2 3.2 6.2 2.3 7.4 2.3 L 19.4 2.3 "
                     "L 19.4 21.7 L 7.4 21.7 C 6.2 21.7 5.2 20.8 5.2 19.6 Z "
                     "M 5.2 18.2 C 5.2 16.9 6.2 16 7.4 16 L 19.4 16",
                     false},
    [ICO_SETTINGS] = {"M 4 7.2 L 6.7 7.2 M 11.3 7.2 L 20 7.2 "
                      "O 9 7.2 2.1 "
                      "M 4 12 L 12.9 12 M 17.5 12 L 20 12 "
                      "O 15.2 12 2.1 "
                      "M 4 16.8 L 4.9 16.8 M 9.5 16.8 L 20 16.8 "
                      "O 7.2 16.8 2.1",
                      false},
    [ICO_PLAY] = {"M 8.4 5.2 L 18.8 12 L 8.4 18.8 Z", true},
    [ICO_PAUSE] = {"R 7 5.4 3.6 13.2 1.7 R 13.4 5.4 3.6 13.2 1.7", true},
    [ICO_NEXT] = {"M 5.8 5.3 L 14.2 12 L 5.8 18.7 Z "
                  "R 16.4 5.3 2.4 13.4 1.1",
                  true},
    [ICO_PREV] = {"M 18.2 5.3 L 9.8 12 L 18.2 18.7 Z "
                  "R 5.2 5.3 2.4 13.4 1.1",
                  true},
    [ICO_VOLUME] = {"M 11.4 4.6 L 6.8 8.6 L 3.2 8.6 L 3.2 15.4 "
                    "L 6.8 15.4 L 11.4 19.4 Z "
                    "M 14.4 8.6 C 15.9 9.9 15.9 14.1 14.4 15.4 "
                    "M 17.2 6.2 C 20.2 8.6 20.2 15.4 17.2 17.8",
                    true},
    [ICO_VOLUME_MUTE] = {"M 11.4 4.6 L 6.8 8.6 L 3.2 8.6 L 3.2 15.4 "
                         "L 6.8 15.4 L 11.4 19.4 Z "
                         "M 16.2 9.6 L 20.8 14.6 M 20.8 9.6 L 16.2 14.6",
                         true},
    [ICO_HEART] = {"M 12 20.2 C 9.2 17.8 3.6 14.2 3.6 9.2 "
                   "C 3.6 6.2 5.9 4 8.6 4 C 10.3 4 11.4 4.9 12 5.9 "
                   "C 12.6 4.9 13.7 4 15.4 4 C 18.1 4 20.4 6.2 20.4 9.2 "
                   "C 20.4 14.2 14.8 17.8 12 20.2 Z",
                   false},
    [ICO_HEART_FILL] = {"M 12 20.2 C 9.2 17.8 3.6 14.2 3.6 9.2 "
                        "C 3.6 6.2 5.9 4 8.6 4 C 10.3 4 11.4 4.9 12 5.9 "
                        "C 12.6 4.9 13.7 4 15.4 4 C 18.1 4 20.4 6.2 "
                        "20.4 9.2 C 20.4 14.2 14.8 17.8 12 20.2 Z",
                        true},
    [ICO_QUEUE] = {"M 3.8 6.4 L 14.6 6.4 M 3.8 11 L 12.4 11 "
                   "M 3.8 15.6 L 12.4 15.6 M 16.8 18.2 L 16.8 7 "
                   "L 20.4 6.2 L 20.4 17 D 16.8 18.4 1.9 D 20.4 17.2 1.7",
                   false},
    [ICO_DOWNLOAD] = {"M 12 3.6 L 12 14.8 M 7.6 10.6 L 12 15 L 16.4 10.6 "
                      "M 4.6 18.6 L 4.6 19.9 L 19.4 19.9 L 19.4 18.6",
                      false},
    [ICO_MORE] = {"D 6.2 12 1.6 D 12 12 1.6 D 17.8 12 1.6", true},
    [ICO_CLOSE] = {"M 6.4 6.4 L 17.6 17.6 M 17.6 6.4 L 6.4 17.6", false},
    [ICO_CHEVRON_DOWN] = {"M 6.6 9.6 L 12 15 L 17.4 9.6", false},
    [ICO_CHEVRON_UP] = {"M 6.6 14.4 L 12 9 L 17.4 14.4", false},
    [ICO_CHEVRON_LEFT] = {"M 14.4 6.6 L 9 12 L 14.4 17.4", false},
    [ICO_CHEVRON_RIGHT] = {"M 9.6 6.6 L 15 12 L 9.6 17.4", false},
    [ICO_CLOCK] = {"O 12 12 8.4 M 12 7.2 L 12 12.2 L 15.4 14.2", false},
    [ICO_NOTE] = {"M 9.4 17.6 L 9.4 6.4 L 19 4.4 L 19 15.6 "
                  "D 7.4 17.8 2.1 D 17 15.8 2.1",
                  true},
    [ICO_RADIO] = {"O 12 12 2.1 "
                   "M 8.3 7.9 C 6.2 10 6.2 14 8.3 16.1 "
                   "M 15.7 7.9 C 17.8 10 17.8 14 15.7 16.1 "
                   "M 5.6 5.2 C 2.6 8.4 2.6 15.6 5.6 18.8 "
                   "M 18.4 5.2 C 21.4 8.4 21.4 15.6 18.4 18.8",
                   false},
    [ICO_EQ] = {"M 5.4 19.4 L 5.4 11.4 M 10.2 19.4 L 10.2 4.8 "
                "M 15 19.4 L 15 13.6 M 19.8 19.4 L 19.8 8.4",
                false},
    [ICO_TRASH] = {"M 4 6.6 L 20 6.6 M 9.2 6.6 L 9.2 4.4 L 14.8 4.4 "
                   "L 14.8 6.6 M 6.2 6.6 L 7.2 20.2 L 16.8 20.2 "
                   "L 17.8 6.6 M 10 10.4 L 10.4 16.6 "
                   "M 14 10.4 L 13.6 16.6",
                   false},
    [ICO_EXTERNAL] = {"M 13.8 4.2 L 19.8 4.2 L 19.8 10.2 "
                      "M 19.8 4.2 L 11 13 M 17.6 14 L 17.6 19.6 "
                      "L 4.4 19.6 L 4.4 6.4 L 10 6.4",
                      false},
    [ICO_CHECK] = {"M 5 12.6 L 9.8 17.4 L 19.2 7.2", false},
    [ICO_FOLDER] = {"M 3.8 7.2 C 3.8 6.1 4.7 5.2 5.8 5.2 L 9.6 5.2 "
                    "L 11.8 7.8 L 18.2 7.8 C 19.3 7.8 20.2 8.7 20.2 9.8 "
                    "L 20.2 17.8 C 20.2 18.9 19.3 19.8 18.2 19.8 "
                    "L 5.8 19.8 C 4.7 19.8 3.8 18.9 3.8 17.8 Z",
                    false},
    [ICO_INFO] = {"O 12 12 8.4 M 12 11.2 L 12 16.6 D 12 8 1.15", false},
    [ICO_ALERT] = {"O 12 12 8.4 M 12 7.2 L 12 12.8 D 12 16.2 1.15", false},
    [ICO_PLUS] = {"M 12 5 L 12 19 M 5 12 L 19 12", false},
    [ICO_SEARCH_OFF] = {"O 11 11 7.2 M 16.1 16.1 L 20.5 20.5 "
                        "M 4.8 4.8 L 17.2 17.2",
                        false},
    [ICO_DISC] = {"O 12 12 8.4 O 12 12 2.4", false},
    [ICO_SHUFFLE] = {"M 3.6 7.2 L 8.2 7.2 C 12.2 7.2 12.4 16.8 16.4 16.8 "
                     "L 20.4 16.8 M 17.6 14 L 20.5 16.8 L 17.6 19.6 "
                     "M 3.6 16.8 L 8.2 16.8 C 10.1 16.8 11.3 15.2 12.3 13.4 "
                     "M 14.5 9.8 C 15.2 8.2 15.9 7.2 16.4 7.2 L 20.4 7.2 "
                     "M 17.6 4.4 L 20.5 7.2 L 17.6 10",
                     false},
    [ICO_REPEAT] = {"M 4.6 11.6 L 4.6 9.8 C 4.6 8.3 5.8 7.1 7.3 7.1 "
                    "L 18.6 7.1 M 16 4.5 L 18.6 7.1 L 16 9.7 "
                    "M 19.4 12.4 L 19.4 14.2 C 19.4 15.7 18.2 16.9 16.7 16.9 "
                    "L 5.4 16.9 M 8 19.5 L 5.4 16.9 L 8 14.3",
                    false},
    [ICO_USER] = {"O 12 8.4 3.8 M 4.8 19.8 C 5.4 16 8.3 14 12 14 "
                  "C 15.7 14 18.6 16 19.2 19.8",
                  false},
    [ICO_PLAYLIST] = {"M 4 6.6 L 15.2 6.6 M 4 11.4 L 12.4 11.4 "
                      "M 4 16.2 L 10.8 16.2 M 16.6 12.6 L 16.6 20 "
                      "M 12.9 16.3 L 20.3 16.3",
                      false},
    [ICO_BELL] = {"M 6.2 16.4 L 6.2 11.2 C 6.2 7.8 8.6 5.2 12 5.2 "
                  "C 15.4 5.2 17.8 7.8 17.8 11.2 L 17.8 16.4 L 19.6 18.4 "
                  "L 4.4 18.4 Z M 10 20.6 C 10.4 21.4 11.1 21.8 12 21.8 "
                  "C 12.9 21.8 13.6 21.4 14 20.6",
                  false},
};

#ifdef _WIN32
/* Windows: the atlas is pre-rendered from the same paths (packaging/
 * icons-atlas.png) and loaded with stb_image. */
static bool icons_load(Icons *ic, const char *path, char *err, size_t err_size)
{
    unsigned char *pixels;
    int w = 0;
    int h = 0;
    int i;

    pixels = lm_img_load_rgba(path, 0, &w, &h);
    if (pixels == NULL || w != ATLAS || h != ATLAS) {
        free(pixels);
        return false;
    }
    glGenTextures(1, (GLuint *)&ic->tex);
    glBindTexture(GL_TEXTURE_2D, ic->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS, ATLAS, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(pixels);
    for (i = 0; i < ICO_COUNT; i++) {
        int col = i % COLS;
        int row = i / COLS;
        ic->uv[i][0] = v2((float)(col * CELL) / (float)ATLAS,
                          (float)(row * CELL) / (float)ATLAS);
        ic->uv[i][1] = v2((float)((col + 1) * CELL) / (float)ATLAS,
                          (float)((row + 1) * CELL) / (float)ATLAS);
    }
    (void)err;
    (void)err_size;
    return true;
}

bool icons_init(Icons *ic, char *err, size_t err_size)
{
    char exe[1024];
    char path[1200];
    static const char *const rel[] = {
        "%s/resources/icons-atlas.png",
        "%s/../resources/icons-atlas.png",
        "packaging/icons-atlas.png",
        "../packaging/icons-atlas.png",
    };
    size_t i;

    memset(ic, 0, sizeof(*ic));
    lm_os_exe_dir(exe, sizeof(exe));
    for (i = 0; i < sizeof(rel) / sizeof(rel[0]); i++) {
        snprintf(path, sizeof(path), rel[i], exe);
        if (icons_load(ic, path, err, err_size)) {
            return true;
        }
    }
    (void)snprintf(err, err_size, "icons: icons-atlas.png not found");
    return false;
}
#else
typedef struct Parser {
    const char *s;
    bool fill_mode;
    CGMutablePathRef path;
    CGContextRef ctx;
} Parser;

static void skip_ws(Parser *p)
{
    while (*p->s == ' ' || *p->s == ',' || *p->s == '\n') {
        p->s++;
    }
}

static float number(Parser *p)
{
    char *end = NULL;
    float v;

    skip_ws(p);
    v = strtof(p->s, &end);
    if (end == p->s) {
        return 0.0f;
    }
    p->s = end;
    return v;
}

static void add_ellipse(CGMutablePathRef path, float cx, float cy, float r)
{
    CGRect box = CGRectMake(cx - r, cy - r, r * 2.0f, r * 2.0f);
    CGPathAddEllipseInRect(path, NULL, box);
}

static void build_path(Parser *p)
{
    while (*p->s != '\0') {
        char cmd;
        skip_ws(p);
        cmd = *p->s++;
        if (cmd == 'M') {
            float x = number(p);
            float y = number(p);
            CGPathMoveToPoint(p->path, NULL, x, y);
        } else if (cmd == 'L') {
            float x = number(p);
            float y = number(p);
            CGPathAddLineToPoint(p->path, NULL, x, y);
        } else if (cmd == 'C') {
            float x1 = number(p);
            float y1 = number(p);
            float x2 = number(p);
            float y2 = number(p);
            float x = number(p);
            float y = number(p);
            CGPathAddCurveToPoint(p->path, NULL, x1, y1, x2, y2, x, y);
        } else if (cmd == 'Z') {
            CGPathCloseSubpath(p->path);
        } else if (cmd == 'O') {
            float x = number(p);
            float y = number(p);
            float r = number(p);
            add_ellipse(p->path, x, y, r);
        } else if (cmd == 'D') {
            float x = number(p);
            float y = number(p);
            float r = number(p);
            CGContextFillEllipseInRect(p->ctx,
                                       CGRectMake(x - r, y - r, r * 2.0f,
                                                  r * 2.0f));
        } else if (cmd == 'R') {
            float x = number(p);
            float y = number(p);
            float w = number(p);
            float h = number(p);
            float r = number(p);
            CGPathRef box = CGPathCreateWithRoundedRect(
                CGRectMake(x, y, w, h), r, r, NULL);
            CGContextAddPath(p->ctx, box);
            CGContextFillPath(p->ctx);
            CGPathRelease(box);
        } else {
            break;
        }
    }
}

bool icons_init(Icons *ic, char *err, size_t err_size)
{
    unsigned char *pixels;
    CGColorSpaceRef space;
    CGContextRef ctx;
    size_t stride;
    int i;

    memset(ic, 0, sizeof(*ic));
    stride = (size_t)ATLAS * 4;
    pixels = calloc(1, stride * ATLAS);
    if (pixels == NULL) {
        (void)snprintf(err, err_size, "icons: out of memory");
        return false;
    }
    space = CGColorSpaceCreateDeviceRGB();
    ctx = CGBitmapContextCreate(pixels, ATLAS, ATLAS, 8, stride, space,
                                kCGImageAlphaPremultipliedLast |
                                    kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (ctx == NULL) {
        free(pixels);
        (void)snprintf(err, err_size, "icons: no bitmap context");
        return false;
    }
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetRGBFillColor(ctx, 1, 1, 1, 1);
    CGContextSetRGBStrokeColor(ctx, 1, 1, 1, 1);

    for (i = 1; i < ICO_COUNT; i++) {
        const IconDef *def = &DEFS[i];
        int col;
        int row;
        Parser p;
        CGMutablePathRef path;

        if (def->path == NULL) {
            continue;
        }
        col = i % COLS;
        row = i / COLS;
        CGContextSaveGState(ctx);
        CGContextTranslateCTM(ctx, (CGFloat)(col * CELL + 2),
                              (CGFloat)(ATLAS - row * CELL - 2));
        CGContextScaleCTM(ctx, (CGFloat)(CELL - 4) / 24.0f,
                          -(CGFloat)(CELL - 4) / 24.0f);
        path = CGPathCreateMutable();
        p.s = def->path;
        p.fill_mode = def->fill;
        p.path = path;
        p.ctx = ctx;
        build_path(&p);
        CGContextAddPath(ctx, path);
        if (def->fill) {
            CGContextFillPath(ctx);
            CGContextAddPath(ctx, path);
            CGContextSetLineWidth(ctx, 1.4f);
            CGContextSetLineJoin(ctx, kCGLineJoinRound);
            CGContextStrokePath(ctx);
        } else {
            CGContextSetLineWidth(ctx, 1.75f);
            CGContextSetLineCap(ctx, kCGLineCapRound);
            CGContextSetLineJoin(ctx, kCGLineJoinRound);
            CGContextStrokePath(ctx);
        }
        CGPathRelease(path);
        CGContextRestoreGState(ctx);

        ic->uv[i][0] = v2((float)(col * CELL) / (float)ATLAS,
                          (float)(row * CELL) / (float)ATLAS);
        ic->uv[i][1] = v2((float)((col + 1) * CELL) / (float)ATLAS,
                          (float)((row + 1) * CELL) / (float)ATLAS);
    }
    CGContextRelease(ctx);

    /* CoreGraphics stores premultiplied RGBA. Unpremultiply for the normal
     * SRC_ALPHA blend the renderer uses. */
    for (i = 0; i < ATLAS * ATLAS; i++) {
        unsigned char *px = pixels + (size_t)i * 4;
        unsigned int a = px[3];
        if (a == 0 || a == 255) {
            continue;
        }
        px[0] = (unsigned char)((unsigned int)px[0] * 255u / a);
        px[1] = (unsigned char)((unsigned int)px[1] * 255u / a);
        px[2] = (unsigned char)((unsigned int)px[2] * 255u / a);
    }

    {
        /* Dev helper: write the atlas so the Windows build can load it. */
        const char *dump = getenv("LM_ICONS_OUT");
        if (dump != NULL && dump[0] != '\0') {
            (void)lm_img_write_png_topdown(dump, ATLAS, ATLAS, pixels);
        }
    }
    glGenTextures(1, (GLuint *)&ic->tex);
    glBindTexture(GL_TEXTURE_2D, ic->tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS, ATLAS, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(pixels);
    return true;
}

#endif

void icons_shutdown(Icons *ic)
{
    if (ic->tex != 0) {
        glDeleteTextures(1, &ic->tex);
    }
    memset(ic, 0, sizeof(*ic));
}

void icon_draw(Gfx *g, Icons *ic, Ico id, LRect box, Col c)
{
    float size = minf(box.w, box.h);
    LRect r;

    if (id <= ICO_NONE || id >= ICO_COUNT || ic->tex == 0) {
        return;
    }
    r.x = box.x + (box.w - size) * 0.5f;
    r.y = box.y + (box.h - size) * 0.5f;
    r.w = size;
    r.h = size;
    gfx_image_uv(g, ic->tex, r, 0.0f, false, ic->uv[id][0], ic->uv[id][1], c);
}

void icon_draw_centered(Gfx *g, Icons *ic, Ico id, float cx, float cy,
                        float size, Col c)
{
    icon_draw(g, ic, id, rect(cx - size * 0.5f, cy - size * 0.5f, size, size),
              c);
}
