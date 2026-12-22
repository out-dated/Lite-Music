/*
 * lm_plugin.h - public C ABI for Lite Music plugins.
 *
 * A plugin is a macOS dynamic library (.dylib) that exports one symbol:
 *
 *     const LmPluginInfo *lm_plugin_info(const LmHost *host);
 *
 * A plugin adds one or more buttons to the app. A button opens a panel made
 * by the plugin. The panel callback runs every frame and draws its controls
 * through the LmUi helpers (headings, buttons, sliders, toggles, choices and
 * text fields). The host handles layout, input, theming and scrolling.
 *
 * The LmHost pointer stays valid until the plugin is unloaded. The LmUi
 * pointer is valid only during one panel callback; do not store it.
 *
 * Build an example:
 *     clang -std=c17 -O2 -fPIC -dynamiclib \
 *         -Iinclude plugins/examples/studio_pack.c \
 *         -o "$HOME/Library/Application Support/LiteMusic/plugins/studio_pack.dylib"
 */
#ifndef LITEMUSIC_LM_PLUGIN_H
#define LITEMUSIC_LM_PLUGIN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LM_PLUGIN_API_VERSION 2u
#define LM_PLUGIN_MAX_BUTTONS 8

/* Button icons. The host maps these to the app icon set. */
typedef enum {
    LM_ICON_PLUGIN = 0,
    LM_ICON_EQ,
    LM_ICON_CLOCK,
    LM_ICON_SLIDERS,
    LM_ICON_HEART,
    LM_ICON_FOLDER,
    LM_ICON_INFO,
    LM_ICON_DISC
} LmIcon;

/* Styles for LmUi.button and LmUi.button_row. */
enum {
    LM_BUTTON_ACCENT = 0,
    LM_BUTTON_SOFT,
    LM_BUTTON_GHOST,
    LM_BUTTON_DANGER
};

/* Styles for LmUi.text. */
enum {
    LM_TEXT_NORMAL = 0,
    LM_TEXT_DIM,
    LM_TEXT_ACCENT,
    LM_TEXT_OK,
    LM_TEXT_WARN
};

/*
 * Panel building helpers. Each call draws one control and moves the cursor
 * down. Use the same call order on every frame so controls keep their state.
 */
typedef struct LmUi {
    void *ctx; /* host state, pass it back to every call */

    /* Large title and optional one-line subtitle. */
    void (*heading)(void *ctx, const char *title, const char *subtitle);

    /* Small accent heading that starts a group of controls. */
    void (*section)(void *ctx, const char *title);

    /* One line of text. style is LM_TEXT_*. */
    void (*text)(void *ctx, const char *text, int style);

    /* One button. Returns 1 when clicked. style is LM_BUTTON_*. */
    int (*button)(void *ctx, const char *label, int style);

    /* A row of buttons that wraps to the next line. Returns the clicked
     * index, or -1 when none was clicked. Up to 8 labels. */
    int (*button_row)(void *ctx, const char *const *labels, int count,
                      int style);

    /* Slider with a label and value text. Returns the new value. */
    float (*slider)(void *ctx, const char *label, float value, float min,
                    float max, const char *value_text);

    /* Toggle switch with a label and optional hint. Returns the new state. */
    int (*toggle)(void *ctx, const char *label, const char *hint, int value);

    /* Option chips with one selected item. Returns the selected index. */
    int (*choice)(void *ctx, const char *label, const char *const *options,
                  int count, int selected);

    /* Text input. text_size must be 256 or less. Returns 1 when the text
     * changed or Enter was pressed. */
    int (*text_field)(void *ctx, const char *label, char *text, int text_size,
                      const char *placeholder);

    void (*divider)(void *ctx);
    void (*space)(void *ctx, float height);
} LmUi;

typedef struct LmHost {
    uint32_t api_version;
    void *userdata;

    /* Actions on the player. */
    void (*play_pause)(void *userdata);
    void (*next)(void *userdata);
    void (*prev)(void *userdata);
    void (*shuffle)(void *userdata);
    void (*set_volume)(void *userdata, int volume); /* 0..100 */
    void (*set_dsp)(void *userdata, double bass_db, double treble_db,
                    double gain_db, double speed);
    void (*get_dsp)(void *userdata, double *bass_db, double *treble_db,
                    double *gain_db, double *speed); /* any pointer may be NULL */
    void (*set_sleep_timer)(void *userdata, int minutes); /* 0 turns it off */
    int (*sleep_minutes)(void *userdata);         /* 0 when off */
    double (*sleep_remaining_seconds)(void *userdata);
    void (*set_theme)(void *userdata, int preset);
    int (*theme_count)(void *userdata);
    const char *(*theme_name)(void *userdata, int preset);
    int (*theme_preset)(void *userdata);
    void (*toggle_lyrics)(void *userdata);
    void (*open_search)(void *userdata, const char *query);

    /* Read-only player state. Returned strings stay valid until the next
     * track change, so copy them before you keep them. */
    const char *(*now_title)(void *userdata);
    const char *(*now_artist)(void *userdata);
    double (*position_seconds)(void *userdata);
    double (*duration_seconds)(void *userdata);
    int (*is_playing)(void *userdata);
    int (*volume)(void *userdata);

    /* Show a short message at the bottom of the window. */
    void (*toast)(void *userdata, const char *message);
} LmHost;

typedef struct LmPluginInfo {
    uint32_t api_version; /* must equal LM_PLUGIN_API_VERSION */
    const char *name;
    const char *version;
    const char *author;
    const char *description;
    int button_count;                    /* 1..LM_PLUGIN_MAX_BUTTONS */
    const char *(*button_label)(int index);
    const char *(*button_hint)(int index); /* optional one-line description */
    int (*button_icon)(int index);         /* optional LmIcon, 0 when NULL */
    void (*panel)(int index, const LmUi *ui); /* draw the panel for a button */
    void (*shutdown)(void);                /* optional, called before unload */
} LmPluginInfo;

/* The one symbol every plugin must export. */
const LmPluginInfo *lm_plugin_info(const LmHost *host);

#ifdef __cplusplus
}
#endif

#endif
