#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

Theme TH;

#define THEME_MAX 8
static Theme from_palette;
static Theme to_palette;
static float blend = 1.0f;
static int current_preset = 0;
static const char *theme_names[THEME_MAX] = {
    "Obsidian", "White Frost", "Glacier", "Paper",
    "Ember",    "Forest",      "Graphite", "Noir"};

static Theme palette(int idx)
{
    Theme t;
    memset(&t, 0, sizeof(t));
    t.name = theme_names[idx % THEME_MAX];
    switch (idx % THEME_MAX) {
    case 0: /* Obsidian: white-tinted cobalt glass */
        t.dark = true;
        t.bg_top = col_hex(0x121826, 1.0f);
        t.bg_bottom = col_hex(0x0A0E18, 1.0f);
        t.bg_ambient = col_hex(0x2A3F66, 1.0f);
        t.panel = col_hex(0x1D2639, 0.78f);
        t.panel_hi = col_hex(0x2A3650, 0.90f);
        t.panel_solid = col_hex(0x151C2B, 1.0f);
        t.stroke = col_hex(0xFFFFFF, 0.10f);
        t.stroke_hi = col_hex(0xFFFFFF, 0.18f);
        t.text = col_hex(0xF4F7FF, 1.0f);
        t.text_dim = col_hex(0xC2CCE0, 1.0f);
        t.text_mute = col_hex(0x9AA7C0, 1.0f);
        t.text_faint = col_hex(0x74819B, 1.0f);
        t.accent = col_hex(0x86AEFF, 1.0f);
        t.accent_dim = col_hex(0x4A66A8, 1.0f);
        t.accent_soft = col_hex(0x86AEFF, 0.16f);
        t.accent_border = col_hex(0x86AEFF, 0.42f);
        t.ink = col_hex(0x0B1222, 1.0f);
        t.danger = col_hex(0xF27286, 1.0f);
        t.ok = col_hex(0x6BD6AA, 1.0f);
        t.cover_tint = col_hex(0x7694D8, 1.0f);
        t.shadow = col_hex(0x02040A, 0.42f);
        break;
    case 1: /* White Frost: bright milk glass */
        t.dark = false;
        t.bg_top = col_hex(0xFCFDFF, 1.0f);
        t.bg_bottom = col_hex(0xEAF1FA, 1.0f);
        t.bg_ambient = col_hex(0xD2E1F5, 1.0f);
        t.panel = col_hex(0xFFFFFF, 0.70f);
        t.panel_hi = col_hex(0xFFFFFF, 0.90f);
        t.panel_solid = col_hex(0xFFFFFF, 1.0f);
        t.stroke = col_hex(0x2C4C74, 0.14f);
        t.stroke_hi = col_hex(0x2C4C74, 0.26f);
        t.text = col_hex(0x14202F, 1.0f);
        t.text_dim = col_hex(0x42566E, 1.0f);
        t.text_mute = col_hex(0x5E738C, 1.0f);
        t.text_faint = col_hex(0x8495AC, 1.0f);
        t.accent = col_hex(0x2C70D0, 1.0f);
        t.accent_dim = col_hex(0x7EA7DE, 1.0f);
        t.accent_soft = col_hex(0x2C70D0, 0.13f);
        t.accent_border = col_hex(0x2C70D0, 0.42f);
        t.ink = col_hex(0xFFFFFF, 1.0f);
        t.danger = col_hex(0xC43C50, 1.0f);
        t.ok = col_hex(0x11825E, 1.0f);
        t.cover_tint = col_hex(0x6E9BE0, 1.0f);
        t.shadow = col_hex(0x38527A, 0.16f);
        break;
    case 2: /* Glacier: pale ice glass */
        t.dark = false;
        t.bg_top = col_hex(0xFAFDFF, 1.0f);
        t.bg_bottom = col_hex(0xE4F0FC, 1.0f);
        t.bg_ambient = col_hex(0xC0D6F0, 1.0f);
        t.panel = col_hex(0xFFFFFF, 0.66f);
        t.panel_hi = col_hex(0xFFFFFF, 0.88f);
        t.panel_solid = col_hex(0xFFFFFF, 1.0f);
        t.stroke = col_hex(0x284C78, 0.15f);
        t.stroke_hi = col_hex(0x284C78, 0.28f);
        t.text = col_hex(0x102030, 1.0f);
        t.text_dim = col_hex(0x3C5878, 1.0f);
        t.text_mute = col_hex(0x587690, 1.0f);
        t.text_faint = col_hex(0x7E97B2, 1.0f);
        t.accent = col_hex(0x1E66B0, 1.0f);
        t.accent_dim = col_hex(0x78A4D2, 1.0f);
        t.accent_soft = col_hex(0x1E66B0, 0.13f);
        t.accent_border = col_hex(0x1E66B0, 0.42f);
        t.ink = col_hex(0xFFFFFF, 1.0f);
        t.danger = col_hex(0xBC364A, 1.0f);
        t.ok = col_hex(0x0E7C62, 1.0f);
        t.cover_tint = col_hex(0x5C92CC, 1.0f);
        t.shadow = col_hex(0x34506E, 0.17f);
        break;
    case 3: /* Paper: clean warm white */
        t.dark = false;
        t.bg_top = col_hex(0xF9F8F5, 1.0f);
        t.bg_bottom = col_hex(0xEDECE8, 1.0f);
        t.bg_ambient = col_hex(0xD6DAE8, 1.0f);
        t.panel = col_hex(0xFFFFFF, 0.68f);
        t.panel_hi = col_hex(0xFFFFFF, 0.90f);
        t.panel_solid = col_hex(0xFFFFFF, 1.0f);
        t.stroke = col_hex(0x1C2030, 0.14f);
        t.stroke_hi = col_hex(0x1C2030, 0.26f);
        t.text = col_hex(0x141720, 1.0f);
        t.text_dim = col_hex(0x4A5264, 1.0f);
        t.text_mute = col_hex(0x666E82, 1.0f);
        t.text_faint = col_hex(0x8E96A8, 1.0f);
        t.accent = col_hex(0x3E4EC8, 1.0f);
        t.accent_dim = col_hex(0x8C96DC, 1.0f);
        t.accent_soft = col_hex(0x3E4EC8, 0.13f);
        t.accent_border = col_hex(0x3E4EC8, 0.42f);
        t.ink = col_hex(0xFFFFFF, 1.0f);
        t.danger = col_hex(0xC83648, 1.0f);
        t.ok = col_hex(0x12825A, 1.0f);
        t.cover_tint = col_hex(0x8E8ED0, 1.0f);
        t.shadow = col_hex(0x34384A, 0.16f);
        break;
    case 4: /* Ember */
        t.dark = true;
        t.bg_top = col_hex(0x1F1712, 1.0f);
        t.bg_bottom = col_hex(0x120D0A, 1.0f);
        t.bg_ambient = col_hex(0x5A3A20, 1.0f);
        t.panel = col_hex(0x2C2119, 0.78f);
        t.panel_hi = col_hex(0x3E2E22, 0.90f);
        t.panel_solid = col_hex(0x1C1510, 1.0f);
        t.stroke = col_hex(0xFFE6C8, 0.10f);
        t.stroke_hi = col_hex(0xFFE6C8, 0.18f);
        t.text = col_hex(0xFCF2E2, 1.0f);
        t.text_dim = col_hex(0xD6BC9A, 1.0f);
        t.text_mute = col_hex(0xB29A7C, 1.0f);
        t.text_faint = col_hex(0x8C755C, 1.0f);
        t.accent = col_hex(0xEAB05C, 1.0f);
        t.accent_dim = col_hex(0x96703C, 1.0f);
        t.accent_soft = col_hex(0xEAB05C, 0.16f);
        t.accent_border = col_hex(0xEAB05C, 0.42f);
        t.ink = col_hex(0x1A110A, 1.0f);
        t.danger = col_hex(0xFA847A, 1.0f);
        t.ok = col_hex(0x7CCC98, 1.0f);
        t.cover_tint = col_hex(0xD09A5C, 1.0f);
        t.shadow = col_hex(0x080402, 0.44f);
        break;
    case 5: /* Forest */
        t.dark = true;
        t.bg_top = col_hex(0x0D1D16, 1.0f);
        t.bg_bottom = col_hex(0x071410, 1.0f);
        t.bg_ambient = col_hex(0x1F4C3C, 1.0f);
        t.panel = col_hex(0x152E24, 0.78f);
        t.panel_hi = col_hex(0x1E4234, 0.90f);
        t.panel_solid = col_hex(0x0F221A, 1.0f);
        t.stroke = col_hex(0xE0FFF0, 0.10f);
        t.stroke_hi = col_hex(0xE0FFF0, 0.18f);
        t.text = col_hex(0xEEFBF5, 1.0f);
        t.text_dim = col_hex(0xB4D6C6, 1.0f);
        t.text_mute = col_hex(0x8EB6A2, 1.0f);
        t.text_faint = col_hex(0x6C9482, 1.0f);
        t.accent = col_hex(0x5EDDA4, 1.0f);
        t.accent_dim = col_hex(0x3A8866, 1.0f);
        t.accent_soft = col_hex(0x5EDDA4, 0.16f);
        t.accent_border = col_hex(0x5EDDA4, 0.42f);
        t.ink = col_hex(0x06140E, 1.0f);
        t.danger = col_hex(0xFC7C84, 1.0f);
        t.ok = col_hex(0x6EE7B7, 1.0f);
        t.cover_tint = col_hex(0x5EB08A, 1.0f);
        t.shadow = col_hex(0x020806, 0.42f);
        break;
    case 6: /* Graphite */
        t.dark = true;
        t.bg_top = col_hex(0x14161B, 1.0f);
        t.bg_bottom = col_hex(0x0C0E12, 1.0f);
        t.bg_ambient = col_hex(0x2E3630, 1.0f);
        t.panel = col_hex(0x1F2229, 0.78f);
        t.panel_hi = col_hex(0x2C3039, 0.90f);
        t.panel_solid = col_hex(0x15171C, 1.0f);
        t.stroke = col_hex(0xFFFFFF, 0.10f);
        t.stroke_hi = col_hex(0xFFFFFF, 0.18f);
        t.text = col_hex(0xF4F6F8, 1.0f);
        t.text_dim = col_hex(0xBEC4CE, 1.0f);
        t.text_mute = col_hex(0x989FA9, 1.0f);
        t.text_faint = col_hex(0x737A86, 1.0f);
        t.accent = col_hex(0xAEE57E, 1.0f);
        t.accent_dim = col_hex(0x6A8E4C, 1.0f);
        t.accent_soft = col_hex(0xAEE57E, 0.16f);
        t.accent_border = col_hex(0xAEE57E, 0.42f);
        t.ink = col_hex(0x0C1008, 1.0f);
        t.danger = col_hex(0xFA7884, 1.0f);
        t.ok = col_hex(0x67D9A2, 1.0f);
        t.cover_tint = col_hex(0x8AAE72, 1.0f);
        t.shadow = col_hex(0x000000, 0.44f);
        break;
    default: /* Noir */
        t.dark = true;
        t.bg_top = col_hex(0x0C0C10, 1.0f);
        t.bg_bottom = col_hex(0x060608, 1.0f);
        t.bg_ambient = col_hex(0x303038, 1.0f);
        t.panel = col_hex(0x18181E, 0.80f);
        t.panel_hi = col_hex(0x26262E, 0.92f);
        t.panel_solid = col_hex(0x101014, 1.0f);
        t.stroke = col_hex(0xFFFFFF, 0.11f);
        t.stroke_hi = col_hex(0xFFFFFF, 0.20f);
        t.text = col_hex(0xF8F8FA, 1.0f);
        t.text_dim = col_hex(0xC6C6CE, 1.0f);
        t.text_mute = col_hex(0x9E9EA8, 1.0f);
        t.text_faint = col_hex(0x7A7A84, 1.0f);
        t.accent = col_hex(0xE2E6F0, 1.0f);
        t.accent_dim = col_hex(0x80848E, 1.0f);
        t.accent_soft = col_hex(0xE2E6F0, 0.14f);
        t.accent_border = col_hex(0xE2E6F0, 0.40f);
        t.ink = col_hex(0x0A0A0C, 1.0f);
        t.danger = col_hex(0xF4828C, 1.0f);
        t.ok = col_hex(0x82DCB2, 1.0f);
        t.cover_tint = col_hex(0x8C8C98, 1.0f);
        t.shadow = col_hex(0x000000, 0.48f);
        break;
    }
    return t;
}

static Theme theme_mix(const Theme *a, const Theme *b, float t)
{
    Theme r = *b;
    t = clampf(t, 0.0f, 1.0f);
    r.dark = t >= 0.5f ? b->dark : a->dark;
    r.name = b->name;
    r.bg_top = col_mix(a->bg_top, b->bg_top, t);
    r.bg_bottom = col_mix(a->bg_bottom, b->bg_bottom, t);
    r.bg_ambient = col_mix(a->bg_ambient, b->bg_ambient, t);
    r.panel = col_mix(a->panel, b->panel, t);
    r.panel_hi = col_mix(a->panel_hi, b->panel_hi, t);
    r.panel_solid = col_mix(a->panel_solid, b->panel_solid, t);
    r.stroke = col_mix(a->stroke, b->stroke, t);
    r.stroke_hi = col_mix(a->stroke_hi, b->stroke_hi, t);
    r.text = col_mix(a->text, b->text, t);
    r.text_dim = col_mix(a->text_dim, b->text_dim, t);
    r.text_mute = col_mix(a->text_mute, b->text_mute, t);
    r.text_faint = col_mix(a->text_faint, b->text_faint, t);
    r.accent = col_mix(a->accent, b->accent, t);
    r.accent_dim = col_mix(a->accent_dim, b->accent_dim, t);
    r.accent_soft = col_mix(a->accent_soft, b->accent_soft, t);
    r.accent_border = col_mix(a->accent_border, b->accent_border, t);
    r.ink = col_mix(a->ink, b->ink, t);
    r.danger = col_mix(a->danger, b->danger, t);
    r.ok = col_mix(a->ok, b->ok, t);
    r.cover_tint = col_mix(a->cover_tint, b->cover_tint, t);
    r.shadow = col_mix(a->shadow, b->shadow, t);
    return r;
}

static void theme_path(char *out, size_t size)
{
    const char *home = getenv("HOME");
    snprintf(out, size, "%s/.config/litemusic/cgui-theme", home != NULL ? home : ".");
}

void theme_init(void)
{
    FILE *f;
    int saved = 0;
    char path[1024];

    theme_path(path, sizeof(path));
    f = fopen(path, "r");
    if (f != NULL) {
        if (fscanf(f, "%d", &saved) != 1) {
            saved = 0;
        }
        fclose(f);
    }
    if (saved < 0 || saved >= THEME_MAX) {
        saved = 0;
    }
    current_preset = saved;
    TH = palette(saved);
    from_palette = TH;
    to_palette = TH;
    blend = 1.0f;
}

void theme_step(float dt)
{
    if (blend < 1.0f) {
        float t;
        blend += dt / 0.30f;
        if (blend > 1.0f) {
            blend = 1.0f;
        }
        t = 1.0f - powf(1.0f - blend, 3.0f);
        TH = theme_mix(&from_palette, &to_palette, t);
    }
}

void theme_set(int preset)
{
    char path[1024];
    FILE *f;

    if (preset < 0 || preset >= THEME_MAX || preset == current_preset) {
        return;
    }
    from_palette = TH;
    to_palette = palette(preset);
    current_preset = preset;
    blend = 0.0f;
    theme_path(path, sizeof(path));
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "%d\n", preset);
        fclose(f);
    }
}

void theme_next(void)
{
    theme_set((current_preset + 1) % THEME_MAX);
}

int theme_count(void) { return THEME_MAX; }
int theme_preset(void) { return current_preset; }
const char *theme_name(int preset)
{
    return theme_names[preset >= 0 && preset < THEME_MAX ? preset : 0];
}
bool theme_is_light(void) { return !TH.dark; }
