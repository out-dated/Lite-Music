#include "views.h"

#include "file_dialog.h"
#include "litemusic/os_paths.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void card(App *a, LRect r)
{
    gfx_shadow(a->g, r, 16.0f, 14.0f, 3.0f, col_alpha(TH.shadow, TH.shadow.a * 0.55f));
    gfx_rect(a->g, r, 16.0f, theme_fill(TH.panel, 0.58f));
    gfx_border(a->g, r, 16.0f, 1.0f, TH.stroke);
}

static void card_title(Ctx *c, LRect r, const char *title, const char *sub)
{
    font_text_weight(c->g, c->font, rect(r.x, r.y, r.w, 22.0f), 15.0f,
                     TH.text, 0, title, 0.18f);
    if (sub != NULL) {
        font_text(c->g, c->font, rect(r.x, r.y + 22.0f, r.w, 18.0f), 11.5f,
                  TH.text_faint, 0, sub);
    }
}

static void label_value(Ctx *c, LRect r, const char *label, const char *value,
                        float y)
{
    font_text(c->g, c->font, rect(r.x, y, 132.0f, 24.0f), 12.5f,
              TH.text_dim, 0, label);
    font_text(c->g, c->font, rect(r.x + r.w - 64.0f, y, 64.0f, 24.0f), 11.5f,
              TH.text_mute, 2, value);
}

static void trim_copy(char *dst, size_t size, const char *src)
{
    size_t len;

    if (size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') {
        src++;
    }
    len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t' ||
                       src[len - 1] == '\r' || src[len - 1] == '\n')) {
        len--;
    }
    if (len >= size) {
        len = size - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void eq_column(Ctx *c, LRect r, float time, bool playing)
{
    int i;
    float bw = 10.0f;
    for (i = 0; i < 5; i++) {
        float phase = time * (1.5f + (float)i * 0.42f) + (float)i;
        float v = playing ? 0.22f + 0.62f * fabsf(sinf(phase)) : 0.14f;
        float h = r.h * v;
        gfx_rect(c->g,
                 rect(r.x + (float)i * (bw + 7.0f), r.y + r.h - h, bw, h),
                 bw * 0.5f, col_alpha(TH.accent, playing ? 0.8f : 0.35f));
    }
}

void view_settings(App *a)
{
    LRect c = a->content;
    Model *m = &a->model;
    Scroll *s = &a->scroll[PAGE_SETTINGS];
    LRect view = rect(c.x, c.y + 162.0f, c.w, c.h - 162.0f);
    float left_w = minf(640.0f, c.w - 300.0f);
    float y;
    float content_h;
    float pad = 24.0f;
    float sound_top_gap = 0.0f;
    bool narrow = c.w < 760.0f;
    bool changed = false;
    bool vol_changed = false;

    page_heading(a, "Settings", "Sound, playback, and the small stuff.");
    if (!narrow) {
        left_w = c.w - 296.0f;
    } else {
        left_w = c.w;
    }

    if (a->dsp_dirty && a->time >= a->dsp_at) {
        model_dsp(m, &a->ipc);
        a->dsp_dirty = false;
    }

    content_h = 0.0f;
    ui_scroll_begin(&a->ctx, 6000, view, s, 0.0f);
    y = view.y - s->y + 8.0f;

    /* ---- Appearance: glass palettes ---------------------------------- */
    {
        int i;
        int cols = narrow ? 2 : 4;
        int rows = (theme_count() + cols - 1) / cols;
        float gap = 10.0f;
        float cw = (left_w - pad * 2.0f - gap * (float)(cols - 1)) / (float)cols;
        float ch = 58.0f;
        LRect block = rect(c.x, y, left_w, 104.0f + (float)rows * (ch + gap));
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Appearance",
                   "Tinted glass palettes. Glass shows the blurred wallpaper through.");
        for (i = 0; i < theme_count(); i++) {
            int r = i / cols;
            int cidx = i % cols;
            LRect sw = rect(block.x + pad + (float)cidx * (cw + gap),
                            block.y + 78.0f + (float)r * (ch + gap), cw, ch);
            bool on = theme_preset() == i;
            bool hot = ui_hot(&a->ui, sw);
            float h = ui_anim(&a->ui, 6500 + i, hot, 16.0f);
            Col swatch = col_hex(0x121826, 1.0f);
            Col textc = col_hex(0xF4F7FF, 1.0f);
            const char *name = theme_name(i);
            bool glass_sw = strcmp(name, "Glass") == 0;
            if (glass_sw) {
                swatch = col_hex(0x141B30, 1.0f);
                textc = col_hex(0xF4F7FF, 1.0f);
            } else if (strcmp(name, "White Frost") == 0 ||
                strcmp(name, "Glacier") == 0 ||
                strcmp(name, "Paper") == 0) {
                swatch = col_hex(0xF2F6FC, 1.0f);
                textc = col_hex(0x14202F, 1.0f);
            } else if (strcmp(name, "Ember") == 0) {
                swatch = col_hex(0x2C2119, 1.0f);
                textc = col_hex(0xFCF2E2, 1.0f);
            } else if (strcmp(name, "Forest") == 0) {
                swatch = col_hex(0x152E24, 1.0f);
                textc = col_hex(0xEEFBF5, 1.0f);
            } else if (strcmp(name, "Graphite") == 0) {
                swatch = col_hex(0x1F2229, 1.0f);
                textc = col_hex(0xF4F6F8, 1.0f);
            } else if (strcmp(name, "Noir") == 0) {
                swatch = col_hex(0x0C0C10, 1.0f);
                textc = col_hex(0xF8F8FA, 1.0f);
            }
            if (glass_sw) {
                /* Mini wallpaper wash behind a clear glass card. */
                gfx_rect(a->g, sw, 12.0f, swatch);
                gfx_rect4(a->g, rect(sw.x + 2.0f, sw.y + 2.0f,
                                     sw.w - 4.0f, sw.h - 4.0f),
                          10.0f, 10.0f, 10.0f, 10.0f,
                          col_hex(0x6C7FC0, 0.45f));
                gfx_rect4(a->g, rect(sw.x + 2.0f, sw.y + 2.0f,
                                     (sw.w - 4.0f) * 0.55f, sw.h - 4.0f),
                          10.0f, 0.0f, 0.0f, 10.0f,
                          col_hex(0xC86AA8, 0.28f));
            } else {
                gfx_rect(a->g, sw, 12.0f, swatch);
            }
            gfx_border(a->g, sw, 12.0f, on ? 2.0f : 1.0f,
                       on ? TH.accent_border
                          : col_mix(TH.stroke, TH.stroke_hi, h));
            if (on || h > 0.02f) {
                gfx_rect(a->g, sw, 12.0f,
                         col_alpha(TH.accent, on ? 0.10f : 0.06f * h));
            }
            {
                bool light_sw = textc.r < 0.5f;
                Col labelc = on ? (light_sw ? col_hex(0x2C70D0, 1.0f)
                                            : col_hex(0x86AEFF, 1.0f))
                                : textc;
                font_text_weight(a->g, a->font,
                                 rect(sw.x + 12.0f, sw.y, sw.w - 24.0f, sw.h),
                                 12.5f, labelc, 0, name,
                                 on ? 0.20f : 0.08f);
            }
            if (ui_pressed(&a->ui, 6500 + i, sw, true)) {
                theme_set(i);
                app_toast(a, theme_name(i));
            }
        }
        y += block.h + 18.0f;
    }

    /* ---- Background photo ------------------------------------------ */
    {
        Background *bg = &a->bg;
        LRect block = rect(c.x, y, left_w, 286.0f);
        float px = block.x + pad;
        float py = block.y + 82.0f;
        LRect preview = rect(px, py, 144.0f, 100.0f);
        float rx = px + 164.0f;
        float rw = block.w - pad * 2.0f - 164.0f;
        char value[32];
        float v;

        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Background",
                   "Built-in light or dark image, your own photo, or off. Blur 0 is sharp.");
        if (bg->tex != 0 && bg->width > 0 && bg->height > 0) {
            float ta = (float)bg->width / (float)bg->height;
            float ra = preview.w / preview.h;
            float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
            if (ta > ra) {
                float f = ra / ta;
                u0 = (1.0f - f) * 0.5f;
                u1 = 1.0f - u0;
            } else {
                float f = ta / ra;
                v0 = (1.0f - f) * 0.5f;
                v1 = 1.0f - v0;
            }
            gfx_rect(a->g, preview, 12.0f, TH.panel_hi);
            gfx_image_uv(a->g, bg->tex, preview, 12.0f, true, v2(u0, v0),
                         v2(u1, v1), col_rgba(255.0f, 255.0f, 255.0f, 1.0f));
            gfx_border(a->g, preview, 12.0f, 1.0f, col_alpha(TH.text, 0.14f));
        } else {
            gfx_rect(a->g, preview, 12.0f, col_alpha(TH.panel_hi, 0.7f));
            icon_draw(a->g, &a->icons, ICO_FOLDER,
                      rect(preview.x + 54.0f, preview.y + 32.0f, 36.0f,
                           36.0f),
                      TH.text_faint);
            font_text(a->g, a->font,
                      rect(preview.x, preview.y + 72.0f, preview.w, 16.0f),
                      10.5f, TH.text_faint, 1, "No image yet");
            gfx_border(a->g, preview, 12.0f, 1.0f, TH.stroke);
        }

        if (bg->tex != 0) {
            char shortname[80];
            if (bg->mode == BG_MODE_AUTO) {
                snprintf(shortname, sizeof(shortname), "Auto: %s", bg->name);
            } else {
                snprintf(shortname, sizeof(shortname), "%s", bg->name);
            }
            font_text_weight(a->g, a->font, rect(rx, block.y + 80.0f, rw, 20.0f),
                             12.5f, TH.text, 0, shortname, 0.1f);
        } else {
            font_text(a->g, a->font, rect(rx, block.y + 80.0f, rw, 20.0f),
                      12.5f, TH.text_mute, 0, "Uses the cover glass and theme");
        }
        if (ui_button(&a->ctx, 6520,
                      rect(rx, block.y + 106.0f, 150.0f, 34.0f),
                      "Choose image\u2026", ICO_FOLDER, BTN_SOFT, true)) {
            char picked[1200];
            if (lm_pick_image(picked, sizeof(picked))) {
                if (background_set_image(bg, picked)) {
                    background_save(bg);
                    app_toast(a, "Background updated");
                } else {
                    app_toast(a, "Could not read that image");
                }
            }
        }
        if (ui_button(&a->ctx, 6521,
                      rect(rx + 160.0f, block.y + 106.0f, 98.0f, 34.0f),
                      "Remove", ICO_TRASH, BTN_GHOST, bg->tex != 0)) {
            background_remove(bg);
            background_save(bg);
            app_toast(a, "Background removed");
        }
        {
            static const char *preset_label[3] = {"Auto", "Light", "Dark"};
            static const int preset_mode[3] = {BG_MODE_AUTO, BG_MODE_LIGHT,
                                               BG_MODE_DARK};
            int pi;
            for (pi = 0; pi < 3; pi++) {
                bool on = bg->mode == preset_mode[pi];
                if (ui_button(&a->ctx, 6524 + pi,
                              rect(rx + (float)pi * 90.0f, block.y + 150.0f,
                                   82.0f, 32.0f),
                              preset_label[pi], ICO_NONE,
                              on ? BTN_ACCENT : BTN_SOFT, true)) {
                    background_set_mode(bg, preset_mode[pi]);
                    /* The light image pairs with a light theme and the dark
                     * image with a dark theme, so text stays readable. */
                    if (preset_mode[pi] == BG_MODE_LIGHT &&
                        !theme_is_light()) {
                        theme_set(1);
                    } else if (preset_mode[pi] == BG_MODE_DARK &&
                               theme_is_light()) {
                        theme_set(0);
                    }
                    background_save(bg);
                    app_toast(a, preset_label[pi]);
                }
            }
        }

        snprintf(value, sizeof(value), "%d%%", (int)(bg->blur * 100.0f + 0.5f));
        font_text(a->g, a->font,
                  rect(rx, block.y + 202.0f, 52.0f, 22.0f), 12.0f,
                  TH.text_dim, 0, "Blur");
        v = bg->blur * 100.0f;
        if (ui_slider(&a->ctx, 6522,
                      rect(rx + 56.0f, block.y + 205.0f, rw - 116.0f, 16.0f),
                      &v, 0.0f, 100.0f, TH.accent)) {
            bg->blur = v / 100.0f;
            bg->dirty = true;
        }
        font_text(a->g, a->font,
                  rect(rx + rw - 48.0f, block.y + 202.0f, 48.0f, 22.0f),
                  11.5f, TH.text_mute, 2, value);

        snprintf(value, sizeof(value), "%d%%", (int)(bg->dim * 100.0f + 0.5f));
        font_text(a->g, a->font,
                  rect(rx, block.y + 240.0f, 52.0f, 22.0f), 12.0f,
                  TH.text_dim, 0, "Dim");
        v = bg->dim * 100.0f;
        if (ui_slider(&a->ctx, 6523,
                      rect(rx + 56.0f, block.y + 243.0f, rw - 116.0f, 16.0f),
                      &v, 0.0f, 80.0f, TH.accent)) {
            bg->dim = v / 100.0f;
            bg->dirty = true;
        }
        font_text(a->g, a->font,
                  rect(rx + rw - 48.0f, block.y + 240.0f, 48.0f, 22.0f),
                  11.5f, TH.text_mute, 2, value);
        y += block.h + 18.0f;
    }
    sound_top_gap = y - (view.y - s->y);

    /* ---- Sound ---------------------------------------------------- */
    {
        static const char *preset_names[4] = {"Flat", "Bass boost",
                                               "Vocal clarity", "Night"};
        static const double preset_bass[4] = {0.0, 5.0, -1.0, 2.0};
        static const double preset_treble[4] = {0.0, 1.5, 3.0, -1.0};
        static const double preset_gain[4] = {0.0, -1.0, 0.5, -4.0};
        LRect block = rect(c.x, y, left_w, 460.0f);
        int pi;
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Sound",
                   "Presets and fine controls for the running mpv filter chain.");
        for (pi = 0; pi < 4; pi++) {
            LRect pb = rect(block.x + pad + (float)pi * 106.0f,
                            block.y + 78.0f, 98.0f, 30.0f);
            bool active = fabs(m->dsp.bass_db - preset_bass[pi]) < 0.05 &&
                          fabs(m->dsp.treble_db - preset_treble[pi]) < 0.05 &&
                          fabs(m->dsp.gain_db - preset_gain[pi]) < 0.05;
            if (ui_button(&a->ctx, 6050 + pi, pb, preset_names[pi], ICO_NONE,
                          active ? BTN_ACCENT : BTN_SOFT, true)) {
                m->dsp.bass_db = preset_bass[pi];
                m->dsp.treble_db = preset_treble[pi];
                m->dsp.gain_db = preset_gain[pi];
                model_dsp(m, &a->ipc);
                app_toast(a, preset_names[pi]);
            }
        }
        {
            float rx = block.x + pad + 140.0f;
            float rw = block.w - pad * 2.0f - 204.0f;
            float sy = block.y + 128.0f;
            char value[32];
            float v;

            snprintf(value, sizeof(value), "%d%%", m->volume);
            label_value(&a->ctx,
                        rect(block.x + pad, 0, block.w - pad * 2.0f, 24.0f),
                        "Volume", value, sy);
            v = (float)m->volume;
            if (ui_slider(&a->ctx, 6010, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          0.0f, 100.0f, col_alpha(TH.accent, 0.9f))) {
                vol_changed = true;
                a->model.volume = (int)(v + 0.5f);
            }

            sy += 46.0f;
            snprintf(value, sizeof(value), "%+.1f dB", m->dsp.bass_db);
            label_value(&a->ctx, rect(block.x + pad, 0, block.w - pad * 2.0f,
                                      24.0f),
                        "Bass", value, sy);
            v = (float)m->dsp.bass_db;
            if (ui_slider(&a->ctx, 6011, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          -12.0f, 12.0f, TH.accent)) {
                m->dsp.bass_db = v;
                changed = true;
            }

            sy += 46.0f;
            snprintf(value, sizeof(value), "%+.1f dB", m->dsp.treble_db);
            label_value(&a->ctx, rect(block.x + pad, 0, block.w - pad * 2.0f,
                                      24.0f),
                        "Treble", value, sy);
            v = (float)m->dsp.treble_db;
            if (ui_slider(&a->ctx, 6012, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          -12.0f, 12.0f, TH.accent)) {
                m->dsp.treble_db = v;
                changed = true;
            }

            sy += 46.0f;
            snprintf(value, sizeof(value), "%+.1f dB", m->dsp.gain_db);
            label_value(&a->ctx, rect(block.x + pad, 0, block.w - pad * 2.0f,
                                      24.0f),
                        "Preamp", value, sy);
            v = (float)m->dsp.gain_db;
            if (ui_slider(&a->ctx, 6013, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          -12.0f, 12.0f, TH.accent)) {
                m->dsp.gain_db = v;
                changed = true;
            }

            sy += 46.0f;
            snprintf(value, sizeof(value), "%.2fx", m->dsp.speed);
            label_value(&a->ctx, rect(block.x + pad, 0, block.w - pad * 2.0f,
                                      24.0f),
                        "Speed", value, sy);
            v = (float)m->dsp.speed;
            if (ui_slider(&a->ctx, 6014, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          0.5f, 2.0f, TH.accent)) {
                m->dsp.speed = v;
                changed = true;
            }

            sy += 46.0f;
            snprintf(value, sizeof(value), "%+d st", m->dsp.pitch_semitones);
            label_value(&a->ctx, rect(block.x + pad, 0, block.w - pad * 2.0f,
                                      24.0f),
                        "Pitch", value, sy);
            v = (float)m->dsp.pitch_semitones;
            if (ui_slider(&a->ctx, 6015, rect(rx, sy + 6.0f, rw, 16.0f), &v,
                          -6.0f, 6.0f, TH.accent)) {
                m->dsp.pitch_semitones = (int)lroundf(v);
                changed = true;
            }

            sy += 46.0f;
            font_text(a->g, a->font,
                      rect(block.x + pad, sy, 260.0f, 24.0f), 12.5f,
                      TH.text_dim, 0, "Normalize volume");
            font_text(a->g, a->font,
                      rect(block.x + pad, sy + 22.0f, 330.0f, 18.0f), 11.0f,
                      TH.text_faint, 0,
                      "Even out loud and quiet tracks.");
            {
                bool on = m->dsp.normalize != 0;
                if (ui_toggle(&a->ctx, 6016,
                              rect(block.x + block.w - pad - 44.0f, sy + 2.0f,
                                   44.0f, 24.0f),
                              &on)) {
                    m->dsp.normalize = on ? 1 : 0;
                    changed = true;
                }
            }
        }
        y += block.h + 18.0f;
    }

    /* ---- Playback -------------------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 222.0f);
        float sy;
        static const char *sleep_labels[4] = {"Off", "15m", "30m", "60m"};
        static const int sleep_mins[4] = {0, 15, 30, 60};
        int si;
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Playback", "One server, one mpv engine, no browser.");
        sy = block.y + 80.0f;
        font_text(a->g, a->font, rect(block.x + pad, sy, 180.0f, 22.0f),
                  12.0f, TH.text_mute, 0, "Sleep timer");
        for (si = 0; si < 4; si++) {
            LRect sb = rect(block.x + pad + 140.0f + (float)si * 62.0f, sy - 4.0f,
                            56.0f, 28.0f);
            bool on = (sleep_mins[si] == 0 && a->sleep_until <= 0.0) ||
                      (sleep_mins[si] > 0 && a->sleep_minutes == sleep_mins[si]);
            if (ui_button(&a->ctx, 6040 + si, sb, sleep_labels[si], ICO_NONE,
                          on ? BTN_ACCENT : BTN_GHOST, true)) {
                if (sleep_mins[si] == 0) {
                    a->sleep_until = 0.0;
                    a->sleep_minutes = 0;
                    app_toast(a, "Sleep timer off");
                } else {
                    a->sleep_until = a->time + (double)sleep_mins[si] * 60.0;
                    a->sleep_minutes = sleep_mins[si];
                    app_toast(a, "Sleep timer set");
                }
            }
        }
        if (a->sleep_until > a->time) {
            int left = (int)((a->sleep_until - a->time) / 60.0) + 1;
            char msg[48];
            snprintf(msg, sizeof(msg), "Pauses in %d min", left);
            font_text(a->g, a->font,
                      rect(block.x + pad + 396.0f, sy, block.w - pad * 2.0f - 410.0f, 22.0f),
                      11.0f, TH.text_faint, 2, msg);
        }
        sy += 38.0f;
        font_text(a->g, a->font, rect(block.x + pad, sy, 180.0f, 22.0f),
                  12.0f, TH.text_mute, 0, "Audio engine");
        font_text(a->g, a->font,
                  rect(block.x + pad + 180.0f, sy, block.w - pad * 2.0f - 180.0f,
                       22.0f),
                  12.0f, TH.text_dim, 2, "mpv · libmpv");
        sy += 32.0f;
        font_text(a->g, a->font, rect(block.x + pad, sy, 180.0f, 22.0f),
                  12.0f, TH.text_mute, 0, "Server");
        font_text(a->g, a->font,
                  rect(block.x + pad + 180.0f, sy, block.w - pad * 2.0f - 180.0f,
                       22.0f),
                  12.0f,
                  m->ready && a->ipc.running ? TH.ok : TH.text_mute, 2,
                  a->demo ? "Demo library"
                          : (m->ready && a->ipc.running ? "Connected"
                                                        : "Offline"));
        y += block.h + 18.0f;
    }

    /* ---- Discord Rich Presence ------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 190.0f);
        char id[64];
        char status[160];
        Col status_col = TH.text_dim;
        bool on = m->discord_enabled;
        bool toggle_changed = false;
        bool send = false;
        bool send_enabled = on;
        float sy;
        float field_w;

        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Discord Rich Presence",
                   "Show the song you play on your Discord profile.");
        sy = block.y + 80.0f;
        font_text(a->g, a->font,
                  rect(block.x + pad, sy, block.w - pad * 2.0f - 64.0f,
                       24.0f),
                  12.5f, TH.text_dim, 0, "Share listening status");
        if (ui_toggle(&a->ctx, 6022,
                      rect(block.x + block.w - pad - 44.0f, sy + 2.0f,
                           44.0f, 24.0f),
                      &on)) {
            toggle_changed = true;
            send_enabled = on;
        }

        sy += 42.0f;
        {
            TextField *tf = &a->discord_id;
            float btn_w = 82.0f;
            bool was_focused;
            bool enter;
            bool apply_click;

            if (!tf->focused && strcmp(tf->text, m->discord_client_id) != 0) {
                lm_copy(tf->text, sizeof(tf->text), m->discord_client_id);
                tf->len = (int)strlen(tf->text);
                tf->caret = tf->len;
                tf->scroll = 0.0f;
            }
            field_w = block.w - pad * 2.0f - btn_w - 10.0f;
            was_focused = tf->focused;
            enter = ui_textfield(&a->ctx, 6030,
                                 rect(block.x + pad, sy, field_w, 38.0f), tf,
                                 "Discord Application ID", ICO_NONE);
            apply_click = ui_button(&a->ctx, 6023,
                                    rect(block.x + pad + field_w + 10.0f, sy,
                                         btn_w, 38.0f),
                                    "Apply", ICO_NONE, BTN_SOFT, true);
            if (enter || apply_click || (was_focused && !tf->focused)) {
                send = true;
            }
            if (!toggle_changed) {
                send_enabled = m->discord_enabled;
            }
            if (send || toggle_changed) {
                trim_copy(id, sizeof(id), tf->text);
                ipc_discord(&a->ipc, send_enabled, id);
            }
        }

        sy += 50.0f;
        if (!m->discord_enabled) {
            (void)snprintf(status, sizeof(status), "Off");
            status_col = TH.text_faint;
        } else if (m->discord_client_id[0] == '\0') {
            (void)snprintf(status, sizeof(status),
                           "Paste your Discord Application ID, then press Apply.");
            status_col = TH.text_dim;
        } else if (m->discord_connected) {
            (void)snprintf(status, sizeof(status), "Connected to Discord");
            status_col = TH.ok;
        } else {
            (void)snprintf(status, sizeof(status),
                           "Waiting for the Discord desktop app.");
            status_col = TH.text_dim;
        }
        font_text(a->g, a->font,
                  rect(block.x + pad, sy, block.w - pad * 2.0f, 18.0f),
                  11.0f, status_col, 0, status);
        y += block.h + 18.0f;
    }

    /* ---- Plugins --------------------------------------------------- */
    {
        Plugins *p = &a->plugins;
        int errs = p->error_count < 3 ? p->error_count : 3;
        float list_h = p->count == 0 ? 26.0f : 0.0f;
        LRect block;
        float block_h;
        char dir[1024];
        char data_dir[1024];
        int i;
        float sy;

        for (i = 0; i < p->count; i++) {
            int k;
            list_h += 24.0f;
            for (k = 0; k < p->button_count; k++) {
                if (p->buttons[k].plugin == i) {
                    list_h += 42.0f;
                }
            }
        }
        block_h = 114.0f + list_h + (float)errs * 18.0f;
        block = rect(c.x, y, left_w, block_h);
        lm_os_app_data(data_dir, sizeof(data_dir));
        snprintf(dir, sizeof(dir), "%s/plugins", data_dir);
        card(a, block);
        card_title(&a->ctx,
                   rect(block.x + pad, block.y + 20.0f, block.w - pad * 2.0f - 166.0f,
                        44.0f),
                   "Plugins",
#ifdef _WIN32
                   "Drop .dll files below. Each adds sidebar buttons and a panel.");
#else
                   "Drop .dylib files below. Each adds sidebar buttons and a panel.");
#endif
        if (ui_button(&a->ctx, 6060,
                      rect(block.x + block.w - pad - 152.0f, block.y + 22.0f,
                           152.0f, 34.0f),
                      "Reload plugins", ICO_RADIO, BTN_SOFT, true)) {
            plugins_reload(p, a);
            app_toast(a, p->count > 0 ? "Plugins reloaded" : "Plugins reloaded: none loaded");
        }
        font_text(a->g, a->font,
                  rect(block.x + pad, block.y + 76.0f, block.w - pad * 2.0f,
                       18.0f),
                  10.5f, TH.text_faint, 0, dir);
        sy = block.y + 100.0f;
        if (p->count == 0) {
            font_text(a->g, a->font,
                      rect(block.x + pad, sy, block.w - pad * 2.0f, 22.0f),
                      12.0f, TH.text_dim, 0,
                      errs == 0 ? "No plugins loaded yet. See README.md for the plugin API."
                                : "No plugin loaded. Check the errors below.");
            sy += 26.0f;
        }
        for (i = 0; i < p->count; i++) {
            const LmPluginInfo *info = p->info[i];
            char line[420];
            int btns = 0;
            int k;
            for (k = 0; k < p->button_count; k++) {
                if (p->buttons[k].plugin == i) {
                    btns++;
                }
            }
            snprintf(line, sizeof(line), "%s  v%s  ·  %s  ·  %d button%s",
                     info->name, info->version != NULL ? info->version : "1.0",
                     info->author != NULL ? info->author : "Unknown", btns,
                     btns == 1 ? "" : "s");
            gfx_rect(a->g, rect(block.x + pad, sy + 7.0f, 7.0f, 7.0f), 3.5f,
                     TH.ok);
            font_text_weight(a->g, a->font,
                             rect(block.x + pad + 16.0f, sy,
                                  block.w - pad * 2.0f - 16.0f, 22.0f),
                             12.0f, TH.text_dim, 0, line, 0.08f);
            sy += 24.0f;
            for (k = 0; k < p->button_count; k++) {
                const PluginButton *b = &p->buttons[k];
                LRect row;
                bool hot;
                if (b->plugin != i) {
                    continue;
                }
                row = rect(block.x + pad + 16.0f, sy,
                           block.w - pad * 2.0f - 16.0f, 38.0f);
                hot = ui_hot(&a->ui, row);
                if (hot) {
                    gfx_rect(a->g, row, 8.0f, col_alpha(TH.accent, 0.06f));
                }
                icon_draw(a->g, &a->icons, plugins_icon(b->icon),
                          rect(row.x + 6.0f, row.y + 11.0f, 16.0f, 16.0f),
                          TH.accent);
                font_text_weight(a->g, a->font,
                                 rect(row.x + 30.0f, row.y + 3.0f,
                                      row.w - 118.0f, 18.0f),
                                 12.0f, TH.text_dim, 0, b->label, 0.08f);
                if (b->hint[0] != '\0') {
                    font_text(a->g, a->font,
                              rect(row.x + 30.0f, row.y + 20.0f,
                                   row.w - 118.0f, 16.0f),
                              10.5f, TH.text_faint, 0, b->hint);
                }
                if (ui_button(&a->ctx, 6070 + k,
                              rect(row.x + row.w - 82.0f, row.y + 3.0f,
                                   82.0f, 32.0f),
                              "Open", ICO_NONE, BTN_SOFT, true)) {
                    plugins_open_button(p, a, k);
                }
                sy += 42.0f;
            }
        }
        for (i = 0; i < errs; i++) {
            font_text(a->g, a->font,
                      rect(block.x + pad, sy, block.w - pad * 2.0f, 18.0f),
                      10.5f, TH.danger, 0, p->errors[i]);
            sy += 18.0f;
        }
        y += block.h + 18.0f;
    }

    /* ---- Storage --------------------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 168.0f);
        char path[512];
        char cache_dir[1024];
        lm_os_cache(cache_dir, sizeof(cache_dir));
        snprintf(path, sizeof(path), "%s/covers", cache_dir);
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Storage", "Cover art is cached on disk, not in the app.");
        font_text(a->g, a->font,
                  rect(block.x + pad, block.y + 78.0f, block.w - pad * 2.0f,
                       20.0f),
                  11.0f, TH.text_faint, 0, path);
        if (ui_button(&a->ctx, 6020,
                      rect(block.x + pad, block.y + 108.0f, 150.0f, 38.0f),
                      "Clear covers", ICO_TRASH, BTN_SOFT, true)) {
            thumbs_clear(&a->thumbs);
            app_toast(a, "Cover cache cleared");
        }
        if (ui_button(&a->ctx, 6021,
                      rect(block.x + pad + 160.0f, block.y + 108.0f, 150.0f,
                           38.0f),
                      "Clear history", ICO_CLOCK, BTN_SOFT, true)) {
            model_clear_history(m);
            app_toast(a, "History cleared");
        }
        y += block.h + 18.0f;
    }

    /* ---- About ----------------------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 124.0f);
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "About", "Lite Music for macOS 10.15 and later.");
        font_text(a->g, a->font,
                  rect(block.x + pad, block.y + 78.0f, 240.0f, 20.0f), 11.5f,
                  TH.text_mute, 0, "Native C interface · OpenGL 3.2");
        font_text(a->g, a->font,
                  rect(block.x + pad, block.y + 98.0f, 340.0f, 20.0f), 11.0f,
                  TH.text_faint, 0, "Playback and catalogue by litemusic-server.");
        y += block.h;
    }
    content_h = y + s->y - view.y + 24.0f;

    if (a->settings_scroll_sound) {
        float target = sound_top_gap - 8.0f;
        float max = content_h - view.h;
        a->settings_scroll_sound = false;
        if (target < 0.0f) {
            target = 0.0f;
        }
        if (target > max) {
            target = max > 0.0f ? max : 0.0f;
        }
        s->y = target;
        s->target = target;
    }
    ui_scroll_end(&a->ctx, view, s, content_h);

    /* ---- right rail ------------------------------------------------ */
    if (!narrow) {
        LRect rail = rect(c.x + left_w + 24.0f, view.y + 8.0f, 272.0f, 332.0f);
        card(a, rail);
        if (m->has_current) {
            draw_cover(a, rect(rail.x + 24.0f, rail.y + 24.0f, 224.0f,
                               224.0f),
                       &m->current, 12.0f);
            font_text_weight(a->g, a->font,
                             rect(rail.x + 24.0f, rail.y + 260.0f, 224.0f,
                                  20.0f),
                             13.0f, TH.text, 0, m->current.title, 0.16f);
            font_text(a->g, a->font,
                      rect(rail.x + 24.0f, rail.y + 280.0f, 224.0f, 18.0f),
                      11.0f, TH.text_mute, 0, m->current.artists);
            eq_column(&a->ctx,
                      rect(rail.x + 24.0f, rail.y + 304.0f, 82.0f, 16.0f),
                      a->time, m->status == LM_ST_PLAYING);
            font_text(a->g, a->font,
                      rect(rail.x + 120.0f, rail.y + 302.0f, 128.0f, 20.0f),
                      10.5f, TH.text_faint, 2,
                      m->status == LM_ST_PLAYING ? "Playing" : "Paused");
        } else {
            icon_draw(a->g, &a->icons, ICO_NOTE,
                      rect(rail.x + 96.0f, rail.y + 86.0f, 80.0f, 80.0f),
                      col_hex(0xFFFFFF, 0.10f));
            font_text(a->g, a->font,
                      rect(rail.x + 20.0f, rail.y + 180.0f, 232.0f, 22.0f),
                      12.0f, TH.text_faint, 1, "Nothing playing");
        }
    }

    if (vol_changed) {
        model_volume(m, &a->ipc, m->volume);
        a->volume_sent = a->time;
    }
    if (changed) {
        a->dsp_dirty = true;
        a->dsp_at = a->time + 0.18;
    }
}
