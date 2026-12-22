/*
 * plugins.h - loads Lite Music plugin libraries and exposes their buttons.
 */
#ifndef LM_PLUGINS_H
#define LM_PLUGINS_H

#include "lm.h"

#include "litemusic/lm_plugin.h"

#define LM_PLUGIN_MAX 16
#define LM_PLUGIN_BUTTON_MAX 96
#define LM_PLUGIN_DIRS 4

struct App;

typedef struct PluginButton {
    int plugin;
    int index;
    int icon;
    char label[96];
    char hint[192];
} PluginButton;

typedef struct Plugins {
    void *handles[LM_PLUGIN_MAX];
    const LmPluginInfo *info[LM_PLUGIN_MAX];
    char paths[LM_PLUGIN_MAX][1024];
    int count;

    PluginButton buttons[LM_PLUGIN_BUTTON_MAX];
    int button_count;

    char dirs[LM_PLUGIN_DIRS][1024];
    int dir_count;

    char errors[8][256];
    int error_count;
} Plugins;

void plugins_init(Plugins *p, struct App *a);
void plugins_reload(Plugins *p, struct App *a);
void plugins_shutdown(Plugins *p);

/* Open the panel for a global button index (0..button_count-1). */
void plugins_open_button(Plugins *p, struct App *a, int button_index);
void plugins_close_panel(struct App *a);

/* Draw the open plugin panel inside the given view. The caller draws the
 * panel frame and header. */
void plugins_draw_panel(Plugins *p, struct App *a, LRect view);

/* Map a public LmIcon value to an app icon. */
Ico plugins_icon(int lm_icon);

#endif
