/*
 * gui_theme.c - Theme implementations (simplified for Nuklear v4.13.4).
 */
#include "gui_theme.h"
#include <nuklear.h>

/* Theme color arrays - using direct struct initialization with constants */
static const struct nk_color THEME_COLORS[5][16] = {
    /* MIDNIGHT */
    {
        {7, 9, 15, 255},       /* bg */
        {11, 15, 25, 255},     /* bg2 */
        {18, 23, 36, 194},     /* surface */
        {27, 34, 52, 210},     /* surface2 */
        {13, 17, 28, 215},     /* panel */
        {255, 255, 255, 20},   /* border */
        {255, 255, 255, 41},   /* border_strong */
        {244, 247, 255, 255},  /* text */
        {155, 168, 197, 255},  /* text_dim */
        {104, 118, 154, 255},  /* text_faint */
        {124, 156, 255, 255},  /* accent */
        {124, 156, 255, 38},   /* accent_soft */
        {124, 156, 255, 92},   /* accent_line */
        {255, 114, 133, 255},  /* danger */
        {87, 217, 165, 255},   /* success */
        {243, 199, 109, 255},  /* warning */
    },
    /* GRAPHITE */
    {
        {12, 13, 15, 255},
        {18, 19, 22, 255},
        {25, 26, 30, 204},
        {34, 36, 41, 220},
        {17, 18, 21, 225},
        {255, 255, 255, 20},
        {255, 255, 255, 38},
        {243, 244, 246, 255},
        {164, 167, 176, 255},
        {109, 113, 123, 255},
        {183, 239, 134, 255},
        {183, 239, 134, 38},
        {183, 239, 134, 92},
        {255, 122, 134, 255},
        {103, 217, 162, 255},
        {233, 196, 106, 255},
    },
    /* PAPER */
    {
        {245, 243, 239, 255},
        {234, 231, 225, 255},
        {255, 255, 255, 184},
        {255, 255, 255, 230},
        {255, 255, 255, 204},
        {22, 23, 30, 23},
        {22, 23, 30, 46},
        {23, 25, 32, 255},
        {94, 99, 112, 255},
        {147, 153, 164, 255},
        {91, 91, 214, 255},
        {91, 91, 214, 38},
        {91, 91, 214, 92},
        {207, 63, 78, 255},
        {20, 133, 92, 255},
        {163, 111, 12, 255},
    },
    /* EMBER */
    {
        {23, 17, 12, 255},
        {33, 23, 15, 255},
        {43, 32, 23, 204},
        {55, 41, 29, 225},
        {32, 24, 17, 225},
        {255, 235, 205, 23},
        {255, 235, 205, 46},
        {250, 240, 220, 255},
        {200, 177, 144, 255},
        {146, 123, 96, 255},
        {233, 177, 94, 255},
        {233, 177, 94, 38},
        {233, 177, 94, 92},
        {255, 138, 128, 255},
        {127, 206, 156, 255},
        {244, 196, 109, 255},
    },
    /* FOREST */
    {
        {6, 17, 13, 255},
        {10, 24, 18, 255},
        {15, 37, 28, 199},
        {20, 47, 36, 220},
        {9, 28, 21, 225},
        {220, 255, 240, 20},
        {220, 255, 240, 41},
        {238, 250, 244, 255},
        {157, 198, 180, 255},
        {103, 143, 125, 255},
        {94, 224, 166, 255},
        {94, 224, 166, 38},
        {94, 224, 166, 92},
        {255, 125, 132, 255},
        {110, 231, 183, 255},
        {231, 198, 107, 255},
    },
};

const lm_gui_theme LM_GUI_THEMES[5] = {
    {
        .name = "Midnight", .dark = true,
        .bg = {7, 9, 15, 255}, .bg2 = {11, 15, 25, 255},
        .surface = {18, 23, 36, 194}, .surface2 = {27, 34, 52, 210},
        .panel = {13, 17, 28, 215}, .border = {255, 255, 255, 20},
        .border_strong = {255, 255, 255, 41},
        .text = {244, 247, 255, 255}, .text_dim = {155, 168, 197, 255},
        .text_faint = {104, 118, 154, 255},
        .accent = {124, 156, 255, 255}, .accent_soft = {124, 156, 255, 38},
        .accent_line = {124, 156, 255, 92},
        .danger = {255, 114, 133, 255}, .success = {87, 217, 165, 255},
        .warning = {243, 199, 109, 255},
        .radius = 10.0f, .spacing = 8.0f, .font_scale = 1.0f,
        .panel_padding = 12.0f, .window_padding = 16.0f,
    },
    {
        .name = "Graphite", .dark = true,
        .bg = {12, 13, 15, 255}, .bg2 = {18, 19, 22, 255},
        .surface = {25, 26, 30, 204}, .surface2 = {34, 36, 41, 220},
        .panel = {17, 18, 21, 225}, .border = {255, 255, 255, 20},
        .border_strong = {255, 255, 255, 38},
        .text = {243, 244, 246, 255}, .text_dim = {164, 167, 176, 255},
        .text_faint = {109, 113, 123, 255},
        .accent = {183, 239, 134, 255}, .accent_soft = {183, 239, 134, 38},
        .accent_line = {183, 239, 134, 92},
        .danger = {255, 122, 134, 255}, .success = {103, 217, 162, 255},
        .warning = {233, 196, 106, 255},
        .radius = 10.0f, .spacing = 8.0f, .font_scale = 1.0f,
        .panel_padding = 12.0f, .window_padding = 16.0f,
    },
    {
        .name = "Paper", .dark = false,
        .bg = {245, 243, 239, 255}, .bg2 = {234, 231, 225, 255},
        .surface = {255, 255, 255, 184}, .surface2 = {255, 255, 255, 230},
        .panel = {255, 255, 255, 204}, .border = {22, 23, 30, 23},
        .border_strong = {22, 23, 30, 46},
        .text = {23, 25, 32, 255}, .text_dim = {94, 99, 112, 255},
        .text_faint = {147, 153, 164, 255},
        .accent = {91, 91, 214, 255}, .accent_soft = {91, 91, 214, 38},
        .accent_line = {91, 91, 214, 92},
        .danger = {207, 63, 78, 255}, .success = {20, 133, 92, 255},
        .warning = {163, 111, 12, 255},
        .radius = 10.0f, .spacing = 8.0f, .font_scale = 1.0f,
        .panel_padding = 12.0f, .window_padding = 16.0f,
    },
    {
        .name = "Ember", .dark = true,
        .bg = {23, 17, 12, 255}, .bg2 = {33, 23, 15, 255},
        .surface = {43, 32, 23, 204}, .surface2 = {55, 41, 29, 225},
        .panel = {32, 24, 17, 225}, .border = {255, 235, 205, 23},
        .border_strong = {255, 235, 205, 46},
        .text = {250, 240, 220, 255}, .text_dim = {200, 177, 144, 255},
        .text_faint = {146, 123, 96, 255},
        .accent = {233, 177, 94, 255}, .accent_soft = {233, 177, 94, 38},
        .accent_line = {233, 177, 94, 92},
        .danger = {255, 138, 128, 255}, .success = {127, 206, 156, 255},
        .warning = {244, 196, 109, 255},
        .radius = 10.0f, .spacing = 8.0f, .font_scale = 1.0f,
        .panel_padding = 12.0f, .window_padding = 16.0f,
    },
    {
        .name = "Forest", .dark = true,
        .bg = {6, 17, 13, 255}, .bg2 = {10, 24, 18, 255},
        .surface = {15, 37, 28, 199}, .surface2 = {20, 47, 36, 220},
        .panel = {9, 28, 21, 225}, .border = {220, 255, 240, 20},
        .border_strong = {220, 255, 240, 41},
        .text = {238, 250, 244, 255}, .text_dim = {157, 198, 180, 255},
        .text_faint = {103, 143, 125, 255},
        .accent = {94, 224, 166, 255}, .accent_soft = {94, 224, 166, 38},
        .accent_line = {94, 224, 166, 92},
        .danger = {255, 125, 132, 255}, .success = {110, 231, 183, 255},
        .warning = {231, 198, 107, 255},
        .radius = 10.0f, .spacing = 8.0f, .font_scale = 1.0f,
        .panel_padding = 12.0f, .window_padding = 16.0f,
    },
};

void lm_gui_apply_theme(struct nk_context *ctx, const lm_gui_theme *theme)
{
    if (!ctx || !theme) return;

    struct nk_style *s = &ctx->style;

    /* Window */
    s->window.background = theme->bg;
    s->window.fixed_background = nk_style_item_color(theme->bg);
    s->window.border_color = theme->border;
    s->window.border = 1.0f;
    s->window.rounding = theme->radius;
    s->window.padding = nk_vec2(theme->window_padding, theme->window_padding);
    s->window.spacing = nk_vec2(theme->spacing, theme->spacing);
    s->window.scrollbar_size = nk_vec2(8, 8);
    s->window.min_size = nk_vec2(200, 150);

    /* Menu (for popups/contextual) */
    s->window.menu_border_color = theme->border;
    s->window.menu_border = 1.0f;
    s->window.menu_padding = nk_vec2(theme->panel_padding, theme->panel_padding);

    /* Button */
    s->button.rounding = theme->radius;
    s->button.padding = nk_vec2(12, 6);
    s->button.touch_padding = nk_vec2(0, 0);
    s->button.border = 0;
    s->button.normal = nk_style_item_color(theme->surface2);
    s->button.hover = nk_style_item_color(theme->accent_soft);
    s->button.active = nk_style_item_color(theme->accent_line);
    s->button.text_normal = theme->text;
    s->button.text_hover = theme->accent;
    s->button.text_active = theme->text;
    s->button.text_alignment = NK_TEXT_CENTERED;

    /* Toggle / Checkbox / Option */
    s->checkbox.normal = nk_style_item_color(theme->surface2);
    s->checkbox.hover = nk_style_item_color(theme->accent_soft);
    s->checkbox.active = nk_style_item_color(theme->accent_line);
    s->checkbox.border_color = theme->border_strong;
    s->checkbox.cursor_normal = nk_style_item_color(theme->accent);
    s->checkbox.cursor_hover = nk_style_item_color(theme->accent);
    s->checkbox.text_normal = theme->text;
    s->checkbox.text_hover = theme->text;
    s->checkbox.text_active = theme->text;
    s->checkbox.padding = nk_vec2(4, 4);
    s->checkbox.touch_padding = nk_vec2(0, 0);

    /* Selectable */
    s->selectable.normal = nk_style_item_color(theme->surface2);
    s->selectable.hover = nk_style_item_color(theme->accent_soft);
    s->selectable.pressed = nk_style_item_color(theme->accent_line);
    s->selectable.text_normal = theme->text;
    s->selectable.text_hover = theme->text;
    s->selectable.text_pressed = theme->text;
    s->selectable.padding = nk_vec2(8, 6);
    s->selectable.rounding = theme->radius;

    /* Slider */
    s->slider.normal = nk_style_item_color(theme->border);
    s->slider.hover = nk_style_item_color(theme->accent_line);
    s->slider.active = nk_style_item_color(theme->accent);
    s->slider.border_color = theme->border;
    s->slider.cursor_normal = nk_style_item_color(theme->accent);
    s->slider.cursor_hover = nk_style_item_color(theme->accent);
    s->slider.cursor_active = nk_style_item_color(theme->accent);
    s->slider.cursor_size = nk_vec2(16, 16);
    s->slider.padding = nk_vec2(0, 0);
    s->slider.spacing = nk_vec2(4, 4);
    s->slider.rounding = 4.0f;

    /* Progress */
    s->progress.normal = nk_style_item_color(theme->accent);
    s->progress.hover = nk_style_item_color(theme->accent);
    s->progress.active = nk_style_item_color(theme->accent);
    s->progress.border_color = theme->border;
    s->progress.cursor_normal = nk_style_item_color(theme->accent);
    s->progress.cursor_hover = nk_style_item_color(theme->accent);
    s->progress.cursor_active = nk_style_item_color(theme->accent);
    s->progress.rounding = 4.0f;
    s->progress.padding = nk_vec2(4, 4);

    /* Scrollbar */
    s->scrollh.normal = nk_style_item_color(theme->surface);
    s->scrollh.hover = nk_style_item_color(theme->surface2);
    s->scrollh.active = nk_style_item_color(theme->accent_soft);
    s->scrollh.border_color = theme->border;
    s->scrollh.cursor_normal = nk_style_item_color(theme->border_strong);
    s->scrollh.cursor_hover = nk_style_item_color(theme->accent);
    s->scrollh.cursor_active = nk_style_item_color(theme->accent);
    s->scrollh.rounding = 4.0f;

    s->scrollv = s->scrollh;

    /* Edit / Input */
    s->edit.normal = nk_style_item_color(theme->surface);
    s->edit.hover = nk_style_item_color(theme->surface2);
    s->edit.active = nk_style_item_color(theme->surface2);
    s->edit.border_color = theme->border;
    s->edit.border = 1.0f;
    s->edit.rounding = theme->radius;
    s->edit.cursor_normal = theme->accent;
    s->edit.cursor_hover = theme->accent;
    s->edit.cursor_text_normal = theme->text;
    s->edit.cursor_text_hover = theme->text;
    s->edit.text_normal = theme->text;
    s->edit.text_hover = theme->text;
    s->edit.text_active = theme->text;
    s->edit.selected_normal = theme->accent_soft;
    s->edit.selected_hover = theme->accent_soft;
    s->edit.selected_text_normal = theme->text;
    s->edit.selected_text_hover = theme->text;
    s->edit.padding = nk_vec2(8, 6);
    s->edit.row_padding = 4.0f;

    /* Property */
    s->property.normal = nk_style_item_color(theme->surface);
    s->property.hover = nk_style_item_color(theme->surface2);
    s->property.active = nk_style_item_color(theme->surface2);
    s->property.border_color = theme->border;
    s->property.border = 1.0f;
    s->property.rounding = theme->radius;
    s->property.padding = nk_vec2(8, 6);
    s->property.label_normal = theme->text_dim;
    s->property.label_hover = theme->text;
    s->property.label_active = theme->text;
    s->property.sym_left = NK_SYMBOL_TRIANGLE_LEFT;
    s->property.sym_right = NK_SYMBOL_TRIANGLE_RIGHT;

    /* Combo */
    s->combo.normal = nk_style_item_color(theme->surface);
    s->combo.hover = nk_style_item_color(theme->surface2);
    s->combo.active = nk_style_item_color(theme->surface2);
    s->combo.border_color = theme->border;
    s->combo.border = 1.0f;
    s->combo.rounding = theme->radius;
    s->combo.button_padding = nk_vec2(8, 6);
    s->combo.content_padding = nk_vec2(8, 6);
    s->combo.spacing = nk_vec2(0, 2);

    /* Tab */
    s->tab.background = nk_style_item_color(theme->bg);
    s->tab.border_color = theme->border;
    s->tab.border = 1.0f;
    s->tab.rounding = theme->radius;
    s->tab.padding = nk_vec2(16, 8);
    s->tab.spacing = nk_vec2(4, 4);
    s->tab.text = theme->text_dim;
    s->tab.sym_minimize = NK_SYMBOL_TRIANGLE_DOWN;
    s->tab.sym_maximize = NK_SYMBOL_TRIANGLE_UP;

    /* Window menu */
    s->window.menu_border_color = theme->border;
    s->window.menu_border = 1.0f;
    s->window.menu_padding = nk_vec2(theme->panel_padding, theme->panel_padding);

    /* Text */
    s->text.color = theme->text;
    s->text.padding = nk_vec2(0, 0);

    float scale = theme->font_scale;
    (void)scale;
}

const lm_gui_theme *lm_gui_theme_by_id(int id)
{
    if (id < 0 || id >= 5) id = 0;
    return &LM_GUI_THEMES[id];
}