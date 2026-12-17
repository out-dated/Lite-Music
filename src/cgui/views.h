/*
 * views.h - one file per screen, one shared row.
 */
#ifndef LM_VIEWS_H
#define LM_VIEWS_H

#include "app.h"

typedef struct RowResult {
    bool play;
    bool heart;
} RowResult;

void view_shell(App *a);
void view_home(App *a);
void view_search(App *a);
void view_library(App *a);
void view_settings(App *a);
void view_player(App *a);
void view_queue(App *a);

void draw_cover(App *a, LRect r, const Track *t, float radius);
RowResult track_row(App *a, int id, LRect r, const Track *t, int number,
                    bool current, bool show_heart, bool show_album);
void section_label(App *a, LRect r, const char *text, const char *action);
void page_heading(App *a, const char *title, const char *subtitle);
void app_nav(App *a, Page page);
void app_play_track(App *a, const Track *t);
void app_toast(App *a, const char *text);

#endif
