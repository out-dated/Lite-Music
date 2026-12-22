/*
 * ui.c - immediate-mode widgets. All press detection uses the proven
 * `down && !down_prev` idiom. `down_prev` is advanced in ui_end so a quick
 * click between two poll cycles is still seen as an edge.
 */
#include "ui.h"

#include "theme.h"

#include <math.h>
#include <string.h>

void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof(*ui));
    ui->focus = -1;
}

void ui_begin(Ui *ui, float dt)
{
    ui->dt = clampf(dt, 0.0f, 0.1f);
    ui->time += ui->dt;
    ui->blink += dt;
    ui->mouse_moved = ui->mouse.x != ui->mouse_prev.x ||
                      ui->mouse.y != ui->mouse_prev.y;
    ui->mouse_prev = ui->mouse;

    ui->clicked = false;
    ui->double_clicked = false;
    ui->pressed_now = ui->down && !ui->down_prev;
    ui->released = ui->down_prev && !ui->down;
    if (ui->released) {
        if (ui->time - ui->click_time < 0.32) {
            ui->double_clicked = true;
        }
        ui->click_time = ui->time;
    }
    ui->hot = 0;
    ui->tooltip = NULL;
    ui->animating = false;
}

void ui_end(Ui *ui)
{
    ui->key_count = 0;
    ui->char_count = 0;
    ui->wheel = 0.0f;
    ui->in_scroll = false;
    if (!ui->down && ui->active != 0) {
        ui->active = 0;
    }
    ui->down_prev = ui->down;
}

bool ui_hot(Ui *ui, LRect r)
{
    if (ui->blocked) {
        return false;
    }
    /* Scroll views clip drawing, so widgets that are scrolled out of view
     * must not receive hover or clicks either. */
    if (ui->clip_on) {
        if (ui->mouse.x < ui->clip.x ||
            ui->mouse.x >= ui->clip.x + ui->clip.w ||
            ui->mouse.y < ui->clip.y ||
            ui->mouse.y >= ui->clip.y + ui->clip.h) {
            return false;
        }
    }
    return ui->mouse.x >= r.x && ui->mouse.x < r.x + r.w &&
           ui->mouse.y >= r.y && ui->mouse.y < r.y + r.h;
}

float ui_anim(Ui *ui, int id, bool on, float speed)
{
    static int free_slot = -1;
    int weakest = -1;
    float weakest_target = 2.0f;
    int i;
    float target = on ? 1.0f : 0.0f;

    for (i = 0; i < UI_ANIMS; i++) {
        if (ui->anim_used[i] && (int)ui->anim_id[i] == id) {
            float v = ui->anim_val[i];
            v += (target - v) * clampf(ui->dt * speed, 0.0f, 1.0f);
            if (fabsf(target - v) < 0.002f) {
                v = target;
            } else {
                ui->animating = true;
            }
            ui->anim_val[i] = v;
            return v;
        }
        if (!ui->anim_used[i] && free_slot < 0) {
            free_slot = i;
        }
        /* No free slot: reuse the slot closest to rest. Hover animations on
         * newly visible cards then still work after a long scroll. */
        if (ui->anim_used[i] &&
            fabsf(ui->anim_val[i] - (ui->anim_val[i] > 0.5f ? 1.0f : 0.0f)) <
                weakest_target) {
            weakest_target =
                fabsf(ui->anim_val[i] -
                      (ui->anim_val[i] > 0.5f ? 1.0f : 0.0f));
            weakest = i;
        }
    }
    if (free_slot < 0) {
        free_slot = weakest;
    }
    if (free_slot >= 0) {
        ui->anim_used[free_slot] = 1;
        ui->anim_id[free_slot] = (float)id;
        ui->anim_val[free_slot] = target;
    }
    return target;
}

bool ui_pressed(Ui *ui, int id, LRect r, bool enabled)
{
    bool inside;

    if (ui->blocked) {
        return false;
    }
    inside = enabled && ui_hot(ui, r);

    if (inside && ui->down && !ui->down_prev) {
        ui->active = id;
    }
    if (ui->active == id && ui->released) {
        ui->active = 0;
        return inside;
    }
    return false;
}

void ui_label(Ctx *c, LRect r, const char *text, float size, Col col,
              int align)
{
    font_text(c->g, c->font, r, size, col, align, text);
}

void ui_label_weight(Ctx *c, LRect r, const char *text, float size, Col col,
                     int align, float weight)
{
    font_text_weight(c->g, c->font, r, size, col, align, text, weight);
}

float ui_measure(Ctx *c, float size, const char *text)
{
    return font_measure(c->font, size, text);
}

static Col btn_fill(BtnStyle style, float hover)
{
    switch (style) {
    case BTN_PRIMARY:
        return col_mix(TH.text, TH.accent, 0.10f + hover * 0.12f);
    case BTN_ACCENT:
        return col_mix(TH.accent, col_hex(0xFFFFFF, 1.0f), hover * 0.18f);
    case BTN_DANGER:
        return col_mix(col_alpha(TH.danger, 0.18f), TH.danger, hover * 0.28f);
    case BTN_SOFT:
        return col_mix(theme_fill(TH.panel_hi, 0.72f), TH.accent_soft,
                       0.35f + hover * 0.55f);
    case BTN_GHOST:
    default:
        return col_alpha(TH.accent, hover * 0.10f);
    }
}

bool ui_button(Ctx *c, int id, LRect r, const char *label, Ico icon,
               BtnStyle style, bool enabled)
{
    Ui *ui = c->ui;
    bool hot = enabled && ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 14.0f);
    bool down = ui->active == id;
    bool clicked = ui_pressed(ui, id, r, enabled);
    Col ink = style == BTN_PRIMARY || style == BTN_ACCENT ? TH.ink
                                                           : TH.text;
    float tw = label != NULL
                   ? font_measure_weight(c->font, 13.0f, label,
                                         style == BTN_PRIMARY ? 0.22f : 0.0f)
                   : 0.0f;
    float gap = label != NULL && icon != ICO_NONE ? 7.0f : 0.0f;
    float group = tw + (icon != ICO_NONE ? 16.0f : 0.0f) + gap;
    float x = r.x + (r.w - group) * 0.5f;
    LRect box = r;

    if (!enabled) {
        h = 0.0f;
    }
    if (down) {
        box.y += 1.0f;
        box.h -= 1.0f;
    }
    if (style == BTN_PRIMARY && h > 0.01f) {
        gfx_shadow(c->g, box, 9.0f, 10.0f, 2.0f,
                   col_alpha(TH.shadow, TH.shadow.a * h * 0.6f));
    }
    gfx_rect(c->g, box, 10.0f, btn_fill(style, h));
    if (style == BTN_SOFT || style == BTN_DANGER) {
        gfx_border(c->g, box, 10.0f, 1.0f,
                    style == BTN_DANGER && h > 0.4f
                        ? col_alpha(TH.danger, 0.4f)
                        : col_alpha(TH.stroke_hi, 0.7f));
    }
    if (!enabled) {
        gfx_rect(c->g, box, 10.0f, col_alpha(TH.bg_bottom, 0.35f));
        ink = TH.text_faint;
    }
    if (icon != ICO_NONE) {
        icon_draw(c->g, c->ic, icon,
                  rect(x, box.y + (box.h - 16.0f) * 0.5f, 16.0f, 16.0f),
                  ink);
        x += 16.0f + gap;
    }
    if (label != NULL) {
        font_text_weight(c->g, c->font,
                         rect(x, box.y,
                              tw + (style == BTN_PRIMARY ? 4.0f : 1.0f),
                              box.h),
                         13.0f, ink, 0, label,
                         style == BTN_PRIMARY ? 0.22f : 0.0f);
    }
    return clicked;
}

bool ui_icon_button_rect(Ctx *c, int id, LRect r, Ico icon, float icon_size,
                         Col idle, Col hover, bool active)
{
    Ui *ui = c->ui;
    bool hot = ui_hot(ui, r);
    float h = ui_anim(ui, id, hot, 16.0f);
    bool clicked = ui_pressed(ui, id, r, true);
    (void)active;
    Col col = col_mix(idle, hover, h);

    if (h > 0.01f || active) {
        gfx_rect(c->g, r, minf(r.w, r.h) * 0.34f,
                 active ? col_alpha(TH.accent, 0.14f)
                        : col_alpha(TH.accent, 0.10f * h));
    }
    icon_draw(c->g, c->ic, icon,
              rect(r.x + (r.w - icon_size) * 0.5f,
                   r.y + (r.h - icon_size) * 0.5f, icon_size, icon_size),
              col);
    return clicked;
}

bool ui_icon_button(Ctx *c, int id, float cx, float cy, float size, Ico icon,
                    Col idle, Col hover, bool active)
{
    return ui_icon_button_rect(c, id, rect(cx - size * 0.5f, cy - size * 0.5f,
                                           size, size),
                               icon, size * 0.55f, idle, hover, active);
}

bool ui_slider(Ctx *c, int id, LRect r, float *value, float min, float max,
               Col fill)
{
    Ui *ui = c->ui;
    bool hot = ui_hot(ui, rect(r.x - 6.0f, r.y - 8.0f, r.w + 12.0f,
                               r.h + 16.0f));
    bool changed = false;
    float h = ui_anim(ui, id, hot, 16.0f);
    float t = (clampf(*value, min, max) - min) / maxf(max - min, 0.0001f);
    float track_h = 4.0f;
    float cy = r.y + r.h * 0.5f;
    float knob = 6.0f + h * 1.5f;
    LRect track = rect(r.x, cy - track_h * 0.5f, r.w, track_h);
    LRect fillr = rect(r.x, track.y, r.w * t, track_h);

    if (hot && ui->down && !ui->down_prev) {
        ui->active = id;
    }
    if (ui->active == id && ui->down) {
        float px = clampf((ui->mouse.x - r.x) / maxf(r.w, 1.0f), 0.0f, 1.0f);
        *value = min + px * (max - min);
        changed = true;
    }
    t = (clampf(*value, min, max) - min) / maxf(max - min, 0.0001f);

    gfx_rect(c->g, track, track_h * 0.5f, col_alpha(TH.stroke_hi, 0.75f));
    if (t > 0.001f) {
        gfx_rect(c->g, fillr, track_h * 0.5f, fill);
    }
    gfx_rect(c->g, rect(r.x + r.w * t - knob, cy - knob + (h * 0.0f),
                        knob * 2.0f, knob * 2.0f),
             knob, col_mix(TH.text, TH.accent, 0.25f));
    return changed;
}

bool ui_toggle(Ctx *c, int id, LRect r, bool *on)
{
    Ui *ui = c->ui;
    bool hot = ui_hot(ui, r);
    bool clicked = ui_pressed(ui, id, r, true);
    float t = ui_anim(ui, id, *on, 18.0f);
    float knob = r.h - 6.0f;
    Col track = col_mix(col_alpha(TH.stroke_hi, 0.9f), TH.accent, t);
    Col dot = col_mix(TH.text, TH.ink, t);

    if (clicked) {
        *on = !*on;
    }
    if (hot) {
        track = col_alpha(col_mix(track, col_hex(0xFFFFFF, 1.0f), 0.08f), 1.0f);
    }
    gfx_rect(c->g, r, r.h * 0.5f, track);
    gfx_rect(c->g, rect(r.x + 3.0f + (r.w - knob - 6.0f) * t,
                        r.y + 3.0f, knob, knob),
             knob * 0.5f, dot);
    return clicked;
}

void ui_scroll_begin(Ctx *c, int id, LRect view, Scroll *s, float content_h)
{
    Ui *ui = c->ui;
    float known_h = content_h > 0.0f ? content_h : s->content_h;
    float max = maxf(known_h - view.h, 0.0f);

    (void)id;
    if (ui_hot(ui, view) && ui->wheel != 0.0f) {
        /* One wheel notch moves about one row. Trackpads send many small
         * values; a mouse wheel sends whole steps. Both share this path. */
        s->target -= ui->wheel * 64.0f;
        ui->wheel = 0.0f;
        ui->in_scroll = true;
        s->show = 1.0f;
    }
    /* Clamp to the height that is really on screen. A scroll past the end
     * must never draw a blank frame before the end clamp runs. */
    s->target = clampf(s->target, 0.0f, max);
    if (s->dragging) {
        s->y = s->target;
    } else {
        float d = s->target - s->y;
        if (fabsf(d) < 0.35f) {
            s->y = s->target;
        } else {
            /* Exponential approach: the same feel at 60 Hz and 120 Hz. */
            float k = 1.0f - expf(-ui->dt * 30.0f);
            s->y += d * clampf(k, 0.0f, 1.0f);
            ui->animating = true;
        }
    }
    s->y = clampf(s->y, 0.0f, max);
    ui->clip_on = true;
    ui->clip = view;
    gfx_push_clip(c->g, view);
}

void ui_scroll_end(Ctx *c, LRect view, Scroll *s, float content_h)
{
    Ui *ui = c->ui;
    float max = maxf(content_h - view.h, 0.0f);
    LRect track;
    float th;
    float ty;
    bool hot;

    /* Remember the measured height for the next begin call. */
    s->content_h = content_h;
    if (s->target > max) {
        s->target = max;
    }
    if (s->y > max) {
        s->y = max;
    }
    gfx_pop_clip(c->g);
    ui->clip_on = false;
    if (max <= 0.5f) {
        s->dragging = false;
        return;
    }
    th = maxf(view.h * (view.h / maxf(content_h, 1.0f)), 32.0f);
    ty = view.y + (view.h - th) * (s->y / max);
    track = rect(view.x + view.w - 6.0f, view.y + 2.0f, 4.0f, view.h - 4.0f);
    hot = ui_hot(ui, rect(track.x - 8.0f, track.y, 20.0f, track.h));

    if (hot && ui->down && !ui->down_prev) {
        s->dragging = true;
        ui->active = 0x51C401;
        /* Keep the drag relative to the position it started from, so new
         * songs that load during the drag do not move the view. */
        s->drag_y = s->y;
        s->drag_mouse = ui->mouse.y;
        s->drag_max = max;
        s->drag_span = maxf(view.h - th, 1.0f);
    }
    if (s->dragging) {
        float cy = clampf(ui->mouse.y, view.y + th * 0.5f,
                          view.y + view.h - th * 0.5f);
        s->target = s->drag_y + (cy - s->drag_mouse) * s->drag_max /
                                      s->drag_span;
        s->target = clampf(s->target, 0.0f, max);
        s->y = s->target;
        if (!ui->down) {
            s->dragging = false;
        }
    }
    {
        float show_t = (hot || s->dragging) ? 1.0f : 0.0f;
        s->show = approach(s->show, show_t, 10.0f, ui->dt);
        if (fabsf(show_t - s->show) > 0.01f) {
            ui->animating = true;
        }
    }
    if (s->show > 0.01f) {
        gfx_rect(c->g, rect(track.x, ty, 4.0f, th), 2.0f,
                 col_alpha(TH.text, 0.45f * s->show));
    }
}

static int utf8_prev(const char *s, int i)
{
    if (i <= 0) {
        return 0;
    }
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) {
        i--;
    }
    return i;
}

static int utf8_next_i(const char *s, int i, int len)
{
    if (i >= len) {
        return i + 1; /* advance past the end so the caller's loop terminates */
    }
    i++;
    while (i < len && ((unsigned char)s[i] & 0xC0) == 0x80) {
        i++;
    }
    return i;
}

bool ui_textfield(Ctx *c, int id, LRect r, TextField *tf,
                  const char *placeholder, Ico icon)
{
    Ui *ui = c->ui;
    bool hot = ui_hot(ui, r);
    bool enter = false;
    bool focused = tf->focused;

    /* Click outside the field drops focus. */
    if (tf->focused && ui->down && !ui->down_prev && !hot) {
        tf->focused = false;
        focused = false;
        if (ui->focus == id) {
            ui->focus = -1;
        }
    }
    float icon_w = icon != ICO_NONE ? 34.0f : 0.0f;
    LRect inner =
        rect(r.x + 16.0f + icon_w, r.y, r.w - 52.0f - icon_w, r.h);
    float caret_x = 0.0f;
    int i;

    /* Click inside the field activates it and places the caret. */
    if (hot && ui->down && !ui->down_prev) {
        ui->focus = id;
        tf->focused = true;
        {
            float wx = ui->mouse.x - inner.x + tf->scroll;
            char head[256];
            int best = 0;
            float best_d = 1e9f;
            for (i = 0; i <= tf->len; i = utf8_next_i(tf->text, i, tf->len)) {
                float d;
                memcpy(head, tf->text, (size_t)i);
                head[i] = '\0';
                d = fabsf(ui_measure(c, 15.0f, head) - wx);
                if (d < best_d) {
                    best_d = d;
                    best = i;
                }
            }
            tf->caret = best;
        }
    }
    focused = tf->focused;

    if (focused) {
        for (i = 0; i < ui->char_count; i++) {
            unsigned int cp = ui->chars[i];
            unsigned char buf[4];
            int n = 0;
            if (cp < 0x80) {
                buf[n++] = (unsigned char)cp;
            } else if (cp < 0x800) {
                buf[n++] = (unsigned char)(0xC0 | (cp >> 6));
                buf[n++] = (unsigned char)(0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
                buf[n++] = (unsigned char)(0xE0 | (cp >> 12));
                buf[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
                buf[n++] = (unsigned char)(0x80 | (cp & 0x3F));
            } else {
                buf[n++] = (unsigned char)(0xF0 | (cp >> 18));
                buf[n++] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
                buf[n++] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
                buf[n++] = (unsigned char)(0x80 | (cp & 0x3F));
            }
            if (tf->len + n < (int)sizeof(tf->text) - 1) {
                memmove(tf->text + tf->caret + n, tf->text + tf->caret,
                        (size_t)(tf->len - tf->caret));
                memcpy(tf->text + tf->caret, buf, (size_t)n);
                tf->caret += n;
                tf->len += n;
                tf->text[tf->len] = '\0';
            }
        }
        for (i = 0; i < ui->key_count; i++) {
            int k = ui->key[i];
            if (k == 259 && tf->caret > 0) { /* backspace */
                int p = utf8_prev(tf->text, tf->caret);
                memmove(tf->text + p, tf->text + tf->caret,
                        (size_t)(tf->len - tf->caret));
                tf->len -= tf->caret - p;
                tf->caret = p;
                tf->text[tf->len] = '\0';
            } else if (k == 261 && tf->caret < tf->len) { /* delete */
                int n = utf8_next_i(tf->text, tf->caret, tf->len);
                memmove(tf->text + tf->caret, tf->text + n,
                        (size_t)(tf->len - n));
                tf->len -= n - tf->caret;
                tf->text[tf->len] = '\0';
            } else if (k == 263) { /* left */
                tf->caret = utf8_prev(tf->text, tf->caret);
            } else if (k == 262) { /* right */
                tf->caret = utf8_next_i(tf->text, tf->caret, tf->len);
            } else if (k == 268) { /* home */
                tf->caret = 0;
            } else if (k == 269) { /* end */
                tf->caret = tf->len;
            } else if (k == 257 || k == 335) { /* enter */
                enter = true;
            } else if (k == 256) { /* escape */
                tf->focused = false;
                focused = false;
            }
        }
        ui->focus = id;
    }

    if (!tf->focused && ui->focus == id) {
        ui->focus = -1;
    }

    gfx_rect(c->g, r, 12.0f, col_hex(0xFFFFFF, hot ? 0.075f : 0.05f));
    gfx_border(c->g, r, 12.0f, 1.0f,
               tf->focused ? col_alpha(TH.accent, 0.55f)
                           : col_alpha(TH.stroke_hi, 0.8f));
    if (icon != ICO_NONE) {
        icon_draw(c->g, c->ic, icon,
                  rect(r.x + 14.0f, r.y + (r.h - 18.0f) * 0.5f, 18.0f, 18.0f),
                  tf->focused ? TH.text_dim : TH.text_mute);
    }

    {
        char head[256];
        memcpy(head, tf->text, (size_t)tf->caret);
        head[tf->caret] = '\0';
        caret_x = ui_measure(c, 15.0f, head);
        if (caret_x - tf->scroll > inner.w - 10.0f) {
            tf->scroll = caret_x - (inner.w - 10.0f);
        }
        if (caret_x - tf->scroll < 0.0f) {
            tf->scroll = caret_x;
        }
    }

    gfx_push_clip(c->g, inner);
    if (tf->len > 0) {
        float base = inner.y + inner.h * 0.5f + 5.2f;
        font_draw(c->g, c->font, inner.x - tf->scroll, base, 15.0f, TH.text,
                  tf->text);
    } else if (!tf->focused) {
        font_text(c->g, c->font, inner, 15.0f, TH.text_mute, 0, placeholder);
    }
    if (tf->focused && fmodf(ui->blink, 1.06f) < 0.58f) {
        float cx = inner.x + caret_x - tf->scroll;
        gfx_rect(c->g, rect(cx, inner.y + inner.h * 0.5f - 9.0f, 1.4f, 18.0f),
                 0.7f, col_alpha(TH.accent, 0.9f));
    }
    gfx_pop_clip(c->g);
    if (tf->focused && tf->len == 0) {
        font_text(c->g, c->font, inner, 15.0f, TH.text_mute, 0, placeholder);
        if (fmodf(ui->blink, 1.06f) < 0.58f) {
            gfx_rect(c->g,
                     rect(inner.x, inner.y + inner.h * 0.5f - 9.0f, 1.4f,
                          18.0f),
                     0.7f, col_alpha(TH.accent, 0.9f));
        }
    }
    return enter;
}

void ui_divider(Ctx *c, LRect r)
{
    gfx_rect(c->g, r, r.h * 0.5f, col_alpha(TH.stroke, 0.85f));
}

void ui_equalizer(Ctx *c, LRect r, bool playing, float time, Col col)
{
    float bw = r.w / 9.0f;
    int i;

    for (i = 0; i < 4; i++) {
        float phase = time * (2.2f + (float)i * 0.55f) + (float)i * 1.7f;
        float v = playing ? 0.35f + 0.65f * fabsf(sinf(phase)) : 0.16f;
        float h = r.h * v;
        gfx_rect(c->g, rect(r.x + (float)i * bw * 1.5f, r.y + r.h - h, bw, h),
                 bw * 0.5f, col);
    }
}
