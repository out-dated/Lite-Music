#include "views.h"

#include "theme.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    BK_PLAY = 0,
    BK_NEXT,
    BK_PREV,
    BK_SHUFFLE,
    BK_MUTE,
    BK_LYRICS,
    BK_QUEUE,
    BK_NOW,
    BK_HOME,
    BK_SEARCH,
    BK_LIBRARY,
    BK_SETTINGS,
    BK_THEME,
    BK_BG,
    BK_SLEEP,
    BK_DSP,
    BK_RELOAD
};

typedef struct Builtin {
    const char *label;
    const char *hint;
    const char *group;
    int kind;
    int arg;
} Builtin;

static const Builtin BUILTINS[] = {
    {"Play or pause", "Toggle the current song", "Player", BK_PLAY, 0},
    {"Next track", "Skip to the next song", "Player", BK_NEXT, 0},
    {"Previous track", "Go back to the last song", "Player", BK_PREV, 0},
    {"Shuffle a song", "Play a random song from your feed", "Player",
     BK_SHUFFLE, 0},
    {"Mute or unmute", "Turn the volume off or back on", "Player", BK_MUTE,
     0},
    {"Show or hide lyrics", "Open the lyrics panel", "Player", BK_LYRICS, 0},
    {"Show or hide queue", "Open the Up next panel", "Player", BK_QUEUE, 0},
    {"Open now playing", "Show the full player", "Player", BK_NOW, 0},
    {"Go to Home", "Open your For you feed", "Navigate", BK_HOME, 0},
    {"Go to Search", "Find songs, artists and albums", "Navigate", BK_SEARCH,
     0},
    {"Go to Library", "Favorites and listening history", "Navigate",
     BK_LIBRARY, 0},
    {"Go to Settings", "Sound, themes, plugins and storage", "Navigate",
     BK_SETTINGS, 0},
    {"Switch theme", "Cycle to the next colour palette", "Appearance",
     BK_THEME, 0},
    {"Background: Auto", "Follow the theme with the built-in image",
     "Appearance", BK_BG, 0},
    {"Background: Light image", "Use the built-in light image", "Appearance",
     BK_BG, 1},
    {"Background: Dark image", "Use the built-in dark image", "Appearance",
     BK_BG, 2},
    {"Background: off", "Use the cover glass and theme only", "Appearance",
     BK_BG, 3},
    {"Sleep timer: 15 minutes", "Pause the music in 15 minutes", "Timer",
     BK_SLEEP, 15},
    {"Sleep timer: 30 minutes", "Pause the music in 30 minutes", "Timer",
     BK_SLEEP, 30},
    {"Sleep timer: 60 minutes", "Pause the music in 60 minutes", "Timer",
     BK_SLEEP, 60},
    {"Sleep timer: off", "Cancel the sleep timer", "Timer", BK_SLEEP, 0},
    {"Sound: Flat", "Reset bass, treble and preamp", "Sound", BK_DSP, 0},
    {"Sound: Bass boost", "Warm low end with clean highs", "Sound", BK_DSP,
     1},
    {"Sound: Vocal clarity", "Lift the mids for voices and speech", "Sound",
     BK_DSP, 2},
    {"Sound: Night mode", "Soft bass and lower gain for quiet hours", "Sound",
     BK_DSP, 3},
    {"Reload plugins", "Scan the plugin folders again", "Plugins", BK_RELOAD,
     0},
};

#define BUILTIN_COUNT ((int)(sizeof(BUILTINS) / sizeof(BUILTINS[0])))
#define ROW_H 52.0f
#define PALETTE_MAX_ROWS 140

typedef struct PaletteRow {
    const char *label;
    const char *hint;
    char tag[80];
    int kind;
    int arg;
} PaletteRow;

static bool contains_ci(const char *hay, const char *needle)
{
    size_t nlen;
    const char *p;

    if (needle == NULL || needle[0] == '\0') {
        return true;
    }
    if (hay == NULL) {
        return false;
    }
    nlen = strlen(needle);
    for (p = hay; *p != '\0'; p++) {
        size_t i;
        for (i = 0; i < nlen; i++) {
            unsigned char a = (unsigned char)p[i];
            unsigned char b = (unsigned char)needle[i];
            if (a == '\0') {
                break;
            }
            if (tolower(a) != tolower(b)) {
                break;
            }
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

static void palette_close(App *a)
{
    a->palette_open = false;
    a->palette_query.focused = false;
    if (a->ui.focus == 9001) {
        a->ui.focus = -1;
    }
}

static void run_builtin(App *a, int kind, int arg)
{
    Model *m = &a->model;

    switch (kind) {
    case BK_PLAY:
        if (m->has_current) {
            model_toggle(m, &a->ipc);
        } else {
            app_toast(a, "Nothing is playing yet");
        }
        break;
    case BK_NEXT:
        app_next(a);
        break;
    case BK_PREV:
        app_prev(a);
        break;
    case BK_SHUFFLE:
        app_shuffle(a);
        break;
    case BK_MUTE:
        model_volume(m, &a->ipc, m->volume > 0 ? 0 : 72);
        app_toast(a, m->volume > 0 ? "Volume on" : "Muted");
        break;
    case BK_LYRICS:
        app_lyrics(a);
        break;
    case BK_QUEUE:
        a->queue_open = !a->queue_open;
        break;
    case BK_NOW:
        a->now_open = true;
        a->now_anim = 0.0f;
        break;
    case BK_HOME:
        app_nav(a, PAGE_HOME);
        break;
    case BK_SEARCH:
        app_nav(a, PAGE_SEARCH);
        a->focus_search = true;
        break;
    case BK_LIBRARY:
        app_nav(a, PAGE_LIBRARY);
        break;
    case BK_SETTINGS:
        app_nav(a, PAGE_SETTINGS);
        break;
    case BK_THEME:
        theme_next();
        app_toast(a, theme_name(theme_preset()));
        break;
    case BK_BG:
        if (arg == 0) {
            background_set_mode(&a->bg, BG_MODE_AUTO);
            app_toast(a, "Background: Auto");
        } else if (arg == 1) {
            background_set_mode(&a->bg, BG_MODE_LIGHT);
            if (!theme_is_light()) {
                theme_set(1);
            }
            app_toast(a, "Background: Light image");
        } else if (arg == 2) {
            background_set_mode(&a->bg, BG_MODE_DARK);
            if (theme_is_light()) {
                theme_set(0);
            }
            app_toast(a, "Background: Dark image");
        } else {
            background_set_mode(&a->bg, BG_MODE_NONE);
            app_toast(a, "Background: off");
        }
        background_save(&a->bg);
        break;
    case BK_SLEEP:
        if (arg <= 0) {
            a->sleep_until = 0.0;
            a->sleep_minutes = 0;
            app_toast(a, "Sleep timer off");
        } else {
            a->sleep_until = a->time + (double)arg * 60.0;
            a->sleep_minutes = arg;
            app_toast(a, "Sleep timer set");
        }
        break;
    case BK_DSP:
        if (arg == 0) {
            m->dsp.bass_db = 0.0;
            m->dsp.treble_db = 0.0;
            m->dsp.gain_db = 0.0;
            app_toast(a, "Sound: Flat");
        } else if (arg == 1) {
            m->dsp.bass_db = 5.0;
            m->dsp.treble_db = 1.5;
            m->dsp.gain_db = -1.0;
            app_toast(a, "Sound: Bass boost");
        } else if (arg == 2) {
            m->dsp.bass_db = -1.0;
            m->dsp.treble_db = 3.0;
            m->dsp.gain_db = 0.5;
            app_toast(a, "Sound: Vocal clarity");
        } else {
            m->dsp.bass_db = 2.0;
            m->dsp.treble_db = -1.0;
            m->dsp.gain_db = -4.0;
            app_toast(a, "Sound: Night mode");
        }
        m->dsp.speed = 1.0;
        model_dsp(m, &a->ipc);
        break;
    case BK_RELOAD:
        plugins_reload(&a->plugins, a);
        app_toast(a, "Plugins reloaded");
        break;
    default:
        break;
    }
}

static int build_rows(App *a, PaletteRow *rows)
{
    char query[256];
    int n = 0;
    int i;

    lm_copy(query, sizeof(query), a->palette_query.text);
    for (i = 0; i < BUILTIN_COUNT && n < PALETTE_MAX_ROWS; i++) {
        const Builtin *b = &BUILTINS[i];
        PaletteRow *r;
        if (query[0] != '\0' && !contains_ci(b->label, query) &&
            !contains_ci(b->hint, query) && !contains_ci(b->group, query)) {
            continue;
        }
        r = &rows[n++];
        r->label = b->label;
        r->hint = b->hint;
        snprintf(r->tag, sizeof(r->tag), "%s", b->group);
        r->kind = b->kind;
        r->arg = b->arg;
    }
    return n;
}

void view_palette(App *a)
{
    Ui *ui = &a->ui;
    Scroll *s = &a->scroll_palette;
    static char last_query[256] = "";
    PaletteRow rows[PALETTE_MAX_ROWS];
    float t = ease_out_cubic(clampf(a->palette_anim, 0.0f, 1.0f));
    float pw = minf(620.0f, (float)a->w - 64.0f);
    float ph = minf(510.0f, (float)a->h - 128.0f);
    LRect panel = rect(((float)a->w - pw) * 0.5f,
                       66.0f + (1.0f - t) * 12.0f, pw, ph);
    LRect field = rect(panel.x + 16.0f, panel.y + 16.0f, panel.w - 32.0f, 46.0f);
    LRect list = rect(panel.x + 10.0f, panel.y + 102.0f, panel.w - 20.0f,
                      panel.h - 140.0f);
    float y;
    float total_h;
    int count;
    int activate = -1;
    int i;

    if (strcmp(last_query, a->palette_query.text) != 0) {
        lm_copy(last_query, sizeof(last_query), a->palette_query.text);
        a->palette_sel = 0;
        s->y = 0.0f;
        s->target = 0.0f;
        s->content_h = 0.0f;
    }
    count = build_rows(a, rows);
    if (a->palette_sel < 0) {
        a->palette_sel = 0;
    }
    if (a->palette_sel >= count) {
        a->palette_sel = count > 0 ? count - 1 : 0;
    }

    /* Keys for the list. Up and Down do not touch the text field. */
    for (i = 0; i < ui->key_count; i++) {
        int k = ui->key[i];
        if (k == 256) { /* Esc */
            palette_close(a);
            return;
        }
        if (k == 264 && count > 0) { /* Down */
            a->palette_sel = (a->palette_sel + 1) % count;
        } else if (k == 265 && count > 0) { /* Up */
            a->palette_sel = (a->palette_sel + count - 1) % count;
        } else if ((k == 257 || k == 335) && count > 0) { /* Enter */
            activate = a->palette_sel;
        }
    }

    /* Dim the page behind the palette. */
    gfx_rect(a->g, rect(0.0f, 0.0f, (float)a->w, (float)a->h), 0.0f,
             col_rgba(0.0f, 0.0f, 0.0f, 0.52f * t));

    gfx_shadow(a->g, panel, 20.0f, 28.0f, 10.0f, TH.shadow);
    gfx_rect(a->g, panel, 20.0f, theme_fill(TH.panel_solid, 0.985f));
    gfx_border(a->g, panel, 20.0f, 1.0f, col_alpha(TH.stroke_hi, 0.92f));

    if (ui_textfield(&a->ctx, 9001, field, &a->palette_query,
                     "Type a command", ICO_SEARCH)) {
        if (count > 0) {
            activate = a->palette_sel;
        }
    }

    {
        char info[96];
        if (a->palette_query.len > 0) {
            snprintf(info, sizeof(info), "%d result%s", count,
                     count == 1 ? "" : "s");
        } else {
            snprintf(info, sizeof(info), "%d actions", BUILTIN_COUNT);
        }
        font_text(a->g, a->font,
                  rect(panel.x + 22.0f, panel.y + 72.0f, panel.w - 44.0f, 18.0f),
                  10.5f, TH.text_faint, 0, info);
    }

    total_h = (float)count * ROW_H + 8.0f;
    ui_scroll_begin(&a->ctx, 9000, list, s, total_h);
    y = list.y - s->y + 2.0f;
    if (count == 0) {
        icon_draw(a->g, &a->icons, ICO_SEARCH_OFF,
                  rect(list.x + list.w * 0.5f - 18.0f, list.y + 52.0f, 36.0f,
                       36.0f),
                  TH.text_faint);
        font_text(a->g, a->font,
                  rect(list.x, list.y + 98.0f, list.w, 22.0f), 12.5f,
                  TH.text_dim, 1, "No command matches that text.");
    }
    for (i = 0; i < count; i++) {
        LRect row = rect(list.x, y, list.w, ROW_H - 4.0f);
        bool selected = i == a->palette_sel;
        bool hot = ui_hot(ui, row);

        if (row.y + row.h >= list.y && row.y <= list.y + list.h) {
            if (selected || hot) {
                gfx_rect(a->g, row, 12.0f,
                         selected ? col_alpha(TH.accent, 0.16f)
                                  : col_alpha(TH.accent, 0.07f));
                if (selected) {
                    gfx_border(a->g, row, 12.0f, 1.0f,
                               col_alpha(TH.accent_border, 0.75f));
                }
            }
            gfx_rect(a->g, rect(row.x + 8.0f, row.y + 10.0f, 28.0f, 28.0f),
                     8.0f, col_hex(0xFFFFFF, 0.065f));
            icon_draw(a->g, &a->icons, ICO_RADIO,
                      rect(row.x + 15.0f, row.y + 17.0f, 14.0f, 14.0f),
                      TH.text_dim);
            font_text_weight(a->g, a->font,
                             rect(row.x + 46.0f, row.y + 6.0f,
                                  row.w - 180.0f, 20.0f),
                             13.0f, selected ? TH.text : TH.text_dim, 0,
                             rows[i].label, selected ? 0.18f : 0.0f);
            font_text(a->g, a->font,
                      rect(row.x + 46.0f, row.y + 25.0f, row.w - 160.0f, 16.0f),
                      10.5f, TH.text_faint, 0, rows[i].hint);
            font_text(a->g, a->font,
                      rect(row.x + row.w - 154.0f, row.y, 140.0f, row.h), 10.0f,
                      TH.text_faint, 2, rows[i].tag);
            if (ui_pressed(ui, 9110 + i, row, true)) {
                a->palette_sel = i;
                activate = i;
            }
        }
        y += ROW_H;
    }
    ui_scroll_end(&a->ctx, list, s, total_h);

    /* Keep the keyboard selection inside the visible list. */
    if (count > 0) {
        float sel_top = (float)a->palette_sel * ROW_H;
        float sel_bottom = sel_top + ROW_H;
        float max_scroll = maxf(total_h - list.h, 0.0f);
        if (sel_top < s->target) {
            s->target = sel_top;
        } else if (sel_bottom > s->target + list.h) {
            s->target = sel_bottom - list.h;
        }
        s->target = clampf(s->target, 0.0f, max_scroll);
    }

    {
        const char *help = "Up / Down  move   ·   Enter  run   ·   Esc  close";
        font_text(a->g, a->font,
                  rect(panel.x + 20.0f, panel.y + panel.h - 30.0f,
                       panel.w - 40.0f, 18.0f),
                  10.5f, TH.text_faint, 1, help);
    }

    if (activate >= 0 && activate < count) {
        PaletteRow row = rows[activate];
        palette_close(a);
        run_builtin(a, row.kind, row.arg);
    }
}
