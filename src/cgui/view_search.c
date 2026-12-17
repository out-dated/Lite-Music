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
             col_hex(0xFFFFFF, 0.05f + 0.045f * h));
    gfx_border(a->g, r, r.h * 0.5f, 1.0f, col_alpha(TH.stroke_hi, 0.7f));
    font_text(a->g, a->font, r, 12.0f,
              col_mix(TH.text_dim, TH.text, h), 1, label);
    if (ui_pressed(&a->ui, id, r, true)) {
        lm_copy(a->search.text, sizeof(a->search.text), label);
        a->search.len = (int)strlen(a->search.text);
        a->search.caret = a->search.len;
        a->search_pending = true;
        a->search_at = a->time + 0.05;
    }
}

void view_search(App *a)
{
    LRect c = a->content;
    Model *m = &a->model;
    TextField *tf = &a->search;
    float field_w = minf(560.0f, c.w - 32.0f);
    LRect field = rect(c.x, c.y + 98.0f, field_w, 46.0f);
    LRect view;
    Scroll *s = &a->scroll[PAGE_SEARCH];
    bool query_changed = false;
    float y;

    page_heading(a, "Search",
                 "The public catalogue, no account, no sign-in.");
    if (a->focus_search) {
        tf->focused = true;
        a->focus_search = false;
    }
    {
        char before[sizeof(tf->text)];
        lm_copy(before, sizeof(before), tf->text);
        if (ui_textfield(&a->ctx, 4001, field, tf,
                         "Songs, artists, albums", ICO_SEARCH)) {
            if (tf->len > 0) {
                query_changed = true;
                a->search_pending = false;
                model_search(m, &a->ipc, tf->text);
                lm_copy(a->last_query, sizeof(a->last_query), tf->text);
            }
        }
        if (strcmp(before, tf->text) != 0) {
            a->search_pending = true;
            a->search_at = a->time + 0.38;
        }
        if (tf->len > 0 &&
            ui_icon_button_rect(&a->ctx, 4002,
                                rect(field.x + field.w - 40.0f,
                                     field.y + 8.0f, 30.0f, 30.0f),
                                ICO_CLOSE, 14.0f, TH.text_faint, TH.text,
                                false)) {
            tf->text[0] = '\0';
            tf->len = 0;
            tf->caret = 0;
            tf->focused = true;
            m->search_id++;
            m->result_count = 0;
            m->searching = false;
            a->last_query[0] = '\0';
            a->search_pending = false;
        }
    }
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
        float chip_y = field.y + 74.0f;
        static const char *chips[] = {"late night", "slow evening", "jazz",
                                      "ambient", "synthwave"};
        int i;
        font_text(a->g, a->font,
                  rect(c.x, chip_y - 22.0f, c.w, 18.0f), 11.5f,
                  TH.text_faint, 0, "Try a mood");
        for (i = 0; i < 5; i++) {
            float w = ui_measure(&a->ctx, 12.0f, chips[i]) + 30.0f;
            if (cx + w > c.x + c.w - 20.0f) {
                break;
            }
            quick_chip(a, 4010 + i, rect(cx, chip_y, w, 34.0f), chips[i]);
            cx += w + 8.0f;
        }

        y = chip_y + 66.0f;
        view = rect(c.x, y, c.w, c.y + c.h - y);
        ui_scroll_begin(&a->ctx, 4020, view, s,
                        (float)m->history_count * 56.0f + 40.0f);
        if (m->history_count > 0) {
            font_text(a->g, a->font,
                      rect(view.x, view.y - s->y, view.w, 20.0f), 11.5f,
                      TH.text_faint, 0, "Recently played");
            y += 28.0f;
            for (i = 0; i < m->history_count && i < 8; i++) {
                LRect row = rect(c.x, y - s->y, c.w, 56.0f);
                if (row.y + row.h < view.y || row.y > view.y + view.h) {
                    y += 56.0f;
                    continue;
                }
                {
                    RowResult rr = track_row(a, 4100 + i * 8, row,
                                             &m->history[i], i + 1, false,
                                             true, true);
                    if (rr.play) {
                        app_play_track(a, &m->history[i]);
                    }
                    if (rr.heart) {
                        model_favorite(m, &m->history[i]);
                    }
                }
                y += 56.0f;
            }
        } else {
            LRect empty = rect(c.x, y - s->y + 10.0f, c.w, 100.0f);
            icon_draw(a->g, &a->icons, ICO_RADIO,
                      rect(empty.x + 24.0f, empty.y + 30.0f, 34.0f, 34.0f),
                      TH.text_faint);
            font_text(a->g, a->font,
                      rect(empty.x + 74.0f, empty.y + 28.0f, empty.w - 100.0f,
                           22.0f),
                      13.0f, TH.text_dim, 0,
                      "Type a song, an artist or a mood.");
            font_text(a->g, a->font,
                      rect(empty.x + 74.0f, empty.y + 50.0f, empty.w - 100.0f,
                           22.0f),
                      11.5f, TH.text_faint, 0,
                      "Results stream in straight from the public catalogue.");
            y += 120.0f;
        }
        ui_scroll_end(&a->ctx, view, s,
                      (float)m->history_count * 56.0f + 80.0f);
        return;
    }

    view = rect(c.x, field.y + 66.0f, c.w, c.y + c.h - (field.y + 66.0f));
    {
        char count[64];
        if (m->searching) {
            lm_copy(count, sizeof(count), "Searching...");
        } else if (m->result_count == 0) {
            lm_copy(count, sizeof(count), "No songs found");
        } else {
            snprintf(count, sizeof(count), "%d songs", m->result_count);
        }
        font_text(a->g, a->font, rect(view.x, view.y, view.w, 22.0f), 11.5f,
                  TH.text_faint, 0, count);
    }
    ui_scroll_begin(&a->ctx, 4030, rect(view.x, view.y + 28.0f, view.w,
                                        view.h - 28.0f),
                    s, (float)m->result_count * 56.0f);
    y = view.y + 28.0f - s->y;
    {
        int i;
        for (i = 0; i < m->result_count; i++) {
            LRect row = rect(c.x, y, c.w, 56.0f);
            if (row.y + row.h >= view.y + 24.0f &&
                row.y <= view.y + view.h) {
                RowResult rr = track_row(a, 4200 + i * 8, row, &m->results[i],
                                         i + 1,
                                         m->has_current &&
                                             strcmp(m->current.video_id,
                                                    m->results[i].video_id) ==
                                                 0,
                                         true, true);
                if (rr.play) {
                    app_play_track(a, &m->results[i]);
                }
                if (rr.heart) {
                    model_favorite(m, &m->results[i]);
                }
            }
            y += 56.0f;
        }
    }
    if (!m->searching && m->result_count == 0) {
        LRect empty = rect(c.x, view.y + 8.0f, c.w, 140.0f);
        icon_draw(a->g, &a->icons, ICO_SEARCH_OFF,
                  rect(empty.x + 24.0f, empty.y + 48.0f, 38.0f, 38.0f),
                  TH.text_faint);
        font_text(a->g, a->font,
                  rect(empty.x + 80.0f, empty.y + 46.0f, empty.w - 110.0f,
                       24.0f),
                  13.0f, TH.text_dim, 0, "Nothing matched that search.");
        font_text(a->g, a->font,
                  rect(empty.x + 80.0f, empty.y + 70.0f, empty.w - 110.0f,
                       22.0f),
                  11.5f, TH.text_faint, 0,
                  "Try the artist name, or a shorter phrase.");
    }
    ui_scroll_end(&a->ctx, rect(view.x, view.y + 28.0f, view.w,
                                view.h - 28.0f),
                  s, (float)m->result_count * 56.0f);
    (void)query_changed;
}
