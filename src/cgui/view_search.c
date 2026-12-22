#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void quick_chip(App *a, int id, LRect r, const char *label)
{
    bool hot = ui_hot(&a->ui, r);
    float h = ui_anim(&a->ui, id, hot, 16.0f);
    gfx_rect(a->g, r, r.h * 0.5f,
             col_mix(col_hex(0xFFFFFF, 0.055f), TH.accent_soft,
                     0.25f + h * 0.55f));
    gfx_border(a->g, r, r.h * 0.5f, 1.0f,
               col_mix(col_alpha(TH.stroke_hi, 0.7f),
                       col_alpha(TH.accent_border, 0.85f), h));
    font_text(a->g, a->font, r, 12.0f,
              col_mix(TH.text_dim, TH.text, h), 1, label);
    if (ui_pressed(&a->ui, id, r, true)) {
        lm_copy(a->search.text, sizeof(a->search.text), label);
        a->search.len = (int)strlen(a->search.text);
        a->search.caret = a->search.len;
        a->last_query[0] = '\0';
        a->search_pending = true;
        a->search_at = a->time + 0.05;
    }
}

void view_search(App *a)
{
    LRect c = a->content;
    Model *m = &a->model;
    TextField *tf = &a->search;
    LRect view;
    Scroll *s = &a->scroll[PAGE_SEARCH];
    float y;
    int i;

    page_heading(a, "Search",
                 "The public catalogue, no account, no sign-in.");

    if (a->search_pending && a->time >= a->search_at &&
        strcmp(tf->text, a->last_query) != 0) {
        a->search_pending = false;
        if (tf->len > 0) {
            model_search(m, &a->ipc, tf->text);
            lm_copy(a->last_query, sizeof(a->last_query), tf->text);
        }
    }

    if (tf->len == 0) {
        float cx = c.x;
        static const char *chips[] = {"late night", "slow evening", "jazz",
                                      "ambient", "synthwave"};
        float chip_y = c.y + 164.0f;
        for (i = 0; i < 5; i++) {
            float w = ui_measure(&a->ctx, 12.0f, chips[i]) + 32.0f;
            if (cx + w > c.x + c.w) {
                break;
            }
            quick_chip(a, 4010 + i, rect(cx, chip_y, w, 34.0f), chips[i]);
            cx += w + 8.0f;
        }

        view = rect(c.x, c.y + 218.0f, c.w, c.h - 218.0f);
        ui_scroll_begin(&a->ctx, 4020, view, s,
                        (float)m->history_count * 56.0f + 60.0f);
        y = view.y - s->y + 4.0f;
        if (m->history_count > 0) {
            section_label(a, rect(view.x, y, view.w, 22.0f),
                          "Recently played", NULL);
            y += 30.0f;
            for (i = 0; i < m->history_count && i < 10; i++) {
                LRect row = rect(c.x, y, c.w, 56.0f);
                if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
                    Track copy = m->history[i];
                    RowResult rr =
                        track_row(a, 4100 + i * 8, row, &copy, i + 1, false,
                                  true, true);
                    if (rr.play) {
                        app_play_track(a, &copy);
                    }
                    if (rr.heart) {
                        model_favorite(m, &copy);
                    }
                    if (rr.add) {
                        app_add_to_playlist_prompt(a, &copy);
                    }
                }
                y += 56.0f;
            }
        } else {
            LRect hint = rect(c.x, view.y + 20.0f, c.w, 170.0f);
            gfx_rect(a->g, hint, 18.0f, theme_fill(TH.panel, 0.42f));
            gfx_border(a->g, hint, 18.0f, 1.0f, TH.stroke);
            icon_draw(a->g, &a->icons, ICO_SEARCH,
                      rect(hint.x + hint.w * 0.5f - 24.0f, hint.y + 34.0f,
                           48.0f, 48.0f),
                      col_alpha(TH.accent, 0.8f));
            font_text_weight(a->g, a->font,
                             rect(hint.x, hint.y + 96.0f, hint.w, 24.0f),
                             14.0f, TH.text_dim, 1,
                             "Type a song, an artist or a mood.", 0.12f);
            font_text(a->g, a->font,
                      rect(hint.x, hint.y + 122.0f, hint.w, 22.0f), 11.5f,
                      TH.text_faint, 1,
                      "Results stream in straight from the public catalogue.");
        }
        ui_scroll_end(&a->ctx, view, s,
                      (float)m->history_count * 56.0f + 100.0f);
        return;
    }

    view = rect(c.x, c.y + 162.0f, c.w, c.h - 162.0f);
    {
        char count[64];
        int shown = 0;
        if (m->searching) {
            lm_copy(count, sizeof(count), "Searching...");
        } else if (m->result_count == 0) {
            lm_copy(count, sizeof(count), "No songs found");
        } else {
            snprintf(count, sizeof(count), "%d songs", m->result_count);
        }
        font_text(a->g, a->font, rect(view.x, view.y, view.w, 22.0f), 11.5f,
                  TH.text_faint, 0, count);
        ui_scroll_begin(&a->ctx, 4030,
                        rect(view.x, view.y + 30.0f, view.w, view.h - 30.0f), s,
                        (float)m->result_count * 56.0f + 12.0f);
        y = view.y + 30.0f - s->y;
        for (i = 0; i < m->result_count; i++) {
            LRect row = rect(c.x, y, c.w, 56.0f);
            if (row.y + row.h >= view.y + 24.0f &&
                row.y <= view.y + view.h) {
                RowResult rr = track_row(
                    a, 4200 + i * 8, row, &m->results[i], i + 1,
                    m->has_current &&
                        strcmp(m->current.video_id,
                               m->results[i].video_id) == 0,
                    true, true);
                if (rr.play) {
                    app_play_track(a, &m->results[i]);
                }
                if (rr.heart) {
                    model_favorite(m, &m->results[i]);
                }
                if (rr.add) {
                    app_add_to_playlist_prompt(a, &m->results[i]);
                }
            }
            y += 56.0f;
            shown++;
        }
        if (!m->searching && m->result_count == 0) {
            LRect empty = rect(c.x, view.y + 40.0f, c.w, 140.0f);
            icon_draw(a->g, &a->icons, ICO_SEARCH_OFF,
                      rect(empty.x + 24.0f, empty.y + 46.0f, 38.0f, 38.0f),
                      TH.text_faint);
            font_text(a->g, a->font,
                      rect(empty.x + 80.0f, empty.y + 42.0f, empty.w - 110.0f,
                           24.0f),
                      13.0f, TH.text_dim, 0, "Nothing matched that search.");
            font_text(a->g, a->font,
                      rect(empty.x + 80.0f, empty.y + 66.0f, empty.w - 110.0f,
                           22.0f),
                      11.5f, TH.text_faint, 0,
                      "Try the artist name, or a shorter phrase.");
        }
        ui_scroll_end(&a->ctx,
                      rect(view.x, view.y + 30.0f, view.w, view.h - 30.0f), s,
                      (float)m->result_count * 56.0f + 12.0f);
        (void)shown;
    }
}
