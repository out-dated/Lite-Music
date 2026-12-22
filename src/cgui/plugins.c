#include "plugins.h"

#include "app.h"
#include "theme.h"
#include "views.h"

#include "litemusic/os_paths.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
static const char *win_dlerror(void) { return "LoadLibrary failed"; }
#define dlopen(path, flags) ((void *)LoadLibraryA(path))
#define dlclose(h) FreeLibrary((HMODULE)(h))
#define dlsym(h, name) ((void *)GetProcAddress((HMODULE)(h), name))
#define dlerror() win_dlerror()
#ifndef RTLD_NOW
#define RTLD_NOW 0
#endif
#ifndef RTLD_LOCAL
#define RTLD_LOCAL 0
#endif
#else
#include <dirent.h>
#include <dlfcn.h>
#include <unistd.h>
#endif

typedef const LmPluginInfo *(*InfoFn)(const LmHost *host);

static App *g_app = NULL;
static LmHost g_host;

/* ------------------------------------------------------------------ */
/* Host callbacks: small adapter layer over App                        */
/* ------------------------------------------------------------------ */

static void host_play_pause(void *u)
{
    App *a = u;
    if (a->model.has_current) {
        model_toggle(&a->model, &a->ipc);
    }
}

static void host_next(void *u)
{
    App *a = u;
    model_next(&a->model, &a->ipc);
}

static void host_prev(void *u)
{
    App *a = u;
    model_prev(&a->model, &a->ipc);
}

static void host_shuffle(void *u)
{
    app_shuffle(u);
}

static void host_set_volume(void *u, int volume)
{
    App *a = u;
    model_volume(&a->model, &a->ipc, (int)clampf((float)volume, 0.0f, 100.0f));
}

static void host_set_dsp(void *u, double bass_db, double treble_db,
                         double gain_db, double speed)
{
    App *a = u;
    a->model.dsp.bass_db = clampf((float)bass_db, -12.0f, 12.0f);
    a->model.dsp.treble_db = clampf((float)treble_db, -12.0f, 12.0f);
    a->model.dsp.gain_db = clampf((float)gain_db, -12.0f, 12.0f);
    a->model.dsp.speed = clampf((float)speed, 0.25f, 4.0f);
    /* Send at most one update every 70 ms, like the Settings sliders. */
    a->dsp_dirty = true;
    a->dsp_at = a->time + 0.07;
}

static void host_get_dsp(void *u, double *bass_db, double *treble_db,
                         double *gain_db, double *speed)
{
    App *a = u;
    if (bass_db != NULL) {
        *bass_db = a->model.dsp.bass_db;
    }
    if (treble_db != NULL) {
        *treble_db = a->model.dsp.treble_db;
    }
    if (gain_db != NULL) {
        *gain_db = a->model.dsp.gain_db;
    }
    if (speed != NULL) {
        *speed = a->model.dsp.speed;
    }
}

static void host_set_sleep_timer(void *u, int minutes)
{
    App *a = u;
    if (minutes <= 0) {
        a->sleep_until = 0.0;
        a->sleep_minutes = 0;
    } else {
        if (minutes > 24 * 60) {
            minutes = 24 * 60;
        }
        a->sleep_until = a->time + (double)minutes * 60.0;
        a->sleep_minutes = minutes;
    }
}

static int host_sleep_minutes(void *u)
{
    App *a = u;
    return a->sleep_minutes;
}

static double host_sleep_remaining(void *u)
{
    App *a = u;
    double left = a->sleep_until - a->time;
    return left > 0.0 ? left : 0.0;
}

static void host_set_theme(void *u, int preset)
{
    (void)u;
    if (preset < 0) {
        preset = 0;
    }
    if (preset >= theme_count()) {
        preset = theme_count() - 1;
    }
    theme_set(preset);
}

static int host_theme_count(void *u)
{
    (void)u;
    return theme_count();
}

static const char *host_theme_name(void *u, int preset)
{
    (void)u;
    if (preset < 0 || preset >= theme_count()) {
        return "";
    }
    return theme_name(preset);
}

static void host_toggle_lyrics(void *u)
{
    App *a = u;
    if (a->model.has_current) {
        a->lyrics_open = !a->lyrics_open;
    }
}

static void host_open_search(void *u, const char *query)
{
    App *a = u;
    const char *q = query != NULL ? query : "";
    if (a->plugin_panel_open) {
        plugins_close_panel(a);
    }
    lm_copy(a->search.text, sizeof(a->search.text), q);
    a->search.len = (int)strlen(a->search.text);
    a->search.caret = a->search.len;
    a->search.scroll = 0.0f;
    a->last_query[0] = '\0';
    a->search_pending = q[0] != '\0';
    a->search_at = a->time + 0.05;
    app_nav(a, PAGE_SEARCH);
}

static const char *host_now_title(void *u)
{
    App *a = u;
    return a->model.has_current ? a->model.current.title : "";
}

static const char *host_now_artist(void *u)
{
    App *a = u;
    return a->model.has_current ? a->model.current.artists : "";
}

static double host_position(void *u)
{
    App *a = u;
    return (double)model_position(&a->model) / 1000.0;
}

static double host_duration(void *u)
{
    App *a = u;
    return (double)a->model.duration_ms / 1000.0;
}

static int host_is_playing(void *u)
{
    App *a = u;
    return a->model.status == LM_ST_PLAYING ? 1 : 0;
}

static int host_volume(void *u)
{
    App *a = u;
    return a->model.volume;
}

static int host_theme(void *u)
{
    (void)u;
    return theme_preset();
}

static void host_toast(void *u, const char *message)
{
    if (message != NULL && message[0] != '\0') {
        app_toast(u, message);
    }
}

static void host_setup(LmHost *h)
{
    memset(h, 0, sizeof(*h));
    h->api_version = LM_PLUGIN_API_VERSION;
    h->userdata = g_app;
    h->play_pause = host_play_pause;
    h->next = host_next;
    h->prev = host_prev;
    h->shuffle = host_shuffle;
    h->set_volume = host_set_volume;
    h->set_dsp = host_set_dsp;
    h->get_dsp = host_get_dsp;
    h->set_sleep_timer = host_set_sleep_timer;
    h->sleep_minutes = host_sleep_minutes;
    h->sleep_remaining_seconds = host_sleep_remaining;
    h->set_theme = host_set_theme;
    h->theme_count = host_theme_count;
    h->theme_name = host_theme_name;
    h->theme_preset = host_theme;
    h->toggle_lyrics = host_toggle_lyrics;
    h->open_search = host_open_search;
    h->now_title = host_now_title;
    h->now_artist = host_now_artist;
    h->position_seconds = host_position;
    h->duration_seconds = host_duration;
    h->is_playing = host_is_playing;
    h->volume = host_volume;
    h->toast = host_toast;
}

Ico plugins_icon(int lm_icon)
{
    switch (lm_icon) {
    case LM_ICON_EQ:
        return ICO_EQ;
    case LM_ICON_CLOCK:
        return ICO_CLOCK;
    case LM_ICON_SLIDERS:
        return ICO_SETTINGS;
    case LM_ICON_HEART:
        return ICO_HEART;
    case LM_ICON_FOLDER:
        return ICO_FOLDER;
    case LM_ICON_INFO:
        return ICO_INFO;
    case LM_ICON_DISC:
        return ICO_DISC;
    case LM_ICON_PLUGIN:
    default:
        return ICO_RADIO;
    }
}

/* ------------------------------------------------------------------ */
/* Plugin panel: host-drawn controls built from LmUi calls             */
/* ------------------------------------------------------------------ */

#define PLUGIN_PANEL_SCROLL_ID 11800
#define PLUGIN_PANEL_BASE_ID 12000
#define PLUGIN_TF_SLOTS 12

typedef struct PluginUiState {
    App *a;
    LRect view;
    float x, y, w;
    int next_id;
} PluginUiState;

typedef struct PluginTextField {
    int id;
    TextField tf;
} PluginTextField;

static PluginTextField g_fields[PLUGIN_TF_SLOTS];

static void fields_reset(void)
{
    memset(g_fields, 0, sizeof(g_fields));
}

static bool point_in(LRect r, V2 p)
{
    return p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h;
}

static int next_id(PluginUiState *s)
{
    return PLUGIN_PANEL_BASE_ID + s->next_id++;
}

static Col pui_text_col(int style)
{
    switch (style) {
    case LM_TEXT_DIM:
        return TH.text_mute;
    case LM_TEXT_ACCENT:
        return TH.accent;
    case LM_TEXT_OK:
        return TH.ok;
    case LM_TEXT_WARN:
        return TH.danger;
    case LM_TEXT_NORMAL:
    default:
        return TH.text_dim;
    }
}

static BtnStyle pui_btn_style(int style)
{
    switch (style) {
    case LM_BUTTON_ACCENT:
        return BTN_ACCENT;
    case LM_BUTTON_GHOST:
        return BTN_GHOST;
    case LM_BUTTON_DANGER:
        return BTN_DANGER;
    case LM_BUTTON_SOFT:
    default:
        return BTN_SOFT;
    }
}

static void pui_heading(void *ctx, const char *title, const char *subtitle)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    float y = s->y;

    if (title != NULL && title[0] != '\0') {
        font_text_weight(a->g, a->font, rect(s->x, y, s->w, 28.0f), 21.0f,
                         TH.text, 0, title, 0.28f);
        y += 31.0f;
    }
    if (subtitle != NULL && subtitle[0] != '\0') {
        font_text(a->g, a->font, rect(s->x, y, s->w, 20.0f), 12.0f,
                  TH.text_dim, 0, subtitle);
        y += 23.0f;
    }
    s->y = y + 6.0f;
}

static void pui_section(void *ctx, const char *title)
{
    PluginUiState *s = ctx;
    App *a = s->a;

    if (title == NULL || title[0] == '\0') {
        return;
    }
    s->y += 8.0f;
    gfx_rect(a->g, rect(s->x, s->y + 5.0f, 3.0f, 12.0f), 1.5f, TH.accent);
    font_text_weight(a->g, a->font,
                     rect(s->x + 10.0f, s->y, s->w - 10.0f, 22.0f), 11.0f,
                     TH.accent, 0, title, 0.18f);
    s->y += 28.0f;
}

static void pui_text(void *ctx, const char *text, int style)
{
    PluginUiState *s = ctx;
    App *a = s->a;

    if (text == NULL) {
        text = "";
    }
    font_text(a->g, a->font, rect(s->x, s->y, s->w, 20.0f), 12.0f,
              pui_text_col(style), 0, text);
    s->y += 22.0f;
}

static int pui_button(void *ctx, const char *label, int style)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    LRect r;
    int id;
    bool clicked;

    if (label == NULL || label[0] == '\0') {
        return 0;
    }
    id = next_id(s);
    r = rect(s->x, s->y, minf(s->w, 260.0f), 38.0f);
    clicked = ui_button(&a->ctx, id, r, label, ICO_NONE, pui_btn_style(style),
                        true);
    s->y += 38.0f + 10.0f;
    return clicked ? 1 : 0;
}

static int pui_button_row(void *ctx, const char *const *labels, int count,
                          int style)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    float x0 = s->x;
    float cx = x0;
    float cy = s->y;
    float maxw = s->w;
    const float row_h = 36.0f;
    const float gap = 8.0f;
    const float row_gap = 8.0f;
    int chosen = -1;
    bool drawn = false;
    int i;

    if (labels == NULL || count <= 0) {
        return -1;
    }
    if (count > 8) {
        count = 8;
    }
    for (i = 0; i < count; i++) {
        const char *label = labels[i];
        float tw;
        float bw;
        LRect r;
        int id;

        if (label == NULL || label[0] == '\0') {
            continue;
        }
        tw = ui_measure(&a->ctx, 13.0f, label);
        bw = maxf(84.0f, tw + 30.0f);
        if (bw > maxw) {
            bw = maxw;
        }
        if (cx > x0 && cx + bw > x0 + maxw + 0.5f) {
            cx = x0;
            cy += row_h + row_gap;
        }
        id = next_id(s);
        r = rect(cx, cy, bw, row_h);
        if (ui_button(&a->ctx, id, r, label, ICO_NONE, pui_btn_style(style),
                      true)) {
            chosen = i;
        }
        cx += bw + gap;
        drawn = true;
    }
    if (drawn) {
        s->y = cy + row_h + 10.0f;
    }
    return chosen;
}

static float pui_slider(void *ctx, const char *label, float value, float min,
                        float max, const char *value_text)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    float v;
    char buf[64];
    LRect track;
    int id;

    if (max <= min) {
        max = min + 0.0001f;
    }
    v = clampf(value, min, max);
    if (value_text == NULL) {
        snprintf(buf, sizeof(buf), "%.1f", v);
        value_text = buf;
    }
    font_text(a->g, a->font, rect(s->x, s->y, s->w - 100.0f, 22.0f), 12.5f,
              TH.text_dim, 0, label != NULL ? label : "");
    font_text(a->g, a->font,
              rect(s->x + s->w - 100.0f, s->y, 100.0f, 22.0f), 11.5f,
              TH.text_mute, 2, value_text);
    id = next_id(s);
    track = rect(s->x, s->y + 27.0f, s->w, 16.0f);
    if (ui_slider(&a->ctx, id, track, &v, min, max,
                  col_alpha(TH.accent, 0.92f))) {
        /* ui_slider already updated v */
    }
    v = clampf(v, min, max);
    s->y += 52.0f;
    return v;
}

static int pui_toggle(void *ctx, const char *label, const char *hint, int value)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    bool on = value != 0;
    bool has_hint = hint != NULL && hint[0] != '\0';
    float row_h = has_hint ? 52.0f : 40.0f;
    int id = next_id(s);

    font_text(a->g, a->font, rect(s->x, s->y + 5.0f, s->w - 66.0f, 22.0f),
              12.5f, TH.text_dim, 0, label != NULL ? label : "");
    if (has_hint) {
        font_text(a->g, a->font,
                  rect(s->x, s->y + 27.0f, s->w - 66.0f, 18.0f), 11.0f,
                  TH.text_faint, 0, hint);
    }
    if (ui_toggle(&a->ctx, id,
                  rect(s->x + s->w - 50.0f, s->y + (has_hint ? 5.0f : 7.0f),
                       50.0f, 26.0f),
                  &on)) {
        /* ui_toggle flipped on */
    }
    s->y += row_h + 6.0f;
    return on ? 1 : 0;
}

static int pui_choice(void *ctx, const char *label, const char *const *options,
                      int count, int selected)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    float x0 = s->x;
    float cx = x0;
    float cy;
    float maxw = s->w;
    const float chip_h = 32.0f;
    const float gap = 8.0f;
    int chosen = -1;
    bool drawn = false;
    int i;

    if (count <= 0 || options == NULL) {
        return selected;
    }
    if (count > 16) {
        count = 16;
    }
    if (label != NULL && label[0] != '\0') {
        font_text(a->g, a->font, rect(s->x, s->y, s->w, 22.0f), 12.5f,
                  TH.text_dim, 0, label);
        s->y += 25.0f;
    }
    cy = s->y;
    for (i = 0; i < count; i++) {
        const char *opt = options[i];
        float cw;
        LRect r;
        int id;

        if (opt == NULL || opt[0] == '\0') {
            continue;
        }
        cw = maxf(64.0f, ui_measure(&a->ctx, 12.5f, opt) + 26.0f);
        if (cw > maxw) {
            cw = maxw;
        }
        if (cx > x0 && cx + cw > x0 + maxw + 0.5f) {
            cx = x0;
            cy += chip_h + gap;
        }
        id = next_id(s);
        r = rect(cx, cy, cw, chip_h);
        if (ui_button(&a->ctx, id, r, opt, ICO_NONE,
                      i == selected ? BTN_ACCENT : BTN_SOFT, true)) {
            chosen = i;
        }
        cx += cw + gap;
        drawn = true;
    }
    if (drawn) {
        s->y = cy + chip_h + 12.0f;
    }
    return chosen >= 0 ? chosen : selected;
}

static int pui_text_field(void *ctx, const char *label, char *text,
                          int text_size, const char *placeholder)
{
    PluginUiState *s = ctx;
    App *a = s->a;
    PluginTextField *slot = NULL;
    char before[sizeof(((TextField *)0)->text)];
    bool enter;
    bool changed = false;
    int id;
    int i;
    int limit;

    if (text == NULL || text_size <= 0) {
        return 0;
    }
    limit = text_size < (int)sizeof(before) ? text_size
                                             : (int)sizeof(before);
    id = next_id(s);
    for (i = 0; i < PLUGIN_TF_SLOTS; i++) {
        if (g_fields[i].id == id) {
            slot = &g_fields[i];
            break;
        }
    }
    if (slot == NULL) {
        for (i = 0; i < PLUGIN_TF_SLOTS; i++) {
            if (g_fields[i].id == 0) {
                slot = &g_fields[i];
                break;
            }
        }
    }
    if (slot == NULL) {
        slot = &g_fields[0];
    }
    if (slot->id != id) {
        memset(slot, 0, sizeof(*slot));
        slot->id = id;
        lm_copy(slot->tf.text, sizeof(slot->tf.text), text);
        slot->tf.len = (int)strlen(slot->tf.text);
        slot->tf.caret = slot->tf.len;
    } else if (!slot->tf.focused && strcmp(slot->tf.text, text) != 0) {
        lm_copy(slot->tf.text, sizeof(slot->tf.text), text);
        slot->tf.len = (int)strlen(slot->tf.text);
        slot->tf.caret = slot->tf.len;
        slot->tf.scroll = 0.0f;
    }

    if (label != NULL && label[0] != '\0') {
        font_text(a->g, a->font, rect(s->x, s->y, s->w, 20.0f), 12.5f,
                  TH.text_dim, 0, label);
    }
    lm_copy(before, sizeof(before), slot->tf.text);
    enter = ui_textfield(&a->ctx, id, rect(s->x, s->y + 24.0f, s->w, 38.0f),
                         &slot->tf, placeholder != NULL ? placeholder : "",
                         ICO_NONE);
    if (strcmp(before, slot->tf.text) != 0) {
        lm_copy(text, (size_t)limit, slot->tf.text);
        changed = true;
    }
    if (enter) {
        changed = true;
    }
    s->y += 72.0f;
    return changed ? 1 : 0;
}

static void pui_divider(void *ctx)
{
    PluginUiState *s = ctx;
    App *a = s->a;

    s->y += 8.0f;
    gfx_rect(a->g, rect(s->x, s->y, s->w, 1.0f), 0.5f,
             col_alpha(TH.stroke_hi, 0.65f));
    s->y += 12.0f;
}

static void pui_space(void *ctx, float height)
{
    PluginUiState *s = ctx;
    s->y += clampf(height, 0.0f, 96.0f);
}

static const LmUi PANEL_API = {
    NULL,
    pui_heading,
    pui_section,
    pui_text,
    pui_button,
    pui_button_row,
    pui_slider,
    pui_toggle,
    pui_choice,
    pui_text_field,
    pui_divider,
    pui_space,
};

void plugins_open_button(Plugins *p, App *a, int button_index)
{
    const PluginButton *b;
    const LmPluginInfo *info;

    if (p == NULL || a == NULL || button_index < 0 ||
        button_index >= p->button_count) {
        return;
    }
    b = &p->buttons[button_index];
    if (b->plugin < 0 || b->plugin >= p->count) {
        return;
    }
    info = p->info[b->plugin];
    if (info == NULL || info->panel == NULL || b->index < 0 ||
        b->index >= info->button_count) {
        return;
    }
    fields_reset();
    a->plugin_panel_open = true;
    a->plugin_panel_plugin = b->plugin;
    a->plugin_panel_button = b->index;
    a->plugin_panel_anim = 0.0f;
    memset(&a->scroll_plugin_panel, 0, sizeof(a->scroll_plugin_panel));
    a->search.focused = false;
    a->discord_id.focused = false;
    a->ui.focus = -1;
}

void plugins_close_panel(App *a)
{
    if (a == NULL) {
        return;
    }
    a->plugin_panel_open = false;
    a->plugin_panel_plugin = -1;
    a->plugin_panel_button = -1;
    a->ui.focus = -1;
    fields_reset();
}

void plugins_draw_panel(Plugins *p, App *a, LRect view)
{
    Scroll *s;
    const LmPluginInfo *info;
    LmUi api = PANEL_API;
    PluginUiState st;
    bool prev_blocked;
    float start_y;
    float content_h;
    int button;

    if (p == NULL || a == NULL) {
        return;
    }
    s = &a->scroll_plugin_panel;
    button = a->plugin_panel_button;
    info = (a->plugin_panel_plugin >= 0 && a->plugin_panel_plugin < p->count)
               ? p->info[a->plugin_panel_plugin]
               : NULL;
    if (info == NULL || info->panel == NULL || button < 0 ||
        button >= info->button_count) {
        font_text(a->g, a->font,
                  rect(view.x + 4.0f, view.y + 10.0f, view.w - 8.0f, 22.0f),
                  12.5f, TH.text_dim, 0,
                  "This plugin panel is no longer available.");
        return;
    }

    ui_scroll_begin(&a->ctx, PLUGIN_PANEL_SCROLL_ID, view, s, 0.0f);
    memset(&st, 0, sizeof(st));
    st.a = a;
    st.view = view;
    st.x = view.x + 2.0f;
    st.y = view.y - s->y + 4.0f;
    st.w = view.w - 18.0f;
    st.next_id = 0;
    start_y = st.y;

    prev_blocked = a->ui.blocked;
    if (!point_in(view, a->ui.mouse)) {
        a->ui.blocked = true;
    }
    api.ctx = &st;
    info->panel(button, &api);
    a->ui.blocked = prev_blocked;

    content_h = st.y - start_y + 20.0f;
    if (content_h < 1.0f) {
        content_h = 1.0f;
    }
    ui_scroll_end(&a->ctx, view, s, content_h);
}

/* ------------------------------------------------------------------ */
/* Loading                                                             */
/* ------------------------------------------------------------------ */

static void add_error(Plugins *p, const char *prefix, const char *detail)
{
    if (p->error_count >= (int)(sizeof(p->errors) / sizeof(p->errors[0]))) {
        return;
    }
    snprintf(p->errors[p->error_count++], sizeof(p->errors[0]), "%s%s", prefix,
             detail != NULL ? detail : "");
}

static bool path_seen(const Plugins *p, const char *path)
{
    int i;
    for (i = 0; i < p->count; i++) {
        if (strcmp(p->paths[i], path) == 0) {
            return true;
        }
    }
    return false;
}

static void add_dir(Plugins *p, const char *dir)
{
    int i;
    if (dir == NULL || dir[0] == '\0') {
        return;
    }
    for (i = 0; i < p->dir_count; i++) {
        if (strcmp(p->dirs[i], dir) == 0) {
            return;
        }
    }
    if (p->dir_count < LM_PLUGIN_DIRS) {
        lm_copy(p->dirs[p->dir_count++], sizeof(p->dirs[0]), dir);
    }
}

static void load_one(Plugins *p, const char *path)
{
    void *handle;
    InfoFn fn;
    const LmPluginInfo *info;
    const char *err;
    int n;
    int i;
    int added = 0;

    if (p->count >= LM_PLUGIN_MAX) {
        add_error(p, "Plugin limit reached: ", path);
        return;
    }
    if (path_seen(p, path)) {
        return;
    }
    handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == NULL) {
        err = dlerror();
        add_error(p, "Cannot load ", err != NULL ? err : path);
        return;
    }
    dlerror();
    *(void **)(&fn) = dlsym(handle, "lm_plugin_info");
    err = dlerror();
    if (fn == NULL || err != NULL) {
        dlclose(handle);
        add_error(p, "Missing lm_plugin_info in ", path);
        return;
    }
    info = fn(&g_host);
    if (info == NULL || info->api_version != LM_PLUGIN_API_VERSION ||
        info->name == NULL || info->name[0] == '\0' || info->panel == NULL ||
        info->button_count <= 0 || info->button_label == NULL) {
        dlclose(handle);
        add_error(p, "Plugin API v2 mismatch in ", path);
        return;
    }
    for (i = 0; i < p->count; i++) {
        if (p->info[i] != NULL && strcmp(p->info[i]->name, info->name) == 0) {
            /* The same plugin in two folders loads once. */
            dlclose(handle);
            return;
        }
    }
    n = info->button_count;
    if (n > LM_PLUGIN_MAX_BUTTONS) {
        n = LM_PLUGIN_MAX_BUTTONS;
    }
    for (i = 0; i < n; i++) {
        const char *label = info->button_label(i);
        const char *hint =
            info->button_hint != NULL ? info->button_hint(i) : NULL;
        PluginButton *btn;

        if (label == NULL || label[0] == '\0') {
            continue;
        }
        if (p->button_count >= LM_PLUGIN_BUTTON_MAX) {
            add_error(p, "Plugin button limit reached in ", path);
            break;
        }
        btn = &p->buttons[p->button_count++];
        btn->plugin = p->count;
        btn->index = i;
        btn->icon = info->button_icon != NULL ? info->button_icon(i) : 0;
        lm_copy(btn->label, sizeof(btn->label), label);
        lm_copy(btn->hint, sizeof(btn->hint), hint != NULL ? hint : "");
        added++;
    }
    if (added == 0) {
        add_error(p, "Plugin has no usable buttons: ", path);
        dlclose(handle);
        return;
    }
    p->handles[p->count] = handle;
    p->info[p->count] = info;
    lm_copy(p->paths[p->count], sizeof(p->paths[0]), path);
    p->count++;
}

static int name_cmp(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

static void scan_dir(Plugins *p, const char *dir)
{
    char names[64][256];
    int n = 0;
    int i;
#ifdef _WIN32
    char pattern[1200];
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(pattern, sizeof(pattern), "%s/*.dll", dir);
    h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        size_t len = strlen(fd.cFileName);
        if (n >= 64) {
            break;
        }
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            continue;
        }
        if (len < 5 || _stricmp(fd.cFileName + len - 4, ".dll") != 0) {
            continue;
        }
        if (len >= sizeof(names[0])) {
            continue;
        }
        lm_copy(names[n++], sizeof(names[0]), fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d;
    struct dirent *e;

    d = opendir(dir);
    if (d == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL && n < 64) {
        size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.') {
            continue;
        }
        if (len < 7 || strcmp(e->d_name + len - 6, ".dylib") != 0) {
            continue;
        }
        if (len >= sizeof(names[0])) {
            continue;
        }
        lm_copy(names[n++], sizeof(names[0]), e->d_name);
    }
    closedir(d);
#endif
    qsort(names, (size_t)n, sizeof(names[0]), name_cmp);
    for (i = 0; i < n; i++) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dir, names[i]);
        load_one(p, path);
    }
}

void plugins_shutdown(Plugins *p)
{
    int i;

    for (i = p->count - 1; i >= 0; i--) {
        if (p->info[i] != NULL && p->info[i]->shutdown != NULL) {
            p->info[i]->shutdown();
        }
        if (p->handles[i] != NULL) {
            dlclose(p->handles[i]);
        }
    }
    memset(p, 0, sizeof(*p));
}

void plugins_reload(Plugins *p, App *a)
{
    char dir[1024];
    char user_dir[1024];
    char exe[1024];
    const char *env;
    int i;

    g_app = a;
    host_setup(&g_host);
    if (a != NULL && a->plugin_panel_open) {
        plugins_close_panel(a);
    } else {
        fields_reset();
    }
    plugins_shutdown(p);

    lm_os_app_data(user_dir, sizeof(user_dir));
    snprintf(dir, sizeof(dir), "%s/plugins", user_dir);
    lm_copy(user_dir, sizeof(user_dir), dir);
    lm_os_mkdirs(user_dir);

    env = getenv("LM_PLUGIN_DIR");
    if (env != NULL && env[0] != '\0') {
        add_dir(p, env);
    }
    add_dir(p, user_dir);

    lm_os_exe_dir(exe, sizeof(exe));
    snprintf(dir, sizeof(dir), "%s/plugins", exe);
    add_dir(p, dir);
#ifdef _WIN32
    snprintf(dir, sizeof(dir), "%s/resources/plugins", exe);
#else
    snprintf(dir, sizeof(dir), "%s/../Resources/plugins", exe);
#endif
    add_dir(p, dir);

    for (i = 0; i < p->dir_count; i++) {
        scan_dir(p, p->dirs[i]);
    }
}

void plugins_init(Plugins *p, App *a)
{
    memset(p, 0, sizeof(*p));
    plugins_reload(p, a);
}
