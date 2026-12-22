/*
 * app.h - everything one frame needs.
 */
#ifndef LM_APP_H
#define LM_APP_H

#include "background.h"
#include "font.h"
#include "gfx.h"
#include "icons.h"
#include "ipc.h"
#include "lm.h"
#include "model.h"
#include "plugins.h"
#include "thumbs.h"
#include "ui.h"

struct GLFWwindow;

typedef enum {
    PAGE_HOME = 0,
    PAGE_SEARCH,
    PAGE_LIBRARY,
    PAGE_SETTINGS,
    PAGE_COUNT
} Page;

typedef struct App {
    struct GLFWwindow *win;
    Gfx *g;
    Font *font;
    Icons icons;
    Ui ui;
    Model model;
    Ipc ipc;
    Thumbs thumbs;
    Background bg;
    Plugins plugins;
    Ctx ctx;

    int w, h;
    float scale;
    float dt, time;
    bool demo;
    bool dirty;     /* an input or window event arrived since the last frame */
    bool animating; /* a widget animation was still in motion last frame */

    Page page;
    Page page_prev;
    float page_anim;
    int library_tab;
    int library_playlist;
    float library_tab_anim;
    bool shuffle_on;
    int repeat_mode; /* 0 off, 1 all, 2 one */
    bool profile_open;
    bool playlist_pick_open;
    Track playlist_pick_track;
    bool queue_open;
    float queue_anim;
    bool now_open;
    float now_anim;
    bool lyrics_open;
    float lyrics_anim;
    double sleep_until;
    int sleep_minutes;

    Scroll scroll[PAGE_COUNT];
    Scroll scroll_queue;
    Scroll scroll_results;
    Scroll scroll_lyrics;

    TextField search;
    TextField discord_id;
    TextField palette_query;
    bool palette_open;
    float palette_anim;
    int palette_sel;
    Scroll scroll_palette;
    bool plugin_panel_open;
    int plugin_panel_plugin;
    int plugin_panel_button;
    float plugin_panel_anim;
    Scroll scroll_plugin_panel;
    char last_query[LM_QUERY];
    bool search_pending;
    double search_at;
    bool focus_search;

    bool seek_drag;
    float seek_t;
    int64_t seek_ms;
    bool volume_drag;
    int volume;

    double toast_time;
    char toast[256];

    int last_index;
    bool last_status_playing;
    float play_pulse;
    bool dsp_dirty;
    double dsp_at;
    bool settings_scroll_sound;
    double volume_sent;

    /* layout, recomputed each frame */
    LRect sidebar;
    LRect content;
    LRect player;
    LRect queue_rect;
} App;

void app_layout(App *a);

#endif
