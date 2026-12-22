#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void view_queue(App *a)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float t = ease_out_cubic(clampf(a->queue_anim, 0.0f, 1.0f));
    float w = minf(368.0f, (float)a->w * 0.34f);
    LRect q = rect((float)a->w - w - 12.0f + (1.0f - t) * (w + 24.0f),
                   12.0f, w, (float)a->player.y - 24.0f);
    LRect view = rect(q.x + 8.0f, q.y + 74.0f, q.w - 16.0f, q.h - 86.0f);
    Scroll *s = &a->scroll_queue;
    float y;
    int i;

    gfx_shadow(a->g, q, 18.0f, 26.0f, 8.0f,
               col_alpha(TH.shadow, TH.shadow.a * t));
    gfx_rect(a->g, q, 18.0f, theme_fill(TH.panel_solid, 0.97f));
    gfx_border(a->g, q, 18.0f, 1.0f, col_alpha(TH.stroke_hi, 0.9f));

    font_text_weight(a->g, a->font,
                     rect(q.x + 22.0f, q.y + 22.0f, q.w - 70.0f, 22.0f),
                     16.0f, TH.text, 0, "Up next", 0.2f);
    {
        char n[48];
        snprintf(n, sizeof(n), "%d in queue",
                 m->daemon_queue_count > 0 ? m->daemon_queue_count
                                           : m->queue_len);
        font_text(a->g, a->font,
                  rect(q.x + 22.0f, q.y + 44.0f, q.w - 70.0f, 18.0f), 11.0f,
                  TH.text_faint, 0, n);
    }
    if (ui_icon_button_rect(&a->ctx, 8001,
                            rect(q.x + q.w - 50.0f, q.y + 18.0f, 34.0f,
                                 34.0f),
                            ICO_CLOSE, 16.0f, TH.text_mute, TH.text, false)) {
        a->queue_open = false;
    }

    if (m->queue_len == 0) {
        icon_draw(a->g, &a->icons, ICO_QUEUE,
                  rect(view.x + view.w * 0.5f - 28.0f, view.y + 60.0f, 56.0f,
                       56.0f),
                  TH.text_faint);
        font_text(a->g, a->font,
                  rect(view.x + 20.0f, view.y + 128.0f, view.w - 40.0f, 24.0f),
                  13.0f, TH.text_dim, 1, "The queue is empty.");
        font_text(a->g, a->font,
                  rect(view.x + 30.0f, view.y + 152.0f, view.w - 60.0f, 44.0f),
                  11.5f, TH.text_faint, 1,
                  "Play a song and the server builds a radio queue around it.");
        return;
    }

    ui_scroll_begin(&a->ctx, 8010, view, s, (float)m->queue_len * 52.0f);
    y = view.y - s->y + 4.0f;
    for (i = 0; i < m->queue_len; i++) {
        LRect row = rect(view.x, y, view.w, 52.0f);
        bool current = i == m->index;
        bool hot = ui_hot(ui, row);
        if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
            if (hot || current) {
                gfx_rect(a->g, row, 9.0f,
                         current ? col_alpha(TH.accent, 0.10f)
                                 : col_alpha(TH.accent, 0.06f));
            }
            if (current) {
                ui_equalizer(&a->ctx,
                             rect(row.x + 6.0f, row.y + 18.0f, 14.0f, 14.0f),
                             m->status == LM_ST_PLAYING, a->time, TH.accent);
            } else {
                char num[8];
                snprintf(num, sizeof(num), "%d", i + 1);
                font_text(a->g, a->font,
                          rect(row.x + 2.0f, row.y, 22.0f, row.h), 10.5f,
                          TH.text_faint, 1, num);
            }
            draw_cover(a, rect(row.x + 28.0f, row.y + 8.0f, 36.0f, 36.0f),
                       &m->queue[i], 7.0f);
            font_text_weight(
                a->g, a->font,
                rect(row.x + 74.0f, row.y + 7.0f, row.w - 96.0f, 18.0f),
                12.5f, current ? TH.accent : TH.text, 0, m->queue[i].title,
                current ? 0.15f : 0.08f);
            font_text(a->g, a->font,
                      rect(row.x + 74.0f, row.y + 25.0f, row.w - 96.0f, 16.0f),
                      10.5f, TH.text_mute, 0, m->queue[i].artists);
            if (ui_pressed(ui, 8100 + i, row, true)) {
                model_play_index(m, &a->ipc, i);
            }
        }
        y += 52.0f;
    }
    ui_scroll_end(&a->ctx, view, s, (float)m->queue_len * 52.0f);
}
