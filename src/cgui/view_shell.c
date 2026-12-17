#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void nav_item(App *a, int id, LRect r, Ico icon, const char *label,
                     Page page, int badge)
{
    Ui *ui = &a->ui;
    bool active = a->page == page;
    bool hot = ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 16.0f);

    if (active || h > 0.01f) {
        gfx_rect(a->g, r, 9.0f,
                 active ? TH.accent_soft : col_alpha(TH.accent, 0.07f * h));
    }
    icon_draw(a->g, &a->icons, icon,
              rect(r.x + 12.0f, r.y + (r.h - 18.0f) * 0.5f, 18.0f, 18.0f),
              active ? TH.accent : col_mix(TH.text_mute, TH.text, h));
    font_text_weight(a->g, a->font,
                     rect(r.x + 40.0f, r.y, r.w - 52.0f, r.h), 13.5f,
                     active ? TH.text : col_mix(TH.text_dim, TH.text, h), 0,
                     label, active ? 0.22f : 0.0f);
    if (badge > 0) {
        char b[16];
        snprintf(b, sizeof(b), "%d", badge);
        font_text(a->g, a->font, rect(r.x, r.y, r.w - 12.0f, r.h), 11.0f,
                  TH.text_faint, 2, b);
    }
    if (ui_pressed(ui, id, r, true)) {
        app_nav(a, page);
    }
}

static void sidebar(App *a)
{
    LRect sb = a->sidebar;
    int i;
    float y;
    LRect settings;

    gfx_shadow(a->g, sb, 18.0f, 20.0f, 6.0f, TH.shadow);
    gfx_rect(a->g, sb, 18.0f, col_alpha(TH.panel, 0.78f));
    gfx_border(a->g, sb, 18.0f, 1.0f, TH.stroke);

    /* brand */
    {
        LRect mark = rect(sb.x + 18.0f, sb.y + 44.0f, 30.0f, 30.0f);
        gfx_rect(a->g, mark, 9.0f, TH.accent);
        icon_draw(a->g, &a->icons, ICO_NOTE,
                  rect(mark.x + 6.0f, mark.y + 6.0f, 18.0f, 18.0f), TH.ink);
        font_text_weight(a->g, a->font,
                         rect(sb.x + 58.0f, sb.y + 44.0f, 140.0f, 30.0f),
                         15.0f, TH.text, 0, "Lite Music", 0.3f);
        if (ui_pressed(&a->ui, 1000,
                       rect(sb.x, sb.y + 36.0f, sb.w, 48.0f), true)) {
            app_nav(a, PAGE_HOME);
        }
    }

    y = sb.y + 96.0f;
    nav_item(a, 1001, rect(sb.x + 10.0f, y, sb.w - 20.0f, 40.0f), ICO_HOME,
             "Home", PAGE_HOME, 0);
    nav_item(a, 1002, rect(sb.x + 10.0f, y + 44.0f, sb.w - 20.0f, 40.0f),
             ICO_SEARCH, "Search", PAGE_SEARCH, 0);
    nav_item(a, 1003, rect(sb.x + 10.0f, y + 88.0f, sb.w - 20.0f, 40.0f),
             ICO_LIBRARY, "Library", PAGE_LIBRARY, a->model.favorite_count);

    y = sb.y + 252.0f;
    {
        const char *label =
            a->model.favorite_count > 0 ? "Favorites" : "Recently played";
        int count = a->model.favorite_count > 0
                        ? a->model.favorite_count
                        : a->model.history_count;
        const Track *list = a->model.favorite_count > 0
                                ? a->model.favorites
                                : a->model.history;
        font_text(a->g, a->font, rect(sb.x + 18.0f, y, sb.w - 36.0f, 20.0f),
                  11.5f, TH.text_faint, 0, label);
        y += 26.0f;
        for (i = 0; i < count && i < 5; i++) {
            LRect row = rect(sb.x + 10.0f, y, sb.w - 20.0f, 46.0f);
            bool hot = ui_hot(&a->ui, row);
            if (hot) {
                gfx_rect(a->g, row, 8.0f, col_alpha(TH.accent, 0.08f));
            }
            draw_cover(a, rect(row.x + 6.0f, row.y + 6.0f, 34.0f, 34.0f),
                       &list[i], 7.0f);
            font_text(a->g, a->font,
                      rect(row.x + 48.0f, row.y + 6.0f, row.w - 56.0f, 18.0f),
                      12.0f, hot ? TH.text : TH.text_dim, 0, list[i].title);
            font_text(a->g, a->font,
                      rect(row.x + 48.0f, row.y + 23.0f, row.w - 56.0f, 16.0f),
                      10.5f, TH.text_faint, 0, list[i].artists);
            if (ui_pressed(&a->ui, 1100 + i, row, true)) {
                app_play_track(a, &list[i]);
            }
            y += 46.0f;
        }
        if (count == 0) {
            font_text(a->g, a->font,
                      rect(sb.x + 18.0f, y, sb.w - 36.0f, 40.0f), 11.5f,
                      TH.text_faint, 0, "Songs you keep will live here.");
        }
    }

    settings = rect(sb.x + 10.0f, sb.y + sb.h - 82.0f, sb.w - 20.0f, 38.0f);
    nav_item(a, 1004, settings, ICO_SETTINGS, "Settings", PAGE_SETTINGS, 0);

    {
        LRect status = rect(sb.x + 18.0f, sb.y + sb.h - 40.0f,
                            sb.w - 36.0f, 20.0f);
        bool live = a->model.ready && a->ipc.running;
        Col dot = live ? TH.ok : (a->demo ? TH.accent : TH.danger);
        float pulse = 0.6f + 0.4f * sinf(a->time * 2.0f);
        if (a->model.status == LM_ST_LOADING) {
            dot = col_alpha(TH.accent, pulse);
        }
        gfx_rect(a->g, rect(status.x, status.y + 7.0f, 7.0f, 7.0f), 3.5f,
                 dot);
        font_text(a->g, a->font,
                  rect(status.x + 15.0f, status.y, status.w - 15.0f, 20.0f),
                  10.5f, TH.text_faint, 0,
                  a->demo ? "Demo library"
                          : (live ? "Server ready" : "Server offline"));
    }
}

static void player_bar(App *a)
{
    LRect p = a->player;
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float cx = p.x + p.w * 0.5f;
    float cy = p.y + p.h * 0.5f + 3.0f;
    float progress = 0.0f;
    int64_t dur = m->duration_ms > 0 ? m->duration_ms : 1;
    int64_t pos = model_position(m);
    bool playing = m->status == LM_ST_PLAYING;
    bool available = m->has_current;

    if (pos < 0) {
        pos = 0;
    }
    if (pos > dur) {
        pos = dur;
    }
    progress = (float)pos / (float)dur;

    gfx_shadow(a->g, p, 16.0f, 18.0f, 5.0f, TH.shadow);
    gfx_rect(a->g, p, 16.0f, col_alpha(TH.panel, 0.90f));
    gfx_border(a->g, p, 16.0f, 1.0f, TH.stroke_hi);

    /* progress hairline across the top */
    {
        LRect line = rect(p.x + 16.0f, p.y, p.w - 32.0f, 3.0f);
        LRect hit = rect(p.x + 8.0f, p.y - 8.0f, p.w - 16.0f, 22.0f);
        bool hot = ui_hot(ui, hit);
        float h = ui_anim(ui, 3001, hot || a->seek_drag, 18.0f);
        if (a->seek_drag) {
            progress = a->seek_t;
        }
        gfx_rect(a->g, line, 1.5f, col_alpha(TH.stroke, 0.6f));
        gfx_rect(a->g, rect(line.x, line.y, line.w * progress, line.h), 1.5f,
                 TH.accent);
        if (hot || a->seek_drag) {
            gfx_rect(a->g,
                     rect(line.x + line.w * progress - 4.5f, line.y - 3.0f,
                          9.0f, 9.0f),
                     4.5f, col_hex(0xFFFFFF, 0.95f));
        }
        if (hot && ui->pressed_now && available) {
            a->seek_drag = true;
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
        }
        if (a->seek_drag) {
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
            if (!ui->down) {
                a->seek_drag = false;
                model_seek(m, &a->ipc, (int64_t)(a->seek_t * dur));
            }
        }
        (void)h;
    }

    /* left: art and names */
    if (available) {
        draw_cover(a, rect(p.x + 16.0f, p.y + 14.0f, 48.0f, 48.0f),
                   &m->current, 9.0f);
        {
            LRect title = rect(p.x + 76.0f, p.y + 15.0f, 240.0f, 20.0f);
            bool hot = ui_hot(ui, title);
            font_text_weight(a->g, a->font, title, 13.5f,
                             hot ? TH.accent : TH.text, 0, m->current.title,
                             0.18f);
            font_text(a->g, a->font,
                      rect(p.x + 76.0f, p.y + 34.0f, 230.0f, 18.0f), 11.5f,
                      TH.text_mute, 0, m->current.artists);
            if (ui_pressed(ui, 3010, rect(p.x + 64.0f, p.y + 10.0f,
                                          252.0f, 54.0f), true)) {
                a->now_open = true;
            }
        }
        {
            LRect heart = rect(p.x + 318.0f, p.y + 20.0f, 32.0f, 32.0f);
            bool fav = model_is_favorite(m, m->current.video_id);
            if (p.w > 700.0f &&
                ui_icon_button_rect(&a->ctx, 3011, heart,
                                    fav ? ICO_HEART_FILL : ICO_HEART, 17.0f,
                                    col_alpha(TH.text, fav ? 1.0f : 0.4f),
                                    TH.text, fav)) {
                model_favorite(m, &m->current);
            }
        }
    } else {
        LRect ph = rect(p.x + 16.0f, p.y + 14.0f, 48.0f, 48.0f);
        draw_cover(a, ph, NULL, 9.0f);
        font_text(a->g, a->font,
                  rect(p.x + 76.0f, p.y + 16.0f, 230.0f, 20.0f), 13.0f,
                  TH.text_dim, 0, "Nothing playing");
        font_text(a->g, a->font,
                  rect(p.x + 76.0f, p.y + 35.0f, 230.0f, 18.0f), 11.5f,
                  TH.text_faint, 0, "Pick a song to begin");
    }

    /* centre controls */
    if (ui_icon_button_rect(&a->ctx, 3020,
                            rect(cx - 92.0f, cy - 19.0f, 38.0f, 38.0f),
                            ICO_PREV, 18.0f,
                            available ? TH.text_dim : TH.text_faint,
                            available ? TH.text : TH.text_faint, false)) {
        model_prev(m, &a->ipc);
    }
    {
        LRect pb = rect(cx - 23.0f, cy - 23.0f, 46.0f, 46.0f);
        bool hot = ui_hot(ui, pb);
        float h = a->play_pulse = ui_anim(ui, 3003, hot, 18.0f);
        Col fill = col_mix(TH.text, TH.accent, 0.15f + h * 0.35f);
        if (!available) {
            fill = col_alpha(TH.text_faint, 0.5f);
        }
        if (hot && available) {
            gfx_shadow(a->g, pb, 23.0f, 10.0f, 2.0f,
                       col_alpha(TH.shadow, TH.shadow.a * 0.6f));
        }
        gfx_rect(a->g, pb, 23.0f, fill);
        icon_draw(a->g, &a->icons, playing ? ICO_PAUSE : ICO_PLAY,
                  rect(pb.x + 12.0f, pb.y + 12.0f, 22.0f, 22.0f),
                  available ? TH.ink : TH.text_faint);
        if (ui_pressed(ui, 3021, pb, available)) {
            model_toggle(m, &a->ipc);
        }
    }
    if (ui_icon_button_rect(&a->ctx, 3022,
                            rect(cx + 54.0f, cy - 19.0f, 38.0f, 38.0f),
                            ICO_NEXT, 18.0f,
                            available ? TH.text_dim : TH.text_faint,
                            available ? TH.text : TH.text_faint, false)) {
        model_next(m, &a->ipc);
    }

    /* right: queue, volume, DSP */
    {
        float rx = p.x + p.w - 20.0f;
        LRect queue = rect(rx - 36.0f, cy - 18.0f, 36.0f, 36.0f);
        LRect vol = rect(rx - 160.0f, cy - 18.0f, 32.0f, 36.0f);
        LRect slider = rect(rx - 122.0f, cy - 8.0f, 76.0f, 16.0f);
        LRect dsp = rect(rx - 206.0f, cy - 18.0f, 36.0f, 36.0f);
        LRect lyr = rect(rx - 250.0f, cy - 18.0f, 36.0f, 36.0f);
        bool muted = m->volume <= 0;

        if (ui_icon_button_rect(&a->ctx, 3030, queue, ICO_QUEUE, 18.0f,
                                TH.text_mute, TH.text, a->queue_open)) {
            a->queue_open = !a->queue_open;
        }
        if (p.w > 660.0f) {
            if (ui_icon_button_rect(&a->ctx, 3031, vol,
                                    muted ? ICO_VOLUME_MUTE : ICO_VOLUME,
                                    17.0f, TH.text_mute, TH.text, false)) {
                model_volume(m, &a->ipc, muted ? 70 : 0);
            }
            {
                float v = (float)m->volume;
                if (ui_slider(&a->ctx, 3032, slider, &v, 0.0f, 100.0f,
                              col_alpha(TH.accent, 0.9f))) {
                    model_volume(m, &a->ipc, (int)(v + 0.5f));
                }
            }
        }
        if (p.w > 760.0f) {
            if (ui_icon_button_rect(&a->ctx, 3033, dsp, ICO_EQ, 17.0f,
                                    a->dsp_open ? TH.accent : TH.text_mute,
                                    TH.text, a->dsp_open)) {
                a->dsp_open = !a->dsp_open;
            }
        }
        if (p.w > 840.0f) {
            if (ui_icon_button_rect(&a->ctx, 3034, lyr, ICO_NOTE, 17.0f,
                                    a->lyrics_open ? TH.accent : TH.text_mute,
                                    TH.text, a->lyrics_open)) {
                a->lyrics_open = !a->lyrics_open;
            }
        }
    }
}

void view_shell(App *a)
{
    float t;
    Page page = a->page;

    t = ease_out_cubic(clampf(a->page_anim, 0.0f, 1.0f));
    a->content.y += (1.0f - t) * 10.0f;

    sidebar(a);
    switch (page) {
    case PAGE_HOME:
        view_home(a);
        break;
    case PAGE_SEARCH:
        view_search(a);
        break;
    case PAGE_LIBRARY:
        view_library(a);
        break;
    case PAGE_SETTINGS:
        view_settings(a);
        break;
    default:
        break;
    }
    player_bar(a);

    if (a->now_open) {
        view_player(a);
    }
    if (a->queue_open) {
        view_queue(a);
    }

    if (a->toast[0] != '\0' && a->time - a->toast_time < 2.6) {
        float k = 1.0f - clampf((float)(a->time - a->toast_time - 2.1) / 0.5f,
                                0.0f, 1.0f);
        float w = ui_measure(&a->ctx, 12.5f, a->toast) + 40.0f;
        LRect box = rect(a->w * 0.5f - w * 0.5f, a->player.y - 48.0f, w, 34.0f);
        gfx_rect(a->g, box, 17.0f, col_alpha(TH.panel_solid, 0.94f * k));
        gfx_border(a->g, box, 17.0f, 1.0f, col_alpha(TH.stroke_hi, k));
        font_text(a->g, a->font, box, 12.5f, col_alpha(TH.text, k), 1,
                  a->toast);
    }
}
