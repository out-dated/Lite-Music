/*
 * lm.h - shared types for the native C GUI.
 *
 * The GUI is a custom immediate-mode renderer on GLFW + OpenGL 3.2. All
 * widgets are drawn with a signed-distance rounded-box shader, so curved
 * edges, borders and soft shadows stay crisp at any scale.
 */
#ifndef LM_H
#define LM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LM_MAX_TRACKS 200
#define LM_VIDEO_ID 32
#define LM_TITLE 256
#define LM_ARTIST 256
#define LM_ALBUM 160
#define LM_THUMB 512
#define LM_QUERY 256

typedef struct { float x, y, w, h; } LRect;
typedef struct { float x, y; } V2;
typedef struct { float r, g, b, a; } Col;

typedef struct Track {
    char video_id[LM_VIDEO_ID];
    char title[LM_TITLE];
    char artists[LM_ARTIST];
    char album[LM_ALBUM];
    char thumb[LM_THUMB];
    int64_t duration_ms;
} Track;

typedef enum {
    LM_ST_IDLE = 0,
    LM_ST_LOADING,
    LM_ST_PLAYING,
    LM_ST_PAUSED,
    LM_ST_STOPPED,
    LM_ST_ERROR
} PlaybackStatus;

typedef struct Dsp {
    double bass_db;
    double treble_db;
    double gain_db;
    double speed;
    int normalize;
    int pitch_semitones;
} Dsp;

typedef enum {
    ICO_NONE = 0,
    ICO_SEARCH,
    ICO_HOME,
    ICO_LIBRARY,
    ICO_SETTINGS,
    ICO_PLAY,
    ICO_PAUSE,
    ICO_NEXT,
    ICO_PREV,
    ICO_VOLUME,
    ICO_VOLUME_MUTE,
    ICO_HEART,
    ICO_HEART_FILL,
    ICO_QUEUE,
    ICO_DOWNLOAD,
    ICO_MORE,
    ICO_CLOSE,
    ICO_CHEVRON_DOWN,
    ICO_CHEVRON_UP,
    ICO_CHEVRON_LEFT,
    ICO_CHEVRON_RIGHT,
    ICO_CLOCK,
    ICO_NOTE,
    ICO_RADIO,
    ICO_EQ,
    ICO_TRASH,
    ICO_EXTERNAL,
    ICO_CHECK,
    ICO_FOLDER,
    ICO_INFO,
    ICO_ALERT,
    ICO_PLUS,
    ICO_SEARCH_OFF,
    ICO_DISC,
    ICO_SHUFFLE,
    ICO_REPEAT,
    ICO_USER,
    ICO_PLAYLIST,
    ICO_BELL,
    ICO_COUNT
} Ico;

static inline LRect rect(float x, float y, float w, float h)
{
    LRect r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

static inline V2 v2(float x, float y)
{
    V2 v;
    v.x = x;
    v.y = y;
    return v;
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }

Col col_rgba(float r, float g, float b, float a);
Col col_hex(unsigned int rgb, float a);
Col col_mix(Col a, Col b, float t);
Col col_alpha(Col c, float a);

float ease_out_cubic(float t);
float ease_out_quint(float t);
float approach(float value, float target, float speed, float dt);
float lerp(float a, float b, float t);

uint64_t hash_str(const char *s);
uint64_t hash_idf(const char *fmt, ...);
void lm_copy(char *dst, size_t size, const char *src);
const char *lm_time(int64_t ms, char *buf, size_t size);
bool lm_contains(const char *haystack, const char *needle);

#endif
