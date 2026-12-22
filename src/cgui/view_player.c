#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void player_room(App *a, float t)
{
    unsigned int cover = a->model.has_current
                             ? thumb_texture(&a->thumbs,
                                             a->model.current.video_id)
                             : 0;

    gfx_backdrop(a->g, cover, 1.0f, TH.bg_top, TH.bg_bottom,
                 cover != 0 ? (TH.dark ? 0.62f : 0.16f) : 0.0f, a->time);
    gfx_backdrop_draw(a->g);
    gfx_rect(a->g, rect(0.0f, 0.0f, (float)a->w, (float)a->h), 0.0f,
             col_alpha(TH.bg_bottom,
                       gfx_has_background(a->g)
                           ? 0.08f + 0.06f * t
                           : (TH.dark ? 0.42f : 0.28f) + 0.16f * t));
}

void view_player(App *a)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float t = ease_out_cubic(clampf(a->now_anim, 0.0f, 1.0f));
    float off = (1.0f - t) * 26.0f;
    float top = 58.0f;
    float bottom = a->player.y - 22.0f;
    float avail = bottom - top;
    float cover = minf(minf(avail * 0.84f, 440.0f), (float)a->w * 0.38f);
    float cx = a->w * 0.5f;
    float group_w = cover + 64.0f + minf(440.0f, a->w * 0.36f);
    /* Slide the song left when the lyrics panel is open, so they never overlap. */
    float lyr_shift = ease_out_cubic(clampf(a->lyrics_anim, 0.0f, 1.0f)) *
                      minf(330.0f, (float)a->w * 0.30f) * 0.5f;
    float x0 = cx - group_w * 0.5f - lyr_shift;
    LRect art =
        rect(x0, top + (avail - cover) * 0.5f + off, cover, cover);
    float tx = art.x + cover + 56.0f;
    float tw = minf(450.0f, x0 + group_w - tx - 20.0f);
    bool playing = m->status == LM_ST_PLAYING;
    LRect controls;

    player_room(a, t);
    if (ui->key_count > 0) {
        for (int i = 0; i < ui->key_count; i++) {
            if (ui->key[i] == 256) {
                a->now_open = false;
                a->lyrics_open = false;
            }
        }
    }
    if (ui_icon_button_rect(&a->ctx, 7001,
                            rect(x0 + group_w - 44.0f, top - 8.0f, 40.0f,
                                 40.0f),
                            ICO_CLOSE, 20.0f, col_alpha(TH.text, 0.55f),
                            TH.text, false)) {
        a->now_open = false;
        a->lyrics_open = false;
    }

    if (!m->has_current) {
        font_text_weight(a->g, a->font,
                         rect(0.0f, a->h * 0.42f, (float)a->w, 40.0f), 28.0f,
                         TH.text, 1, "Nothing is playing.", 0.3f);
        font_text(a->g, a->font,
                  rect(0.0f, a->h * 0.42f + 42.0f, (float)a->w, 22.0f),
                  13.0f, TH.text_mute, 1,
                  "Close this and pick a song from Search.");
        return;
    }

    gfx_shadow(a->g, art, 20.0f, 34.0f, 14.0f,
               col_alpha(TH.shadow, TH.shadow.a * t));
    draw_cover(a, art, &m->current, 22.0f);

    font_text(a->g, a->font, rect(tx, art.y + 10.0f, tw, 18.0f), 11.5f,
              TH.accent, 0,
              playing ? "Playing now" : (m->status == LM_ST_LOADING
                                             ? "Resolving audio"
                                             : "Paused"));
    font_text_weight(a->g, a->font,
                     rect(tx, art.y + 38.0f, tw, 56.0f), 39.0f,
                     TH.text, 0, m->current.title, 0.42f);
    font_text(a->g, a->font, rect(tx, art.y + 102.0f, tw, 24.0f),
              15.0f, TH.text_dim, 0, m->current.artists);
    if (m->current.album[0] != '\0') {
        font_text(a->g, a->font,
                  rect(tx, art.y + 130.0f, tw, 20.0f), 12.0f,
                  TH.text_faint, 0, m->current.album);
    }

    {
        int64_t dur = m->duration_ms > 0 ? m->duration_ms : 1;
        int64_t pos = model_position(m);
        if (pos < 0) {
            pos = 0;
        }
        if (pos > dur) {
            pos = dur;
        }
        float p = clampf((float)pos / (float)dur, 0.0f, 1.0f);
        LRect line = rect(tx, art.y + 200.0f, tw, 4.0f);
        LRect hit = rect(tx, line.y - 10.0f, tw, 24.0f);
        bool hot = ui_hot(ui, hit);
        char t1[16], t2[16];
        gfx_rect(a->g, line, 2.0f, col_alpha(TH.stroke_hi, 0.7f));
        gfx_rect(a->g, rect(line.x, line.y, line.w * p, line.h), 2.0f,
                 TH.accent);
        gfx_rect(a->g,
                 rect(line.x + line.w * p - 6.0f, line.y - 4.0f, 12.0f,
                      12.0f),
                 6.0f, col_hex(0xFFFFFF, 0.95f));
        lm_time(pos, t1, sizeof(t1));
        lm_time(m->duration_ms, t2, sizeof(t2));
        font_text(a->g, a->font,
                  rect(line.x, line.y + 10.0f, 70.0f, 16.0f), 10.5f,
                  TH.text_faint, 0, t1);
        font_text(a->g, a->font,
                  rect(line.x + line.w - 70.0f, line.y + 10.0f, 70.0f, 16.0f),
                  10.5f, TH.text_faint, 2, t2);
        if (hot && ui->pressed_now) {
            a->seek_drag = true;
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
            p = a->seek_t;
            pos = (int64_t)(a->seek_t * dur);
        }
        if (a->seek_drag) {
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
            p = a->seek_t;
            pos = (int64_t)(a->seek_t * dur);
        }
        if (ui->released && a->seek_drag) {
            a->seek_drag = false;
            model_seek(m, &a->ipc, (int64_t)(a->seek_t * dur));
        }
    }

    controls = rect(tx, art.y + art.h - 166.0f, 340.0f, 64.0f);
    {
        float cy = controls.y + 32.0f;
        if (ui_icon_button_rect(&a->ctx, 7019,
                                rect(tx, cy - 20.0f, 44.0f, 40.0f),
                                ICO_SHUFFLE, 19.0f,
                                a->shuffle_on ? TH.accent : TH.text_mute,
                                TH.text, a->shuffle_on)) {
            app_toggle_shuffle(a);
        }
        if (ui_icon_button_rect(&a->ctx, 7010,
                                rect(tx + 46.0f, cy - 22.0f, 44.0f, 44.0f),
                                ICO_PREV, 22.0f, TH.text_dim, TH.text,
                                false)) {
            app_prev(a);
        }
        {
            LRect pb = rect(tx + 94.0f, cy - 32.0f, 64.0f, 64.0f);
            bool hot = ui_hot(ui, pb);
            float h = ui_anim(ui, 7011, hot, 16.0f);
            if (hot) {
                gfx_shadow(a->g, pb, 32.0f, 16.0f, 4.0f,
                           col_alpha(TH.shadow, TH.shadow.a * 0.6f));
            }
            gfx_rect(a->g, pb, 32.0f,
                     col_mix(TH.text, TH.accent, 0.08f + h * 0.24f));
            icon_draw(a->g, &a->icons, playing ? ICO_PAUSE : ICO_PLAY,
                      rect(pb.x + 17.0f, pb.y + 17.0f, 30.0f, 30.0f), TH.ink);
            if (ui_pressed(ui, 7012, pb, true)) {
                model_toggle(m, &a->ipc);
            }
        }
        if (ui_icon_button_rect(&a->ctx, 7013,
                                rect(tx + 162.0f, cy - 22.0f, 44.0f, 44.0f),
                                ICO_NEXT, 22.0f, TH.text_dim, TH.text,
                                false)) {
            app_next(a);
        }
        {
            LRect rep = rect(tx + 210.0f, cy - 20.0f, 44.0f, 40.0f);
            bool rep_on = a->repeat_mode > 0;
            if (ui_icon_button_rect(&a->ctx, 7020, rep, ICO_REPEAT, 19.0f,
                                    rep_on ? TH.accent : TH.text_mute,
                                    TH.text, rep_on)) {
                app_cycle_repeat(a);
            }
            if (a->repeat_mode == 2) {
                LRect dot = rect(rep.x + 27.0f, rep.y + 0.0f, 14.0f, 14.0f);
                gfx_rect(a->g, dot, 7.0f, TH.accent);
                font_text_weight(a->g, a->font, dot, 9.0f, TH.ink, 1, "1",
                                 0.2f);
            }
        }
        {
            bool fav = model_is_favorite(m, m->current.video_id);
            if (ui_icon_button_rect(
                    &a->ctx, 7014,
                    rect(tx + 262.0f, cy - 20.0f, 40.0f, 40.0f),
                    fav ? ICO_HEART_FILL : ICO_HEART, 19.0f,
                    fav ? TH.accent : TH.text_mute, TH.text, fav)) {
                model_favorite(m, &m->current);
            }
        }
        if (ui_icon_button_rect(&a->ctx, 7021,
                                rect(tx + 308.0f, cy - 20.0f, 40.0f, 40.0f),
                                ICO_PLAYLIST, 19.0f, TH.text_mute, TH.text,
                                false)) {
            app_add_to_playlist_prompt(a, &m->current);
        }
        if (ui_icon_button_rect(&a->ctx, 7022,
                                rect(tx + 354.0f, cy - 20.0f, 40.0f, 40.0f),
                                ICO_DOWNLOAD, 19.0f, TH.text_mute, TH.text,
                                false)) {
            if (a->ipc.running) {
                model_download(m, &a->ipc, &m->current);
            } else {
                app_toast(a, "Server is offline. Start the app online to download.");
            }
        }
    }

    {
        float vy = art.y + art.h - 52.0f;
        float v = (float)m->volume;
        bool muted = m->volume <= 0;
        if (ui_icon_button_rect(&a->ctx, 7018,
                                rect(tx - 4.0f, vy - 9.0f, 30.0f, 30.0f),
                                muted ? ICO_VOLUME_MUTE : ICO_VOLUME, 20.0f,
                                TH.text_mute, TH.text, false)) {
            model_volume(m, &a->ipc, muted ? 70 : 0);
        }
        if (ui_slider(&a->ctx, 7015, rect(tx + 34.0f, vy - 1.0f, 116.0f, 16.0f),
                      &v, 0.0f, 100.0f, col_alpha(TH.accent, 0.85f))) {
            model_volume(m, &a->ipc, (int)(v + 0.5f));
        }
        if (ui_button(&a->ctx, 7016,
                      rect(tx + 180.0f, vy - 12.0f, 108.0f, 34.0f),
                      "Up next", ICO_QUEUE, BTN_GHOST, true)) {
            a->queue_open = true;
        }
        if (ui_button(&a->ctx, 7017,
                      rect(tx + 296.0f, vy - 12.0f, 108.0f, 34.0f),
                      "Lyrics", ICO_NOTE,
                      a->lyrics_open ? BTN_ACCENT : BTN_GHOST, true)) {
            app_lyrics(a);
        }
    }

    /* Lyrics glass panel, slides in from the right. */
    if (a->lyrics_anim > 0.01f) {
        float lt = ease_out_cubic(clampf(a->lyrics_anim, 0.0f, 1.0f));
        float lw = minf(330.0f, (float)a->w * 0.30f);
        LRect panel = rect((float)a->w - lw - 22.0f + (1.0f - lt) * 28.0f,
                           top + 8.0f, lw, avail - 16.0f);
        int active = model_lyric_at(m);
        int first;
        int shown = 0;
        int i;
        float ly;
        gfx_shadow(a->g, panel, 18.0f, 20.0f, 6.0f,
                   col_alpha(TH.shadow, TH.shadow.a * lt));
        gfx_rect(a->g, panel, 18.0f, theme_fill(TH.panel, 0.92f * lt));
        gfx_border(a->g, panel, 18.0f, 1.0f, col_alpha(TH.stroke_hi, lt));
        font_text_weight(a->g, a->font,
                         rect(panel.x + 20.0f, panel.y + 18.0f, panel.w - 40.0f, 24.0f),
                         15.0f, col_alpha(TH.text, lt), 0, "Lyrics", 0.2f);
        font_text(a->g, a->font,
                  rect(panel.x + 20.0f, panel.y + 42.0f, panel.w - 40.0f, 18.0f),
                  10.5f, col_alpha(TH.text_faint, lt), 0,
                  m->lyrics_loading ? "Finding lyrics…"
                                    : (m->lyrics_source[0] != '\0'
                                           ? m->lyrics_source
                                           : "Lite Music"));
        if (!m->lyrics_loading && !m->lyrics_found) {
            font_text(a->g, a->font,
                      rect(panel.x + 20.0f, panel.y + 84.0f, panel.w - 40.0f, 44.0f),
                      12.5f, col_alpha(TH.text_mute, lt), 0,
                      "No lyrics found for this song.");
        } else {
            first = active > 4 ? active - 4 : 0;
            ly = panel.y + 78.0f;
            for (i = first; i < m->lyric_count && shown < 15; i++, shown++) {
                bool now_line = i == active;
                Col lc = now_line ? TH.accent
                                  : col_alpha(TH.text_dim, 0.78f);
                if (ly + 26.0f > panel.y + panel.h - 14.0f) {
                    break;
                }
                font_text_weight(a->g, a->font,
                                 rect(panel.x + 20.0f, ly, panel.w - 40.0f, 24.0f),
                                 now_line ? 13.5f : 12.5f,
                                 col_alpha(lc, lt), 0, m->lyrics[i].text,
                                 now_line ? 0.20f : 0.0f);
                ly += 27.0f;
            }
        }
    }

    font_text(a->g, a->font,
              rect(0.0f, (float)a->h - 40.0f, (float)a->w, 18.0f), 10.5f,
              TH.text_faint, 1,
              "Space pause  ·  N / P skip  ·  L lyrics  ·  Esc close");
    (void)cx;
}
