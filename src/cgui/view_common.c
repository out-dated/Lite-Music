#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void app_toast(App *a, const char *text)
{
    lm_copy(a->toast, sizeof(a->toast), text);
    a->toast_time = a->time;
}

void app_open_palette(App *a)
{
    if (a->palette_open) {
        return;
    }
    a->palette_open = true;
    a->palette_anim = 0.0f;
    a->palette_sel = 0;
    a->palette_query.text[0] = '\0';
    a->palette_query.len = 0;
    a->palette_query.caret = 0;
    a->palette_query.scroll = 0.0f;
    a->palette_query.focused = true;
    a->scroll_palette.y = 0.0f;
    a->scroll_palette.target = 0.0f;
    a->scroll_palette.content_h = 0.0f;
    a->search.focused = false;
    a->discord_id.focused = false;
    a->ui.focus = 9001;
}


void app_nav(App *a, Page page)
{
    if (a->page == page) {
        return;
    }
    a->page_prev = a->page;
    a->page = page;
    a->page_anim = 0.0f;
    if (page == PAGE_SEARCH) {
        a->focus_search = true;
    }
}

void app_play_track(App *a, const Track *t)
{
    if (t == NULL || t->video_id[0] == '\0') {
        return;
    }
    if (a->model.has_current &&
        strcmp(a->model.current.video_id, t->video_id) == 0) {
        model_toggle(&a->model, &a->ipc);
        return;
    }
    model_play(&a->model, &a->ipc, t);
}

/* Play a random song that is not the current one. Prefer the feed, then
 * favorites, then history. */
void app_shuffle(App *a)
{
    Model *m = &a->model;
    const Track *list = NULL;
    int count = 0;
    const Track *pick = NULL;
    unsigned int seed;
    int start;
    int k;

    if (m->feed_count > 0) {
        list = m->feed;
        count = m->feed_count;
    } else if (m->favorite_count > 0) {
        list = m->favorites;
        count = m->favorite_count;
    } else if (m->history_count > 0) {
        list = m->history;
        count = m->history_count;
    }
    if (count == 0 || list == NULL) {
        app_toast(a, "Nothing to shuffle yet. Search for a song.");
        return;
    }
    seed = (unsigned int)time(NULL) ^ (unsigned int)(a->time * 1000.0f);
    start = (int)(seed % (unsigned int)count);
    for (k = 0; k < count; k++) {
        int i = (start + k) % count;
        if (!m->has_current ||
            strcmp(list[i].video_id, m->current.video_id) != 0) {
            pick = &list[i];
            break;
        }
    }
    if (pick != NULL) {
        Track copy = *pick;
        app_play_track(a, &copy);
        app_toast(a, "Shuffle: playing a random song");
    }
}

void app_toggle_shuffle(App *a)
{
    a->shuffle_on = !a->shuffle_on;
    app_toast(a, a->shuffle_on ? "Shuffle on" : "Shuffle off");
}

void app_next(App *a)
{
    Model *m = &a->model;

    if (a->shuffle_on) {
        const Track *list = NULL;
        int count = 0;
        unsigned int seed;
        int start;
        int k;
        if (m->queue_len > 1) {
            list = m->queue;
            count = m->queue_len;
        } else if (m->feed_count > 1) {
            list = m->feed;
            count = m->feed_count;
        }
        if (count > 1) {
            seed = (unsigned int)time(NULL) ^
                   (unsigned int)(a->time * 1000.0f) ^
                   (unsigned int)(rand() & 0xffff);
            start = (int)(seed % (unsigned int)count);
            for (k = 0; k < count; k++) {
                int i = (start + k) % count;
                if (!m->has_current ||
                    strcmp(list[i].video_id, m->current.video_id) != 0) {
                    Track copy = list[i];
                    app_play_track(a, &copy);
                    return;
                }
            }
        }
    }
    if (a->repeat_mode == 1 && m->queue_len > 0 &&
        m->index >= m->queue_len - 1) {
        model_play_index(m, &a->ipc, 0);
        return;
    }
    model_next(m, &a->ipc);
}

void app_prev(App *a)
{
    model_prev(&a->model, &a->ipc);
}

void app_cycle_repeat(App *a)
{
    a->repeat_mode = (a->repeat_mode + 1) % 3;
    if (a->repeat_mode == 0) {
        app_toast(a, "Repeat off");
    } else if (a->repeat_mode == 1) {
        app_toast(a, "Repeat all");
    } else {
        app_toast(a, "Repeat one");
    }
}

void app_add_to_playlist_prompt(App *a, const Track *t)
{
    if (t == NULL || t->video_id[0] == '\0') {
        app_toast(a, "Play a song first");
        return;
    }
    a->playlist_pick_track = *t;
    a->playlist_pick_open = true;
    a->profile_open = false;
}

/* Open the full player on its lyrics panel, or close the panel when it is
 * already in view. The lyrics button always shows a visible result. */
void app_lyrics(App *a)
{
    if (!a->model.has_current) {
        app_toast(a, "Nothing is playing yet");
        return;
    }
    if (!a->now_open || !a->lyrics_open) {
        a->now_open = true;
        a->now_anim = 0.0f;
        a->lyrics_open = true;
    } else {
        a->lyrics_open = false;
    }
}

static char cover_initial(const Track *t)
{
    const char *p;
    if (t == NULL) {
        return '\0';
    }
    p = t->title;
    while (*p != '\0' && !((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                           (*p >= '0' && *p <= '9'))) {
        p++;
    }
    if (*p >= 'a' && *p <= 'z') {
        return (char)(*p - 'a' + 'A');
    }
    return *p;
}

void draw_cover(App *a, LRect r, const Track *t, float radius)
{
    unsigned int tex = t != NULL ? thumb_for(&a->thumbs, t) : 0;
    float tone = thumb_placeholder_tone(t != NULL ? t->video_id : "");

    if (tex != 0) {
        gfx_image(a->g, tex, r, radius, true,
                  col_rgba(255.0f, 255.0f, 255.0f, 1.0f));
        gfx_border(a->g, r, radius, 1.0f, col_hex(0xFFFFFF, 0.10f));
        return;
    }
    {
        /* A cover that is still loading, or one that could not be fetched,
         * gets a clean colour tile with the song's first letter instead of
         * the old note-card placeholder. The feed itself hides cards until
         * their real cover is ready. */
        Col top = col_mix(TH.bg_ambient, TH.accent_dim, 0.35f + tone * 0.55f);
        Col bottom = col_mix(TH.bg_bottom, TH.accent_dim, 0.15f + tone * 0.35f);
        char initial = cover_initial(t);

        gfx_rect4(a->g, r, radius, radius, radius * 0.7f, radius * 0.7f, top);
        gfx_rect4(a->g, rect(r.x, r.y + r.h * 0.42f, r.w, r.h * 0.58f),
                  radius * 0.66f, radius * 0.66f, radius, radius, bottom);
        if (initial != '\0' && r.w >= 28.0f) {
            char one[2];
            one[0] = initial;
            one[1] = '\0';
            font_text_weight(a->g, a->font, r, r.w * 0.42f,
                             col_hex(0xFFFFFF, 0.80f), 1, one, 0.6f);
        } else {
            icon_draw(a->g, &a->icons, ICO_DISC,
                      rect(r.x + r.w * 0.32f, r.y + r.h * 0.32f, r.w * 0.36f,
                           r.h * 0.36f),
                      col_hex(0xFFFFFF, 0.22f));
        }
        gfx_border(a->g, r, radius, 1.0f, col_hex(0xFFFFFF, 0.09f));
    }
}

static const char *fmt_duration(int64_t ms, char *buf, size_t size)
{
    int64_t sec = ms > 0 ? ms / 1000 : 0;
    int64_t h = sec / 3600;
    int64_t m = (sec / 60) % 60;
    int64_t s = sec % 60;
    if (h > 0) {
        snprintf(buf, size, "%lld:%02lld:%02lld", (long long)h,
                 (long long)m, (long long)s);
    } else {
        snprintf(buf, size, "%lld:%02lld", (long long)m, (long long)s);
    }
    return buf;
}

RowResult track_row(App *a, int id, LRect r, const Track *t, int number,
                    bool current, bool show_heart, bool show_album)
{
    RowResult out = {false, false, false};
    Ui *ui = &a->ui;
    bool hot = ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 15.0f);
    float x = r.x;
    LRect heart;
    LRect plus;
    bool heart_hot;
    bool plus_hot;
    char dur[32];
    float right = r.x + r.w;

    if (h > 0.01f) {
        gfx_rect(a->g, r, 10.0f,
                 current ? col_alpha(TH.accent, 0.10f)
                         : col_alpha(TH.accent, 0.07f * h));
    }
    if (current) {
        gfx_rect(a->g, rect(r.x, r.y + 8.0f, 2.5f, r.h - 16.0f), 1.2f,
                 TH.accent);
    }
    if (current) {
        ui_equalizer(&a->ctx,
                     rect(x + 8.0f, r.y + r.h * 0.5f - 8.0f, 18.0f, 16.0f),
                     a->model.status == LM_ST_PLAYING, a->time, TH.accent);
    } else if (number > 0) {
        char num[8];
        snprintf(num, sizeof(num), "%d", number);
        font_text(a->g, a->font, rect(x + 4.0f, r.y, 24.0f, r.h), 12.0f,
                  hot ? TH.text_dim : TH.text_faint, 1, num);
    }
    x += 34.0f;
    draw_cover(a, rect(x, r.y + (r.h - 40.0f) * 0.5f, 40.0f, 40.0f), t,
               8.0f);
    x += 52.0f;

    if (show_heart) {
        right -= 128.0f;
    } else {
        right -= 20.0f;
    }
    {
        char dur_buf[32];
        fmt_duration(t->duration_ms, dur_buf, sizeof(dur_buf));
        lm_copy(dur, sizeof(dur), dur_buf);
        font_text(a->g, a->font, rect(right - 56.0f, r.y, 56.0f, r.h), 12.0f,
                  TH.text_mute, 2, dur);
        right -= 66.0f;
    }

    {
        float title_w = right - x;
        Col title_col = current ? TH.accent : TH.text;
        font_text_weight(a->g, a->font, rect(x, r.y + 8.0f, title_w, 20.0f),
                         14.0f, title_col, 0, t->title, current ? 0.2f : 0.1f);
        if (show_album && t->album[0] != '\0') {
            float album_w = minf(190.0f, title_w * 0.34f);
            font_text(a->g, a->font,
                      rect(right - album_w, r.y, album_w, r.h), 12.0f,
                      TH.text_mute, 2, t->album);
            title_w -= album_w + 16.0f;
            font_text_weight(a->g, a->font,
                             rect(x, r.y + 8.0f, title_w, 20.0f), 14.0f,
                             title_col, 0, t->title, current ? 0.2f : 0.1f);
        }
        font_text(a->g, a->font, rect(x, r.y + 27.0f, title_w, 18.0f), 12.0f,
                  TH.text_mute, 0, t->artists);
    }

    heart = rect(r.x + r.w - (show_heart ? 76.0f : 2000.0f), r.y + 10.0f,
                 36.0f, r.h - 20.0f);
    plus = rect(r.x + r.w - (show_heart ? 114.0f : 2000.0f), r.y + 10.0f,
                36.0f, r.h - 20.0f);
    heart_hot = show_heart && ui_hot(ui, heart);
    plus_hot = show_heart && ui_hot(ui, plus);
    if (show_heart) {
        bool fav = model_is_favorite(&a->model, t->video_id);
        if (ui_icon_button_rect(&a->ctx, id + 7, heart,
                                fav ? ICO_HEART_FILL : ICO_HEART, 17.0f,
                                col_alpha(TH.text, heart_hot ? 0.9f : 0.36f),
                                TH.text, fav)) {
            out.heart = true;
        }
        if (ui_icon_button_rect(&a->ctx, id + 6, plus, ICO_PLUS, 17.0f,
                                col_alpha(TH.text, plus_hot ? 0.9f : 0.36f),
                                TH.text, false)) {
            out.add = true;
        }
    }

    if (ui_pressed(ui, id, r, true) && !heart_hot && !plus_hot) {
        out.play = true;
    }
    return out;
}

void section_label(App *a, LRect r, const char *text, const char *action)
{
    font_text_weight(a->g, a->font, r, 15.0f, TH.text, 0, text, 0.18f);
    if (action != NULL) {
        font_text(a->g, a->font, rect(r.x, r.y, r.w, r.h), 12.0f,
                  TH.text_mute, 2, action);
    }
}

void page_heading(App *a, const char *title, const char *subtitle)
{
    LRect c = a->content;
    font_text_weight(a->g, a->font,
                     rect(c.x, c.y + 82.0f, c.w - 120.0f, 42.0f), 30.0f,
                     TH.text, 0, title, 0.38f);
    if (subtitle != NULL) {
        font_text(a->g, a->font,
                  rect(c.x, c.y + 124.0f, c.w - 120.0f, 22.0f), 12.5f,
                  TH.text_mute, 0, subtitle);
    }
}
