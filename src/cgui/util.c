#include "lm.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

Col col_rgba(float r, float g, float b, float a)
{
    Col c;
    c.r = r / 255.0f;
    c.g = g / 255.0f;
    c.b = b / 255.0f;
    c.a = a;
    return c;
}

Col col_hex(unsigned int rgb, float a)
{
    return col_rgba((float)((rgb >> 16) & 0xff), (float)((rgb >> 8) & 0xff),
                    (float)(rgb & 0xff), a);
}

Col col_mix(Col a, Col b, float t)
{
    Col c;
    c.r = a.r + (b.r - a.r) * t;
    c.g = a.g + (b.g - a.g) * t;
    c.b = a.b + (b.b - a.b) * t;
    c.a = a.a + (b.a - a.a) * t;
    return c;
}

Col col_alpha(Col c, float a)
{
    c.a = a;
    return c;
}

float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

/* Framerate independent exponential approach. speed is roughly 1/seconds. */
float approach(float value, float target, float speed, float dt)
{
    float k = 1.0f - expf(-speed * dt);
    if (k > 1.0f) {
        k = 1.0f;
    }
    if (k < 0.0f) {
        k = 0.0f;
    }
    return value + (target - value) * k;
}

float ease_out_cubic(float t)
{
    float u = 1.0f - clampf(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

float ease_out_quint(float t)
{
    float u = 1.0f - clampf(t, 0.0f, 1.0f);
    return 1.0f - u * u * u * u * u;
}

uint64_t hash_str(const char *s)
{
    uint64_t h = 1469598103934665603ULL;
    if (s == NULL) {
        return h;
    }
    while (*s != '\0') {
        h ^= (unsigned char)*s++;
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t hash_bytes(const char *s, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

uint64_t hash_idf(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    int n;

    va_start(args, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n < 0) {
        return 0;
    }
    if ((size_t)n >= sizeof(buf)) {
        n = (int)sizeof(buf) - 1;
    }
    return hash_bytes(buf, (size_t)n);
}

void lm_copy(char *dst, size_t size, const char *src)
{
    if (dst == NULL || size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    (void)snprintf(dst, size, "%s", src);
}

const char *lm_time(int64_t ms, char *buf, size_t size)
{
    int64_t total = ms / 1000;
    int64_t hours;
    int64_t minutes;
    int64_t seconds;

    if (total < 0) {
        total = 0;
    }
    hours = total / 3600;
    minutes = (total % 3600) / 60;
    seconds = total % 60;
    if (hours > 0) {
        (void)snprintf(buf, size, "%lld:%02lld:%02lld", (long long)hours,
                       (long long)minutes, (long long)seconds);
    } else {
        (void)snprintf(buf, size, "%lld:%02lld", (long long)minutes,
                       (long long)seconds);
    }
    return buf;
}

bool lm_contains(const char *haystack, const char *needle)
{
    if (haystack == NULL || needle == NULL || needle[0] == '\0') {
        return true;
    }
    return strstr(haystack, needle) != NULL;
}
