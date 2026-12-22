/*
 * win_compat.h - small Windows helpers used by the server code.
 */
#ifndef LITEMUSIC_WIN_COMPAT_H
#define LITEMUSIC_WIN_COMPAT_H

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#include <direct.h>
#include <time.h>

static void lm_win_clock_gettime(int kind, struct timespec *ts)
    __attribute__((unused));
static void lm_win_clock_gettime(int kind, struct timespec *ts)
{
    if (kind == CLOCK_MONOTONIC) {
        LARGE_INTEGER f;
        LARGE_INTEGER c;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&c);
        ts->tv_sec = (time_t)(c.QuadPart / f.QuadPart);
        ts->tv_nsec = (long)(((c.QuadPart % f.QuadPart) * 1000000000LL) /
                             f.QuadPart);
    } else {
        FILETIME ft;
        ULARGE_INTEGER u;
        GetSystemTimeAsFileTime(&ft);
        u.LowPart = ft.dwLowDateTime;
        u.HighPart = ft.dwHighDateTime;
        u.QuadPart -= 116444736000000000ULL;
        ts->tv_sec = (time_t)(u.QuadPart / 10000000ULL);
        ts->tv_nsec = (long)((u.QuadPart % 10000000ULL) * 100ULL);
    }
}

#ifndef clock_gettime
#define clock_gettime(kind, ts) lm_win_clock_gettime((kind), (ts))
#endif

static struct tm *lm_win_localtime_r(const time_t *t, struct tm *out)
    __attribute__((unused));
static struct tm *lm_win_localtime_r(const time_t *t, struct tm *out)
{
    struct tm *tmp = localtime(t);

    if (tmp == NULL) {
        return NULL;
    }
    *out = *tmp;
    return out;
}
#ifndef localtime_r
#define localtime_r(t, out) lm_win_localtime_r((t), (out))
#endif

#ifndef mkdir
#define mkdir(path, mode) _mkdir(path)
#endif
#define LM_EEXIST 17
#ifndef EEXIST
#define EEXIST 17
#endif
#endif

#endif
