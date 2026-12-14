/*
 * dsp.h - audio filter settings for the libmpv backend.
 *
 * The settings are plain values. lm_dsp_build_af() turns them into an mpv
 * audio filter chain ("af" property):
 *   - gain_db      -> volume=<n>dB
 *   - bass_db      -> bass=g=<n>
 *   - treble_db    -> treble=g=<n>
 *   - normalize    -> loudnorm=I=-14:TP=-1.5:LRA=11
 *   - pitch        -> aresample/asetrate/atempo (duration kept)
 * Playback speed is not part of the chain: mpv has a "speed" property.
 *
 * Ranges: bass and gain -12..+12 dB, speed 0.75..1.5, pitch -12..+12
 * semitones. lm_dsp_clamp() enforces them.
 *
 * Persistence: one "key=value" line per field in a text file. Load keeps
 * the defaults for missing or invalid lines.
 */
#ifndef LITEMUSIC_DSP_H
#define LITEMUSIC_DSP_H

#include <stddef.h>

#include "litemusic/status.h"

typedef struct lm_dsp_settings {
    double bass_db;      /* -12..12, 0 is neutral */
    double treble_db;    /* -12..12, 0 is neutral */
    double gain_db;      /* -12..12 preamp */
    int normalize;       /* 0 off, 1 loudness normalization */
    double speed;        /* 0.75..1.5, 1.0 normal */
    int pitch_semitones; /* -12..12, 0 normal */
} lm_dsp_settings;

/* Neutral settings: all filters off, speed 1.0. */
void lm_dsp_init(lm_dsp_settings *settings);

/* Clamp every field into its range. Never fails. */
void lm_dsp_clamp(lm_dsp_settings *settings);

/* Build the mpv "af" value. A neutral setting gives an empty string.
 * Returns 0 on success, -1 when buf is too small. */
int lm_dsp_build_af(const lm_dsp_settings *settings, char *buf, size_t size);

/* "$XDG_CONFIG_HOME/litemusic/audio.conf", else
 * "$HOME/.config/litemusic/audio.conf". New heap string. */
char *lm_dsp_default_path(void);

/* Write the file. Creates the parent folder when needed. */
lm_status lm_dsp_save(const lm_dsp_settings *settings, const char *path,
                      char err[LM_ERR_BUF]);

/* Read the file. A missing file is not an error: defaults are kept and
 * LM_ERR_NOT_FOUND is returned. settings must be initialised. */
lm_status lm_dsp_load(lm_dsp_settings *settings, const char *path,
                      char err[LM_ERR_BUF]);

/* Names for presets: 0 neutral, 1 bass boost, 2 vocal, 3 normalized. */
void lm_dsp_preset(lm_dsp_settings *settings, int preset);
const char *lm_dsp_preset_name(int preset);
#define LM_DSP_PRESET_COUNT 4

#endif /* LITEMUSIC_DSP_H */
