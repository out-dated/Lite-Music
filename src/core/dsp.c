#include "litemusic/dsp.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "litemusic/os_paths.h"
#include "litemusic/util.h"
#include "litemusic/win_compat.h"

#define LM_DSP_BASS_RANGE 12.0
#define LM_DSP_GAIN_RANGE 12.0
#define LM_DSP_SPEED_MIN 0.75
#define LM_DSP_SPEED_MAX 1.5

static double clamp_double(double value, double low, double high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

void lm_dsp_init(lm_dsp_settings *settings)
{
    if (settings == NULL) {
        return;
    }
    memset(settings, 0, sizeof(*settings));
    settings->speed = 1.0;
}

void lm_dsp_clamp(lm_dsp_settings *settings)
{
    if (settings == NULL) {
        return;
    }
    if (!isfinite(settings->bass_db)) {
        settings->bass_db = 0.0;
    }
    if (!isfinite(settings->treble_db)) {
        settings->treble_db = 0.0;
    }
    if (!isfinite(settings->gain_db)) {
        settings->gain_db = 0.0;
    }
    if (!isfinite(settings->speed)) {
        settings->speed = 1.0;
    }
    settings->bass_db = clamp_double(settings->bass_db, -LM_DSP_BASS_RANGE,
                                     LM_DSP_BASS_RANGE);
    settings->treble_db = clamp_double(settings->treble_db,
                                       -LM_DSP_BASS_RANGE,
                                       LM_DSP_BASS_RANGE);
    settings->gain_db = clamp_double(settings->gain_db, -LM_DSP_GAIN_RANGE,
                                     LM_DSP_GAIN_RANGE);
    settings->speed = clamp_double(settings->speed, LM_DSP_SPEED_MIN,
                                   LM_DSP_SPEED_MAX);
    if (settings->normalize != 0) {
        settings->normalize = 1;
    }
    if (settings->pitch_semitones < -12) {
        settings->pitch_semitones = -12;
    }
    if (settings->pitch_semitones > 12) {
        settings->pitch_semitones = 12;
    }
}

int lm_dsp_build_af(const lm_dsp_settings *settings, char *buf, size_t size)
{
    char chain[512];
    size_t used = 0;
    int written;

    if (settings == NULL || buf == NULL || size == 0) {
        return -1;
    }
    /* Non-finite values are a programming error; refuse to hand mpv a
     * filter chain such as "bass=g=nan". */
    if (!isfinite(settings->bass_db) || !isfinite(settings->treble_db) ||
        !isfinite(settings->gain_db) || !isfinite(settings->speed)) {
        return -1;
    }
    buf[0] = '\0';
    chain[0] = '\0';

    if (settings->gain_db != 0.0) {
        written = snprintf(chain + used, sizeof(chain) - used, "%svolume=%.2fdB",
                           used > 0 ? "," : "", settings->gain_db);
        if (written < 0 || (size_t)written >= sizeof(chain) - used) {
            return -1;
        }
        used += (size_t)written;
    }
    if (settings->bass_db != 0.0) {
        written = snprintf(chain + used, sizeof(chain) - used, "%sbass=g=%.2f",
                           used > 0 ? "," : "", settings->bass_db);
        if (written < 0 || (size_t)written >= sizeof(chain) - used) {
            return -1;
        }
        used += (size_t)written;
    }
    if (settings->treble_db != 0.0) {
        written = snprintf(chain + used, sizeof(chain) - used,
                           "%streble=g=%.2f", used > 0 ? "," : "",
                           settings->treble_db);
        if (written < 0 || (size_t)written >= sizeof(chain) - used) {
            return -1;
        }
        used += (size_t)written;
    }
    if (settings->normalize != 0) {
        written = snprintf(chain + used, sizeof(chain) - used,
                           "%sloudnorm=I=-14:TP=-1.5:LRA=11",
                           used > 0 ? "," : "");
        if (written < 0 || (size_t)written >= sizeof(chain) - used) {
            return -1;
        }
        used += (size_t)written;
    }
    if (settings->pitch_semitones != 0) {
        double factor = pow(2.0, settings->pitch_semitones / 12.0);
        written = snprintf(chain + used, sizeof(chain) - used,
                           "%saresample=48000,asetrate=%.0f,aresample=48000,"
                           "atempo=%.4f",
                           used > 0 ? "," : "", 48000.0 * factor, 1.0 / factor);
        if (written < 0 || (size_t)written >= sizeof(chain) - used) {
            return -1;
        }
        used += (size_t)written;
    }
    if (used >= size) {
        return -1;
    }
    memcpy(buf, chain, used + 1);
    return 0;
}

char *lm_dsp_default_path(void)
{
#ifdef _WIN32
    char path[1024];
    char dir[1024];

    lm_os_config(dir, sizeof(dir));
    (void)snprintf(path, sizeof(path), "%s/audio.conf", dir);
#else
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    char path[1024];

    if (xdg != NULL && xdg[0] != '\0') {
        (void)snprintf(path, sizeof(path), "%s/litemusic/audio.conf", xdg);
    } else {
        (void)snprintf(path, sizeof(path), "%s/.config/litemusic/audio.conf",
                       home != NULL ? home : ".");
    }
#endif
    {
        char *out = NULL;
        if (lm_str_replace(&out, path) != 0) {
            return NULL;
        }
        return out;
    }
}

/* Create every parent folder of path. Returns 0 on success. */
static int make_parents(const char *path)
{
    char tmp[1024];
    size_t len;
    size_t i;

    len = strlen(path);
    if (len >= sizeof(tmp)) {
        return -1;
    }
    memcpy(tmp, path, len + 1);
    for (i = len; i > 0; i--) {
        if (tmp[i] == '/') {
            break;
        }
    }
    if (i == 0) {
        return 0;
    }
    tmp[i] = '\0';
    for (i = 1; tmp[i] != '\0'; i++) {
        if (tmp[i] != '/') {
            continue;
        }
        tmp[i] = '\0';
        if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
            return -1;
        }
        tmp[i] = '/';
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

lm_status lm_dsp_save(const lm_dsp_settings *settings, const char *path,
                      char err[LM_ERR_BUF])
{
    FILE *file;

    if (settings == NULL || path == NULL) {
        lm_err_set(err, "dsp: settings or path is NULL");
        return LM_ERR_INVALID_ARG;
    }
    if (make_parents(path) != 0) {
        lm_err_set(err, "dsp: cannot create the config folder");
        return LM_ERR_IO;
    }
    file = fopen(path, "w");
    if (file == NULL) {
        lm_err_set(err, "dsp: cannot write %s", path);
        return LM_ERR_IO;
    }
    (void)fprintf(file, "bass_db=%.2f\n", settings->bass_db);
    (void)fprintf(file, "treble_db=%.2f\n", settings->treble_db);
    (void)fprintf(file, "gain_db=%.2f\n", settings->gain_db);
    (void)fprintf(file, "normalize=%d\n", settings->normalize);
    (void)fprintf(file, "speed=%.3f\n", settings->speed);
    (void)fprintf(file, "pitch_semitones=%d\n",
                  settings->pitch_semitones);
    if (fclose(file) != 0) {
        lm_err_set(err, "dsp: cannot finish writing %s", path);
        return LM_ERR_IO;
    }
    return LM_OK;
}

lm_status lm_dsp_load(lm_dsp_settings *settings, const char *path,
                      char err[LM_ERR_BUF])
{
    FILE *file;
    char line[256];

    if (settings == NULL || path == NULL) {
        lm_err_set(err, "dsp: settings or path is NULL");
        return LM_ERR_INVALID_ARG;
    }
    file = fopen(path, "r");
    if (file == NULL) {
        lm_err_set(err, "dsp: no saved settings");
        return LM_ERR_NOT_FOUND;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char *eq = strchr(line, '=');
        char *value;
        char *end = NULL;
        double number;

        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        value = eq + 1;
        while (*value == ' ' || *value == '\t') {
            value++;
        }
        number = strtod(value, &end);
        if (end == value) {
            continue;
        }
        /* strtod accepts "nan" and "inf". Reject them before any integer
         * conversion, which would otherwise be undefined behaviour. */
        if (!isfinite(number)) {
            continue;
        }
        if (strcmp(line, "bass_db") == 0) {
            settings->bass_db = number;
        } else if (strcmp(line, "treble_db") == 0) {
            settings->treble_db = number;
        } else if (strcmp(line, "gain_db") == 0) {
            settings->gain_db = number;
        } else if (strcmp(line, "normalize") == 0) {
            settings->normalize = number != 0.0;
        } else if (strcmp(line, "speed") == 0) {
            settings->speed = number;
        } else if (strcmp(line, "pitch_semitones") == 0) {
            if (number < -12.0) {
                number = -12.0;
            }
            if (number > 12.0) {
                number = 12.0;
            }
            settings->pitch_semitones = (int)number;
        }
    }
    (void)fclose(file);
    lm_dsp_clamp(settings);
    return LM_OK;
}

void lm_dsp_preset(lm_dsp_settings *settings, int preset)
{
    if (settings == NULL) {
        return;
    }
    lm_dsp_init(settings);
    switch (preset) {
    case 1: /* Bass Boost */
        settings->bass_db = 6.0;
        settings->treble_db = 1.0;
        settings->gain_db = -2.0;
        break;
    case 2: /* Vocal */
        settings->bass_db = -3.0;
        settings->treble_db = 2.0;
        settings->gain_db = 2.0;
        break;
    case 3: /* Normalized */
        settings->normalize = 1;
        settings->gain_db = -1.0;
        break;
    default:
        break;
    }
    lm_dsp_clamp(settings);
}

const char *lm_dsp_preset_name(int preset)
{
    switch (preset) {
    case 1:
        return "Bass boost";
    case 2:
        return "Vocal";
    case 3:
        return "Normalized";
    default:
        return "Neutral";
    }
}
