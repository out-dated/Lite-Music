/*
 * app.h - everything one frame needs.
 */
#ifndef LM_APP_H
#define LM_APP_H

#include "font.h"
#include "gfx.h"
#include "icons.h"
#include "ipc.h"
#include "lm.h"
#include "model.h"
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
    Ctx ctx;

    int w, h;
    float scale;
    float dt, time;
    bool demo;

    Page page;
    Page page_prev;
    float page_anim;
    int library_tab;
    bool queue_open;
    float queue_anim;
    bool now_open;
    float now_anim;
    bool dsp_open;
    bool lyrics_open;
    float lyrics_anim;
    double sleep_until;
    int sleep_minutes;

    Scroll scroll[PAGE_COUNT];
    Scroll scroll_queue;
    Scroll scroll_results;
    Scroll scroll_lyrics;

    TextField search;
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
    double volume_sent;

    /* layout, recomputed each frame */
    LRect sidebar;
    LRect content;
    LRect player;
    LRect queue_rect;
} App;

void app_layout(App *a);

#endif
