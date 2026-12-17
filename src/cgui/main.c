/*
 * main.c - window, input and the frame loop.
 *
 * The renderer is a small immediate-mode 2D layer on OpenGL 3.2; every
 * screen lives in its own file under src/cgui.
 */
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <OpenGL/gl3.h>
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3native.h>

#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <objc/message.h>
#include <objc/objc.h>
#include <objc/runtime.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app.h"
#include "theme.h"
#include "views.h"

/* ------------------------------------------------------------------ */
/* Cocoa: hidden titlebar, full-size content, dark appearance          */
/* ------------------------------------------------------------------ */

static void cocoa_configure(GLFWwindow *win)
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
static void cocoa_begin_drag(GLFWwindow *win)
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

static bool drag_zone(App *a, float x, float y)
{
    /* Top gap and the empty strip above the brand. */
    if (y < 24.0f) {
        return true;
    }
    if (x >= a->sidebar.x && x <= a->sidebar.x + a->sidebar.w &&
        y >= a->sidebar.y && y < a->sidebar.y + 40.0f) {
        return true;
    }
    /* Page heading strip. Not used when a sheet covers the content. */
    if (!a->now_open && !a->queue_open && x >= a->content.x &&
        x <= a->content.x + a->content.w && y >= a->content.y &&
        y < a->content.y + 64.0f) {
        return true;
    }
    return false;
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
}

static void cb_button(GLFWwindow *win, int button, int action, int mods)
{
    App *a = app_of(win);
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) {
        return;
    }
    if (action == GLFW_PRESS) {
        double mx = 0.0;
        double my = 0.0;
        glfwGetCursorPos(win, &mx, &my);
        a->ui.mouse.x = (float)mx;
        a->ui.mouse.y = (float)my;
        if (drag_zone(a, a->ui.mouse.x, a->ui.mouse.y)) {
            cocoa_begin_drag(win);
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
}

static void cb_char(GLFWwindow *win, unsigned int cp)
{
    App *a = app_of(win);
    if (a->ui.char_count < UI_CHARS) {
        a->ui.chars[a->ui.char_count++] = cp;
    }
}

static void cb_key(GLFWwindow *win, int key, int scancode, int action,
                   int mods)
{
    App *a = app_of(win);
    (void)scancode;
    a->ui.shift = (mods & GLFW_MOD_SHIFT) != 0;
    a->ui.cmd = (mods & GLFW_MOD_SUPER) != 0;
    if ((action == GLFW_PRESS || action == GLFW_REPEAT) &&
        a->ui.key_count < UI_KEYS) {
        a->ui.key[a->ui.key_count++] = key;
    }
}

/* ------------------------------------------------------------------ */
/* Screenshot                                                          */
/* ------------------------------------------------------------------ */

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
    float side = 224.0f;
    float gap = 12.0f;
    float player_h = 76.0f;

    a->sidebar = rect(gap, gap, side, (float)a->h - gap * 2.0f);
    a->player = rect(gap + side + gap, (float)a->h - gap - player_h,
                     (float)a->w - (gap + side + gap) - gap, player_h);
    a->content = rect(a->player.x, gap, a->player.w,
                      a->player.y - gap - gap);
    a->queue_rect = rect((float)a->w - 380.0f, gap, 368.0f,
                         a->player.y - gap * 2.0f);
}

/* ------------------------------------------------------------------ */
/* Frame                                                               */
/* ------------------------------------------------------------------ */

static void global_keys(App *a)
{
    Ui *ui = &a->ui;
    bool typing = a->search.focused;
    int i;

    for (i = 0; i < ui->key_count; i++) {
        int k = ui->key[i];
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
        if (typing) {
            continue;
        }
        if (k == GLFW_KEY_SPACE) {
            if (a->model.has_current) {
                model_toggle(&a->model, &a->ipc);
            }
        } else if (k == GLFW_KEY_N && a->model.has_current) {
            model_next(&a->model, &a->ipc);
        } else if (k == GLFW_KEY_P && a->model.has_current) {
            model_prev(&a->model, &a->ipc);
        } else if (k == GLFW_KEY_H) {
            app_nav(a, a->page == PAGE_HOME ? PAGE_SEARCH : PAGE_HOME);
        } else if (k == GLFW_KEY_T) {
            theme_next();
            app_toast(a, theme_name(theme_preset()));
        } else if (k == GLFW_KEY_L && a->model.has_current) {
            a->lyrics_open = !a->lyrics_open;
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

int main(void)
{
    App a;
    char err[512] = "";
    const char *shot = getenv("LM_SHOT");
    int shot_frame = 90;
    double start;
    double last;
    double next_state = 0.0;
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

    memset(&a, 0, sizeof(a));

    if (!glfwInit()) {
        (void)fprintf(stderr, "glfwInit failed\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    a.win = glfwCreateWindow(1180, 780, "Lite Music", NULL, NULL);
    if (a.win == NULL) {
        (void)fprintf(stderr, "window failed\n");
        return 1;
    }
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
    cocoa_configure(a.win);

    a.g = gfx_create(err, sizeof(err));
    if (a.g == NULL) {
        (void)fprintf(stderr, "gfx: %s\n", err);
        return 1;
    }
    {
        float scale = 1.0f;
        glfwGetWindowContentScale(a.win, &scale, NULL);
        a.scale = scale;
        a.font = font_create(scale);
    }
    if (a.font == NULL) {
        (void)fprintf(stderr, "font failed\n");
        return 1;
    }
    if (!icons_init(&a.icons, err, sizeof(err))) {
        (void)fprintf(stderr, "icons: %s\n", err);
        return 1;
    }
    theme_init();
    ui_init(&a.ui);
    model_init(&a.model);
    thumbs_init(&a.thumbs);
    a.volume = a.model.volume;
    a.demo = demo;
    a.page = PAGE_HOME;
    a.page_prev = PAGE_HOME;
    a.page_anim = 1.0f;

    if (demo) {
        demo_seed(&a);
    } else if (!ipc_start(&a.ipc)) {
        (void)fprintf(stderr, "daemon: %s\n", a.ipc.err);
        a.model.online = false;
        snprintf(a.model.status_msg, sizeof(a.model.status_msg), "%s",
                 a.ipc.err);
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
                a.page = PAGE_LIBRARY;
                a.library_tab = getenv("LM_TAB") != NULL ? 1 : 0;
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

    app_layout(&a);
    start = glfwGetTime();
    last = start;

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
        int w;
        int h;
        float scale = 1.0f;
        unsigned int cover;

        glfwPollEvents();
        glfwGetWindowSize(a.win, &w, &h);
        glfwGetWindowContentScale(a.win, &scale, NULL);
        now = glfwGetTime();
        dt = (float)(now - last);
        last = now;
        a.dt = dt;
        a.w = w;
        a.h = h;
        a.time = (float)(now - start);
        a.scale = scale;
        model_tick(&a.model, a.time);
        theme_step(dt);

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
            model_drain(&a.model, &a.ipc);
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
        thumbs_poll(&a.thumbs);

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
        a.model.now = a.time;
        app_layout(&a);

        ui_begin(&a.ui, dt);
        global_keys(&a);
        font_begin_frame(a.font);

        gfx_begin(a.g, w, h, scale);
        gfx_clear(a.g, TH.bg_bottom);
        cover = a.model.has_current
                    ? thumb_texture(&a.thumbs, a.model.current.video_id)
                    : 0;
        gfx_backdrop(a.g, cover, 1.0f, TH.bg_top, TH.bg_bottom,
                     cover != 0 ? (TH.dark ? 0.30f : 0.12f) : 0.0f,
                     a.time);
        gfx_backdrop_draw(a.g);

        view_shell(&a);

        gfx_end(a.g);
        ui_end(&a.ui);
        frame++;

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
                screenshot(a.win, shot);
                glfwSetWindowShouldClose(a.win, GLFW_TRUE);
            }
        }
        glfwSwapBuffers(a.win);
    }

    if (a.ipc.running) {
        ipc_stop(&a.ipc);
    }
    thumbs_free(&a.thumbs);
    icons_shutdown(&a.icons);
    font_destroy(a.font);
    gfx_destroy(a.g);
    glfwDestroyWindow(a.win);
    glfwTerminate();
    return 0;
}
