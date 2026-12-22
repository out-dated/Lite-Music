/*
 * views.h - one file per screen, one shared row.
 */
#ifndef LM_VIEWS_H
#define LM_VIEWS_H

#include "app.h"

typedef struct RowResult {
    bool play;
    bool heart;
    bool add;
} RowResult;

void view_shell(App *a);
void view_home(App *a);
void view_search(App *a);
void view_library(App *a);
void view_settings(App *a);
void view_player(App *a);
void view_queue(App *a);
void view_palette(App *a);
void view_plugin_panel(App *a);
void app_open_palette(App *a);

void draw_cover(App *a, LRect r, const Track *t, float radius);
RowResult track_row(App *a, int id, LRect r, const Track *t, int number,
                    bool current, bool show_heart, bool show_album);
void section_label(App *a, LRect r, const char *text, const char *action);
void page_heading(App *a, const char *title, const char *subtitle);
void app_nav(App *a, Page page);
void app_play_track(App *a, const Track *t);
void app_shuffle(App *a);
void app_next(App *a);
void app_prev(App *a);
void app_toggle_shuffle(App *a);
void app_cycle_repeat(App *a);
void app_add_to_playlist_prompt(App *a, const Track *t);
void app_lyrics(App *a);
void app_toast(App *a, const char *text);

#endif
