/*
 * platform_win.c - Windows helpers: image picker, media keys, dark title bar.
 */
#ifdef _WIN32

#include "file_dialog.h"
#include "media_keys.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool lm_pick_image(char *out, size_t size)
{
    OPENFILENAMEA ofn;
    char file[MAX_PATH] = "";

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter =
        "Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga\0All files\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = (DWORD)sizeof(file);
    ofn.lpstrTitle = "Choose a background image";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        snprintf(out, size, "%s", file);
        return true;
    }
    return false;
}

/* Last-resort crash report: when LM_TRACE is set, write the exception code,
 * the faulting address and its module to that file. */
static LONG WINAPI lm_crash_filter(EXCEPTION_POINTERS *ep)
{
    char line[512];
    char name[MAX_PATH] = "?";
    HMODULE mod = NULL;
    void *addr = (void *)ep->ExceptionRecord->ExceptionAddress;
    int n;
    HANDLE f;
    DWORD wrote = 0;

    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)addr, &mod) &&
        mod != NULL) {
        (void)GetModuleFileNameA(mod, name, (DWORD)sizeof(name));
    }
    n = snprintf(line, sizeof(line),
                 "CRASH code=0x%08lX addr=%p module=%s offset=0x%llX "
                 "info0=0x%llX info1=0x%llX\n",
                 (unsigned long)ep->ExceptionRecord->ExceptionCode, addr, name,
                 mod != NULL ? (unsigned long long)((char *)addr - (char *)mod)
                             : 0ULL,
                 ep->ExceptionRecord->NumberParameters > 0
                     ? (unsigned long long)ep->ExceptionRecord->ExceptionInformation[0]
                     : 0ULL,
                 ep->ExceptionRecord->NumberParameters > 1
                     ? (unsigned long long)ep->ExceptionRecord->ExceptionInformation[1]
                     : 0ULL);
    {
        const char *path = getenv("LM_TRACE");
        if (path != NULL && path[0] != '\0') {
            f = CreateFileA(path, FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                (void)WriteFile(f, line, (DWORD)n, &wrote, NULL);
                (void)CloseHandle(f);
            }
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static volatile int g_action = LM_MEDIA_NONE;

void lm_media_push(int action)
{
    g_action = action;
}

void lm_media_init(void)
{
    SetUnhandledExceptionFilter(lm_crash_filter);
}

void lm_media_update(const char *title, const char *artist, double elapsed,
                     double duration, int playing)
{
    (void)title;
    (void)artist;
    (void)elapsed;
    (void)duration;
    (void)playing;
}

int lm_media_poll(void)
{
    int action = g_action;

    g_action = LM_MEDIA_NONE;
    return action;
}

void lm_media_shutdown(void)
{
}

/* Ask DWM for a dark title bar on Windows 10 1809 and newer. Windows 7 and
 * 8 simply keep the system title bar. */
void lm_win_configure(void *hwnd_ptr)
{
    typedef HRESULT(WINAPI * DwmSetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dwm;
    DwmSetAttrFn set_attr;
    HWND hwnd = (HWND)hwnd_ptr;

    if (hwnd == NULL) {
        return;
    }
    dwm = LoadLibraryA("dwmapi.dll");
    if (dwm == NULL) {
        return;
    }
    set_attr = (DwmSetAttrFn)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (set_attr != NULL) {
        BOOL dark = TRUE;
        if (FAILED(set_attr(hwnd, 20, &dark, sizeof(dark)))) {
            (void)set_attr(hwnd, 19, &dark, sizeof(dark));
        }
    }
    FreeLibrary(dwm);
}

#endif
