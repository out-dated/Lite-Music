/*
 * main.c - window, input and the frame loop.
 *
 * The renderer is a small immediate-mode 2D layer on OpenGL 3.2; every
 * screen lives in its own file under src/cgui.
 */
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include "gl3.h"
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#else
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>
#endif

#include "img.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "media_keys.h"
#include "theme.h"
#include "views.h"

/* ------------------------------------------------------------------ */
/* Cocoa: hidden titlebar, full-size content, dark appearance          */
/* ------------------------------------------------------------------ */

#ifdef _WIN32
/* Windows: dark title bar where the system supports it. */
static void platform_configure(GLFWwindow *win)
{
    extern void lm_win_configure(void *hwnd_ptr);
    lm_win_configure((void *)glfwGetWin32Window(win));
}

static void platform_begin_drag(GLFWwindow *win)
{
    (void)win;
}
#else
static void platform_configure(GLFWwindow *win)
{
    id window = (id)glfwGetCocoaWindow(win);
    id appearance;
    id name;
    id color;
    unsigned long mask;

    if (window == nil) {
        return;
    }
    mask = ((unsigned long (*)(id, SEL))objc_msgSend)(
        window, sel_registerName("styleMask"));
    mask |= (unsigned long)(1u << 15); /* full size content view */
    ((void (*)(id, SEL, unsigned long))objc_msgSend)(
        window, sel_registerName("setStyleMask:"), mask);
    ((void (*)(id, SEL, signed char))objc_msgSend)(
        window, sel_registerName("setTitlebarAppearsTransparent:"), 1);
    ((void (*)(id, SEL, long))objc_msgSend)(
        window, sel_registerName("setTitleVisibility:"), 1);
    ((void (*)(id, SEL, signed char))objc_msgSend)(
        window, sel_registerName("setMovableByWindowBackground:"), 0);

    name = ((id(*)(id, SEL, const char *))objc_msgSend)(
        (id)objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"),
        "NSAppearanceNameDarkAqua");
    appearance = ((id(*)(id, SEL, id))objc_msgSend)(
        (id)objc_getClass("NSAppearance"),
        sel_registerName("appearanceNamed:"), name);
    if (appearance != nil) {
        ((void (*)(id, SEL, id))objc_msgSend)(
            window, sel_registerName("setAppearance:"), appearance);
    }
    color = ((id(*)(id, SEL, double, double, double, double))objc_msgSend)(
        (id)objc_getClass("NSColor"),
        sel_registerName("colorWithSRGBRed:green:blue:alpha:"), 0.05, 0.047,
        0.043, 1.0);
    ((void (*)(id, SEL, id))objc_msgSend)(window,
                                          sel_registerName("setBackgroundColor:"),
                                          color);
    {
        id app = ((id(*)(id, SEL))objc_msgSend)(
            (id)objc_getClass("NSApplication"),
            sel_registerName("sharedApplication"));
        if (app != nil) {
            /* Use our own Dock icon, never the generic executable icon. */
            id bundle = ((id(*)(id, SEL))objc_msgSend)(
                (id)objc_getClass("NSBundle"), sel_registerName("mainBundle"));
            id path = nil;
            if (bundle != nil) {
                path = ((id(*)(id, SEL, id, id))objc_msgSend)(
                    bundle, sel_registerName("pathForResource:ofType:"),
                    ((id(*)(id, SEL, const char *))objc_msgSend)(
                        (id)objc_getClass("NSString"),
                        sel_registerName("stringWithUTF8String:"), "icon-c"),
                    ((id(*)(id, SEL, const char *))objc_msgSend)(
                        (id)objc_getClass("NSString"),
                        sel_registerName("stringWithUTF8String:"), "icns"));
                if (path == nil) {
                    path = ((id(*)(id, SEL, id, id))objc_msgSend)(
                        bundle, sel_registerName("pathForResource:ofType:"),
                        ((id(*)(id, SEL, const char *))objc_msgSend)(
                            (id)objc_getClass("NSString"),
                            sel_registerName("stringWithUTF8String:"), "icon"),
                        ((id(*)(id, SEL, const char *))objc_msgSend)(
                            (id)objc_getClass("NSString"),
                            sel_registerName("stringWithUTF8String:"), "icns"));
                }
            }
            if (path != nil) {
                id image = ((id(*)(id, SEL, id))objc_msgSend)(
                    ((id(*)(id, SEL))objc_msgSend)(
                        (id)objc_getClass("NSImage"), sel_registerName("alloc")),
                    sel_registerName("initWithContentsOfFile:"), path);
                if (image != nil) {
                    ((void (*)(id, SEL, id))objc_msgSend)(
                        app, sel_registerName("setApplicationIconImage:"),
                        image);
                }
            }
            ((void (*)(id, SEL, signed char))objc_msgSend)(
                app, sel_registerName("activateIgnoringOtherApps:"), 1);
        }
    }
}

/* Start a native window drag. Called on mouse-down in the empty header
 * areas, because the title bar is hidden and GLFW content views do not move
 * the window by themselves. */
static void platform_begin_drag(GLFWwindow *win)
{
    id window = (id)glfwGetCocoaWindow(win);
    id app;
    id event;

    if (window == nil) {
        return;
    }
    app = ((id(*)(id, SEL))objc_msgSend)((id)objc_getClass("NSApplication"),
                                         sel_registerName("sharedApplication"));
    if (app == nil) {
        return;
    }
    event = ((id(*)(id, SEL))objc_msgSend)(app, sel_registerName("currentEvent"));
    if (event != nil) {
        ((void (*)(id, SEL, id))objc_msgSend)(
            window, sel_registerName("performWindowDragWithEvent:"), event);
    }
}

#endif

static bool drag_zone(App *a, float x, float y)
{
    (void)a;
#ifdef _WIN32
    /* Windows keeps the native title bar, so no client area drag. */
    (void)x;
    return false;
#else
    /* Only the thin top edge moves the window, so the top bar controls
     * keep every click. */
    return y < 18.0f;
#endif
}

/* ------------------------------------------------------------------ */
/* Input callbacks                                                     */
/* ------------------------------------------------------------------ */

static App *app_of(GLFWwindow *win)
{
    return (App *)glfwGetWindowUserPointer(win);
}

static void cb_cursor(GLFWwindow *win, double x, double y)
{
    App *a = app_of(win);
    a->ui.mouse.x = (float)x;
    a->ui.mouse.y = (float)y;
    a->dirty = true;
}

static void cb_button(GLFWwindow *win, int button, int action, int mods)
{
    App *a = app_of(win);
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) {
        return;
    }
    a->dirty = true;
    if (action == GLFW_PRESS) {
        double mx = 0.0;
        double my = 0.0;
        glfwGetCursorPos(win, &mx, &my);
        a->ui.mouse.x = (float)mx;
        a->ui.mouse.y = (float)my;
        if (drag_zone(a, a->ui.mouse.x, a->ui.mouse.y)) {
            platform_begin_drag(win);
            a->ui.down = false;
            a->ui.down_prev = false;
            return;
        }
        a->ui.down = true;
        a->ui.press_at = a->ui.mouse;
        a->ui.press_seq++;
    } else if (action == GLFW_RELEASE) {
        a->ui.down = false;
        a->ui.release_at = a->ui.mouse;
        a->ui.release_seq++;
    }
}

static void cb_scroll(GLFWwindow *win, double dx, double dy)
{
    App *a = app_of(win);
    (void)dx;
    a->ui.wheel += (float)dy;
    a->dirty = true;
}

static void cb_refresh(GLFWwindow *win)
{
    App *a = app_of(win);
    a->dirty = true;
}

static void cb_char(GLFWwindow *win, unsigned int cp)
{
    App *a = app_of(win);
    a->dirty = true;
    if (a->ui.char_count < UI_CHARS) {
        a->ui.chars[a->ui.char_count++] = cp;
    }
}

static void cb_key(GLFWwindow *win, int key, int scancode, int action,
                   int mods)
{
    App *a = app_of(win);
    (void)scancode;
    a->dirty = true;
    a->ui.shift = (mods & GLFW_MOD_SHIFT) != 0;
    a->ui.cmd = (mods & GLFW_MOD_SUPER) != 0;
#ifdef _WIN32
    /* Windows: F7/F8/F9 work as media keys while the window has focus. */
    if (action == GLFW_PRESS) {
        if (key == GLFW_KEY_F8) {
            lm_media_push(LM_MEDIA_TOGGLE);
        } else if (key == GLFW_KEY_F9) {
            lm_media_push(LM_MEDIA_NEXT);
        } else if (key == GLFW_KEY_F7) {
            lm_media_push(LM_MEDIA_PREV);
        }
    }
#endif
    if ((action == GLFW_PRESS || action == GLFW_REPEAT) &&
        a->ui.key_count < UI_KEYS) {
        a->ui.key[a->ui.key_count++] = key;
    }
}

/* ------------------------------------------------------------------ */
/* Screenshot                                                          */
/* ------------------------------------------------------------------ */

#ifdef _WIN32
static bool write_png(const char *path, int w, int h, unsigned char *rgba)
{
    return lm_img_write_png(path, w, h, rgba);
}
#else
static bool write_png(const char *path, int w, int h, unsigned char *rgba)
{
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider;
    CGImageRef image;
    CGImageDestinationRef dest;
    CFURLRef url;
    unsigned char *swapped;
    int row;
    int col;
    bool ok;

    swapped = malloc((size_t)w * (size_t)h * 4);
    if (swapped == NULL) {
        CGColorSpaceRelease(space);
        return false;
    }
    for (row = 0; row < h; row++) {
        const unsigned char *src =
            rgba + (size_t)(h - 1 - row) * (size_t)w * 4;
        unsigned char *dst = swapped + (size_t)row * (size_t)w * 4;
        for (col = 0; col < w; col++) {
            dst[col * 4 + 0] = src[col * 4 + 0];
            dst[col * 4 + 1] = src[col * 4 + 1];
            dst[col * 4 + 2] = src[col * 4 + 2];
            dst[col * 4 + 3] = 255;
        }
    }
    provider = CGDataProviderCreateWithData(NULL, swapped,
                                            (size_t)w * (size_t)h * 4, NULL);
    image = CGImageCreate(w, h, 8, 32, (size_t)w * 4, space,
                          kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big,
                          provider, NULL, false, kCGRenderingIntentDefault);
    url = CFURLCreateFromFileSystemRepresentation(
        NULL, (const UInt8 *)path, (CFIndex)strlen(path), false);
    dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, NULL);
    CGImageDestinationAddImage(dest, image, NULL);
    ok = CGImageDestinationFinalize(dest);
    CFRelease(dest);
    CFRelease(url);
    CGImageRelease(image);
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
    free(swapped);
    return ok;
}
#endif

static void screenshot(GLFWwindow *win, const char *path)
{
    int fbw;
    int fbh;
    unsigned char *pixels;

    glfwGetFramebufferSize(win, &fbw, &fbh);
    pixels = malloc((size_t)fbw * (size_t)fbh * 4);
    if (pixels == NULL) {
        return;
    }
    glFinish();
    glReadPixels(0, 0, fbw, fbh, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    if (write_png(path, fbw, fbh, pixels)) {
        (void)fprintf(stderr, "saved %s (%dx%d)\n", path, fbw, fbh);
    }
    free(pixels);
}

/* ------------------------------------------------------------------ */
/* Demo library                                                        */
/* ------------------------------------------------------------------ */

static void add_track(Track *list, int *count, const char *id,
                      const char *title, const char *artists,
                      const char *album, int64_t ms)
{
    Track *t = &list[(*count)++];
    memset(t, 0, sizeof(*t));
    lm_copy(t->video_id, sizeof(t->video_id), id);
    lm_copy(t->title, sizeof(t->title), title);
    lm_copy(t->artists, sizeof(t->artists), artists);
    lm_copy(t->album, sizeof(t->album), album);
    snprintf(t->thumb, sizeof(t->thumb),
             "https://i.ytimg.com/vi/%s/maxresdefault.jpg", id);
    t->duration_ms = ms;
}

static void demo_seed(App *a)
{
    Model *m = &a->model;
    int n = 0;
    int i;

    add_track(m->history, &n, "RgKAFK5djSk", "See You Again",
              "Wiz Khalifa, Charlie Puth", "Furious 7", 238000);
    add_track(m->history, &n, "OPf0YbXqDm0", "Uptown Funk",
              "Mark Ronson, Bruno Mars", "Uptown Special", 270000);
    add_track(m->history, &n, "dQw4w9WgXcQ", "Never Gonna Give You Up",
              "Rick Astley", "Whenever You Need Somebody", 213000);
    add_track(m->history, &n, "09R8_2nJtjg", "Sugar", "Maroon 5", "V",
              301000);
    add_track(m->history, &n, "CevxZvSJLk8", "Roar", "Katy Perry", "Prism",
              222000);
    m->history_count = n;

    m->favorite_count = 0;
    for (i = 0; i < 3; i++) {
        m->favorites[m->favorite_count++] = m->history[i];
    }

    m->queue_len = 0;
    for (i = 0; i < n; i++) {
        m->queue[m->queue_len++] = m->history[i];
    }
    add_track(m->queue, &m->queue_len, "kJQP7kiw5Fk", "Despacito",
              "Luis Fonsi, Daddy Yankee", "Vida", 281000);

    m->current = m->queue[0];
    m->has_current = true;
    m->status = LM_ST_PLAYING;
    m->position_ms = 74000;
    m->duration_ms = m->current.duration_ms;
    m->volume = 72;
    m->index = 0;
    m->daemon_queue_count = m->queue_len;
    m->dsp.bass_db = 2.5;
    m->dsp.treble_db = 1.0;
    m->dsp.gain_db = 0.0;
    m->dsp.speed = 1.0;
    m->dsp.normalize = 1;
    m->ready = true;
    m->online = true;
    m->snapshot_time = glfwGetTime();

    /* Sample timed lyrics so the demo shows the lyrics panel. */
    {
        static const char *demo_lines[] = {
            "It has been a long day without you, my friend",
            "And I will tell you all about it when I see you again",
            "We have come a long way from where we began",
            "Oh, I will tell you all about it when I see you again",
            "When I see you again",
            "Why do you have to leave so soon?",
            "Why do you have to go?",
            "Why do you have to leave me when I am on my knees?",
        };
        int i;
        for (i = 0; i < 8; i++) {
            m->lyrics[i].t = (int64_t)i * 12000;
            lm_copy(m->lyrics[i].text, sizeof(m->lyrics[i].text),
                    demo_lines[i]);
        }
        m->lyric_count = 8;
        m->lyrics_synced = true;
        m->lyrics_found = true;
        lm_copy(m->lyrics_for, sizeof(m->lyrics_for), m->current.video_id);
        lm_copy(m->lyrics_source, sizeof(m->lyrics_source), "Demo lyrics");
    }
}

/* ------------------------------------------------------------------ */
/* Layout                                                              */
/* ------------------------------------------------------------------ */

void app_layout(App *a)
{
    float side = 236.0f;
    float player_h = 88.0f;
    float pad = 30.0f;

    a->player = rect(0.0f, (float)a->h - player_h, (float)a->w, player_h);
    a->sidebar = rect(0.0f, 0.0f, side, a->player.y);
    a->content = rect(side + pad, 0.0f, (float)a->w - side - pad * 2.0f,
                      a->player.y);
    a->queue_rect = rect((float)a->w - 404.0f, 10.0f, 392.0f,
                         a->player.y - 20.0f);
}

/* ------------------------------------------------------------------ */
/* Frame                                                               */
/* ------------------------------------------------------------------ */

static void global_keys(App *a)
{
    Ui *ui = &a->ui;
    int i;

    for (i = 0; i < ui->key_count; i++) {
        int k = ui->key[i];
        if (ui->cmd && k == GLFW_KEY_K) {
            if (a->palette_open) {
                a->palette_open = false;
                a->palette_query.focused = false;
                a->ui.focus = -1;
            } else {
                if (a->plugin_panel_open) {
                    plugins_close_panel(a);
                }
                app_open_palette(a);
            }
            continue;
        }
        if (a->palette_open) {
            /* The palette sheet reads its own keys in view_palette. */
            continue;
        }
        if (a->plugin_panel_open) {
            if (k == GLFW_KEY_ESCAPE) {
                plugins_close_panel(a);
            }
            /* The open plugin panel owns the mouse and keys. */
            continue;
        }
        if (ui->cmd && (k == GLFW_KEY_F)) {
            app_nav(a, PAGE_SEARCH);
            a->focus_search = true;
            continue;
        }
        if (k == GLFW_KEY_ESCAPE) {
            if (a->now_open) {
                a->now_open = false;
            } else if (a->queue_open) {
                a->queue_open = false;
            } else if (a->search.focused) {
                a->search.focused = false;
            }
            continue;
        }
        if (a->search.focused || a->discord_id.focused) {
            continue;
        }
        if (k == GLFW_KEY_SPACE) {
            if (a->model.has_current) {
                model_toggle(&a->model, &a->ipc);
            }
        } else if (k == GLFW_KEY_N && a->model.has_current) {
            app_next(a);
        } else if (k == GLFW_KEY_P && a->model.has_current) {
            app_prev(a);
        } else if (k == GLFW_KEY_H) {
            app_nav(a, a->page == PAGE_HOME ? PAGE_SEARCH : PAGE_HOME);
        } else if (k == GLFW_KEY_T) {
            theme_next();
            app_toast(a, theme_name(theme_preset()));
        } else if (k == GLFW_KEY_S) {
            app_shuffle(a);
        } else if (k == GLFW_KEY_L) {
            app_lyrics(a);
        } else if (k == GLFW_KEY_M) {
            model_volume(&a->model, &a->ipc,
                         a->model.volume > 0 ? 0 : 72);
        } else if (k == GLFW_KEY_RIGHT || k == GLFW_KEY_LEFT) {
            if (a->model.has_current) {
                int64_t step = k == GLFW_KEY_RIGHT ? 5000 : -5000;
                int64_t pos = model_position(&a->model) + step;
                if (pos < 0) {
                    pos = 0;
                }
                model_seek(&a->model, &a->ipc, pos);
            }
        } else if (k == GLFW_KEY_Q) {
            a->queue_open = !a->queue_open;
        }
    }
}

/* Warm up thumbnails for the first feed songs and the currently playing
 * song before the first frame, so the GUI does not open on empty cards.
 * There is a short limit so a slow or offline server still lets the window
 * show.
 *
 * The old behaviour hid the window until 4 covers were ready; that made the
 * app open late. Now the window is shown right away, but the first covers
 * are already requested and polled so the first visible cards usually have
 * their art.
 */
static void preload_covers(App *a)
{
    const int want = 4;
    const double limit = 0.18;
    double t0;
    int i;

    if (a->demo || !a->ipc.running) {
        return;
    }
    t0 = glfwGetTime();
    while (glfwGetTime() - t0 < limit) {
        int have;
        double now = glfwGetTime();

        glfwPollEvents();
        a->time = (float)(now - t0);
        model_tick(&a->model, now);
        model_drain(&a->model, &a->ipc);
        model_feed_pump(&a->model, &a->ipc);
        have = a->model.feed_count;
        /* Do not hold the startup loop on a tiny set of cards. Request the
         * first 8 covers so scrolling below the first row is smoother, and
         * allow more background cover slots per frame. */
        for (i = 0; i < have && i < want + 4; i++) {
            (void)thumb_for(&a->thumbs, &a->model.feed[i]);
        }
        thumbs_poll(&a->thumbs);
        if (have >= want) {
            int ready = 0;
            for (i = 0; i < want; i++) {
                if (thumb_texture(&a->thumbs,
                                  a->model.feed[i].video_id) != 0) {
                    ready++;
                }
            }
            if (ready >= want) {
                break;
            }
        }
        glfwWaitEventsTimeout(0.004);
    }
}

/* Startup trace for the Windows smoke test: set LM_TRACE to a file path. */
static void trace(const char *fmt, ...)
{
    const char *path = getenv("LM_TRACE");
    va_list ap;
    FILE *f;

    if (path == NULL) {
        return;
    }
    f = fopen(path, "a");
    if (f == NULL) {
        return;
    }
    va_start(ap, fmt);
    (void)vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

int main(void)
{
    /* App holds the track lists and feed (more than 1 MB). Keep it out of
     * the stack: the Windows default stack cannot hold it. */
    static App a;
    char err[512] = "";
    const char *shot = getenv("LM_SHOT");
    const char *shot_frame_env = getenv("LM_SHOT_FRAME");
    int shot_frame = shot_frame_env != NULL ? atoi(shot_frame_env) : 90;
    double start;
    double last;
    double next_state = 0.0;
    double next_save = 0.0;
    double next_bg_save = 0.0;
    double next_loop_at = 0.0;
    double next_draw = 0.0;
    bool state_asked = false;
    int frame = 0;
    bool demo = getenv("LM_DEMO") != NULL;
    const char *seed_query = getenv("LM_SEARCH");
    const char *open_view = getenv("LM_OPEN");
    bool play_seed = getenv("LM_PLAY") != NULL;
    const char *shot_delay_env = getenv("LM_SHOT_DELAY");
    float shot_delay = shot_delay_env != NULL ? (float)atof(shot_delay_env) : 0.0f;
    bool query_sent = false;
    bool played = false;
    const char *scroll_env = getenv("LM_SCROLL_Y");
    float debug_scroll = scroll_env != NULL ? (float)atof(scroll_env) : 0.0f;
    bool debug_scroll_done = false;
    const char *refresh_env = getenv("LM_REFRESH_AT");
    float debug_refresh = refresh_env != NULL ? (float)atof(refresh_env) : 0.0f;
    bool debug_refresh_done = false;
    char media_track[LM_VIDEO_ID] = "";
    int media_status = -1;
    double next_media = 0.0;

    memset(&a, 0, sizeof(a));
    trace("main start");

    /* Start the data layer first, so the server and the first cover
     * downloads work while the window and its graphics start up. */
    model_init(&a.model);
    thumbs_init(&a.thumbs);
    trace("data init done");
    if (!demo && !ipc_start(&a.ipc)) {
        (void)fprintf(stderr, "daemon: %s\n", a.ipc.err);
        a.model.online = false;
        snprintf(a.model.status_msg, sizeof(a.model.status_msg), "%s",
                 a.ipc.err);
    }

    if (!glfwInit()) {
        (void)fprintf(stderr, "glfwInit failed\n");
        trace("glfwInit failed");
        return 1;
    }
    trace("glfwInit ok");
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    a.win = glfwCreateWindow(1180, 780, "Lite Music", NULL, NULL);
    if (a.win == NULL) {
        (void)fprintf(stderr, "window failed\n");
        trace("window failed");
        return 1;
    }
    trace("window ok");
    glfwMakeContextCurrent(a.win);
    glfwSwapInterval(shot != NULL ? 0 : 1);
    glfwSetWindowSizeLimits(a.win, 980, 640, GLFW_DONT_CARE,
                            GLFW_DONT_CARE);
    glfwSetWindowUserPointer(a.win, &a);
    glfwSetCursorPosCallback(a.win, cb_cursor);
    glfwSetMouseButtonCallback(a.win, cb_button);
    glfwSetScrollCallback(a.win, cb_scroll);
    glfwSetCharCallback(a.win, cb_char);
    glfwSetKeyCallback(a.win, cb_key);
    glfwSetWindowRefreshCallback(a.win, cb_refresh);
    platform_configure(a.win);
    lm_media_init();

    a.g = gfx_create(err, sizeof(err));
    if (a.g == NULL) {
        (void)fprintf(stderr, "gfx: %s\n", err);
        trace("gfx failed: %s", err);
        return 1;
    }
    trace("gfx ok");
    {
        float scale = 1.0f;
        glfwGetWindowContentScale(a.win, &scale, NULL);
        a.scale = scale;
        a.font = font_create(scale);
    }
    if (a.font == NULL) {
        (void)fprintf(stderr, "font failed\n");
        trace("font failed");
        return 1;
    }
    trace("font ok");
    if (!icons_init(&a.icons, err, sizeof(err))) {
        (void)fprintf(stderr, "icons: %s\n", err);
        trace("icons failed: %s", err);
        return 1;
    }
    trace("icons ok");
    theme_init();
    background_init(&a.bg);
    background_load(&a.bg);
    background_sync(&a.bg, TH.dark);
    trace("background ok");
    ui_init(&a.ui);
    plugins_init(&a.plugins, &a);
    trace("plugins ok");
    a.plugin_panel_plugin = -1;
    a.plugin_panel_button = -1;
    a.volume = a.model.volume;
    a.demo = demo;
    a.page = PAGE_HOME;
    a.page_prev = PAGE_HOME;
    a.page_anim = 1.0f;

    if (demo) {
        demo_seed(&a);
    }
    {
        const char *page = getenv("LM_PAGE");
        if (page != NULL && demo) {
            if (strcmp(page, "search") == 0) {
                a.page = PAGE_SEARCH;
                lm_copy(a.search.text, sizeof(a.search.text),
                        "see you again");
                a.search.len = (int)strlen(a.search.text);
                a.search.caret = a.search.len;
                a.model.result_count = a.model.history_count;
                for (int i = 0; i < a.model.result_count; i++) {
                    a.model.results[i] = a.model.history[i];
                }
            } else if (strcmp(page, "library") == 0) {
                const char *tab = getenv("LM_TAB");
                a.page = PAGE_LIBRARY;
                a.library_tab = tab != NULL ? atoi(tab) : 0;
                if (a.library_tab < 0 || a.library_tab > 3) {
                    a.library_tab = 0;
                }
                a.library_tab_anim = (float)a.library_tab;
                if (a.library_tab == 3) {
                    const char *pl = getenv("LM_PLAYLIST");
                    a.library_playlist = pl != NULL ? atoi(pl) : -1;
                    if (a.library_playlist >= a.model.playlist_count) {
                        a.library_playlist = -1;
                    }
                }
            } else if (strcmp(page, "settings") == 0) {
                a.page = PAGE_SETTINGS;
            } else if (strcmp(page, "player") == 0) {
                a.now_open = true;
                a.now_anim = 1.0f;
                if (getenv("LM_LYRICS") != NULL) {
                    a.lyrics_open = true;
                    a.lyrics_anim = 1.0f;
                }
            } else if (strcmp(page, "queue") == 0) {
                a.queue_open = true;
                a.queue_anim = 1.0f;
            }
            a.page_anim = 1.0f;
        }
    }
    a.ctx.g = a.g;
    a.ctx.font = a.font;
    a.ctx.ic = &a.icons;
    a.ctx.ui = &a.ui;

    if (getenv("LM_PALETTE") != NULL) {
        const char *pq = getenv("LM_PALETTE_QUERY");
        app_open_palette(&a);
        a.palette_anim = 1.0f;
        if (pq != NULL) {
            lm_copy(a.palette_query.text, sizeof(a.palette_query.text), pq);
            a.palette_query.len = (int)strlen(a.palette_query.text);
            a.palette_query.caret = a.palette_query.len;
        }
    }
    {
        /* Dev helper for screenshots: open a plugin panel by button index. */
        const char *pp = getenv("LM_PLUGIN_PANEL");
        if (pp != NULL && a.plugins.button_count > 0) {
            int idx = atoi(pp);
            if (idx < 0 || idx >= a.plugins.button_count) {
                idx = 0;
            }
            plugins_open_button(&a.plugins, &a, idx);
            a.plugin_panel_anim = 1.0f;
        }
    }

    if (getenv("LM_PROFILE") != NULL) {
        a.profile_open = true;
    }
    if (getenv("LM_PICKER") != NULL && a.model.has_current) {
        a.playlist_pick_open = true;
        a.playlist_pick_track = a.model.current;
    }

    trace("demo seed done");
    app_layout(&a);
    preload_covers(&a);
    trace("covers preloaded");
    glfwShowWindow(a.win);
    start = glfwGetTime();
    last = start;
    bool prev_dark = TH.dark;
    bool prev_glass = false;

    {
        double mx = 0.0;
        double my = 0.0;
        glfwGetCursorPos(a.win, &mx, &my);
        a.ui.mouse.x = (float)mx;
        a.ui.mouse.y = (float)my;
        a.ui.mouse_prev = a.ui.mouse;
    }

    while (!glfwWindowShouldClose(a.win)) {
        double now;
        float dt;
        if ((frame % 30) == 0) {
            trace("frame %d time %.2f", frame, a.time);
        }
        int w;
        int h;
        float scale = 1.0f;
        int model_lines = 0;
        int thumb_done = 0;
        int old_w = a.w;
        int old_h = a.h;
        float old_scale = a.scale;
        bool has_focus;
        bool toast_on;
        bool need_draw;
        bool quiet;

        /* When nothing moves, block for events instead of drawing at vsync.
         * The short timeout keeps IPC, covers and the feed pump alive. */
        has_focus = a.search.focused || a.discord_id.focused ||
                    a.palette_query.focused;
        quiet = shot == NULL && !a.dirty && !a.animating && !has_focus &&
                !a.ui.down && !a.search_pending &&
                !(a.toast[0] != '\0' && a.time - a.toast_time < 2.75f) &&
                !theme_animating() &&
                fabsf(a.page_anim - 1.0f) <= 0.002f &&
                fabsf(a.lyrics_anim - (a.lyrics_open ? 1.0f : 0.0f)) <=
                    0.002f &&
                fabsf(a.now_anim - (a.now_open ? 1.0f : 0.0f)) <= 0.002f &&
                fabsf(a.queue_anim - (a.queue_open ? 1.0f : 0.0f)) <=
                    0.002f &&
                fabsf(a.palette_anim - (a.palette_open ? 1.0f : 0.0f)) <=
                    0.002f &&
                fabsf(a.plugin_panel_anim -
                      (a.plugin_panel_open ? 1.0f : 0.0f)) <= 0.002f &&
                fabsf(a.library_tab_anim - (float)a.library_tab) <= 0.002f;
        if (quiet) {
            if (a.model.status == LM_ST_PLAYING ||
                a.model.status == LM_ST_LOADING) {
                /* Playing still moves the clock and the bars. 30 frames a
                 * second look smooth and cost half the CPU of 60. Any input
                 * wakes the loop at once. */
                double wait = next_draw - glfwGetTime();
                if (wait > 0.1) {
                    wait = 0.1;
                }
                glfwWaitEventsTimeout(wait > 0.002 ? wait : 0.0);
            } else {
                glfwWaitEventsTimeout(0.1);
            }
        } else {
            glfwPollEvents();
        }
        glfwGetWindowSize(a.win, &w, &h);
        glfwGetWindowContentScale(a.win, &scale, NULL);
        now = glfwGetTime();
        dt = (float)(now - last);
        if (dt > 0.1f) {
            dt = 0.1f;
        }
        last = now;
        a.dt = dt;
        a.w = w;
        a.h = h;
        a.time = (float)(now - start);
        a.scale = scale;
        model_tick(&a.model, a.time);
        theme_step(dt);
        {
            bool dark_now = TH.dark;
            if (dark_now != prev_dark &&
                (a.bg.mode == BG_MODE_LIGHT || a.bg.mode == BG_MODE_DARK)) {
                int want_bg = dark_now ? BG_MODE_DARK : BG_MODE_LIGHT;
                if (a.bg.mode != want_bg) {
                    background_set_mode(&a.bg, want_bg);
                    background_save(&a.bg);
                }
            }
            prev_dark = dark_now;
            /* Glass needs a wallpaper behind it. If the user turned it off
             * (or picked the light image), turn the theme-matched image on
             * once when Glass takes over. Custom photos are kept as they are. */
            {
                bool glass_now = TH.glass > 0.5f;
                if (glass_now && !prev_glass &&
                    (a.bg.mode == BG_MODE_NONE ||
                     a.bg.mode == BG_MODE_LIGHT)) {
                    background_set_mode(&a.bg, BG_MODE_AUTO);
                }
                prev_glass = glass_now;
            }
            background_sync(&a.bg, dark_now);
        }

        /* Apply sound changes from Settings or a plugin panel. */
        if (a.dsp_dirty && a.time >= a.dsp_at) {
            model_dsp(&a.model, &a.ipc);
            a.dsp_dirty = false;
        }

        /* Repeat one: restart the current song just before its end. */
        if (a.repeat_mode == 2 && a.model.status == LM_ST_PLAYING &&
            a.model.has_current && a.model.duration_ms > 4000 &&
            a.time >= next_loop_at) {
            int64_t pos = model_position(&a.model);
            if (pos >= a.model.duration_ms - 450 &&
                pos < a.model.duration_ms + 5000) {
                model_seek(&a.model, &a.ipc, 0);
                next_loop_at = a.time + 1.0;
            }
        }

        /* Sleep timer: pause the music when the deadline passes. */
        if (a.sleep_until > 0.0 && now >= a.sleep_until) {
            a.sleep_until = 0.0;
            a.sleep_minutes = 0;
            if (a.model.status == LM_ST_PLAYING ||
                a.model.status == LM_ST_LOADING) {
                model_toggle(&a.model, &a.ipc);
            }
            app_toast(&a, "Sleep timer ended");
        }

        if (a.lyrics_open && a.model.has_current) {
            model_lyrics(&a.model, &a.ipc, &a.model.current);
        }

        if (a.ipc.running) {
            model_lines = model_drain(&a.model, &a.ipc);
            if (a.model.notice_new) {
                a.model.notice_new = false;
                app_toast(&a, a.model.notice);
            }
            /* The feed fills in the background on the Home page, also
             * while the window is idle and no frame is drawn. */
            if (a.page == PAGE_HOME && a.model.feed_count < LM_FEED_MAX &&
                a.model.ready) {
                model_feed_pump(&a.model, &a.ipc);
            }
            /* Bring back the last song where the user left it. */
            if (!demo && a.model.ready && a.model.restore_pending) {
                model_restore_session(&a.model, &a.ipc);
                app_toast(&a, "Welcome back. Pick up where you left off.");
            }
            if (a.model.restore_waiting &&
                a.time - a.model.restore_sent_at > 20.0) {
                a.model.restore_waiting = false;
            }
            if (!demo && a.model.ready && a.model.has_current &&
                a.time >= next_save) {
                model_save_session(&a.model);
                next_save = a.time + 2.0;
            }
            if (seed_query != NULL && !query_sent && a.model.ready &&
                a.time > 0.8) {
                a.page = PAGE_SEARCH;
                a.page_anim = 1.0f;
                lm_copy(a.search.text, sizeof(a.search.text), seed_query);
                a.search.len = (int)strlen(a.search.text);
                a.search.caret = a.search.len;
                model_search(&a.model, &a.ipc, seed_query);
                lm_copy(a.last_query, sizeof(a.last_query), seed_query);
                query_sent = true;
            }
            if (play_seed && !played && a.model.result_count > 0) {
                model_play(&a.model, &a.ipc, &a.model.results[0]);
                played = true;
                if (open_view != NULL && strcmp(open_view, "player") == 0) {
                    a.now_open = true;
                    a.now_anim = 1.0f;
                }
            }
            if (a.model.ready && !state_asked) {
                ipc_state(&a.ipc);
                state_asked = true;
                next_state = now + 6.0;
            }
            if (!a.model.ready && now >= next_state) {
                ipc_state(&a.ipc);
                next_state = now + 2.0;
            } else if (a.model.ready && now >= next_state) {
                ipc_state(&a.ipc);
                next_state = now + 6.0;
            }
        }
        thumb_done = thumbs_poll(&a.thumbs);

        /* Media keys (F7/F8/F9) arrive as MediaPlayer remote commands. */
        {
            int action = lm_media_poll();

            if (action != LM_MEDIA_NONE && a.model.has_current) {
                if (action == LM_MEDIA_TOGGLE) {
                    model_toggle(&a.model, &a.ipc);
                } else if (action == LM_MEDIA_NEXT) {
                    model_next(&a.model, &a.ipc);
                } else if (action == LM_MEDIA_PREV) {
                    model_prev(&a.model, &a.ipc);
                }
            }
        }
        /* Keep Control Center and the media keys pointed at this song. */
        {
            const char *mid = a.model.has_current
                                  ? a.model.current.video_id
                                  : "";
            int playing = a.model.status == LM_ST_PLAYING;

            if (strcmp(mid, media_track) != 0 ||
                playing != media_status || now >= next_media) {
                lm_media_update(
                    a.model.has_current ? a.model.current.title : NULL,
                    a.model.has_current ? a.model.current.artists : NULL,
                    (double)model_position(&a.model) / 1000.0,
                    (double)a.model.duration_ms / 1000.0, playing);
                lm_copy(media_track, sizeof(media_track), mid);
                media_status = playing;
                next_media = now + 1.0;
            }
        }

        if (a.model.changed_track) {
            a.model.changed_track = false;
            if (a.model.has_current) {
                a.model.lyrics_for[0] = '\0';
                a.model.lyric_count = 0;
                a.model.lyrics_found = false;
                a.model.lyrics_loading = false;
            }
        }
        a.page_anim = approach(a.page_anim, 1.0f, 9.0f, dt);
        a.lyrics_anim = approach(a.lyrics_anim, a.lyrics_open ? 1.0f : 0.0f,
                                 14.0f, dt);
        a.now_anim = approach(a.now_anim, a.now_open ? 1.0f : 0.0f, 14.0f,
                              dt);
        a.queue_anim = approach(a.queue_anim, a.queue_open ? 1.0f : 0.0f,
                                16.0f, dt);
        a.palette_anim = approach(a.palette_anim,
                                  a.palette_open ? 1.0f : 0.0f, 22.0f, dt);
        a.plugin_panel_anim = approach(a.plugin_panel_anim,
                                       a.plugin_panel_open ? 1.0f : 0.0f,
                                       22.0f, dt);
        a.model.now = a.time;
        {
            bool playing = a.model.status == LM_ST_PLAYING ||
                           a.model.status == LM_ST_LOADING;
            bool anim_now =
                fabsf(a.page_anim - 1.0f) > 0.002f ||
                fabsf(a.lyrics_anim - (a.lyrics_open ? 1.0f : 0.0f)) >
                    0.002f ||
                fabsf(a.now_anim - (a.now_open ? 1.0f : 0.0f)) > 0.002f ||
                fabsf(a.queue_anim - (a.queue_open ? 1.0f : 0.0f)) >
                    0.002f ||
                fabsf(a.palette_anim - (a.palette_open ? 1.0f : 0.0f)) >
                    0.002f ||
                fabsf(a.plugin_panel_anim -
                      (a.plugin_panel_open ? 1.0f : 0.0f)) > 0.002f ||
                fabsf(a.library_tab_anim - (float)a.library_tab) > 0.002f ||
                theme_animating();
            toast_on = a.toast[0] != '\0' &&
                       a.time - a.toast_time < 2.75f;
            need_draw = shot != NULL || a.dirty || a.animating || anim_now ||
                        a.ui.down ||
                        (playing && (!quiet || now >= next_draw)) ||
                        a.search_pending || has_focus || toast_on ||
                        model_lines > 0 || thumb_done > 0 || w != old_w ||
                        h != old_h || fabsf(scale - old_scale) > 0.001f ||
                        frame == 0 || a.dsp_dirty;
        }
        a.dirty = false;
        if (!need_draw) {
            continue;
        }
        app_layout(&a);

        ui_begin(&a.ui, dt);
        global_keys(&a);
        font_begin_frame(a.font);

        if (frame < 2) {
            trace("draw %d: begin", frame);
        }
        gfx_begin(a.g, w, h, scale);
        gfx_clear(a.g, TH.bg_bottom);
        if (frame < 2) {
            trace("draw %d: gfx begin ok", frame);
        }
        if (a.bg.dirty && a.time >= next_bg_save) {
            background_save(&a.bg);
            next_bg_save = a.time + 0.5;
        }
        {
            /* Glass is frosted by design: lift the blur so the wallpaper is
             * clearly soft behind the clear panels. The slider still works
             * inside the 55..100% range. Other themes keep the exact value,
             * so 0 stays sharp. */
            float bg_blur = a.bg.blur;
            float gl = clampf(TH.glass, 0.0f, 1.0f);
            if (gl > 0.001f) {
                bg_blur = fminf(1.0f, bg_blur + (0.55f - 0.35f * bg_blur) * gl);
            }
            gfx_set_background(a.g, a.bg.tex,
                               a.bg.tex != 0 ? (float)a.bg.width /
                                                   (float)a.bg.height
                                             : 1.0f,
                               bg_blur, a.bg.dim);
        }
        /* The full Now Playing room draws its own backdrop. Skip the page
         * backdrop build while it covers the whole window, so the cached
         * background is not rebuilt twice per frame. */
        if (!(a.now_open && a.now_anim > 0.999f)) {
            unsigned int cover =
                a.model.has_current
                    ? thumb_texture(&a.thumbs, a.model.current.video_id)
                    : 0;
            gfx_backdrop(a.g, cover, 1.0f, TH.bg_top, TH.bg_bottom,
                         cover != 0 ? (TH.dark ? 0.30f : 0.12f) : 0.0f,
                         a.time);
            gfx_backdrop_draw(a.g);
        }
        if (frame < 2) {
            trace("draw %d: backdrop ok", frame);
        }

        view_shell(&a);
        if (frame < 2) {
            trace("draw %d: view_shell ok", frame);
        }

        gfx_end(a.g);
        if (frame < 2) {
            trace("draw %d: gfx end ok", frame);
        }
        ui_end(&a.ui);
        if (frame < 2) {
            trace("draw %d: ui end ok", frame);
        }
        a.animating = a.ui.animating;
        frame++;
        if (a.model.status == LM_ST_PLAYING ||
            a.model.status == LM_ST_LOADING) {
            next_draw = now + 1.0 / 30.0;
        }

        /* Dev helper for screenshots: jump the page list to a fixed offset
         * as soon as it has enough content for that offset. */
        /* Dev helper: do what the Refresh feed button does at a fixed time. */
        if (debug_refresh > 0.0f && !debug_refresh_done &&
            a.time >= debug_refresh) {
            model_refresh_feed(&a.model);
            app_toast(&a, "Refreshing feed");
            debug_refresh_done = true;
        }

        if (debug_scroll > 0.0f && !debug_scroll_done &&
            a.scroll[a.page].content_h >= debug_scroll + 300.0f) {
            a.scroll[a.page].y = debug_scroll;
            a.scroll[a.page].target = debug_scroll;
            a.scroll_queue.y = a.scroll_queue.target = debug_scroll;
            a.scroll_results.y = a.scroll_results.target = debug_scroll;
            a.scroll_lyrics.y = a.scroll_lyrics.target = debug_scroll;
            debug_scroll_done = true;
        }

        if (shot != NULL && frame >= shot_frame &&
            a.time >= shot_delay) {
            bool waiting = false;
            int i;
            if (seed_query != NULL &&
                (!query_sent || a.model.searching) &&
                a.time - (float)start < 15.0) {
                waiting = true;
            }
            if (demo) {
                for (i = 0; i < a.model.history_count; i++) {
                    if (thumb_texture(&a.thumbs,
                                      a.model.history[i].video_id) == 0 &&
                        a.time - (float)start < 5.0f) {
                        waiting = true;
                    }
                }
            }
            if (seed_query != NULL) {
                for (i = 0; i < a.model.result_count && i < 6; i++) {
                    if (thumb_texture(&a.thumbs,
                                      a.model.results[i].video_id) == 0 &&
                        a.time - (float)start < 15.0) {
                        waiting = true;
                    }
                }
            }
            if (play_seed && open_view != NULL &&
                strcmp(open_view, "player") == 0) {
                if (!played || a.model.status == LM_ST_LOADING ||
                    (a.model.has_current &&
                     thumb_texture(&a.thumbs, a.model.current.video_id) == 0 &&
                     a.time - (float)start < 25.0)) {
                    waiting = true;
                }
            }
            if (!waiting) {
                trace("screenshot start");
                screenshot(a.win, shot);
                trace("screenshot done");
                glfwSetWindowShouldClose(a.win, GLFW_TRUE);
            }
        }
        glfwSwapBuffers(a.win);
        if (frame < 3) {
            trace("draw %d: swapped", frame);
        }
    }

    if (!demo && a.model.ready) {
        model_save_session(&a.model);
    }
    if (a.ipc.running) {
        ipc_stop(&a.ipc);
    }
    lm_media_shutdown();
    model_free(&a.model);
    plugins_shutdown(&a.plugins);
    background_free(&a.bg);
    thumbs_free(&a.thumbs);
    icons_shutdown(&a.icons);
    font_destroy(a.font);
    gfx_destroy(a.g);
    glfwDestroyWindow(a.win);
    glfwTerminate();
    return 0;
}
