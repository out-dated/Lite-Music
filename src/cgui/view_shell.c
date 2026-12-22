#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Sidebar                                                             */
/* ------------------------------------------------------------------ */

static bool nav_item(App *a, int id, LRect r, Ico icon, const char *label,
                     bool active, int badge)
{
    Ui *ui = &a->ui;
    bool hot = ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 16.0f);
    Col active_fill = TH.dark ? col_mix(TH.accent_dim, TH.bg_bottom, 0.25f)
                              : col_mix(TH.accent_dim, TH.accent, 0.20f);
    Col ink = active ? col_hex(0xFFFFFF, 0.96f)
                     : col_mix(TH.text_mute, TH.text, h);

    if (active) {
        gfx_shadow(a->g, r, 11.0f, 12.0f, 3.0f,
                   col_alpha(TH.shadow, TH.shadow.a * 0.45f));
        gfx_rect(a->g, r, 11.0f, active_fill);
        gfx_border(a->g, r, 11.0f, 1.0f, col_alpha(TH.stroke_hi, 0.55f));
    } else if (h > 0.01f) {
        gfx_rect(a->g, r, 11.0f, col_hex(0xFFFFFF, 0.055f * h));
    }
    icon_draw(a->g, &a->icons, icon,
              rect(r.x + 13.0f, r.y + (r.h - 18.0f) * 0.5f, 18.0f, 18.0f),
              ink);
    font_text_weight(a->g, a->font,
                     rect(r.x + 42.0f, r.y, r.w - 64.0f, r.h), 13.0f, ink, 0,
                     label, active ? 0.2f : 0.0f);
    if (badge > 0) {
        char b[16];
        snprintf(b, sizeof(b), "%d", badge);
        font_text(a->g, a->font, rect(r.x, r.y, r.w - 12.0f, r.h), 10.5f,
                  active ? col_hex(0xFFFFFF, 0.8f) : TH.text_faint, 2, b);
    }
    return ui_pressed(ui, id, r, true);
}

static void playlist_thumb(App *a, LRect r, const Playlist *p, float radius)
{
    if (p != NULL && p->track_count > 0) {
        draw_cover(a, r, &p->tracks[0], radius);
        return;
    }
    gfx_rect4(a->g, r, radius, radius, radius * 0.72f, radius * 0.72f,
              col_mix(TH.accent_dim, TH.bg_ambient, 0.45f));
    gfx_rect4(a->g, rect(r.x, r.y + r.h * 0.44f, r.w, r.h * 0.56f), radius * 0.7f,
              radius * 0.7f, radius, radius,
              col_mix(TH.accent_dim, TH.bg_bottom, 0.35f));
    icon_draw(a->g, &a->icons, ICO_PLAYLIST,
              rect(r.x + r.w * 0.28f, r.y + r.h * 0.28f, r.w * 0.44f,
                   r.h * 0.44f),
              col_hex(0xFFFFFF, 0.8f));
    gfx_border(a->g, r, radius, 1.0f, col_hex(0xFFFFFF, 0.09f));
}

static void sidebar(App *a)
{
    LRect sb = a->sidebar;
    Model *m = &a->model;
    int i;
    float y;
    float settings_y = sb.y + sb.h - 78.0f;
    float status_y = sb.y + sb.h - 32.0f;
    int playlist_rows;

    gfx_rect(a->g, sb, 0.0f, theme_fill(TH.panel_solid, 0.46f));
    gfx_rect(a->g, rect(sb.x + sb.w - 1.0f, sb.y, 1.0f, sb.h), 0.0f,
             col_alpha(TH.stroke, 0.9f));

    /* brand */
    {
        LRect mark = rect(sb.x + 20.0f, sb.y + 30.0f, 36.0f, 36.0f);
        float h = ui_anim(&a->ui, 1000, ui_hot(&a->ui,
                          rect(sb.x, sb.y + 20.0f, sb.w, 58.0f)), 14.0f);
        gfx_rect4(a->g, mark, 11.0f, 11.0f, 11.0f, 11.0f,
                  col_mix(TH.accent, TH.accent_dim, 0.35f));
        gfx_rect4(a->g, rect(mark.x, mark.y + mark.h * 0.46f, mark.w,
                             mark.h * 0.54f),
                  9.0f, 9.0f, 11.0f, 11.0f,
                  col_alpha(col_mix(TH.accent, TH.bg_bottom, 0.35f), 0.55f));
        icon_draw(a->g, &a->icons, ICO_NOTE,
                  rect(mark.x + 8.0f, mark.y + 8.0f, 20.0f, 20.0f),
                  col_hex(0xFFFFFF, 0.96f));
        font_text_weight(a->g, a->font,
                         rect(sb.x + 66.0f, sb.y + 28.0f, 150.0f, 26.0f),
                         16.0f, col_mix(TH.text, TH.accent, h * 0.25f), 0,
                         "Lite-Music", 0.34f);
        font_text(a->g, a->font,
                  rect(sb.x + 66.0f, sb.y + 51.0f, 150.0f, 18.0f), 10.5f,
                  TH.text_faint, 0, "Feel the Music");
        if (ui_pressed(&a->ui, 1010,
                       rect(sb.x + 10.0f, sb.y + 22.0f, sb.w - 20.0f, 52.0f),
                       true)) {
            app_nav(a, PAGE_HOME);
        }
    }

    y = sb.y + 98.0f;
    {
        float x = sb.x + 12.0f;
        float w = sb.w - 24.0f;
        float step = 39.0f;
        if (nav_item(a, 1001, rect(x, y, w, 35.0f), ICO_HOME, "Home",
                     a->page == PAGE_HOME, 0)) {
            app_nav(a, PAGE_HOME);
        }
        if (nav_item(a, 1002, rect(x, y + step, w, 35.0f), ICO_SEARCH,
                     "Search", a->page == PAGE_SEARCH, 0)) {
            app_nav(a, PAGE_SEARCH);
        }
        if (nav_item(a, 1003, rect(x, y + step * 2.0f, w, 35.0f),
                     ICO_LIBRARY, "Library",
                     a->page == PAGE_LIBRARY && a->library_tab == 0, 0)) {
            a->library_tab = 0;
            app_nav(a, PAGE_LIBRARY);
        }
        if (nav_item(a, 1005, rect(x, y + step * 3.0f, w, 35.0f),
                     ICO_HEART_FILL, "Liked Songs",
                     a->page == PAGE_LIBRARY && a->library_tab == 1,
                     m->favorite_count)) {
            a->library_tab = 1;
            app_nav(a, PAGE_LIBRARY);
        }
        if (nav_item(a, 1006, rect(x, y + step * 4.0f, w, 35.0f), ICO_CLOCK,
                     "Recently Played",
                     a->page == PAGE_LIBRARY && a->library_tab == 2, 0)) {
            a->library_tab = 2;
            app_nav(a, PAGE_LIBRARY);
        }
        if (nav_item(a, 1007, rect(x, y + step * 5.0f, w, 35.0f),
                     ICO_PLAYLIST, "Playlists",
                     a->page == PAGE_LIBRARY && a->library_tab == 3, 0)) {
            a->library_tab = 3;
            a->library_playlist = -1;
            app_nav(a, PAGE_LIBRARY);
        }
        y += step * 6.0f + 12.0f;
    }

    /* Plugins: keep the list short so playlists stay visible. */
    {
        Plugins *p = &a->plugins;
        int shown = p->button_count < 2 ? p->button_count : 2;
        if (shown > 0) {
            font_text_weight(a->g, a->font,
                             rect(sb.x + 20.0f, y, sb.w - 40.0f, 18.0f),
                             10.0f, TH.text_faint, 0, "PLUGINS", 0.12f);
            y += 22.0f;
            for (i = 0; i < shown; i++) {
                const PluginButton *b = &p->buttons[i];
                LRect row = rect(sb.x + 12.0f, y, sb.w - 24.0f, 34.0f);
                bool hot = ui_hot(&a->ui, row);
                bool active = a->plugin_panel_open &&
                              a->plugin_panel_plugin == b->plugin &&
                              a->plugin_panel_button == b->index;
                float h = ui_anim(&a->ui, 1200 + i, hot, 16.0f);
                Col ink = active ? TH.accent
                                 : col_mix(TH.text_mute, TH.text, h);
                if (active || h > 0.01f) {
                    gfx_rect(a->g, row, 10.0f,
                             active ? TH.accent_soft
                                    : col_hex(0xFFFFFF, 0.05f * h));
                }
                icon_draw(a->g, &a->icons, plugins_icon(b->icon),
                          rect(row.x + 13.0f, row.y + (row.h - 16.0f) * 0.5f,
                               16.0f, 16.0f),
                          ink);
                font_text_weight(a->g, a->font,
                                 rect(row.x + 40.0f, row.y, row.w - 64.0f,
                                      row.h),
                                 12.0f,
                                 active ? TH.text
                                        : col_mix(TH.text_dim, TH.text, h),
                                 0, b->label, active ? 0.16f : 0.0f);
                icon_draw(a->g, &a->icons, ICO_CHEVRON_RIGHT,
                          rect(row.x + row.w - 22.0f,
                               row.y + (row.h - 12.0f) * 0.5f, 12.0f, 12.0f),
                          active ? TH.accent
                                 : col_mix(TH.text_faint, TH.text, h));
                if (ui_pressed(&a->ui, 1200 + i, row, true)) {
                    plugins_open_button(p, a, i);
                }
                y += 36.0f;
            }
            y += 10.0f;
        }
    }

    /* Your playlists */
    {
        LRect add = rect(sb.x + sb.w - 38.0f, y - 2.0f, 24.0f, 24.0f);
        bool hot = ui_hot(&a->ui, add);
        float h = ui_anim(&a->ui, 1060, hot, 16.0f);
        font_text_weight(a->g, a->font,
                         rect(sb.x + 20.0f, y, sb.w - 64.0f, 20.0f), 10.0f,
                         TH.text_faint, 0, "YOUR PLAYLISTS", 0.12f);
        gfx_rect(a->g, add, 8.0f, col_hex(0xFFFFFF, 0.05f + 0.07f * h));
        gfx_border(a->g, add, 8.0f, 1.0f, col_alpha(TH.stroke_hi, 0.6f));
        icon_draw(a->g, &a->icons, ICO_PLUS,
                  rect(add.x + 5.0f, add.y + 5.0f, 14.0f, 14.0f),
                  col_mix(TH.text_mute, TH.text, h));
        if (ui_pressed(&a->ui, 1060, add, true)) {
            int idx = model_create_playlist(m, NULL);
            if (idx >= 0) {
                a->library_tab = 3;
                a->library_playlist = idx;
                app_nav(a, PAGE_LIBRARY);
                app_toast(a, "New playlist created");
            } else {
                app_toast(a, "Playlist limit reached");
            }
        }
        y += 28.0f;
        playlist_rows = m->playlist_count;
        while (playlist_rows > 0 &&
               y + (float)playlist_rows * 46.0f > settings_y - 8.0f) {
            playlist_rows--;
        }
        if (m->playlist_count == 0) {
            font_text(a->g, a->font,
                      rect(sb.x + 20.0f, y, sb.w - 40.0f, 36.0f), 11.0f,
                      TH.text_faint, 0,
                      "Tap + to make a playlist.");
        }
        for (i = 0; i < playlist_rows; i++) {
            Playlist *p = &m->playlists[i];
            LRect row = rect(sb.x + 12.0f, y, sb.w - 24.0f, 42.0f);
            bool hot = ui_hot(&a->ui, row);
            bool active = a->page == PAGE_LIBRARY && a->library_tab == 3 &&
                          a->library_playlist == i;
            float h = ui_anim(&a->ui, 1100 + i, hot, 16.0f);
            char sub[32];
            if (hot || active) {
                gfx_rect(a->g, row, 10.0f,
                         active ? col_alpha(TH.accent, 0.14f)
                                : col_hex(0xFFFFFF, 0.05f * h));
            }
            playlist_thumb(a, rect(row.x + 7.0f, row.y + 5.0f, 32.0f, 32.0f),
                           p, 7.0f);
            snprintf(sub, sizeof(sub), "%d song%s", p->track_count,
                     p->track_count == 1 ? "" : "s");
            font_text_weight(a->g, a->font,
                             rect(row.x + 48.0f, row.y + 3.0f,
                                  row.w - 56.0f, 18.0f),
                             12.0f, active ? TH.text : col_mix(TH.text_dim, TH.text, h),
                             0, p->name, active ? 0.14f : 0.0f);
            font_text(a->g, a->font,
                      rect(row.x + 48.0f, row.y + 21.0f, row.w - 56.0f, 15.0f),
                      10.5f, TH.text_faint, 0, sub);
            if (ui_pressed(&a->ui, 1100 + i, row, true)) {
                a->library_tab = 3;
                a->library_playlist = i;
                app_nav(a, PAGE_LIBRARY);
            }
            y += 46.0f;
        }
    }

    if (nav_item(a, 1004,
                 rect(sb.x + 12.0f, settings_y, sb.w - 24.0f, 35.0f),
                 ICO_SETTINGS, "Settings", a->page == PAGE_SETTINGS, 0)) {
        app_nav(a, PAGE_SETTINGS);
    }

    {
        LRect status = rect(sb.x + 20.0f, status_y, sb.w - 40.0f, 20.0f);
        bool live = m->ready && a->ipc.running;
        Col dot = live ? TH.ok : (a->demo ? TH.accent : TH.danger);
        float pulse = 0.6f + 0.4f * sinf(a->time * 2.0f);
        if (m->status == LM_ST_LOADING) {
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

/* ------------------------------------------------------------------ */
/* Top bar: search, settings, profile                                  */
/* ------------------------------------------------------------------ */

static void top_bar(App *a)
{
    LRect c = a->content;
    Ui *ui = &a->ui;
    float y = c.y + 20.0f;
    float field_w = minf(440.0f, c.w - 160.0f);
    LRect field = rect(c.x, y, field_w, 42.0f);
    char before[sizeof(a->search.text)];
    bool enter;

    /* The search field lives on the Search page only. Home stays calm. */
    if (a->page == PAGE_SEARCH) {
        if (a->focus_search) {
            a->search.focused = true;
            a->focus_search = false;
        }
        lm_copy(before, sizeof(before), a->search.text);
        enter = ui_textfield(&a->ctx, 4001, field, &a->search,
                             "Search songs, artists, albums...", ICO_SEARCH);
        if (enter && a->search.len > 0) {
            model_search(&a->model, &a->ipc, a->search.text);
            lm_copy(a->last_query, sizeof(a->last_query), a->search.text);
            a->search_pending = false;
        }
        if (strcmp(before, a->search.text) != 0) {
            a->search_pending = true;
            a->search_at = a->time + 0.35;
        }
        if (a->search.len > 0) {
            if (ui_icon_button_rect(&a->ctx, 4002,
                                    rect(field.x + field.w - 36.0f,
                                         field.y + 6.0f, 30.0f, 30.0f),
                                    ICO_CLOSE, 14.0f, TH.text_faint, TH.text,
                                    false)) {
                a->search.text[0] = '\0';
                a->search.len = 0;
                a->search.caret = 0;
                a->search.focused = true;
                a->model.search_id++;
                a->model.result_count = 0;
                a->model.searching = false;
                a->last_query[0] = '\0';
                a->search_pending = false;
            }
        } else if (!a->search.focused) {
            LRect hint = rect(field.x + field.w - 50.0f, field.y + 11.0f,
                              38.0f, 20.0f);
            gfx_rect(a->g, hint, 6.0f, col_hex(0xFFFFFF, 0.055f));
            gfx_border(a->g, hint, 6.0f, 1.0f, col_alpha(TH.stroke_hi, 0.5f));
            font_text(a->g, a->font, hint, 10.0f, TH.text_faint, 1,
                      "\xE2\x8C\x98K");
        }
    }

    /* Right: settings gear and profile avatar. */
    {
        LRect gear = rect(c.x + c.w - 86.0f, y + 3.0f, 36.0f, 36.0f);
        LRect avatar = rect(c.x + c.w - 40.0f, y + 3.0f, 36.0f, 36.0f);
        bool ghot = ui_hot(ui, gear);
        float gh = ui_anim(ui, 1301, ghot, 16.0f);
        if (a->page == PAGE_SETTINGS || gh > 0.01f) {
            gfx_rect(a->g, gear, 11.0f,
                     a->page == PAGE_SETTINGS
                         ? col_alpha(TH.accent, 0.16f)
                         : col_hex(0xFFFFFF, 0.06f * gh));
        }
        icon_draw(a->g, &a->icons, ICO_SETTINGS,
                  rect(gear.x + 9.0f, gear.y + 9.0f, 18.0f, 18.0f),
                  a->page == PAGE_SETTINGS
                      ? TH.accent
                      : col_mix(TH.text_mute, TH.text, gh));
        if (ui_pressed(ui, 1301, gear, true)) {
            a->profile_open = false;
            app_nav(a, PAGE_SETTINGS);
        }

        {
            bool ahot = ui_hot(ui, avatar);
            float ah = ui_anim(ui, 1302, ahot, 16.0f);
            LRect ring = avatar;
            gfx_rect(a->g, ring, 18.0f,
                     col_mix(col_mix(TH.accent_dim, TH.panel_hi, 0.35f),
                             TH.accent, 0.25f + ah * 0.35f));
            gfx_border(a->g, ring, 18.0f, 1.5f,
                       a->profile_open ? TH.accent
                                       : col_alpha(TH.stroke_hi, 0.9f));
            icon_draw(a->g, &a->icons, ICO_USER,
                      rect(avatar.x + 8.0f, avatar.y + 8.0f, 20.0f, 20.0f),
                      col_hex(0xFFFFFF, 0.95f));
            if (ui_pressed(ui, 1302, avatar, true)) {
                a->profile_open = !a->profile_open;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Bottom player bar                                                   */
/* ------------------------------------------------------------------ */

static void player_bar(App *a)
{
    LRect p = a->player;
    Model *m = &a->model;
    Ui *ui = &a->ui;
    float cx = p.x + p.w * 0.5f;
    float cy = p.y + 33.0f;
    bool playing = m->status == LM_ST_PLAYING;
    bool available = m->has_current;
    int64_t dur = m->duration_ms > 0 ? m->duration_ms : 1;
    int64_t pos = model_position(m);

    if (pos < 0) {
        pos = 0;
    }
    if (pos > dur) {
        pos = dur;
    }

    /* Frosted full-width bar with a soft top edge. */
    gfx_shadow(a->g, rect(p.x, p.y - 6.0f, p.w, p.h), 16.0f, 18.0f, -2.0f,
               col_alpha(TH.shadow, TH.shadow.a * 0.5f));
    gfx_rect4(a->g, p, 16.0f, 16.0f, 0.0f, 0.0f,
              theme_fill(TH.panel_solid, 0.86f));
    gfx_rect(a->g, rect(p.x + 14.0f, p.y + 0.5f, p.w - 28.0f, 1.0f), 0.5f,
             col_alpha(TH.stroke_hi, 0.6f));

    /* left: artwork, title, artist, like */
    if (available) {
        draw_cover(a, rect(p.x + 22.0f, p.y + 17.0f, 54.0f, 54.0f),
                   &m->current, 10.0f);
        {
            LRect title = rect(p.x + 90.0f, p.y + 21.0f, 190.0f, 20.0f);
            bool hot = ui_hot(ui, title);
            font_text_weight(a->g, a->font, title, 13.5f,
                             hot ? TH.accent : TH.text, 0, m->current.title,
                             0.2f);
            font_text(a->g, a->font,
                      rect(p.x + 90.0f, p.y + 41.0f, 190.0f, 18.0f), 11.5f,
                      TH.text_mute, 0, m->current.artists);
            if (ui_pressed(ui, 3010,
                           rect(p.x + 82.0f, p.y + 14.0f, 204.0f, 58.0f),
                           true)) {
                a->now_open = true;
                a->now_anim = 0.0f;
            }
        }
        if (p.w > 820.0f) {
            LRect heart = rect(p.x + 298.0f, p.y + 28.0f, 34.0f, 34.0f);
            bool fav = model_is_favorite(m, m->current.video_id);
            if (ui_icon_button_rect(&a->ctx, 3011, heart,
                                    fav ? ICO_HEART_FILL : ICO_HEART, 17.0f,
                                    col_alpha(TH.text, fav ? 1.0f : 0.42f),
                                    TH.text, fav)) {
                model_favorite(m, &m->current);
            }
        }
    } else {
        draw_cover(a, rect(p.x + 22.0f, p.y + 17.0f, 54.0f, 54.0f), NULL,
                   10.0f);
        font_text_weight(a->g, a->font,
                         rect(p.x + 90.0f, p.y + 23.0f, 200.0f, 20.0f), 13.5f,
                         TH.text_dim, 0, "Nothing playing", 0.14f);
        font_text(a->g, a->font,
                  rect(p.x + 90.0f, p.y + 43.0f, 200.0f, 18.0f), 11.5f,
                  TH.text_faint, 0, "Pick a song to begin");
    }

    /* centre: shuffle, previous, play, next, repeat */
    {
        bool shuffle_on = a->shuffle_on;
        if (ui_icon_button_rect(&a->ctx, 3025,
                                rect(cx - 128.0f, cy - 18.0f, 36.0f, 36.0f),
                                ICO_SHUFFLE, 17.0f,
                                shuffle_on ? TH.accent : TH.text_mute,
                                TH.text, shuffle_on)) {
            app_toggle_shuffle(a);
        }
        if (ui_icon_button_rect(&a->ctx, 3020,
                                rect(cx - 76.0f, cy - 19.0f, 38.0f, 38.0f),
                                ICO_PREV, 18.0f,
                                available ? TH.text_dim : TH.text_faint,
                                available ? TH.text : TH.text_faint, false)) {
            app_prev(a);
        }
        {
            LRect pb = rect(cx - 22.0f, cy - 22.0f, 44.0f, 44.0f);
            bool hot = ui_hot(ui, pb);
            float h = ui_anim(ui, 3003, hot, 18.0f);
            Col fill = col_mix(TH.text, TH.accent, 0.08f + h * 0.22f);
            if (!available) {
                fill = col_alpha(TH.text_faint, 0.5f);
            } else if (hot) {
                gfx_shadow(a->g, pb, 22.0f, 12.0f, 3.0f,
                           col_alpha(TH.shadow, TH.shadow.a * 0.55f));
            }
            gfx_rect(a->g, pb, 22.0f, fill);
            icon_draw(a->g, &a->icons, playing ? ICO_PAUSE : ICO_PLAY,
                      rect(pb.x + 11.5f, pb.y + 11.5f, 21.0f, 21.0f),
                      available ? TH.ink : TH.text_faint);
            if (ui_pressed(ui, 3021, pb, available)) {
                model_toggle(m, &a->ipc);
            }
        }
        if (ui_icon_button_rect(&a->ctx, 3022,
                                rect(cx + 38.0f, cy - 19.0f, 38.0f, 38.0f),
                                ICO_NEXT, 18.0f,
                                available ? TH.text_dim : TH.text_faint,
                                available ? TH.text : TH.text_faint, false)) {
            app_next(a);
        }
        {
            LRect rep = rect(cx + 92.0f, cy - 18.0f, 36.0f, 36.0f);
            bool rep_on = a->repeat_mode > 0;
            if (ui_icon_button_rect(&a->ctx, 3026, rep, ICO_REPEAT, 17.0f,
                                    rep_on ? TH.accent : TH.text_mute,
                                    TH.text, rep_on)) {
                app_cycle_repeat(a);
            }
            if (a->repeat_mode == 2) {
                LRect dot = rect(rep.x + 22.0f, rep.y + 2.0f, 13.0f, 13.0f);
                gfx_rect(a->g, dot, 6.5f, TH.accent);
                font_text_weight(a->g, a->font, dot, 8.5f, TH.ink, 1, "1",
                                 0.2f);
            }
        }
    }

    /* centre bottom: time + progress */
    {
        float bw = minf(430.0f, p.w * 0.40f);
        float x0 = cx - bw * 0.5f;
        float bar_x = x0 + 46.0f;
        float bar_w = bw - 92.0f;
        LRect line = rect(bar_x, p.y + 62.0f, bar_w, 4.0f);
        LRect hit = rect(bar_x - 6.0f, line.y - 10.0f, bar_w + 12.0f, 24.0f);
        bool hot = ui_hot(ui, hit);
        float h = ui_anim(ui, 3001, hot || a->seek_drag, 18.0f);
        float progress = (float)pos / (float)dur;
        char t1[16], t2[16];

        if (a->seek_drag) {
            progress = a->seek_t;
        }
        gfx_rect(a->g, line, 2.0f, col_alpha(TH.stroke_hi, 0.85f));
        if (progress > 0.001f) {
            gfx_rect(a->g, rect(line.x, line.y, line.w * progress, line.h),
                     2.0f, col_mix(TH.accent, TH.text, 0.12f));
        }
        {
            LRect knob = rect(line.x + line.w * progress - 5.0f - h,
                              line.y + line.h * 0.5f - 5.0f - h, 10.0f + h * 2.0f,
                              10.0f + h * 2.0f);
            gfx_rect(a->g, knob, 5.0f + h, col_hex(0xFFFFFF, 0.96f));
        }
        lm_time(a->seek_drag ? (int64_t)(a->seek_t * dur) : pos, t1,
                sizeof(t1));
        lm_time(m->duration_ms, t2, sizeof(t2));
        font_text(a->g, a->font, rect(x0, p.y + 56.0f, 42.0f, 16.0f), 10.5f,
                  TH.text_mute, 0, available ? t1 : "0:00");
        font_text(a->g, a->font, rect(x0 + bw - 42.0f, p.y + 56.0f, 42.0f,
                                      16.0f),
                  10.5f, TH.text_mute, 2, available ? t2 : "0:00");
        if (hot && ui->pressed_now && available) {
            a->seek_drag = true;
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
        }
        if (a->seek_drag) {
            a->seek_t = clampf((ui->mouse.x - line.x) / line.w, 0.0f, 1.0f);
        }
        if (ui->released && a->seek_drag) {
            int64_t target =
                (int64_t)(clampf(a->seek_t, 0.0f, 1.0f) * (double)dur);
            a->seek_drag = false;
            model_seek(m, &a->ipc, target);
        }
    }

    /* right: volume and queue */
    {
        float rx = p.x + p.w - 22.0f;
        LRect queue = rect(rx - 36.0f, cy - 18.0f, 36.0f, 36.0f);
        bool muted = m->volume <= 0;

        if (ui_icon_button_rect(&a->ctx, 3030, queue, ICO_QUEUE, 18.0f,
                                a->queue_open ? TH.accent : TH.text_mute,
                                TH.text, a->queue_open)) {
            a->queue_open = !a->queue_open;
        }
        if (p.w > 780.0f) {
            LRect vol = rect(rx - 36.0f - 100.0f - 36.0f, cy - 18.0f, 36.0f,
                             36.0f);
            LRect slider = rect(rx - 36.0f - 100.0f, cy - 8.0f, 88.0f, 16.0f);
            if (ui_icon_button_rect(&a->ctx, 3035, vol,
                                    muted ? ICO_VOLUME_MUTE : ICO_VOLUME,
                                    17.0f, TH.text_mute, TH.text, false)) {
                model_volume(m, &a->ipc, muted ? 70 : 0);
            }
            {
                float v = (float)m->volume;
                if (ui_slider(&a->ctx, 3032, slider, &v, 0.0f, 100.0f,
                              col_alpha(TH.accent, 0.95f))) {
                    model_volume(m, &a->ipc, (int)(v + 0.5f));
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Profile popover                                                     */
/* ------------------------------------------------------------------ */

static void profile_menu(App *a)
{
    Ui *ui = &a->ui;
    LRect c = a->content;
    LRect panel = rect(c.x + c.w - 244.0f, c.y + 70.0f, 228.0f, 196.0f);
    LRect avatar = rect(c.x + c.w - 40.0f, c.y + 23.0f, 36.0f, 36.0f);
    const char *user = getenv("USER");
    char name[80];
    int i;

    if (ui->key_count > 0) {
        for (i = 0; i < ui->key_count; i++) {
            if (ui->key[i] == 256) {
                a->profile_open = false;
                return;
            }
        }
    }
    if (ui->pressed_now && !ui_hot(ui, panel) && !ui_hot(ui, avatar)) {
        a->profile_open = false;
        return;
    }

    gfx_shadow(a->g, panel, 16.0f, 22.0f, 8.0f,
               col_alpha(TH.shadow, TH.shadow.a * 0.9f));
    gfx_rect(a->g, panel, 16.0f, theme_fill(TH.panel_solid, 0.98f));
    gfx_border(a->g, panel, 16.0f, 1.0f, col_alpha(TH.stroke_hi, 0.85f));

    if (user != NULL && user[0] != '\0') {
        snprintf(name, sizeof(name), "%s", user);
    } else {
        lm_copy(name, sizeof(name), "Listener");
    }
    gfx_rect(a->g, rect(panel.x + 16.0f, panel.y + 16.0f, 38.0f, 38.0f),
             19.0f, col_mix(TH.accent_dim, TH.panel_hi, 0.25f));
    icon_draw(a->g, &a->icons, ICO_USER,
              rect(panel.x + 25.0f, panel.y + 25.0f, 20.0f, 20.0f),
              col_hex(0xFFFFFF, 0.95f));
    font_text_weight(a->g, a->font,
                     rect(panel.x + 64.0f, panel.y + 15.0f, panel.w - 80.0f,
                          20.0f),
                     13.0f, TH.text, 0, name, 0.16f);
    font_text(a->g, a->font,
              rect(panel.x + 64.0f, panel.y + 35.0f, panel.w - 80.0f, 16.0f),
              10.5f, TH.text_faint, 0,
              a->model.ready ? "Local profile" : "Connecting...");
    gfx_rect(a->g, rect(panel.x + 14.0f, panel.y + 64.0f, panel.w - 28.0f,
                        1.0f),
             0.5f, col_alpha(TH.stroke_hi, 0.7f));

    {
        static const char *labels[] = {"Settings", "Command palette",
                                       "Switch theme", "Open queue"};
        int count = 4;
        for (i = 0; i < count; i++) {
            LRect row = rect(panel.x + 8.0f, panel.y + 72.0f + (float)i * 30.0f,
                             panel.w - 16.0f, 28.0f);
            bool hot = ui_hot(ui, row);
            if (hot) {
                gfx_rect(a->g, row, 8.0f, col_hex(0xFFFFFF, 0.06f));
            }
            font_text(a->g, a->font,
                      rect(row.x + 12.0f, row.y, row.w - 24.0f, row.h), 12.5f,
                      hot ? TH.text : TH.text_dim, 0, labels[i]);
            if (i == 2) {
                font_text(a->g, a->font,
                          rect(row.x, row.y, row.w - 12.0f, row.h), 10.5f,
                          TH.text_faint, 2, theme_name(theme_preset()));
            }
            if (ui_pressed(ui, 1310 + i, row, true)) {
                a->profile_open = false;
                if (i == 0) {
                    app_nav(a, PAGE_SETTINGS);
                } else if (i == 1) {
                    app_open_palette(a);
                } else if (i == 2) {
                    theme_next();
                    app_toast(a, theme_name(theme_preset()));
                } else {
                    a->queue_open = !a->queue_open;
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Add-to-playlist sheet                                               */
/* ------------------------------------------------------------------ */

static void playlist_picker(App *a)
{
    Model *m = &a->model;
    Ui *ui = &a->ui;
    int rows = m->playlist_count < 6 ? m->playlist_count : 6;
    float pw = minf(380.0f, (float)a->w - 80.0f);
    float ph = 118.0f + (float)rows * 44.0f + 54.0f;
    LRect panel = rect(((float)a->w - pw) * 0.5f,
                       ((float)a->h - ph) * 0.5f, pw, ph);
    int i;

    if (ui->key_count > 0) {
        for (i = 0; i < ui->key_count; i++) {
            if (ui->key[i] == 256) {
                a->playlist_pick_open = false;
                return;
            }
        }
    }
    if (ui->pressed_now && ui->down &&
        !(ui->mouse.x >= panel.x && ui->mouse.x < panel.x + panel.w &&
          ui->mouse.y >= panel.y && ui->mouse.y < panel.y + panel.h)) {
        a->playlist_pick_open = false;
        return;
    }

    gfx_rect(a->g, rect(0.0f, 0.0f, (float)a->w, (float)a->h), 0.0f,
             col_rgba(0.0f, 0.0f, 0.0f, 0.48f));
    gfx_shadow(a->g, panel, 20.0f, 26.0f, 10.0f, TH.shadow);
    gfx_rect(a->g, panel, 20.0f, theme_fill(TH.panel_solid, 0.99f));
    gfx_border(a->g, panel, 20.0f, 1.0f, col_alpha(TH.stroke_hi, 0.9f));

    font_text_weight(a->g, a->font,
                     rect(panel.x + 22.0f, panel.y + 18.0f, panel.w - 72.0f,
                          24.0f),
                     16.0f, TH.text, 0, "Add to playlist", 0.22f);
    font_text(a->g, a->font,
              rect(panel.x + 22.0f, panel.y + 42.0f, panel.w - 40.0f, 18.0f),
              11.0f, TH.text_mute, 0, a->playlist_pick_track.title);
    if (ui_icon_button_rect(&a->ctx, 1451,
                            rect(panel.x + panel.w - 48.0f, panel.y + 16.0f,
                                 32.0f, 32.0f),
                            ICO_CLOSE, 15.0f, TH.text_mute, TH.text, false)) {
        a->playlist_pick_open = false;
        return;
    }

    for (i = 0; i < rows; i++) {
        Playlist *p = &m->playlists[i];
        LRect row = rect(panel.x + 10.0f, panel.y + 72.0f + (float)i * 44.0f,
                         panel.w - 20.0f, 40.0f);
        bool hot = ui_hot(ui, row);
        char sub[40];
        if (hot) {
            gfx_rect(a->g, row, 10.0f, col_alpha(TH.accent, 0.12f));
        }
        playlist_thumb(a, rect(row.x + 8.0f, row.y + 5.0f, 30.0f, 30.0f), p,
                       7.0f);
        snprintf(sub, sizeof(sub), "%d song%s", p->track_count,
                 p->track_count == 1 ? "" : "s");
        font_text_weight(a->g, a->font,
                         rect(row.x + 48.0f, row.y + 4.0f, row.w - 60.0f,
                              18.0f),
                         12.5f, TH.text, 0, p->name, 0.1f);
        font_text(a->g, a->font,
                  rect(row.x + 48.0f, row.y + 21.0f, row.w - 60.0f, 14.0f),
                  10.5f, TH.text_faint, 0, sub);
        if (ui_pressed(ui, 1400 + i, row, true)) {
            Track t = a->playlist_pick_track;
            bool added = model_playlist_add(m, i, &t);
            char msg[128];
            snprintf(msg, sizeof(msg), added ? "Added to %s"
                                             : "Already in %s",
                     p->name);
            app_toast(a, msg);
            a->playlist_pick_open = false;
            return;
        }
    }

    {
        LRect row = rect(panel.x + 10.0f, panel.y + 72.0f +
                                             (float)rows * 44.0f + 8.0f,
                         panel.w - 20.0f, 40.0f);
        bool hot = ui_hot(ui, row);
        if (hot) {
            gfx_rect(a->g, row, 10.0f, col_hex(0xFFFFFF, 0.06f));
        }
        gfx_rect(a->g, rect(row.x + 8.0f, row.y + 5.0f, 30.0f, 30.0f), 9.0f,
                 col_alpha(TH.accent, 0.16f));
        icon_draw(a->g, &a->icons, ICO_PLUS,
                  rect(row.x + 16.0f, row.y + 13.0f, 14.0f, 14.0f), TH.accent);
        font_text_weight(a->g, a->font,
                         rect(row.x + 48.0f, row.y, row.w - 60.0f, row.h),
                         12.5f, TH.text, 0, "New playlist", 0.1f);
        if (ui_pressed(ui, 1450, row, true)) {
            int idx = model_create_playlist(m, NULL);
            Track t = a->playlist_pick_track;
            if (idx >= 0) {
                char msg[128];
                model_playlist_add(m, idx, &t);
                a->library_playlist = idx;
                snprintf(msg, sizeof(msg), "Added to %s",
                         m->playlists[idx].name);
                app_toast(a, msg);
            } else {
                app_toast(a, "Playlist limit reached");
            }
            a->playlist_pick_open = false;
        }
    }
    (void)ui;
}

/* ------------------------------------------------------------------ */

void view_shell(App *a)
{
    float t;
    Page page = a->page;
    bool palette = a->palette_open;
    bool plugin_panel = a->plugin_panel_open;
    bool picker = a->playlist_pick_open;

    t = ease_out_cubic(clampf(a->page_anim, 0.0f, 1.0f));
    a->content.y += (1.0f - t) * 10.0f;

    /* A modal sheet draws over the page. Background widgets go quiet while
     * it is open, so one click cannot hit both the sheet and the page. */
    a->ui.blocked = palette || plugin_panel || picker;
    if (a->now_open && a->now_anim > 0.999f) {
        /* The full Now Playing room covers the whole window. Skip the page
         * and bars under it, so the frame draws one screen, not two. */
        view_player(a);
    } else {
        sidebar(a);
        top_bar(a);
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
    }
    if (a->queue_open) {
        view_queue(a);
    }

    if (a->toast[0] != '\0' && a->time - a->toast_time < 2.6) {
        float k = 1.0f - clampf((float)(a->time - a->toast_time - 2.1) / 0.5f,
                                0.0f, 1.0f);
        float w = ui_measure(&a->ctx, 12.5f, a->toast) + 42.0f;
        LRect box = rect(a->w * 0.5f - w * 0.5f, a->player.y - 52.0f, w, 36.0f);
        gfx_rect(a->g, box, 18.0f, theme_fill(TH.panel_solid, 0.95f * k));
        gfx_border(a->g, box, 18.0f, 1.0f, col_alpha(TH.stroke_hi, k));
        font_text(a->g, a->font, box, 12.5f, col_alpha(TH.text, k), 1,
                  a->toast);
    }

    a->ui.blocked = false;
    if (plugin_panel) {
        view_plugin_panel(a);
    }
    if (palette) {
        view_palette(a);
    }
    if (picker) {
        playlist_picker(a);
    }
    if (a->profile_open) {
        profile_menu(a);
    }
}
