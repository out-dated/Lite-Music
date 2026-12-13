/*
 * gui_bindings.c - Keyboard shortcuts mapped to daemon commands.
 *
 * Global shortcuts (work even when inputs focused, except Escape).
 * Text input shortcuts (only when no text field focused).
 */
#include <stdbool.h>
#include "gui_bindings.h"
#include "gui_state.h"
#include "gui_daemon.h"
#include <nuklear.h>
#include <string.h>
#include <stdio.h>

/* Key codes (GLFW) */
#define KEY_SPACE       32
#define KEY_ESCAPE      256
#define KEY_ENTER       257
#define KEY_TAB         258
#define KEY_BACKSPACE   259
#define KEY_INSERT      260
#define KEY_DELETE      261
#define KEY_RIGHT       262
#define KEY_LEFT        263
#define KEY_DOWN        264
#define KEY_UP          265
#define KEY_PAGE_UP     266
#define KEY_PAGE_DOWN   267
#define KEY_HOME        268
#define KEY_END         269
#define KEY_F1          290
#define KEY_F2          291
#define KEY_F3          292
#define KEY_F4          293
#define KEY_F5          294
#define KEY_F6          295
#define KEY_F7          296
#define KEY_F8          297
#define KEY_F9          298
#define KEY_F10         299
#define KEY_F11         300
#define KEY_F12         301
#define KEY_KP_ENTER    335
#define KEY_LEFT_SHIFT  340
#define KEY_LEFT_CTRL   341
#define KEY_LEFT_ALT    342
#define KEY_LEFT_SUPER  343
#define KEY_RIGHT_SHIFT 344
#define KEY_RIGHT_CTRL  345
#define KEY_RIGHT_ALT   346
#define KEY_RIGHT_SUPER 347
#define KEY_MENU        348

/* ASCII keys */
#define KEY_A 65
#define KEY_B 66
#define KEY_C 67
#define KEY_D 68
#define KEY_E 69
#define KEY_F 70
#define KEY_G 71
#define KEY_H 72
#define KEY_I 73
#define KEY_J 74
#define KEY_K 75
#define KEY_L 76
#define KEY_M 77
#define KEY_N 78
#define KEY_O 79
#define KEY_P 80
#define KEY_Q 81
#define KEY_R 82
#define KEY_S 83
#define KEY_T 84
#define KEY_U 85
#define KEY_V 86
#define KEY_W 87
#define KEY_X 88
#define KEY_Y 89
#define KEY_Z 90
#define KEY_0 48
#define KEY_1 49
#define KEY_2 50
#define KEY_3 51
#define KEY_4 52
#define KEY_5 53
#define KEY_6 54
#define KEY_7 55
#define KEY_8 56
#define KEY_9 57
#define KEY_COMMA 44
#define KEY_PERIOD 46
#define KEY_SLASH 47
#define KEY_SEMICOLON 59
#define KEY_APOSTROPHE 39
#define KEY_GRAVE 96
#define KEY_LEFT_BRACKET 91
#define KEY_RIGHT_BRACKET 93
#define KEY_BACKSLASH 92
#define KEY_MINUS 45
#define KEY_EQUAL 61

static bool is_text_input_active(struct nk_context *ctx)
{
    return ctx && (ctx->input.keyboard.text_len > 0 || nk_input_has_mouse_click_down_in_rect(&ctx->input, NK_BUTTON_LEFT, nk_rect(0,0,1,1), true));
}

static bool is_search_focused(struct nk_context *ctx)
{
    /* Simple heuristic: if any edit widget was active this frame */
    (void)ctx;
    return false; /* Simplified for this Nuklear version */
}

bool lm_gui_handle_key(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon,
                       int key, int scancode, int action, int mods)
{
    lm_gui_daemon *d = daemon;
    (void)scancode;
    if (action != 1 && action != 2) return false; /* press or repeat */

    bool ctrl = (mods & 1) != 0;
    bool shift = (mods & 2) != 0;
    bool alt = (mods & 4) != 0;
    bool super = (mods & 8) != 0;

    bool text_active = is_text_input_active(ctx);

    /* Global shortcuts (always work) */
    switch (key) {
        case KEY_ESCAPE:
            if (state->dsp_open) { state->dsp_open = 0; return true; }
            if (state->prefs_open) { state->prefs_open = 0; return true; }
            if (state->queue_open) {
                lm_gui_daemon_cmd_state(d); /* just close queue via state */
                state->queue_open = 0;
                return true;
            }
            return false; /* Let window close naturally */

        case KEY_F1:
            state->prefs_open = !state->prefs_open;
            return true;

        case KEY_F2:
            state->dsp_open = !state->dsp_open;
            return true;
    }

    /* When typing in search/input, only allow Escape (handled above) */
    if (text_active) return false;

    /* Transport shortcuts */
    switch (key) {
        case KEY_SPACE:
            lm_gui_daemon_cmd_toggle(d);
            return true;

        case KEY_S:
            lm_gui_daemon_cmd_stop(d);
            return true;

        case KEY_N:
            lm_gui_daemon_cmd_next(d);
            return true;

        case KEY_P:
            lm_gui_daemon_cmd_prev(d);
            return true;

        case KEY_COMMA: /* < */
            if (shift) {
                /* Could do rate down */
            } else {
                lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                    .bass_db = state->dsp.bass_db,
                    .gain_db = state->dsp.gain_db,
                    .normalize = state->dsp.normalize,
                    .speed = state->dsp.speed - 0.05,
                    .pitch_semitones = state->dsp.pitch_semitones
                });
            }
            return true;

        case KEY_PERIOD: /* > */
            if (shift) {
                /* Could do rate up */
            } else {
                lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                    .bass_db = state->dsp.bass_db,
                    .gain_db = state->dsp.gain_db,
                    .normalize = state->dsp.normalize,
                    .speed = state->dsp.speed + 0.05,
                    .pitch_semitones = state->dsp.pitch_semitones
                });
            }
            return true;

        case KEY_LEFT_BRACKET: /* [ - bass down */
            lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                .bass_db = state->dsp.bass_db - 1.0,
                .gain_db = state->dsp.gain_db,
                .normalize = state->dsp.normalize,
                .speed = state->dsp.speed,
                .pitch_semitones = state->dsp.pitch_semitones
            });
            return true;

        case KEY_RIGHT_BRACKET: /* ] - bass up */
            lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                .bass_db = state->dsp.bass_db + 1.0,
                .gain_db = state->dsp.gain_db,
                .normalize = state->dsp.normalize,
                .speed = state->dsp.speed,
                .pitch_semitones = state->dsp.pitch_semitones
            });
            return true;

        case KEY_SEMICOLON: /* ; - gain down */
            lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                .bass_db = state->dsp.bass_db,
                .gain_db = state->dsp.gain_db - 1.0,
                .normalize = state->dsp.normalize,
                .speed = state->dsp.speed,
                .pitch_semitones = state->dsp.pitch_semitones
            });
            return true;

        case KEY_APOSTROPHE: /* ' - gain up */
            lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                .bass_db = state->dsp.bass_db,
                .gain_db = state->dsp.gain_db + 1.0,
                .normalize = state->dsp.normalize,
                .speed = state->dsp.speed,
                .pitch_semitones = state->dsp.pitch_semitones
            });
            return true;

        case KEY_M: /* normalize toggle */
            lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){
                .bass_db = state->dsp.bass_db,
                .gain_db = state->dsp.gain_db,
                .normalize = !state->dsp.normalize,
                .speed = state->dsp.speed,
                .pitch_semitones = state->dsp.pitch_semitones
            });
            return true;
    }

    /* Arrow keys for seek/volume */
    if (key == KEY_LEFT) {
        int64_t pos = state->position_ms - 5000;
        if (pos < 0) pos = 0;
        lm_gui_daemon_cmd_seek(d, pos);
        return true;
    }
    if (key == KEY_RIGHT) {
        int64_t pos = state->position_ms + 5000;
        if (pos > state->duration_ms) pos = state->duration_ms;
        lm_gui_daemon_cmd_seek(d, pos);
        return true;
    }
    if (key == KEY_UP) {
        int vol = state->volume + 5;
        if (vol > 100) vol = 100;
        lm_gui_daemon_cmd_volume(d, vol);
        return true;
    }
    if (key == KEY_DOWN) {
        int vol = state->volume - 5;
        if (vol < 0) vol = 0;
        lm_gui_daemon_cmd_volume(d, vol);
        return true;
    }

    /* / - focus search */
    if (key == KEY_SLASH && !shift) {
        /* Handled in main loop to focus search widget */
        return false;
    }

    /* Ctrl+U - clear search */
    if (ctrl && key == KEY_U) {
        state->search_query[0] = '\0';
        lm_gui_daemon_cmd_suggest(d, "");
        return true;
    }

    /* Ctrl+Q - quit */
    if (ctrl && key == KEY_Q) {
        lm_gui_daemon_cmd_quit(d);
        return true;
    }

    /* Number keys for DSP presets */
    if (key >= KEY_1 && key <= KEY_4) {
        static const lm_gui_dsp presets[4] = {
            {0, 0, 0, 1.0, 0},
            {6, -2, 0, 1.0, 0},
            {-3, 2, 0, 1.0, 0},
            {0, -1, 1, 1.0, 0},
        };
        lm_gui_daemon_cmd_dsp(d, &presets[key - KEY_1]);
        return true;
    }
    if (key == KEY_0) {
        lm_gui_daemon_cmd_dsp(d, &(lm_gui_dsp){0, 0, 0, 1.0, 0});
        return true;
    }

    /* Q - toggle queue */
    if (key == KEY_Q && !ctrl) {
        state->queue_open = !state->queue_open;
        return true;
    }

    return false;
}

const char *lm_gui_binding_name(int key, int mods)
{
    static char buf[64];
    const char *mod_str = "";
    if (mods & 1) mod_str = "Ctrl+";
    else if (mods & 4) mod_str = "Alt+";
    else if (mods & 8) mod_str = "Super+";
    else if (mods & 2) mod_str = "Shift+";

    const char *key_str = "";
    switch (key) {
        case KEY_SPACE: key_str = "Space"; break;
        case KEY_ESCAPE: key_str = "Esc"; break;
        case KEY_ENTER: key_str = "Enter"; break;
        case KEY_TAB: key_str = "Tab"; break;
        case KEY_LEFT: key_str = "Left"; break;
        case KEY_RIGHT: key_str = "Right"; break;
        case KEY_UP: key_str = "Up"; break;
        case KEY_DOWN: key_str = "Down"; break;
        case KEY_SLASH: key_str = "/"; break;
        case KEY_COMMA: key_str = ","; break;
        case KEY_PERIOD: key_str = "."; break;
        case KEY_SEMICOLON: key_str = ";"; break;
        case KEY_APOSTROPHE: key_str = "'"; break;
        case KEY_LEFT_BRACKET: key_str = "["; break;
        case KEY_RIGHT_BRACKET: key_str = "]"; break;
        case KEY_M: key_str = "M"; break;
        case KEY_N: key_str = "N"; break;
        case KEY_P: key_str = "P"; break;
        case KEY_S: key_str = "S"; break;
        case KEY_Q: key_str = "Q"; break;
        case KEY_A: key_str = "A"; break;
        case KEY_1: key_str = "1"; break;
        case KEY_2: key_str = "2"; break;
        case KEY_3: key_str = "3"; break;
        case KEY_4: key_str = "4"; break;
        case KEY_0: key_str = "0"; break;
        case KEY_F1: key_str = "F1"; break;
        case KEY_F2: key_str = "F2"; break;
        default:
            if (key >= KEY_A && key <= KEY_Z) {
                key_str = buf;
                snprintf(buf, sizeof(buf), "%c", key);
            } else {
                return "Unknown";
            }
    }
    snprintf(buf, sizeof(buf), "%s%s", mod_str, key_str);
    return buf;
}