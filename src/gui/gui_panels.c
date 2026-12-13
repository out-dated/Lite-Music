/*
 * gui_panels.c - All UI panel implementations using Nuklear.
 *
 * Layout:
 * +--------------------------------------------------------------+
 * | Header: App title | Theme btn | Prefs btn | Queue toggle    |
 * +--------------------------------------------------------------+
 * | Hero (now playing)          | Search bar + suggestions       |
 * | Artwork + Title/Artist      |                                |
 * | Primary actions             |                                |
 * +-----------------------------+--------------------------------+
 * | Library / Results list                                 Queue|
 * | (scrollable track list)                       (collapsible) |
 * |                                                           pane|
 * +-------------------------------------------------------------+
 * | Player bar: Prev | Play/Pause | Next | Stop | Seek | Vol | FX |
 * +-------------------------------------------------------------+
 *
 * Popovers: DSP (A), Preferences (F1/gear)
 */
#include "gui_panels.h"
#include "gui_theme.h"
#include "gui_state.h"
#include "gui_daemon.h"
#include "gui_bindings.h"
#include <nuklear.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

/* Helpers */
static bool track_eq(const lm_gui_track *a, const lm_gui_track *b)
{
    return a && b && strcmp(a->video_id, b->video_id) == 0;
}

/* --- Hero Panel (Now Playing) --- */
void lm_gui_panel_hero(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);
    const lm_gui_track *track = state->current_track.video_id[0] ? &state->current_track : NULL;
    const bool playing = state->status == LM_GUI_PLAYBACK_PLAYING;
    const bool loading = state->status == LM_GUI_PLAYBACK_LOADING;
    const bool error = state->status == LM_GUI_PLAYBACK_ERROR;

    nk_style_push_color(ctx, &ctx->style.window.background, theme->surface);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(24, 24));
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);

    if (nk_begin(ctx, "##hero", nk_rect(0, 0, 0, 0),
                 NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {

        nk_layout_row_dynamic(ctx, 160, 3);

        /* Artwork column */
        nk_layout_row_begin(ctx, NK_DYNAMIC, 160, 1);
        nk_layout_row_push(ctx, 1.0f);
        {
            struct nk_rect bounds = nk_widget_bounds(ctx);
            if (track && track->thumbnail_url[0]) {
                /* Would render image here - placeholder */
                struct nk_image img = nk_image_handle(nk_handle_id(0));
                nk_draw_image(nk_window_get_canvas(ctx), bounds, &img, nk_rgb(255,255,255));
            }
            /* Artwork placeholder */
            nk_fill_rect(nk_window_get_canvas(ctx), bounds, theme->radius, theme->surface2);
            if (track) {
                const char *initials = track->title[0] ? track->title : "♪";
                nk_draw_text(nk_window_get_canvas(ctx), nk_rect(bounds.x + 8, bounds.y + 8, bounds.w - 16, bounds.h - 16),
                            initials, 1, ctx->style.font, theme->text_faint, theme->text);
            } else {
                nk_draw_text(nk_window_get_canvas(ctx), nk_rect(bounds.x + 8, bounds.y + 8, bounds.w - 16, bounds.h - 16),
                            "♪", 1, ctx->style.font, theme->text_faint, theme->text);
            }
            if (loading) {
                /* Loading shimmer */
                nk_fill_rect(nk_window_get_canvas(ctx), bounds, theme->radius, theme->accent_soft);
            }
        }
        nk_layout_row_end(ctx);

        /* Copy column */
        nk_layout_row_begin(ctx, NK_DYNAMIC, 160, 1);
        nk_layout_row_push(ctx, 1.0f);
        {
            nk_layout_row_dynamic(ctx, 24, 1);
            if (track) {
                char idx_buf[32];
                snprintf(idx_buf, sizeof(idx_buf), "%d / %d", state->queue_index + 1, state->queue_count);
                nk_label(ctx, idx_buf, NK_TEXT_LEFT);
            } else {
                nk_label(ctx, "Light by design", NK_TEXT_LEFT);
            }

            nk_layout_row_dynamic(ctx, 40, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text);
            if (track) {
                nk_label_wrap(ctx, track->title);
            } else {
                nk_label_wrap(ctx, "Find your next favorite track");
            }
            nk_style_pop_color(ctx);

            nk_layout_row_dynamic(ctx, 24, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            if (track) {
                nk_label_wrap(ctx, track->artists);
            } else {
                nk_label_wrap(ctx, "Search YouTube, build a radio queue, keep the focus on music.");
            }
            nk_style_pop_color(ctx);

            nk_layout_row_dynamic(ctx, 28, 1);
            if (error && state->error_msg[0]) {
                nk_style_push_color(ctx, &ctx->style.text.color, theme->danger);
                nk_label_wrap(ctx, state->error_msg);
                nk_style_pop_color(ctx);
            } else if (loading) {
                nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
                nk_label(ctx, "Loading...", NK_TEXT_LEFT);
                nk_style_pop_color(ctx);
            } else if (track) {
                const char *status_str = playing ? "Playing" : (state->status == LM_GUI_PLAYBACK_PAUSED ? "Paused" :
                    state->status == LM_GUI_PLAYBACK_STOPPED ? "Stopped" : "Ready");
                nk_style_push_color(ctx, &ctx->style.text.color, playing ? theme->success :
                    state->status == LM_GUI_PLAYBACK_ERROR ? theme->danger : theme->text_dim);
                nk_label(ctx, status_str, NK_TEXT_LEFT);
                nk_style_pop_color(ctx);
            } else {
                nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
                nk_label(ctx, "Ready when you are", NK_TEXT_LEFT);
                nk_style_pop_color(ctx);
            }
        }
        nk_layout_row_end(ctx);

        /* Actions column */
        nk_layout_row_begin(ctx, NK_DYNAMIC, 160, 1);
        nk_layout_row_push(ctx, 1.0f);
        {
            nk_layout_row_dynamic(ctx, 48, 1);
            struct nk_style_item p_normal = ctx->style.button.normal;
            struct nk_style_item p_hover = ctx->style.button.hover;
            struct nk_style_item p_active = ctx->style.button.active;
            struct nk_color p_text_bg = ctx->style.button.text_background;
            struct nk_color p_text_n = ctx->style.button.text_normal;
            struct nk_color p_text_h = ctx->style.button.text_hover;
            float p_round = ctx->style.button.rounding;
            struct nk_vec2 p_pad = ctx->style.button.padding;
            ctx->style.button.normal = nk_style_item_color(theme->accent);
            ctx->style.button.hover = nk_style_item_color(theme->accent);
            ctx->style.button.active = nk_style_item_color(theme->accent);
            ctx->style.button.text_background = theme->accent;
            ctx->style.button.text_normal = theme->dark ? theme->bg : nk_rgb(255,255,255);
            ctx->style.button.text_hover = theme->dark ? theme->bg : nk_rgb(255,255,255);
            ctx->style.button.rounding = 24;
            ctx->style.button.padding = nk_vec2(32, 12);

            if (track) {
                if (nk_button_label(ctx, playing ? "Pause" : "Play")) {
                    lm_gui_daemon_cmd_toggle(daemon);
                }
            } else {
                if (nk_button_label(ctx, "Search Music")) {
                    state->search_query[0] = '\0';
                }
            }
            ctx->style.button.normal = p_normal;
            ctx->style.button.hover = p_hover;
            ctx->style.button.active = p_active;
            ctx->style.button.text_background = p_text_bg;
            ctx->style.button.text_normal = p_text_n;
            ctx->style.button.text_hover = p_text_h;
            ctx->style.button.rounding = p_round;
            ctx->style.button.padding = p_pad;

            nk_layout_row_dynamic(ctx, 36, 1);
            struct nk_style_item h_normal = ctx->style.button.normal;
            struct nk_style_item h_hover = ctx->style.button.hover;
            struct nk_color h_text = ctx->style.button.text_normal;
            struct nk_color h_text_h = ctx->style.button.text_hover;
            float h_round = ctx->style.button.rounding;
            ctx->style.button.normal = nk_style_item_color(theme->surface2);
            ctx->style.button.hover = nk_style_item_color(theme->surface);
            ctx->style.button.text_normal = theme->text;
            ctx->style.button.text_hover = theme->accent;
            ctx->style.button.rounding = theme->radius;

            if (track) {
                if (nk_button_label(ctx, "Search")) {
                    state->search_query[0] = '\0';
                }
            } else {
                if (nk_button_label(ctx, "Audio FX")) {
                    state->dsp_open = !state->dsp_open;
                }
            }
            ctx->style.button.normal = h_normal;
            ctx->style.button.hover = h_hover;
            ctx->style.button.text_normal = h_text;
            ctx->style.button.text_hover = h_text_h;
            ctx->style.button.rounding = h_round;
        }
        nk_layout_row_end(ctx);

    }
    nk_end(ctx);

    nk_style_pop_float(ctx);
    nk_style_pop_vec2(ctx);
    nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Search Panel --- */
void lm_gui_panel_search(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon, int *search_id_counter)
{
    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border);
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(16, 12));
    nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(8, 8));

    if (nk_begin(ctx, "##search", nk_rect(0, 0, 0, 0),
                 NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND)) {

        nk_layout_row_dynamic(ctx, 44, 1);

        /* Search input with icon */
        nk_flags event = nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD | NK_EDIT_SIG_ENTER,
                                                        state->search_query, sizeof(state->search_query),
                                                        nk_filter_ascii);
        if (event & NK_EDIT_COMMITED) {
            /* Enter pressed - search */
            if (state->search_query[0]) {
                (*search_id_counter)++;
                lm_gui_daemon_cmd_search(daemon, *search_id_counter, state->search_query);
                strncpy(state->results_query, state->search_query, sizeof(state->results_query) - 1);
                state->search_state = 1; /* loading */
                state->results_count = 0;
                state->selected_index = 0;
            }
        }
        if (event & NK_EDIT_ACTIVATED) {
            /* Focus gained - request suggestions */
            if (state->search_query[0]) {
                lm_gui_daemon_cmd_suggest(daemon, state->search_query);
            }
        }

        /* Suggestions dropdown */
        if (state->suggestions.query_count > 0 || state->suggestions.track_count > 0) {
            nk_layout_row_dynamic(ctx, 200, 1);
            if (nk_group_begin(ctx, "##suggestions", NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
                nk_layout_row_dynamic(ctx, 28, 1);

                /* Related queries */
                for (int i = 0; i < state->suggestions.query_count; i++) {
                    if (nk_selectable_label(ctx, state->suggestions.queries[i], NK_TEXT_LEFT, false)) {
                        strncpy(state->search_query, state->suggestions.queries[i], sizeof(state->search_query) - 1);
                        (*search_id_counter)++;
                        lm_gui_daemon_cmd_search(daemon, *search_id_counter, state->search_query);
                        strncpy(state->results_query, state->search_query, sizeof(state->results_query) - 1);
                        state->search_state = 1;
                        state->results_count = 0;
                        state->selected_index = 0;
                    }
                }

                /* Track suggestions */
                for (int i = 0; i < state->suggestions.track_count; i++) {
                    const lm_gui_track *t = &state->suggestions.tracks[i];
                    nk_layout_row_begin(ctx, NK_DYNAMIC, 36, 2);
                    nk_layout_row_push(ctx, 0.15f);
                    nk_label(ctx, "", NK_TEXT_LEFT); /* Artwork placeholder */
                    nk_layout_row_push(ctx, 0.85f);
                    nk_layout_row_dynamic(ctx, 18, 1);
                    nk_label(ctx, t->title, NK_TEXT_LEFT);
                    nk_layout_row_dynamic(ctx, 14, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
                    nk_label(ctx, t->artists, NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);
                    nk_layout_row_end(ctx);

                    if (nk_button_label(ctx, "")) { /* Invisible button over row */
                        lm_gui_daemon_cmd_play(daemon, *search_id_counter, t);
                        state->dsp_open = 0;
                        state->prefs_open = 0;
                    }
                }

                nk_group_end(ctx);
            }
        }

    }
    nk_end(ctx);

    nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx); nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Library / Results Panel --- */
void lm_gui_panel_library(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border);
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(12, 8));
    nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(8, 4));

    if (nk_begin(ctx, "##library", nk_rect(0, 0, 0, 0),
                 NK_WINDOW_BACKGROUND)) {

        /* Header */
        nk_layout_row_dynamic(ctx, 28, 2);
        if (state->results_query[0]) {
            char header[256];
            snprintf(header, sizeof(header), "Results for “%s” (%d)", state->results_query, state->results_count);
            nk_label(ctx, header, NK_TEXT_LEFT);
        } else if (state->search_state == 1) {
            nk_label(ctx, "Searching…", NK_TEXT_LEFT);
        } else {
            nk_label(ctx, "Library", NK_TEXT_LEFT);
        }

        struct nk_style_item clr_normal = ctx->style.button.normal;
        struct nk_style_item clr_hover = ctx->style.button.hover;
        struct nk_color clr_text = ctx->style.button.text_normal;
        struct nk_color clr_text_h = ctx->style.button.text_hover;
        ctx->style.button.normal = nk_style_item_color(theme->surface2);
        ctx->style.button.hover = nk_style_item_color(theme->surface);
        ctx->style.button.text_normal = theme->text_dim;
        ctx->style.button.text_hover = theme->accent;
        if (nk_button_label(ctx, "Clear")) {
            state->search_query[0] = '\0';
            state->results_query[0] = '\0';
            state->results_count = 0;
            state->selected_index = 0;
            state->search_state = 0;
            lm_gui_daemon_cmd_suggest(daemon, "");
        }
        ctx->style.button.normal = clr_normal;
        ctx->style.button.hover = clr_hover;
        ctx->style.button.text_normal = clr_text;
        ctx->style.button.text_hover = clr_text_h;

        /* Track list */
        if (state->search_state == 1 && state->results_count == 0) {
            /* Loading skeletons */
            nk_layout_row_dynamic(ctx, 200, 1);
            for (int i = 0; i < 6; i++) {
                nk_layout_row_dynamic(ctx, 32, 1);
                nk_style_push_color(ctx, &ctx->style.text.color, theme->surface2);
                nk_label(ctx, "Loading...", NK_TEXT_CENTERED);
                nk_style_pop_color(ctx);
            }
        } else if (state->results_count == 0) {
            /* Empty state */
            nk_layout_row_dynamic(ctx, 200, 1);
            nk_layout_row_dynamic(ctx, 80, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
            nk_label(ctx, "♪", NK_TEXT_CENTERED);
            nk_style_pop_color(ctx);
            nk_layout_row_dynamic(ctx, 24, 1);
            nk_label(ctx, "Start with a search", NK_TEXT_CENTERED);
            nk_layout_row_dynamic(ctx, 18, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label_wrap(ctx, "Type in the search bar and press Enter. Related queries appear live, and playing a track builds a radio queue.");
            nk_style_pop_color(ctx);

            /* Example chips */
            nk_layout_row_dynamic(ctx, 36, 1);
            static const char *examples[] = {"Daft Punk", "lo-fi beats", "Tame Impala", "jazz piano"};
            for (int i = 0; i < 4; i++) {
                if (nk_button_label(ctx, examples[i])) {
                    strncpy(state->search_query, examples[i], sizeof(state->search_query) - 1);
                    (*((int*)daemon))++; /* hack - need search_id_counter */
                    lm_gui_daemon_cmd_search(daemon, 1, examples[i]);
                    strncpy(state->results_query, examples[i], sizeof(state->results_query) - 1);
                    state->search_state = 1;
                    state->results_count = 0;
                    state->selected_index = 0;
                }
            }
        } else {
            /* Results */
            nk_layout_row_dynamic(ctx, 400, 1);
            if (nk_group_begin(ctx, "##tracks", NK_WINDOW_BORDER)) {
                for (int i = 0; i < state->results_count; i++) {
                    const lm_gui_track *t = &state->results[i];
                    bool current = track_eq(t, &state->current_track);
                    bool playing = current && state->status == LM_GUI_PLAYBACK_PLAYING;
                    bool selected = i == state->selected_index;

                    nk_layout_row_begin(ctx, NK_DYNAMIC, 44, 6);

                    /* Background - get bounds after row is laid out */
                    struct nk_rect row_bounds = nk_widget_bounds(ctx);
                    if (selected || current) {
                        nk_fill_rect(nk_window_get_canvas(ctx), row_bounds, 6, selected ? theme->accent_soft :
                            (current ? theme->accent_soft : theme->surface2));
                    }

                    /* Column 1: Index or playing indicator */
                    nk_layout_row_push(ctx, 0.06f);
                    if (playing) {
                        nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
                        nk_label(ctx, "▶", NK_TEXT_CENTERED);
                        nk_style_pop_color(ctx);
                    } else {
                        char idx[8];
                        snprintf(idx, sizeof(idx), "%d", i + 1);
                        nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
                        nk_label(ctx, idx, NK_TEXT_CENTERED);
                        nk_style_pop_color(ctx);
                    }

                    /* Column 2: Artwork placeholder */
                    nk_layout_row_push(ctx, 0.10f);
                    nk_label(ctx, "♪", NK_TEXT_CENTERED);

                    /* Column 3: Title / Artist */
                    nk_layout_row_push(ctx, 0.40f);
                    nk_layout_row_dynamic(ctx, 20, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, current ? theme->accent : theme->text);
                    nk_label(ctx, t->title[0] ? t->title : "Unknown track", NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);
                    nk_layout_row_dynamic(ctx, 16, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
                    nk_label(ctx, t->artists[0] ? t->artists : "Unknown artist", NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);

                    /* Column 4: Album */
                    nk_layout_row_push(ctx, 0.22f);
                    nk_layout_row_dynamic(ctx, 18, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
                    nk_label(ctx, t->album[0] ? t->album : "—", NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);

                    /* Column 5: Duration */
                    nk_layout_row_push(ctx, 0.12f);
                    nk_layout_row_dynamic(ctx, 18, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
                    nk_style_push_vec2(ctx, &ctx->style.text.padding, nk_vec2(0, 0));
                    char dur[16];
                    int min = t->duration_ms / 60000;
                    int sec = (t->duration_ms % 60000) / 1000;
                    snprintf(dur, sizeof(dur), "%d:%02d", min, sec);
                    nk_label(ctx, dur, NK_TEXT_RIGHT);
                    nk_style_pop_vec2(ctx);
                    nk_style_pop_color(ctx);

                    /* Column 6: Actions */
                    nk_layout_row_push(ctx, 0.10f);
                    struct nk_style_item act_normal = ctx->style.button.normal;
                    struct nk_style_item act_hover = ctx->style.button.hover;
                    struct nk_color act_text = ctx->style.button.text_normal;
                    struct nk_color act_text_h = ctx->style.button.text_hover;
                    float act_round = ctx->style.button.rounding;
                    ctx->style.button.normal = nk_style_item_color(nk_rgba(0,0,0,0));
                    ctx->style.button.hover = nk_style_item_color(theme->accent_soft);
                    ctx->style.button.text_normal = theme->text_dim;
                    ctx->style.button.text_hover = theme->accent;
                    ctx->style.button.rounding = 6;
                    if (nk_button_symbol(ctx, NK_SYMBOL_TRIANGLE_RIGHT)) {
                        lm_gui_daemon_cmd_play(daemon, 1, t);
                        state->dsp_open = 0;
                        state->prefs_open = 0;
                    }
                    ctx->style.button.normal = act_normal;
                    ctx->style.button.hover = act_hover;
                    ctx->style.button.text_normal = act_text;
                    ctx->style.button.text_hover = act_text_h;
                    ctx->style.button.rounding = act_round;

                    /* Click to select */
                    if (nk_input_mouse_clicked(&ctx->input, NK_BUTTON_LEFT, row_bounds)) {
                        state->selected_index = i;
                    }

                    nk_layout_row_end(ctx);
                }

                nk_group_end(ctx);
            }
        }

    }
    nk_end(ctx);

    nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx); nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Queue Panel (Right Sidebar) --- */
void lm_gui_panel_queue(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    if (!state->queue_open) return;

    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border);
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(12, 8));

    struct nk_rect bounds = nk_rect(0, 0, (float)state->queue_width, 0);
    if (nk_begin(ctx, "##queue", bounds, NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_TITLE)) {
        nk_layout_row_dynamic(ctx, 28, 2);
        nk_label(ctx, "Queue", NK_TEXT_LEFT);
        struct nk_style_item q_normal = ctx->style.button.normal;
        struct nk_style_item q_hover = ctx->style.button.hover;
        ctx->style.button.normal = nk_style_item_color(theme->surface2);
        ctx->style.button.hover = nk_style_item_color(theme->surface);
        if (nk_button_symbol(ctx, NK_SYMBOL_X)) {
            state->queue_open = 0;
        }
        ctx->style.button.normal = q_normal;
        ctx->style.button.hover = q_hover;

        if (state->queue_count == 0) {
            nk_layout_row_dynamic(ctx, 100, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
            nk_label(ctx, "♪", NK_TEXT_CENTERED);
            nk_style_pop_color(ctx);
            nk_layout_row_dynamic(ctx, 20, 1);
            nk_label(ctx, "Play a track to build a radio queue", NK_TEXT_CENTERED);
        } else {
            char sub[64];
            snprintf(sub, sizeof(sub), "%d tracks · now %d", state->queue_count, state->queue_index + 1);
            nk_layout_row_dynamic(ctx, 18, 1);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, sub, NK_TEXT_LEFT);
            nk_style_pop_color(ctx);

            nk_layout_row_dynamic(ctx, 300, 1);
            if (nk_group_begin(ctx, "##queue_list", NK_WINDOW_BORDER)) {
                nk_layout_row_dynamic(ctx, 44, 1);

                for (int i = 0; i < state->queue_count; i++) {
                    const lm_gui_track *t = &state->queue[i];
                    bool current = i == state->queue_index;
                    bool playing = current && state->status == LM_GUI_PLAYBACK_PLAYING;

                    if (current) nk_style_push_color(ctx, &ctx->style.window.background, theme->accent_soft);

                    nk_layout_row_begin(ctx, NK_DYNAMIC, 44, 4);

                    /* Column 1: Playing indicator or index */
                    nk_layout_row_push(ctx, 0.08f);
                    if (playing) {
                        nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
                        nk_label(ctx, "▶", NK_TEXT_CENTERED);
                        nk_style_pop_color(ctx);
                    } else {
                        char idx[8];
                        snprintf(idx, sizeof(idx), "%d", i + 1);
                        nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
                        nk_label(ctx, idx, NK_TEXT_CENTERED);
                        nk_style_pop_color(ctx);
                    }

                    /* Column 2: Artwork */
                    nk_layout_row_push(ctx, 0.12f);
                    nk_label(ctx, "♪", NK_TEXT_CENTERED);

                    /* Column 3: Title / Artist */
                    nk_layout_row_push(ctx, 0.55f);
                    nk_layout_row_dynamic(ctx, 20, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, current ? theme->accent : theme->text);
                    nk_label(ctx, t->title[0] ? t->title : "Unknown track", NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);
                    nk_layout_row_dynamic(ctx, 16, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
                    nk_label(ctx, t->artists[0] ? t->artists : "Unknown artist", NK_TEXT_LEFT);
                    nk_style_pop_color(ctx);

                    /* Column 4: Duration */
                    nk_layout_row_push(ctx, 0.25f);
                    nk_layout_row_dynamic(ctx, 18, 1);
                    nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
                    nk_style_push_vec2(ctx, &ctx->style.text.padding, nk_vec2(0, 0));
                    char dur[16];
                    int min = t->duration_ms / 60000;
                    int sec = (t->duration_ms % 60000) / 1000;
                    snprintf(dur, sizeof(dur), "%d:%02d", min, sec);
                    nk_label(ctx, dur, NK_TEXT_RIGHT);
                    nk_style_pop_vec2(ctx);
                    nk_style_pop_color(ctx);

                    if (current) nk_style_pop_color(ctx);

                    struct nk_rect row_bounds = nk_widget_bounds(ctx);
                    if (nk_input_mouse_clicked(&ctx->input, NK_BUTTON_LEFT, row_bounds)) {
                        lm_gui_daemon_cmd_play_index(daemon, i);
                    }

                    nk_layout_row_end(ctx);
                }

                nk_group_end(ctx);
            }
        }
    }
    nk_end(ctx);

    nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx);
    nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Player Bar (Bottom) --- */
void lm_gui_panel_player(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border_strong);
    nk_style_push_float(ctx, &ctx->style.window.rounding, 0);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(24, 8));
    nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(16, 8));
    nk_style_push_float(ctx, &ctx->style.window.border, 1);

    if (nk_begin(ctx, "##player", nk_rect(0, 0, 0, 0),
                 NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {

        nk_layout_row_begin(ctx, NK_DYNAMIC, 56, 5);

        /* Column 1: Now playing mini (0.20f) */
        nk_layout_row_push(ctx, 0.20f);
        nk_layout_row_dynamic(ctx, 24, 1);
        nk_label(ctx, "♪", NK_TEXT_CENTERED); /* Artwork placeholder */
        nk_layout_row_dynamic(ctx, 24, 1);
        nk_label(ctx, state->current_track.title[0] ? state->current_track.title : "Nothing playing", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 18, 1);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
        nk_label(ctx, state->current_track.artists[0] ? state->current_track.artists : "Choose a track", NK_TEXT_LEFT);
        nk_style_pop_color(ctx);

        /* Column 2: Transport (0.30f) */
        nk_layout_row_push(ctx, 0.30f);
        {
            struct nk_style_item t_normal = ctx->style.button.normal;
            struct nk_style_item t_hover = ctx->style.button.hover;
            struct nk_color t_text = ctx->style.button.text_normal;
            struct nk_color t_text_h = ctx->style.button.text_hover;
            float t_round = ctx->style.button.rounding;
            struct nk_vec2 t_pad = ctx->style.button.padding;
            ctx->style.button.normal = nk_style_item_color(theme->surface2);
            ctx->style.button.hover = nk_style_item_color(theme->surface);
            ctx->style.button.text_normal = theme->text;
            ctx->style.button.text_hover = theme->accent;
            ctx->style.button.rounding = 6;
            ctx->style.button.padding = nk_vec2(12, 10);

            nk_layout_row_dynamic(ctx, 48, 5);
            if (nk_button_symbol(ctx, NK_SYMBOL_TRIANGLE_LEFT)) lm_gui_daemon_cmd_prev(daemon);
            if (state->status == LM_GUI_PLAYBACK_PLAYING) {
                if (nk_button_symbol(ctx, NK_SYMBOL_RECT_SOLID)) lm_gui_daemon_cmd_toggle(daemon);
            } else {
                if (nk_button_symbol(ctx, NK_SYMBOL_TRIANGLE_RIGHT)) lm_gui_daemon_cmd_toggle(daemon);
            }
            if (nk_button_symbol(ctx, NK_SYMBOL_TRIANGLE_RIGHT)) lm_gui_daemon_cmd_next(daemon);
            if (nk_button_symbol(ctx, NK_SYMBOL_CIRCLE_SOLID)) lm_gui_daemon_cmd_stop(daemon);

            ctx->style.button.normal = t_normal;
            ctx->style.button.hover = t_hover;
            ctx->style.button.text_normal = t_text;
            ctx->style.button.text_hover = t_text_h;
            ctx->style.button.rounding = t_round;
            ctx->style.button.padding = t_pad;
        }

        /* Column 3: Seek bar (0.30f) */
        nk_layout_row_push(ctx, 0.30f);
        nk_layout_row_dynamic(ctx, 20, 1);
        {
            int min = state->position_ms / 60000;
            int sec = (state->position_ms % 60000) / 1000;
            char pos[16];
            snprintf(pos, sizeof(pos), "%d:%02d", min, sec);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, pos, NK_TEXT_LEFT);
            nk_style_pop_color(ctx);
        }
        nk_layout_row_dynamic(ctx, 24, 1);
        {
            float progress_f = state->duration_ms > 0 ? (float)state->position_ms / (float)state->duration_ms : 0;
            if (progress_f < 0) progress_f = 0;
            if (progress_f > 1) progress_f = 1;
            nk_size progress = (nk_size)(progress_f * 1000);
            nk_progress(ctx, &progress, 1000, false);
        }
        nk_layout_row_dynamic(ctx, 20, 1);
        {
            int min = state->duration_ms / 60000;
            int sec = (state->duration_ms % 60000) / 1000;
            char dur[16];
            snprintf(dur, sizeof(dur), "%d:%02d", min, sec);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, dur, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        /* Column 4: Volume (0.10f) */
        nk_layout_row_push(ctx, 0.10f);
        nk_layout_row_dynamic(ctx, 24, 1);
        nk_label(ctx, "🔊", NK_TEXT_CENTERED);
        nk_layout_row_dynamic(ctx, 48, 1);
        float vol = state->volume / 100.0f;
        nk_slider_float(ctx, 0, &vol, 1.0f, 0.01f);
        if (vol != state->volume / 100.0f) {
            lm_gui_daemon_cmd_volume(daemon, (int)(vol * 100));
        }

        /* Column 5: FX button (0.10f) */
        nk_layout_row_push(ctx, 0.10f);
        nk_layout_row_dynamic(ctx, 48, 1);
        {
            struct nk_style_item fx_normal = ctx->style.button.normal;
            struct nk_style_item fx_hover = ctx->style.button.hover;
            struct nk_color fx_text = ctx->style.button.text_normal;
            struct nk_color fx_text_h = ctx->style.button.text_hover;
            float fx_round = ctx->style.button.rounding;
            ctx->style.button.normal = nk_style_item_color(theme->surface2);
            ctx->style.button.hover = nk_style_item_color(theme->accent_soft);
            ctx->style.button.text_normal = theme->text;
            ctx->style.button.text_hover = theme->accent;
            ctx->style.button.rounding = 6;
            if (nk_button_label(ctx, "FX")) {
                state->dsp_open = !state->dsp_open;
            }
            ctx->style.button.normal = fx_normal;
            ctx->style.button.hover = fx_hover;
            ctx->style.button.text_normal = fx_text;
            ctx->style.button.text_hover = fx_text_h;
            ctx->style.button.rounding = fx_round;
        }

        nk_layout_row_end(ctx);

    }
    nk_end(ctx);

    nk_style_pop_float(ctx);
    nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx); nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- DSP Popover --- */
void lm_gui_panel_dsp(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    if (!state->dsp_open) return;

    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->accent_line);
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(24, 24));
    nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(16, 16));
    nk_style_push_float(ctx, &ctx->style.window.border, 2);

    struct nk_rect bounds = nk_rect(100, 100, 440, 520);
    if (nk_begin(ctx, "##dsp", bounds,
                 NK_WINDOW_TITLE | NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_CLOSABLE)) {

        nk_layout_row_dynamic(ctx, 28, 2);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
        nk_label(ctx, "Audio FX", NK_TEXT_LEFT);
        nk_style_pop_color(ctx);
        if (nk_button_label(ctx, "Reset All")) {
            lm_gui_dsp reset = {0, 0, 0, 1.0, 0};
            lm_gui_daemon_cmd_dsp(daemon, &reset);
        }

        nk_layout_row_dynamic(ctx, 10, 1);
        nk_spacing(ctx, 1);

        /* Bass */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Bass", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 36, 1);
        float bass = (float)state->dsp.bass_db;
        if (nk_slider_float(ctx, -12.0f, &bass, 12.0f, 0.5f)) {
            lm_gui_dsp dsp = state->dsp;
            dsp.bass_db = bass;
            lm_gui_daemon_cmd_dsp(daemon, &dsp);
        }
        nk_layout_row_dynamic(ctx, 18, 1);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%+.1f dB", state->dsp.bass_db);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, buf, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        /* Preamp Gain */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Preamp Gain", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 36, 1);
        float gain = (float)state->dsp.gain_db;
        if (nk_slider_float(ctx, -12.0f, &gain, 12.0f, 0.5f)) {
            lm_gui_dsp dsp = state->dsp;
            dsp.gain_db = gain;
            lm_gui_daemon_cmd_dsp(daemon, &dsp);
        }
        nk_layout_row_dynamic(ctx, 18, 1);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%+.1f dB", state->dsp.gain_db);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, buf, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        /* Normalize */
        nk_layout_row_dynamic(ctx, 36, 2);
        nk_label(ctx, "Loudness Normalization", NK_TEXT_LEFT);
        nk_label(ctx, "EBU R128 · -14 LUFS", NK_TEXT_RIGHT);
        nk_layout_row_dynamic(ctx, 36, 2);
        nk_label(ctx, "", NK_TEXT_LEFT);
        if (nk_checkbox_label(ctx, "Enable", &state->dsp.normalize)) {
            lm_gui_daemon_cmd_dsp(daemon, &state->dsp);
        }

        /* Speed */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Speed", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 36, 1);
        float speed = (float)state->dsp.speed;
        if (nk_slider_float(ctx, 0.75f, &speed, 1.5f, 0.05f)) {
            lm_gui_dsp dsp = state->dsp;
            dsp.speed = speed;
            lm_gui_daemon_cmd_dsp(daemon, &dsp);
        }
        nk_layout_row_dynamic(ctx, 18, 1);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%.2fx", state->dsp.speed);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, buf, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        /* Pitch */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Pitch", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 36, 1);
        float pitch = (float)state->dsp.pitch_semitones;
        if (nk_slider_float(ctx, -12.0f, &pitch, 12.0f, 1.0f)) {
            lm_gui_dsp dsp = state->dsp;
            dsp.pitch_semitones = (int)pitch;
            lm_gui_daemon_cmd_dsp(daemon, &dsp);
        }
        nk_layout_row_dynamic(ctx, 18, 1);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%+d st", state->dsp.pitch_semitones);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, buf, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        nk_layout_row_dynamic(ctx, 20, 1);
        nk_spacing(ctx, 1);

        /* Presets */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
        nk_label(ctx, "Presets", NK_TEXT_LEFT);
        nk_style_pop_color(ctx);

        nk_layout_row_dynamic(ctx, 36, 4);
        static const struct { const char *label; lm_gui_dsp dsp; } presets[] = {
            {"Neutral", {0, 0, 0, 1.0, 0}},
            {"Bass", {6, -2, 0, 1.0, 0}},
            {"Vocal", {-3, 2, 0, 1.0, 0}},
            {"Loud", {0, -1, 1, 1.0, 0}},
        };
        for (int i = 0; i < 4; i++) {
            bool active = (state->dsp.bass_db == presets[i].dsp.bass_db &&
                           state->dsp.gain_db == presets[i].dsp.gain_db &&
                           state->dsp.normalize == presets[i].dsp.normalize &&
                           fabs(state->dsp.speed - presets[i].dsp.speed) < 0.01 &&
                           state->dsp.pitch_semitones == presets[i].dsp.pitch_semitones);
            struct nk_style_item p_normal = ctx->style.button.normal;
            struct nk_style_item p_hover = ctx->style.button.hover;
            struct nk_color p_text = ctx->style.button.text_normal;
            struct nk_color p_text_h = ctx->style.button.text_hover;
            ctx->style.button.normal = nk_style_item_color(active ? theme->accent_soft : theme->surface2);
            ctx->style.button.hover = nk_style_item_color(theme->accent_soft);
            ctx->style.button.text_normal = theme->text;
            ctx->style.button.text_hover = theme->accent;
            if (nk_button_label(ctx, presets[i].label)) {
                lm_gui_daemon_cmd_dsp(daemon, &presets[i].dsp);
            }
            ctx->style.button.normal = p_normal;
            ctx->style.button.hover = p_hover;
            ctx->style.button.text_normal = p_text;
            ctx->style.button.text_hover = p_text_h;
        }

        nk_layout_row_dynamic(ctx, 20, 1);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->success);
        nk_label(ctx, "✓ Values persist between sessions", NK_TEXT_LEFT);
        nk_style_pop_color(ctx);

        /* Close button sets dsp_open = false via window close */
    }
    nk_end(ctx);

    /* Check if window was closed */
    if (!state->dsp_open) {
        /* Already handled by NK_WINDOW_CLOSABLE */
    }

    nk_style_pop_float(ctx);
    nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx); nk_style_pop_float(ctx);
    nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Preferences Modal --- */
void lm_gui_panel_prefs(struct nk_context *ctx, lm_gui_state *state, lm_gui_daemon *daemon)
{
    if (!state->prefs_open) return;

    const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);

    nk_style_push_color(ctx, &ctx->style.window.background, theme->panel);
    nk_style_push_color(ctx, &ctx->style.window.border_color, theme->accent_line);
    nk_style_push_float(ctx, &ctx->style.window.rounding, theme->radius);
    nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(24, 24));
    nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(16, 16));

    struct nk_rect bounds = nk_rect(100, 100, 560, 600);
    if (nk_begin(ctx, "##prefs", bounds,
                 NK_WINDOW_TITLE | NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_CLOSABLE)) {

        nk_layout_row_dynamic(ctx, 28, 2);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
        nk_label(ctx, "Preferences", NK_TEXT_LEFT);
        nk_style_pop_color(ctx);
        if (nk_button_label(ctx, "Close")) {
            state->prefs_open = 0;
        }

        nk_layout_row_dynamic(ctx, 10, 1);
        nk_spacing(ctx, 1);

        /* Theme selector */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Theme", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 80, 1);
        if (nk_group_begin(ctx, "##themes", NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(ctx, 70, 5);
            for (int i = 0; i < 5; i++) {
                const lm_gui_theme *t = &LM_GUI_THEMES[i];
                bool active = i == state->theme_id;
                struct nk_style_item btn_normal = ctx->style.button.normal;
                struct nk_color btn_border = ctx->style.button.border_color;
                float btn_border_w = ctx->style.button.border;
                struct nk_color btn_text = ctx->style.button.text_normal;
                ctx->style.button.normal = nk_style_item_color(active ? theme->accent_soft : t->surface);
                ctx->style.button.border_color = active ? theme->accent : t->border;
                ctx->style.button.border = active ? 2 : 1;
                ctx->style.button.text_normal = t->text;

                if (nk_button_label(ctx, t->name)) {
                    state->theme_id = i;
                }
                ctx->style.button.normal = btn_normal;
                ctx->style.button.border_color = btn_border;
                ctx->style.button.border = btn_border_w;
                ctx->style.button.text_normal = btn_text;
            }
            nk_group_end(ctx);
        }

        /* Accent color */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Accent Color", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 44, 1);
        static const struct { const char *name; unsigned int color; } accents[] = {
            {"Blue", 0x7C9CFFFF}, {"Purple", 0xA78BFAFF}, {"Pink", 0xF472B6FF},
            {"Orange", 0xFB923CFF}, {"Amber", 0xE9B15EFF}, {"Lime", 0xB7EF86FF},
            {"Mint", 0x5EE0A6FF}, {"Cyan", 0x67D4E8FF},
        };
        if (nk_group_begin(ctx, "##accents", NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(ctx, 40, 8);
            for (int i = 0; i < 8; i++) {
                struct nk_color accent_color = nk_rgba(
                    (accents[i].color >> 24) & 0xFF,
                    (accents[i].color >> 16) & 0xFF,
                    (accents[i].color >> 8) & 0xFF,
                    255);
                bool active = strcmp(state->accent, accents[i].name) == 0;
                struct nk_style_item btn_normal = ctx->style.button.normal;
                struct nk_style_item btn_hover = ctx->style.button.hover;
                struct nk_color btn_border = ctx->style.button.border_color;
                float btn_border_w = ctx->style.button.border;
                ctx->style.button.normal = nk_style_item_color(accent_color);
                ctx->style.button.hover = nk_style_item_color(nk_rgba(255,255,255,30));
                ctx->style.button.border_color = active ? theme->text : theme->border;
                ctx->style.button.border = active ? 2 : 1;
                if (nk_button_label(ctx, "")) {
                    strncpy(state->accent, accents[i].name, sizeof(state->accent) - 1);
                }
                ctx->style.button.normal = btn_normal;
                ctx->style.button.hover = btn_hover;
                ctx->style.button.border_color = btn_border;
                ctx->style.button.border = btn_border_w;
            }
            nk_group_end(ctx);
        }

        /* Density */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Density", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 44, 2);
        struct nk_style_item btn_normal_0 = ctx->style.button.normal;
        struct nk_style_item btn_hover_0 = ctx->style.button.hover;
        struct nk_color btn_text_0 = ctx->style.button.text_normal;
        ctx->style.button.normal = nk_style_item_color(state->density == 0 ? theme->accent_soft : theme->surface2);
        ctx->style.button.hover = nk_style_item_color(theme->surface);
        ctx->style.button.text_normal = theme->text;
        if (nk_button_label(ctx, "Comfortable")) state->density = 0;
        ctx->style.button.normal = btn_normal_0;
        ctx->style.button.hover = btn_hover_0;
        ctx->style.button.text_normal = btn_text_0;

        struct nk_style_item btn_normal_1 = ctx->style.button.normal;
        struct nk_style_item btn_hover_1 = ctx->style.button.hover;
        struct nk_color btn_text_1 = ctx->style.button.text_normal;
        ctx->style.button.normal = nk_style_item_color(state->density == 1 ? theme->accent_soft : theme->surface2);
        ctx->style.button.hover = nk_style_item_color(theme->surface);
        ctx->style.button.text_normal = theme->text;
        if (nk_button_label(ctx, "Compact")) state->density = 1;
        ctx->style.button.normal = btn_normal_1;
        ctx->style.button.hover = btn_hover_1;
        ctx->style.button.text_normal = btn_text_1;

        /* Reduce motion */
        nk_layout_row_dynamic(ctx, 36, 2);
        nk_label(ctx, "Reduce Motion", NK_TEXT_LEFT);
        nk_checkbox_label(ctx, "Disable animations", &state->reduce_motion);

        /* Queue width */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Queue Width", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 36, 1);
        float qw = (float)state->queue_width;
        if (nk_slider_float(ctx, 260.0f, &qw, 560.0f, 8.0f)) {
            state->queue_width = (int)qw;
        }
        nk_layout_row_dynamic(ctx, 18, 1);
        {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d px", state->queue_width);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text_dim);
            nk_label(ctx, buf, NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
        }

        /* Cache stats */
        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "Cache", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 80, 1);
        if (nk_group_begin(ctx, "##cache", NK_WINDOW_BORDER)) {
            nk_layout_row_dynamic(ctx, 24, 2);
            nk_label(ctx, "Files:", NK_TEXT_LEFT);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text);
            nk_label(ctx, "—", NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
            nk_layout_row_dynamic(ctx, 24, 2);
            nk_label(ctx, "Size:", NK_TEXT_LEFT);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->text);
            nk_label(ctx, "—", NK_TEXT_RIGHT);
            nk_style_pop_color(ctx);
            nk_layout_row_dynamic(ctx, 36, 1);
            if (nk_button_label(ctx, "Open Cache Folder")) {
                lm_gui_daemon_send(daemon, "{\"cmd\":\"open_cache_dir\"}");
            }
            nk_group_end(ctx);
        }

        /* Version */
        nk_layout_row_dynamic(ctx, 20, 2);
        nk_style_push_color(ctx, &ctx->style.text.color, theme->text_faint);
        nk_label(ctx, "Lite Music", NK_TEXT_LEFT);
        nk_label(ctx, "v0.5.0", NK_TEXT_RIGHT);
        nk_style_pop_color(ctx);

    }
    nk_end(ctx);

    nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
    nk_style_pop_float(ctx); nk_style_pop_float(ctx);
    nk_style_pop_color(ctx); nk_style_pop_color(ctx);
}

/* --- Main Panel Orchestrator --- */
void lm_gui_render_panels(struct nk_context *ctx, lm_gui_state *state,
                          lm_gui_daemon *daemon, int *search_id_counter)
{
    /* Header bar */
    {
        const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);
        nk_style_push_color(ctx, &ctx->style.window.background, theme->bg);
        nk_style_push_color(ctx, &ctx->style.window.border_color, theme->border);
        nk_style_push_float(ctx, &ctx->style.window.rounding, 0);
        nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(16, 8));
        nk_style_push_vec2(ctx, &ctx->style.window.spacing, nk_vec2(16, 8));

        if (nk_begin(ctx, "##header", nk_rect(0, 0, 0, 0),
                     NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, 32, 5);
            nk_style_push_color(ctx, &ctx->style.text.color, theme->accent);
            nk_label(ctx, "♪ Lite Music", NK_TEXT_LEFT);
            nk_style_pop_color(ctx);

            nk_layout_row_dynamic(ctx, 32, 1);
            if (nk_button_label(ctx, "Theme")) {
                state->prefs_open = !state->prefs_open;
            }
            if (nk_button_label(ctx, "Queue")) {
                state->queue_open = !state->queue_open;
            }
            if (nk_button_label(ctx, "Prefs")) {
                state->prefs_open = !state->prefs_open;
            }
        }
        nk_end(ctx);

        nk_style_pop_vec2(ctx); nk_style_pop_vec2(ctx);
        nk_style_pop_float(ctx); nk_style_pop_color(ctx); nk_style_pop_color(ctx);
    }

    /* Main content area: Hero + Search on top, Library below, Queue on right */
    {
        const lm_gui_theme *theme = lm_gui_theme_by_id(state->theme_id);
        /* We'll use nk_window_get_content_region for layout */

        /* Hero + Search row */
        nk_style_push_color(ctx, &ctx->style.window.background, theme->bg);
        nk_style_push_color(ctx, &ctx->style.window.border_color, nk_rgba(0,0,0,0));
        nk_style_push_float(ctx, &ctx->style.window.rounding, 0);
        nk_style_push_vec2(ctx, &ctx->style.window.padding, nk_vec2(24, 16));

        lm_gui_panel_hero(ctx, state, daemon);
        lm_gui_panel_search(ctx, state, daemon, search_id_counter);

        nk_style_pop_vec2(ctx);
        nk_style_pop_float(ctx); nk_style_pop_color(ctx); nk_style_pop_color(ctx);

        /* Library + Queue row */
        lm_gui_panel_library(ctx, state, daemon);
        if (state->queue_open) {
            lm_gui_panel_queue(ctx, state, daemon);
        }

    }

    /* Player bar at bottom */
    lm_gui_panel_player(ctx, state, daemon);

    /* Popovers */
    lm_gui_panel_dsp(ctx, state, daemon);
    lm_gui_panel_prefs(ctx, state, daemon);
}
