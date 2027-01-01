/*
 * win7_compat.h - the Windows 7 SP1 x64 build of civ64.exe (Win7Port/README.md).
 *
 * Win7Port/build.cmd force-includes this header (/FI) before claude/port's platform/win32/host_win32.c and
 * tests/win32/test_host_win32.c, the only sources that call these functions, so the port's sources stay unchanged.  It redirects the calls that do not exist on Windows 7 to wrappers that look the
 * function up at run time and fall back to the Windows 7 equivalent:
 *
 *   GetDpiForWindow, AdjustWindowRectExForDpi, GetSystemMetricsForDpi, SystemParametersInfoForDpi
 *       (user32, Windows 10 1607).  A direct call keeps the exe from loading on Windows 7.  Windows 7 runs the
 *       exe system-DPI aware (the manifest's dpiAware true/pm), so the fallback is the system DPI and the
 *       functions without a DPI argument.
 *   CreateWaitableTimerExW with CREATE_WAITABLE_TIMER_HIGH_RESOLUTION (Windows 10 1803).  The flag fails before
 *       that; the fallback raises the system timer resolution to 1 ms (timeBeginPeriod, released at exit) and
 *       creates an ordinary waitable timer, so the frame waits do not round up to the 15.6 ms default tick.
 *
 * The real functions are never named outside GetProcAddress, so they never reach the import table
 * (Win7Port/tools/check_imports.py checks it after each link).
 */
#ifndef CIV_WIN7_COMPAT_H
#define CIV_WIN7_COMPAT_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdlib.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

/* tests: the environment variable CIV_W7_FALLBACK=1 makes the wrappers act as on Windows 7 (no DPI functions, no
 * high-resolution timer), so the fallbacks run on a newer Windows too */
static __inline int w7_forced(void)
{
    static int v = -1;
    if (v < 0) {
        wchar_t b[4];
        DWORD n = GetEnvironmentVariableW(L"CIV_W7_FALLBACK", b, 4u);
        v = n == 1u && b[0] == L'1';
    }
    return v;
}

/* a user32 function by name, or NULL when this Windows has none (looked up once per call site's wrapper) */
static __inline FARPROC w7_user32(const char *name)
{
    HMODULE u = GetModuleHandleW(L"user32.dll");
    return u != NULL && !w7_forced() ? GetProcAddress(u, name) : NULL;
}

static __inline UINT w7_GetDpiForWindow(HWND h)
{
    typedef UINT(WINAPI * Fn)(HWND);
    static Fn fn;
    static int tried;
    static UINT sys;
    if (!tried) {
        tried = 1;
        fn = (Fn)w7_user32("GetDpiForWindow");
    }
    if (fn != NULL) {
        return fn(h);
    }
    if (sys == 0u) {                           /* the system DPI: one value for every window */
        HDC dc = GetDC(NULL);
        int d = dc != NULL ? GetDeviceCaps(dc, LOGPIXELSX) : 0;
        if (dc != NULL) {
            (void)ReleaseDC(NULL, dc);
        }
        sys = d > 0 ? (UINT)d : 96u;
    }
    return sys;
}

static __inline BOOL w7_AdjustWindowRectExForDpi(LPRECT r, DWORD style, BOOL menu, DWORD ex, UINT dpi)
{
    typedef BOOL(WINAPI * Fn)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static Fn fn;
    static int tried;
    if (!tried) {
        tried = 1;
        fn = (Fn)w7_user32("AdjustWindowRectExForDpi");
    }
    return fn != NULL ? fn(r, style, menu, ex, dpi) : AdjustWindowRectEx(r, style, menu, ex);
}

static __inline int w7_GetSystemMetricsForDpi(int index, UINT dpi)
{
    typedef int(WINAPI * Fn)(int, UINT);
    static Fn fn;
    static int tried;
    if (!tried) {
        tried = 1;
        fn = (Fn)w7_user32("GetSystemMetricsForDpi");
    }
    return fn != NULL ? fn(index, dpi) : GetSystemMetrics(index);
}

static __inline BOOL w7_SystemParametersInfoForDpi(UINT action, UINT param, PVOID pv, UINT winini, UINT dpi)
{
    typedef BOOL(WINAPI * Fn)(UINT, UINT, PVOID, UINT, UINT);
    static Fn fn;
    static int tried;
    if (!tried) {
        tried = 1;
        fn = (Fn)w7_user32("SystemParametersInfoForDpi");
    }
    return fn != NULL ? fn(action, param, pv, winini, dpi) : SystemParametersInfoW(action, param, pv, winini);
}

static __inline void w7_time_end(void)
{
    (void)timeEndPeriod(1u);
}

static __inline HANDLE w7_CreateWaitableTimerExW(LPSECURITY_ATTRIBUTES sa, LPCWSTR name, DWORD flags, DWORD access)
{
    static int raised;
    HANDLE t = w7_forced() && (flags & CREATE_WAITABLE_TIMER_HIGH_RESOLUTION) != 0u
                   ? NULL
                   : CreateWaitableTimerExW(sa, name, flags, access);
    if (t == NULL && (flags & CREATE_WAITABLE_TIMER_HIGH_RESOLUTION) != 0u) {
        if (!raised && timeBeginPeriod(1u) == TIMERR_NOERROR) {
            raised = 1;
            (void)atexit(w7_time_end);
        }
        t = CreateWaitableTimerExW(sa, name, flags & ~(DWORD)CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, access);
    }
    return t;
}

#define GetDpiForWindow w7_GetDpiForWindow
#define AdjustWindowRectExForDpi w7_AdjustWindowRectExForDpi
#define GetSystemMetricsForDpi w7_GetSystemMetricsForDpi
#define SystemParametersInfoForDpi w7_SystemParametersInfoForDpi
#define CreateWaitableTimerExW w7_CreateWaitableTimerExW

#endif
