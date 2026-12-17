#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void tabs(App *a, LRect r)
{
    float half = r.w * 0.5f;
    float t = ui_anim(&a->ui, 5000, a->library_tab == 1, 18.0f);
    LRect pill = rect(r.x + 3.0f + (half - 6.0f) * t, r.y + 3.0f,
                      half - 6.0f, r.h - 6.0f);

    gfx_rect(a->g, r, r.h * 0.5f, col_hex(0xFFFFFF, 0.055f));
    gfx_rect(a->g, pill, pill.h * 0.5f, col_hex(0xFFFFFF, 0.10f));
    gfx_border(a->g, pill, pill.h * 0.5f, 1.0f, col_hex(0xFFFFFF, 0.07f));
    font_text_weight(a->g, a->font,
                     rect(r.x + 4.0f, r.y, half - 4.0f, r.h), 12.5f,
                     a->library_tab == 0 ? TH.text : TH.text_mute, 1,
                     a->model.favorite_count > 0 ? "Favorites" : "Favorites",
                     a->library_tab == 0 ? 0.18f : 0.0f);
    font_text_weight(a->g, a->font,
                     rect(r.x + half, r.y, half - 4.0f, r.h), 12.5f,
                     a->library_tab == 1 ? TH.text : TH.text_mute, 1,
                     "History", a->library_tab == 1 ? 0.18f : 0.0f);
    if (ui_pressed(&a->ui, 5001, rect(r.x, r.y, half, r.h), true)) {
        a->library_tab = 0;
    }
    if (ui_pressed(&a->ui, 5002, rect(r.x + half, r.y, half, r.h), true)) {
        a->library_tab = 1;
    }
}

void view_library(App *a)
{
    LRect c = a->content;
    Model *m = &a->model;
    Scroll *s = &a->scroll[PAGE_LIBRARY];
    LRect tabs_r = rect(c.x, c.y + 98.0f, 260.0f, 38.0f);
    LRect view = rect(c.x, c.y + 158.0f, c.w, c.h - 158.0f);
    int count = a->library_tab == 0 ? m->favorite_count : m->history_count;
    const Track *list = a->library_tab == 0 ? m->favorites : m->history;
    float content_h;
    float y;
    char sub[128];
    int i;

    snprintf(sub, sizeof(sub), "%d saved  ·  %d played", m->favorite_count,
             m->history_count);
    page_heading(a, "Your library", sub);
    tabs(a, tabs_r);

    if (a->library_tab == 1 && m->history_count > 0) {
        if (ui_button(&a->ctx, 5010,
                      rect(c.x + c.w - 128.0f, tabs_r.y, 128.0f, 38.0f),
                      "Clear history", ICO_TRASH, BTN_GHOST, true)) {
            model_clear_history(m);
            app_toast(a, "History cleared");
        }
    }

    content_h = (float)count * 56.0f + 20.0f;
    ui_scroll_begin(&a->ctx, 5020, view, s, content_h);
    y = view.y - s->y + 6.0f;

    if (count == 0) {
        LRect empty = rect(view.x, view.y + 30.0f, view.w, 190.0f);
        gfx_rect(a->g, empty, 16.0f, col_hex(0xFFFFFF, 0.03f));
        icon_draw(a->g, &a->icons,
                  a->library_tab == 0 ? ICO_HEART : ICO_CLOCK,
                  rect(empty.x + empty.w * 0.5f - 25.0f, empty.y + 36.0f,
                       50.0f, 50.0f),
                  TH.text_faint);
        font_text_weight(a->g, a->font,
                         rect(empty.x, empty.y + 100.0f, empty.w, 24.0f),
                         15.0f, TH.text_dim, 1,
                         a->library_tab == 0 ? "No favorites yet"
                                             : "No listening history yet",
                         0.15f);
        font_text(a->g, a->font,
                  rect(empty.x, empty.y + 126.0f, empty.w, 22.0f), 12.0f,
                  TH.text_faint, 1,
                  a->library_tab == 0
                      ? "Tap the heart on any song and it stays here."
                      : "Songs you play will be remembered here.");
        if (ui_button(&a->ctx, 5030,
                      rect(empty.x + empty.w * 0.5f - 66.0f,
                           empty.y + 152.0f, 132.0f, 36.0f),
                      "Find songs", ICO_SEARCH, BTN_SOFT, true)) {
            app_nav(a, PAGE_SEARCH);
        }
    } else {
        for (i = 0; i < count; i++) {
            LRect row = rect(view.x, y, view.w, 56.0f);
            Track copy;
            if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
                RowResult rr;
                bool current =
                    m->has_current &&
                    strcmp(m->current.video_id, list[i].video_id) == 0;
                copy = list[i];
                rr = track_row(a, 5100 + i * 8, row, &copy, i + 1, current,
                               true, true);
                if (rr.play) {
                    app_play_track(a, &copy);
                }
                if (rr.heart) {
                    model_favorite(m, &copy);
                    app_toast(a, a->library_tab == 0
                                     ? "Removed from favorites"
                                     : "Added to favorites");
                }
            }
            y += 56.0f;
        }
    }

    ui_scroll_end(&a->ctx, view, s, content_h);
}
