/*
 * background.c - a photo behind the glass.
 *
 * Two images are bundled inside the app (light.jpg and dark.jpg). By
 * default the image follows the theme. The user can choose either image,
 * pick a custom photo, or turn the background off. The chosen custom file
 * is copied into the app data folder, decoded with ImageIO (PNG, JPEG,
 * HEIC, TIFF, GIF, BMP) and uploaded as one GL texture.
 */
#include "background.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gl3.h"

#ifndef _WIN32
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <unistd.h>
#else
#include <io.h>
#endif

#include "img.h"
#include "litemusic/os_paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define BG_MAX_SIDE 1920

static void config_dir(char *out, size_t size)
{
    lm_os_config(out, size);
    lm_os_mkdirs(out);
}

static void conf_path(char *out, size_t size)
{
    char dir[1024];
    config_dir(dir, sizeof(dir));
    snprintf(out, size, "%s/background.conf", dir);
}

static void image_path(char *out, size_t size)
{
    char dir[1024];
    config_dir(dir, sizeof(dir));
    snprintf(out, size, "%s/background.img", dir);
}

/* Find a bundled background image next to the app or in the source tree. */
static bool builtin_path(char *out, size_t size, const char *file)
{
    char candidates[8][1200];
    char exe[1024];
    int count = 0;
    int i;

    lm_os_exe_dir(exe, sizeof(exe));
#ifdef _WIN32
    snprintf(candidates[count], sizeof(candidates[0]),
             "%s/resources/backgrounds/%s", exe, file);
    count++;
    snprintf(candidates[count], sizeof(candidates[0]),
             "%s/../resources/backgrounds/%s", exe, file);
    count++;
#else
    snprintf(candidates[count], sizeof(candidates[0]),
             "%s/../Resources/backgrounds/%s", exe, file);
    count++;
    snprintf(candidates[count], sizeof(candidates[0]),
             "%s/../packaging/backgrounds/%s", exe, file);
    count++;
#endif
    snprintf(candidates[count], sizeof(candidates[0]),
             "packaging/backgrounds/%s", file);
    count++;
    snprintf(candidates[count], sizeof(candidates[0]),
             "../packaging/backgrounds/%s", file);
    count++;

    for (i = 0; i < count; i++) {
        if (access(candidates[i], 4) == 0) {
            lm_copy(out, size, candidates[i]);
            return true;
        }
    }
    return false;
}

static void mode_name(int mode, char *out, size_t size)
{
    switch (mode) {
    case BG_MODE_LIGHT:
        lm_copy(out, size, "light");
        break;
    case BG_MODE_DARK:
        lm_copy(out, size, "dark");
        break;
    case BG_MODE_CUSTOM:
        lm_copy(out, size, "custom");
        break;
    case BG_MODE_NONE:
        lm_copy(out, size, "none");
        break;
    default:
        lm_copy(out, size, "auto");
        break;
    }
}

static int parse_mode(const char *text)
{
    if (strcmp(text, "light") == 0) {
        return BG_MODE_LIGHT;
    }
    if (strcmp(text, "dark") == 0) {
        return BG_MODE_DARK;
    }
    if (strcmp(text, "custom") == 0) {
        return BG_MODE_CUSTOM;
    }
    if (strcmp(text, "none") == 0) {
        return BG_MODE_NONE;
    }
    return BG_MODE_AUTO;
}

void background_init(Background *b)
{
    FILE *f;
    char path[1200];
    char line[512];
    bool mode_seen = false;

    memset(b, 0, sizeof(*b));
    b->blur = 0.0f;
    b->dim = 0.15f;
    b->mode = BG_MODE_AUTO;
    b->loaded_mode = -1;
    conf_path(path, sizeof(path));
    f = fopen(path, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *nl = strchr(line, '\n');
        if (nl != NULL) {
            *nl = '\0';
        }
        if (strncmp(line, "blur=", 5) == 0) {
            b->blur = clampf((float)atof(line + 5), 0.0f, 1.0f);
        } else if (strncmp(line, "dim=", 4) == 0) {
            b->dim = clampf((float)atof(line + 4), 0.0f, 0.9f);
        } else if (strncmp(line, "name=", 5) == 0) {
            lm_copy(b->name, sizeof(b->name), line + 5);
        } else if (strncmp(line, "mode=", 5) == 0) {
            b->mode = parse_mode(line + 5);
            mode_seen = true;
        }
    }
    fclose(f);
    /* Old settings files had no mode line. Use the built-in image that
     * follows the theme by default. The user can pick a custom photo again
     * from Settings or the command palette. */
    if (!mode_seen) {
        b->mode = BG_MODE_AUTO;
    }
}

void background_save(Background *b)
{
    FILE *f;
    char path[1200];
    char mode[24];

    conf_path(path, sizeof(path));
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    mode_name(b->mode, mode, sizeof(mode));
    fprintf(f, "blur=%.3f\ndim=%.3f\nmode=%s\nname=%s\n", b->blur, b->dim,
            mode, b->name);
    fclose(f);
    b->dirty = false;
}

static void release_tex(Background *b)
{
    if (b->tex != 0) {
        GLuint tex = (GLuint)b->tex;
        glDeleteTextures(1, &tex);
        b->tex = 0;
    }
    b->width = 0;
    b->height = 0;
}

/* Decode a picture file and upload it. Returns false when ImageIO cannot
 * read the file. */
static bool load_texture(Background *b, const char *path)
{
    GLuint tex = 0;
#ifdef _WIN32
    unsigned char *pixels;
    int w = 0;
    int h = 0;

    pixels = lm_img_load_rgba(path, BG_MAX_SIDE, &w, &h);
    if (pixels == NULL || w <= 0 || h <= 0) {
        free(pixels);
        return false;
    }
#else
    CFURLRef url;
    CGImageSourceRef src;
    CGImageRef img;
    CGContextRef ctx;
    CGColorSpaceRef space;
    unsigned char *pixels;
    size_t w, h, stride;

    url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    if (url == NULL) {
        return false;
    }
    src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (src == NULL) {
        return false;
    }
    {
        const void *keys[3] = {kCGImageSourceCreateThumbnailFromImageAlways,
                               kCGImageSourceThumbnailMaxPixelSize,
                               kCGImageSourceCreateThumbnailWithTransform};
        int maxpx = BG_MAX_SIDE;
        const void *vals[3] = {kCFBooleanTrue,
                               CFNumberCreate(NULL, kCFNumberIntType, &maxpx),
                               kCFBooleanTrue};
        CFDictionaryRef opts = CFDictionaryCreate(
            NULL, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
            &kCFTypeDictionaryValueCallBacks);
        img = CGImageSourceCreateThumbnailAtIndex(src, 0, opts);
        CFRelease(opts);
        CFRelease(vals[1]);
    }
    CFRelease(src);
    if (img == NULL) {
        return false;
    }
    w = CGImageGetWidth(img);
    h = CGImageGetHeight(img);
    if (w == 0 || h == 0 || w > 8192 || h > 8192) {
        CGImageRelease(img);
        return false;
    }
    stride = w * 4;
    pixels = calloc(1, stride * h);
    if (pixels == NULL) {
        CGImageRelease(img);
        return false;
    }
    space = CGColorSpaceCreateDeviceRGB();
    ctx = CGBitmapContextCreate(pixels, w, h, 8, stride, space,
                                kCGImageAlphaPremultipliedLast |
                                    kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(space);
    if (ctx == NULL) {
        free(pixels);
        CGImageRelease(img);
        return false;
    }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(ctx);
    CGImageRelease(img);
#endif

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(pixels);

    release_tex(b);
    b->tex = tex;
    b->width = (int)w;
    b->height = (int)h;
    return true;
}

void background_load(Background *b)
{
    (void)b;
}

/* Keep the loaded texture in step with the chosen mode and the theme. */
void background_sync(Background *b, bool dark)
{
    int want = b->mode;

    if (want == BG_MODE_AUTO) {
        want = dark ? BG_MODE_DARK : BG_MODE_LIGHT;
    }
    if (want == BG_MODE_CUSTOM) {
        if (b->loaded_mode != BG_MODE_CUSTOM) {
            char path[1200];
            image_path(path, sizeof(path));
            if (access(path, 4) == 0 && load_texture(b, path)) {
                b->loaded_mode = BG_MODE_CUSTOM;
                if (b->name[0] == '\0') {
                    lm_copy(b->name, sizeof(b->name), "Custom image");
                }
            } else {
                release_tex(b);
                b->loaded_mode = BG_MODE_NONE;
            }
        }
        return;
    }
    if (want == BG_MODE_NONE) {
        if (b->loaded_mode != BG_MODE_NONE) {
            release_tex(b);
            b->loaded_mode = BG_MODE_NONE;
        }
        return;
    }
    if (b->loaded_mode != want) {
        char path[1200];
        const char *file = want == BG_MODE_DARK ? "dark.jpg" : "light.jpg";
        if (builtin_path(path, sizeof(path), file) &&
            load_texture(b, path)) {
            b->loaded_mode = want;
            lm_copy(b->name, sizeof(b->name),
                    want == BG_MODE_DARK ? "Dark image" : "Light image");
        } else {
            release_tex(b);
            b->loaded_mode = BG_MODE_NONE;
        }
    }
}

void background_set_mode(Background *b, int mode)
{
    if (mode < BG_MODE_AUTO || mode > BG_MODE_NONE || b->mode == mode) {
        return;
    }
    b->mode = mode;
    b->dirty = true;
}

bool background_set_image(Background *b, const char *src_path)
{
    FILE *in;
    FILE *out;
    char dst[1200];
    char buf[65536];
    size_t n;
    bool copied = true;
    const char *base;

    if (src_path == NULL || src_path[0] == '\0') {
        return false;
    }
    in = fopen(src_path, "rb");
    if (in == NULL) {
        return false;
    }
    image_path(dst, sizeof(dst));
    out = fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return false;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            copied = false;
            break;
        }
    }
    fclose(in);
    fclose(out);
    if (!copied || !load_texture(b, dst)) {
        unlink(dst);
        return false;
    }
    base = strrchr(src_path, '/');
    lm_copy(b->name, sizeof(b->name), base != NULL ? base + 1 : src_path);
    b->mode = BG_MODE_CUSTOM;
    b->loaded_mode = BG_MODE_CUSTOM;
    b->dirty = true;
    return true;
}

void background_remove(Background *b)
{
    char path[1200];

    release_tex(b);
    image_path(path, sizeof(path));
    unlink(path);
    b->name[0] = '\0';
    b->mode = BG_MODE_NONE;
    b->loaded_mode = BG_MODE_NONE;
    b->dirty = true;
}

void background_free(Background *b)
{
    release_tex(b);
}
