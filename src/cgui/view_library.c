#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define LIB_ALL_MAX (LM_FAV_MAX + LM_HISTORY_MAX)

static const char *TAB_LABELS[4] = {"All Songs", "Liked", "Recent",
                                    "Playlists"};

static Track lib_all[LIB_ALL_MAX];

static int build_all(Model *m)
{
    int n = 0;
    int i;
    int k;

    for (i = 0; i < m->favorite_count && n < LIB_ALL_MAX; i++) {
        lib_all[n++] = m->favorites[i];
    }
    for (i = 0; i < m->history_count && n < LIB_ALL_MAX; i++) {
        bool seen = false;
        for (k = 0; k < m->favorite_count; k++) {
            if (strcmp(m->favorites[k].video_id, m->history[i].video_id) ==
                0) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            lib_all[n++] = m->history[i];
        }
    }
    return n;
}

static void tabs(App *a, LRect r)
{
    Ui *ui = &a->ui;
    float seg = r.w / 4.0f;
    float anim;
    int i;

    a->library_tab_anim = approach(a->library_tab_anim, (float)a->library_tab,
                                   20.0f, ui->dt);
    anim = a->library_tab_anim;
    gfx_rect(a->g, r, r.h * 0.5f, col_hex(0xFFFFFF, 0.05f));
    gfx_border(a->g, r, r.h * 0.5f, 1.0f, col_alpha(TH.stroke, 0.9f));
    {
        LRect pill = rect(r.x + 3.0f + (seg - 6.0f) * anim, r.y + 3.0f,
                          seg - 6.0f, r.h - 6.0f);
        gfx_rect(a->g, pill, pill.h * 0.5f,
                 col_mix(TH.panel_hi, TH.accent_soft, 0.55f));
        gfx_border(a->g, pill, pill.h * 0.5f, 1.0f,
                   col_alpha(TH.stroke_hi, 0.8f));
    }
    for (i = 0; i < 4; i++) {
        bool active = a->library_tab == i;
        LRect sr = rect(r.x + seg * (float)i, r.y, seg, r.h);
        bool hot = ui_hot(ui, sr);
        font_text_weight(a->g, a->font, sr, 12.0f,
                         active ? TH.text
                                : col_mix(TH.text_mute, TH.text, hot ? 0.4f : 0.0f),
                         1, TAB_LABELS[i], active ? 0.18f : 0.0f);
        if (ui_pressed(ui, 5001 + i, sr, true)) {
            if (a->library_tab != i) {
                a->library_tab = i;
                a->scroll[PAGE_LIBRARY].y = 0.0f;
                a->scroll[PAGE_LIBRARY].target = 0.0f;
            }
            if (i == 3) {
                a->library_playlist = -1;
            }
        }
    }
}

static void empty_state(App *a, LRect view, Ico icon, const char *title,
                        const char *sub, const char *button, int id,
                        bool *action)
{
    LRect empty = rect(view.x, view.y + 20.0f, view.w, 220.0f);
    gfx_rect(a->g, empty, 18.0f, theme_fill(TH.panel, 0.45f));
    gfx_border(a->g, empty, 18.0f, 1.0f, TH.stroke);
    icon_draw(a->g, &a->icons, icon,
              rect(empty.x + empty.w * 0.5f - 25.0f, empty.y + 40.0f, 50.0f,
                   50.0f),
              col_alpha(TH.accent, 0.8f));
    font_text_weight(a->g, a->font,
                     rect(empty.x, empty.y + 104.0f, empty.w, 26.0f), 16.0f,
                     TH.text, 1, title, 0.16f);
    font_text(a->g, a->font, rect(empty.x, empty.y + 130.0f, empty.w, 22.0f),
              12.0f, TH.text_faint, 1, sub);
    if (button != NULL &&
        ui_button(&a->ctx, id,
                  rect(empty.x + empty.w * 0.5f - 72.0f, empty.y + 162.0f,
                       144.0f, 36.0f),
                  button, ICO_SEARCH, BTN_SOFT, true)) {
        *action = true;
    }
}

static void playlist_detail(App *a, LRect c, LRect view, Scroll *s,
                            Playlist *p, int pidx)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float y;
    float content_h;
    int i;
    int remove_idx = -1;

    /* Header */
    {
        LRect back = rect(c.x + c.w - 140.0f, c.y + 163.0f, 130.0f, 32.0f);
        bool hot = ui_hot(ui, back);
        if (hot) {
            gfx_rect(a->g, back, 9.0f, col_hex(0xFFFFFF, 0.055f));
        }
        icon_draw(a->g, &a->icons, ICO_CHEVRON_LEFT,
                  rect(back.x + 8.0f, back.y + 8.0f, 16.0f, 16.0f),
                  hot ? TH.text : TH.text_mute);
        font_text(a->g, a->font, rect(back.x + 28.0f, back.y, 110.0f, 32.0f),
                  12.0f, hot ? TH.text : TH.text_mute, 0, "Playlists");
        if (ui_pressed(ui, 5300, back, true)) {
            a->library_playlist = -1;
            s->y = 0.0f;
            s->target = 0.0f;
        }
    }

    content_h = 178.0f + (float)p->track_count * 56.0f + 20.0f;
    ui_scroll_begin(&a->ctx, 5020, view, s, content_h);
    y = view.y - s->y;

    {
        LRect art = rect(c.x, y + 4.0f, 108.0f, 108.0f);
        float tx = art.x + art.w + 22.0f;
        float tw = c.w - (tx - c.x);
        char sub[64];

        if (p->track_count > 0) {
            draw_cover(a, art, &p->tracks[0], 16.0f);
        } else {
            gfx_rect4(a->g, art, 16.0f, 16.0f, 12.0f, 12.0f,
                      col_mix(TH.accent_dim, TH.bg_ambient, 0.45f));
            gfx_rect4(a->g, rect(art.x, art.y + art.h * 0.44f, art.w,
                                 art.h * 0.56f),
                      12.0f, 12.0f, 16.0f, 16.0f,
                      col_mix(TH.accent_dim, TH.bg_bottom, 0.35f));
            icon_draw(a->g, &a->icons, ICO_PLAYLIST,
                      rect(art.x + 32.0f, art.y + 32.0f, 44.0f, 44.0f),
                      col_hex(0xFFFFFF, 0.85f));
            gfx_border(a->g, art, 16.0f, 1.0f, col_hex(0xFFFFFF, 0.09f));
        }
        font_text_weight(a->g, a->font, rect(tx, y + 8.0f, tw, 34.0f), 26.0f,
                         TH.text, 0, p->name, 0.36f);
        snprintf(sub, sizeof(sub), "%d song%s  ·  Playlist", p->track_count,
                 p->track_count == 1 ? "" : "s");
        font_text(a->g, a->font, rect(tx, y + 44.0f, tw, 18.0f), 11.5f,
                  TH.text_mute, 0, sub);

        if (ui_button(&a->ctx, 5301,
                      rect(tx, y + 72.0f, 112.0f, 34.0f), "Play all",
                      ICO_PLAY, BTN_PRIMARY, p->track_count > 0)) {
            Track t = p->tracks[0];
            app_play_track(a, &t);
        }
        if (ui_button(&a->ctx, 5302,
                      rect(tx + 120.0f, y + 72.0f, 146.0f, 34.0f),
                      "Add current song", ICO_PLUS, BTN_SOFT,
                      m->has_current)) {
            if (m->has_current) {
                char msg[128];
                bool added = model_playlist_add(m, pidx, &m->current);
                snprintf(msg, sizeof(msg), added ? "Added to %s"
                                                 : "Already in %s",
                         p->name);
                app_toast(a, msg);
            }
        }
        if (ui_button(&a->ctx, 5303,
                      rect(tx + 274.0f, y + 72.0f, 96.0f, 34.0f), "Delete",
                      ICO_TRASH, BTN_DANGER, true)) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Deleted %s", p->name);
            model_playlist_delete(m, pidx);
            a->library_playlist = -1;
            app_toast(a, msg);
            ui_scroll_end(&a->ctx, view, s, content_h);
            return;
        }
    }
    y += 132.0f;

    if (p->track_count == 0) {
        font_text(a->g, a->font, rect(view.x, y + 16.0f, view.w, 24.0f),
                  12.5f, TH.text_faint, 1,
                  "This playlist is empty. Use + on any song to add it.");
        y += 60.0f;
    }
    for (i = 0; i < p->track_count; i++) {
        LRect row = rect(view.x, y, view.w, 56.0f);
        if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
            const Track *t = &p->tracks[i];
            bool current = m->has_current &&
                           strcmp(m->current.video_id, t->video_id) == 0;
            bool hot = ui_hot(ui, row);
            float h = ui_anim(ui, 5400 + i * 8, hot, 15.0f);
            float x = row.x;
            LRect rem = rect(row.x + row.w - 42.0f, row.y + 12.0f, 32.0f,
                             32.0f);
            bool rem_hot = ui_hot(ui, rem);
            char dur[32];

            if (h > 0.01f || current) {
                gfx_rect(a->g, row, 10.0f,
                         current ? col_alpha(TH.accent, 0.10f)
                                 : col_alpha(TH.accent, 0.07f * h));
            }
            if (current) {
                gfx_rect(a->g, rect(row.x, row.y + 8.0f, 2.5f,
                                    row.h - 16.0f),
                         1.2f, TH.accent);
                ui_equalizer(&a->ctx,
                             rect(x + 8.0f, row.y + row.h * 0.5f - 8.0f, 18.0f,
                                  16.0f),
                             m->status == LM_ST_PLAYING, a->time, TH.accent);
            } else {
                char num[8];
                snprintf(num, sizeof(num), "%d", i + 1);
                font_text(a->g, a->font,
                          rect(x + 4.0f, row.y, 24.0f, row.h), 12.0f,
                          hot ? TH.text_dim : TH.text_faint, 1, num);
            }
            x += 34.0f;
            draw_cover(a, rect(x, row.y + 8.0f, 40.0f, 40.0f), t, 8.0f);
            x += 52.0f;
            lm_time(t->duration_ms, dur, sizeof(dur));
            font_text(a->g, a->font,
                      rect(row.x + row.w - 106.0f, row.y, 56.0f, row.h), 12.0f,
                      TH.text_mute, 2, dur);
            font_text_weight(a->g, a->font,
                             rect(x, row.y + 8.0f, row.w - (x - row.x) - 118.0f,
                                  20.0f),
                             14.0f, current ? TH.accent : TH.text, 0, t->title,
                             current ? 0.2f : 0.1f);
            font_text(a->g, a->font,
                      rect(x, row.y + 27.0f, row.w - (x - row.x) - 118.0f,
                           18.0f),
                      12.0f, TH.text_mute, 0, t->artists);
            if (ui_icon_button_rect(&a->ctx, 5400 + i * 8 + 5, rem, ICO_TRASH,
                                    15.0f,
                                    col_alpha(TH.text, rem_hot ? 0.9f : 0.36f),
                                    TH.danger, false)) {
                remove_idx = i;
            }
            if (ui_pressed(ui, 5400 + i * 8, row, true) && !rem_hot) {
                Track copy = *t;
                app_play_track(a, &copy);
            }
        }
        y += 56.0f;
    }
    if (remove_idx >= 0) {
        model_playlist_remove(m, pidx, remove_idx);
    }
    ui_scroll_end(&a->ctx, view, s, content_h);
}

static void playlists_home(App *a, LRect c, LRect view, Scroll *s)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float y;
    float content_h = (float)m->playlist_count * 64.0f + 70.0f;
    int i;
    int open_idx = -1;
    int play_idx = -1;

    if (ui_button(&a->ctx, 5210,
                  rect(c.x + c.w - 150.0f, c.y + 161.0f, 150.0f, 36.0f),
                  "New playlist", ICO_PLUS, BTN_SOFT, true)) {
        int idx = model_create_playlist(m, NULL);
        if (idx >= 0) {
            a->library_playlist = idx;
            s->y = 0.0f;
            s->target = 0.0f;
            app_toast(a, "New playlist created");
        }
    }

    ui_scroll_begin(&a->ctx, 5020, view, s, content_h);
    y = view.y - s->y;

    if (m->playlist_count == 0) {
        font_text(a->g, a->font,
                  rect(view.x, view.y + 40.0f, view.w, 24.0f), 12.5f,
                  TH.text_faint, 1,
                  "Make a playlist, then add songs with the + button.");
    }
    for (i = 0; i < m->playlist_count; i++) {
        Playlist *p = &m->playlists[i];
        LRect row = rect(c.x, y, c.w, 58.0f);
        bool hot = ui_hot(ui, row);
        float h = ui_anim(ui, 5200 + i, hot, 16.0f);
        char sub[64];
        if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
            if (h > 0.01f) {
                gfx_rect(a->g, row, 12.0f, col_hex(0xFFFFFF, 0.045f * h));
            }
            if (p->track_count > 0) {
                draw_cover(a, rect(row.x + 8.0f, row.y + 5.0f, 48.0f, 48.0f),
                           &p->tracks[0], 10.0f);
            } else {
                gfx_rect(a->g, rect(row.x + 8.0f, row.y + 5.0f, 48.0f, 48.0f),
                         10.0f, col_mix(TH.accent_dim, TH.bg_ambient, 0.45f));
                icon_draw(a->g, &a->icons, ICO_PLAYLIST,
                          rect(row.x + 22.0f, row.y + 19.0f, 20.0f, 20.0f),
                          col_hex(0xFFFFFF, 0.85f));
            }
            font_text_weight(a->g, a->font,
                             rect(row.x + 68.0f, row.y + 10.0f, row.w - 160.0f,
                                  20.0f),
                             13.5f, TH.text, 0, p->name, 0.14f);
            snprintf(sub, sizeof(sub), "%d song%s", p->track_count,
                     p->track_count == 1 ? "" : "s");
            font_text(a->g, a->font,
                      rect(row.x + 68.0f, row.y + 30.0f, row.w - 160.0f, 16.0f),
                      11.0f, TH.text_mute, 0, sub);
            {
                bool ph = false;
                LRect pb = rect(row.x + row.w - 48.0f, row.y + 13.0f, 32.0f,
                                32.0f);
                if (p->track_count > 0) {
                    float pv;
                    ph = ui_hot(ui, pb);
                    pv = ui_anim(ui, 5230 + i, ph, 18.0f);
                    gfx_rect(a->g, pb, 16.0f,
                             col_mix(theme_fill(TH.panel_hi, 0.9f),
                                     col_mix(TH.text, TH.accent, 0.12f), pv));
                    icon_draw(a->g, &a->icons, ICO_PLAY,
                              rect(pb.x + 10.0f, pb.y + 10.0f, 12.0f, 12.0f),
                              col_mix(TH.text, TH.ink, pv));
                    if (ui_pressed(ui, 5220 + i, pb, true)) {
                        play_idx = i;
                    }
                }
                if (ui_pressed(ui, 5200 + i, row, true) && !ph) {
                    open_idx = i;
                }
            }
        }
        y += 64.0f;
    }
    ui_scroll_end(&a->ctx, view, s, content_h);

    if (play_idx >= 0 && play_idx < m->playlist_count &&
        m->playlists[play_idx].track_count > 0) {
        Track t = m->playlists[play_idx].tracks[0];
        app_play_track(a, &t);
    }
    if (open_idx >= 0 && open_idx < m->playlist_count) {
        a->library_playlist = open_idx;
        s->y = 0.0f;
        s->target = 0.0f;
    }
}

void view_library(App *a)
{
    LRect c = a->content;
    Model *m = &a->model;
    Scroll *s = &a->scroll[PAGE_LIBRARY];
    LRect tabs_r = rect(c.x, c.y + 160.0f, minf(468.0f, c.w), 38.0f);
    LRect view = rect(c.x, c.y + 216.0f, c.w, c.h - 216.0f);
    int count = 0;
    const Track *list = NULL;
    float content_h;
    float y;
    char sub[128];
    int i;
    bool action = false;

    snprintf(sub, sizeof(sub), "%d liked  ·  %d recently played  ·  %d playlist%s",
             m->favorite_count, m->history_count, m->playlist_count,
             m->playlist_count == 1 ? "" : "s");
    page_heading(a, "Your library", sub);
    tabs(a, tabs_r);

    if (a->library_tab == 3) {
        if (a->library_playlist >= 0 &&
            a->library_playlist < m->playlist_count) {
            playlist_detail(a, c, view, s, &m->playlists[a->library_playlist],
                            a->library_playlist);
        } else {
            playlists_home(a, c, view, s);
        }
        return;
    }

    if (a->library_tab == 0) {
        count = build_all(m);
        list = lib_all;
    } else if (a->library_tab == 1) {
        count = m->favorite_count;
        list = m->favorites;
    } else {
        count = m->history_count;
        list = m->history;
    }

    if (a->library_tab == 2 && count > 0) {
        if (ui_button(&a->ctx, 5010,
                      rect(c.x + c.w - 128.0f, tabs_r.y, 128.0f, 36.0f),
                      "Clear history", ICO_TRASH, BTN_GHOST, true)) {
            model_clear_history(m);
            app_toast(a, "History cleared");
        }
    }

    content_h = (float)count * 56.0f + 20.0f;
    ui_scroll_begin(&a->ctx, 5020, view, s, content_h);
    y = view.y - s->y + 4.0f;

    if (count == 0) {
        if (a->library_tab == 0) {
            empty_state(a, view, ICO_LIBRARY, "Your library is quiet",
                        "Like songs or play something to fill it up.",
                        "Find songs", 5030, &action);
        } else if (a->library_tab == 1) {
            empty_state(a, view, ICO_HEART, "No liked songs yet",
                        "Tap the heart on any song and it stays here.",
                        "Find songs", 5031, &action);
        } else {
            empty_state(a, view, ICO_CLOCK, "No listening history yet",
                        "Songs you play will be remembered here.",
                        "Find songs", 5032, &action);
        }
        if (action) {
            app_nav(a, PAGE_SEARCH);
        }
    } else {
        for (i = 0; i < count; i++) {
            LRect row = rect(view.x, y, view.w, 56.0f);
            if (row.y + row.h >= view.y && row.y <= view.y + view.h) {
                RowResult rr;
                bool current =
                    m->has_current &&
                    strcmp(m->current.video_id, list[i].video_id) == 0;
                Track copy = list[i];
                rr = track_row(a, 5100 + i * 8, row, &copy, i + 1, current,
                               true, true);
                if (rr.play) {
                    app_play_track(a, &copy);
                }
                if (rr.heart) {
                    model_favorite(m, &copy);
                    app_toast(a, a->library_tab == 1
                                     ? "Removed from Liked Songs"
                                     : "Like updated");
                }
                if (rr.add) {
                    app_add_to_playlist_prompt(a, &copy);
                }
            }
            y += 56.0f;
        }
    }

    ui_scroll_end(&a->ctx, view, s, content_h);
}
