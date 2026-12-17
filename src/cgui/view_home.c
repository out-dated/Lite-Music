#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static void hero(App *a, LRect r)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    bool has = m->has_current;
    float cover = 156.0f;
    LRect art = rect(r.x + 24.0f, r.y + 24.0f, cover, cover);
    float tx = art.x + cover + 28.0f;
    float tw = r.w - (tx - r.x) - 40.0f;
    bool playing = m->status == LM_ST_PLAYING;

    gfx_shadow(a->g, r, 18.0f, 20.0f, 6.0f, TH.shadow);
    gfx_rect(a->g, r, 18.0f, col_alpha(TH.panel, 0.62f));
    gfx_border(a->g, r, 18.0f, 1.0f, TH.stroke);

    if (!has) {
        LRect stack = rect(r.x + 64.0f, r.y + 42.0f, 120.0f, 120.0f);
        draw_cover(a, rect(stack.x, stack.y, 100.0f, 100.0f), NULL, 12.0f);
        draw_cover(a, rect(stack.x + 14.0f, stack.y + 14.0f, 100.0f, 100.0f),
                   NULL, 12.0f);
        font_text_weight(a->g, a->font,
                         rect(tx, r.y + 44.0f, tw, 34.0f), 24.0f, TH.text, 0,
                         "Your evening, scored.", 0.3f);
        font_text(a->g, a->font,
                  rect(tx, r.y + 82.0f, tw * 0.8f, 44.0f), 13.0f,
                  TH.text_mute, 0,
                  "Search a song or an artist. The server keeps the audio "
                  "engine warm; this window stays out of the way.");
        if (ui_button(&a->ctx, 2001, rect(tx, r.y + 136.0f, 138.0f, 40.0f),
                      "Search music", ICO_SEARCH, BTN_PRIMARY, true)) {
            app_nav(a, PAGE_SEARCH);
        }
        return;
    }

    draw_cover(a, art, &m->current, 14.0f);
    if (ui_pressed(ui, 2002, art, true)) {
        a->now_open = true;
        a->now_anim = 0.0f;
    }

    font_text(a->g, a->font, rect(tx, r.y + 36.0f, tw, 18.0f), 11.5f,
              TH.accent, 0,
              playing ? "Playing now" : "Pick up where you left off");
    font_text_weight(a->g, a->font, rect(tx, r.y + 58.0f, tw, 34.0f), 25.0f,
                     TH.text, 0, m->current.title, 0.32f);
    font_text(a->g, a->font, rect(tx, r.y + 94.0f, tw, 20.0f), 13.0f,
              TH.text_mute, 0, m->current.artists);

    {
        LRect line = rect(tx, r.y + 126.0f, minf(tw * 0.78f, 340.0f), 3.0f);
        int64_t dur = m->duration_ms > 0 ? m->duration_ms : 1;
        int64_t pos = model_position(m);
        float p = clampf((float)pos / (float)dur, 0.0f, 1.0f);
        gfx_rect(a->g, line, 1.5f, col_hex(0xFFFFFF, 0.10f));
        gfx_rect(a->g, rect(line.x, line.y, line.w * p, line.h), 1.5f,
                 TH.accent);
        if (pos > 0) {
            char t1[16], t2[16];
            lm_time(pos, t1, sizeof(t1));
            lm_time(m->duration_ms, t2, sizeof(t2));
            char both[40];
            snprintf(both, sizeof(both), "%s  /  %s", t1, t2);
            font_text(a->g, a->font,
                      rect(line.x, line.y + 8.0f, line.w, 16.0f), 10.5f,
                      TH.text_faint, 0, both);
        }
    }

    if (ui_button(&a->ctx, 2003, rect(tx, r.y + 160.0f, 118.0f, 40.0f),
                  playing ? "Pause" : "Resume",
                  playing ? ICO_PAUSE : ICO_PLAY, BTN_PRIMARY, true)) {
        model_toggle(m, &a->ipc);
    }
    if (ui_icon_button_rect(&a->ctx, 2004,
                            rect(tx + 130.0f, r.y + 162.0f, 36.0f, 36.0f),
                            model_is_favorite(m, m->current.video_id)
                                ? ICO_HEART_FILL
                                : ICO_HEART,
                            18.0f,
                            model_is_favorite(m, m->current.video_id)
                                ? TH.accent
                                : TH.text_mute,
                            TH.text,
                            model_is_favorite(m, m->current.video_id))) {
        model_favorite(m, &m->current);
    }
    if (ui_icon_button_rect(&a->ctx, 2005,
                            rect(tx + 172.0f, r.y + 162.0f, 36.0f, 36.0f),
                            ICO_QUEUE, 17.0f, TH.text_mute, TH.text,
                            a->queue_open)) {
        a->queue_open = true;
    }

    icon_draw(a->g, &a->icons, ICO_DISC,
              rect(r.x + r.w - 180.0f, r.y + 28.0f, 150.0f, 150.0f),
              col_hex(0xFFFFFF, 0.035f));
}

static bool section_head(App *a, int id, LRect r, const char *title,
                         const char *action)
{
    bool clicked = false;
    float aw = action != NULL ? ui_measure(&a->ctx, 12.0f, action) + 26.0f
                              : 0.0f;
    LRect ar = rect(r.x + r.w - aw, r.y - 4.0f, aw, r.h + 8.0f);

    font_text_weight(a->g, a->font, r, 15.0f, TH.text, 0, title, 0.18f);
    if (action != NULL) {
        bool hot = ui_hot(&a->ui, ar);
        font_text(a->g, a->font, ar, 12.0f,
                  hot ? TH.accent : TH.text_mute, 2, action);
        icon_draw(a->g, &a->icons, ICO_CHEVRON_RIGHT,
                  rect(ar.x + ar.w - 14.0f, ar.y + (ar.h - 12.0f) * 0.5f,
                       12.0f, 12.0f),
                  hot ? TH.accent : TH.text_faint);
        clicked = ui_pressed(&a->ui, id, ar, true);
    }
    return clicked;
}

static void cards_grid(App *a, LRect area, const Track *list, int count,
                       float top, float clip_top, float clip_bottom,
                       float *out_h)
{
    float gap = 16.0f;
    int cols;
    float cardw;
    float cardh;
    int rows;
    int i;

    if (count <= 0) {
        *out_h = 0.0f;
        return;
    }
    cols = (int)((area.w + gap) / (154.0f + gap));
    if (cols < 2) {
        cols = 2;
    }
    if (cols > 6) {
        cols = 6;
    }
    cardw = (area.w - gap * (float)(cols - 1)) / (float)cols;
    cardh = cardw + 58.0f;
    rows = (count + cols - 1) / cols;
    *out_h = (float)rows * cardh + (float)(rows - 1) * gap;

    for (i = 0; i < count; i++) {
        int row = i / cols;
        int col = i % cols;
        float y = top + (float)row * (cardh + gap);
        LRect card;
        LRect art;
        bool hot;
        float h;
        bool current;

        /* Rows outside the viewport keep their space but draw nothing.
         * A long feed stays cheap on slow machines. */
        if (y + cardh < clip_top - 120.0f || y > clip_bottom + 120.0f) {
            continue;
        }
        card = rect(area.x + (float)col * (cardw + gap), y, cardw, cardh);
        art = rect(card.x, card.y, card.w, card.w);
        hot = ui_hot(&a->ui, card);
        h = ui_anim(&a->ui, 2100 + col, hot, 15.0f);
        current = a->model.has_current &&
                  strcmp(a->model.current.video_id, list[i].video_id) == 0;
        if (hot) {
            card.y -= 2.0f * h;
            art.y -= 2.0f * h;
            gfx_shadow(a->g, art, 12.0f, 14.0f, 4.0f,
                       col_rgba(0.0f, 0.0f, 0.0f, 0.28f * h));
        }
        draw_cover(a, art, &list[i], 12.0f);
        if (hot || current) {
            LRect pill = rect(art.x + art.w - 38.0f, art.y + art.h - 38.0f,
                              28.0f, 28.0f);
            gfx_rect(a->g, pill, 14.0f, col_hex(0x12100E, 0.88f));
            icon_draw(a->g, &a->icons,
                      current && a->model.status == LM_ST_PLAYING ? ICO_PAUSE
                                                                 : ICO_PLAY,
                      rect(pill.x + 8.0f, pill.y + 8.0f, 12.0f, 12.0f),
                      TH.text);
        }
        font_text_weight(a->g, a->font,
                         rect(card.x, card.y + card.w + 12.0f, card.w, 18.0f),
                         12.5f, current ? TH.accent : TH.text, 0,
                         list[i].title, 0.12f);
        font_text(a->g, a->font,
                  rect(card.x, card.y + card.w + 30.0f, card.w, 16.0f), 11.0f,
                  TH.text_mute, 0, list[i].artists);
        if (ui_pressed(&a->ui, 2120 + col,
                       rect(card.x, card.y, card.w, card.w + 4.0f), true)) {
            app_play_track(a, &list[i]);
        }
    }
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

    localtime_r(&now, &lt);
    if (lt.tm_hour < 12 && lt.tm_hour >= 5) {
        greet = "Good morning";
    } else if (lt.tm_hour >= 12 && lt.tm_hour < 18) {
        greet = "Good afternoon";
    }

    page_heading(a, greet,
                 "A quiet room for the songs you keep coming back to.");

    view = rect(c.x, c.y + 96.0f, c.w, c.h - 96.0f);
    y = view.y + 4.0f;
    ui_scroll_begin(&a->ctx, 2200, view, s, 200000.0f);

    hero(a, rect(c.x, y - s->y, c.w, 216.0f));
    y += 216.0f + 36.0f;

    if (section_head(a, 2220, rect(c.x, y - s->y, c.w, 22.0f),
                     "Your favorites", "See library")) {
        a->library_tab = 0;
        app_nav(a, PAGE_LIBRARY);
    }
    y += 34.0f;

    if (a->model.favorite_count > 0) {
        int i;
        int n = a->model.favorite_count < 4 ? a->model.favorite_count : 4;
        for (i = 0; i < n; i++) {
            LRect row = rect(c.x, y - s->y, c.w, 56.0f);
            if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
                Track copy = a->model.favorites[i];
                RowResult rr =
                    track_row(a, 2300 + i * 8, row, &copy, i + 1, false, true,
                              true);
                if (rr.play) {
                    app_play_track(a, &copy);
                }
                if (rr.heart) {
                    model_favorite(&a->model, &copy);
                    app_toast(a, "Removed from favorites");
                }
            }
            y += 56.0f;
        }
    } else {
        LRect empty = rect(c.x, y - s->y, c.w, 96.0f);
        gfx_rect(a->g, empty, 14.0f, col_hex(0xFFFFFF, 0.03f));
        icon_draw(a->g, &a->icons, ICO_HEART,
                  rect(empty.x + 24.0f, empty.y + 30.0f, 32.0f, 32.0f),
                  TH.text_faint);
        font_text(a->g, a->font,
                  rect(empty.x + 72.0f, empty.y + 26.0f, empty.w - 100.0f,
                       22.0f),
                  13.0f, TH.text_dim, 0, "Tap the heart on any song.");
        font_text(a->g, a->font,
                  rect(empty.x + 72.0f, empty.y + 48.0f, empty.w - 100.0f,
                       22.0f),
                  11.5f, TH.text_faint, 0,
                  "Favorites survive restarts. No account needed.");
        y += 96.0f;
    }
    y += 32.0f;

    {
        bool is_feed = a->model.feed_count > 0 || a->model.feed_loading;
        int card_count = is_feed ? a->model.feed_count : a->model.history_count;
        float cards_h = 0.0f;
        int total_rows;
        int cols;
        float est_h;
        char label[160];

        if (is_feed) {
            if (a->model.feed_loading && card_count == 0) {
                lm_copy(label, sizeof(label), "For you  ·  finding songs...");
            } else if (a->model.feed_loading) {
                snprintf(label, sizeof(label), "For you  ·  %d songs  ·  loading more...",
                         card_count);
            } else {
                snprintf(label, sizeof(label), "For you  ·  %d songs", card_count);
            }
        } else {
            lm_copy(label, sizeof(label), "Recently played");
        }
        if (section_head(a, 2221, rect(c.x, y - s->y, c.w, 22.0f), label,
                         is_feed ? NULL : "Open library")) {
            a->library_tab = 1;
            app_nav(a, PAGE_LIBRARY);
        }
        y += 34.0f;

        cols = (int)((c.w + 16.0f) / (154.0f + 16.0f));
        if (cols < 2) {
            cols = 2;
        }
        if (cols > 6) {
            cols = 6;
        }
        total_rows = (card_count + cols - 1) / cols;
        est_h = (float)total_rows *
                    ((c.w - 16.0f * (float)(cols - 1)) / (float)cols + 58.0f + 16.0f) +
                40.0f;
        if (card_count > 0) {
            cards_grid(a, c, is_feed ? a->model.feed : a->model.history,
                       card_count, y - s->y, view.y, view.y + view.h, &cards_h);
        } else {
            LRect empty = rect(c.x, y - s->y, c.w, 120.0f);
            gfx_rect(a->g, empty, 14.0f, col_hex(0xFFFFFF, 0.035f));
            icon_draw(a->g, &a->icons, ICO_SEARCH_OFF,
                      rect(empty.x + 24.0f, empty.y + 42.0f, 36.0f, 36.0f),
                      TH.text_faint);
            font_text(a->g, a->font,
                      rect(empty.x + 76.0f, empty.y + 38.0f, empty.w - 100.0f,
                           24.0f),
                      13.0f, TH.text_dim, 0,
                      "Play something and it will show up here.");
            font_text(a->g, a->font,
                      rect(empty.x + 76.0f, empty.y + 62.0f, empty.w - 100.0f,
                           22.0f),
                      11.5f, TH.text_faint, 0,
                      "Search works without an account, from the public "
                      "catalogue.");
            cards_h = 120.0f;
        }
        y += maxf(cards_h, est_h - 40.0f) + 12.0f;

        /* Ask YouTube for another page near the bottom. The feed never ends. */
        if (a->model.feed_count < LM_FEED_MAX &&
            (a->model.feed_count < 8 ||
             s->y + view.h >= y - s->y - 520.0f)) {
            model_feed_pump(&a->model, &a->ipc);
        }
    }

    content_h = y + s->y - view.y;
    ui_scroll_end(&a->ctx, view, s, content_h);
}
