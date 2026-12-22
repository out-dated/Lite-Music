/*
 * studio_pack.c - example Lite Music plugin.
 *
 * Adds a "Sound Lab" button to the sidebar. The button opens a panel with
 * sound presets, tone sliders and a theme picker. Drop the built .dylib into
 * ~/Library/Application Support/LiteMusic/plugins and press "Reload plugins"
 * in Settings > Plugins.
 */
#include "litemusic/lm_plugin.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>

static const LmHost *H = NULL;

static const char *button_label(int index)
{
    return index == 0 ? "Sound Lab" : NULL;
}

static const char *button_hint(int index)
{
    return index == 0 ? "Presets, tone controls and app theme" : NULL;
}

static int button_icon(int index)
{
    (void)index;
    return LM_ICON_SLIDERS;
}

static void apply_sound(const LmHost *host, double bass, double treble,
                        double gain, double speed, const char *message)
{
    host->set_dsp(host->userdata, bass, treble, gain, speed);
    if (message != NULL) {
        host->toast(host->userdata, message);
    }
}

static void sound_panel(int index, const LmUi *ui)
{
    void *c = ui->ctx;
    double bass = 0.0;
    double treble = 0.0;
    double gain = 0.0;
    double speed = 1.0;
    double orig_bass;
    double orig_treble;
    double orig_gain;
    double orig_speed;
    double base_bass;
    double base_treble;
    double base_gain;
    double base_speed;
    char value[32];
    const char *theme_names[16];
    int theme_n;
    int theme_now;
    int theme_pick;
    int picked;
    int i;

    (void)index;
    if (H == NULL) {
        return;
    }
    H->get_dsp(H->userdata, &bass, &treble, &gain, &speed);
    orig_bass = bass;
    orig_treble = treble;
    orig_gain = gain;
    orig_speed = speed;

    ui->heading(c, "Tune your sound",
                "Pick a preset, move a slider, or change the app look.");
    ui->section(c, "Presets");
    {
        static const char *presets[] = {"Bass boost", "Vocal clarity", "Flat",
                                        "Night"};
        picked = ui->button_row(c, presets, 4, LM_BUTTON_SOFT);
    }
    if (picked == 0) {
        bass = 5.0;
        treble = 1.5;
        gain = -1.0;
        speed = 1.0;
        apply_sound(H, bass, treble, gain, speed, "Sound Lab: Bass boost");
    } else if (picked == 1) {
        bass = -1.0;
        treble = 3.0;
        gain = 0.5;
        speed = 1.0;
        apply_sound(H, bass, treble, gain, speed, "Sound Lab: Vocal clarity");
    } else if (picked == 2) {
        bass = 0.0;
        treble = 0.0;
        gain = 0.0;
        speed = 1.0;
        apply_sound(H, bass, treble, gain, speed, "Sound Lab: Flat sound");
    } else if (picked == 3) {
        bass = 2.0;
        treble = -1.0;
        gain = -4.0;
        speed = 1.0;
        apply_sound(H, bass, treble, gain, speed, "Sound Lab: Night mode");
    }
    base_bass = bass;
    base_treble = treble;
    base_gain = gain;
    base_speed = speed;

    ui->section(c, "Fine tune");
    snprintf(value, sizeof(value), "%.1f dB", base_bass);
    bass = ui->slider(c, "Bass", (float)base_bass, -12.0f, 12.0f, value);
    snprintf(value, sizeof(value), "%.1f dB", base_treble);
    treble = ui->slider(c, "Treble", (float)base_treble, -12.0f, 12.0f, value);
    snprintf(value, sizeof(value), "%.1f dB", base_gain);
    gain = ui->slider(c, "Preamp", (float)base_gain, -12.0f, 12.0f, value);
    snprintf(value, sizeof(value), "%.2fx", base_speed);
    speed = ui->slider(c, "Speed", (float)base_speed, 0.5f, 2.0f, value);
    if (fabs(bass - orig_bass) > 0.002 || fabs(treble - orig_treble) > 0.002 ||
        fabs(gain - orig_gain) > 0.002 || fabs(speed - orig_speed) > 0.002) {
        H->set_dsp(H->userdata, bass, treble, gain, speed);
    }

    ui->section(c, "App look");
    theme_n = H->theme_count(H->userdata);
    if (theme_n < 0) {
        theme_n = 0;
    }
    if (theme_n > 16) {
        theme_n = 16;
    }
    for (i = 0; i < theme_n; i++) {
        theme_names[i] = H->theme_name(H->userdata, i);
    }
    theme_now = H->theme_preset(H->userdata);
    theme_pick = ui->choice(c, "Theme", theme_names, theme_n, theme_now);
    if (theme_pick != theme_now) {
        H->set_theme(H->userdata, theme_pick);
        H->toast(H->userdata, H->theme_name(H->userdata, theme_pick));
    }
    ui->space(c, 6.0f);
    ui->text(c, "Changes apply at once. Close this panel with the X or Esc.",
             LM_TEXT_DIM);
}

const LmPluginInfo *lm_plugin_info(const LmHost *host)
{
    static const LmPluginInfo info = {
        LM_PLUGIN_API_VERSION,
        "Studio Pack",
        "2.0.0",
        "Lite Music",
        "Sound presets, tone controls and theme choice in one panel.",
        1,
        button_label,
        button_hint,
        button_icon,
        sound_panel,
        NULL,
    };

    if (host != NULL) {
        H = host;
    }
    return &info;
}
