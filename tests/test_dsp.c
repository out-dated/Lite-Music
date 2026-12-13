/* test_dsp: clamping, filter-chain construction, presets and persistence. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "litemusic/dsp.h"
#include "test_util.h"

static void test_neutral(void)
{
    lm_dsp_settings settings;
    char af[512];

    lm_dsp_init(&settings);
    CHECK(settings.bass_db == 0.0);
    CHECK(settings.gain_db == 0.0);
    CHECK(settings.normalize == 0);
    CHECK(settings.speed == 1.0);
    CHECK(settings.pitch_semitones == 0);

    CHECK(lm_dsp_build_af(&settings, af, sizeof(af)) == 0);
    CHECK_STR_EQ(af, "");
}

static void test_chain(void)
{
    lm_dsp_settings settings;
    char af[512];

    lm_dsp_init(&settings);
    settings.bass_db = 6.0;
    settings.gain_db = 2.0;
    settings.normalize = 1;
    settings.pitch_semitones = 12;

    CHECK(lm_dsp_build_af(&settings, af, sizeof(af)) == 0);
    CHECK(strstr(af, "volume=2.00dB") != NULL);
    CHECK(strstr(af, "bass=g=6.00") != NULL);
    CHECK(strstr(af, "loudnorm=I=-14:TP=-1.5:LRA=11") != NULL);
    CHECK(strstr(af, "asetrate=") != NULL);
    CHECK(strstr(af, "atempo=") != NULL);
}

static void test_clamp(void)
{
    lm_dsp_settings settings;
    char af[512];

    lm_dsp_init(&settings);
    settings.bass_db = 99.0;
    settings.gain_db = -99.0;
    settings.speed = 0.1;
    settings.pitch_semitones = 40;
    settings.normalize = 7;
    lm_dsp_clamp(&settings);

    CHECK(settings.bass_db == 12.0);
    CHECK(settings.gain_db == -12.0);
    CHECK(settings.speed == 0.75);
    CHECK(settings.pitch_semitones == 12);
    CHECK(settings.normalize == 1);

    settings.bass_db = 0.0;
    settings.gain_db = 0.0;
    settings.speed = 9.0;
    settings.pitch_semitones = -40;
    lm_dsp_clamp(&settings);
    CHECK(settings.speed == 1.5);
    CHECK(settings.pitch_semitones == -12);

    /* Non-finite values must not reach mpv as "bass=g=nan". */
    settings.bass_db = NAN;
    settings.gain_db = INFINITY;
    settings.speed = -NAN;
    lm_dsp_clamp(&settings);
    CHECK(settings.bass_db == 0.0);
    CHECK(settings.gain_db == 0.0);
    CHECK(settings.speed == 1.0);
    CHECK(lm_dsp_build_af(&settings, af, sizeof(af)) == 0);

    settings.bass_db = NAN;
    CHECK(lm_dsp_build_af(&settings, af, sizeof(af)) == -1);
}

static void test_presets(void)
{
    lm_dsp_settings settings;

    lm_dsp_preset(&settings, 1);
    CHECK(settings.bass_db == 6.0);
    CHECK(settings.gain_db == -2.0);
    CHECK_STR_EQ(lm_dsp_preset_name(1), "Bass boost");

    lm_dsp_preset(&settings, 3);
    CHECK(settings.normalize == 1);
    CHECK_STR_EQ(lm_dsp_preset_name(3), "Normalized");

    lm_dsp_preset(&settings, 99);
    CHECK(settings.bass_db == 0.0);
    CHECK(settings.speed == 1.0);
    CHECK_STR_EQ(lm_dsp_preset_name(99), "Neutral");
}

static void test_persistence(void)
{
    lm_dsp_settings saved;
    lm_dsp_settings loaded;
    char path[1024];
    char err[LM_ERR_BUF] = "";
    const char *tmp = getenv("TMPDIR");

    (void)snprintf(path, sizeof(path), "%s/litemusic-dsp-%ld.conf",
                   tmp != NULL ? tmp : "/tmp", (long)getpid());
    (void)unlink(path);

    lm_dsp_init(&loaded);
    CHECK(lm_dsp_load(&loaded, path, err) == LM_ERR_NOT_FOUND);

    lm_dsp_init(&saved);
    saved.bass_db = 4.0;
    saved.gain_db = -3.0;
    saved.normalize = 1;
    saved.speed = 1.25;
    saved.pitch_semitones = -5;
    CHECK(lm_dsp_save(&saved, path, err) == LM_OK);

    lm_dsp_init(&loaded);
    CHECK(lm_dsp_load(&loaded, path, err) == LM_OK);
    CHECK(loaded.bass_db == 4.0);
    CHECK(loaded.gain_db == -3.0);
    CHECK(loaded.normalize == 1);
    CHECK(loaded.speed == 1.25);
    CHECK(loaded.pitch_semitones == -5);

    (void)unlink(path);

    /* "nan"/"inf" must not survive the load. */
    {
        FILE *file = fopen(path, "w");
        CHECK(file != NULL);
        if (file != NULL) {
            (void)fputs("bass_db=nan\ngain_db=inf\nnormalize=nan\n"
                        "speed=-inf\npitch_semitones=inf\n", file);
            (void)fclose(file);
        }
        lm_dsp_init(&loaded);
        CHECK(lm_dsp_load(&loaded, path, err) == LM_OK);
        CHECK(loaded.bass_db == 0.0);
        CHECK(loaded.gain_db == 0.0);
        CHECK(loaded.normalize == 0);
        CHECK(loaded.speed == 1.0);
        CHECK(loaded.pitch_semitones == 0);
        (void)unlink(path);
    }
}

int main(void)
{
    test_neutral();
    test_chain();
    test_clamp();
    test_presets();
    test_persistence();
    return TEST_RESULT("test_dsp");
}
