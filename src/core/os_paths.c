#include "litemusic/os_paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
#include <windows.h>
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

static void env_dir(const char *name, char *out, size_t size, const char *tail)
{
    const char *v = getenv(name);

    if (v == NULL || v[0] == '\0') {
        v = ".";
    }
    snprintf(out, size, "%s/%s", v, tail);
}

void lm_os_home(char *out, size_t size)
{
#ifdef _WIN32
    const char *v = getenv("USERPROFILE");

    if (v == NULL || v[0] == '\0') {
        v = getenv("HOME");
    }
    snprintf(out, size, "%s", v != NULL && v[0] != '\0' ? v : ".");
#else
    const char *v = getenv("HOME");

    snprintf(out, size, "%s", v != NULL && v[0] != '\0' ? v : ".");
#endif
}

void lm_os_exe_dir(char *out, size_t size)
{
#ifdef _WIN32
    char exe[1024] = "";
    char *slash;

    if (GetModuleFileNameA(NULL, exe, (DWORD)sizeof(exe)) == 0) {
        snprintf(out, size, ".");
        return;
    }
    slash = strrchr(exe, '\\');
    if (slash == NULL) {
        slash = strrchr(exe, '/');
    }
    if (slash != NULL) {
        *slash = '\0';
    }
    snprintf(out, size, "%s", exe);
#elif defined(__APPLE__)
    char exe[1024] = "";
    uint32_t len = sizeof(exe);
    char *slash;

    if (_NSGetExecutablePath(exe, &len) == 0) {
        slash = strrchr(exe, '/');
        if (slash != NULL) {
            *slash = '\0';
            snprintf(out, size, "%s", exe);
            return;
        }
    }
    snprintf(out, size, ".");
#else
    {
        ssize_t n = readlink("/proc/self/exe", out, size - 1);
        if (n > 0) {
            char *slash;
            out[n] = '\0';
            slash = strrchr(out, '/');
            if (slash != NULL) {
                *slash = '\0';
                return;
            }
        }
    }
    snprintf(out, size, ".");
#endif
}

void lm_os_app_data(char *out, size_t size)
{
#ifdef _WIN32
    env_dir("APPDATA", out, size, "LiteMusic");
#else
    const char *home = getenv("HOME");

    snprintf(out, size, "%s/Library/Application Support/LiteMusic",
             home != NULL ? home : ".");
#endif
}

void lm_os_cache(char *out, size_t size)
{
#ifdef _WIN32
    env_dir("LOCALAPPDATA", out, size, "LiteMusic");
#else
    const char *home = getenv("HOME");

    snprintf(out, size, "%s/Library/Caches/LiteMusic",
             home != NULL ? home : ".");
#endif
}

void lm_os_server_cache(char *out, size_t size)
{
#ifdef _WIN32
    env_dir("LOCALAPPDATA", out, size, "LiteMusic/cache");
#else
    const char *home = getenv("HOME");

    snprintf(out, size, "%s/.cache/litemusic", home != NULL ? home : ".");
#endif
}

void lm_os_config(char *out, size_t size)
{
#ifdef _WIN32
    env_dir("APPDATA", out, size, "LiteMusic");
#else
    const char *home = getenv("HOME");

    snprintf(out, size, "%s/.config/litemusic", home != NULL ? home : ".");
#endif
}

void lm_os_mkdir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return;
    }
#ifdef _WIN32
    (void)_mkdir(path);
#else
    (void)mkdir(path, 0755);
#endif
}

void lm_os_mkdirs(const char *path)
{
    char tmp[1024];
    size_t len;
    size_t i;

    if (path == NULL || path[0] == '\0') {
        return;
    }
    len = strlen(path);
    if (len >= sizeof(tmp)) {
        return;
    }
    memcpy(tmp, path, len + 1);
    for (i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char keep = tmp[i];
            tmp[i] = '\0';
            /* Skip the drive letter colon part: "C:" becomes "C:\0". */
            if (tmp[i - 1] != ':') {
                lm_os_mkdir(tmp);
            }
            tmp[i] = keep;
        }
    }
    lm_os_mkdir(tmp);
}
