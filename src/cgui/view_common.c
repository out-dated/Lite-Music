#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void app_toast(App *a, const char *text)
{
    lm_copy(a->toast, sizeof(a->toast), text);
    a->toast_time = a->time;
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
        Col top = col_mix(TH.bg_ambient, TH.accent_dim, tone * 0.75f);
        Col bottom = col_mix(TH.bg_bottom, TH.bg_top, tone);
        gfx_rect(a->g, r, radius, top);
        gfx_rect(a->g, rect(r.x, r.y + r.h * 0.46f, r.w, r.h * 0.54f),
                 radius * 0.7f, bottom);
        if (radius > 4.0f) {
            gfx_rect(a->g, rect(r.x, r.y + r.h * 0.46f, r.w, r.h * 0.54f),
                     radius, bottom);
        }
        icon_draw(a->g, &a->icons, ICO_NOTE,
                  rect(r.x + r.w * 0.34f, r.y + r.h * 0.34f, r.w * 0.32f,
                       r.h * 0.32f),
                  col_hex(0xFFFFFF, 0.20f));
        gfx_border(a->g, r, radius, 1.0f, col_hex(0xFFFFFF, 0.08f));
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
    RowResult out = {false, false};
    Ui *ui = &a->ui;
    bool hot = ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 15.0f);
    float x = r.x;
    LRect heart;
    bool heart_hot;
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
        right -= 92.0f;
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
    heart_hot = show_heart && ui_hot(ui, heart);
    if (show_heart) {
        bool fav = model_is_favorite(&a->model, t->video_id);
        if (ui_icon_button_rect(&a->ctx, id + 7, heart,
                                fav ? ICO_HEART_FILL : ICO_HEART, 17.0f,
                                col_alpha(TH.text, heart_hot ? 0.9f : 0.36f),
                                TH.text, fav)) {
            out.heart = true;
        }
    }

    if (ui_pressed(ui, id, r, true) && !heart_hot) {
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
    float size = 32.0f;
    font_text_weight(a->g, a->font,
                     rect(c.x, c.y + 20.0f, c.w - 120.0f, 44.0f), size,
                     TH.text, 0, title, 0.35f);
    if (subtitle != NULL) {
        font_text(a->g, a->font,
                  rect(c.x, c.y + 62.0f, c.w - 120.0f, 22.0f), 13.0f,
                  TH.text_mute, 0, subtitle);
    }
}
