/*
 * gui.c - Main GUI entry point, GLFW window, Nuklear context, main loop.
 */
#define _POSIX_C_SOURCE 200809L
#define GL_SILENCE_DEPRECATION
#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#define NK_KEYSTATE_BASED_INPUT
#include "gui.h"
#include "gui_theme.h"
#include "gui_state.h"
#include "gui_daemon.h"
#include "gui_font.h"
#include "gui_bindings.h"
#include "gui_panels.h"
#include <GLFW/glfw3.h>
#define NK_IMPLEMENTATION
#include <nuklear.h>
#define NK_GLFW_GL3_IMPLEMENTATION
#include <OpenGL/gl3.h>
#include <nuklear_glfw_gl3.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <libgen.h>
#include <limits.h>

struct lm_gui {
    GLFWwindow *window;
    struct nk_glfw glfw;
    struct nk_context *ctx;
    lm_gui_state state;
    lm_gui_daemon *daemon;
    lm_gui_font *font;
    int width, height;
    int fb_width, fb_height;
    float dpi_scale;
    char daemon_path[PATH_MAX];
    int search_id_counter;
    bool running;
};

/* Find daemon binary relative to executable */
static void find_daemon_path(lm_gui *gui)
{
    char exe_path[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (len <= 0) {
        strcpy(gui->daemon_path, "./litemusic-daemon");
        return;
    }
    exe_path[len] = '\0';
    char *dir = dirname(exe_path);
    snprintf(gui->daemon_path, sizeof(gui->daemon_path), "%s/litemusic-daemon", dir);
}

/* GLFW callbacks */
static void glfw_error_callback(int error, const char *desc)
{
    fprintf(stderr, "GLFW error %d: %s\n", error, desc);
}

static void glfw_key_callback(GLFWwindow *win, int key, int scancode, int action, int mods)
{
    lm_gui *gui = glfwGetWindowUserPointer(win);
    if (!gui) return;

    nk_glfw3_key_callback(win, key, scancode, action, mods);

    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        struct nk_context *ctx = gui->ctx;
        bool consumed = lm_gui_handle_key(ctx, &gui->state, gui->daemon, key, scancode, action, mods);

        if (!consumed && key == GLFW_KEY_SLASH && !(mods & GLFW_MOD_SHIFT)) {
            gui->state.search_query[0] = '\0';
            return;
        }
    }
}

static void glfw_char_callback(GLFWwindow *win, unsigned int codepoint)
{
    nk_glfw3_char_callback(win, codepoint);
}

static void glfw_mouse_button_callback(GLFWwindow *win, int button, int action, int mods)
{
    nk_glfw3_mouse_button_callback(win, button, action, mods);
}

static void glfw_cursor_pos_callback(GLFWwindow *win, double x, double y)
{
    lm_gui *gui = glfwGetWindowUserPointer(win);
    if (gui && gui->ctx) nk_input_motion(gui->ctx, (int)x, (int)y);
}

static void glfw_scroll_callback(GLFWwindow *win, double xoff, double yoff)
{
    nk_gflw3_scroll_callback(win, xoff, yoff);
}

static void glfw_framebuffer_size_callback(GLFWwindow *win, int w, int h)
{
    lm_gui *gui = glfwGetWindowUserPointer(win);
    if (gui) {
        gui->fb_width = w;
        gui->fb_height = h;
    }
}

lm_gui *lm_gui_init(const char *title, int width, int height, char err[256])
{
    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        snprintf(err, 256, "glfwInit failed");
        return NULL;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);

    GLFWwindow *win = glfwCreateWindow(width, height, title, NULL, NULL);
    if (!win) {
        glfwTerminate();
        snprintf(err, 256, "glfwCreateWindow failed");
        return NULL;
    }

    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    lm_gui *gui = calloc(1, sizeof(*gui));
    gui->window = win;
    gui->width = width;
    gui->height = height;
    glfwGetFramebufferSize(win, &gui->fb_width, &gui->fb_height);
    gui->dpi_scale = 1.0f;
    glfwSetWindowUserPointer(win, gui);

    glfwSetKeyCallback(win, glfw_key_callback);
    glfwSetCharCallback(win, glfw_char_callback);
    glfwSetMouseButtonCallback(win, glfw_mouse_button_callback);
    glfwSetCursorPosCallback(win, glfw_cursor_pos_callback);
    glfwSetScrollCallback(win, glfw_scroll_callback);
    glfwSetFramebufferSizeCallback(win, glfw_framebuffer_size_callback);

    /* Nuklear with GLFW3+GL3 backend */
    struct nk_glfw *glfw = &gui->glfw;
    gui->ctx = nk_glfw3_init(glfw, win, NK_GLFW3_INSTALL_CALLBACKS);
    if (!gui->ctx) {
        snprintf(err, 256, "nk_glfw3_init failed");
        lm_gui_shutdown(gui);
        return NULL;
    }

    /* Font */
    gui->font = lm_gui_font_default(14.0f);
    if (gui->font) lm_gui_font_set(gui->ctx, gui->font);

    /* State */
    lm_gui_state_init(&gui->state);

    /* Daemon */
    find_daemon_path(gui);
    char daemon_err[256];
    gui->daemon = lm_gui_daemon_start(gui->daemon_path, &gui->state, daemon_err);
    if (!gui->daemon) {
        fprintf(stderr, "Daemon start failed: %s\n", daemon_err);
        snprintf(err, 256, "Daemon failed: %s", daemon_err);
        lm_gui_shutdown(gui);
        return NULL;
    }

    lm_gui_apply_theme(gui->ctx, &LM_GUI_THEMES[gui->state.theme_id]);
    lm_gui_daemon_cmd_state(gui->daemon);

    gui->running = true;
    gui->search_id_counter = 0;
    return gui;
}

int lm_gui_run(lm_gui *gui)
{
    if (!gui || !gui->running) return 1;

    struct nk_glfw *glfw = &gui->glfw;

    while (!glfwWindowShouldClose(gui->window) && gui->running) {
        glfwPollEvents();
        nk_glfw3_new_frame(glfw);

        static int last_theme = -1;
        if (gui->state.theme_id != last_theme) {
            lm_gui_apply_theme(gui->ctx, &LM_GUI_THEMES[gui->state.theme_id]);
            last_theme = gui->state.theme_id;
        }

        lm_gui_render_panels(gui->ctx, &gui->state, gui->daemon, &gui->search_id_counter);

        int width = gui->fb_width;
        int height = gui->fb_height;
        glViewport(0, 0, width, height);
        glClear(GL_COLOR_BUFFER_BIT);
        nk_glfw3_render(glfw, NK_ANTI_ALIASING_ON, 512 * 1024, 128 * 1024);

        glfwSwapBuffers(gui->window);
    }

    return 0;
}

void lm_gui_shutdown(lm_gui *gui)
{
    if (!gui) return;
    if (gui->daemon) lm_gui_daemon_stop(gui->daemon);
    if (gui->font) lm_gui_font_free(gui->font);
    if (gui->ctx) nk_glfw3_shutdown(&gui->glfw);
    if (gui->window) glfwDestroyWindow(gui->window);
    glfwTerminate();
    free(gui);
}

void lm_gui_set_theme(lm_gui *gui, lm_gui_theme_id theme)
{
    if (gui && theme >= 0 && theme < LM_GUI_THEME_COUNT) {
        gui->state.theme_id = theme;
    }
}

lm_gui_theme_id lm_gui_get_theme(const lm_gui *gui)
{
    return gui ? gui->state.theme_id : 0;
}

const char *lm_gui_theme_name(lm_gui_theme_id theme)
{
    if (theme >= 0 && theme < LM_GUI_THEME_COUNT) {
        return LM_GUI_THEMES[theme].name;
    }
    return "Unknown";
}

void lm_gui_save_settings(lm_gui *gui)
{
    if (gui && gui->daemon) {
        lm_gui_daemon_send(gui->daemon, "{\"cmd\":\"settings_save\"}");
    }
}

void lm_gui_load_settings(lm_gui *gui)
{
    if (gui && gui->daemon) {
        lm_gui_daemon_send(gui->daemon, "{\"cmd\":\"settings_load\"}");
    }
}