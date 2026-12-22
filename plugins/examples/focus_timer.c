/*
 * focus_timer.c - example Lite Music plugin.
 *
 * Adds a "Focus Timer" button to the sidebar. The button opens a panel for
 * focus sessions, a custom sleep timer and simple playback controls.
 */
#include "litemusic/lm_plugin.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>

static const LmHost *H = NULL;
static float g_custom_minutes = 25.0f;

static const char *button_label(int index)
{
    return index == 0 ? "Focus Timer" : NULL;
}

static const char *button_hint(int index)
{
    return index == 0 ? "Focus sessions, breaks and playback" : NULL;
}

static int button_icon(int index)
{
    (void)index;
    return LM_ICON_CLOCK;
}

static void fmt_time(double seconds, char *buf, size_t size)
{
    int s = seconds > 0.0 ? (int)seconds : 0;
    snprintf(buf, size, "%d:%02d", s / 60, s % 60);
}

static void start_timer(int minutes, const char *message)
{
    if (minutes < 1) {
        minutes = 1;
    }
    if (minutes > 120) {
        minutes = 120;
    }
    H->set_sleep_timer(H->userdata, minutes);
    H->toast(H->userdata, message);
}

static void focus_panel(int index, const LmUi *ui)
{
    void *c = ui->ctx;
    char value[64];
    char status[160];
    char t1[24];
    char t2[24];
    const char *title;
    const char *artist;
    double remaining;
    int minutes;
    int picked;

    (void)index;
    if (H == NULL) {
        return;
    }
    ui->heading(c, "Focus & Sleep",
                "Set a focus session or a quick break. Music pauses when time runs out.");

    ui->section(c, "Quick sessions");
    {
        static const char *quick[] = {"25 min focus", "5 min break",
                                      "45 min focus", "Stop"};
        picked = ui->button_row(c, quick, 4, LM_BUTTON_SOFT);
    }
    if (picked == 0) {
        g_custom_minutes = 25.0f;
        start_timer(25, "Focus session: music pauses in 25 min");
    } else if (picked == 1) {
        g_custom_minutes = 5.0f;
        start_timer(5, "Focus break: music pauses in 5 min");
    } else if (picked == 2) {
        g_custom_minutes = 45.0f;
        start_timer(45, "Focus session: music pauses in 45 min");
    } else if (picked == 3) {
        H->set_sleep_timer(H->userdata, 0);
        H->toast(H->userdata, "Focus timer off");
    }

    ui->section(c, "Custom timer");
    snprintf(value, sizeof(value), "%d min", (int)lroundf(g_custom_minutes));
    g_custom_minutes = ui->slider(c, "Pause after", g_custom_minutes, 1.0f,
                                  120.0f, value);
    {
        static const char *actions[] = {"Start timer", "Stop timer"};
        picked = ui->button_row(c, actions, 2, LM_BUTTON_ACCENT);
    }
    if (picked == 0) {
        int m = (int)lroundf(g_custom_minutes);
        snprintf(status, sizeof(status),
                 "Focus timer: music pauses in %d min", m);
        start_timer(m, status);
    } else if (picked == 1) {
        H->set_sleep_timer(H->userdata, 0);
        H->toast(H->userdata, "Focus timer off");
    }

    minutes = H->sleep_minutes(H->userdata);
    remaining = H->sleep_remaining_seconds(H->userdata);
    if (remaining > 0.5) {
        snprintf(status, sizeof(status), "Timer running: %d min left.",
                 minutes > 0 ? minutes : 1);
        ui->text(c, status, LM_TEXT_OK);
    } else {
        ui->text(c, "No timer running. Pick a length above.", LM_TEXT_DIM);
    }

    ui->divider(c);
    ui->section(c, "Now playing");
    title = H->now_title(H->userdata);
    artist = H->now_artist(H->userdata);
    if (title == NULL || title[0] == '\0') {
        ui->text(c, "Nothing is playing yet.", LM_TEXT_DIM);
    } else {
        double pos = H->position_seconds(H->userdata);
        double dur = H->duration_seconds(H->userdata);
        int playing = H->is_playing(H->userdata);
        ui->text(c, title, LM_TEXT_ACCENT);
        ui->text(c, artist != NULL && artist[0] != '\0' ? artist : "Unknown artist",
                 LM_TEXT_DIM);
        fmt_time(pos, t1, sizeof(t1));
        fmt_time(dur, t2, sizeof(t2));
        snprintf(status, sizeof(status), "%s  ·  %s / %s",
                 playing ? "Playing" : "Paused", t1, t2);
        ui->text(c, status, playing ? LM_TEXT_OK : LM_TEXT_DIM);
        {
            static const char *transport[] = {"Play / pause", "Next",
                                              "Previous"};
            picked = ui->button_row(c, transport, 3, LM_BUTTON_SOFT);
        }
        if (picked == 0) {
            H->play_pause(H->userdata);
        } else if (picked == 1) {
            H->next(H->userdata);
        } else if (picked == 2) {
            H->prev(H->userdata);
        }
    }
    ui->space(c, 6.0f);
    ui->text(c, "The timer uses Lite Music's sleep timer, so it also shows in Settings.",
             LM_TEXT_DIM);
}

const LmPluginInfo *lm_plugin_info(const LmHost *host)
{
    static const LmPluginInfo info = {
        LM_PLUGIN_API_VERSION,
        "Focus Timer",
        "2.0.0",
        "Lite Music",
        "Focus sessions, a custom timer and playback controls in one panel.",
        1,
        button_label,
        button_hint,
        button_icon,
        focus_panel,
        NULL,
    };

    if (host != NULL) {
        H = host;
    }
    return &info;
}
