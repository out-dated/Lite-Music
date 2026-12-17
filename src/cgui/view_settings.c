#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void card(App *a, LRect r)
{
    gfx_shadow(a->g, r, 16.0f, 14.0f, 3.0f, col_alpha(TH.shadow, TH.shadow.a * 0.55f));
    gfx_rect(a->g, r, 16.0f, col_alpha(TH.panel, 0.58f));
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
    LRect view = rect(c.x, c.y + 92.0f, c.w, c.h - 92.0f);
    float left_w = minf(640.0f, c.w - 300.0f);
    float y;
    float content_h;
    float pad = 24.0f;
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

    content_h = 1700.0f;
    ui_scroll_begin(&a->ctx, 6000, view, s, content_h);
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
                   "Tinted glass palettes. Changes blend in smoothly.");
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
            if (strcmp(name, "White Frost") == 0 ||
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
            gfx_rect(a->g, sw, 12.0f, swatch);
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

    /* ---- Sound ---------------------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 408.0f);
        card(a, block);
        card_title(&a->ctx, rect(block.x + pad, block.y + 20.0f,
                                 block.w - pad * 2.0f, 44.0f),
                   "Sound",
                   "Adjustments apply to the running mpv filter chain.");
        {
            float rx = block.x + pad + 140.0f;
            float rw = block.w - pad * 2.0f - 204.0f;
            float sy = block.y + 82.0f;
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

    /* ---- Storage --------------------------------------------------- */
    {
        LRect block = rect(c.x, y, left_w, 168.0f);
        char path[512];
        const char *home = getenv("HOME");
        snprintf(path, sizeof(path), "%s/Library/Caches/LiteMusic/covers",
                 home != NULL ? home : "~");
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
