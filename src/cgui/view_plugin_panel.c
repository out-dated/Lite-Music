#include "views.h"

#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * view_plugin_panel.c - the app-owned sheet around a plugin-made panel.
 *
 * A plugin declares buttons. A click on a sidebar or Settings button opens
 * this sheet. The sheet draws the frame and header, then calls the plugin's
 * panel() callback to draw its controls inside the scrolling content area.
 */
void view_plugin_panel(App *a)
{
    Plugins *p = &a->plugins;
    float t = ease_out_cubic(clampf(a->plugin_panel_anim, 0.0f, 1.0f));
    int pi = a->plugin_panel_plugin;
    int bi = a->plugin_panel_button;
    const LmPluginInfo *info;
    const char *name = "Plugin";
    const char *title = "Plugin";
    const char *hint = "";
    int icon = 0;
    float pw;
    float ph;
    LRect panel;
    LRect view;
    LRect close_r;
    LRect icon_box;
    float text_x;
    float text_w;
    bool clicked_close;

    if (pi < 0 || pi >= p->count) {
        plugins_close_panel(a);
        return;
    }
    info = p->info[pi];
    if (info == NULL || info->panel == NULL || bi < 0 ||
        bi >= info->button_count) {
        plugins_close_panel(a);
        return;
    }
    if (info->name != NULL && info->name[0] != '\0') {
        name = info->name;
    }
    if (info->button_label != NULL) {
        const char *label = info->button_label(bi);
        if (label != NULL && label[0] != '\0') {
            title = label;
        }
    }
    if (info->button_hint != NULL) {
        const char *h = info->button_hint(bi);
        if (h != NULL) {
            hint = h;
        }
    }
    if (info->button_icon != NULL) {
        icon = info->button_icon(bi);
    }

    pw = minf(680.0f, (float)a->w - 72.0f);
    ph = minf(660.0f, (float)a->h - 56.0f);
    panel = rect(((float)a->w - pw) * 0.5f,
                 ((float)a->h - ph) * 0.5f + (1.0f - t) * 14.0f, pw, ph);

    /* Dim the app behind the plugin panel. */
    gfx_rect(a->g, rect(0.0f, 0.0f, (float)a->w, (float)a->h), 0.0f,
             col_rgba(0.0f, 0.0f, 0.0f, 0.56f * t));
    gfx_shadow(a->g, panel, 22.0f, 30.0f, 12.0f,
               col_alpha(TH.shadow, TH.shadow.a * t));
    gfx_rect(a->g, panel, 22.0f, theme_fill(TH.panel_solid, 0.99f));
    gfx_border(a->g, panel, 22.0f, 1.0f, col_alpha(TH.stroke_hi, 0.92f));

    /* Header: plugin icon, plugin name, button label and hint. */
    icon_box = rect(panel.x + 24.0f, panel.y + 22.0f, 42.0f, 42.0f);
    gfx_rect(a->g, icon_box, 12.0f, col_alpha(TH.accent, 0.16f));
    gfx_border(a->g, icon_box, 12.0f, 1.0f, col_alpha(TH.accent_border, 0.65f));
    icon_draw(a->g, &a->icons, plugins_icon(icon),
              rect(icon_box.x + 10.0f, icon_box.y + 10.0f, 22.0f, 22.0f),
              TH.accent);

    text_x = panel.x + 80.0f;
    text_w = panel.w - 150.0f;
    font_text_weight(a->g, a->font,
                     rect(text_x, panel.y + 15.0f, text_w, 16.0f), 10.5f,
                     TH.accent, 0, name, 0.16f);
    font_text_weight(a->g, a->font,
                     rect(text_x, panel.y + 31.0f, text_w, 28.0f), 20.0f,
                     TH.text, 0, title, 0.24f);
    if (hint[0] != '\0') {
        font_text(a->g, a->font,
                  rect(text_x, panel.y + 60.0f, text_w, 18.0f), 11.5f,
                  TH.text_mute, 0, hint);
    }
    gfx_rect(a->g,
             rect(panel.x + 24.0f, panel.y + 94.0f, panel.w - 48.0f, 1.0f),
             0.5f, col_alpha(TH.stroke_hi, 0.7f));

    close_r = rect(panel.x + panel.w - 56.0f, panel.y + 20.0f, 36.0f, 36.0f);
    clicked_close = ui_icon_button_rect(&a->ctx, 11990, close_r, ICO_CLOSE,
                                        17.0f, TH.text_mute, TH.text, false);
    if (clicked_close) {
        plugins_close_panel(a);
        return;
    }

    view = rect(panel.x + 24.0f, panel.y + 104.0f, panel.w - 48.0f,
                panel.h - 124.0f);
    plugins_draw_panel(p, a, view);
}
