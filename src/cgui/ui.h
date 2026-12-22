/*
 * ui.h - immediate-mode widgets. Small on purpose: one button, one slider,
 * one toggle, one field, one scroll view. Everything else is a view.
 */
#ifndef LM_UI_H
#define LM_UI_H

#include "font.h"
#include "gfx.h"
#include "icons.h"
#include "lm.h"

#define UI_ANIMS 512
#define UI_KEYS 24
#define UI_CHARS 48

typedef struct Ui {
    V2 mouse, mouse_prev;
    V2 press_at, release_at;
    bool down, down_prev;
    bool pressed_now; /* a press landed since the last frame */
    bool released, clicked, double_clicked;
    int press_seq, release_seq;
    int press_seen, release_seen;
    bool mouse_moved;
    float wheel;
    double click_time;

    int key[UI_KEYS];
    int key_count;
    unsigned int chars[UI_CHARS];
    int char_count;
    bool shift, cmd;

    int hot, active;
    int focus;
    bool focus_next;

    float dt, time;
    float anim_id[UI_ANIMS];
    float anim_val[UI_ANIMS];
    int anim_used[UI_ANIMS];

    const char *tooltip;
    LRect tooltip_at;
    float tooltip_time;

    double blink;
    bool in_scroll;
    bool clip_on; /* a scroll view is active: ignore hits outside `clip` */
    LRect clip;
    bool blocked; /* a modal sheet is open: background widgets ignore input */
    bool animating; /* a widget animation is still in motion this frame */
} Ui;

typedef struct Ctx {
    Gfx *g;
    Font *font;
    Icons *ic;
    Ui *ui;
} Ctx;

typedef struct Scroll {
    float y, target, vel;
    float content_h; /* last measured content height */
    float show; /* scrollbar visibility, faded in on hover/wheel */
    float drag_y; /* scroll position when a scrollbar drag starts */
    float drag_mouse; /* mouse y when a scrollbar drag starts */
    float drag_max; /* scroll range when a scrollbar drag starts */
    float drag_span; /* scrollbar travel when a scrollbar drag starts */
    bool dragging;
} Scroll;

typedef struct TextField {
    char text[256];
    int len;
    int caret;
    bool focused;
    float scroll;
} TextField;

typedef enum {
    BTN_PRIMARY = 0,
    BTN_SOFT,
    BTN_GHOST,
    BTN_ACCENT,
    BTN_DANGER
} BtnStyle;

void ui_init(Ui *ui);
void ui_begin(Ui *ui, float dt);
void ui_end(Ui *ui);

bool ui_hot(Ui *ui, LRect r);
float ui_anim(Ui *ui, int id, bool on, float speed);
bool ui_pressed(Ui *ui, int id, LRect r, bool enabled);

void ui_label(Ctx *c, LRect r, const char *text, float size, Col col,
              int align);
void ui_label_weight(Ctx *c, LRect r, const char *text, float size, Col col,
                     int align, float weight);

bool ui_button(Ctx *c, int id, LRect r, const char *label, Ico icon,
               BtnStyle style, bool enabled);
bool ui_icon_button(Ctx *c, int id, float cx, float cy, float size, Ico icon,
                    Col idle, Col hover, bool active);
bool ui_icon_button_rect(Ctx *c, int id, LRect r, Ico icon, float icon_size,
                         Col idle, Col hover, bool active);

bool ui_slider(Ctx *c, int id, LRect r, float *value, float min, float max,
               Col fill);
bool ui_toggle(Ctx *c, int id, LRect r, bool *on);

void ui_scroll_begin(Ctx *c, int id, LRect view, Scroll *s, float content_h);
void ui_scroll_end(Ctx *c, LRect view, Scroll *s, float content_h);

bool ui_textfield(Ctx *c, int id, LRect r, TextField *tf,
                  const char *placeholder, Ico icon);

void ui_divider(Ctx *c, LRect r);

/* tiny bars that dance while music plays */
void ui_equalizer(Ctx *c, LRect r, bool playing, float time, Col col);

float ui_measure(Ctx *c, float size, const char *text);

#endif
