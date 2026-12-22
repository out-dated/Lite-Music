#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include "litemusic/win_compat.h"
#endif

static const char *MOOD_LABELS[] = {"All", "Chill", "Focus", "Workout", "Party",
                                    "Late night"};
static const char *MOOD_QUERIES[] = {"chill relaxing songs",
                                     "focus instrumental music",
                                     "workout high energy songs",
                                     "party dance hits",
                                     "late night slow songs"};

static void open_search(App *a, const char *query)
{
    lm_copy(a->search.text, sizeof(a->search.text), query);
    a->search.len = (int)strlen(a->search.text);
    a->search.caret = a->search.len;
    a->search.scroll = 0.0f;
    a->last_query[0] = '\0';
    a->search_pending = true;
    a->search_at = a->time + 0.05;
    app_nav(a, PAGE_SEARCH);
}

static void mood_chips(App *a, LRect area)
{
    Ui *ui = &a->ui;
    float x = area.x;
    int i;

    for (i = 0; i < 6; i++) {
        float w = ui_measure(&a->ctx, 12.0f, MOOD_LABELS[i]) + 32.0f;
        LRect r = rect(x, area.y, w, 32.0f);
        bool hot = ui_hot(ui, r);
        float h = ui_anim(ui, 2070 + i, hot, 18.0f);
        bool active = i == 0;

        if (x + w > area.x + area.w) {
            break;
        }
        if (active) {
            gfx_rect(a->g, r, 16.0f,
                     col_hex(0xF2F2F5, 0.94f + h * 0.04f));
            font_text_weight(a->g, a->font, r, 12.0f, col_hex(0x14161B, 1.0f),
                             1, MOOD_LABELS[i], 0.18f);
        } else {
            gfx_rect(a->g, r, 16.0f,
                     col_mix(col_hex(0xFFFFFF, 0.055f), TH.accent_soft,
                             0.35f + h * 0.45f));
            gfx_border(a->g, r, 16.0f, 1.0f,
                       col_mix(col_alpha(TH.stroke_hi, 0.75f),
                               col_alpha(TH.accent_border, 0.9f), h));
            font_text(a->g, a->font, r, 12.0f,
                      col_mix(TH.text_dim, TH.text, h), 1, MOOD_LABELS[i]);
        }
        if (ui_pressed(ui, 2070 + i, r, true)) {
            if (i == 0) {
                /* All: stay on Home with the full feed. */
                a->scroll[PAGE_HOME].target = 0.0f;
            } else {
                open_search(a, MOOD_QUERIES[i - 1]);
            }
        }
        x += w + 8.0f;
    }
}

static void hero(App *a, LRect r)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    bool has = m->has_current;
    float cover = 112.0f;
    LRect art = rect(r.x + 20.0f, r.y + (r.h - cover) * 0.5f, cover, cover);
    float tx = art.x + cover + 24.0f;
    float controls_w = 270.0f;
    float tw = r.w - (tx - r.x) - controls_w - 24.0f;
    bool playing = m->status == LM_ST_PLAYING;
    float ccy = r.y + r.h * 0.5f;

    gfx_shadow(a->g, r, 20.0f, 22.0f, 8.0f,
               col_alpha(TH.shadow, TH.shadow.a * 0.55f));
    gfx_rect(a->g, r, 20.0f, theme_fill(TH.panel, 0.62f));
    gfx_border(a->g, r, 20.0f, 1.0f, TH.stroke);

    if (!has) {
        draw_cover(a, rect(r.x + 34.0f, r.y + 34.0f, 84.0f, 84.0f), NULL,
                   12.0f);
        font_text_weight(a->g, a->font,
                         rect(tx, r.y + 34.0f, tw, 34.0f), 24.0f, TH.text, 0,
                         "Your music, ready when you are.", 0.3f);
        font_text(a->g, a->font,
                  rect(tx, r.y + 72.0f, tw, 22.0f), 12.5f, TH.text_mute, 0,
                  "Search a song or an artist to start listening.");
        if (ui_button(&a->ctx, 2001, rect(tx, r.y + 102.0f, 140.0f, 34.0f),
                      "Search music", ICO_SEARCH, BTN_PRIMARY, true)) {
            app_nav(a, PAGE_SEARCH);
        }
        return;
    }

    draw_cover(a, art, &m->current, 16.0f);
    if (ui_pressed(ui, 2002, art, true)) {
        a->now_open = true;
        a->now_anim = 0.0f;
    }

    font_text_weight(a->g, a->font, rect(tx, r.y + 16.0f, tw - 36.0f, 15.0f),
                     9.5f, TH.accent, 0, 
                     playing ? "PLAYING NOW"
                             : (m->status == LM_ST_LOADING
                                    ? "RESUMING..."
                                    : "PICK UP WHERE YOU LEFT OFF"),
                     0.14f);
    font_text_weight(a->g, a->font, rect(tx, r.y + 32.0f, tw - 36.0f, 28.0f),
                     21.0f, TH.text, 0, m->current.title, 0.3f);
    font_text(a->g, a->font, rect(tx, r.y + 60.0f, tw - 36.0f, 18.0f), 12.5f,
              TH.text_mute, 0, m->current.artists);

    {
        LRect heart = rect(tx + tw - 34.0f, r.y + 14.0f, 32.0f, 32.0f);
        bool fav = model_is_favorite(m, m->current.video_id);
        if (ui_icon_button_rect(&a->ctx, 2004, heart,
                                fav ? ICO_HEART_FILL : ICO_HEART, 17.0f,
                                fav ? TH.accent : TH.text_mute, TH.text,
                                fav)) {
            model_favorite(m, &m->current);
        }
    }

    /* Progress bar can seek, with current and total time beside it. */
    {
        int64_t dur = m->duration_ms > 0 ? m->duration_ms : 1;
        int64_t pos = model_position(m);
        float p = clampf((float)pos / (float)dur, 0.0f, 1.0f);
        float barw = minf(tw * 0.78f, 300.0f);
        LRect line = rect(tx, r.y + 92.0f, barw, 4.0f);
        LRect hit = rect(line.x - 6.0f, line.y - 10.0f, line.w + 12.0f, 24.0f);
        bool hot = ui_hot(ui, hit);
        float hh = ui_anim(ui, 2008, hot || a->seek_drag, 18.0f);
        char t1[16], t2[16];

        if (a->seek_drag) {
            p = a->seek_t;
            pos = (int64_t)(a->seek_t * (float)dur);
        }
        gfx_rect(a->g, line, 2.0f, col_alpha(TH.stroke_hi, 0.85f));
        if (p > 0.001f) {
            gfx_rect(a->g, rect(line.x, line.y, line.w * p, line.h), 2.0f,
                     col_mix(TH.accent, TH.text, 0.12f));
        }
        {
            float kr = 5.0f + hh * 1.5f;
            gfx_rect(a->g,
                     rect(line.x + line.w * p - kr,
                          line.y + line.h * 0.5f - kr, kr * 2.0f, kr * 2.0f),
                     kr, col_hex(0xFFFFFF, 0.96f));
        }
        if (hot && ui->pressed_now && ui->down) {
            a->seek_drag = true;
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
            p = a->seek_t;
            pos = (int64_t)(a->seek_t * (float)dur);
        }
        if (a->seek_drag) {
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
            p = a->seek_t;
            pos = (int64_t)(a->seek_t * (float)dur);
        }
        if (ui->released && a->seek_drag) {
            float t = clampf(a->seek_t, 0.0f, 1.0f);
            a->seek_drag = false;
            p = t;
            pos = (int64_t)(t * (float)dur);
            model_seek(m, &a->ipc, pos);
        }
        lm_time(pos, t1, sizeof(t1));
        lm_time(m->duration_ms, t2, sizeof(t2));
        font_text(a->g, a->font, rect(tx, r.y + 108.0f, barw, 16.0f), 10.0f,
                  TH.text_faint, 0, t1);
        font_text(a->g, a->font, rect(tx + barw - 48.0f, r.y + 108.0f, 48.0f,
                                      16.0f),
                  10.0f, TH.text_faint, 2, t2);
    }

    /* Controls on the right: shuffle, previous, play, next, repeat. */
    {
        float bx = r.x + r.w - controls_w - 16.0f + 135.0f;
        if (ui_icon_button_rect(&a->ctx, 2006,
                                rect(bx - 116.0f, ccy - 20.0f, 40.0f, 40.0f),
                                ICO_SHUFFLE, 17.0f,
                                a->shuffle_on ? TH.accent : TH.text_mute,
                                TH.text, a->shuffle_on)) {
            app_toggle_shuffle(a);
        }
        if (ui_icon_button_rect(&a->ctx, 2010,
                                rect(bx - 68.0f, ccy - 22.0f, 42.0f, 42.0f),
                                ICO_PREV, 19.0f, TH.text_dim, TH.text, false)) {
            app_prev(a);
        }
        {
            LRect pb = rect(bx - 27.0f, ccy - 27.0f, 54.0f, 54.0f);
            bool hot = ui_hot(ui, pb);
            float h = ui_anim(ui, 2003, hot, 18.0f);
            Col fill = col_mix(TH.text, TH.accent, 0.08f + h * 0.24f);
            if (hot) {
                gfx_shadow(a->g, pb, 27.0f, 14.0f, 3.0f,
                           col_alpha(TH.shadow, TH.shadow.a * 0.6f));
            }
            gfx_rect(a->g, pb, 27.0f, fill);
            icon_draw(a->g, &a->icons, playing ? ICO_PAUSE : ICO_PLAY,
                      rect(pb.x + 14.5f, pb.y + 14.5f, 25.0f, 25.0f), TH.ink);
            if (ui_pressed(ui, 2005, pb, true)) {
                model_toggle(m, &a->ipc);
            }
        }
        if (ui_icon_button_rect(&a->ctx, 2011,
                                rect(bx + 28.0f, ccy - 22.0f, 42.0f, 42.0f),
                                ICO_NEXT, 19.0f, TH.text_dim, TH.text, false)) {
            app_next(a);
        }
        {
            LRect rep = rect(bx + 80.0f, ccy - 20.0f, 40.0f, 40.0f);
            bool rep_on = a->repeat_mode > 0;
            if (ui_icon_button_rect(&a->ctx, 2007, rep, ICO_REPEAT, 17.0f,
                                    rep_on ? TH.accent : TH.text_mute,
                                    TH.text, rep_on)) {
                app_cycle_repeat(a);
            }
            if (a->repeat_mode == 2) {
                LRect dot = rect(rep.x + 25.0f, rep.y + 2.0f, 13.0f, 13.0f);
                gfx_rect(a->g, dot, 6.5f, TH.accent);
                font_text_weight(a->g, a->font, dot, 8.5f, TH.ink, 1, "1",
                                 0.2f);
            }
        }
        ui_equalizer(&a->ctx,
                     rect(r.x + r.w - 44.0f, r.y + r.h - 34.0f, 24.0f, 16.0f),
                     playing, a->time,
                     col_alpha(TH.accent, playing ? 0.85f : 0.35f));
    }
}

static bool section_head(App *a, int id, LRect r, const char *title,
                         const char *action, bool icon_arrow)
{
    bool clicked = false;
    float aw = action != NULL ? ui_measure(&a->ctx, 11.5f, action) + 40.0f
                              : 0.0f;
    LRect ar = rect(r.x + r.w - aw, r.y, aw, r.h);

    font_text_weight(a->g, a->font, r, 18.0f, TH.text, 0, title, 0.26f);
    if (action != NULL) {
        bool hot = ui_hot(&a->ui, ar);
        float h = ui_anim(&a->ui, id + 1, hot, 16.0f);
        gfx_rect(a->g, ar, ar.h * 0.5f,
                 col_hex(0xFFFFFF, 0.045f + 0.045f * h));
        gfx_border(a->g, ar, ar.h * 0.5f, 1.0f,
                   col_mix(col_alpha(TH.stroke_hi, 0.65f),
                           col_alpha(TH.accent_border, 0.8f), h));
        font_text(a->g, a->font,
                  rect(ar.x + 6.0f, ar.y, ar.w - (icon_arrow ? 24.0f : 12.0f),
                       ar.h),
                  11.5f, col_mix(TH.text_dim, TH.text, h), 1, action);
        if (icon_arrow) {
            icon_draw(a->g, &a->icons, ICO_CHEVRON_RIGHT,
                      rect(ar.x + ar.w - 22.0f, ar.y + (ar.h - 12.0f) * 0.5f,
                           12.0f, 12.0f),
                      col_mix(TH.text_faint, TH.text, h));
        }
        clicked = ui_pressed(&a->ui, id, ar, true);
    }
    return clicked;
}

/* Up to four favorites as wide shortcut tiles. */
static float quick_picks(App *a, LRect area, float top)
{
    Model *m = &a->model;
    int n = m->favorite_count < 4 ? m->favorite_count : 4;
    int cols;
    int rows;
    int i;
    float gap = 10.0f;
    float tile_h = 52.0f;
    float tile_w;

    if (n <= 0) {
        return 0.0f;
    }
    cols = area.w >= 620.0f ? 2 : 1;
    rows = (n + cols - 1) / cols;
    if (rows > 2) {
        rows = 2;
    }
    if (n > cols * rows) {
        n = cols * rows;
    }
    tile_w = (area.w - gap * (float)(cols - 1)) / (float)cols;

    for (i = 0; i < n; i++) {
        int row = i / cols;
        int col = i % cols;
        float tw = tile_w;
        LRect tile;
        Track copy = m->favorites[i];
        bool hot;
        float h;

        if (cols == 2 && i == n - 1 && (n % 2) == 1) {
            tw = area.w;
        }
        tile = rect(area.x + (float)col * (tile_w + gap),
                    top + (float)row * (tile_h + gap), tw, tile_h);
        hot = ui_hot(&a->ui, tile);
        h = ui_anim(&a->ui, 2050 + i, hot, 16.0f);

        gfx_rect(a->g, tile, 13.0f,
                 col_mix(theme_fill(TH.panel, 0.60f),
                         theme_fill(TH.panel_hi, 0.8f),
                         0.25f + h * 0.5f));
        gfx_border(a->g, tile, 13.0f, 1.0f,
                   col_mix(TH.stroke, col_alpha(TH.accent_border, 0.7f), h));
        draw_cover(a, rect(tile.x + 7.0f, tile.y + 7.0f, 38.0f, 38.0f),
                   &copy, 9.0f);
        font_text_weight(a->g, a->font,
                         rect(tile.x + 56.0f, tile.y + 8.0f, tile.w - 102.0f,
                              18.0f),
                         12.5f, hot ? TH.text : col_alpha(TH.text, 0.94f), 0,
                         copy.title, 0.12f);
        font_text(a->g, a->font,
                  rect(tile.x + 56.0f, tile.y + 26.0f, tile.w - 102.0f, 16.0f),
                  10.5f, TH.text_mute, 0, copy.artists);
        {
            LRect pill = rect(tile.x + tile.w - 40.0f, tile.y + 13.0f, 28.0f,
                              28.0f);
            float ph = ui_anim(&a->ui, 2060 + i, hot, 18.0f);
            gfx_rect(a->g, pill, 14.0f,
                     col_mix(theme_fill(TH.panel_hi, 0.9f),
                             col_mix(TH.text, TH.accent, 0.12f), ph));
            icon_draw(a->g, &a->icons, ICO_PLAY,
                      rect(pill.x + 9.0f, pill.y + 9.0f, 10.0f, 10.0f),
                      col_mix(TH.text, TH.ink, ph));
        }
        if (ui_pressed(&a->ui, 2050 + i, tile, true)) {
            app_play_track(a, &copy);
        }
    }
    return (float)rows * tile_h + (float)(rows - 1) * gap;
}

/* Grid of song cards. Only the rows that touch the viewport draw, so the
 * frame stays cheap while the feed holds hundreds of songs. */
static void cards_grid(App *a, LRect area, const Track *list, int start,
                       int count, float top, float clip_top, float clip_bottom,
                       float *out_h)
{
    float gap = 16.0f;
    int cols;
    float cardw;
    float cardh;
    float row_step;
    int rows;
    int first_row;
    int last_row;
    int row;

    if (count <= 0) {
        *out_h = 0.0f;
        return;
    }
    cols = (int)((area.w + gap) / (174.0f + gap));
    if (cols < 2) {
        cols = 2;
    }
    if (cols > 5) {
        cols = 5;
    }
    cardw = (area.w - gap * (float)(cols - 1)) / (float)cols;
    cardh = cardw + 48.0f;
    row_step = cardh + gap;
    rows = (count + cols - 1) / cols;
    *out_h = (float)rows * cardh + (float)(rows - 1) * gap;

    first_row = (int)floorf((clip_top - 100.0f - top) / row_step);
    if (first_row < 0) {
        first_row = 0;
    }
    last_row = (int)ceilf((clip_bottom + 100.0f - top) / row_step);
    if (last_row >= rows) {
        last_row = rows - 1;
    }

    for (row = first_row; row <= last_row; row++) {
        int col;
        float y = top + (float)row * row_step;
        for (col = 0; col < cols; col++) {
            int i = row * cols + col;
            const Track *t;
            LRect card;
            LRect art;
            bool hot;
            float h;
            bool current;
            bool plus_hot = false;
            int idx;

            if (i >= count) {
                break;
            }
            idx = start + i;
            t = &list[idx];
            card = rect(area.x + (float)col * (cardw + gap), y, cardw, cardh);
            art = rect(card.x, card.y, card.w, card.w);
            hot = ui_hot(&a->ui, card);
            h = ui_anim(&a->ui, 2100 + (idx % 240), hot, 16.0f);
            current = a->model.has_current &&
                      strcmp(a->model.current.video_id, t->video_id) == 0;

            if (h > 0.01f) {
                gfx_rect(a->g, rect(card.x - 8.0f, card.y - 6.0f,
                                    card.w + 16.0f, card.h + 4.0f),
                         16.0f, col_hex(0xFFFFFF, 0.035f * h));
            }
            if (hot) {
                card.y -= 2.0f * h;
                art.y -= 2.0f * h;
                gfx_shadow(a->g, art, 14.0f, 14.0f, 5.0f,
                           col_rgba(0.0f, 0.0f, 0.0f, 0.34f * h));
            }
            draw_cover(a, art, t, 14.0f);

            /* Subtle add-to-playlist button appears on hover. */
            if (h > 0.05f) {
                LRect plus = rect(art.x + art.w - 66.0f, art.y + 10.0f,
                                  28.0f, 28.0f);
                plus_hot = ui_hot(&a->ui, plus);
                gfx_rect(a->g, plus, 14.0f,
                         col_alpha(col_hex(0x0C0E12, 1.0f), 0.72f * h));
                gfx_border(a->g, plus, 14.0f, 1.0f,
                           col_alpha(TH.stroke_hi, 0.8f * h));
                icon_draw(a->g, &a->icons, ICO_PLUS,
                          rect(plus.x + 7.0f, plus.y + 7.0f, 14.0f, 14.0f),
                          col_alpha(TH.text, 0.95f * h));
                if (ui_pressed(&a->ui, 2500 + (idx % 200), plus, true)) {
                    Track copy = *t;
                    app_add_to_playlist_prompt(a, &copy);
                }
            }

            /* Play button on the artwork: always visible, lifts on hover. */
            {
                LRect pill = rect(art.x + art.w - 42.0f, art.y + art.h - 42.0f,
                                  32.0f, 32.0f);
                Col fill = current
                               ? col_mix(TH.accent, TH.accent_dim, 0.25f)
                               : col_mix(col_alpha(col_hex(0x0B0D11, 1.0f),
                                                   0.78f),
                                         col_mix(TH.text, TH.accent, 0.08f),
                                         h);
                Col ink = current ? TH.ink
                                  : col_mix(col_hex(0xFFFFFF, 0.96f), TH.ink, h);
                gfx_rect(a->g, pill, 16.0f, fill);
                if (h > 0.01f || current) {
                    gfx_border(a->g, pill, 16.0f, 1.0f,
                               col_alpha(TH.stroke_hi, 0.6f));
                }
                icon_draw(a->g, &a->icons,
                          current && a->model.status == LM_ST_PLAYING
                              ? ICO_PAUSE
                              : ICO_PLAY,
                          rect(pill.x + 9.0f, pill.y + 9.0f, 14.0f, 14.0f),
                          ink);
            }
            font_text_weight(a->g, a->font,
                             rect(card.x, card.y + card.w + 8.0f, card.w, 18.0f),
                             12.5f, current ? TH.accent : TH.text, 0,
                             t->title, current ? 0.16f : 0.12f);
            font_text(a->g, a->font,
                      rect(card.x, card.y + card.w + 26.0f, card.w, 15.0f),
                      10.5f, TH.text_mute, 0, t->artists);
            if (!plus_hot &&
                ui_pressed(&a->ui, 2120 + (idx % 300),
                           rect(card.x, card.y, card.w, cardh), true)) {
                Track copy = *t;
                app_play_track(a, &copy);
            }
        }
    }
}

static void feed_end(App *a, LRect c, float top)
{
    const char *msg = "You're all caught up for now";
    float cx = c.x + c.w * 0.5f;
    float mw = ui_measure(&a->ctx, 11.5f, msg);
    float group = 14.0f + 7.0f + mw;
    float start = cx - group * 0.5f;

    gfx_rect(a->g, rect(start - 46.0f, top + 12.0f, 34.0f, 1.0f), 0.5f,
             col_alpha(TH.stroke_hi, 0.7f));
    gfx_rect(a->g, rect(start + group + 12.0f, top + 12.0f, 34.0f, 1.0f),
             0.5f, col_alpha(TH.stroke_hi, 0.7f));
    icon_draw(a->g, &a->icons, ICO_CHECK,
              rect(start, top + 6.0f, 14.0f, 14.0f),
              col_alpha(TH.accent, 0.75f));
    font_text(a->g, a->font, rect(start + 21.0f, top, mw + 2.0f, 24.0f),
              11.5f, TH.text_faint, 0, msg);
}

static void warm_covers(App *a, LRect view, const Track *list, int start,
                        int count, float top, float scroll_y, float gap,
                        float row_step, int cols)
{
    int first_row;
    int last_row;
    int ri;
    int ci;

    if (count <= 0) {
        return;
    }
    first_row = (int)floorf((view.y - 120.0f - (top - scroll_y)) / row_step) - 1;
    if (first_row < 0) {
        first_row = 0;
    }
    last_row = (int)ceilf((view.y + view.h + 120.0f - (top - scroll_y)) /
                          row_step) + 1;
    for (ri = first_row; ri <= last_row; ri++) {
        for (ci = 0; ci < cols; ci++) {
            int idx = start + ri * cols + ci;
            if (idx >= start + count) {
                break;
            }
            (void)thumb_for(&a->thumbs, &list[idx]);
        }
    }
    (void)gap;
}

static void card_section(App *a, LRect c, LRect view, Scroll *s, float *out_y,
                         const char *title, const char *action, int head_id,
                         const Track *list, int start, int count,
                         bool see_all_search)
{
    float gap = 16.0f;
    int cols;
    float cardw;
    float row_step;
    float cards_h = 0.0f;
    float y = *out_y;
    float top = y - s->y;

    if (section_head(a, head_id, rect(c.x, top, c.w, 26.0f), title, action,
                     true)) {
        if (see_all_search) {
            app_nav(a, PAGE_SEARCH);
        } else {
            a->library_tab = 2;
            app_nav(a, PAGE_LIBRARY);
        }
    }
    y += 38.0f;
    top = y - s->y;

    if (count <= 0) {
        *out_y = y;
        return;
    }
    cols = (int)((c.w + gap) / (174.0f + gap));
    if (cols < 2) {
        cols = 2;
    }
    if (cols > 5) {
        cols = 5;
    }
    cardw = (c.w - gap * (float)(cols - 1)) / (float)cols;
    row_step = cardw + 48.0f + gap;
    warm_covers(a, view, list, start, count, y, s->y, gap, row_step, cols);
    cards_grid(a, c, list, start, count, top, view.y, view.y + view.h,
               &cards_h);
    y += cards_h + 30.0f;
    *out_y = y;
}

void view_home(App *a)
{
    LRect c = a->content;
    Scroll *s = &a->scroll[PAGE_HOME];
    time_t now = time(NULL);
    struct tm lt;
    const char *greet = "Good evening";
    float y;
    float content_h;
    LRect view;
    float picks_h;
    Model *m = &a->model;
    bool is_feed;
    int feed_count;

    localtime_r(&now, &lt);
    if (lt.tm_hour < 12 && lt.tm_hour >= 5) {
        greet = "Good morning";
    } else if (lt.tm_hour >= 12 && lt.tm_hour < 18) {
        greet = "Good afternoon";
    }

    font_text_weight(a->g, a->font,
                     rect(c.x, c.y + 84.0f, c.w - 80.0f, 44.0f), 34.0f,
                     TH.text, 0, greet, 0.42f);
    font_text(a->g, a->font,
              rect(c.x, c.y + 128.0f, c.w - 80.0f, 22.0f), 13.0f, TH.text_mute,
              0, "Let's get you some great music today.");
    is_feed = m->feed_count > 0 || m->feed_loading || (m->ready && !a->demo);
    mood_chips(a, rect(c.x, c.y + 162.0f, c.w, 32.0f));
    if (is_feed && a->ipc.running) {
        LRect rb = rect(c.x + c.w - 128.0f, c.y + 162.0f, 128.0f, 32.0f);
        if (ui_button(&a->ctx, 2080, rb, "Refresh feed", ICO_NONE, BTN_SOFT,
                      true)) {
            model_refresh_feed(m);
            app_toast(a, "Refreshing feed");
        }
    }

    view = rect(c.x, c.y + 212.0f, c.w, c.h - 212.0f);
    y = view.y + 2.0f;
    ui_scroll_begin(&a->ctx, 2200, view, s, 0.0f);

    hero(a, rect(c.x, y - s->y, c.w, 152.0f));
    y += 152.0f + 30.0f;

    feed_count = is_feed ? m->feed_count : m->history_count;

    if (is_feed) {
        /* The whole feed is built from songs and artists the listener
         * plays or likes. It shows every loaded song. */
        if (feed_count > 0) {
            card_section(a, c, view, s, &y, "Recommended For You",
                         "See All", 2222, m->feed, 0, feed_count, true);
        } else if (m->feed_loading) {
            font_text(a->g, a->font,
                      rect(c.x, y - s->y + 4.0f, c.w, 24.0f), 12.0f,
                      TH.text_faint, 1, "Finding songs for you...");
            y += 40.0f;
        } else {
            font_text(a->g, a->font,
                      rect(c.x, y - s->y + 4.0f, c.w, 24.0f), 12.0f,
                      TH.text_faint, 1,
                      "Play or like songs to get recommendations.");
            y += 40.0f;
        }
        if (feed_count > 0) {
            if (m->feed_loading) {
                font_text(a->g, a->font,
                          rect(c.x, y - s->y, c.w, 24.0f), 11.5f,
                          TH.text_faint, 1, "Loading more songs...");
                y += 30.0f;
            } else {
                feed_end(a, c, y - s->y);
                y += 34.0f;
            }
        }
    } else {
        if (feed_count > 0) {
            card_section(a, c, view, s, &y, "Recently Played", "See All",
                         2221, m->history, 0, feed_count, false);
        } else {
            font_text(a->g, a->font,
                      rect(c.x, y - s->y, c.w, 24.0f), 12.0f, TH.text_faint, 1,
                      "Search for a song to fill your Home page.");
            y += 40.0f;
        }
    }

    if (m->favorite_count > 0) {
        if (section_head(a, 2220, rect(c.x, y - s->y, c.w, 26.0f),
                         "Jump back in", "See All", true)) {
            a->library_tab = 1;
            app_nav(a, PAGE_LIBRARY);
        }
        y += 36.0f;
        picks_h = quick_picks(a, c, y - s->y);
        y += picks_h + 14.0f;
    }

    content_h = y - view.y;
    ui_scroll_end(&a->ctx, view, s, content_h);
}
