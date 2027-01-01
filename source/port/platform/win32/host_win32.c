/*
 * host_win32.c - the Win32 x64 back end (phase 5, P5-1 and P5-2): the services of
 * platform/w16/host.h for civ64.exe (DESIGN.md 5 "Win32 back end").  tests/headless/host_headless.c
 * is the headless counterpart.
 *
 * Host isolation (prompt 2.1): files only under the data directory (relative 8.3 paths, no drive,
 * no "..", no leading separator); no registry, WIN.INI or clipboard access; fonts are read, never
 * installed; sound plays files of the data directory only (SND_NODEFAULT); the file choice of the
 * common dialogs is an in-memory dialog listing the data directory (the system dialog would keep
 * a most-recently-used list in the registry).
 * Presentation (extension S1, DESIGN.md 12): one top-level window with a sizing border; the
 * client's picture is a 32-bit DIB section of the client's size, which present/ draws (the logical
 * frame scaled by the current policy, the rest black) and this back end copies 1:1 to the window
 * (host_show; BitBlt).  Mouse positions map back through present/'s layout.  `--scale` sets the
 * first client size (640k x 480k).  A host WM_PAINT copies the retained picture.
 * Extension S2 (DESIGN.md 12.2): the window's system menu offers the scaling policy, the filter, the
 * 4:3 aspect and full screen (Alt+Enter, a host chord: an Alt press is held back until the next key
 * shows whether it belongs to a chord); a full-screen window is WS_POPUP over the monitor's
 * rectangle; the game's cursor is scaled by whole factors with its hotspot; a press outside the
 * image is not delivered, nor its release; --dump-presented writes each presented frame.
 * Extension D3 (ext-d1-draft-A.md 10, 11): those input rules, the Alt, Ctrl and Shift hold rule and
 * the Ctrl+Shift+Backspace chord (the graphics profile) are the presentation's arrival stage
 * (present/arrive.c), which the window procedure calls; the system menu also offers the graphics
 * profiles and "Locate DOS files..." (civ64's hook).  Presentation and input never
 * change emulated state: input goes into a ring that host_poll_event empties (host_sync.c posts
 * it into the emulated queue at the game's polls).
 * Single thread: the host window's messages are pumped at host_present, host_poll_event and
 * while host_sleep_until_us waits (choice; prompt 5.5 allows a separate UI thread).
 * Extension UX1 (the user's direction of 2026-10-15 about 14:03 UTC): a profile's own pointer (the
 * DOS pointer) is made at present_pointer_factors, the Windows game cursor's pixel size; the close
 * button, the system menu's last item "Exit Sid Meier's Civilization 64bit" (SC_CLOSE), Alt+F4 and a
 * WM_CLOSE from elsewhere end civ64 through hw_exit_decide: at once before the game window opens,
 * after the warning "Exit Anyway" / "Cancel" from then on (FIDELITY F112 reversed for these).
 * Extension UX2 (the user's report of 2026-10-16): the system menu's marks follow the state whenever
 * the menu opens (WM_INITMENU for any menu, WM_INITMENUPOPUP of the window menu), and the start
 * profile marks them as it starts (hw_start_profile), so a run restarted in the DOS graphics shows
 * "DOS graphics" marked.
 * Extension UX3 (the user's direction of 2026-10-16 about 10:21): the items "Integer scaling" (was
 * "Scale by whole multiples") and "4:3 aspect ratio for 320 x 200 screens" (was "4:3 aspect for 320 x
 * 200 pictures"); the player's choice of the latter calls the aspect hook (civ64 remembers only that).
 * Extension UX4 (the user's results of 2026-10-16 about 12:27..12:43 UTC, M-3, LP-5, LP-8; docs/ext-UX4-record.md):
 * Windows' own Shift release before a keypad key is marked for the arrival stage (PiKey.fake), so the keypad's 0
 * makes the zoom reset with Num Lock on; the remembered placement is kept only while Windows gives it as it is
 * with its title bar reachable, checked again on the rectangle Windows gave; the back end's and civ64_locate.c's
 * message boxes are an in-memory dialog in the colour preference's mode (hw_message_box).
 * Extension UX4b (the user's choice of 2026-10-16 about 15:05 UTC, "Add Ctrl+Shift+Home"; docs/ext-UX4b-record.md):
 * the arrival stage takes Ctrl+Shift+Home as the zoom reset too; "Normal map zoom" names both of its chords.
 * Options (2026-10-27): Full screen follows Maximize; Options, the three flat zoom
 * commands, About and Close are separated into groups. Graphics, display and
 * audio choices are in host_options.inc's modal three-tab window. Existing
 * command IDs and shortcuts keep their handlers; HM's earlier submenu layout is historical.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <commctrl.h>
#pragma comment(lib, "comctl32.lib")
#include <shellapi.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../present/gmod.h"
#include "../../present/input.h"
#include "../../present/paudio.h"
#include "../../present/pdisplay.h"
#include "../../present/pmod.h"                  /* MODERN-03c: the Modern card, the cursor hook */
#include "../../present/pnwin.h"                 /* OPT-DISPLAY-NATIVE-WINDOWS */
#include "../../present/map/pmap.h"
#include "../../present/present.h"
#include "../../present/pspeed.h"               /* MODERN-23: the speed log */
#include "../../present/ptrace.h"               /* MODERN-25: the present trace */
#include "../../present/slots.h"
#include "../../res/zip.h"
#include "../w16/host.h"
#include "host_win32.h"

#define HW_MAX_FILES 64
#define HW_EVENTS 1024
#define HW_W 640
#define HW_H 480

/* the game's files (host_win32.h hw_set_datadir): the source, a folder or a ZIP, and the save folder */
static wchar_t g_datadir[MAX_PATH];             /* the source folder, or empty */
static ZipArchive g_data_zip;                   /* a ZIP source: the directory over borrowed bytes */
static int g_data_has_zip;
static char g_data_prefix[ZIP_MAX_NAME + 1u];   /* the folder of civ.exe in the ZIP, with its '/' */
static wchar_t g_savedir[MAX_PATH];             /* the save folder, or empty: the source folder is written */
/* an open file: a file of a folder (h), or a ZIP entry's bytes, read only (mem) */
typedef struct HwFile {
    HANDLE h;
    uint8_t *mem;
    uint32_t size;
    uint32_t pos;
    int used;
} HwFile;
static HwFile g_files[HW_MAX_FILES];
static HWND g_hwnd;
static HWND g_options;                         /* current modal owner for host refusal messages */
static HDC g_memdc;
static HBITMAP g_dib;
static HGDIOBJ g_olddib;
static uint32_t *g_bits;               /* the client's picture (present/ draws it) */
static int g_vw, g_vh;                 /* its size: the client's */
static int g_scale = 1;                /* the first client size, 640k x 480k (--scale) */
static uint8_t *g_cursor_res;          /* a copy of the game's cursor resource, made again on resize */
static uint32_t g_cursor_len;
static HostEvent g_ev[HW_EVENTS];
static int g_ev_head, g_ev_tail;
static uint64_t g_ev_made[HW_EVENTS];   /* MODERN-23, the speed log only: each event's message time (host clock) */
static uint64_t g_ev_came[HW_EVENTS];   /* and its arrival here */
static uint64_t g_ev_age[HW_EVENTS];    /* MODERN-44 (F12): its queue delay unclamped (us; PSP_AGE_UNKNOWN) */
static uint64_t g_ev_pz[HW_EVENTS];     /* and the host's paused time at its arrival (hw_paused_us) */
static int g_key_msg_set;               /* MODERN-44 (F12): while key_down's events arrive (log on): their qd= from */
static DWORD g_key_msg_time;            /* the key's own message time (its character peeks replace GetMessageTime) */
static HCURSOR g_cursor;
static int g_cursor_owned;
static int g_cursor_hidden;
static uint32_t g_dropped;
static HANDLE g_timer;
static int g_timer_tried;
static int g_quiet;
static uint32_t g_sounds;              /* quiet mode: sounds that would have played (tests) */
/* extension AMS (the user's request of 2026-10-17; docs/ext-AMS-record.md): the alternative music and sound effects:
 * the 24 wave files of the Windows game, as the user listed them; each one's replacement (borrowed bytes of a valid
 * WAV file, kept alive by civ64 for the run; NULL: the original), the item's state, the plays (tests) */
#define HW_ALT_N PAUDIO_EVENTS          /* the names: paudio.h's events */
static const uint8_t *g_alt_wav[HW_ALT_N];
static uint32_t g_alt_size[HW_ALT_N];
static int g_alt_reason[HW_ALT_N];      /* OPT-AUDIO-CUSTOM-02: HW_ALT_*, from civ64 */
static uint32_t g_alt_played;
static void (*g_alt_hook)(int on);
/* OPT-AUDIO-CORE-01..04 (host_win32.h): the player's choice of source, the source in effect, the registered players */
static int g_audio_intent = PAUDIO_WINDOWS;
static int g_audio = PAUDIO_WINDOWS;
static HwAudioClip g_audio_clip[PAUDIO_SOURCES];
static void *g_audio_ctx[PAUDIO_SOURCES];
static int g_audio_media[PAUDIO_SOURCES];
static uint32_t g_audio_events[PAUDIO_SOURCES];
static void (*g_audio_hook)(int source);
/* OPT-AUDIO-IBM-04 (host_win32.h): the streaming players (hw_set_audio_stream); a source has one player */
static HwAudioRender g_audio_render[PAUDIO_SOURCES];
static HwAudioEvent g_audio_event[PAUDIO_SOURCES];
static uint32_t g_audio_rate[PAUDIO_SOURCES];
static void stream_apply(void);
static void stream_stop(void);
static void stream_pause(int on);
static int audio_clip(int e, const uint8_t **b, uint32_t *n, uint8_t **own);
static wchar_t g_dumpdir[MAX_PATH];    /* --dump-frames directory, empty: none */
static uint32_t g_frames;              /* presents so far (the frame number of --dump-frames) */
static uint32_t g_ev_lost;             /* events dropped because the ring was full */
/* extension S2 (DESIGN.md 12.2); the chords, the hold rule and the mouse mapping live in the
 * arrival stage (present/arrive.c) from extension D3 on */
static int g_full;                     /* full screen: WS_POPUP over the monitor */
static WINDOWPLACEMENT g_place;        /* the windowed placement full screen restores */
static HICON g_icon_big;               /* extension ICO1: the application icon (resource 1) at SM_CXICON, */
static HICON g_icon_small;             /* and at SM_CXSMICON; loaded once, the class's and the window's own */
static uint32_t g_icon_sets;           /* extension ICO1: the window's icons set (tests) */
static HMODULE g_icon_module;          /* extension ICO1: the icon's module (tests); NULL: civ64.exe */
static int g_cursor_kx = 1, g_cursor_ky = 1; /* the factors the game's cursor was made at */
static void (*g_settings_hook)(void);  /* the player changed a presentation setting */
static wchar_t g_presdir[MAX_PATH];    /* --dump-presented directory, empty: none */
static uint32_t g_presented;           /* presented frames written there */
/* extension D3 (ext-d1-draft-A.md 7.2, 7.3, 8.5) */
static uint32_t *g_cpix;               /* a profile's own pointer (host_set_cursor_pixels), a copy */
/* MODERN-03c: the Modern pack's art for the game's cursor (modern_cursor_hook), a copy: straight ARGB at g_mcur_scale
 * image pixels per logical pixel, made at the game cursor's factors with its alpha kept; NULL none */
static uint32_t *g_mcur;
static int32_t g_mcur_w, g_mcur_h, g_mcur_hx, g_mcur_hy;
static double g_mcur_scale;
static int32_t g_cpix_w, g_cpix_h, g_cpix_hx, g_cpix_hy;
static uint32_t g_ticks_dumped;        /* tick-NNNNN.bmp written */
static HMONITOR g_tick_monitor;        /* the monitor the tick clock's period was read from */
/* extension D3 (ext-d1-draft-A.md 10.2, 11): the player's profile switch and "Locate DOS files..." */
static void (*g_profile_hook)(int profile);
static void (*g_dos_driver_hook)(int ega);   /* OPT-GFX-EGA-07; MODERN-52: the DOS driver chosen, switched live */
static HwCustomHooks g_custom;         /* CUSTOM-03: the Custom card and its list (hw_set_custom_hooks); zero: none */
static void (*g_zoom_hook)(int level);   /* extension M: the player changed the map zoom */
static void cursor_menu_check(void);     /* extension CUR1 */
static int g_wheel_zoom = 1;           /* extension LP: the wheel zooms the map over the map */
static void (*g_wheel_hook)(int on);   /* extension LP: the player changed it (system menu) */
static void (*g_aspect_hook)(int four_three);   /* extension UX3: the player's 4:3 item (system menu) */
static void (*g_aspect_play_hook)(int four_three);   /* extension A43: the player's 4:3 gameplay item */
static void (*g_crt_hook)(int on);              /* extension CRT: the player's "CRT scanlines" item */
static void (*g_one_hook)(int on);              /* 1:1: the player's "1:1 pixels in gameplay" item */
static void (*g_popup_hook)(int n);             /* MODERN-47: the player's "Draw popup content at" choice */
static void (*g_tool_hook)(int n);              /* MODERN-56: the player's "Draw World Map and Status Windows at" */
static void (*g_locate_hook)(void);
static void (*g_amiga_locate_hook)(void);
static uint32_t g_messages;            /* quiet mode: host messages written to stderr (tests) */
static DWORD g_tick_hz;
/* extension UX1: the host's exit (hw_exit_decide) */
static int g_in_game;                  /* the game window opened (host_game_screen) */
static int g_host_box;                 /* the back end's modal boxes open now (nested count) */
static int g_exit_answer;              /* quiet mode: the warning's answer, 1 Exit Anyway */
static uint32_t g_exit_asks;           /* warnings asked */

static void exit_request(int request);
/* OPT-DISPLAY-NATIVE-WINDOWS-02/03 (game_windows.inc): the host windows of the Win16 windows */
static void gw_sync(void);
static void gw_stage_paint(HDC dc, const RECT *r);       /* NW-08 */
static void gw_stage_damage(HDC dc, const PresentRect *d);
static void gw_damage(const PresentRect *d);
static void gw_panels_follow(const uint32_t *logical, int32_t w, int32_t h);   /* NW-10 */
static void gw_relayout(void);
static void gw_activation(void);
static void gw_retire_all(void);
static int gw_owns(HWND h);                    /* OPT-DISPLAY-NATIVE-WINDOWS-04 */
static int gw_drag_map(LPARAM *l);
/* NW-08 (docs/native-windows-record.md 14): the stage is the game's map window: its native scroll bars */
static int gw_shown(void);
static void gw_bars_sync(void);
static int gw_bar_press(int vert, POINT pt);
static int gw_bar_mouse(UINT msg);
static void gw_bar_timer(void);
static int gw_bar_capture_changed(void);
static int g_gw_bars;                          /* the stage shows the map window's native scroll bars */
static void gw_kept(LONG *dw, LONG *dh);       /* the stage's growth for the map window's parts */
static HWND g_gw_input;                        /* the host window whose mouse message is being delivered (its capture) */
/* OPT-DISPLAY-NATIVE-MENU with OPT-DISPLAY-NATIVE-WINDOWS (NW-14): the native game menu and the window it is attached
 * to (the stage, or the host window of the Win16 window that owns the menu; NULL: none yet) */
static HMENU g_game_menu;                      /* the native menu, NULL: none */
static HWND g_game_menu_wnd;
static int g_game_menu_lent;                   /* its loop runs with the host window active (game_menu_track) */
static HWND gw_menu_target(uint16_t owner);
static void gw_menu_changed(HWND h, int on);
static int game_menu_bar_msg(HWND h, UINT msg, WPARAM w, LPARAM l, LRESULT *r);
static void game_menu_note(UINT msg, WPARAM w);
static int bar_dark(HWND h);
static void bar_line(HWND h);

void hw_set_quiet(int quiet)
{
    g_quiet = quiet;
}

/* ---- memory and diagnostics ------------------------------------------------------------------ */
static wchar_t *widen(const char *s, UINT cp)
{
    int n = MultiByteToWideChar(cp, 0, s, -1, NULL, 0);
    wchar_t *w = (wchar_t *)calloc((size_t)(n > 0 ? n : 1), sizeof(wchar_t));
    if (w != NULL && n > 0) {
        (void)MultiByteToWideChar(cp, 0, s, -1, w, n);
    }
    return w;
}

void host_message(const char *title, const char *text)
{
    wchar_t *t;
    wchar_t *m;
    if (g_quiet) {
        g_messages++;
        fprintf(stderr, "[message] %s: %s\n", title != NULL ? title : "",
                text != NULL ? text : "");
        return;
    }
    t = widen(title != NULL ? title : "", 1252);
    m = widen(text != NULL ? text : "", 1252);
    g_host_box++;                              /* UX1: a close request meanwhile is ignored */
    hw_pause_begin();                          /* extension PAU1: the back end's box pauses the game */
    /* extension UX4: in the colour preference's mode (hw_message_box) */
    (void)hw_message_box(g_options != NULL ? g_options : g_hwnd, m != NULL ? m : L"", t != NULL ? t : L"",
                         MB_OK | MB_ICONEXCLAMATION | MB_TASKMODAL);
    hw_pause_end();
    g_host_box--;
    free(t);
    free(m);
}

void *host_alloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (p == NULL) {
        host_message(HOST_CAPTION, "Out of host memory.");
        ExitProcess(4);
    }
    return p;
}

void host_free(void *p)
{
    free(p);
}

/* ---- MODERN-18 (host.h): the presentation's worker thread ------------------------------------------------------- */
static HANDLE g_wk_thread;
static SRWLOCK g_wk_lock = SRWLOCK_INIT;
static void (*g_wk_fn)(void *arg);
static void *g_wk_arg;
static SRWLOCK g_wk_ulock = SRWLOCK_INIT;    /* MODERN-27: g_wk_thread's priority and g_wk_urged */
static int g_wk_urged;

static DWORD WINAPI wk_main(LPVOID unused)
{
    (void)unused;
    g_wk_fn(g_wk_arg);
    return 0;
}

int host_worker_start(void (*fn)(void *arg), void *arg)
{
    if (g_wk_thread != NULL || fn == NULL) {
        return -1;
    }
    g_wk_fn = fn;
    g_wk_arg = arg;
    g_wk_urged = 0;
    g_wk_thread = CreateThread(NULL, 0, wk_main, NULL, 0, NULL);
    if (g_wk_thread == NULL) {
        return -1;
    }
    (void)SetThreadPriority(g_wk_thread, THREAD_PRIORITY_BELOW_NORMAL);
    return 0;
}

void host_worker_join(void)
{
    if (g_wk_thread != NULL) {
        (void)WaitForSingleObject(g_wk_thread, INFINITE);
        AcquireSRWLockExclusive(&g_wk_ulock);   /* MODERN-27: not while host_worker_urge uses it */
        CloseHandle(g_wk_thread);
        g_wk_thread = NULL;
        ReleaseSRWLockExclusive(&g_wk_ulock);
    }
}

void host_worker_lock(void)
{
    AcquireSRWLockExclusive(&g_wk_lock);
}

void host_worker_unlock(void)
{
    ReleaseSRWLockExclusive(&g_wk_lock);
}

void host_worker_nap(void)
{
    Sleep(1);
}

/* MODERN-27 (host.h) */
void host_worker_urge(int on)
{
    AcquireSRWLockExclusive(&g_wk_ulock);
    if (g_wk_thread != NULL && g_wk_urged != (on != 0)) {
        g_wk_urged = on != 0;
        (void)SetThreadPriority(g_wk_thread, on ? THREAD_PRIORITY_NORMAL : THREAD_PRIORITY_BELOW_NORMAL);
    }
    ReleaseSRWLockExclusive(&g_wk_ulock);
}

#include "host_par.inc"                        /* MODERN-24: host_par_* */

static void close_files(void)
{
    int i;
    for (i = 0; i < HW_MAX_FILES; i++) {
        if (g_files[i].h != NULL) {
            CloseHandle(g_files[i].h);
        }
        free(g_files[i].mem);
        memset(&g_files[i], 0, sizeof g_files[i]);
    }
}

void host_fault(int kind, uint32_t address, uint32_t site, const char *what)
{
    char msg[512];
    snprintf(msg, sizeof msg,
             "General protection fault (kind %d) at %04X:%04X in statement %04X:%04X: %s\n\n"
             "civ64 stops here, as the original program would have been stopped.",
             kind, (unsigned)(address >> 16), (unsigned)(address & 0xFFFFu),
             (unsigned)(site >> 16), (unsigned)(site & 0xFFFFu), what != NULL ? what : "");
    host_message(HOST_CAPTION, msg);
    present_diag_log();                        /* draft A 5.3: the debug log */
    close_files();
    ExitProcess(3);
}

void host_exit(int code)
{
    if (g_hwnd != NULL && g_settings_hook != NULL) {
        g_settings_hook();                     /* F111: the placement at the game's end too */
    }
    present_diag_log();                        /* draft A 5.3: the debug log */
    stream_stop();                             /* OPT-AUDIO-IBM-04: the device closed, its thread ended */
    close_files();
    ExitProcess((UINT)code);
}

void host_log(const char *msg)
{
    /* MODERN-37: the same text in one call where it fits (each OutputDebugStringA costs some microseconds without a
     * debugger: the game frees a locked block, w16_GlobalFree's log line, for most map squares at 1:1) */
    char line[512];
    size_t n = strlen(msg);
    if (n + 2u <= sizeof line) {
        memcpy(line, msg, n);
        line[n] = '\n';
        line[n + 1u] = '\0';
        OutputDebugStringA(line);
        return;
    }
    OutputDebugStringA(msg);
    OutputDebugStringA("\n");
}

void host_coverage(uint32_t addr, const char *name)
{
    (void)addr;
    (void)name;
}

/* ---- files of the data directory --------------------------------------------------------------- */
/* a folder name without its trailing separators into out (MAX_PATH); NULL or empty: empty */
static int set_folder(wchar_t *out, const wchar_t *dir)
{
    size_t n = dir != NULL ? wcslen(dir) : 0u;
    if (n >= MAX_PATH - 16u) {
        return -1;
    }
    wcscpy_s(out, MAX_PATH, dir != NULL ? dir : L"");
    while (n > 0u && (out[n - 1u] == L'\\' || out[n - 1u] == L'/')) {
        out[--n] = L'\0';
    }
    return 0;
}

static void data_zip_close(void)
{
    if (g_data_has_zip) {
        zip_close(&g_data_zip);
    }
    g_data_has_zip = 0;
    g_data_prefix[0] = '\0';
}

int hw_set_datadir(const wchar_t *dir)
{
    if (dir != NULL && wcslen(dir) >= MAX_PATH - 16u) {
        return -1;
    }
    data_zip_close();
    return set_folder(g_datadir, dir);
}

int hw_set_datazip(const uint8_t *zip, uint32_t size)
{
    char err[600];
    size_t prefix = 0u;
    int i;
    data_zip_close();
    g_datadir[0] = L'\0';
    if (zip == NULL) {
        return 0;
    }
    if (zip_open(&g_data_zip, zip, size, err, sizeof err) != 0) {
        return -1;
    }
    i = zip_find_base(&g_data_zip, "civ.exe", &prefix);
    if (i < 0 || prefix > ZIP_MAX_NAME) {
        zip_close(&g_data_zip);
        return -1;
    }
    memcpy(g_data_prefix, g_data_zip.entries[i].name, prefix);
    g_data_prefix[prefix] = '\0';
    g_data_has_zip = 1;
    return 0;
}

int hw_set_savedir(const wchar_t *dir)
{
    return set_folder(g_savedir, dir);
}

int hw_refused_dir(const wchar_t *dir)
{
    static const wchar_t tail[] = L"\\original\\CIVWIN";
    wchar_t buf[MAX_PATH];
    size_t n = wcslen(dir);
    size_t t = wcslen(tail);
    size_t i;
    if (n >= MAX_PATH) {
        return 1;
    }
    for (i = 0; i <= n; i++) {
        buf[i] = (dir[i] == L'/') ? L'\\' : dir[i];
    }
    while (n > 0u && buf[n - 1u] == L'\\') {
        buf[--n] = L'\0';
    }
    return n >= t && _wcsicmp(buf + n - t, tail) == 0;
}

/* a path component whose name before its first '.' (trailing spaces ignored) is a DOS device name
 * (CON, PRN, AUX, NUL, COM1..COM9, LPT1..LPT9, any case): Windows opens the device instead of a
 * file (phase 8 audit A6) */
static int is_device_name(const char *c, size_t len)
{
    static const char *const names[] = { "CON", "PRN", "AUX", "NUL" };
    char u[5];
    size_t k;
    size_t b = 0u;
    while (b < len && c[b] != '.') {
        b++;
    }
    while (b > 0u && c[b - 1u] == ' ') {
        b--;
    }
    if (b != 3u && b != 4u) {
        return 0;
    }
    for (k = 0; k < b; k++) {
        u[k] = (char)((c[k] >= 'a' && c[k] <= 'z') ? c[k] - 'a' + 'A' : c[k]);
    }
    u[b] = '\0';
    if (b == 3u) {
        for (k = 0; k < sizeof names / sizeof names[0]; k++) {
            if (strcmp(u, names[k]) == 0) {
                return 1;
            }
        }
        return 0;
    }
    return (strncmp(u, "COM", 3) == 0 || strncmp(u, "LPT", 3) == 0) && u[3] >= '1' && u[3] <= '9';
}

int hw_valid_relpath(const char *rel)
{
    size_t i;
    size_t n = strlen(rel);
    size_t start = 0u;
    if (n == 0u || n > 127u || rel[0] == '\\' || rel[0] == '/') {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)rel[i];
        if (c < 0x20u || c >= 0x7Fu || c == ':' || c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|') {
            return 0;
        }
        if (c == '.' && rel[i + 1] == '.') {
            return 0;
        }
        if (c == '\\' || c == '/') {
            if (is_device_name(rel + start, i - start)) {
                return 0;
            }
            start = i + 1u;
        }
    }
    return !is_device_name(rel + start, n - start);
}

/* rel inside dir: 0, or -1 (no folder, an unsafe name, too long) */
static int path_in(const wchar_t *dir, const char *rel, wchar_t *out, size_t n)
{
    wchar_t *w;
    size_t i;
    if (dir == NULL || dir[0] == L'\0' || !hw_valid_relpath(rel)) {
        return -1;
    }
    w = widen(rel, 1252);
    if (w == NULL || wcslen(dir) + 1u + wcslen(w) + 1u > n) {
        free(w);
        return -1;
    }
    swprintf(out, n, L"%s\\%s", dir, w);
    free(w);
    for (i = 0; out[i] != L'\0'; i++) {
        if (out[i] == L'/') {
            out[i] = L'\\';
        }
    }
    return 0;
}

/* the folder the game writes: the save folder, else the source folder (empty: none) */
static const wchar_t *write_dir(void)
{
    return g_savedir[0] != L'\0' ? g_savedir : g_datadir;
}

/* the source folder below the save folder, or NULL (none, or it is the folder written) */
static const wchar_t *read_dir(void)
{
    return g_savedir[0] != L'\0' && g_datadir[0] != L'\0' ? g_datadir : NULL;
}

/* ---- FORUM-63 (state63; host_win32.h "Save States"): the state folder and its files' names ---- */
static HwStateHooks g_state;                   /* civ64's hooks (all NULL: none) */
static wchar_t g_statedir[MAX_PATH];           /* Save\States ("": none) */
static int g_state_quiet;                      /* a restore in progress: no sound */
static WPARAM g_state_vk;                      /* a shortcut's key, down: its repeats and its release are the host's */
static int g_state_mods;                       /* Ctrl (1) and Shift (2) down, from the window's own key messages */
static int g_state_hidden;                     /* the window was created hidden (hw_state_reveal shows it) */

int hw_state_slot(const char *rel)
{
    static const char stem[] = "STATE";
    int i;
    if (rel == NULL) {
        return -1;
    }
    for (i = 0; i < 5; i++) {
        if ((rel[i] & ~0x20) != stem[i]) {
            return -1;
        }
    }
    return rel[5] >= '0' && rel[5] <= '0' + HW_STATE_SLOTS && (rel[6] == '.' || rel[6] == '\0') &&
           strpbrk(rel + 6, "\\/") == NULL ? rel[5] - '0' : -1;
}

int hw_set_statedir(const wchar_t *dir)
{
    return set_folder(g_statedir, dir);
}

int hw_state_path(const char *rel, wchar_t *out, size_t n)
{
    return path_in(g_statedir, rel, out, n);
}

/* rel in the folder written; FORUM-63 (state63): a Save State's file in the state folder */
static int path_of(const char *rel, wchar_t *out, size_t n)
{
    if (g_statedir[0] != L'\0' && hw_state_slot(rel) >= 0) {
        return path_in(g_statedir, rel, out, n);
    }
    return path_in(write_dir(), rel, out, n);
}

static int is_file_w(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}

/* rel's entry in the ZIP source (a file, ASCII case ignored): its index, or -1 */
static int zip_entry_of(const char *rel)
{
    char full[ZIP_MAX_NAME + 1u];
    size_t a = strlen(g_data_prefix);
    size_t b;
    int e;
    if (!g_data_has_zip || !hw_valid_relpath(rel) || a + (b = strlen(rel)) > ZIP_MAX_NAME) {
        return -1;
    }
    memcpy(full, g_data_prefix, a);
    memcpy(full + a, rel, b + 1u);
    e = zip_find(&g_data_zip, full);
    return e >= 0 && !g_data_zip.entries[e].is_dir ? e : -1;
}

/* the ZIP source's entry e, whole: its bytes (malloc'd, one spare byte), or NULL */
static uint8_t *zip_bytes(int e)
{
    char err[600];
    uint32_t n = g_data_zip.entries[e].usize;
    uint8_t *b = (uint8_t *)malloc((size_t)n + 1u);
    if (b != NULL && zip_extract(&g_data_zip, (uint32_t)e, b, err, sizeof err) != 0) {
        free(b);
        b = NULL;
    }
    return b;
}

/* a file of a folder, whole (at most ZIP_MAX_ENTRY_SIZE bytes): its bytes (malloc'd), or NULL */
static uint8_t *file_bytes(const wchar_t *p, uint32_t *n)
{
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    LARGE_INTEGER s;
    DWORD got = 0u;
    uint8_t *b = NULL;
    if (h == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    if (GetFileSizeEx(h, &s) && s.QuadPart >= 0 && s.QuadPart <= (LONGLONG)ZIP_MAX_ENTRY_SIZE) {
        b = (uint8_t *)malloc((size_t)s.QuadPart + 1u);
        if (b != NULL && s.QuadPart > 0 && (!ReadFile(h, b, (DWORD)s.QuadPart, &got, NULL) || got != (DWORD)s.QuadPart)) {
            free(b);
            b = NULL;
        }
        *n = (uint32_t)s.QuadPart;
    }
    CloseHandle(h);
    return b;
}

/* the copy on write: the source's file (src, else the ZIP's entry e) as the new file p of the save folder: 0, or -1 */
static int copy_up(const wchar_t *src, int e, const wchar_t *p)
{
    uint32_t n = 0u;
    uint8_t *b = src != NULL ? file_bytes(src, &n) : zip_bytes(e);
    HANDLE h;
    DWORD put = 0u;
    int r = -1;
    if (b == NULL) {
        return -1;
    }
    if (src == NULL) {
        n = g_data_zip.entries[e].usize;
    }
    h = CreateFileW(p, GENERIC_WRITE, 0u, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        r = (n == 0u || (WriteFile(h, b, n, &put, NULL) && put == n)) ? 0 : -1;
        CloseHandle(h);
        if (r != 0) {
            (void)DeleteFileW(p);
        }
    }
    free(b);
    return r;
}

/* rel's folder (rel up to its last separator; none: 0) in the source below the save folder: a folder of the source
 * folder, or a folder of an entry of the ZIP */
static int source_has_parent(const char *rel)
{
    const char *last = NULL;
    const char *q;
    char d[ZIP_MAX_NAME + 2u];
    wchar_t p[MAX_PATH + 160];
    const wchar_t *rd = read_dir();
    size_t a = strlen(g_data_prefix);
    size_t len;
    size_t k;
    uint32_t i;
    for (q = rel; *q != '\0'; q++) {
        if (*q == '\\' || *q == '/') {
            last = q;
        }
    }
    len = last != NULL ? (size_t)(last - rel) : 0u;
    if (len == 0u || a + len + 1u > ZIP_MAX_NAME) {
        return 0;
    }
    memcpy(d, rel, len);
    d[len] = '\0';
    if (rd != NULL && path_in(rd, d, p, sizeof p / sizeof p[0]) == 0) {
        DWORD at = GetFileAttributesW(p);
        if (at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
            return 1;
        }
    }
    if (!g_data_has_zip) {
        return 0;
    }
    memcpy(d, g_data_prefix, a);
    memcpy(d + a, rel, len);
    d[a + len] = '/';
    d[a + len + 1u] = '\0';
    for (k = 0u; d[k] != '\0'; k++) {
        d[k] = d[k] == '\\' ? '/' : d[k];
    }
    for (i = 0u; i < g_data_zip.count; i++) {
        if (_strnicmp(g_data_zip.entries[i].name, d, a + len + 1u) == 0) {
            return 1;
        }
    }
    return 0;
}

static HwFile *file_of(int fid)
{
    return (fid >= 0 && fid < HW_MAX_FILES && g_files[fid].used) ? &g_files[fid] : NULL;
}

static int data_read_plain(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);

int host_file_open(const char *relpath, int mode, int create, int truncate)
{
    wchar_t p[MAX_PATH + 160];
    wchar_t src[MAX_PATH + 160];
    const wchar_t *rd = read_dir();
    DWORD access = (mode == HOST_OPEN_READ) ? GENERIC_READ
                   : (mode == HOST_OPEN_WRITE) ? GENERIC_WRITE : (GENERIC_READ | GENERIC_WRITE);
    DWORD disp = create ? (truncate ? CREATE_ALWAYS : OPEN_ALWAYS)
                        : (truncate ? TRUNCATE_EXISTING : OPEN_EXISTING);
    int below = 0;                             /* only the source holds it: 1 its folder (src), 2 its ZIP (e) */
    int e = -1;
    HANDLE h;
    int i;
    if (!hw_valid_relpath(relpath)) {
        return -1;
    }
    for (i = 0; i < HW_MAX_FILES && g_files[i].used; i++) {
    }
    if (i == HW_MAX_FILES) {
        return -1;
    }
    if (mode == HOST_OPEN_READ && !create && !truncate && (e = gmod_rsc_index(relpath)) >= 0) {
        /* MOD-02 (present/gmod.h, docs/graphics-mods-record.md): civdataN.rsc of the active graphics mod, merged with
         * the original found as host_data_read finds it, read only from memory; the original's own path otherwise */
        uint8_t *img = NULL;
        uint32_t n = 0u;
        if (gmod_rsc_read(e, relpath, data_read_plain, &img, &n)) {
            uint8_t *b = (uint8_t *)malloc(n);
            if (b != NULL) {
                memcpy(b, img, n);
            }
            host_free(img);
            if (b == NULL) {
                return -1;
            }
            g_files[i].mem = b;
            g_files[i].size = n;
            g_files[i].pos = 0u;
            g_files[i].used = 1;
            return i;
        }
        e = -1;
    }
    if (path_of(relpath, p, sizeof p / sizeof p[0]) != 0 || !is_file_w(p)) {
        if (rd != NULL && path_in(rd, relpath, src, sizeof src / sizeof src[0]) == 0 && is_file_w(src)) {
            below = 1;
        } else if ((e = zip_entry_of(relpath)) >= 0) {
            below = 2;
        }
    }
    if (below != 0 && mode == HOST_OPEN_READ && !create && !truncate) {
        /* read only: the source's file itself */
        if (below == 2) {
            uint8_t *b = zip_bytes(e);
            if (b == NULL) {
                return -1;
            }
            g_files[i].mem = b;
            g_files[i].size = g_data_zip.entries[e].usize;
            g_files[i].pos = 0u;
            g_files[i].used = 1;
            return i;
        }
        h = CreateFileW(src, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    } else {
        if (path_of(relpath, p, sizeof p / sizeof p[0]) != 0) {
            return -1;                         /* nothing is written: a ZIP source without a save folder */
        }
        if (below != 0 || (create && source_has_parent(relpath))) {
            /* the folders of relpath that only the source has, made in the folder written */
            size_t k;
            for (k = wcslen(write_dir()) + 1u; p[k] != L'\0'; k++) {
                if (p[k] == L'\\') {
                    p[k] = L'\0';
                    (void)CreateDirectoryW(p, NULL);
                    p[k] = L'\\';
                }
            }
        }
        if (below != 0) {
            if (truncate) {
                disp = CREATE_ALWAYS;          /* the source's file emptied: a new empty file */
            } else if (copy_up(below == 1 ? src : NULL, e, p) != 0) {
                return -1;
            }
        }
        h = CreateFileW(p, access, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, disp, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    g_files[i].h = h;
    g_files[i].used = 1;
    return i;
}

int32_t host_file_read(int fid, void *buf, uint32_t n)
{
    HwFile *f = file_of(fid);
    DWORD got = 0;
    if (f == NULL) {
        return -1;
    }
    if (f->h == NULL) {
        uint32_t k = f->pos < f->size ? f->size - f->pos : 0u;
        k = k < n ? k : n;
        if (k > 0u) {
            memcpy(buf, f->mem + f->pos, k);
        }
        f->pos += k;
        return (int32_t)k;
    }
    if (!ReadFile(f->h, buf, n, &got, NULL)) {
        return -1;
    }
    return (int32_t)got;
}

int32_t host_file_write(int fid, const void *buf, uint32_t n)
{
    HwFile *f = file_of(fid);
    DWORD put = 0;
    if (f == NULL || f->h == NULL || !WriteFile(f->h, buf, n, &put, NULL)) {
        return -1;                             /* a ZIP entry is read only */
    }
    return (int32_t)put;
}

int32_t host_file_seek(int fid, int32_t off, int whence)
{
    HwFile *f = file_of(fid);
    LARGE_INTEGER d;
    LARGE_INTEGER pos;
    if (f == NULL) {
        return -1;
    }
    if (f->h == NULL) {
        int64_t at = (int64_t)(whence == 1 ? f->pos : whence == 2 ? f->size : 0u) + off;
        if (at < 0 || at > 0x7FFFFFFF) {
            return -1;
        }
        f->pos = (uint32_t)at;
        return (int32_t)at;
    }
    d.QuadPart = off;
    if (!SetFilePointerEx(f->h, d, &pos, whence == 1 ? FILE_CURRENT : whence == 2 ? FILE_END : FILE_BEGIN) ||
        pos.QuadPart > 0x7FFFFFFF) {
        return -1;
    }
    return (int32_t)pos.QuadPart;
}

int32_t host_file_size(int fid)
{
    HwFile *f = file_of(fid);
    LARGE_INTEGER s;
    if (f == NULL) {
        return -1;
    }
    if (f->h == NULL) {
        return (int32_t)f->size;
    }
    if (!GetFileSizeEx(f->h, &s) || s.QuadPart > 0x7FFFFFFF) {
        return -1;
    }
    return (int32_t)s.QuadPart;
}

int host_file_truncate(int fid)
{
    HwFile *f = file_of(fid);
    return (f != NULL && f->h != NULL && SetEndOfFile(f->h)) ? 0 : -1;
}

int host_file_close(int fid)
{
    HwFile *f = file_of(fid);
    if (f == NULL) {
        return -1;
    }
    if (f->h != NULL) {
        CloseHandle(f->h);
    }
    free(f->mem);
    memset(f, 0, sizeof *f);
    return 0;
}

int host_file_exists(const char *relpath)
{
    wchar_t p[MAX_PATH + 160];
    const wchar_t *rd = read_dir();
    return (path_of(relpath, p, sizeof p / sizeof p[0]) == 0 && is_file_w(p)) ||
           (rd != NULL && path_in(rd, relpath, p, sizeof p / sizeof p[0]) == 0 && is_file_w(p)) ||
           zip_entry_of(relpath) >= 0;
}

/* the folder written only: the source's files stay (a file only the source holds: -1) */
int host_file_delete(const char *relpath)
{
    wchar_t p[MAX_PATH + 160];
    if (path_of(relpath, p, sizeof p / sizeof p[0]) != 0) {
        return -1;
    }
    return DeleteFileW(p) ? 0 : -1;
}

/* a DOS name for a directory entry: the long name when it is already 8.3 ASCII, else the short
 * name; upper case as DOS lists it; 0 when there is none */
static int dos_name(const WIN32_FIND_DATAW *fd, char out[13])
{
    const wchar_t *src = fd->cFileName;
    size_t n = wcslen(src);
    size_t i;
    const wchar_t *dot = wcschr(src, L'.');
    int ok = n <= 12u && (dot == NULL ? n <= 8u : (dot - src <= 8 && wcslen(dot + 1) <= 3u &&
                                                   wcschr(dot + 1, L'.') == NULL));
    for (i = 0; ok && i < n; i++) {
        ok = src[i] > 0x20 && src[i] < 0x7F && src[i] != L' ';
    }
    if (!ok) {
        src = fd->cAlternateFileName;
        n = wcslen(src);
        if (n == 0u || n > 12u) {
            return 0;
        }
    }
    for (i = 0; i < n; i++) {
        wchar_t c = src[i];
        out[i] = (char)((c >= L'a' && c <= L'z') ? c - 32 : c);
    }
    out[n] = '\0';
    return 1;
}

/* name among the first count names (ASCII case ignored) */
static int listed(char (*names)[13], int count, const char *name)
{
    int i;
    for (i = 0; i < count; i++) {
        if (_stricmp(names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* the directory listing of reldir in the folder dir, after the count names already listed */
static int dir_list_in(const wchar_t *dir, const char *reldir, const char *pattern, char (*names)[13], int count,
                       int max)
{
    wchar_t p[MAX_PATH + 160];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    wchar_t *pw;
    if (dir == NULL || dir[0] == L'\0') {
        return count;
    }
    if (reldir != NULL && reldir[0] != '\0') {
        if (path_in(dir, reldir, p, sizeof p / sizeof p[0]) != 0) {
            return count;
        }
    } else {
        swprintf(p, sizeof p / sizeof p[0], L"%s", dir);
    }
    pw = widen(pattern != NULL && pattern[0] != '\0' ? pattern : "*.*", 1252);
    if (pw == NULL || wcschr(pw, L'\\') != NULL || wcschr(pw, L'/') != NULL ||
        wcslen(p) + 1u + wcslen(pw) + 1u > sizeof p / sizeof p[0]) {
        free(pw);
        return count;
    }
    wcscat_s(p, sizeof p / sizeof p[0], L"\\");
    wcscat_s(p, sizeof p / sizeof p[0], pw);
    free(pw);
    h = FindFirstFileW(p, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return count;
    }
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u && count < max && dos_name(&fd, names[count]) &&
            !listed(names, count, names[count])) {
            count++;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return count;
}

/* ASCII upper case */
static char up(char c)
{
    return (char)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
}

/* a DOS wildcard pattern ('*' any characters, '?' one; "*.*" everything) over a name, ASCII case ignored */
static int wild_match(const char *pat, const char *s)
{
    if (strcmp(pat, "*.*") == 0) {
        return 1;
    }
    for (; *pat != '\0'; pat++, s++) {
        if (*pat == '*') {
            for (;;) {
                if (wild_match(pat + 1, s)) {
                    return 1;
                }
                if (*s == '\0') {
                    return 0;
                }
                s++;
            }
        }
        if (*s == '\0' || (*pat != '?' && up(*pat) != up(*s))) {
            return 0;
        }
    }
    return *s == '\0';
}

/* an 8.3 ASCII name (one '.' at most, no spaces), upper case into out: 1, or 0 */
static int name_83(const char *s, char out[13])
{
    const char *dot = strchr(s, '.');
    size_t n = strlen(s);
    size_t i;
    if (n == 0u || n > 12u || (dot == NULL ? n > 8u : (dot - s > 8 || dot == s || strlen(dot + 1) > 3u ||
                                                       strchr(dot + 1, '.') != NULL))) {
        return 0;
    }
    for (i = 0; i <= n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (i < n && (c <= 0x20u || c >= 0x7Fu)) {
            return 0;
        }
        out[i] = up((char)c);
    }
    return 1;
}

/* the ZIP source's files directly in reldir whose names are 8.3 and match pattern, after the count names listed */
static int dir_list_zip(const char *reldir, const char *pattern, char (*names)[13], int count, int max)
{
    char dir[ZIP_MAX_NAME + 2u];
    size_t dl;
    size_t k;
    uint32_t i;
    if (!g_data_has_zip) {
        return count;
    }
    if (reldir != NULL && reldir[0] != '\0') {
        if (!hw_valid_relpath(reldir) || strlen(g_data_prefix) + strlen(reldir) + 1u > ZIP_MAX_NAME) {
            return count;
        }
        snprintf(dir, sizeof dir, "%s%s/", g_data_prefix, reldir);
    } else {
        snprintf(dir, sizeof dir, "%s", g_data_prefix);
    }
    dl = strlen(dir);
    for (k = 0u; k < dl; k++) {
        dir[k] = dir[k] == '\\' ? '/' : dir[k];
    }
    if (dl >= 2u && dir[dl - 2u] == '/' && dir[dl - 1u] == '/') {
        dir[--dl] = '\0';                      /* reldir with its own trailing separator */
    }
    for (i = 0u; i < g_data_zip.count && count < max; i++) {
        const ZipEntry *e = &g_data_zip.entries[i];
        const char *rest = e->name + dl;
        if (e->is_dir || strlen(e->name) <= dl || _strnicmp(e->name, dir, dl) != 0 || strchr(rest, '/') != NULL ||
            !name_83(rest, names[count]) || !wild_match(pattern != NULL && pattern[0] != '\0' ? pattern : "*.*",
                                                        names[count]) ||
            listed(names, count, names[count])) {
            continue;
        }
        count++;
    }
    return count;
}

/* the union of the save folder's, the source folder's and the ZIP's listings, each name once (the save folder's
 * first) */
int host_dir_list(const char *reldir, const char *pattern, char (*names)[13], int max)
{
    int count;
    if (reldir != NULL && reldir[0] != '\0' && !hw_valid_relpath(reldir)) {
        return 0;
    }
    count = dir_list_in(write_dir(), reldir, pattern, names, 0, max);
    count = dir_list_in(read_dir(), reldir, pattern, names, count, max);
    return dir_list_zip(reldir, pattern, names, count, max);
}

/* ---- the DOS version's files (extension D2; ext-d1-draft-E.md E.3.2): read only ---------------- */
static wchar_t g_dos_dir[MAX_PATH];      /* a folder source, or empty */
static ZipArchive g_dos_zip;             /* a ZIP source: the directory over borrowed bytes */
static int g_dos_has_zip;
static char g_dos_prefix[ZIP_MAX_NAME + 1u];   /* the folder of CIV.EXE in the ZIP, with its '/' */
static char g_dos_where[MAX_PATH * 2];   /* host_dos_where: Windows-1252 */

/* equal ignoring ASCII case (other characters exactly) */
static int ascii_ieq_w(const wchar_t *a, const char *b)
{
    for (;; a++, b++) {
        wchar_t x = *a;
        wchar_t y = (wchar_t)(unsigned char)*b;
        if (x >= L'A' && x <= L'Z') {
            x = (wchar_t)(x + 32);
        }
        if (y >= L'A' && y <= L'Z') {
            y = (wchar_t)(y + 32);
        }
        if (x != y) {
            return 0;
        }
        if (x == L'\0') {
            return 1;
        }
    }
}

int hw_find_name(const wchar_t *dir, const char *name, int want_dir, wchar_t *out, size_t n)
{
    wchar_t pat[MAX_PATH + 4];
    wchar_t best[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    size_t la = wcslen(dir), lb;
    int found = 0;
    while (la > 0u && (dir[la - 1u] == L'\\' || dir[la - 1u] == L'/')) {
        la--;
    }
    if (la + 3u > sizeof pat / sizeof pat[0]) {
        return 0;
    }
    memcpy(pat, dir, la * sizeof(wchar_t));
    memcpy(pat + la, L"\\*", 3u * sizeof(wchar_t));
    h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        int d = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u;
        if (d == (want_dir != 0) && ascii_ieq_w(fd.cFileName, name) &&
            (!found || wcscmp(fd.cFileName, best) < 0)) {
            wcscpy(best, fd.cFileName);
            found = 1;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!found) {
        return 0;
    }
    lb = wcslen(best);
    if (la + 1u + lb + 1u > n) {
        return 0;
    }
    memcpy(out, dir, la * sizeof(wchar_t));
    out[la] = L'\\';
    memcpy(out + la + 1u, best, (lb + 1u) * sizeof(wchar_t));
    return 1;
}

int hw_set_dos_source(const wchar_t *from, const uint8_t *zip, uint32_t zip_size)
{
    char err[600];
    size_t prefix = 0u;
    int i;
    if (g_dos_has_zip) {
        zip_close(&g_dos_zip);
    }
    g_dos_has_zip = 0;
    g_dos_dir[0] = L'\0';
    g_dos_prefix[0] = '\0';
    g_dos_where[0] = '\0';
    if (from == NULL || from[0] == L'\0') {
        return 0;
    }
    if (wcslen(from) >= MAX_PATH) {
        return -1;
    }
    if (zip != NULL) {
        if (zip_open(&g_dos_zip, zip, zip_size, err, sizeof err) != 0) {
            return -1;
        }
        i = zip_find_base(&g_dos_zip, "civ.exe", &prefix);
        if (i == -1) {
            i = zip_find_base(&g_dos_zip, "civ_unp.exe", &prefix);  /* E.5.3 (phase R refuses it) */
        }
        if (i < 0 || prefix > ZIP_MAX_NAME) {
            zip_close(&g_dos_zip);
            return -1;
        }
        memcpy(g_dos_prefix, g_dos_zip.entries[i].name, prefix);
        g_dos_prefix[prefix] = '\0';
        g_dos_has_zip = 1;
    } else {
        wcscpy(g_dos_dir, from);
    }
    if (WideCharToMultiByte(1252, 0, from, -1, g_dos_where, (int)sizeof g_dos_where, NULL, NULL) == 0) {
        g_dos_where[0] = '\0';
    }
    g_dos_where[sizeof g_dos_where - 1u] = '\0';
    return 0;
}

/* a plain 8.3 name: ASCII letters, digits, '_', '-' and at most one '.' */
static int dos_plain_name(const char *s)
{
    size_t base = 0u, ext = 0u;
    int dot = 0;
    for (; *s != '\0'; s++) {
        char c = *s;
        if (c == '.') {
            if (dot || base == 0u) {
                return 0;
            }
            dot = 1;
            continue;
        }
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
              c == '-')) {
            return 0;
        }
        if (dot) {
            ext++;
        } else {
            base++;
        }
    }
    return base >= 1u && base <= 8u && ext <= 3u && (!dot || ext >= 1u);
}

int host_dos_read(const char *name, uint8_t *buf, uint32_t size)
{
    if (!g_dos_has_zip && g_dos_dir[0] == L'\0') {
        return HOST_DOS_NONE;
    }
    if (name == NULL || !dos_plain_name(name)) {
        return HOST_DOS_MISSING;
    }
    if (g_dos_has_zip) {
        char full[ZIP_MAX_NAME + 16u];
        char err[600];
        int e;
        snprintf(full, sizeof full, "%s%s", g_dos_prefix, name);
        e = zip_find(&g_dos_zip, full);
        if (e < 0 || g_dos_zip.entries[e].is_dir) {
            return HOST_DOS_MISSING;
        }
        if (g_dos_zip.entries[e].usize != size) {
            return HOST_DOS_SIZE;
        }
        return zip_extract(&g_dos_zip, (uint32_t)e, buf, err, sizeof err) == 0 ? HOST_DOS_OK
                                                                                : HOST_DOS_ERROR;
    } else {
        wchar_t path[MAX_PATH];
        LARGE_INTEGER s;
        DWORD got = 0u;
        HANDLE h;
        int r = HOST_DOS_OK;
        if (!hw_find_name(g_dos_dir, name, 0, path, MAX_PATH)) {
            return HOST_DOS_MISSING;    /* files only: a directory of that name counts as missing */
        }
        /* read only: never GENERIC_WRITE, FILE_WRITE_ATTRIBUTES, DELETE or CREATE_* (E.3.5) */
        h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                        FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            return HOST_DOS_ERROR;
        }
        if (!GetFileSizeEx(h, &s) || s.QuadPart != (LONGLONG)size) {
            r = HOST_DOS_SIZE;
        } else if (size > 0u && (!ReadFile(h, buf, size, &got, NULL) || got != size)) {
            r = HOST_DOS_ERROR;
        }
        CloseHandle(h);
        return r;
    }
}

const char *host_dos_where(void)
{
    return g_dos_where;
}

/* ---- extension BS1 (begin): the data directory's files for the presentation (host.h) ---------- */
/* the file p read whole into buf when it fits (host_data_read's results) */
static int data_read_path(const wchar_t *p, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    LARGE_INTEGER s;
    DWORD got = 0u;
    HANDLE h;
    int r = HOST_DATA_OK;
    h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return HOST_DATA_ERROR;
    }
    if (!GetFileSizeEx(h, &s) || s.QuadPart < 0 || s.QuadPart > 0x7FFFFFFFLL) {
        r = HOST_DATA_ERROR;
    } else {
        uint32_t n = (uint32_t)s.QuadPart;
        if (size != NULL) {
            *size = n;
        }
        if (n > cap) {
            r = HOST_DATA_SIZE;
        } else if (n > 0u && (buf == NULL || !ReadFile(h, buf, n, &got, NULL) || got != n)) {
            r = HOST_DATA_ERROR;
        }
    }
    CloseHandle(h);
    return r;
}

/* host_data_read: a plain 8.3 name of the top level, ASCII case ignored (hw_find_name: files only), from the save
 * folder, else the source folder, else the ZIP source, read whole when it fits; read only, never GENERIC_WRITE,
 * FILE_WRITE_ATTRIBUTES, DELETE or CREATE_* (as host_dos_read, E.3.5).  MOD-02: CivDataN.rsc of the active graphics
 * mod is the merged image (present/gmod.h); data_read_plain is the lookup without it. */
int host_data_read(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    uint8_t *img = NULL;
    uint32_t n = 0u;
    int k = gmod_rsc_index(name);
    if (k >= 0 && gmod_rsc_read(k, name, data_read_plain, &img, &n)) {
        int r = n > cap ? HOST_DATA_SIZE : buf == NULL ? HOST_DATA_ERROR : HOST_DATA_OK;
        if (size != NULL) {
            *size = n;
        }
        if (r == HOST_DATA_OK) {
            memcpy(buf, img, n);
        }
        host_free(img);
        return r;
    }
    return data_read_plain(name, buf, cap, size);
}

static int data_read_plain(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    wchar_t path[MAX_PATH];
    const wchar_t *wd = write_dir();
    const wchar_t *rd = read_dir();
    int e;
    if (size != NULL) {
        *size = 0u;
    }
    if (name == NULL || !dos_plain_name(name)) {
        return HOST_DATA_MISSING;
    }
    if ((wd[0] != L'\0' && hw_find_name(wd, name, 0, path, MAX_PATH)) ||
        (rd != NULL && hw_find_name(rd, name, 0, path, MAX_PATH))) {
        return data_read_path(path, buf, cap, size);
    }
    e = zip_entry_of(name);
    if (e < 0) {
        return HOST_DATA_MISSING;
    }
    if (size != NULL) {
        *size = g_data_zip.entries[e].usize;
    }
    if (g_data_zip.entries[e].usize > cap) {
        return HOST_DATA_SIZE;
    }
    if (g_data_zip.entries[e].usize > 0u) {
        char err[600];
        if (buf == NULL || zip_extract(&g_data_zip, (uint32_t)e, buf, err, sizeof err) != 0) {
            return HOST_DATA_ERROR;
        }
    }
    return HOST_DATA_OK;
}
/* ---- extension BS1 (end) ---------------------------------------------------------------------- */

/* ---- extension SL (begin): host_data_list (host.h) ----------------------------------------------------------- */
/* name among the first n files (ASCII case ignored) */
static int data_listed(const HostDataFile *out, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (_stricmp(out[i].name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* the top-level files of the folder dir whose long name is a plain 8.3 name with the extension (the names
 * host_data_read finds: hw_find_name compares long names), with ftLastWriteTime, after the n files listed */
static int data_list_in(const wchar_t *dir, const char *ext, HostDataFile *out, int n, int max)
{
    wchar_t pat[MAX_PATH + 4];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    size_t la = dir != NULL ? wcslen(dir) : 0u;
    if (la == 0u || la + 3u > sizeof pat / sizeof pat[0]) {
        return n;
    }
    memcpy(pat, dir, la * sizeof(wchar_t));
    memcpy(pat + la, L"\\*", 3u * sizeof(wchar_t));
    h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return n;
    }
    do {
        char nm[13];
        const char *dot;
        size_t len = wcslen(fd.cFileName);
        size_t k;
        int ok = len <= 12u && (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u && n < max;
        for (k = 0u; ok && k < len; k++) {
            ok = fd.cFileName[k] > 0x20 && fd.cFileName[k] < 0x7F;
            nm[k] = (char)fd.cFileName[k];
        }
        if (!ok) {
            continue;
        }
        nm[len] = '\0';
        dot = strrchr(nm, '.');
        if (!dos_plain_name(nm) || dot == NULL || _stricmp(dot + 1, ext) != 0 || data_listed(out, n, nm)) {
            continue;
        }
        memcpy(out[n].name, nm, len + 1u);
        out[n].mtime = ((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        n++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

/* the save folder's, the source folder's and the ZIP source's top-level files with the extension, each name once (the
 * save folder's first); a ZIP entry's time is its MS-DOS local time as UTC FILETIME; read only */
int host_data_list(const char *ext, HostDataFile *out, int max)
{
    size_t el = ext != NULL ? strlen(ext) : 0u;
    size_t pl = strlen(g_data_prefix);
    uint32_t i;
    int n;
    if (out == NULL || max <= 0 || el == 0u || el > 3u) {
        return 0;
    }
    n = data_list_in(write_dir(), ext, out, 0, max);
    n = data_list_in(read_dir(), ext, out, n, max);
    for (i = 0u; g_data_has_zip && i < g_data_zip.count && n < max; i++) {
        const ZipEntry *e = &g_data_zip.entries[i];
        const char *nm = e->name + pl;
        const char *dot;
        FILETIME local;
        FILETIME utc;
        if (e->is_dir || strlen(e->name) <= pl || strlen(nm) > 12u || (pl > 0u && _strnicmp(e->name, g_data_prefix, pl) != 0) ||
            !dos_plain_name(nm) || (dot = strrchr(nm, '.')) == NULL || _stricmp(dot + 1, ext) != 0 ||
            data_listed(out, n, nm)) {
            continue;
        }
        memcpy(out[n].name, nm, strlen(nm) + 1u);
        out[n].mtime = 0u;
        if (DosDateTimeToFileTime(e->mdate, e->mtime, &local) && LocalFileTimeToFileTime(&local, &utc)) {
            out[n].mtime = ((uint64_t)utc.dwHighDateTime << 32) | utc.dwLowDateTime;
        }
        n++;
    }
    return n;
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

/* ---- time ------------------------------------------------------------------------------------ */
void host_local_datetime(HostDateTime *t)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    t->year = st.wYear;
    t->month = (uint8_t)st.wMonth;
    t->day = (uint8_t)st.wDay;
    t->dow = (uint8_t)st.wDayOfWeek;
    t->hour = (uint8_t)st.wHour;
    t->minute = (uint8_t)st.wMinute;
    t->second = (uint8_t)st.wSecond;
    t->hundredths = (uint8_t)(st.wMilliseconds / 10u);
}

/* ---- extension PAU1 (begin): the host pause (the user's report of 2026-10-22 about 13:10 UTC) ----------------
 * The window menu (the title bar's right click, the icon, Alt+Space, its submenus Display, Map zoom and Graphics)
 * and the move or size of the window are Windows' modal loops, entered from DefWindowProc inside pump() on the game
 * thread; the back end's own boxes (About, the exit warning, Locate DOS files..., its messages) are modal too.  The
 * game thread waits meanwhile, but the host clock went on: at the next sync point host_sync.c moved the emulated clock
 * (GetTickCount, the timers, w16q_now_us: the intros', Birth's and the presentation's clocks) over the whole span at
 * once, and the game caught the animation up at full speed; PlaySoundW's sound played on.  Now such a loop or box is
 * a pause: host_now_us stands still at the pause's start and leaves the paused span out afterwards (so the emulated
 * clock, which follows it, never sees the span: no catch-up, no timer due because of it), and the sound now playing
 * pauses and resumes where it was (sound_pause).  The game's own menus and dialogs (inside the emulation, and its file
 * chooser) are not paused: they are the game's time.  Nestable: the outermost begin and end count. */
static int g_pause_depth;              /* pauses open now (nested) */
static uint64_t g_pause_at;            /* the raw clock at the outermost pause's start */
static uint64_t g_paused_us;           /* the paused spans so far, left out of host_now_us */
static uint32_t g_pauses;              /* outermost pauses so far (tests) */
static void sound_pause(int on);

static uint64_t raw_now_us(void)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (f.QuadPart == 0) {
        QueryPerformanceFrequency(&f);
    }
    QueryPerformanceCounter(&c);
    if (f.QuadPart == 10000000 && c.QuadPart >= 0) {
        /* MODERN-37: the usual 10 MHz counter: the expression below is c / 10 then (c / 10^7 * 10^6 + c % 10^7 / 10),
         * one division by a constant for its three (the hidden profiles read the clock at each probe they get) */
        return (uint64_t)c.QuadPart / 10u;
    }
    return (uint64_t)(c.QuadPart / f.QuadPart) * 1000000u +
           (uint64_t)(c.QuadPart % f.QuadPart) * 1000000u / (uint64_t)f.QuadPart;
}

void hw_pause_begin(void)
{
    if (g_pause_depth++ == 0) {
        g_pause_at = raw_now_us();
        g_pauses++;
        sound_pause(1);
    }
}

void hw_pause_end(void)
{
    if (g_pause_depth <= 0) {
        return;                                /* unpaired: ignored */
    }
    if (--g_pause_depth == 0) {
        g_paused_us += raw_now_us() - g_pause_at;
        sound_pause(0);
    }
}

int hw_paused(void)
{
    return g_pause_depth > 0;
}

uint64_t hw_paused_us(void)
{
    return g_paused_us + (g_pause_depth > 0 ? raw_now_us() - g_pause_at : 0u);
}

uint32_t hw_pauses(void)
{
    return g_pauses;
}
/* ---- extension PAU1 (end) ----------------------------------------------------------------------------------- */

/* the game's time: the host clock without the paused spans (extension PAU1), standing still during a pause */
static uint64_t g_state_ahead_us;      /* FORUM-63 (state63): the waits a restore did not sit out (below) */

uint64_t host_now_us(void)
{
    return (g_pause_depth > 0 ? g_pause_at : raw_now_us()) - g_paused_us + g_state_ahead_us;
}

static void pump(void);
static void modern_chrome_check(void);
static void display_boundary(void);
static void game_menu_sync(void);
static int game_menu_pending(void);            /* MODERN-35 */
static int g_game_menu_tracking;               /* OPT-DISPLAY-NATIVE-MENU: the game's native menu loop runs */
static DWORD g_game_menu_hold;                 /* a click on its bar handed to the game: its time (0: none) */
#define GAME_MENU_HOLD_MS 1000u
static void dump_tick(const uint32_t *logical, int32_t w, int32_t h);

/* waits for real time to reach t, pumping the window; returns early when input arrives */
void host_sleep_until_us(uint64_t t)
{
    uint64_t waited_from = 0u;
    if (!g_timer_tried) {
        g_timer_tried = 1;
        g_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                         TIMER_ALL_ACCESS);
    }
    for (;;) {
        uint64_t now = host_now_us();
        int queued = g_ev_head != g_ev_tail;
        if (now + 500u >= t || queued || g_pause_depth > 0) {   /* PAU1: paused time never reaches t */
            return;
        }
        if (g_state_quiet) {
            /* FORUM-63 (state63): a restore's intro and title run unseen: the game's time is at t at once (the host
             * clock moves on by the wait; every reader of host_now_us sees one clock, and nothing is owed later) */
            g_state_ahead_us += t - now;
            return;
        }
        if (g_timer != NULL) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)((t - now) * 10u);      /* relative, 100 ns units */
            if (pspeed_on) {
                waited_from = now;             /* MODERN-23: the speed log's time not busy */
            }
            if (SetWaitableTimer(g_timer, &due, 0, NULL, NULL, FALSE)) {
                (void)MsgWaitForMultipleObjects(1, &g_timer, FALSE, INFINITE, QS_ALLINPUT);
            } else {
                (void)MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)((t - now) / 1000u),
                                                QS_ALLINPUT);
            }
        } else {
            if (pspeed_on) {
                waited_from = now;
            }
            (void)MsgWaitForMultipleObjects(0, NULL, FALSE, (DWORD)((t - now) / 1000u),
                                            QS_ALLINPUT);
        }
        if (waited_from != 0u) {
            uint64_t back = host_now_us();
            pspeed_waited(back > waited_from ? back - waited_from : 0u);
            pspeed_pump(back, 1);              /* MODERN-44 (F12): input would have ended the wait */
            waited_from = 0u;
        }
        pump();
    }
}

/* ---- input ------------------------------------------------------------------------------------- */
/* Extension D3 (ext-d1-draft-A.md 10.1, K4): the window procedure hands each host input to the
 * arrival stage (present/arrive.c: S2's Alt+Enter rule, the Alt, Ctrl and Shift hold rule, the
 * Ctrl+Shift+Backspace chord, the mouse mapping with the outside-image rule and the press latch);
 * this back end keeps the Win32 parts: TranslateMessage and the Windows-1252 character, the dead-
 * character loop, the capture and acting on the host commands. */
static void push(const HostEvent *ev)
{
    int next = (g_ev_tail + 1) % HW_EVENTS;
    if (next == g_ev_head) {
        if (g_ev_lost++ == 0u) {               /* full: the host input is dropped (logged once) */
            host_log("host input dropped: the event ring is full");
        }
        if (pspeed_on && (ev->type == HOST_EV_KEYDOWN || ev->type == HOST_EV_LBUTTONDOWN ||
                          ev->type == HOST_EV_RBUTTONDOWN)) {
            /* MODERN-44 (F12): a press dropped is an outcome of its own in the speed log */
            pspeed_input_dropped(ev->type == HOST_EV_KEYDOWN ? PSP_IN_KEY : PSP_IN_CLICK, host_now_us());
        }
        return;
    }
    g_ev[g_ev_tail] = *ev;
    if (pspeed_on) {
        /* MODERN-23: the speed log's times.  The message's own time (GetMessageTime, the message being handled now:
         * this push comes from its handling; a stale or foreign one, over a second old, counts as now) */
        uint64_t now = host_now_us();
        DWORD tick = GetTickCount();
        DWORD age = tick - (DWORD)GetMessageTime();
        DWORD qage = g_key_msg_set ? tick - g_key_msg_time : age;
        g_ev_came[g_ev_tail] = now;
        g_ev_made[g_ev_tail] = age < 1000u && (uint64_t)age * 1000u < now ? now - (uint64_t)age * 1000u : now;
        /* MODERN-44 (F12): the age kept whole as well, for the IN line's qd= and its origin on the raw clock (the rule
         * above stays os='s, unchanged for the A/B with earlier logs: for a key it reads the time of key_down's
         * character peek, about now); a key's from its own message (key_down); a message time ahead of the tick
         * count (the difference past 2^31 ms) is unusable */
        g_ev_age[g_ev_tail] = qage < 0x80000000u ? (uint64_t)qage * 1000u : PSP_AGE_UNKNOWN;
        g_ev_pz[g_ev_tail] = hw_paused_us();
    }
    g_ev_tail = next;
}

int host_poll_event(HostEvent *ev)
{
    game_menu_sync();                          /* OPT-DISPLAY-NATIVE-MENU: the model as it is now, before input */
    gw_bars_sync();                            /* NW-08: the map window's scroll bars as the stage's */
    pump();
    display_boundary();                        /* OPT-DISPLAY-MODEL-02: a change waiting for the mouse's release */
    if (g_state.poll != NULL) {
        g_state.poll();                        /* FORUM-63 (state63): civ64's Save States step */
    }
    if (g_ev_head == g_ev_tail) {
        return 0;
    }
    *ev = g_ev[g_ev_head];
    if (pspeed_on && (ev->type == HOST_EV_KEYDOWN || ev->type == HOST_EV_LBUTTONDOWN ||
                      ev->type == HOST_EV_RBUTTONDOWN)) {
        pspeed_input_aged(ev->type == HOST_EV_KEYDOWN ? PSP_IN_KEY : PSP_IN_CLICK, g_ev_made[g_ev_head],
                          g_ev_came[g_ev_head], host_now_us(), g_ev_age[g_ev_head],
                          g_ev_pz[g_ev_head]);  /* MODERN-23: the speed log; MODERN-44: qd=, qorg=, pause= */
    }
    g_ev_head = (g_ev_head + 1) % HW_EVENTS;
    return 1;
}

int hw_char_1252(unsigned wc)
{
    wchar_t w = (wchar_t)wc;
    char b = 0;
    BOOL used = FALSE;
    if (wc == 0u || wc > 0xFFFFu) {
        return -1;
    }
    if (WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, &w, 1, &b, 1, NULL, &used) != 1 || used) {
        return -1;
    }
    return (unsigned char)b;
}

uint32_t hw_dropped_chars(void)
{
    return g_dropped;
}

static uint16_t scan_of(LPARAM l)
{
    return (uint16_t)(((l >> 16) & 0xFF) | (((l >> 24) & 1) ? 0x100 : 0));
}

/* ---- extension UX4 (begin): Windows' own Shift release before a keypad key ------------------------------
 * With Num Lock on and Shift down a keypad key acts as its navigation key, and Windows releases Shift itself
 * just before it (the keypad's 0 then arrives as VK_INSERT; the user's M-3 result of 2026-10-16).  Such a
 * system keystroke carries FAKE_KEYSTROKE, lParam bit 25 (the SDK's kbd.h: "Key message lParam bits ...
 * FAKE_KEYSTROKE 0x02000000"; SCANCODE_SIMULATED is the same bit of the scan code).  A Shift release is also
 * taken as Windows' own when the next key message, already in the queue with the same message time, is a
 * keypad key (scan codes 0x47..0x53 without the extended flag, kbd.h SCANCODE_NUMPAD_FIRST..): Windows posts
 * the two together.  PiKey.fake tells the arrival stage, which holds the release back (present/arrive.c). */
#define HW_FAKE_KEYSTROKE 0x02000000L

static int pad_key_message(const MSG *n)
{
    unsigned scan = (unsigned)((n->lParam >> 16) & 0xFF);
    return (n->message == WM_KEYDOWN || n->message == WM_KEYUP || n->message == WM_SYSKEYDOWN ||
            n->message == WM_SYSKEYUP) &&
           (n->lParam & (1L << 24)) == 0 && scan >= 0x47u && scan <= 0x53u && scan != 0x4Au && scan != 0x4Eu;
}

static uint8_t fake_key(WPARAM w, LPARAM l, int up)
{
    MSG n;
    DWORD t;
    if ((l & HW_FAKE_KEYSTROKE) != 0) {
        return 1u;
    }
    if (!up || (w & 0xFFu) != VK_SHIFT || g_hwnd == NULL) {
        return 0u;
    }
    t = (DWORD)GetMessageTime();               /* this release's time, before the peek */
    /* the peek dispatches sent messages, as key_down's character peeks do: before the key's arrival */
    return PeekMessageW(&n, g_hwnd, WM_KEYFIRST, WM_KEYLAST, PM_NOREMOVE) && pad_key_message(&n) && n.time == t
               ? 1u
               : 0u;
}
/* ---- extension UX4 (end) ----------------------------------------------------------------------------------- */

/* ---- extension TLD (begin): the game's current picture under the back end's own modal boxes and loops -------
 * The game thread runs this back end's message loop (pump) at its polls and waits; a modal box or loop entered
 * from there (the window menu, a move or size of the window, the exit warning, the refusal message of the profile
 * chord) keeps the game thread waiting while the window shows the last present, and the output the game drew
 * since then (w16_present's throttle; at a poll the input is taken before the present) would stay hidden behind
 * it.  Each such entry first has w16 show that output (w16_present_view, host.h), as under Windows 3.1, where
 * it was on the screen already; the core frame trace is unchanged.  The boxes opened from the window menu
 * (About, Locate DOS files..., the profile, Switch graphics and Close items) follow its opening, where no game
 * code has run since.  The file chooser's view is w16's own (commdlg.c); the messages of a fault or of an
 * exhausted host memory (host_message) end the run and show nothing new.  hw_view_flushes counts the calls
 * (tests). */
static uint32_t g_view_flushes;

static void view_current(void)
{
    g_view_flushes++;
    w16_present_view();
}

uint32_t hw_view_flushes(void)
{
    return g_view_flushes;
}
/* ---- extension TLD (end) ------------------------------------------------------------------------------------ */

/* the player's profile switch (the chord, the system menu; draft A 10.2, 11): an accepted one is
 * recorded through the profile hook (civ64: the settings key graphics); a refusal shows the run's
 * one message, then beeps (present_player_profile) */
static void player_profile(int p)
{
    if (p == PRESENT_PROFILE_TOGGLE && g_custom.cycle != NULL && g_custom.cycle()) {
        return;                                /* CUSTOM-03: civ64 took the cycle's step (Custom is one of them) */
    }
    view_current();                            /* extension TLD: a refusal's message box over the current picture */
    if (present_player_profile(p) == 0) {
        int next = present_profile_to_come();  /* MODERN-03c: PRESENT_PROFILE_MODERN beside the profiles */
        hw_update_menu();
        if (g_profile_hook != NULL) {
            g_profile_hook(next);
        }
    }
}

/* OPT-GFX-EGA-07: a DOS style, VGA (0) or EGA (1), OPT-GFX-PC98-03 PC-98 (2).  MODERN-52: each driver is an
 * instance of the DOS profile running from the run's start (present/dosx/pdosx_api.h), so the style switches live:
 * the driver's request (present_request_dos_driver), the DOS driver hook (civ64 remembers it), then the DOS profile's
 * request as for any style (nothing more when the DOS profile is already the one to come: the driver alone changes,
 * the whole client redrawn at the next tick).  A driver not in use this run (its files refused at the start) beeps;
 * without the DOS profile: its refusal, nothing remembered. */
static void player_dos(int ega)
{
    if (present_profile(PRESENT_PROFILE_DOS) == NULL) {
        player_profile(PRESENT_PROFILE_DOS);   /* the DOS files' message (once a run), else a beep */
        return;
    }
    if (present_request_dos_driver(ega) != 0) {
        host_beep();
        return;
    }
    if (g_dos_driver_hook != NULL) {
        g_dos_driver_hook(ega);
    }
    if (present_profile_to_come() == PRESENT_PROFILE_DOS) {
        hw_update_menu();
    } else {
        player_profile(PRESENT_PROFILE_DOS);
    }
}

/* the player's map zoom (the chords, the wheel, the system menu; extension M, draft D 13): a change
 * is recorded through the zoom hook (civ64: the settings key zoom); a refusal is silent (the item
 * is grayed while the next level in is refused).  The layer shows it at the next presentation tick. */
static void player_zoom(int cmd, int steps, int at, int32_t hx, int32_t hy)
{
    const char *why = "";
    if (pmap_zoom_command(cmd, steps, at, hx, hy, &why) == 0) {
        hw_update_menu();
        if (g_zoom_hook != NULL) {
            g_zoom_hook(pmap_level());
        }
    }
}

/* the arrival stage's output: its events into the ring, the capture it asks for, its command */
static void arrived(const PiOut *o)
{
    int i;
    for (i = 0; i < o->n; i++) {
        push(&o->ev[i]);
    }
    if (o->capture == PI_CAPTURE_TAKE) {
        (void)SetCapture(g_gw_input != NULL ? g_gw_input : g_hwnd);   /* OPT-DISPLAY-NATIVE-WINDOWS-04 */
    } else if (o->capture == PI_CAPTURE_RELEASE && (GetCapture() == g_hwnd || gw_owns(GetCapture()))) {
        (void)ReleaseCapture();
    }
    if (o->cmd == PI_CMD_FULLSCREEN) {
        hw_set_fullscreen(!g_full);            /* Alt+Enter (S2) */
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
    } else if (o->cmd == PI_CMD_PROFILE) {
        player_profile(PRESENT_PROFILE_TOGGLE);   /* Ctrl+Shift+Backspace */
    } else if (o->cmd == PI_CMD_ZOOM_IN || o->cmd == PI_CMD_ZOOM_OUT || o->cmd == PI_CMD_ZOOM_RESET) {
        player_zoom(o->cmd, o->cmd_steps, o->cmd_at, o->cmd_hx, o->cmd_hy);   /* chords, wheel */
    } else if (o->cmd == PI_CMD_CLOSE) {
        exit_request(HW_QUIT_ALT_F4);          /* Alt+F4 (UX1): the close button's path */
    }
}

/* a key down (WM_KEYDOWN, WM_SYSKEYDOWN): first the character the host translates it to
 * (TranslateMessage, then the WM_CHAR / WM_SYSCHAR it posts, taken from the queue with the dead-
 * character messages; draft A 10.1: `PiKey.ch` before the call), so that a message these peeks
 * dispatch (a sent WM_KILLFOCUS) comes before the key's arrival; then the arrival stage, which
 * delivers the character with the key's press, or drops it with a press held back or taken by a
 * chord (S2: the chord consumes its key down with the attached character).  Characters without a
 * Windows-1252 code are dropped and counted. */
/* FORUM-63 (state63; host_win32.h "Save States"): the shortcut of a key press (pure) */
int hw_state_shortcut(unsigned vk, int ctrl, int shift)
{
    if (!ctrl || vk < (unsigned)VK_F1 || vk >= (unsigned)VK_F1 + HW_STATE_SLOTS) {
        return 0;
    }
    return shift ? -(int)(vk - VK_F1 + 1u) : (int)(vk - VK_F1 + 1u);
}

/* FORUM-63 (state63): a key press that is a Save State shortcut (Ctrl+F1..F5 save, Ctrl+Shift+F1..F5 load), before the
 * arrival stage: 1 taken (the game never sees the function key, its repeats or its release; the modifiers held back for
 * it serve it, as a chord's: pi_arrive_host_shortcut).  Ctrl and Shift also as this window's own key messages gave them
 * (posted input does not change GetKeyState).  Not while one of the back end's boxes is open, nor with Alt. */
static int state_key_down(const MSG *m)
{
    int cmd;
    if (m->wParam == VK_CONTROL) {
        g_state_mods |= 1;
    } else if (m->wParam == VK_SHIFT) {
        g_state_mods |= 2;
    }
    if (g_state_vk != 0u && m->wParam == g_state_vk) {
        return 1;                              /* the shortcut's key repeating */
    }
    if (m->message != WM_KEYDOWN || g_state.command == NULL || g_host_box > 0) {
        return 0;
    }
    cmd = hw_state_shortcut((unsigned)m->wParam, GetKeyState(VK_CONTROL) < 0 || (g_state_mods & 1) != 0,
                            GetKeyState(VK_SHIFT) < 0 || (g_state_mods & 2) != 0);
    if (cmd == 0) {
        return 0;
    }
    g_state_vk = m->wParam;
    pi_arrive_host_shortcut();
    g_state.command(cmd < 0, cmd < 0 ? -cmd : cmd);
    return 1;
}

static void key_down(MSG *m)
{
    PiKey k;
    PiOut o;
    MSG c;
    DWORD own;
    if (state_key_down(m)) {
        return;                                /* FORUM-63 (state63): a Save State shortcut */
    }
    memset(&k, 0, sizeof k);
    k.down = 1u;
    k.repeat = (m->lParam & (1L << 30)) != 0 ? 1u : 0u;
    k.mods = (uint8_t)(((m->message == WM_SYSKEYDOWN && (m->lParam & (1L << 29)) != 0) ? PI_ALT : 0) |
                       (GetKeyState(VK_CONTROL) < 0 ? PI_CTRL : 0) |
                       (GetKeyState(VK_SHIFT) < 0 ? PI_SHIFT : 0));
    k.vk = (uint16_t)m->wParam;
    k.scan = scan_of(m->lParam);
    k.fake = fake_key(m->wParam, m->lParam, 0);   /* extension UX4: Windows' own keystroke (lParam bit 25) */
    own = (DWORD)GetMessageTime();             /* MODERN-44 (F12): the key's own time, before the peeks replace it */
    (void)TranslateMessage(m);
    if (PeekMessageW(&c, m->hwnd, WM_CHAR, WM_CHAR, PM_REMOVE) ||
        PeekMessageW(&c, m->hwnd, WM_SYSCHAR, WM_SYSCHAR, PM_REMOVE)) {
        int b = hw_char_1252((unsigned)c.wParam);
        if (b >= 0) {
            k.ch = (uint16_t)(0x8000u | (unsigned)b);
        } else {
            g_dropped++;
        }
    }
    while (PeekMessageW(&c, m->hwnd, WM_DEADCHAR, WM_DEADCHAR, PM_REMOVE) ||
           PeekMessageW(&c, m->hwnd, WM_SYSDEADCHAR, WM_SYSDEADCHAR, PM_REMOVE)) {
    }
    pi_arrive_key(&k, &o);
    if (pspeed_on) {
        g_key_msg_time = own;                  /* MODERN-44 (F12): push's qd= for this key's events */
        g_key_msg_set = 1;
    }
    arrived(&o);
    g_key_msg_set = 0;
}

static void key_up(WPARAM w, LPARAM l)
{
    PiKey k;
    PiOut o;
    g_state_mods &= w == VK_CONTROL ? ~1 : w == VK_SHIFT ? ~2 : ~0;   /* FORUM-63 (state63) */
    if (g_state_vk != 0u && w == g_state_vk) {
        g_state_vk = 0u;                       /* FORUM-63 (state63): a Save State shortcut's key released */
        return;
    }
    memset(&k, 0, sizeof k);
    k.vk = (uint16_t)w;
    k.scan = scan_of(l);
    k.fake = fake_key(w, l, 1);                /* extension UX4: Windows' own Shift release */
    pi_arrive_key(&k, &o);
    arrived(&o);
}

/* MODERN-23: the speed log's line once a second (CIV64_SPEED_LOG, opened with the first window) */
static void speed_poll(void)
{
    static uint64_t last;
    uint64_t now = host_now_us();
    pspeed_pump(now, 0);                       /* MODERN-44 (F12): the main thread looks at its input queue */
    if (last == 0u || now - last >= 1000000u) {
        FILETIME c, e, k, u;
        uint64_t cpu = 0u;
        if (GetThreadTimes(GetCurrentThread(), &c, &e, &k, &u)) {
            cpu = ((((uint64_t)k.dwHighDateTime << 32) | k.dwLowDateTime) +
                   (((uint64_t)u.dwHighDateTime << 32) | u.dwLowDateTime)) / 10u;
        }
        pspeed_poll(now, cpu, g_vw, g_vh);
        last = now;
    }
}

static void speed_log_open(void)
{
    static int tried;
    wchar_t p[MAX_PATH];
    char about[160];
    SYSTEMTIME lt, ut;
    FILE *f = NULL;
    DWORD n;
    if (tried) {
        return;
    }
    tried = 1;
    n = GetEnvironmentVariableW(L"CIV64_SPEED_LOG", p, MAX_PATH);
    /* appended: every run after the earlier ones, each from its "# civ64 speed log" line */
    if (n == 0u || n >= MAX_PATH || _wfopen_s(&f, p, L"a") != 0 || f == NULL) {
        return;
    }
    GetLocalTime(&lt);
    GetSystemTime(&ut);
    (void)snprintf(about, sizeof about,
                   "civ64 speed log (MODERN-23), started %04u-%02u-%02u %02u:%02u:%02u local time"
                   " (%02u:%02u:%02u UTC)", lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond,
                   ut.wHour, ut.wMinute, ut.wSecond);
    pspeed_host_clock(hw_paused_us, hw_pauses); /* MODERN-44 (F12): the raw clock and the pauses (PAU1) */
    (void)pspeed_open(f, about);
}

/* ---- MODERN-25 (A1, A2: docs/modern-rendering-audit-20261105.md 2): the present trace and the frame capture ----
 * CIV64_PRESENT_TRACE names the present trace's file (ptrace.h), CIV64_CAPTURE the capture's: each show's and each
 * paint's rectangle of the window's picture at half size (the pixels at even columns and rows) appended after its
 * show, binary, little-endian: "CAP1", int32 kind (1 a show, 2 a paint), uint32 host time (us) low and high, int32
 * client width and height, int32 l, t, r, b; then for each even row from t its samples at the even columns from l,
 * 3 bytes each (R, G, B).  Both off without their variable; they only observe. */
static FILE *g_cap;
static uint64_t g_cap_flush;

static FILE *env_file(const wchar_t *var, const wchar_t *mode)
{
    wchar_t p[MAX_PATH];
    FILE *f = NULL;
    DWORD n = GetEnvironmentVariableW(var, p, MAX_PATH);
    if (n == 0u || n >= MAX_PATH || _wfopen_s(&f, p, mode) != 0) {
        return NULL;
    }
    return f;
}

static void trace_open(void)
{
    static int tried;
    if (tried) {
        return;
    }
    tried = 1;
    {
        wchar_t v[8];
        DWORD n = GetEnvironmentVariableW(L"CIV64_MODERN_VERIFY", v, 8u);
        present_verify_on = n > 0u && n < 8u && v[0] == L'1';   /* MODERN-27: the verify mode (present.h) */
        {
            static char dp[520];
            DWORD m = GetEnvironmentVariableA("CIV64_MODERN_VERIFY_DUMP", dp, (DWORD)sizeof dp);
            present_verify_dump = m > 0u && m < sizeof dp ? dp : NULL;
        }
    }
    (void)ptrace_open(env_file(L"CIV64_PRESENT_TRACE", L"w"));
    g_cap = env_file(L"CIV64_CAPTURE", L"wb");
    if (g_cap != NULL) {
        (void)setvbuf(g_cap, NULL, _IOFBF, (size_t)1 << 22);
    }
}

static void cap_rect(int kind, int32_t l, int32_t t, int32_t r, int32_t b)
{
    static uint8_t *row;
    static size_t rowcap;
    int32_t hd[9];
    uint64_t now;
    int32_t x0;
    int32_t y;
    size_t n;
    if (g_cap == NULL || g_bits == NULL) {
        return;
    }
    l = l < 0 ? 0 : l;
    t = t < 0 ? 0 : t;
    r = r > g_vw ? g_vw : r;
    b = b > g_vh ? g_vh : b;
    if (l >= r || t >= b) {
        return;
    }
    now = host_now_us();
    hd[0] = kind;
    hd[1] = (int32_t)(uint32_t)now;
    hd[2] = (int32_t)(uint32_t)(now >> 32);
    hd[3] = g_vw;
    hd[4] = g_vh;
    hd[5] = l;
    hd[6] = t;
    hd[7] = r;
    hd[8] = b;
    (void)fwrite("CAP1", 1u, 4u, g_cap);
    (void)fwrite(hd, sizeof hd[0], 9u, g_cap);
    x0 = (l + 1) & ~1;
    n = x0 < r ? (size_t)((r - x0 + 1) / 2) : 0u;
    if (n * 3u > rowcap) {
        free(row);
        rowcap = n * 3u;
        row = (uint8_t *)malloc(rowcap);
        if (row == NULL) {
            rowcap = 0u;
            return;
        }
    }
    for (y = (t + 1) & ~1; y < b; y += 2) {
        const uint32_t *src = g_bits + (size_t)y * (size_t)g_vw;
        size_t i;
        for (i = 0u; i < n; i++) {
            uint32_t v = src[x0 + 2 * (int32_t)i];
            row[3u * i] = (uint8_t)(v >> 16);
            row[3u * i + 1u] = (uint8_t)(v >> 8);
            row[3u * i + 2u] = (uint8_t)v;
        }
        (void)fwrite(row, 1u, n * 3u, g_cap);
    }
    if (now - g_cap_flush >= 250000u) {
        (void)fflush(g_cap);                    /* (the process may be ended without its exit) */
        g_cap_flush = now;
    }
}

static void pump(void)
{
    MSG m;
    if (pspeed_on) {
        speed_poll();
    }
    if (g_game_menu_tracking) {
        return;                                /* OPT-DISPLAY-NATIVE-MENU: the menu's loop has the messages */
    }
    for (;;) {
        /* OPT-DISPLAY-NATIVE-MENU: while a click on the native bar waits for the game (it opens the menu from its
         * DefWindowProc), the input stays queued, as in Windows 3.1, so that the menu's loop finds the button
         * still down and takes the release itself (a click opens the menu and leaves it open); not longer than
         * GAME_MENU_HOLD_MS, in case the game does not take the click */
        UINT only = 0u;
        if (g_game_menu_hold != 0u) {
            if (GetTickCount() - g_game_menu_hold < GAME_MENU_HOLD_MS) {
                only = PM_QS_POSTMESSAGE | PM_QS_PAINT | PM_QS_SENDMESSAGE;
            } else {
                g_game_menu_hold = 0u;
            }
        }
        if (!PeekMessageW(&m, NULL, 0, 0, PM_REMOVE | only)) {
            break;
        }
        if (m.hwnd != NULL && m.hwnd == g_hwnd &&
            (m.message == WM_KEYDOWN || m.message == WM_SYSKEYDOWN)) {
            key_down(&m);
            continue;
        }
        if (m.message == WM_QUIT) {
            PiOut o;
            pi_arrive_quit(&o);
            arrived(&o);
            continue;
        }
        (void)DispatchMessageW(&m);
    }
    cursor_menu_check();                       /* extension CUR1: a menu opened or closed under the pointer */
    modern_chrome_check();                     /* MODERN-17: the window's Modern chrome follows the graphics */
}

/* Extension 5.7 "Mouse" (the arrival stage, present/arrive.c): a client point maps to the shown
 * frame's point (present/'s layout), a point outside the image clamped to its nearest pixel; a press
 * outside the image is not delivered and neither is its release; a release outside after a press
 * inside is delivered at the clamped point (the capture).  Buttons swallowed so are left out of the
 * button state of later moves. */
static void mouse(UINT msg, WPARAM w, LPARAM l)
{
    PiOut o;
    uint16_t type = msg == WM_MOUSEMOVE     ? HOST_EV_MOUSEMOVE
                    : msg == WM_LBUTTONDOWN ? HOST_EV_LBUTTONDOWN
                    : msg == WM_LBUTTONUP   ? HOST_EV_LBUTTONUP
                    : msg == WM_RBUTTONDOWN ? HOST_EV_RBUTTONDOWN
                                            : HOST_EV_RBUTTONUP;
    pi_arrive_mouse(type, (int32_t)(short)(l & 0xFFFF), (int32_t)(short)((l >> 16) & 0xFFFF),
                    (uint16_t)w, &o);
    arrived(&o);
}

/* ---- presentation ------------------------------------------------------------------------------ */
/* the client's picture at the client's size: a new DIB section when the size changed, which
 * present/ draws completely (present_set_view; it shows it through host_show); a minimized window
 * keeps the last one.  0, or -1 when the DIB section cannot be made. */
/* extension CRT5b: the full-screen client of the window's monitor (present_set_screen; full screen is a WS_POPUP
 * window over exactly that rectangle, hw_set_fullscreen), so the CRT scanlines look in a window as full screen */
static void screen_sync(void)
{
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (g_hwnd != NULL && GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        present_set_screen((int32_t)(mi.rcMonitor.right - mi.rcMonitor.left),
                           (int32_t)(mi.rcMonitor.bottom - mi.rcMonitor.top));
    }
}

/* show_all may deliberately wait for a native owner or settled 1:1 geometry.
 * Seed the replacement backing store from the last presented pixels first, so
 * WM_PAINT during that wait keeps the admitted picture. New margins are black;
 * a fresh complete presentation replaces this overlap in the ordinary path. */
/* MODERN-35: the old picture's point (x + ox, y + oy) seeds the new one's (x, y): (ox, oy) is how far the client moved
 * within a window that kept its place and size (the native menu bar attached above it: oy its height), so that the
 * kept picture stays where it was on the screen while the layout hold keeps it (the bar covers its top rows; the scroll
 * bars its right and bottom edges), not pushed down by the bar; (0, 0) when the window itself moved or changed its
 * size (a maximize, full screen: the top left as before) */
static void view_seed(uint32_t *dst,int32_t dw,int32_t dh,const uint32_t *src,int32_t sw,int32_t sh,int32_t ox,
                      int32_t oy)
{
    int32_t row,x0=ox<0?-ox:0,x1=sw-ox<dw?sw-ox:dw;
    memset(dst,0,(size_t)dw*(size_t)dh*sizeof *dst);
    if(!src||x1<=x0)return;
    for(row=0;row<dh;row++){
        int32_t sy=row+oy;
        if(sy<0||sy>=sh)continue;
        memcpy(dst+(size_t)row*(size_t)dw+(size_t)x0,src+(size_t)sy*(size_t)sw+(size_t)(x0+ox),
               (size_t)(x1-x0)*sizeof *dst);
    }
}

/* MODERN-35: the client's place within the window (its top left from the window's) and the window's rectangle: 1 when
 * known */
static int view_client_at(POINT *p, RECT *wr)
{
    RECT w;
    POINT o;
    o.x = 0;
    o.y = 0;
    if (g_hwnd == NULL || !GetWindowRect(g_hwnd, &w) || !ClientToScreen(g_hwnd, &o)) {
        return 0;
    }
    p->x = o.x - w.left;
    p->y = o.y - w.top;
    *wr = w;
    return 1;
}
static POINT g_view_at;                        /* MODERN-35: view_client_at when the picture was made */
static RECT g_view_wr;
static int g_view_at_ok;

static int view_resize(void)
{
    RECT c;
    BITMAPINFO bi;
    void *bits = NULL;
    HBITMAP dib;
    if (g_hwnd == NULL || g_memdc == NULL || !GetClientRect(g_hwnd, &c) || c.right <= 0 ||
        c.bottom <= 0) {
        return 0;
    }
    if (g_bits != NULL && c.right == g_vw && c.bottom == g_vh) {
        g_view_at_ok = view_client_at(&g_view_at, &g_view_wr);   /* MODERN-35: the picture shows at the client's place now */
        screen_sync();                         /* extension CRT5b */
        return 0;
    }
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = c.right;
    bi.bmiHeader.biHeight = -c.bottom;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    dib = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (dib == NULL || bits == NULL) {
        if (dib != NULL) {
            (void)DeleteObject(dib);
        }
        return -1;                             /* the last picture stays */
    }
    {
        POINT at;
        RECT wr;
        int ok = view_client_at(&at, &wr);
        int kept = ok && g_view_at_ok && EqualRect(&wr, &g_view_wr);   /* the window kept its place and size */
        int32_t ox = kept ? (int32_t)(at.x - g_view_at.x) : 0;
        int32_t oy = kept ? (int32_t)(at.y - g_view_at.y) : 0;
        view_seed((uint32_t *)bits,c.right,c.bottom,g_bits,g_vw,g_vh,ox,oy);
        g_view_at = at;
        g_view_wr = wr;
        g_view_at_ok = ok;
    }
    present_set_view(NULL, 0, 0);
    screen_sync();                             /* extension CRT5b: before the new view's first drawing */
    if (g_dib != NULL) {
        (void)SelectObject(g_memdc, g_olddib);
        (void)DeleteObject(g_dib);
    }
    g_dib = dib;
    g_olddib = SelectObject(g_memdc, g_dib);
    g_bits = (uint32_t *)bits;
    g_vw = c.right;
    g_vh = c.bottom;
    present_set_view(g_bits, g_vw, g_vh);
    return 0;
}

/* PERF-68 (Windows): at most this many blits for one show's changed pixels (host_show) */
#define HW_SHOW_RECTS 32

void host_show(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint32_t *logical, int32_t w,
               int32_t h)
{
    HDC dc;
    uint64_t psp0;
    if (g_presdir[0] != L'\0' && logical != NULL &&
        (present_show_reason() == PRESENT_SHOW_TICK || present_show_reason() == PRESENT_SHOW_VIEW) &&
        !present_visible_shows_core()) {
        dump_tick(logical, w, h);              /* draft A 7.3 */
    }
    gw_sync();                                 /* OPT-DISPLAY-NATIVE-WINDOWS: the host windows follow w16's now */
    gw_panels_follow(logical, w, h);           /* NW-10: the Amiga or Atari ST panels follow the page's column */
    if (g_hwnd == NULL || g_memdc == NULL || g_bits == NULL || x1 <= x0 || y1 <= y0) {
        return;
    }
    psp0 = pspeed_on ? host_now_us() : 0u;    /* MODERN-23: the speed log */
    dc = GetDC(g_hwnd);
    if (dc != NULL) {
        PresentRect d;
        PresentRect q[HW_SHOW_RECTS];
        int nq = 0;
        const PresentRegion *rg = present_show_region();
        d.l = x0;
        d.t = y0;
        d.r = x1;
        d.b = y1;
        /* PERF-68 (Windows): the pixels of the picture this show changed, when the presentation knows them for this
         * rectangle (present.h present_show_region), are blitted as a few rectangles that hold them all, the way the
         * macOS back end copies only them into its surfaces: the window already shows every other pixel of the
         * rectangle (each earlier show blitted its own changes; WM_PAINT paints from the picture).  Not known, or
         * the rectangles nearly the whole: the rectangle whole, as before */
        if (rg != NULL && rg->rows && rg->box.l == x0 && rg->box.t == y0 && rg->box.r == x1 && rg->box.b == y1) {
            int64_t all = (int64_t)(x1 - x0) * (int64_t)(y1 - y0);
            int64_t sum = 0;
            int i;
            nq = rg->n == 0 ? -1 : present_region_rects(rg, 16, 32, q, HW_SHOW_RECTS);
            for (i = 0; i < nq; i++) {
                sum += (int64_t)(q[i].r - q[i].l) * (int64_t)(q[i].b - q[i].t);
            }
            if (nq > 0 && sum * 4 > all * 3) {
                nq = 0;                        /* (three quarters or more: one blit of the rectangle) */
            }
        }
        if (nq > 0) {
            int i;
            for (i = 0; i < nq; i++) {
                gw_stage_damage(dc, &q[i]);
            }
        } else if (nq == 0) {
            gw_stage_damage(dc, &d);           /* NW-08: one pass, the bands under the host windows' frames */
        }                                      /* (nq < 0: no pixel changed, the window shows the picture already) */
        ReleaseDC(g_hwnd, dc);
        gw_damage(&d);                         /* and the host windows' parts of the damage */
        cap_rect(1, x0, y0, x1, y1);           /* MODERN-25: the frame capture */
    }
    pspeed_add(PSP_SHOW, psp0);
}

/* ---- --dump-frames: each present as frame-NNNNN.bmp (an 8-bit BMP of the indexed virtual screen
 * with its palette), in the format tests/headless/host_headless.c writes for the harness ---------- */
int hw_set_dump_dir(const wchar_t *dir)
{
    DWORD a;
    if (dir == NULL || dir[0] == L'\0') {
        g_dumpdir[0] = L'\0';
        return 0;
    }
    a = GetFileAttributesW(dir);
    if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY) == 0u ||
        wcslen(dir) + 20u >= MAX_PATH) {
        return -1;
    }
    wcscpy_s(g_dumpdir, MAX_PATH, dir);
    return 0;
}

uint32_t hw_frames(void)
{
    return g_frames;
}

static void put_le(uint8_t *p, uint32_t v, int bytes)
{
    int i;
    for (i = 0; i < bytes; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

/* an 8-bit BMP of w x h indices (rows w bytes apart) with a 256-entry R, G, B table */
static void write_bmp8(const wchar_t *path, const uint8_t *screen, int w, int h, const uint8_t *rgb)
{
    static const uint8_t pad[4] = {0, 0, 0, 0};
    uint8_t head[14 + 40 + 1024];
    uint32_t off = (uint32_t)sizeof head;
    uint32_t stride = ((uint32_t)w + 3u) & ~3u;   /* BMP rows are 4-byte aligned */
    HANDLE fh;
    DWORD put = 0;
    int ok;
    int y;
    int i;
    memset(head, 0, sizeof head);
    head[0] = 'B';
    head[1] = 'M';
    put_le(head + 2, off + stride * (uint32_t)h, 4);
    put_le(head + 10, off, 4);
    put_le(head + 14, 40u, 4);
    put_le(head + 18, (uint32_t)w, 4);
    put_le(head + 22, (uint32_t)h, 4);
    put_le(head + 26, 1u, 2);
    put_le(head + 28, 8u, 2);
    put_le(head + 34, stride * (uint32_t)h, 4);
    put_le(head + 38, 2835u, 4);
    put_le(head + 42, 2835u, 4);
    put_le(head + 46, 256u, 4);
    for (i = 0; i < 256; i++) {
        head[54 + 4 * i] = rgb[3 * i + 2];
        head[54 + 4 * i + 1] = rgb[3 * i + 1];
        head[54 + 4 * i + 2] = rgb[3 * i];
    }
    fh = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) {
        return;
    }
    ok = WriteFile(fh, head, (DWORD)sizeof head, &put, NULL);
    for (y = h - 1; ok && y >= 0; y--) {
        ok = WriteFile(fh, screen + (size_t)y * (size_t)w, (DWORD)w, &put, NULL);
        if (ok && stride > (uint32_t)w) {
            ok = WriteFile(fh, pad, stride - (uint32_t)w, &put, NULL);
        }
    }
    CloseHandle(fh);
}

static void dump_frame(const uint8_t *screen, int w, int h, const uint8_t *rgb)
{
    wchar_t path[MAX_PATH];
    swprintf(path, MAX_PATH, L"%s\\frame-%05u.bmp", g_dumpdir, (unsigned)g_frames);
    write_bmp8(path, screen, w, h, rgb);
}

/* a 24-bit BMP of w x h XRGB pixels (top-down rows); 0, or -1 when it was not written */
static int write_bmp24(const wchar_t *path, const uint32_t *px, int32_t w, int32_t h)
{
    uint8_t head[54];
    uint8_t *row;
    uint32_t stride;
    HANDLE fh;
    DWORD put = 0;
    int ok;
    int32_t y;
    if (px == NULL || w <= 0 || h <= 0) {
        return -1;
    }
    stride = ((uint32_t)w * 3u + 3u) & ~3u;
    row = (uint8_t *)calloc(stride, 1u);
    if (row == NULL) {
        return -1;
    }
    memset(head, 0, sizeof head);
    head[0] = 'B';
    head[1] = 'M';
    put_le(head + 2, 54u + stride * (uint32_t)h, 4);
    put_le(head + 10, 54u, 4);
    put_le(head + 14, 40u, 4);
    put_le(head + 18, (uint32_t)w, 4);
    put_le(head + 22, (uint32_t)h, 4);
    put_le(head + 26, 1u, 2);
    put_le(head + 28, 24u, 2);
    put_le(head + 34, stride * (uint32_t)h, 4);
    put_le(head + 38, 2835u, 4);
    put_le(head + 42, 2835u, 4);
    fh = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) {
        free(row);
        return -1;
    }
    ok = WriteFile(fh, head, (DWORD)sizeof head, &put, NULL);
    for (y = h - 1; ok && y >= 0; y--) {
        const uint32_t *s = px + (size_t)y * (size_t)w;
        int32_t x;
        for (x = 0; x < w; x++) {
            row[3 * x] = (uint8_t)(s[x] & 0xFFu);
            row[3 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[3 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
        }
        ok = WriteFile(fh, row, stride, &put, NULL);
    }
    CloseHandle(fh);
    free(row);
    return 0;
}

/* --dump-presented (draft A 7.3): tick-NNNNN.bmp of a TICK or VIEW show while the visible profile
 * does not show the core frame, NNNNN counting those shows: 8-bit with its table when the visible
 * frame has indices (present_shown_indexed), else 24-bit of the shown logical frame */
static void dump_tick(const uint32_t *logical, int32_t w, int32_t h)
{
    static uint8_t rgb[768];
    const uint8_t *px = NULL;
    int32_t iw = 0;
    int32_t ih = 0;
    wchar_t path[MAX_PATH];
    g_ticks_dumped++;
    swprintf(path, MAX_PATH, L"%s\\tick-%05u.bmp", g_presdir, (unsigned)g_ticks_dumped);
    if (present_shown_indexed(&px, &iw, &ih, rgb) && px != NULL && iw > 0 && ih > 0) {
        write_bmp8(path, px, (int)iw, (int)ih, rgb);
    } else {
        (void)write_bmp24(path, logical, w, h);
    }
}

uint32_t hw_ticks_dumped(void)
{
    return g_ticks_dumped;
}

int hw_set_presented_dir(const wchar_t *dir)
{
    DWORD a;
    if (dir == NULL || dir[0] == L'\0') {
        g_presdir[0] = L'\0';
        return 0;
    }
    a = GetFileAttributesW(dir);
    if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY) == 0u ||
        wcslen(dir) + 24u >= MAX_PATH) {
        return -1;
    }
    wcscpy_s(g_presdir, MAX_PATH, dir);
    g_presented = 0u;
    g_ticks_dumped = 0u;
    return 0;
}

/* --dump-presented (extension 5.11): the presented logical frame of this present, a 24-bit BMP of
 * its own size, presented-NNNNN.bmp numbered as --dump-frames numbers the core frames */
static void dump_presented(void)
{
    const PresentFrame *f = present_shown_frame();
    wchar_t path[MAX_PATH];
    if (f == NULL) {
        return;
    }
    swprintf(path, MAX_PATH, L"%s\\presented-%05u.bmp", g_presdir, (unsigned)g_frames);
    if (write_bmp24(path, f->px, f->w, f->h) == 0) {
        g_presented++;
    }
}

uint32_t hw_presented(void)
{
    return g_presented;
}

void host_present(const uint8_t *screen, int w, int h, const uint8_t *rgb256x3, int x0, int y0,
                  int x1, int y1)
{
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    g_frames++;
    if (g_dumpdir[0] != L'\0') {
        dump_frame(screen, w, h, rgb256x3);
    }
    if (g_presdir[0] != L'\0' && present_visible_shows_core()) {
        dump_presented();                      /* present_core_frame built it just before */
    }
    pump();                                    /* present_core showed the picture already */
}

/* the game screen (host.h, FIDELITY F105): the client's size at the current scale; the view
 * keeps the last client that was not minimized (view_resize) */
int host_game_screen(int32_t *w, int32_t *h)
{
    /* extension UX1: w16 asks this once per run, as the game opens its map window (WdwMapOpen):
     * from now on the player is in the actual game and an exit asks first (hw_exit_decide) */
    g_in_game = 1;
    return present_game_screen(2726, 1600, w, h);
}

/* F110: while the game runs, at the scale of the game's start */
int host_game_screen_follow(int32_t *w, int32_t *h)
{
    return present_game_screen_follow(2726, 1600, w, h);
}

const uint32_t *hw_pixels(void)
{
    return g_bits;
}

/* ---- cursor ------------------------------------------------------------------------------------ */
/* The cursor's factors (extension 5.7 "Cursor"): the whole numbers nearest to the image's
 * horizontal and vertical factors, at least 1 (scale.h present_cursor_factors_of).  A profile's own
 * pointer (g_cpix, the DOS pointer) is made at present_pointer_factors instead (extension UX1: the
 * Windows game cursor's pixel size, not the 320x200 frame's about twice larger factor). */
static void cursor_factors(int *kx, int *ky)
{
    if (g_cpix != NULL) {
        present_pointer_factors(kx, ky);
        return;
    }
    present_cursor_factors_of(present_view_layout(), kx, ky);
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* A Windows 3.x monochrome cursor resource (hotspot x, y; BITMAPINFOHEADER; two colours; the XOR
 * then the AND bitmap, bottom-up, rows padded to 32 bits) scaled by kx x ky by nearest neighbour,
 * its hotspot scaled the same way: a new resource (malloc) and its size and pixel size, or NULL for
 * another kind of cursor. */
static uint8_t *scale_cursor(const uint8_t *res, uint32_t len, int kx, int ky, uint32_t *out_len,
                             int *ow, int *oh)
{
    uint32_t w;
    uint32_t h;
    uint32_t sw;
    uint32_t dw;
    uint32_t dh;
    uint32_t dst;
    uint32_t colors;
    uint32_t hdr;
    uint32_t y;
    uint8_t *o;
    int part;
    if (len < 4u + 40u || rd32le(res + 4) != 40u || (res[16] | (res[17] << 8)) != 1 ||
        (res[18] | (res[19] << 8)) != 1 || rd32le(res + 20) != 0u) {
        return NULL;                           /* not a 1-bit uncompressed DIB */
    }
    w = rd32le(res + 8);
    h = rd32le(res + 12) / 2u;
    colors = rd32le(res + 36) != 0u ? rd32le(res + 36) : 2u;
    if (w == 0u || w > 256u || h == 0u || h > 256u || colors > 2u) {
        return NULL;
    }
    sw = (w + 31u) / 32u * 4u;
    hdr = 4u + 40u + 4u * colors;
    if (len < hdr + 2u * sw * h) {
        return NULL;
    }
    dw = w * (uint32_t)kx;
    dh = h * (uint32_t)ky;
    dst = (dw + 31u) / 32u * 4u;
    *out_len = hdr + 2u * dst * dh;
    o = (uint8_t *)calloc(*out_len, 1u);
    if (o == NULL) {
        return NULL;
    }
    memcpy(o, res, hdr);
    put_le(o + 0, (res[0] | (res[1] << 8)) * (uint32_t)kx, 2);
    put_le(o + 2, (res[2] | (res[3] << 8)) * (uint32_t)ky, 2);
    put_le(o + 8, dw, 4);
    put_le(o + 12, 2u * dh, 4);
    put_le(o + 24, 2u * dst * dh, 4);          /* biSizeImage */
    for (part = 0; part < 2; part++) {         /* the XOR, then the AND bitmap */
        const uint8_t *s = res + hdr + (uint32_t)part * sw * h;
        uint8_t *d = o + hdr + (uint32_t)part * dst * dh;
        for (y = 0u; y < dh; y++) {
            const uint8_t *sr = s + (y / (uint32_t)ky) * sw;
            uint8_t *dr = d + y * dst;
            uint32_t x;
            for (x = 0u; x < dw; x++) {
                uint32_t sx = x / (uint32_t)kx;
                if ((sr[sx >> 3] >> (7u - (sx & 7u))) & 1u) {
                    dr[x >> 3] |= (uint8_t)(0x80u >> (x & 7u));
                }
            }
        }
    }
    *ow = (int)dw;
    *oh = (int)dh;
    return o;
}

/* The kept pointer pixels (0xAARRGGBB, alpha 0 or 255) scaled by kx x ky by nearest neighbour, its
 * hot spot scaled the same way (DESIGN.md 12.2): a 32-bit colour bitmap and a 1-bit mask (set where
 * transparent) made into a cursor; NULL when it cannot be made. */
static HCURSOR pixel_cursor(int kx, int ky)
{
    BITMAPINFO bi;
    ICONINFO ii;
    void *bits = NULL;
    uint8_t *mask;
    HBITMAP color;
    HBITMAP mono;
    HCURSOR c = NULL;
    int32_t dw = g_cpix_w * kx;
    int32_t dh = g_cpix_h * ky;
    int32_t mstride = (dw + 15) / 16 * 2;      /* CreateBitmap rows: 16-bit aligned */
    int32_t x;
    int32_t y;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = dw;
    bi.bmiHeader.biHeight = -dh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    color = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    mask = (uint8_t *)calloc((size_t)mstride * (size_t)dh, 1u);
    if (color == NULL || bits == NULL || mask == NULL) {
        if (color != NULL) {
            (void)DeleteObject(color);
        }
        free(mask);
        return NULL;
    }
    for (y = 0; y < dh; y++) {
        const uint32_t *s = g_cpix + (size_t)(y / ky) * (size_t)g_cpix_w;
        uint32_t *d = (uint32_t *)bits + (size_t)y * (size_t)dw;
        for (x = 0; x < dw; x++) {
            uint32_t v = s[x / kx];
            if ((v >> 24) == 0u) {
                d[x] = 0u;
                mask[(size_t)y * (size_t)mstride + (size_t)(x >> 3)] |= (uint8_t)(0x80u >> (x & 7));
            } else {
                d[x] = 0xFF000000u | (v & 0x00FFFFFFu);
            }
        }
    }
    mono = CreateBitmap(dw, dh, 1, 1, mask);
    free(mask);
    if (mono != NULL) {
        memset(&ii, 0, sizeof ii);
        ii.fIcon = FALSE;
        ii.xHotspot = (DWORD)(g_cpix_hx * kx);
        ii.yHotspot = (DWORD)(g_cpix_hy * ky);
        ii.hbmMask = mono;
        ii.hbmColor = color;
        c = (HCURSOR)CreateIconIndirect(&ii);
        (void)DeleteObject(mono);
    }
    (void)DeleteObject(color);
    return c;
}

/* MODERN-03c: pack cursor art (straight ARGB, w x h at `scale` image pixels per logical pixel, hot spot in image
 * pixels) at the game cursor's factors kx x ky: each host pixel the area average (premultiplied) of the image pixels
 * it covers, a 32-bit cursor with alpha; NULL when it cannot be made.  MODERN-14: also the menu areas' torch. */
static HCURSOR alpha_cursor(const uint32_t *art, int32_t aw, int32_t ah, int32_t ahx, int32_t ahy, double scale,
                            int kx, int ky)
{
    BITMAPINFO bi;
    ICONINFO ii;
    void *bits = NULL;
    uint8_t *mask;
    HBITMAP color;
    HBITMAP mono;
    HCURSOR c = NULL;
    double fx = (double)kx / scale;            /* host pixels per image pixel */
    double fy = (double)ky / scale;
    int32_t dw = (int32_t)((double)aw * fx + 0.5);
    int32_t dh = (int32_t)((double)ah * fy + 0.5);
    int32_t mstride;
    int32_t x;
    int32_t y;
    if (dw < 1 || dh < 1 || dw > 256 || dh > 256) {
        return NULL;
    }
    mstride = (dw + 15) / 16 * 2;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = dw;
    bi.bmiHeader.biHeight = -dh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    color = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    mask = (uint8_t *)calloc((size_t)mstride * (size_t)dh, 1u);   /* all 0: the alpha decides */
    if (color == NULL || bits == NULL || mask == NULL) {
        if (color != NULL) {
            (void)DeleteObject(color);
        }
        free(mask);
        return NULL;
    }
    for (y = 0; y < dh; y++) {
        int32_t y0 = (int32_t)((double)y / fy);
        int32_t y1 = (int32_t)((double)(y + 1) / fy + 0.999999);
        uint32_t *d = (uint32_t *)bits + (size_t)y * (size_t)dw;
        y1 = y1 > ah ? ah : (y1 <= y0 ? y0 + 1 : y1);
        for (x = 0; x < dw; x++) {
            int32_t x0 = (int32_t)((double)x / fx);
            int32_t x1 = (int32_t)((double)(x + 1) / fx + 0.999999);
            double a = 0.0, r = 0.0, g = 0.0, b = 0.0;
            int32_t n = 0;
            int32_t sy;
            x1 = x1 > aw ? aw : (x1 <= x0 ? x0 + 1 : x1);
            for (sy = y0; sy < y1 && sy < ah; sy++) {
                int32_t sx;
                for (sx = x0; sx < x1 && sx < aw; sx++) {
                    uint32_t v = art[(size_t)sy * (size_t)aw + (size_t)sx];
                    double al = (double)(v >> 24) / 255.0;
                    a += al;
                    r += al * (double)((v >> 16) & 0xFFu);
                    g += al * (double)((v >> 8) & 0xFFu);
                    b += al * (double)(v & 0xFFu);
                    n++;
                }
            }
            if (n > 0) {                       /* premultiplied, as a 32-bit cursor wants */
                d[x] = ((uint32_t)(a / n * 255.0 + 0.5) << 24) | ((uint32_t)(r / n + 0.5) << 16) |
                       ((uint32_t)(g / n + 0.5) << 8) | (uint32_t)(b / n + 0.5);
            }
        }
    }
    mono = CreateBitmap(dw, dh, 1, 1, mask);
    free(mask);
    if (mono != NULL) {
        memset(&ii, 0, sizeof ii);
        ii.fIcon = FALSE;
        x = (int32_t)((double)ahx * fx);
        y = (int32_t)((double)ahy * fy);
        ii.xHotspot = (DWORD)(x < 0 ? 0 : (x >= dw ? dw - 1 : x));
        ii.yHotspot = (DWORD)(y < 0 ? 0 : (y >= dh ? dh - 1 : y));
        ii.hbmMask = mono;
        ii.hbmColor = color;
        c = (HCURSOR)CreateIconIndirect(&ii);
        (void)DeleteObject(mono);
    }
    (void)DeleteObject(color);
    return c;
}

/* the host cursor of a game cursor resource at factors kx x ky (NULL when it cannot be made) */
static HCURSOR res_cursor(const uint8_t *res, uint32_t len, int kx, int ky)
{
    HCURSOR c = NULL;
    uint8_t *copy;
    uint32_t n = 0u;
    int cw = 32;
    int ch = 32;
    copy = scale_cursor(res, len, kx, ky, &n, &cw, &ch);
    if (copy == NULL) {                        /* another kind of cursor: the system scales it */
        copy = (uint8_t *)malloc(len);         /* CreateIconFromResourceEx may write the copy */
        n = len;
        cw = 32 * kx;
        ch = 32 * ky;
        if (copy != NULL) {
            memcpy(copy, res, len);
        }
    }
    if (copy != NULL) {
        c = (HCURSOR)CreateIconFromResourceEx(copy, n, FALSE, 0x00030000, cw, ch, LR_DEFAULTCOLOR);
        free(copy);
    }
    return c;
}

/* the host cursor of the kept game cursor resource (or the kept pointer pixels) at the current
 * factors */
static void make_cursor(void)
{
    int kx;
    int ky;
    cursor_factors(&kx, &ky);
    g_cursor_kx = kx;
    g_cursor_ky = ky;
    if (g_cursor_owned && g_cursor != NULL) {
        DestroyCursor(g_cursor);
    }
    g_cursor = NULL;
    g_cursor_owned = 0;
    if (g_cpix != NULL) {
        g_cursor = pixel_cursor(kx, ky);
        g_cursor_owned = g_cursor != NULL;
        return;
    }
    if (g_mcur != NULL) {                      /* MODERN-03c */
        g_cursor = alpha_cursor(g_mcur, g_mcur_w, g_mcur_h, g_mcur_hx, g_mcur_hy, g_mcur_scale, kx, ky);
        g_cursor_owned = g_cursor != NULL;
        return;
    }
    if (g_cursor_res == NULL) {
        return;
    }
    g_cursor = res_cursor(g_cursor_res, g_cursor_len, kx, ky);
    g_cursor_owned = g_cursor != NULL;
}

/* ---- extension CUR1 (begin; the user's direction of 2026-10-22 about 11:40 UTC; docs/ext-CUR1-record.md) ----
 * The Windows graphics' menu bar and open drop-down menus show the game's Windows torch cursor (its cursor 129,
 * present_menu_cursor) wherever the pointer is over them (present_menu_at), also during this window's capture (a
 * drag that started elsewhere, where Windows sends no WM_SETCURSOR) and while a menu is open; elsewhere the game's
 * cursor (g_cursor) as before.  A hidden cursor stays hidden, and a profile's own pointer (the DOS graphics) is never
 * replaced.  The torch is made at the game cursor's factors.  Presentation only: the game's cursor and input are
 * untouched. */
static HCURSOR g_torch;                /* the torch made from g_torch_src at g_torch_kx x g_torch_ky */
static const void *g_torch_src;        /* the RT_CURSOR resource, or MODERN-14 the pack's art for it */
static int g_torch_kx, g_torch_ky;
static int g_menu_shown;               /* the torch is what this back end last showed for a menu area */
static uint32_t g_menu_gen_seen;       /* present_menu_gen at the last check */

static HCURSOR torch_cursor(void)
{
    const uint8_t *res = NULL;
    uint32_t len = 0u;
    PmodCursorArt a;
    int modern;
    int kx;
    int ky;
    if (!present_menu_cursor(&res, &len) || res == NULL) {
        return NULL;
    }
    present_cursor_factors_of(present_view_layout(), &kx, &ky);
    modern = present_menu_cursor_art(&a);      /* MODERN-14: the pack's torch while Modern shows */
    if (g_torch == NULL || (modern ? (const void *)a.argb : (const void *)res) != g_torch_src || kx != g_torch_kx ||
        ky != g_torch_ky) {
        if (g_torch != NULL) {
            DestroyCursor(g_torch);
        }
        g_torch = modern ? alpha_cursor(a.argb, a.w, a.h, a.hot_x, a.hot_y, a.scale, kx, ky)
                         : res_cursor(res, len, kx, ky);
        g_torch_src = modern ? (const void *)a.argb : (const void *)res;
        g_torch_kx = kx;
        g_torch_ky = ky;
    }
    return g_torch;
}

/* the cursor to show at client point (hx, hy): the torch over a menu area (*menu 1), else the game's */
static HCURSOR cursor_at(int32_t hx, int32_t hy, int *menu)
{
    HCURSOR t;
    *menu = 0;
    if (g_cursor_hidden) {
        return NULL;
    }
    if (g_cpix == NULL && present_menu_at(hx, hy) && (t = torch_cursor()) != NULL) {
        *menu = 1;
        return t;
    }
    return g_cursor;
}

/* the pointer's client point when it is over this window or the window has the capture: 1 */
static int pointer_here(int32_t *hx, int32_t *hy)
{
    POINT pt;
    if (g_hwnd == NULL || !GetCursorPos(&pt) ||
        (WindowFromPoint(pt) != g_hwnd && GetCapture() != g_hwnd && !gw_owns(WindowFromPoint(pt)) &&
         !gw_owns(GetCapture())) ||
        !ScreenToClient(g_hwnd, &pt)) {
        return 0;
    }
    *hx = pt.x;
    *hy = pt.y;
    return 1;
}

/* the cursor at the pointer shown now (force), or only when the menu-area choice changed */
static void cursor_show_at(int32_t hx, int32_t hy, int force)
{
    int menu = 0;
    HCURSOR c = cursor_at(hx, hy, &menu);
    if (force || menu != g_menu_shown) {
        (void)SetCursor(c);
        g_menu_shown = menu;
    }
}

static void cursor_show(int force)
{
    int32_t hx = 0;
    int32_t hy = 0;
    if (pointer_here(&hx, &hy)) {
        cursor_show_at(hx, hy, force);
    }
}

/* the menu areas changed (a menu opened or closed, a window moved over the bar): the pointer is checked again */
static void cursor_menu_check(void)
{
    uint32_t gen = present_menu_gen();
    if (gen != g_menu_gen_seen) {
        g_menu_gen_seen = gen;
        cursor_show(0);
    }
}

void *hw_menu_cursor(void)
{
    return torch_cursor();
}

int hw_menu_cursor_shown(void)
{
    return g_menu_shown;
}
/* ---- extension CUR1 (end) ---- */

void host_set_cursor(const uint8_t *res, uint32_t len, uint16_t idc)
{
    POINT pt;
    if (g_cursor_owned && g_cursor != NULL) {
        DestroyCursor(g_cursor);
    }
    g_cursor = NULL;
    g_cursor_owned = 0;
    g_cursor_hidden = 0;
    free(g_cpix);                              /* the game's cursor replaces a profile's pointer */
    g_cpix = NULL;
    free(g_mcur);                              /* MODERN-03c: and the pack's art for it */
    g_mcur = NULL;
    free(g_cursor_res);
    g_cursor_res = NULL;
    g_cursor_len = 0u;
    if (res != NULL && len > 4u) {
        g_cursor_res = (uint8_t *)malloc(len);
        if (g_cursor_res != NULL) {
            memcpy(g_cursor_res, res, len);
            g_cursor_len = len;
            make_cursor();
        }
    } else if (idc != 0u) {
        g_cursor = LoadCursorW(NULL, MAKEINTRESOURCEW(idc));
    } else {
        g_cursor_hidden = 1;
    }
    if (g_hwnd != NULL && GetCursorPos(&pt) && WindowFromPoint(pt) == g_hwnd) {
        HCURSOR t = g_menu_shown && !g_cursor_hidden ? torch_cursor() : NULL;   /* MODERN-14: made again if due */
        if (t != NULL) {
            (void)SetCursor(t);                /* extension CUR1: over a menu area the torch stays */
        } else {
            (void)SetCursor(g_cursor_hidden ? NULL : g_cursor);
            g_menu_shown = 0;
        }
    }
}

/* A profile's own pointer (extension 5.4; draft A 8.5): kept and made at the current factors like
 * the game's cursor; NULL hides the cursor. */
void host_set_cursor_pixels(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y)
{
    POINT pt;
    if (g_cursor_owned && g_cursor != NULL) {
        DestroyCursor(g_cursor);
    }
    g_cursor = NULL;
    g_cursor_owned = 0;
    g_cursor_hidden = 0;
    free(g_cursor_res);
    g_cursor_res = NULL;
    g_cursor_len = 0u;
    free(g_cpix);
    g_cpix = NULL;
    free(g_mcur);                              /* MODERN-03c */
    g_mcur = NULL;
    if (argb != NULL && w >= 1 && h >= 1 && w <= 256 && h <= 256) {
        g_cpix = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        if (g_cpix != NULL) {
            memcpy(g_cpix, argb, (size_t)w * (size_t)h * sizeof(uint32_t));
            g_cpix_w = w;
            g_cpix_h = h;
            g_cpix_hx = hot_x < 0 ? 0 : (hot_x >= w ? w - 1 : hot_x);
            g_cpix_hy = hot_y < 0 ? 0 : (hot_y >= h ? h - 1 : hot_y);
            make_cursor();
        }
    } else {
        g_cursor_hidden = 1;
    }
    if (g_hwnd != NULL && GetCursorPos(&pt) && WindowFromPoint(pt) == g_hwnd) {
        (void)SetCursor(g_cursor_hidden ? NULL : g_cursor);
    }
    g_menu_shown = 0;                          /* extension CUR1: a profile's pointer is never replaced */
}

/* MODERN-03c (pmod.h PmodCursorHook): the pack's art for the game's cursor, kept and made at the game cursor's factors
 * (its alpha kept); the same art again changes nothing */
static void modern_cursor_hook(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y, double scale)
{
    POINT pt;
    if (argb == NULL || w < 1 || h < 1 || w > 1024 || h > 1024 || !(scale > 0.0)) {
        return;
    }
    if (g_mcur != NULL && g_mcur_w == w && g_mcur_h == h && g_mcur_hx == hot_x && g_mcur_hy == hot_y &&
        g_mcur_scale == scale && memcmp(g_mcur, argb, (size_t)w * (size_t)h * sizeof(uint32_t)) == 0) {
        return;
    }
    if (g_cursor_owned && g_cursor != NULL) {
        DestroyCursor(g_cursor);
    }
    g_cursor = NULL;
    g_cursor_owned = 0;
    g_cursor_hidden = 0;
    free(g_cpix);
    g_cpix = NULL;
    free(g_mcur);
    g_mcur = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    if (g_mcur == NULL) {
        return;
    }
    memcpy(g_mcur, argb, (size_t)w * (size_t)h * sizeof(uint32_t));
    g_mcur_w = w;
    g_mcur_h = h;
    g_mcur_hx = hot_x;
    g_mcur_hy = hot_y;
    g_mcur_scale = scale;
    make_cursor();
    if (g_hwnd != NULL && GetCursorPos(&pt) && WindowFromPoint(pt) == g_hwnd) {
        HCURSOR t = g_menu_shown ? torch_cursor() : NULL;   /* MODERN-14: the pack's torch */
        if (t != NULL) {
            (void)SetCursor(t);                /* extension CUR1: over a menu area the torch stays */
        } else {
            (void)SetCursor(g_cursor);
            g_menu_shown = 0;
        }
    }
}

/* ---- MODERN-03c: the font rasteriser for `glyphs` entries with a font_file (pmod.h PmodRaster) -----------------------
 * The font's bytes are added once per process (AddFontMemResourceEx, private to it); the family is the entry's, else
 * the file's first name record (family, name id 1).  A glyph is drawn white on black with GDI's antialiasing (no
 * ClearType: coverage, not colour), a cell-height font (CreateFontW with a positive height), its baseline `ascent`
 * pixels down and its advance centred in the cell; the red channel is the coverage. */
typedef struct HwFont {
    size_t n;
    uint64_t hash;
    HANDLE h;
    wchar_t family[64];
} HwFont;
static HwFont g_hwfont[16];
static int g_nhwfont;

static uint64_t font_hash(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ull ^ (uint64_t)n;
    size_t i;
    size_t step = n > 65536u ? n / 65536u : 1u;   /* a sample of a large file: its size is in the hash too */
    for (i = 0u; i < n; i += step) {
        h = (h ^ p[i]) * 1099511628211ull;
    }
    return h;
}

/* the first family name (id 1) of an sfnt (TrueType/OpenType, the first font of a collection): 1, or 0 */
static int font_family(const uint8_t *p, size_t n, wchar_t *out, size_t cap)
{
    size_t off = 0u;
    uint32_t nt;
    uint32_t i;
    if (n >= 16u && memcmp(p, "ttcf", 4u) == 0) {
        off = ((size_t)p[12] << 24) | ((size_t)p[13] << 16) | ((size_t)p[14] << 8) | p[15];
    }
    if (off + 12u > n) {
        return 0;
    }
    nt = ((uint32_t)p[off + 4] << 8) | p[off + 5];
    for (i = 0u; i < nt && off + 12u + 16u * (i + 1u) <= n; i++) {
        const uint8_t *t = p + off + 12u + 16u * i;
        size_t to = ((size_t)t[8] << 24) | ((size_t)t[9] << 16) | ((size_t)t[10] << 8) | t[11];
        uint32_t cnt;
        size_t so;
        uint32_t k;
        if (memcmp(t, "name", 4u) != 0 || to + 6u > n) {
            continue;
        }
        cnt = ((uint32_t)p[to + 2] << 8) | p[to + 3];
        so = to + (((size_t)p[to + 4] << 8) | p[to + 5]);
        for (k = 0u; k < cnt && to + 6u + 12u * (k + 1u) <= n; k++) {
            const uint8_t *r = p + to + 6u + 12u * k;
            uint32_t plat = ((uint32_t)r[0] << 8) | r[1];
            uint32_t id = ((uint32_t)r[6] << 8) | r[7];
            size_t len = ((size_t)r[8] << 8) | r[9];
            size_t ro = so + (((size_t)r[10] << 8) | r[11]);
            size_t j;
            if (plat != 3u || id != 1u || ro + len > n || len / 2u + 1u > cap) {
                continue;
            }
            for (j = 0u; j < len / 2u; j++) {  /* UTF-16BE */
                out[j] = (wchar_t)(((unsigned)p[ro + 2u * j] << 8) | p[ro + 2u * j + 1u]);
            }
            out[len / 2u] = 0;
            return out[0] != 0;
        }
    }
    return 0;
}

static int gdi_raster(void *ctx, const uint8_t *font, size_t n, const char *family, int32_t weight, uint8_t ch,
                      int32_t w, int32_t h, int32_t ascent, uint8_t *alpha)
{
    uint64_t hash = font_hash(font, n);
    HwFont *f = NULL;
    BITMAPINFO bi;
    void *bits = NULL;
    HBITMAP bmp;
    HGDIOBJ old_bmp;
    HGDIOBJ old_font;
    HFONT hf;
    HDC dc;
    wchar_t wc;
    char c = (char)ch;
    wchar_t fam[64];
    INT adv = 0;
    int i;
    (void)ctx;
    if (w < 1 || h < 1 || w > 4096 || h > 4096) {
        return -1;
    }
    for (i = 0; i < g_nhwfont; i++) {
        if (g_hwfont[i].n == n && g_hwfont[i].hash == hash) {
            f = &g_hwfont[i];
            break;
        }
    }
    if (f == NULL) {
        DWORD count = 0;
        if (g_nhwfont >= (int)(sizeof g_hwfont / sizeof g_hwfont[0]) || n > 0x7FFFFFFFu) {
            return -1;
        }
        f = &g_hwfont[g_nhwfont];
        memset(f, 0, sizeof *f);
        f->h = AddFontMemResourceEx((PVOID)font, (DWORD)n, NULL, &count);
        if (f->h == NULL || count == 0u || !font_family(font, n, f->family, sizeof f->family / sizeof f->family[0])) {
            if (f->h != NULL) {
                (void)RemoveFontMemResourceEx(f->h);
            }
            return -1;
        }
        f->n = n;
        f->hash = hash;
        g_nhwfont++;
    }
    if (family == NULL || family[0] == '\0' ||
        MultiByteToWideChar(CP_UTF8, 0, family, -1, fam, (int)(sizeof fam / sizeof fam[0])) <= 0) {
        memcpy(fam, f->family, sizeof fam);
    }
    if (MultiByteToWideChar(1252, 0, &c, 1, &wc, 1) != 1) {
        return -1;
    }
    dc = CreateCompatibleDC(NULL);
    if (dc == NULL) {
        return -1;
    }
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    hf = CreateFontW(h, 0, 0, 0, weight > 0 ? weight : FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, fam);
    if (bmp == NULL || bits == NULL || hf == NULL) {
        if (bmp != NULL) {
            (void)DeleteObject(bmp);
        }
        if (hf != NULL) {
            (void)DeleteObject(hf);
        }
        (void)DeleteDC(dc);
        return -1;
    }
    memset(bits, 0, (size_t)w * (size_t)h * 4u);
    old_bmp = SelectObject(dc, bmp);
    old_font = SelectObject(dc, hf);
    (void)SetBkMode(dc, TRANSPARENT);
    (void)SetTextColor(dc, RGB(255, 255, 255));
    (void)SetTextAlign(dc, TA_BASELINE | TA_LEFT | TA_NOUPDATECP);
    if (!GetCharWidth32W(dc, wc, wc, &adv)) {
        adv = 0;
    }
    (void)TextOutW(dc, (w - adv) / 2, ascent, &wc, 1);
    (void)GdiFlush();
    for (i = 0; i < w * h; i++) {
        alpha[i] = (uint8_t)((((const uint32_t *)bits)[i] >> 16) & 0xFFu);
    }
    (void)SelectObject(dc, old_font);
    (void)SelectObject(dc, old_bmp);
    (void)DeleteObject(hf);
    (void)DeleteObject(bmp);
    (void)DeleteDC(dc);
    return 0;
}

/* ---- extension PAU1 (begin): a sound that can pause ------------------------------------------------------------
 * PlaySoundW cannot pause, so an asynchronous sound (the game's sndPlaySound with SND_ASYNC, and the AMS
 * replacements) plays through waveOut on the wave mapper in the file's own format (the mapper converts PCM rates and
 * the ACM formats), one sound at a time as PlaySoundW (a new sound or a stop ends the one playing).  The host pause
 * pauses it (waveOutPause) and resumes it where it was (waveOutRestart).  A synchronous sound (the game waits, no
 * window menu can open) and a sound waveOut refuses (no device, a format it cannot open, not a RIFF WAVE file) keep
 * PlaySoundW. */
#define HW_WAV_MAX (64u << 20)                 /* a larger file keeps PlaySoundW */
static HWAVEOUT g_wo;                  /* the sound playing through waveOut (NULL: none) */
static WAVEHDR g_wh;
static uint8_t *g_wo_own;              /* its bytes when they are a file's (read here), else NULL */
static int g_wo_paused;                /* waveOutPause applied */
static uint32_t g_wo_pauses;           /* pauses applied to a playing sound (tests) */

int hw_wav_parse(const uint8_t *b, uint32_t n, uint32_t *fmt_off, uint32_t *fmt_len, uint32_t *data_off,
                 uint32_t *data_len)
{
    uint32_t at = 12u;
    int got_fmt = 0;
    if (b == NULL || n < 12u || memcmp(b, "RIFF", 4) != 0 || memcmp(b + 8, "WAVE", 4) != 0) {
        return -1;
    }
    while (at + 8u <= n) {
        uint32_t len = (uint32_t)b[at + 4] | ((uint32_t)b[at + 5] << 8) | ((uint32_t)b[at + 6] << 16) |
                       ((uint32_t)b[at + 7] << 24);
        uint32_t body = at + 8u;
        if (memcmp(b + at, "fmt ", 4) == 0) {
            if (len < 16u || len > n - body) {
                return -1;
            }
            *fmt_off = body;
            *fmt_len = len;
            got_fmt = 1;
        } else if (memcmp(b + at, "data", 4) == 0) {
            if (!got_fmt) {
                return -1;
            }
            *data_off = body;
            *data_len = len < n - body ? len : n - body;   /* a short last chunk: what is there */
            return *data_len > 0u ? 0 : -1;
        }
        if (len > n - body) {
            return -1;
        }
        at = body + len + (len & 1u);          /* chunks are word aligned */
    }
    return -1;
}

/* 1 when b (n bytes) is a RIFF WAVE file whose RIFF and data chunk sizes stay inside its n bytes: PlaySoundW's
 * SND_MEMORY reads by those sizes, never by n (a replacement file is the player's, not the game's) */
static int wav_memory_bounded(const uint8_t *b, uint32_t n)
{
    uint32_t fo = 0u;
    uint32_t fl = 0u;
    uint32_t dof = 0u;
    uint32_t dl = 0u;
    uint32_t riff;
    uint32_t data;
    uint64_t end;
    if (hw_wav_parse(b, n, &fo, &fl, &dof, &dl) != 0 || dof < 4u) {
        return 0;
    }
    riff = (uint32_t)b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 24);
    data = (uint32_t)b[dof - 4u] | ((uint32_t)b[dof - 3u] << 8) | ((uint32_t)b[dof - 2u] << 16) |
           ((uint32_t)b[dof - 1u] << 24);
    end = (uint64_t)dof + data + (data & 1u);
    return riff >= 4u && riff <= n - 8u && end <= n && end <= (uint64_t)riff + 8u;
}

static void wo_stop(void)
{
    if (g_wo != NULL) {
        (void)waveOutReset(g_wo);
        (void)waveOutUnprepareHeader(g_wo, &g_wh, sizeof g_wh);
        (void)waveOutClose(g_wo);
        g_wo = NULL;
    }
    free(g_wo_own);
    g_wo_own = NULL;
    g_wo_paused = 0;
}

/* plays b (n bytes, a RIFF WAVE file; own: malloc'd, freed with the sound) through waveOut: 0, or -1 (nothing
 * playing; own stays the caller's, for PlaySoundW or to free: OPT-AUDIO-CORE-03) */
static int wo_play(const uint8_t *b, uint32_t n, uint8_t *own)
{
    uint32_t fo = 0u;
    uint32_t fl = 0u;
    uint32_t dof = 0u;
    uint32_t dl = 0u;
    WAVEFORMATEX *wf;
    MMRESULT r;
    wo_stop();
    if (hw_wav_parse(b, n, &fo, &fl, &dof, &dl) != 0) {
        return -1;
    }
    wf = (WAVEFORMATEX *)calloc(1, (fl > sizeof(WAVEFORMATEX) ? fl : sizeof(WAVEFORMATEX)) + 2u);
    if (wf == NULL) {
        return -1;
    }
    memcpy(wf, b + fo, fl);
    if (fl < sizeof(WAVEFORMATEX)) {
        wf->cbSize = 0;                        /* PCMWAVEFORMAT: no extra bytes */
    } else if ((uint32_t)wf->cbSize > fl - (uint32_t)sizeof(WAVEFORMATEX)) {
        wf->cbSize = (WORD)(fl - (uint32_t)sizeof(WAVEFORMATEX));
    }
    r = waveOutOpen(&g_wo, WAVE_MAPPER, wf, 0, 0, CALLBACK_NULL);
    free(wf);
    if (r != MMSYSERR_NOERROR) {
        g_wo = NULL;
        return -1;
    }
    memset(&g_wh, 0, sizeof g_wh);
    g_wh.lpData = (LPSTR)(uintptr_t)(b + dof);
    g_wh.dwBufferLength = dl;
    if (waveOutPrepareHeader(g_wo, &g_wh, sizeof g_wh) != MMSYSERR_NOERROR) {
        (void)waveOutClose(g_wo);
        g_wo = NULL;
        return -1;
    }
    g_wo_own = own;
    if (g_pause_depth > 0) {                   /* started within a pause: it waits for the resume */
        (void)waveOutPause(g_wo);
        g_wo_paused = 1;
    }
    if (waveOutWrite(g_wo, &g_wh, sizeof g_wh) != MMSYSERR_NOERROR) {
        g_wo_own = NULL;                       /* the caller's again */
        wo_stop();
        return -1;
    }
    return 0;
}

/* the host pause on the sound playing now (an ended one is left alone) and on the stream (OPT-AUDIO-IBM-04) */
static void sound_pause(int on)
{
    stream_pause(on);
    if (g_wo == NULL) {
        return;
    }
    if (on && !g_wo_paused && (g_wh.dwFlags & WHDR_DONE) == 0u) {
        if (waveOutPause(g_wo) == MMSYSERR_NOERROR) {
            g_wo_paused = 1;
            g_wo_pauses++;
        }
    } else if (!on && g_wo_paused) {
        (void)waveOutRestart(g_wo);
        g_wo_paused = 0;
    }
}

/* a file of the data directory, read whole for waveOut: its bytes (malloc'd) or NULL */
static uint8_t *read_wav(const wchar_t *p, uint32_t *n)
{
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER sz;
    uint8_t *b = NULL;
    DWORD got = 0;
    if (f == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    if (GetFileSizeEx(f, &sz) && sz.QuadPart >= 12 && sz.QuadPart <= (LONGLONG)HW_WAV_MAX) {
        b = (uint8_t *)malloc((size_t)sz.QuadPart);
        if (b != NULL && (!ReadFile(f, b, (DWORD)sz.QuadPart, &got, NULL) || got != (DWORD)sz.QuadPart)) {
            free(b);
            b = NULL;
        }
    }
    CloseHandle(f);
    *n = (uint32_t)got;
    return b;
}

/* tests: plays a WAV's bytes (borrowed) through waveOut whatever the quiet mode: 1 playing, 0 no device or refused;
 * hw_sound_stop stops it; hw_sound_paused: 1 while the host pause holds it; hw_sound_pauses: pauses applied */
int hw_sound_test(const uint8_t *wav, uint32_t n)
{
    (void)PlaySoundW(NULL, NULL, 0);
    return wo_play(wav, n, NULL) == 0;
}

void hw_sound_stop(void)
{
    wo_stop();
}

int hw_sound_paused(void)
{
    return g_wo != NULL && g_wo_paused;
}

uint32_t hw_sound_pauses(void)
{
    return g_wo_pauses;
}
/* ---- extension PAU1 (end) ----------------------------------------------------------------------------------- */

/* ---- sound, fonts ------------------------------------------------------------------------------ */
/* a ZIP source's sound while PlaySoundW plays it from memory (SND_MEMORY reads the bytes as it plays) */
static uint8_t *g_snd_mem;

/* after PlaySoundW(NULL, ...) has stopped it */
static void snd_mem_free(void)
{
    free(g_snd_mem);
    g_snd_mem = NULL;
}

void host_play_sound(const char *relpath, int async)
{
    wchar_t p[MAX_PATH + 160];
    const wchar_t *rd = read_dir();
    int e = -1;                                /* the ZIP source's entry, or -1: the file p */
    if (relpath == NULL) {
        wo_stop();                             /* PAU1 */
        (void)PlaySoundW(NULL, NULL, 0);
        snd_mem_free();
        return;
    }
    if (g_state_quiet) {
        return;                                /* FORUM-63 (state63): a restore runs the intro and the title unheard */
    }
    if (!hw_valid_relpath(relpath)) {
        return;
    }
    if (g_audio_render[g_audio] != NULL) {
        return;                                /* OPT-AUDIO-IBM-04: a streaming source plays the game's events itself */
    }
    if (path_of(relpath, p, sizeof p / sizeof p[0]) != 0 || !is_file_w(p)) {
        /* not in the folder written: the source folder's file, else the ZIP's, else the missing name as before */
        if (!(rd != NULL && path_in(rd, relpath, p, sizeof p / sizeof p[0]) == 0 && is_file_w(p)) &&
            (e = zip_entry_of(relpath)) < 0 && path_of(relpath, p, sizeof p / sizeof p[0]) != 0) {
            return;
        }
    }
    {
        /* OPT-AUDIO-CORE-03: one of the 24 events (its last path component, ignoring ASCII case; paudio.h) gives the
         * source in effect its sound (extension AMS: Custom, the replacement while it is chosen).  Without one, and
         * for a sound neither waveOut nor PlaySoundW takes, the game's own file plays: the one fallback. */
        const uint8_t *b = NULL;
        uint32_t n = 0u;
        uint8_t *own = NULL;
        int ev = paudio_event_of(relpath);
        if (ev >= 0 && audio_clip(ev, &b, &n, &own) == 0) {
            if (g_quiet) {
                free(own);
                g_sounds++;
                return;
            }
            (void)PlaySoundW(NULL, NULL, 0);   /* PAU1: one sound at a time, as PlaySoundW */
            snd_mem_free();
            if (async && wo_play(b, n, own) == 0) {
                return;                        /* PAU1: a sound that pauses (wo_play owns own) */
            }
            wo_stop();
            if (wav_memory_bounded(b, n) &&
                PlaySoundW((LPCWSTR)(const void *)b, NULL, SND_MEMORY | SND_NODEFAULT | (async ? SND_ASYNC : SND_SYNC))) {
                if (async) {
                    g_snd_mem = own;           /* SND_MEMORY reads the bytes as it plays */
                } else {
                    free(own);
                }
                return;
            }
            free(own);
            /* neither takes it: the game's own file, below */
        }
    }
    if (g_quiet) {                             /* tests: no sound ever */
        g_sounds++;
        return;
    }
    (void)PlaySoundW(NULL, NULL, 0);           /* PAU1: one sound at a time, as PlaySoundW */
    snd_mem_free();
    if (e >= 0) {
        /* the ZIP source's file: its bytes, as the folder's file below */
        uint32_t n = g_data_zip.entries[e].usize;
        uint8_t *b = n <= HW_WAV_MAX ? zip_bytes(e) : NULL;
        if (async && n >= 12u && b != NULL && wo_play(b, n, b) == 0) {
            return;                            /* PAU1: a sound that pauses (wo_play owns b) */
        }
        wo_stop();
        g_snd_mem = b;                         /* refused by waveOut: the same bytes for PlaySoundW */
        if (g_snd_mem != NULL && wav_memory_bounded(g_snd_mem, n)) {
            (void)PlaySoundW((LPCWSTR)(const void *)g_snd_mem, NULL,
                             SND_MEMORY | SND_NODEFAULT | (async ? SND_ASYNC : SND_SYNC));
        }
        return;
    }
    if (async) {
        uint32_t n = 0u;
        uint8_t *b = read_wav(p, &n);
        if (b != NULL && wo_play(b, n, b) == 0) {
            return;                            /* PAU1: a sound that pauses (wo_play owns b) */
        }
        free(b);                               /* refused: PlaySoundW reads the file */
    }
    wo_stop();
    (void)PlaySoundW(p, NULL, SND_FILENAME | SND_NODEFAULT | (async ? SND_ASYNC : SND_SYNC));
}

/* ---- OPT-AUDIO-IBM-04 (begin): a source that plays as a stream ----------------------------------------------
 * A streaming source (hw_set_audio_stream; DOS IBM: its driver on the DOS clock) makes 16-bit mono PCM as it plays.
 * While it is in effect a thread of its own keeps HW_ST_BUFS blocks of HW_ST_MS ms queued on the wave mapper and
 * renders each block again when the device gives it back (CALLBACK_EVENT); the game's sound ids reach the player
 * through hw_audio_sound_id.  One lock serialises the player's render and event calls.  The host pause pauses the
 * device (waveOutPause): no block comes back, so the player's clock stops with it and resumes where it was, with no
 * catch-up.  A change of source stops the stream: the thread ends, waveOutReset gives every block back, the blocks
 * are freed, and the player is given 0 (the stop), so a later start does not resume an old tune.  Quiet mode (tests)
 * opens no device.  While a streaming source is in effect host_play_sound plays nothing: a sound is never played
 * twice and never falls back to a WAV file. */
#define HW_ST_BUFS 5
#define HW_ST_MS 10u
static CRITICAL_SECTION g_st_lock;
static int g_st_lock_ready;
static int g_st_source = -1;           /* the source streaming now, -1: none */
static HWAVEOUT g_st_wo;
static HANDLE g_st_ev;                 /* signalled by the device as it gives a block back */
static HANDLE g_st_thread;
static volatile LONG g_st_quit;
static WAVEHDR g_st_wh[HW_ST_BUFS];
static int16_t *g_st_pcm;              /* the blocks' samples, HW_ST_BUFS * g_st_frames */
static size_t g_st_frames;
static int g_st_paused;                /* waveOutPause applied */
static int g_st_device;                /* tests: a device even in quiet mode (hw_set_audio_stream_device) */

/* the lock, made by the first caller (the window thread, before any stream thread exists) */
static void st_lock(void)
{
    if (!g_st_lock_ready) {
        InitializeCriticalSection(&g_st_lock);
        g_st_lock_ready = 1;
    }
    EnterCriticalSection(&g_st_lock);
}

static void st_unlock(void)
{
    LeaveCriticalSection(&g_st_lock);
}

/* renders block i and queues it (the lock held) */
static void st_fill(int i)
{
    int16_t *pcm = g_st_pcm + (size_t)i * g_st_frames;
    size_t n = g_audio_render[g_st_source](g_audio_ctx[g_st_source], pcm, g_st_frames);
    if (n < g_st_frames) {
        memset(pcm + n, 0, (g_st_frames - n) * sizeof *pcm);
    }
    if (g_state_quiet) {
        memset(pcm, 0, g_st_frames * sizeof *pcm);   /* FORUM-63 (state63): rendered (the source's time), unheard */
    }
    (void)waveOutWrite(g_st_wo, &g_st_wh[i], sizeof g_st_wh[i]);
}

static DWORD WINAPI st_main(LPVOID unused)
{
    (void)unused;
    (void)SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    while (InterlockedCompareExchange(&g_st_quit, 0, 0) == 0) {
        int i;
        (void)WaitForSingleObject(g_st_ev, 100);
        st_lock();
        for (i = 0; i < HW_ST_BUFS; i++) {
            if ((g_st_wh[i].dwFlags & WHDR_DONE) != 0u && InterlockedCompareExchange(&g_st_quit, 0, 0) == 0) {
                st_fill(i);
            }
        }
        st_unlock();
    }
    return 0;
}

static void stream_stop(void)
{
    int i;
    if (g_st_thread != NULL) {
        (void)InterlockedExchange(&g_st_quit, 1);
        (void)SetEvent(g_st_ev);
        (void)WaitForSingleObject(g_st_thread, INFINITE);
        CloseHandle(g_st_thread);
        g_st_thread = NULL;
    }
    if (g_st_wo != NULL) {
        (void)waveOutReset(g_st_wo);           /* every block given back */
        for (i = 0; i < HW_ST_BUFS; i++) {
            if ((g_st_wh[i].dwFlags & WHDR_PREPARED) != 0u) {
                (void)waveOutUnprepareHeader(g_st_wo, &g_st_wh[i], sizeof g_st_wh[i]);
            }
        }
        (void)waveOutClose(g_st_wo);
        g_st_wo = NULL;
    }
    if (g_st_ev != NULL) {
        CloseHandle(g_st_ev);
        g_st_ev = NULL;
    }
    free(g_st_pcm);
    g_st_pcm = NULL;
    memset(g_st_wh, 0, sizeof g_st_wh);
    if (g_st_source >= 0 && g_audio_event[g_st_source] != NULL) {
        st_lock();
        g_audio_event[g_st_source](g_audio_ctx[g_st_source], 0);
        st_unlock();
    }
    g_st_source = -1;
    g_st_paused = 0;
}

/* opens the device for source's player and starts its thread; on any refusal nothing streams */
static void stream_start(int source)
{
    WAVEFORMATEX wf;
    uint32_t rate = g_audio_rate[source];
    int i;
    g_st_frames = (size_t)rate * HW_ST_MS / 1000u;
    memset(&wf, 0, sizeof wf);
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 1;
    wf.nSamplesPerSec = rate;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2;
    wf.nAvgBytesPerSec = rate * 2u;
    g_st_ev = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_st_pcm = (int16_t *)calloc(HW_ST_BUFS * g_st_frames, sizeof *g_st_pcm);
    if (g_st_ev == NULL || g_st_pcm == NULL ||
        waveOutOpen(&g_st_wo, WAVE_MAPPER, &wf, (DWORD_PTR)g_st_ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        g_st_wo = NULL;
        stream_stop();
        return;
    }
    g_st_source = source;
    for (i = 0; i < HW_ST_BUFS; i++) {
        g_st_wh[i].lpData = (LPSTR)(void *)(g_st_pcm + (size_t)i * g_st_frames);
        g_st_wh[i].dwBufferLength = (DWORD)(g_st_frames * sizeof *g_st_pcm);
        if (waveOutPrepareHeader(g_st_wo, &g_st_wh[i], sizeof g_st_wh[i]) != MMSYSERR_NOERROR) {
            stream_stop();
            return;
        }
    }
    if (g_pause_depth > 0 && waveOutPause(g_st_wo) == MMSYSERR_NOERROR) {
        g_st_paused = 1;                       /* started within a pause: it waits for the resume */
    }
    st_lock();
    for (i = 0; i < HW_ST_BUFS; i++) {
        st_fill(i);
    }
    st_unlock();
    (void)InterlockedExchange(&g_st_quit, 0);
    g_st_thread = CreateThread(NULL, 0, st_main, NULL, 0, NULL);
    if (g_st_thread == NULL) {
        stream_stop();
    }
}

/* the stream of the source in effect: started when it has a streaming player (not in quiet mode), stopped when not */
static void stream_apply(void)
{
    int want = g_audio_render[g_audio] != NULL && (!g_quiet || g_st_device) ? g_audio : -1;
    if (want == g_st_source) {
        return;
    }
    stream_stop();
    if (want >= 0) {
        wo_stop();                             /* a WAV playing ends: a sound is never played twice */
        (void)PlaySoundW(NULL, NULL, 0);
        snd_mem_free();
        stream_start(want);
    }
}

static void stream_pause(int on)
{
    if (g_st_wo == NULL) {
        return;
    }
    if (on && !g_st_paused) {
        if (waveOutPause(g_st_wo) == MMSYSERR_NOERROR) {
            g_st_paused = 1;
        }
    } else if (!on && g_st_paused) {
        (void)waveOutRestart(g_st_wo);
        g_st_paused = 0;
    }
}

void hw_set_audio_stream(int source, HwAudioRender render, HwAudioEvent event, void *ctx, uint32_t rate, int media)
{
    int ok = render != NULL && event != NULL && rate >= 8000u && rate <= 192000u;
    if (source <= PAUDIO_WINDOWS || source >= PAUDIO_SOURCES || source == PAUDIO_CUSTOM) {
        return;
    }
    if (g_st_source == source) {
        stream_stop();
    }
    g_audio_clip[source] = NULL;               /* one player a source */
    g_audio_render[source] = ok ? render : NULL;
    g_audio_event[source] = ok ? event : NULL;
    g_audio_rate[source] = ok ? rate : 0u;
    g_audio_ctx[source] = ok ? ctx : NULL;
    g_audio_media[source] = ok && media != 0;
}

void hw_audio_sound_id(int id)
{
    if (g_audio_event[g_audio] == NULL) {
        return;
    }
    g_audio_events[g_audio]++;
    st_lock();
    g_audio_event[g_audio](g_audio_ctx[g_audio], id);
    st_unlock();
}

int hw_audio_streaming(void)
{
    return g_st_source;
}

int hw_audio_stream_paused(void)
{
    return g_st_wo != NULL && g_st_paused;
}

void hw_set_audio_stream_device(int on)
{
    g_st_device = on != 0;
    stream_apply();
}
/* ---- OPT-AUDIO-IBM-04 (end) --------------------------------------------------------------------------------- */

/* ---- extension AMS (host_win32.h) ---- */
const char *hw_alt_sound_name(int i)
{
    return paudio_event_name(i);
}

/* a bare name (no folder): paudio.h's event */
int hw_alt_sound_index(const char *name)
{
    return name != NULL && strpbrk(name, "\\/:") == NULL ? paudio_event_of(name) : -1;
}

void hw_set_alt_sound(int i, const uint8_t *wav, uint32_t size)
{
    if (i >= 0 && i < HW_ALT_N) {
        g_alt_wav[i] = size > 0u ? wav : NULL;
        g_alt_size[i] = wav != NULL ? size : 0u;
    }
}

void hw_set_alt_sound_reason(int i, int reason)
{
    if (i >= 0 && i < HW_ALT_N) {
        g_alt_reason[i] = reason >= HW_ALT_MISSING && reason <= HW_ALT_TWICE ? reason : HW_ALT_MISSING;
    }
}

/* the reason civ64 gave; a replacement given without one counts as loaded */
int hw_alt_sound_reason(int i)
{
    if (i < 0 || i >= HW_ALT_N) {
        return HW_ALT_MISSING;
    }
    return g_alt_wav[i] != NULL ? HW_ALT_LOADED : g_alt_reason[i] == HW_ALT_LOADED ? HW_ALT_MISSING : g_alt_reason[i];
}

int hw_alt_sounds_available(void)
{
    int i;
    for (i = 0; i < HW_ALT_N; i++) {
        if (g_alt_wav[i] != NULL) {
            return 1;
        }
    }
    return 0;
}

int hw_set_alt_sounds(int on)
{
    return hw_set_audio_source(on ? PAUDIO_CUSTOM : PAUDIO_WINDOWS) == PAUDIO_CUSTOM;
}

int hw_alt_sounds(void)
{
    return g_audio == PAUDIO_CUSTOM;
}

/* ---- OPT-AUDIO-CORE-01..04 (host_win32.h, present/paudio.h) ---- */
int hw_audio_ready(int source)
{
    if (source == PAUDIO_WINDOWS) {
        return PAUDIO_READY;                   /* the game's own files */
    }
    if (source == PAUDIO_CUSTOM) {
        return PAUDIO_BUILT | (hw_alt_sounds_available() ? PAUDIO_MEDIA : 0);
    }
    if (source <= PAUDIO_WINDOWS || source >= PAUDIO_SOURCES ||
        (g_audio_clip[source] == NULL && g_audio_render[source] == NULL)) {
        return 0;
    }
    return PAUDIO_BUILT | (g_audio_media[source] ? PAUDIO_MEDIA : 0);
}

int hw_set_audio_source(int source)
{
    int ready[PAUDIO_SOURCES];
    int i;
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        ready[i] = hw_audio_ready(i);
    }
    g_audio_intent = source >= 0 && source < PAUDIO_SOURCES ? source : PAUDIO_WINDOWS;
    g_audio = paudio_effective(g_audio_intent, ready);
    stream_apply();                            /* OPT-AUDIO-IBM-04 */
    hw_update_menu();
    return g_audio;
}

int hw_audio_source(void)
{
    return g_audio;
}

int hw_audio_intent(void)
{
    return g_audio_intent;
}

void hw_set_audio_player(int source, HwAudioClip clip, void *ctx, int media)
{
    if (source > PAUDIO_WINDOWS && source < PAUDIO_SOURCES && source != PAUDIO_CUSTOM) {
        if (g_st_source == source) {
            stream_stop();                     /* OPT-AUDIO-IBM-04: one player a source */
        }
        g_audio_render[source] = NULL;
        g_audio_event[source] = NULL;
        g_audio_clip[source] = clip;
        g_audio_ctx[source] = clip != NULL ? ctx : NULL;
        g_audio_media[source] = clip != NULL && media != 0;
    }
}

uint32_t hw_audio_events(int source)
{
    return source >= 0 && source < PAUDIO_SOURCES ? g_audio_events[source] : 0u;
}

void hw_set_audio_hook(void (*fn)(int source))
{
    g_audio_hook = fn;
}

/* event e's sound from the source in effect: 0 with its bytes (own: made for this play), or -1 (none: the game's
 * own file).  Windows has none here: its sound is the game's file. */
static int audio_clip(int e, const uint8_t **b, uint32_t *n, uint8_t **own)
{
    *own = NULL;
    if (g_audio == PAUDIO_CUSTOM) {
        if (g_alt_wav[e] == NULL) {
            return -1;                         /* a name the pack lacks */
        }
        *b = g_alt_wav[e];
        *n = g_alt_size[e];
        g_alt_played++;
        g_audio_events[PAUDIO_CUSTOM]++;
        return 0;
    }
    if (g_audio > PAUDIO_WINDOWS && g_audio < PAUDIO_SOURCES && g_audio_clip[g_audio] != NULL) {
        if (g_audio_clip[g_audio](g_audio_ctx[g_audio], e, b, n, own) == 0 && *b != NULL && *n >= 12u) {
            g_audio_events[g_audio]++;
            return 0;
        }
        free(*own);                            /* a refusal's or an empty sound's bytes, if any */
        *own = NULL;
    }
    return -1;
}

/* OPT-AUDIO-CORE-02: the player's choice of a source (Options' audio rows, the command 0x1140): taken when the source
 * is ready (a row that is not is disabled), then the audio hook, the AMS hook and the settings hook */
static void audio_choose(int source)
{
    if ((hw_audio_ready(source) & PAUDIO_READY) != PAUDIO_READY) {
        return;
    }
    (void)hw_set_audio_source(source);
    if (g_audio_hook != NULL) {
        g_audio_hook(g_audio);
    }
    if (g_alt_hook != NULL) {
        g_alt_hook(g_audio == PAUDIO_CUSTOM);
    }
    if (g_settings_hook != NULL) {
        g_settings_hook();
    }
}

uint32_t hw_alt_sounds_played(void)
{
    return g_alt_played;
}

void hw_set_alt_sounds_hook(void (*fn)(int on))
{
    g_alt_hook = fn;
}

void host_beep(void)
{
    if (g_quiet) {
        g_sounds++;
        return;
    }
    (void)MessageBeep(MB_OK);
}

uint32_t hw_sounds(void)
{
    return g_sounds;
}

const uint8_t *host_system_font(uint32_t *size)
{
    static uint8_t *data;
    static uint32_t len;
    static int tried;
    if (!tried) {
        wchar_t p[MAX_PATH + 32];
        UINT n;
        tried = 1;
        n = GetWindowsDirectoryW(p, MAX_PATH);
        if (n > 0u && n < MAX_PATH) {
            HANDLE h;
            wcscat_s(p, sizeof p / sizeof p[0], L"\\Fonts\\vgasys.fon");
            h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                LARGE_INTEGER s;
                DWORD got = 0;
                if (GetFileSizeEx(h, &s) && s.QuadPart > 0 && s.QuadPart < (1 << 24)) {
                    data = (uint8_t *)malloc((size_t)s.QuadPart);
                    if (data != NULL && ReadFile(h, data, (DWORD)s.QuadPart, &got, NULL) &&
                        got == (DWORD)s.QuadPart) {
                        len = got;
                    } else {
                        free(data);
                        data = NULL;
                    }
                }
                CloseHandle(h);
            }
        }
    }
    *size = len;
    return data;
}

/* ---- the file choice of the common dialogs: an in-memory dialog --------------------------------- */
typedef struct Choice {
    int save;
    const char *title;
    const char *defext;
    char name[13];
} Choice;

#define IDC_FILES 100
#define IDC_NAME 101

static void fill_list(HWND dlg, const Choice *c)
{
    char names[256][13];
    char pat[16];
    int n;
    int i;
    snprintf(pat, sizeof pat, "*.%s", (c->defext != NULL && c->defext[0] != '\0' &&
                                        strlen(c->defext) <= 3u) ? c->defext : "*");
    n = host_dir_list("", pat, names, 256);
    for (i = 0; i < n; i++) {
        wchar_t *w = widen(names[i], 1252);
        if (w != NULL) {
            (void)SendDlgItemMessageW(dlg, IDC_FILES, LB_ADDSTRING, 0, (LPARAM)w);
            free(w);
        }
    }
}

static INT_PTR CALLBACK choice_proc(HWND dlg, UINT msg, WPARAM w, LPARAM l)
{
    Choice *c = (Choice *)GetWindowLongPtrW(dlg, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG: {
        wchar_t *t;
        c = (Choice *)l;
        SetWindowLongPtrW(dlg, DWLP_USER, (LONG_PTR)c);
        t = widen(c->title != NULL && c->title[0] != '\0' ? c->title
                  : c->save                               ? "Save As"
                                                          : "Open",
                  1252);
        if (t != NULL) {
            (void)SetWindowTextW(dlg, t);
            free(t);
        }
        (void)SendDlgItemMessageW(dlg, IDC_NAME, EM_LIMITTEXT, 12, 0);
        fill_list(dlg, c);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(w) == IDC_FILES && (HIWORD(w) == LBN_SELCHANGE || HIWORD(w) == LBN_DBLCLK)) {
            wchar_t buf[32];
            LRESULT i = SendDlgItemMessageW(dlg, IDC_FILES, LB_GETCURSEL, 0, 0);
            if (i != LB_ERR &&
                SendDlgItemMessageW(dlg, IDC_FILES, LB_GETTEXTLEN, (WPARAM)i, 0) < 32) {
                (void)SendDlgItemMessageW(dlg, IDC_FILES, LB_GETTEXT, (WPARAM)i, (LPARAM)buf);
                (void)SetDlgItemTextW(dlg, IDC_NAME, buf);
            }
            if (HIWORD(w) == LBN_DBLCLK) {
                (void)PostMessageW(dlg, WM_COMMAND, IDOK, 0);
            }
            return TRUE;
        }
        if (LOWORD(w) == IDOK) {
            wchar_t buf[16];
            int n = GetDlgItemTextW(dlg, IDC_NAME, buf, 16);
            int i;
            if (n <= 0 || n > 12) {
                (void)MessageBeep(MB_OK);
                return TRUE;
            }
            for (i = 0; i < n; i++) {
                int b = hw_char_1252(buf[i]);
                if (b <= 0x20 || b >= 0x7F) {
                    (void)MessageBeep(MB_OK);
                    return TRUE;
                }
                c->name[i] = (char)b;
            }
            c->name[n] = '\0';
            EndDialog(dlg, 1);
            return TRUE;
        }
        if (LOWORD(w) == IDCANCEL) {
            EndDialog(dlg, 0);
            return TRUE;
        }
        break;
    default:
        break;
    }
    return FALSE;
}

/* DLGTEMPLATE builder: WORD-aligned header, DWORD-aligned items */
typedef struct Tmpl {
    WORD buf[512];
    size_t n;
} Tmpl;

static void t_word(Tmpl *t, WORD w)
{
    if (t->n < 512u) {
        t->buf[t->n++] = w;
    }
}

static void t_str(Tmpl *t, const wchar_t *s)
{
    do {
        t_word(t, (WORD)*s);
    } while (*s++ != L'\0');
}

static void t_align(Tmpl *t)
{
    if ((t->n & 1u) != 0u) {
        t_word(t, 0);
    }
}

static void t_item(Tmpl *t, DWORD style, short x, short y, short cx, short cy, WORD id,
                   WORD cls, const wchar_t *text)
{
    t_align(t);
    t_word(t, LOWORD(style));
    t_word(t, HIWORD(style));
    t_word(t, 0);
    t_word(t, 0);                              /* dwExtendedStyle */
    t_word(t, (WORD)x);
    t_word(t, (WORD)y);
    t_word(t, (WORD)cx);
    t_word(t, (WORD)cy);
    t_word(t, id);
    t_word(t, 0xFFFF);
    t_word(t, cls);
    t_str(t, text);
    t_word(t, 0);                              /* no creation data */
}

/* ---- extension SL (begin): the DOS slot screen in place of the chooser (present/slots.h) -------------------- */
static char g_slot_name[13];             /* the name the slot screen returned: replaced without a question */

/* The modal loop of the slot screen: 1 chosen (name), 0 cancelled, -1 the host's chooser (no slot screen, or a
 * switch to the Windows graphics). The native Amiga/Atari loop keeps host focus and flushes stale keyboard
 * actions before blocking delivered physical holds. DOS retains its synthetic focus loss and queued events;
 * the screen's own input
 * is not the game's, and the events left at its end are dropped.  A close request meanwhile is ignored (UX1),
 * a WM_QUIT cancels and stays queued for the game. */
static int slot_screen(int save, char name[13])
{
    static HostEvent keep[HW_EVENTS];
    int nkeep = 0;
    int r = 0;
    int i;
    PiOut o;
    if (!present_slots_begin(save)) {
        return -1;
    }
    g_host_box++;
    if (!present_slots_native()) {
        pi_arrive_focus_lost(&o);
        arrived(&o);
    }
    while (g_ev_head != g_ev_tail) {
        if (!present_slots_entry_event(&g_ev[g_ev_head])) keep[nkeep++] = g_ev[g_ev_head];
        g_ev_head = (g_ev_head + 1) % HW_EVENTS;
    }
    present_slots_entry_finish();
    for (;;) {
        HostEvent ev;
        int st;
        if (present_slots_tick() == PRESENT_SLOTS_SWITCHED) {
            r = -1;
            break;
        }
        if (!host_poll_event(&ev)) {
            (void)MsgWaitForMultipleObjects(0, NULL, FALSE, 16u, QS_ALLINPUT);
            if (pspeed_on) {
                pspeed_pump(host_now_us(), 1);  /* MODERN-44 (F12): a wait on the queue, not a gap */
            }
            continue;
        }
        if (ev.type == HOST_EV_QUIT) {
            if (nkeep < HW_EVENTS - 1) {
                keep[nkeep++] = ev;
            }
            r = 0;
            break;
        }
        st = present_slots_event(&ev, name);
        if (st == PRESENT_SLOTS_CHOSEN) {
            name[12] = '\0';
            if (save) {
                memcpy(g_slot_name, name, 13u);
            }
            r = 1;
            break;
        }
        if (st == PRESENT_SLOTS_CANCELLED) {
            r = 0;
            break;
        }
    }
    (void)present_slots_tick();               /* the chosen row shown */
    if (present_slots_native()) {
        /* A host pump can already have queued the choosing key's up.
         * Release custody before the modal loop drops its remaining input. */
        for (i = g_ev_head; i != g_ev_tail; i = (i + 1) % HW_EVENTS)
            if (g_ev[i].type == HOST_EV_KEYUP) (void)present_slots_entry_event(&g_ev[i]);
    }
    present_slots_end();
    g_ev_head = 0;
    g_ev_tail = 0;
    for (i = 0; i < nkeep; i++) {
        push(&keep[i]);
    }
    g_host_box--;
    return r;
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

int host_choose_file(int save, const char *title, const char *defext, char name[13])
{
    Tmpl t;
    Choice c;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    INT_PTR r;
    if (g_quiet) {
        return 0;                              /* tests: no dialog, cancelled */
    }
    g_slot_name[0] = '\0';                     /* extension SL: the screen's name holds for its own call only */
    if (g_state.chooser != NULL) {
        /* FORUM-63 (state63): a Save State's own Save or Load: its file, no screen, no dialog, no overwrite question */
        int s = g_state.chooser(save, name);
        if (s >= 0) {
            if (s > 0 && save) {
                name[12] = '\0';
                memcpy(g_slot_name, name, 13u);
            }
            return s > 0;
        }
    }
    {
        int s = slot_screen(save, name);
        if (s >= 0) {
            return s;
        }
    }
    memset(&t, 0, sizeof t);
    memset(&c, 0, sizeof c);
    c.save = save;
    c.title = title;
    c.defext = defext;
    t_word(&t, LOWORD(style));
    t_word(&t, HIWORD(style));
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 4);                             /* items */
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 180);
    t_word(&t, 130);
    t_word(&t, 0);                             /* no menu */
    t_word(&t, 0);                             /* the dialog class */
    t_str(&t, L"");
    t_word(&t, 9);
    t_str(&t, L"Segoe UI");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | ES_UPPERCASE, 7,
           7, 166, 13, IDC_NAME, 0x0081, L"");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_SORT,
           7, 25, 166, 78, IDC_FILES, 0x0083, L"");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 66, 108, 50, 15, IDOK,
           0x0080, L"OK");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 123, 108, 50, 15, IDCANCEL,
           0x0080, L"Cancel");
    g_host_box++;                              /* UX1: a close request meanwhile is ignored */
    r = DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, g_hwnd, choice_proc,
                                (LPARAM)&c);
    g_host_box--;
    if (r != 1) {
        return 0;
    }
    memcpy(name, c.name, 13);
    return 1;
}

int host_confirm_overwrite(const char *name)
{
    char msg[96];
    wchar_t *w;
    int r;
    if (g_quiet) {
        return 0;                              /* tests: no dialog, choose again */
    }
    if (g_slot_name[0] != '\0' && name != NULL && _stricmp(name, g_slot_name) == 0) {
        g_slot_name[0] = '\0';                 /* extension SL: the slot screen's file (DOS asks none) */
        return 1;
    }
    snprintf(msg, sizeof msg, "%s already exists.\nDo you want to replace it?", name);
    w = widen(msg, 1252);
    g_host_box++;                              /* UX1: a close request meanwhile is ignored */
    r = hw_message_box(g_hwnd, w != NULL ? w : L"", L"Save As", MB_YESNO | MB_ICONWARNING);   /* extension UX4 */
    g_host_box--;
    free(w);
    return r == IDYES;
}

/* ---- the system's colour preference (the user's request of 2026-10-11, FIDELITY F109) ------------
 * The host window's title bar, its system menu and the About box are dark when the system's app
 * mode is dark (HKCU ...\Themes\Personalize, AppsUseLightTheme 0) and light otherwise; a change of
 * the preference (WM_SETTINGCHANGE "ImmersiveColorSet") applies at once.  The title bar is DWM's
 * documented DWMWA_USE_IMMERSIVE_DARK_MODE (20; 19 before Windows 10 build 18985).  The menus use
 * uxtheme's undocumented ordinals (135 SetPreferredAppMode, 133 AllowDarkModeForWindow, 104
 * RefreshImmersiveColorPolicyState, 136 FlushMenuThemes): only from build 18362 (1903) on and only
 * when all four are exported, otherwise the menus keep the light theme.  The game's picture is
 * never changed. */
#define THEME_DARK_BG RGB(32, 32, 32)          /* the About box's background */
#define THEME_DARK_FIELD RGB(43, 43, 43)       /* its licence text's */
#define THEME_DARK_TEXT RGB(255, 255, 255)
#define THEME_DARK_LINK RGB(96, 205, 255)      /* a link's blue on dark */

typedef int(WINAPI *ThemeModeFn)(int);
typedef BOOL(WINAPI *ThemeWindowFn)(HWND, BOOL);
typedef void(WINAPI *ThemeVoidFn)(void);
static ThemeModeFn g_ux_mode;
static ThemeWindowFn g_ux_window;
static ThemeVoidFn g_ux_refresh;
static ThemeVoidFn g_ux_flush;
static int g_ux_tried;
static DWORD g_os_build;
static int g_theme = -1;                /* tests: -1 the system's preference, 0 light, 1 dark */
static int g_dark;                      /* the mode applied */
static int g_modern_chrome = -1;        /* MODERN-17: 1 the Modern chrome applied, 0 the theme's, -1 not yet */

static DWORD os_build(void)
{
    typedef LONG(WINAPI * VersionFn)(OSVERSIONINFOW *);
    OSVERSIONINFOW v;
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    VersionFn fn = nt != NULL ? (VersionFn)GetProcAddress(nt, "RtlGetVersion") : NULL;
    memset(&v, 0, sizeof v);
    v.dwOSVersionInfoSize = sizeof v;
    if (fn == NULL || fn(&v) != 0 || v.dwMajorVersion < 10u) {
        return 0u;
    }
    return v.dwBuildNumber;
}

static void theme_load(void)
{
    HMODULE ux;
    if (g_ux_tried) {
        return;
    }
    g_ux_tried = 1;
    g_os_build = os_build();
    if (g_os_build < 18362u || (ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32)) == NULL) {
        return;
    }
    g_ux_mode = (ThemeModeFn)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    g_ux_window = (ThemeWindowFn)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    g_ux_refresh = (ThemeVoidFn)GetProcAddress(ux, MAKEINTRESOURCEA(104));
    g_ux_flush = (ThemeVoidFn)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    if (g_ux_mode == NULL || g_ux_window == NULL || g_ux_refresh == NULL || g_ux_flush == NULL) {
        g_ux_mode = NULL;
        g_ux_window = NULL;
        g_ux_refresh = NULL;
        g_ux_flush = NULL;
    }
}

/* 1 when the windows shall be dark: the test override, else the system's app mode (light when it
 * records none) */
static int theme_wanted(void)
{
    DWORD v = 1u;
    DWORD n = sizeof v;
    if (g_theme >= 0) {
        return g_theme;
    }
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &n) != ERROR_SUCCESS) {
        return 0;
    }
    return v == 0u;
}

/* 1 for the WM_SETTINGCHANGE that reports a change of the colour preference */
static int theme_setting(LPARAM l)
{
    return l != 0 && CompareStringOrdinal((LPCWCH)l, -1, L"ImmersiveColorSet", -1, TRUE) == CSTR_EQUAL;
}

/* one window's title bar (and its controls' dark themes, AllowDarkModeForWindow) */
static void theme_window(HWND h, int dark)
{
    BOOL on = dark ? TRUE : FALSE;
    theme_load();
    if (g_ux_window != NULL) {
        (void)g_ux_window(h, on);
    }
    if (g_os_build >= 17763u) {
        (void)DwmSetWindowAttribute(h, g_os_build >= 18985u ? 20u : 19u, &on, sizeof on);
    }
}

/* the preference again: the menus' mode, the host window's title bar (redraw: its frame at once) */
static void theme_apply(int redraw)
{
    theme_load();
    g_dark = theme_wanted();
    if (g_ux_mode != NULL) {
        (void)g_ux_mode(g_dark ? 2 : 3);       /* ForceDark, ForceLight: the menus as the title */
        g_ux_refresh();
        g_ux_flush();
    }
    if (g_hwnd != NULL) {
        theme_window(g_hwnd, g_dark || g_modern_chrome == 1);   /* MODERN-17: dark under Modern's chrome */
        if (redraw) {
            (void)SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0,
                               SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
}

void hw_set_theme(int mode)
{
    g_theme = mode < 0 ? -1 : (mode != 0);
    theme_apply(1);
}

int hw_dark(void)
{
    return g_dark;
}

/* MODERN-17 (the user's direction of 2026-11-03: Civ1RE's Modern window elements; docs/modern-civ1re-conformance.md):
 * while the Modern graphics show (the pack's compositor on, the Windows profile visible), the host window's frame
 * takes Civ1RE's civ_modern_chrome_apply: DWM's immersive dark mode, the caption RGB(13,16,18), the border
 * RGB(200,166,105) and the caption text RGB(244,237,217) (DWMWA_CAPTION_COLOR 35, _BORDER_COLOR 34, _TEXT_COLOR 36,
 * Windows 11 build 22000 on; earlier builds keep the dark mode only); leaving Modern restores DWM's defaults
 * (DWMWA_COLOR_DEFAULT) and the theme's mode (F109).  The icon needs nothing: Civ1RE's application.ico and civ64.ico
 * are the same file (SHA-256 c8fa9c86...).  A check per pump: a change only when the graphics changed. */
#define MODERN_DWM_BORDER 34u
#define MODERN_DWM_CAPTION 35u
#define MODERN_DWM_TEXT 36u
#define MODERN_DWM_DEFAULT 0xFFFFFFFFu
static void modern_chrome_check(void)
{
    int want;
    COLORREF caption = RGB(13, 16, 18), border = RGB(200, 166, 105), text = RGB(244, 237, 217);
    COLORREF def = (COLORREF)MODERN_DWM_DEFAULT;
    if (g_hwnd == NULL) {
        return;
    }
    want = present_modern_active() && present_profile_visible() == PRESENT_PROFILE_WINDOWS;
    if (want == g_modern_chrome || (g_modern_chrome < 0 && !want)) {
        g_modern_chrome = want;
        return;
    }
    g_modern_chrome = want;
    theme_load();
    theme_window(g_hwnd, want || g_dark);
    if (g_os_build >= 22000u) {
        (void)DwmSetWindowAttribute(g_hwnd, MODERN_DWM_CAPTION, want ? &caption : &def, sizeof caption);
        (void)DwmSetWindowAttribute(g_hwnd, MODERN_DWM_BORDER, want ? &border : &def, sizeof border);
        (void)DwmSetWindowAttribute(g_hwnd, MODERN_DWM_TEXT, want ? &text : &def, sizeof text);
    }
    (void)SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/* ---- the remembered placement (the user's direction of 2026-10-11, FIDELITY F111) ---------------
 * civ64 keeps the windowed placement in civ64.cfg: the settings hook runs when the player ends a
 * move or a size (WM_EXITSIZEMOVE), when the window is maximized or restored and when the game
 * ends (host_exit), and civ64 reads
 * hw_placement.  The next run gives it back through hw_set_placement before hw_create_window_ex,
 * which takes it unless --window or --scale gives the first size: the normal rectangle (screen
 * coordinates) and the maximized state.  Extension LP (the user's direction of 2026-10-11 about
 * 22:15 UTC): with nothing remembered the window is centred in the primary monitor's work area;
 * a remembered rectangle that meets no monitor at all ("entirely off-screen", the user's rule of
 * about 22:20 UTC) goes to the work area's top-left corner; hw_place_decide.  Full screen keeps
 * its own setting and returns to that placement.  Extension UX4 (the user's LP-8 result of
 * 2026-10-16): "off-screen" is now judged by the title bar strip in the work areas, a rectangle
 * larger than Windows' largest window is not kept, and the rectangle Windows actually gave is checked
 * after the move. */
static int g_want_place;                /* hw_set_placement before the window */
static RECT g_want_rect;
static int g_want_max;
static int g_last_max;                  /* the maximized state last reported to the hook */

void hw_set_placement(int l, int t, int r, int b, int maximized)
{
    g_want_place = r > l && b > t;
    g_want_rect.left = l;
    g_want_rect.top = t;
    g_want_rect.right = r;
    g_want_rect.bottom = b;
    g_want_max = maximized != 0;
}

/* Extension LP: where the window goes at start-up; pure (host_win32.h).
 * Extension UX4 (begin; the user's LP-8 result of 2026-10-16: an edited `window` value of 6187 x 6542 that met
 * the primary monitor was kept, Windows gave the window its largest size instead, and it opened entirely
 * above the displays): a remembered rectangle is kept only when Windows can give it as it is (not larger than
 * the largest window size) and a usable part of its title bar strip lies in a work area
 * (hw_place_usable); the corner's size rule is hw_place_corner's; hw_create_window_ex checks the rectangle
 * Windows actually gave again.  The rectangles checked are the work areas (a title bar under a taskbar
 * cannot be reached). */
static int g_place_last = -1;           /* the last start-up placement (HW_PLACE_*), tests */
static HwPlaceFit g_place_fit;          /* and the fit it used */
static POINT g_max_track;               /* WM_GETMINMAXINFO's largest window, recorded at creation */

int hw_place_last(HwPlaceFit *fit)
{
    if (fit != NULL) {
        *fit = g_place_fit;
    }
    return g_place_last;
}

int hw_place_usable(const HwPlaceRect *areas, int narea, const HwPlaceRect *r, int32_t strip)
{
    HwPlaceRect s = *r;
    int32_t need_w;
    int32_t need_h;
    int i;
    if (r->r <= r->l || r->b <= r->t) {
        return 0;                              /* an empty rectangle shows nothing */
    }
    if (strip > 0 && s.t + strip < s.b) {
        s.b = s.t + strip;                     /* the title bar strip */
    }
    need_w = strip > 0 && strip < (s.r - s.l) / 2 ? 2 * strip : s.r - s.l;   /* twice the strip's height */
    need_h = (s.b - s.t + 1) / 2;              /* and at least half the strip's height */
    if (strip <= 0) {
        need_w = 1;                            /* no strip given: any overlap (LP's rule) */
        need_h = 1;
    }
    for (i = 0; i < narea; i++) {
        const HwPlaceRect *a = &areas[i];
        int32_t iw = (s.r < a->r ? s.r : a->r) - (s.l > a->l ? s.l : a->l);
        int32_t ih = (s.b < a->b ? s.b : a->b) - (s.t > a->t ? s.t : a->t);
        if (iw > 0 && ih > 0 && iw >= need_w && ih >= need_h) {
            return 1;
        }
    }
    return 0;
}

void hw_place_corner(const HwPlaceRect *work, int32_t w, int32_t h, int32_t def_w, int32_t def_h,
                     HwPlaceRect *out)
{
    int32_t ww = work->r - work->l;
    int32_t wh = work->b - work->t;
    if (w <= 0 || h <= 0 || w > ww || h > wh) { /* empty, or not fitting the work area: the default */
        w = def_w < ww ? def_w : ww;           /* size, clamped to it */
        h = def_h < wh ? def_h : wh;
    }
    out->l = work->l;                          /* the work area's corner: a top or left taskbar */
    out->t = work->t;                          /* does not cover the title bar */
    out->r = work->l + w;
    out->b = work->t + h;
}
/* extension UX4 (end) */

int hw_place_decide(const HwPlaceRect *areas, int narea, const HwPlaceRect *work, int have,
                    const HwPlaceRect *want, int32_t def_w, int32_t def_h, const HwPlaceFit *fit,
                    HwPlaceRect *out)
{
    int32_t ww = work->r - work->l;
    int32_t wh = work->b - work->t;
    int32_t w;
    int32_t h;
    if (!have || want == NULL) {               /* the first start: centred in the work area */
        out->l = work->l + (ww > def_w ? (ww - def_w) / 2 : 0);
        out->t = work->t + (wh > def_h ? (wh - def_h) / 2 : 0);
        out->r = out->l + def_w;
        out->b = out->t + def_h;
        return HW_PLACE_CENTRED;
    }
    w = want->r - want->l;
    h = want->b - want->t;
    /* extension UX4: only a rectangle Windows gives as it is, with a usable part of its title bar on a
     * display, is kept where it was left (partly off-screen, or straddling two monitors, included) */
    if (w > 0 && h > 0 &&
        (fit == NULL || ((fit->max_w <= 0 || w <= fit->max_w) && (fit->max_h <= 0 || h <= fit->max_h))) &&
        hw_place_usable(areas, narea, want, fit != NULL ? fit->strip : 0)) {
        *out = *want;
        return HW_PLACE_KEPT;
    }
    hw_place_corner(work, w, h, def_w, def_h, out);
    return HW_PLACE_TOPLEFT;
}

/* WINDOWPLACEMENT's rectangles are in workspace coordinates (the primary monitor's work area
 * origin), the remembered placement is in screen coordinates: the difference, 0 with a taskbar at
 * the bottom or right */
static void ws_offset(int *dx, int *dy)
{
    POINT o = {0, 0};
    MONITORINFO mi;
    HMONITOR mon = MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY);
    mi.cbSize = sizeof mi;
    *dx = 0;
    *dy = 0;
    if (mon != NULL && GetMonitorInfoW(mon, &mi)) {
        *dx = mi.rcWork.left - mi.rcMonitor.left;
        *dy = mi.rcWork.top - mi.rcMonitor.top;
    }
}

/* the primary monitor's work area ("the screen" of the start-up placement) */
static void primary_work(HwPlaceRect *w)
{
    POINT o = {0, 0};
    MONITORINFO mi;
    HMONITOR mon = MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY);
    RECT sp;
    mi.cbSize = sizeof mi;
    if (mon != NULL && GetMonitorInfoW(mon, &mi)) {
        w->l = mi.rcWork.left;
        w->t = mi.rcWork.top;
        w->r = mi.rcWork.right;
        w->b = mi.rcWork.bottom;
    } else if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &sp, 0)) {
        w->l = sp.left;
        w->t = sp.top;
        w->r = sp.right;
        w->b = sp.bottom;
    } else {
        w->l = 0;
        w->t = 0;
        w->r = GetSystemMetrics(SM_CXSCREEN);
        w->b = GetSystemMetrics(SM_CYSCREEN);
    }
}

#define HW_MAX_MONITORS 16
typedef struct MonList {
    HwPlaceRect r[HW_MAX_MONITORS];
    int n;
} MonList;

static BOOL CALLBACK mon_cb(HMONITOR m, HDC dc, LPRECT rc, LPARAM l)
{
    MonList *ml = (MonList *)l;
    /* extension UX4 (begin): each monitor's work area (its rectangle when that cannot be read) */
    MONITORINFO mi;
    (void)dc;
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(m, &mi)) {
        rc = &mi.rcWork;
    }
    /* extension UX4 (end) */
    if (ml->n < HW_MAX_MONITORS) {
        ml->r[ml->n].l = rc->left;
        ml->r[ml->n].t = rc->top;
        ml->r[ml->n].r = rc->right;
        ml->r[ml->n].b = rc->bottom;
        ml->n++;
    }
    return TRUE;
}

int hw_placement(int *l, int *t, int *r, int *b, int *maximized)
{
    WINDOWPLACEMENT p;
    if (g_hwnd == NULL) {
        return 0;
    }
    if (g_full) {
        if (g_place.length != sizeof g_place) {
            return 0;
        }
        p = g_place;                           /* the windowed placement full screen returns to */
    } else {
        memset(&p, 0, sizeof p);
        p.length = sizeof p;
        if (!GetWindowPlacement(g_hwnd, &p)) {
            return 0;
        }
    }
    {
        int dx;
        int dy;
        LONG gw;
        LONG gh;
        ws_offset(&dx, &dy);                   /* workspace to screen coordinates (extension LP) */
        gw_kept(&gw, &gh);                     /* NW-08: without the growth for the map window's menu and bars */
        *l = p.rcNormalPosition.left + dx;
        *t = p.rcNormalPosition.top + dy;
        *r = p.rcNormalPosition.right + dx - (int)gw;
        *b = p.rcNormalPosition.bottom + dy - (int)gh;
    }
    *maximized = p.showCmd == SW_SHOWMAXIMIZED ||
                 (p.showCmd == SW_SHOWMINIMIZED && (p.flags & WPF_RESTORETOMAXIMIZED) != 0u);
    return 1;
}

/* ---- the host window -------------------------------------------------------------------------- */
/* The window's outer size for the first client (640k x 480k, or --window) at `dpi` (per-monitor DPI
 * v2 scales the caption and borders, never the client): 1, or 0 when it cannot be had. */
static int g_init_cw = HW_W, g_init_ch = HW_H; /* the first client size (--window, --scale) */

static int outer_for_dpi(HWND h, UINT dpi, int32_t *w, int32_t *hh)
{
    RECT r = {0, 0, g_init_cw, g_init_ch};
    DWORD style = (DWORD)GetWindowLongPtrW(h, GWL_STYLE);
    DWORD ex = (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (dpi == 0u || !AdjustWindowRectExForDpi(&r, style, FALSE, ex, dpi)) {
        return 0;
    }
    *w = r.right - r.left;
    *hh = r.bottom - r.top;
    return 1;
}

/* extension UX4 (begin): the title bar strip's height at the window's DPI now: from the frame's top edge to
 * the client (the caption and the top frame; the window has no menu bar) */
static int32_t title_strip(HWND h)
{
    RECT r = {0, 0, HW_W, HW_H};
    UINT dpi = GetDpiForWindow(h);
    if (dpi == 0u || !AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE,
                                                 (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE), dpi)) {
        return GetSystemMetrics(SM_CYCAPTION);
    }
    return -r.top;
}
/* extension UX4 (end) */

/* ---- the presentation tick's clock (extension D3; ext-d1-draft-A.md 7.2) ------------------------- */
/* host_now_us with the period of the window's monitor: its current mode's refresh rate (60 Hz when
 * that reads 0 or 1), read again on WM_DISPLAYCHANGE (force) and when the window moved to another
 * monitor */
static void tick_clock(int force)
{
    HMONITOR m;
    MONITORINFOEXW mi;
    DEVMODEW dm;
    DWORD hz = 0;
    if (g_hwnd == NULL) {
        return;
    }
    m = MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST);
    if (!force && m == g_tick_monitor && g_tick_hz != 0u) {
        return;
    }
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (m != NULL && GetMonitorInfoW(m, (MONITORINFO *)&mi)) {
        memset(&dm, 0, sizeof dm);
        dm.dmSize = sizeof dm;
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm)) {
            hz = dm.dmDisplayFrequency;
        }
    }
    if (hz <= 1u) {
        hz = 60u;
    }
    g_tick_monitor = m;
    if (hz != g_tick_hz || force) {
        g_tick_hz = hz;
        present_set_tick_clock(PRESENT_TICK_HOST, (uint32_t)((1000000u + hz / 2u) / hz));
    }
}

/* ---- full screen, the system menu (extension S2, 5.7 and 5.11) ----------------------------------- */
/* the game's cursor (or a profile's pointer) again when the factors changed */
static void refresh_cursor(void)
{
    int kx;
    int ky;
    POINT pt;
    cursor_factors(&kx, &ky);
    if ((kx != g_cursor_kx || ky != g_cursor_ky) && (g_cursor_res != NULL || g_cpix != NULL || g_mcur != NULL)) {
        make_cursor();
        if (g_hwnd != NULL && GetCursorPos(&pt) && (WindowFromPoint(pt) == g_hwnd || gw_owns(WindowFromPoint(pt)))) {
            (void)ScreenToClient(g_hwnd, &pt);
            cursor_show_at(pt.x, pt.y, 1);     /* extension CUR1: the torch over a menu area */
        }
    }
}

void hw_full_rect(int *l, int *t, int *r, int *b)
{
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    *l = *t = *r = *b = 0;
    if (g_hwnd != NULL &&
        GetMonitorInfoW(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        *l = mi.rcMonitor.left;
        *t = mi.rcMonitor.top;
        *r = mi.rcMonitor.right;
        *b = mi.rcMonitor.bottom;
    }
}

/* extension ICO1 (the user's report of 2026-10-22 about 14:25 UTC: "When the game launched in full screen, then
 * returned back to windowed mode after pressing alt+enter (host) application's icon is missing from title bar").
 * Observed on the real window (build/ico1-stage/obj/dbg, docs/ext-ICO1-record.md): Windows takes the title bar's
 * icon when the window is shown; a window first shown in full screen (WS_POPUP: no caption, no window menu) has none
 * there, and the later style change to WS_OVERLAPPEDWINDOW (SWP_FRAMECHANGED, a redraw of the frame, the theme
 * again) does not take it again; started windowed, the icon stays through every switch.  Only a real change of the
 * window's own icon (or hiding and showing the window) makes Windows take it again; WM_SETICON with the handle the
 * window already has changes nothing.  So the window carries the application icon itself (WM_SETICON ICON_BIG and
 * ICON_SMALL: the title bar, the window menu, Alt+Tab and the taskbar take it first): set at its creation, before it
 * is shown in either style, and at every full-screen switch first cleared and then set again.  The icons are loaded
 * once per process at the system's icon sizes (as the class icons were) and never destroyed: the class keeps the
 * same handles, and a next window (the tests) takes them again. */
static void app_icons_load(void)
{
    HINSTANCE inst = g_icon_module != NULL ? g_icon_module : GetModuleHandleW(NULL);
    if (g_icon_big == NULL) {
        g_icon_big = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                       GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    }
    if (g_icon_small == NULL) {
        g_icon_small = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                         GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    }
}

static void app_icons_set(HWND h)
{
    if (h == NULL) {
        return;
    }
    (void)SendMessageW(h, WM_SETICON, ICON_SMALL, 0);   /* cleared first: the next set is a change */
    (void)SendMessageW(h, WM_SETICON, ICON_BIG, 0);
    (void)SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    (void)SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
    g_icon_sets++;
}

uint32_t hw_icon_sets(void)
{
    return g_icon_sets;
}

void hw_set_icon_module(void *module)
{
    g_icon_module = (HMODULE)module;
    g_icon_big = NULL;                         /* loaded from it at the next window (tests; not destroyed) */
    g_icon_small = NULL;
}

/* Full screen: a WS_POPUP window over rcMonitor of the nearest monitor, not topmost, the cursor not
 * clipped; leaving restores the style and the windowed placement. */
void hw_set_fullscreen(int on)
{
    LONG_PTR style;
    int l;
    int t;
    int r;
    int b;
    on = on != 0;
    if (g_hwnd == NULL || on == g_full) {
        return;
    }
    style = GetWindowLongPtrW(g_hwnd, GWL_STYLE);
    if (on) {
        g_place.length = sizeof g_place;
        if (!GetWindowPlacement(g_hwnd, &g_place)) {
            g_place.length = 0u;
        }
        hw_full_rect(&l, &t, &r, &b);
        g_full = 1;                            /* before the style change: WM_GETMINMAXINFO */
        (void)SetWindowLongPtrW(g_hwnd, GWL_STYLE, (style & ~(LONG_PTR)WS_OVERLAPPEDWINDOW) | WS_POPUP);
        (void)SetWindowPos(g_hwnd, HWND_NOTOPMOST, l, t, r - l, b - t,
                           SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    } else {
        g_full = 0;
        (void)SetWindowLongPtrW(g_hwnd, GWL_STYLE, (style & ~(LONG_PTR)WS_POPUP) | WS_OVERLAPPEDWINDOW);
        if (g_place.length == sizeof g_place) {
            if (!IsWindowVisible(g_hwnd)) {
                g_place.showCmd = SW_HIDE;     /* a hidden window (tests) stays hidden */
            }
            (void)SetWindowPlacement(g_hwnd, &g_place);
        }
        (void)SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                               SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    app_icons_set(g_hwnd);                     /* extension ICO1: the title bar's icon in either style */
    hw_update_menu();
}

int hw_fullscreen(void)
{
    return g_full;
}

/* the system-menu commands (multiples of 16 below 0xF000, as WM_SYSCOMMAND requires) */
#define SC_CIV_INTEGER 0x1010u
#define SC_CIV_FIT 0x1020u
/* 0x1030 was "Stretch to the window", removed in phase G (F105) */
#define SC_CIV_NEAREST 0x1040u
#define SC_CIV_SHARP 0x1050u
#define SC_CIV_ASPECT 0x1060u
#define SC_CIV_FULL 0x1070u
#define SC_CIV_ABOUT 0x1080u
/* extension D3 (ext-d1-draft-A.md 11): the graphics profiles and the DOS files */
#define SC_CIV_PROF_WIN 0x1090u
#define SC_CIV_PROF_DOS 0x10A0u
#define SC_CIV_DOS_LOCATE 0x10B0u
/* extension M (ext-d1-draft-D.md 13): the map zoom's items; since the user's request of 2026-10-24 "Zoom out" and
 * "Zoom in" are one step each way (the chords' commands, repeatable) and "Normal zoom" the reset */
#define SC_CIV_ZOOM_OUT 0x10C0u
#define SC_CIV_ZOOM_DEF 0x10D0u
#define SC_CIV_ZOOM_IN 0x10E0u
/* extension LP (the user's request of 2026-10-11): "Mouse wheel zooms the map", a checkable item.
 * Audit (docs/ext-LP-record.md): the ids above are the multiples of 16 from 0x1010 to 0x10E0 (0x1030
 * retired); the system's own commands are SC_* from 0xF000 up; the emulation's WM_SYSCOMMANDs live
 * in its own queue (platform/w16) and never reach this window procedure, and w16 never calls
 * GetSystemMenu; so 0x10F0, the next multiple of 16, is unused. */
#define SC_CIV_WHEEL 0x10F0u
/* extension HM (begin): the Graphics submenu's "Switch graphics", the chord Ctrl+Shift+Backspace's command.  The
 * audit as LP's above: the ids are the multiples of 16 from 0x1010 to 0x10F0 (0x1030 retired), the system's own
 * from 0xF000 up, the emulation's WM_SYSCOMMANDs never reach this window procedure; so 0x1100, the next multiple
 * of 16, is unused.  Its low four bits are zero, so the handler's `w & 0xFFF0` (the bits Windows uses itself)
 * leaves it whole.  A submenu of the window menu sends its items' commands as WM_SYSCOMMAND with the item's id,
 * as the window menu's own items do (the record's probe: the real menu loop, Display > Fit and Map zoom > Zoom
 * out arrived as WM_SYSCOMMAND 0x1020 and 0x10C0, no WM_COMMAND; WM_INITMENUPOPUP of each submenu has
 * fSystemMenu 1); and MF_BYCOMMAND through GetSystemMenu's handle finds the submenus' items (CheckMenuRadioItem,
 * CheckMenuItem, EnableMenuItem, GetMenuState, SetMenuItemInfoW search them). */
#define SC_CIV_SWITCH 0x1100u
/* extension WL (begin; docs/ext-WL-record.md; the orchestrator's answer 1 of 2026-10-18): Display's first item
 * "Windowless play" (check), then a separator.  The audit as HM's above: the ids are the multiples of 16 from 0x1010
 * to 0x1100 (0x1030 retired), so 0x1110, the next one, is unused; its low four bits are zero. */
#define SC_CIV_WINDOWLESS 0x1110u
static void (*g_windowless_hook)(int on);   /* the player changed it (civ64: the settings key windowless) */
static void (*g_subtype_hook)(int subtype); /* OPT-DISPLAY-MODEL-03: the player chose a windowed subtype */
static PDisplayState g_display;             /* OPT-DISPLAY-MODEL-01/02 (pdisplay.h): zero is Windowed, Windows 3.1 */
static int g_display_unknown;               /* OPT-DISPLAY-MODEL-03: the settings' values not understood */
static void (*g_native_menu_hook)(int on);  /* OPT-DISPLAY-NATIVE-MENU: the player changed the native menu */
static uint16_t game_menu_track(int by_mouse, int ch);
static void game_menu_key(uint16_t message, uint16_t vk, uint32_t lparam);
/* extension WL (end) */
/* extension A43 (the user's request of 2026-10-17, docs/verify/BRIEF-extras.md; docs/ext-A43-record.md): Display's
 * "4:3 aspect ratio for 320 x 200 DOS gameplay" (check), directly below the renamed intro item.  The audit as WL's
 * above: the ids are the multiples of 16 from 0x1010 to 0x1110 (0x1030 retired), so 0x1120 is unused. */
#define SC_CIV_ASPECT_PLAY 0x1120u
/* extension CRT (the user's request of 2026-10-17; docs/ext-CRT-record.md): Display's "CRT scanlines" (check), below
 * the filters.  The audit as above: the ids run to 0x1120, so 0x1130 is unused. */
#define SC_CIV_CRT 0x1130u
/* extension AMS (the user's request of 2026-10-17; docs/ext-AMS-record.md): "Alternative music/soundfx" (check) at the
 * top level below Graphics (BRIEF-hm.md); the ids run to 0x1130, so 0x1140 is unused. */
#define SC_CIV_ALT_SOUNDS 0x1140u
/* 1:1 (the user's requests of 2026-10-25, branch experimental/one-to-one-pixels): Display's "1:1 pixels in gameplay"
 * (check), below Fit to window; the ids run to 0x1140, so 0x1150 is unused. */
#define SC_CIV_ONE 0x1150u
#define SC_CIV_PROF_AMIGA 0x1160u
#define SC_CIV_PROF_ATARI 0x1190u
#define SC_CIV_AMIGA_LOCATE 0x1170u
#define SC_CIV_OPTIONS 0x1180u
#define SC_CIV_PROF_DOS_EGA 0x11A0u     /* OPT-GFX-EGA-07: the Options dialog's DOS EGA card */
#define SC_CIV_PROF_DOS_P98 0x11B0u     /* OPT-GFX-PC98-03: the Options dialog's PC-98 card (the DOS profile's driver) */
#define SC_CIV_PROF_SNES 0x11C0u        /* OPT-GFX-SNES-02: the Options dialog's SNES card */
#define SC_CIV_MODERN 0x11D0u           /* MODERN-03c: the Options dialog's Modern card (the Windows profile with the pack) */
/* MODERN-47 (the user's request of 2026-11-09; present.h present_set_popup_scale): the Options dialog's "Draw popup
 * content at" 1x, 2x, 3x under "Original pixel density (1:1)"; the ids run to 0x11D0, so 0x11E0..0x1200 are unused. */
#define SC_CIV_POPUP1 0x11E0u
#define SC_CIV_POPUP2 0x11F0u
#define SC_CIV_POPUP3 0x1200u
/* MODERN-56 (the user's request of 2026-11-14; present.h present_set_tool_scale): "Draw World Map and Status Windows
 * at" 1x, 2x, 3x under "Draw popup content at"; 0x1210..0x1230 are unused. */
#define SC_CIV_TOOL1 0x1210u
#define SC_CIV_TOOL2 0x1220u
#define SC_CIV_TOOL3 0x1230u
#define SC_CIV_KIT 0x1240u              /* MODERN-57: "Add screen to mod kit" (civ64's HW_CUSTOM_KIT_SCREEN) */
/* FORUM-63 (state63; the user's decision of 2026-11-16: Save States with five slots): the submenus "Save State" and
 * "Load State" below Options; the ids run to 0x1240, so 0x1250..0x1290 (save, slot 1..5) and 0x12A0..0x12E0 (load)
 * are unused; their low four bits are zero */
#define SC_CIV_STATE_SAVE 0x1250u
#define SC_CIV_STATE_LOAD 0x12A0u
/* FILTER-65 (present/psmooth.h): the Options dialog's filters "Smooth" and "Scale2x / Scale3x"; the ids run to
 * 0x12E0 (the fifth Load State), so 0x12F0 and 0x1300 are unused */
#define SC_CIV_SMOOTH 0x12F0u
#define SC_CIV_SCALENX 0x1300u
static void state_menu_update(HMENU m);
static void options_show(void);

void hw_update_menu(void)
{
    HMENU m;
    if (g_hwnd == NULL || (m = GetSystemMenu(g_hwnd, FALSE)) == NULL) return;
    (void)CheckMenuItem(m, SC_CIV_FULL, MF_BYCOMMAND | (g_full ? MF_CHECKED : MF_UNCHECKED));
    /* the map zoom (the user's request of 2026-10-24): "Normal zoom" checked at level 0; "Zoom out" grayed at the
     * last level out, "Zoom in" at the last level in and while the next level in is refused (draft D 4.3, 13) */
    (void)CheckMenuItem(m, SC_CIV_ZOOM_DEF, MF_BYCOMMAND | (pmap_level() == 0 ? MF_CHECKED : MF_UNCHECKED));
#if !defined(CIV_OBSERVER) || CIV_OBSERVER
    (void)EnableMenuItem(m, SC_CIV_ZOOM_OUT,   /* experimental 1:1: normal is the last level out */
                         MF_BYCOMMAND | (pmap_level() <= (present_one_to_one_active() ? 0 : PMAP_ZOOM_OUT)
                                             ? MF_GRAYED
                                             : MF_ENABLED));
    (void)EnableMenuItem(m, SC_CIV_ZOOM_IN, MF_BYCOMMAND | (pmap_in_refused() ? MF_GRAYED : MF_ENABLED));
#endif
    state_menu_update(m);                      /* FORUM-63 (state63): the slots as they are now */

}

/* extension UX2: the start profile, then the marks (the window, created before it, marked Windows) */
int hw_start_profile(int profile)
{
    if (present_start_profile(profile, NULL) != 0) {
        profile = PRESENT_PROFILE_WINDOWS;
        (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    }
    hw_update_menu();
    return profile;
}

/* extension UX1: the system menu's last item, the standard Close's command (SC_CLOSE); extension HM: its text the
 * user's "Close" with "Alt+F4" (was "&Exit Sid Meier's Civilization 64bit\tAlt+F4"), the command, the default item,
 * the caption's close button and UX1's in-game warning unchanged */
static const wchar_t g_exit_item[] = L"&Close\tAlt+F4";

/* FORUM-63 (state63): the two submenus, one item a slot (their texts: state_menu_update) */
static void state_menu_add(HMENU m)
{
    HMENU save = CreatePopupMenu();
    HMENU load = CreatePopupMenu();
    unsigned i;
    if (save == NULL || load == NULL) {
        if (save != NULL) (void)DestroyMenu(save);
        if (load != NULL) (void)DestroyMenu(load);
        return;
    }
    for (i = 0u; i < HW_STATE_SLOTS; i++) {
        (void)AppendMenuW(save, MF_STRING, SC_CIV_STATE_SAVE + 0x10u * i, L"");
        (void)AppendMenuW(load, MF_STRING, SC_CIV_STATE_LOAD + 0x10u * i, L"");
    }
    (void)AppendMenuW(m, MF_SEPARATOR, 0u, NULL);   /* a group of their own, below Options */
    (void)AppendMenuW(m, MF_POPUP, (UINT_PTR)save, L"Sa&ve State");
    (void)AppendMenuW(m, MF_POPUP, (UINT_PTR)load, L"&Load State");
}

/* FORUM-63 (state63): each slot's item: its number, what the slot holds (civ64's label hook; "empty") and its
 * shortcut; a Load item of an empty slot is grayed, every item without civ64's hooks */
static void state_menu_update(HMENU m)
{
    unsigned i;
    for (i = 0u; i < HW_STATE_SLOTS; i++) {
        wchar_t what[96];
        wchar_t text[160];
        int used = 0;
        what[0] = L'\0';
        if (g_state.label != NULL) {
            used = g_state.label((int)i + 1, what, (int)(sizeof what / sizeof what[0]));
        }
        if (what[0] == L'\0') {
            (void)wcscpy_s(what, sizeof what / sizeof what[0], L"empty");
        }
        (void)swprintf(text, sizeof text / sizeof text[0], L"&%u   %ls\tCtrl+F%u", i + 1u, what, i + 1u);
        (void)ModifyMenuW(m, SC_CIV_STATE_SAVE + 0x10u * i,
                          MF_BYCOMMAND | MF_STRING | (g_state.command != NULL ? MF_ENABLED : MF_GRAYED),
                          SC_CIV_STATE_SAVE + 0x10u * i, text);
        (void)swprintf(text, sizeof text / sizeof text[0], L"&%u   %ls\tCtrl+Shift+F%u", i + 1u, what, i + 1u);
        (void)ModifyMenuW(m, SC_CIV_STATE_LOAD + 0x10u * i,
                          MF_BYCOMMAND | MF_STRING | (g_state.command != NULL && used ? MF_ENABLED : MF_GRAYED),
                          SC_CIV_STATE_LOAD + 0x10u * i, text);
    }
}

void hw_set_state_hooks(const HwStateHooks *h)
{
    if (h != NULL) {
        g_state = *h;
    } else {
        memset(&g_state, 0, sizeof g_state);
    }
    hw_update_menu();
}

void hw_state_quiet(int on)
{
    g_state_quiet = on != 0;
}

/* FORUM-63 (state63): the window made hidden for a restore (hw_create_window_ex, visible 0) shown as a visible start
 * shows it, and in front (the civ64 that started the restore allowed it: AllowSetForegroundWindow) */
void hw_state_reveal(void)
{
    if (g_hwnd == NULL || g_state_hidden == 0) {
        return;
    }
    (void)ShowWindow(g_hwnd, g_state_hidden == 2 ? SW_SHOWMAXIMIZED : SW_SHOW);
    g_last_max = g_state_hidden == 2;
    g_state_hidden = 0;
    (void)UpdateWindow(g_hwnd);
    (void)SetForegroundWindow(g_hwnd);
}

/* FORUM-63 (state63): the process ends for a restore's new one: as host_exit without the settings hook (civ64 saved
 * the settings before it started the new process, which may have written its own since) */
void hw_state_leave(int code)
{
    present_diag_log();
    stream_stop();
    wo_stop();
    (void)PlaySoundW(NULL, NULL, 0);
    close_files();
    ExitProcess((UINT)code);
}

/* Reset only our copy of the system menu: rebuilding cannot duplicate commands.
 * Standard window commands retain their native IDs, state and DefWindowProc path. */
static void add_menu(void)
{
    HMENU m;
    int n;
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    const UINT zoom_flags = MF_STRING | MF_GRAYED;
#else
    const UINT zoom_flags = MF_STRING;
#endif
    (void)GetSystemMenu(g_hwnd, TRUE);
    m = GetSystemMenu(g_hwnd, FALSE);
    if (m == NULL) return;
    (void)DeleteMenu(m, SC_CLOSE, MF_BYCOMMAND);
    n = GetMenuItemCount(m);
    if (n > 0 && (GetMenuState(m, (UINT)(n - 1), MF_BYPOSITION) & MF_SEPARATOR) != 0u)
        (void)DeleteMenu(m, (UINT)(n - 1), MF_BYPOSITION);
    (void)AppendMenuW(m, MF_STRING, SC_CIV_FULL, L"&Full screen\tAlt+Enter");
    (void)AppendMenuW(m, MF_SEPARATOR, 0u, NULL);
    /* "Options" and "About" end with U+2026, HM's ellipsis (F258; the DOS refusal's hint quotes it as 0x85) */
    (void)AppendMenuW(m, MF_STRING, SC_CIV_OPTIONS, L"&Options\u2026");
    if (g_custom.action != NULL) (void)AppendMenuW(m, MF_STRING, SC_CIV_KIT, L"Add screen to &mod kit");   /* MODERN-57 */
    state_menu_add(m);                         /* FORUM-63 (state63): Save State, Load State */
    (void)AppendMenuW(m, MF_SEPARATOR, 0u, NULL);
    (void)AppendMenuW(m, zoom_flags, SC_CIV_ZOOM_OUT, L"Zoom o&ut\tCtrl+Shift+Minus");
    (void)AppendMenuW(m, zoom_flags, SC_CIV_ZOOM_DEF, L"Normal &zoom\tCtrl+Shift+0, Home");
    (void)AppendMenuW(m, zoom_flags, SC_CIV_ZOOM_IN, L"Zoom &in\tCtrl+Shift+Plus");
    (void)AppendMenuW(m, MF_SEPARATOR, 0u, NULL);
    (void)AppendMenuW(m, MF_STRING, SC_CIV_ABOUT, L"&About\u2026");
    (void)AppendMenuW(m, MF_SEPARATOR, 0u, NULL);
    (void)AppendMenuW(m, MF_STRING, SC_CLOSE, g_exit_item);
    (void)SetMenuDefaultItem(m, SC_CLOSE, FALSE);
    hw_update_menu();
}

/* ---- the About box (the user's request of 2026-10-11, FIDELITY F108) ------------------------------
 * The system menu's "About..." (its last item until UX1; above Close).  Its lines are the user's; the link
 * opens the project's repository in the default browser (ShellExecuteW) when clicked; the licence is the MIT
 * licence of the port's own code, with the note that the original game is not part of it.  OPT-AUDIO-MT32-03 (the
 * user's decision of 2026-10-29: libmt32emu inside civ64.exe, its licence in the About box): then the third-party
 * notice and the GNU LGPL 2.1 as libmt32emu ships it (civ64.exe's RCDATA 3, win64/civ64.rc).  OPT-DISPLAY-SYS75: the
 * System 7 chrome's font, Chicago 12.1 (CC BY-SA 3.0, third_party/chicago), is credited before the LGPL. */
#define IDC_ABOUT_ICON 201
#define IDC_ABOUT_LINK 202
#define IDC_ABOUT_LICENSE 203
#define ABOUT_URL L"https://github.com/Buyukcaglar/Civ64"   /* extension PAU1: the user's Civ64 repository (was Civ1) */

static const wchar_t g_license[] =
    L"MIT License\r\n\r\n"
    L"Copyright (c) 2026 Onur BUYUKCAGLAR\r\n\r\n"
    L"Permission is hereby granted, free of charge, to any person obtaining a copy of this "
    L"software and associated documentation files (the \"Software\"), to deal in the Software "
    L"without restriction, including without limitation the rights to use, copy, modify, merge, "
    L"publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons "
    L"to whom the Software is furnished to do so, subject to the following conditions:\r\n\r\n"
    L"The above copyright notice and this permission notice shall be included in all copies or "
    L"substantial portions of the Software.\r\n\r\n"
    L"THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, "
    L"INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR "
    L"PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE "
    L"FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR "
    L"OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER "
    L"DEALINGS IN THE SOFTWARE.\r\n\r\n"
    L"The licence covers this port's own code (" HOST_CAPTIONW L"). Sid Meier's Civilization, its "
    L"program and its data belong to their owners; they are not part of this software, which "
    L"needs a copy of the original game to run.";

#define ABOUT_LGPL_RES 3                 /* OPT-AUDIO-MT32-03: RCDATA 3, libmt32emu's COPYING.LESSER.txt */

static const wchar_t g_third_party[] =
    L"\r\n\r\nThird-party software\r\n\r\n"
    L"The DOS MT-32 sound uses libmt32emu 2.8.3, a part of the Munt project (https://github.com/munt/munt), "
    L"compiled into this program unchanged.\r\n\r\n"
    L"Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Dean Beeler, Jerome Fisher\r\n"
    L"Copyright (C) 2011-2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev\r\n"
    L"Copyright (C) 2015-2022 Sergey V. Mikayev\r\n\r\n"
    L"libmt32emu is free software: you can redistribute it and/or modify it under the terms of the GNU Lesser "
    L"General Public License as published by the Free Software Foundation, either version 2.1 of the License, or "
    L"(at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY "
    L"WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the "
    L"GNU Lesser General Public License, at the end, for more details. libmt32emu emulates the Roland MT-32; it "
    L"is not endorsed by or affiliated with Roland Corporation.\r\n\r\n"
    L"libmt32emu incorporates a SHA-1 implementation (https://code.google.com/archive/p/smallsha1/), distributed "
    L"under the BSD 3-clause license:\r\n\r\n"
    L" Copyright (c) 2011, Micael Hildenborg\r\n"
    L" All rights reserved.\r\n"
    L"\r\n"
    L" Redistribution and use in source and binary forms, with or without\r\n"
    L" modification, are permitted provided that the following conditions are met:\r\n"
    L"    * Redistributions of source code must retain the above copyright\r\n"
    L"      notice, this list of conditions and the following disclaimer.\r\n"
    L"    * Redistributions in binary form must reproduce the above copyright\r\n"
    L"      notice, this list of conditions and the following disclaimer in the\r\n"
    L"      documentation and/or other materials provided with the distribution.\r\n"
    L"    * Neither the name of Micael Hildenborg nor the\r\n"
    L"      names of its contributors may be used to endorse or promote products\r\n"
    L"      derived from this software without specific prior written permission.\r\n"
    L"\r\n"
    L" THIS SOFTWARE IS PROVIDED BY Micael Hildenborg ''AS IS'' AND ANY\r\n"
    L" EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED\r\n"
    L" WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE\r\n"
    L" DISCLAIMED. IN NO EVENT SHALL Micael Hildenborg BE LIABLE FOR ANY\r\n"
    L" DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES\r\n"
    L" (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;\r\n"
    L" LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND\r\n"
    L" ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT\r\n"
    L" (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS\r\n"
    L" SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.\r\n\r\n"
    L"The Simulated Apple System 7 window style draws its text with a bitmap rendering of the FontStruction "
    L"\x201C" L"Chicago 12.1\x201D (https://fontstruct.com/fontstructions/show/2230457) by \x201C" L"kamekku14\x201D, "
    L"licensed under a Creative Commons Attribution Share Alike license (http://creativecommons.org/licenses/by-sa/"
    L"3.0/). \x201C" L"Chicago 12.1\x201D was originally cloned (copied) from the FontStruction \x201C" L"Chicago 12\x201D "
    L"(https://fontstruct.com/fontstructions/show/918536) by Damien Guard, which is licensed under a Creative Commons "
    L"Attribution Share Alike license (http://creativecommons.org/licenses/by-sa/3.0/). The rendering in this program "
    L"is licensed under the same license.\r\n\r\n";

/* the licence box's text: the port's licence, the notice and the LGPL with CRLF line ends */
static wchar_t g_about_text[sizeof g_license / sizeof g_license[0] + sizeof g_third_party / sizeof g_third_party[0] +
                            2u * 28000u];

static int g_about_dark;                 /* the About box's mode (F109) */
static HBRUSH g_about_bg;               /* its dark background */
static HBRUSH g_about_field;            /* the dark licence text's */

/* the About box in the preference's mode: its title bar, the licence's scroll bar and the button */
static void about_theme(HWND dlg)
{
    HWND c = GetDlgItem(dlg, IDC_ABOUT_LICENSE);
    g_about_dark = theme_wanted();
    theme_window(dlg, g_about_dark);
    if (c != NULL) {                           /* the licence's scroll bar */
        if (g_ux_window != NULL) {
            (void)g_ux_window(c, g_about_dark ? TRUE : FALSE);
        }
        (void)SetWindowTheme(c, g_about_dark ? L"DarkMode_Explorer" : NULL, NULL);
        (void)SendMessageW(c, WM_THEMECHANGED, 0u, 0);
    }
    if ((c = GetDlgItem(dlg, IDOK)) != NULL) {
        (void)InvalidateRect(c, NULL, TRUE);
    }
}

/* The OK button, owner-drawn: no theme of this Windows draws a dark push button (the user's report
 * of 2026-10-11: under DarkMode_Explorer and under Explorer with dark mode allowed it stayed light).
 * Light: the system's themed push button (PBS_DEFAULTED, PBS_PRESSED), else the classic one; dark:
 * a flat face with a lighter border, the accent's blue when it has the focus.  Extension UX1: the
 * exit warning's two buttons too (`dark` and `bg` its own; `defaulted` 0 draws PBS_NORMAL in light
 * mode for the button that is not the default). */
static void box_button(const DRAWITEMSTRUCT *di, int dark, HBRUSH bg, int defaulted)
{
    RECT r = di->rcItem;
    wchar_t text[32];
    int pressed = (di->itemState & ODS_SELECTED) != 0u;
    int focus = (di->itemState & ODS_FOCUS) != 0u;
    HFONT font = (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0u, 0);
    HGDIOBJ old = font != NULL ? SelectObject(di->hDC, font) : NULL;
    text[0] = L'\0';
    (void)GetWindowTextW(di->hwndItem, text, (int)(sizeof text / sizeof text[0]));
    if (dark) {
        HBRUSH face = CreateSolidBrush(pressed ? RGB(45, 45, 45) : RGB(60, 60, 60));
        HBRUSH edge = CreateSolidBrush(focus ? THEME_DARK_LINK : RGB(100, 100, 100));
        if (bg != NULL) {
            (void)FillRect(di->hDC, &r, bg);
        }
        if (face != NULL) {
            (void)FillRect(di->hDC, &r, face);
            (void)DeleteObject(face);
        }
        if (edge != NULL) {
            (void)FrameRect(di->hDC, &r, edge);
            (void)DeleteObject(edge);
        }
        (void)SetTextColor(di->hDC, THEME_DARK_TEXT);
    } else {
        HTHEME th = OpenThemeData(di->hwndItem, L"BUTTON");
        if (th != NULL) {
            (void)FillRect(di->hDC, &r, GetSysColorBrush(COLOR_BTNFACE));
            (void)DrawThemeBackground(th, di->hDC, BP_PUSHBUTTON,
                                      pressed ? PBS_PRESSED : (defaulted ? PBS_DEFAULTED : PBS_NORMAL), &r,
                                      NULL);
            (void)CloseThemeData(th);
        } else {
            (void)DrawFrameControl(di->hDC, &r, DFC_BUTTON, DFCS_BUTTONPUSH | (pressed ? DFCS_PUSHED : 0u));
        }
        (void)SetTextColor(di->hDC, GetSysColor(COLOR_BTNTEXT));
        if (focus && (di->itemState & ODS_NOFOCUSRECT) == 0u) {
            RECT f = r;
            (void)InflateRect(&f, -3, -3);
            (void)DrawFocusRect(di->hDC, &f);
        }
    }
    (void)SetBkMode(di->hDC, TRANSPARENT);
    if (pressed) {
        (void)OffsetRect(&r, 1, 1);
    }
    /* extension UX4: a label's mnemonic (Windows' own "&Yes") is underlined only while the keyboard cues show */
    (void)DrawTextW(di->hDC, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE |
                                               ((di->itemState & ODS_NOACCEL) != 0u ? DT_HIDEPREFIX : 0u));
    if (old != NULL) {
        (void)SelectObject(di->hDC, old);
    }
}

static void about_button(const DRAWITEMSTRUCT *di)
{
    box_button(di, g_about_dark, g_about_bg, 1);
}

/* g_about_text from g_license, g_third_party and RCDATA 3 of civ64.exe (ICO1's resource module in tests), its line
 * ends CRLF for the edit control and its page breaks (form feeds) left out; a sentence in the LGPL's place when the
 * resource is missing */
static const wchar_t *about_text(void)
{
    static const wchar_t missing[] =
        L"(The GNU Lesser General Public License, version 2.1, is missing from this program's resources.)";
    HMODULE m = g_icon_module != NULL ? g_icon_module : GetModuleHandleW(NULL);
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(ABOUT_LGPL_RES), MAKEINTRESOURCEW(10));   /* RT_RCDATA */
    HGLOBAL g = r != NULL ? LoadResource(m, r) : NULL;
    const char *t = g != NULL ? (const char *)LockResource(g) : NULL;
    DWORD n = t != NULL ? SizeofResource(m, r) : 0u;
    size_t cap = sizeof g_about_text / sizeof g_about_text[0];
    size_t k = wcslen(g_license);
    DWORD i;
    memcpy(g_about_text, g_license, k * sizeof(wchar_t));
    memcpy(g_about_text + k, g_third_party, wcslen(g_third_party) * sizeof(wchar_t));
    k += wcslen(g_third_party);
    if (n == 0u) {
        memcpy(g_about_text + k, missing, sizeof missing);
        return g_about_text;
    }
    for (i = 0u; i < n && k + 2u < cap; i++) {
        if (t[i] == '\f') {                   /* the licence's page breaks */
            continue;
        }
        if (t[i] == '\n' && (i == 0u || t[i - 1u] != '\r')) {
            g_about_text[k++] = L'\r';
        }
        g_about_text[k++] = (wchar_t)(unsigned char)t[i];
    }
    g_about_text[k] = L'\0';
    return g_about_text;
}

static INT_PTR CALLBACK about_proc(HWND dlg, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_INITDIALOG: {
        HICON icon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1));
        if (icon != NULL) {
            (void)SendDlgItemMessageW(dlg, IDC_ABOUT_ICON, STM_SETICON, (WPARAM)icon, 0);
        }
        (void)SetDlgItemTextW(dlg, IDC_ABOUT_LICENSE, about_text());   /* the edit's limit binds typing only */
        g_about_bg = CreateSolidBrush(THEME_DARK_BG);
        g_about_field = CreateSolidBrush(THEME_DARK_FIELD);
        about_theme(dlg);
        (void)SetFocus(GetDlgItem(dlg, IDOK));
        return FALSE;                          /* the focus was set */
    }
    case WM_DESTROY:
        if (g_about_bg != NULL) {
            (void)DeleteObject(g_about_bg);
            g_about_bg = NULL;
        }
        if (g_about_field != NULL) {
            (void)DeleteObject(g_about_field);
            g_about_field = NULL;
        }
        break;
    case WM_SETTINGCHANGE:
        if (theme_setting(l)) {
            about_theme(dlg);
            (void)RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        }
        break;
    case WM_DRAWITEM:
        if (w == IDOK) {
            about_button((const DRAWITEMSTRUCT *)l);
            return TRUE;
        }
        break;
    case WM_CTLCOLORDLG:
        if (g_about_dark && g_about_bg != NULL) {
            return (INT_PTR)g_about_bg;
        }
        break;
    case WM_CTLCOLORSTATIC: {
        int dark = g_about_dark && g_about_bg != NULL && g_about_field != NULL;
        if ((HWND)l == GetDlgItem(dlg, IDC_ABOUT_LINK)) {
            (void)SetTextColor((HDC)w, dark ? THEME_DARK_LINK : RGB(0, 0, 204));   /* a link's blue */
            (void)SetBkMode((HDC)w, TRANSPARENT);
            return (INT_PTR)(dark ? g_about_bg : GetSysColorBrush(COLOR_BTNFACE));
        }
        if (dark) {                            /* the labels, the icon and the read-only licence */
            int field = (HWND)l == GetDlgItem(dlg, IDC_ABOUT_LICENSE);
            (void)SetTextColor((HDC)w, THEME_DARK_TEXT);
            (void)SetBkColor((HDC)w, field ? THEME_DARK_FIELD : THEME_DARK_BG);
            return (INT_PTR)(field ? g_about_field : g_about_bg);
        }
        break;
    }
    case WM_SETCURSOR:
        if ((HWND)w == GetDlgItem(dlg, IDC_ABOUT_LINK)) {
            (void)SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32649)));   /* IDC_HAND */
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(w) == IDC_ABOUT_LINK && HIWORD(w) == STN_CLICKED) {
            (void)ShellExecuteW(dlg, L"open", ABOUT_URL, NULL, NULL, SW_SHOWNORMAL);
            return TRUE;
        }
        if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) {
            EndDialog(dlg, 1);
            return TRUE;
        }
        break;
    default:
        break;
    }
    return FALSE;
}

/* the About box's title (the user's requests of 2026-10-11, extension LP: "About Sid Meier's
 * Civilization x64 v1.0", then about 22:00 UTC "About Sid Meier's Civilization 64bit v1.0"; the version
 * is the one of win64/civ64.rc; 1.2 since WL3, release v1.2 of 2026-10-19; 1.2.1 since PAU1, the user's request of
 * 2026-10-22; 1.2.2 since V122, the user's request of 2026-10-23; 1.2.3 since DV, the user's request of 2026-10-23;
 * 1.2.4 since ZS, the user's request of 2026-10-24; 1.2.5 since ONE, the user's request of 2026-10-25;
 * 1.3 since MODERN-60, the user's request of 2026-11-14; 1.3.1 since FORUM-63, 2026-11-17; 1.3.2 since FORUM-67,
 * 2026-11-24; 1.3.3 since PERF-68 and KEYPAD-NAV, 2026-11-25; 1.3.4 since FB-134, 2026-11-25; 1.3.5 since F366, 2026-12-04;
 * 1.3.6 since ZF, 2026-12-31; 1.3.7 since FIX137, 2027-01-01) */
static const wchar_t g_about_title[] = L"About " HOST_CAPTIONW L" v1.3.7";

const wchar_t *hw_about_title(void)
{
    return g_about_title;
}

const wchar_t *hw_about_url(void)
{
    return ABOUT_URL;                          /* extension PAU1 */
}

const wchar_t *hw_about_license(void)
{
    return about_text();                       /* OPT-AUDIO-MT32-03: with the LGPL */
}

/* the About box, modal over the host window (the game waits meanwhile, as in the system menu) */
void hw_about(void)
{
    Tmpl t;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    if (g_quiet) {
        return;                                /* tests: no dialog */
    }
    memset(&t, 0, sizeof t);
    t_word(&t, LOWORD(style));
    t_word(&t, HIWORD(style));
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 7);                             /* items */
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 260);
    t_word(&t, 196);
    t_word(&t, 0);                             /* no menu */
    t_word(&t, 0);                             /* the dialog class */
    t_str(&t, g_about_title);
    t_word(&t, 9);
    t_str(&t, L"Segoe UI");
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_ICON, 10, 10, 21, 20, IDC_ABOUT_ICON, 0x0082, L"");
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_LEFT, 42, 10, 208, 9, 0xFFFF, 0x0082,
           L"64bit version by Onur BUYUKCAGLAR");
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_LEFT, 42, 21, 208, 9, 0xFFFF, 0x0082,
           L"with Anthropic Claude AI assistance");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | SS_LEFT | SS_NOTIFY, 42, 32, 208, 9,
           IDC_ABOUT_LINK, 0x0082, ABOUT_URL);
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_LEFT, 10, 48, 240, 9, 0xFFFF, 0x0082, L"Licenses:");
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY |
           ES_AUTOVSCROLL, 10, 59, 240, 108, IDC_ABOUT_LICENSE, 0x0081, L"");
    /* owner-drawn (about_button); Enter still chooses it: without a default push button the
     * dialog manager's default is IDOK */
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 200, 174, 50, 15, IDOK,
           0x0080, L"OK");
    g_host_box++;                              /* UX1: a close request meanwhile is ignored */
    hw_pause_begin();                          /* extension PAU1: the About box pauses the game */
    (void)DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, g_hwnd,
                                  about_proc, 0);
    hw_pause_end();
    g_host_box--;
}

/* ---- the host's exit (extension UX1; the user's direction of 2026-10-15 about 14:03 UTC) ---------
 * "Bring back close button to host application, make app respond and honor ALT+F4 and add 'Exit Sid
 * Meier's Civilization 64bit' to the end of the host context menu, this kind of abrupt exit shall
 * issue a warning dialog box if the player is in the actual game, that unsaved progress will be lost,
 * along with the Exit Anyway and Cancel buttons."  The decision is hw_exit_decide (pure); the
 * warning is a modal box over the host window like the About box (outside the virtual screen and
 * the observer; the game waits meanwhile), in the colour preference's mode (F109), with owner-drawn
 * buttons as the About box's OK.  Cancel is the default (Enter while it has the focus) and Escape's
 * answer; the focus starts on it; the default follows the focus (BN_SETFOCUS, as Windows moves a
 * dialog's default push button), so Enter answers the button that has the focus. */
#define IDC_EXIT_ICON 211
#define IDC_EXIT_TEXT 212
#define IDC_EXIT_ANYWAY 213

static const wchar_t g_exit_caption[] = HOST_CAPTIONW;
static const wchar_t g_exit_message[] =
    L"A game is in progress. If you exit now, any unsaved progress will be lost.";
static const wchar_t g_exit_anyway[] = L"Exit Anyway";
static const wchar_t g_exit_cancel[] = L"Cancel";

static int g_warn_dark;                  /* the warning's mode (F109) */
static HBRUSH g_warn_bg;                 /* its dark background */

int hw_exit_decide(int state, int request)
{
    if (request != HW_QUIT_SYSCOMMAND && request != HW_QUIT_ALT_F4 && request != HW_QUIT_WM_CLOSE) {
        return HW_EXIT_IGNORE;
    }
    switch (state) {
    case HW_IN_SETUP:
        return HW_EXIT_NOW;                    /* intro, title, Birth, setup: at once */
    case HW_IN_GAME:
        return HW_EXIT_ASK;                    /* the actual game: the warning first */
    default:
        return HW_EXIT_IGNORE;                 /* a host box is open, or an unknown state */
    }
}

int hw_exit_state(void)
{
    return g_host_box > 0 ? HW_IN_HOST_BOX : (g_in_game ? HW_IN_GAME : HW_IN_SETUP);
}

void hw_set_exit_answer(int exit_anyway)
{
    g_exit_answer = exit_anyway != 0;
}

uint32_t hw_exit_asks(void)
{
    return g_exit_asks;
}

const wchar_t *hw_exit_text(int part)
{
    switch (part) {
    case 0:
        return g_exit_caption;
    case 1:
        return g_exit_message;
    case 2:
        return g_exit_anyway;
    case 3:
        return g_exit_cancel;
    case 4:
        return g_exit_item;
    default:
        return NULL;
    }
}

/* the warning's buttons drawn again after the default moved */
static void warn_buttons(HWND dlg)
{
    HWND b = GetDlgItem(dlg, IDC_EXIT_ANYWAY);
    if (b != NULL) {
        (void)InvalidateRect(b, NULL, TRUE);
    }
    if ((b = GetDlgItem(dlg, IDCANCEL)) != NULL) {
        (void)InvalidateRect(b, NULL, TRUE);
    }
}

static INT_PTR CALLBACK warn_proc(HWND dlg, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_INITDIALOG: {
        HICON icon = LoadIconW(NULL, MAKEINTRESOURCEW(32515));   /* IDI_WARNING */
        if (icon != NULL) {
            (void)SendDlgItemMessageW(dlg, IDC_EXIT_ICON, STM_SETICON, (WPARAM)icon, 0);
        }
        g_warn_bg = CreateSolidBrush(THEME_DARK_BG);
        g_warn_dark = theme_wanted();
        theme_window(dlg, g_warn_dark);
        (void)SendMessageW(dlg, DM_SETDEFID, IDCANCEL, 0);
        (void)SetFocus(GetDlgItem(dlg, IDCANCEL));
        return FALSE;                          /* the focus was set */
    }
    case WM_DESTROY:
        if (g_warn_bg != NULL) {
            (void)DeleteObject(g_warn_bg);
            g_warn_bg = NULL;
        }
        break;
    case WM_SETTINGCHANGE:
        if (theme_setting(l)) {
            g_warn_dark = theme_wanted();
            theme_window(dlg, g_warn_dark);
            (void)RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        }
        break;
    case WM_DRAWITEM:
        if (w == IDC_EXIT_ANYWAY || w == IDCANCEL) {
            const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)l;
            LRESULT def = SendMessageW(dlg, DM_GETDEFID, 0u, 0);
            int id = HIWORD(def) == DC_HASDEFID ? (int)LOWORD(def) : IDCANCEL;
            box_button(di, g_warn_dark, g_warn_bg, (int)di->CtlID == id);
            return TRUE;
        }
        break;
    case WM_CTLCOLORDLG:
        if (g_warn_dark && g_warn_bg != NULL) {
            return (INT_PTR)g_warn_bg;
        }
        break;
    case WM_CTLCOLORSTATIC:
        if (g_warn_dark && g_warn_bg != NULL) {   /* the icon and the message */
            (void)SetTextColor((HDC)w, THEME_DARK_TEXT);
            (void)SetBkColor((HDC)w, THEME_DARK_BG);
            return (INT_PTR)g_warn_bg;
        }
        break;
    case WM_COMMAND:
        if ((LOWORD(w) == IDC_EXIT_ANYWAY || LOWORD(w) == IDCANCEL) && HIWORD(w) == BN_SETFOCUS) {
            (void)SendMessageW(dlg, DM_SETDEFID, LOWORD(w), 0);   /* the default follows the focus */
            warn_buttons(dlg);
            return TRUE;
        }
        if (HIWORD(w) == BN_CLICKED && (LOWORD(w) == IDC_EXIT_ANYWAY || LOWORD(w) == IDCANCEL)) {
            EndDialog(dlg, LOWORD(w));
            return TRUE;
        }
        break;
    default:
        break;
    }
    return FALSE;
}

/* the warning: 1 Exit Anyway, 0 Cancel (Escape, the close box, Alt+F4 on the box itself) */
static int exit_warning(void)
{
    Tmpl t;
    INT_PTR r;
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    g_exit_asks++;
    view_current();                            /* extension TLD: the warning over the current picture */
    if (g_quiet) {
        return g_exit_answer;                  /* tests: no dialog, the answer set for them */
    }
    memset(&t, 0, sizeof t);
    t_word(&t, LOWORD(style));
    t_word(&t, HIWORD(style));
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 4);                             /* items */
    t_word(&t, 0);
    t_word(&t, 0);
    t_word(&t, 232);
    t_word(&t, 66);
    t_word(&t, 0);                             /* no menu */
    t_word(&t, 0);                             /* the dialog class */
    t_str(&t, g_exit_caption);
    t_word(&t, 9);
    t_str(&t, L"Segoe UI");
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_ICON, 10, 10, 21, 20, IDC_EXIT_ICON, 0x0082, L"");
    t_item(&t, WS_CHILD | WS_VISIBLE | SS_LEFT, 40, 12, 182, 20, IDC_EXIT_TEXT, 0x0082, g_exit_message);
    /* owner-drawn (box_button) with BS_NOTIFY for the focus's BN_SETFOCUS */
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | BS_OWNERDRAW | BS_NOTIFY, 106, 42, 60, 15,
           IDC_EXIT_ANYWAY, 0x0080, g_exit_anyway);
    t_item(&t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_NOTIFY, 172, 42, 50, 15, IDCANCEL,
           0x0080, g_exit_cancel);
    g_host_box++;                              /* another close request meanwhile is ignored */
    hw_pause_begin();                          /* extension PAU1: the exit warning pauses the game */
    r = DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, g_hwnd, warn_proc, 0);
    hw_pause_end();
    g_host_box--;
    return r == IDC_EXIT_ANYWAY;
}

/* one close request (the close button and the Exit item through SC_CLOSE, Alt+F4, WM_CLOSE) */
static void exit_request(int request)
{
    int d = hw_exit_decide(hw_exit_state(), request);
    if (d == HW_EXIT_ASK && !exit_warning()) {
        return;                                /* Cancel: back to the game, nothing changed */
    }
    if (d == HW_EXIT_NOW || d == HW_EXIT_ASK) {
        host_exit(0);                          /* as the game's own end (F111): never returns */
    }
}

/* ---- extension UX4 (begin): the host's message boxes in the colour preference's mode ------------------------
 * The user's LP-5 remark of 2026-10-16 ("Passed, but relevant dialog boxes does not follow system theme i.e.
 * dark mode."): civ64's own message boxes (host_message, the overwrite question, civ64_locate.c's notes and
 * questions) are an in-memory dialog like UX1's exit warning, in the preference's mode (F109: the title bar,
 * a dark background and text, box_button's owner-drawn buttons; a change of the preference applies at once).
 * They keep what MessageBoxW gives: the caption and text (word-wrapped, no prefix, tabs expanded), the icon
 * of MB_ICONHAND, _QUESTION, _EXCLAMATION or _ASTERISK (and its sound), the buttons of MB_OK ..
 * MB_CANCELTRYCONTINUE with Windows' own labels (MB_GetString, English when it is missing), right-aligned,
 * MB_DEFBUTTONn as the default (the first button when the box has fewer), the answer IDOK .. IDCONTINUE,
 * Escape and the close box answering Cancel (OK in an MB_OK box; neither in MB_YESNO and
 * MB_ABORTRETRYIGNORE boxes, whose close box is grayed), the text's area above a band with the buttons (light:
 * the window and the dialog colours of the system; dark: RGB 32 and 43), centred in the work area of the
 * owner's monitor and modal over the owner (MB_TASKMODAL: the owner, which civ64 always gives when it has a
 * window).  The default follows the focus as in the warning.  Not kept: Ctrl+C copying the box's text.  Any
 * other flag, or a dialog that cannot be made, gives the system's MessageBoxW unchanged. */
#define IDC_BOX_ICON HW_BOX_ICON
#define IDC_BOX_TEXT HW_BOX_TEXT
#define BOX_MAX_BUTTONS 3

typedef struct BoxKind {
    int n;
    int ids[BOX_MAX_BUTTONS];
    int cancel;                         /* Escape's and the close box's answer; 0: neither */
} BoxKind;

static const BoxKind g_box_kinds[7] = {
    {1, {IDOK, 0, 0}, IDOK},                       /* MB_OK */
    {2, {IDOK, IDCANCEL, 0}, IDCANCEL},            /* MB_OKCANCEL */
    {3, {IDABORT, IDRETRY, IDIGNORE}, 0},          /* MB_ABORTRETRYIGNORE */
    {3, {IDYES, IDNO, IDCANCEL}, IDCANCEL},        /* MB_YESNOCANCEL */
    {2, {IDYES, IDNO, 0}, 0},                      /* MB_YESNO */
    {2, {IDRETRY, IDCANCEL, 0}, IDCANCEL},         /* MB_RETRYCANCEL */
    {3, {IDCANCEL, IDTRYAGAIN, IDCONTINUE}, IDCANCEL}   /* MB_CANCELTRYCONTINUE */
};

typedef struct Box {
    const wchar_t *text;
    const wchar_t *caption;
    const BoxKind *kind;
    int def;                            /* the default button's index */
    int icon_kind;                      /* (type & MB_ICONMASK) >> 4: 0 none, 1..4 */
    HICON icon;                         /* NULL: none */
    int icon_owned;                     /* made for this box (DestroyIcon) */
    int dark;
    HBRUSH bg;                          /* the dark background (the text's area) */
    HBRUSH band_bg;                     /* the dark button band's */
    int band;                           /* the button band's top (client y) */
    int modal;                          /* DialogBox (EndDialog), else a test's hidden modeless box */
    int answer;                         /* the modeless box's answer, 0 until answered */
} Box;

static int box_supported(unsigned type)
{
    unsigned icon = type & MB_ICONMASK;
    return (type & MB_TYPEMASK) <= MB_CANCELTRYCONTINUE && icon <= MB_ICONASTERISK &&
           (type & MB_DEFMASK) <= MB_DEFBUTTON4 &&
           (type & ~(unsigned)(MB_TYPEMASK | MB_ICONMASK | MB_DEFMASK | MB_TASKMODAL)) == 0u;
}

/* a button's label: Windows' own (MB_GetString, its index the answer less one), else English */
static const wchar_t *box_label(int id)
{
    typedef LPCWSTR(WINAPI * MbStringFn)(UINT);
    static MbStringFn fn;
    static int tried;
    const wchar_t *s = NULL;
    if (!tried) {
        HMODULE u = GetModuleHandleW(L"user32.dll");
        tried = 1;
        fn = u != NULL ? (MbStringFn)GetProcAddress(u, "MB_GetString") : NULL;
    }
    if (fn != NULL && id >= IDOK && id <= IDCONTINUE) {
        s = fn((UINT)(id - 1));
    }
    if (s != NULL && s[0] != L'\0' && wcslen(s) < 32u) {
        return s;
    }
    switch (id) {
    case IDOK:
        return L"OK";
    case IDCANCEL:
        return L"Cancel";
    case IDABORT:
        return L"&Abort";
    case IDRETRY:
        return L"&Retry";
    case IDIGNORE:
        return L"&Ignore";
    case IDYES:
        return L"&Yes";
    case IDNO:
        return L"&No";
    case IDTRYAGAIN:
        return L"&Try Again";
    default:
        return L"&Continue";
    }
}

static void box_init(Box *b, const wchar_t *text, const wchar_t *caption, unsigned type, int modal)
{
    memset(b, 0, sizeof *b);
    b->text = text != NULL ? text : L"";
    b->caption = caption != NULL ? caption : L"";
    b->kind = &g_box_kinds[type & MB_TYPEMASK];
    b->def = (int)((type & MB_DEFMASK) >> 8);
    if (b->def >= b->kind->n) {
        b->def = 0;
    }
    b->modal = modal;
    b->icon_kind = (int)((type & MB_ICONMASK) >> 4);
}

static void box_template(Tmpl *t, const Box *b)
{
    DWORD style = DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
    int i;
    memset(t, 0, sizeof *t);
    t_word(t, LOWORD(style));
    t_word(t, HIWORD(style));
    t_word(t, 0);
    t_word(t, 0);
    t_word(t, (WORD)(2 + b->kind->n));         /* items */
    t_word(t, 0);
    t_word(t, 0);
    t_word(t, 200);                            /* laid out again in WM_INITDIALOG (box_layout) */
    t_word(t, 60);
    t_word(t, 0);                              /* no menu */
    t_word(t, 0);                              /* the dialog class */
    t_str(t, L"");                             /* the caption, the text, the labels: WM_INITDIALOG */
    t_word(t, 9);
    t_str(t, L"Segoe UI");
    t_item(t, WS_CHILD | SS_ICON, 0, 0, 1, 1, IDC_BOX_ICON, 0x0082, L"");
    t_item(t, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, 0, 1, 1, IDC_BOX_TEXT, 0x0082,
           L"");
    for (i = 0; i < b->kind->n; i++) {         /* owner-drawn (box_button), BS_NOTIFY for BN_SETFOCUS */
        t_item(t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (i == 0 ? WS_GROUP : 0u) | BS_OWNERDRAW | BS_NOTIFY, 0, 0,
               1, 1, (WORD)b->kind->ids[i], 0x0080, L"");
    }
}

static int box_dlu(HWND dlg, int n, int vertical)
{
    RECT r;
    r.left = 0;
    r.top = 0;
    r.right = vertical ? 0 : n;
    r.bottom = vertical ? n : 0;
    (void)MapDialogRect(dlg, &r);
    return vertical ? r.bottom : r.right;
}

/* the text's width and height in the font selected into dc, at most `maxw` wide (words wrap, a word longer
 * than the line breaks) */
static void box_measure(HDC dc, const wchar_t *s, UINT fmt, int maxw, int *w, int *h)
{
    RECT r;
    r.left = 0;
    r.top = 0;
    r.right = maxw;
    r.bottom = 0;
    if (dc == NULL || DrawTextW(dc, s, -1, &r, DT_CALCRECT | fmt) == 0) {
        r.right = 0;
        r.bottom = 0;
    }
    *w = r.right - r.left;
    *h = r.bottom - r.top;
}

/* MessageBoxW's arrangement in this dialog's font (dialog units at its DPI): a 10-unit margin; the icon at the
 * top left with the text 8 units to its right (the text centred on a taller icon); below the text's area a band
 * with the buttons, at least 50 x 14 units, 6 apart, right-aligned, 7 units from the band's edges; at least as
 * wide as the caption; text lines at most 260 units (and three quarters of the work area) wide; then centred in
 * the work area */
static void box_layout(HWND dlg, Box *b)
{
    UINT dpi = GetDpiForWindow(dlg);
    int mx = box_dlu(dlg, 10, 0);
    int my = box_dlu(dlg, 10, 1);
    int bh = box_dlu(dlg, 14, 1);
    int bgap = box_dlu(dlg, 6, 0);
    int pad = box_dlu(dlg, 7, 1);              /* the band's padding above and below the buttons */
    int ip = b->icon != NULL ? GetSystemMetricsForDpi(SM_CXICON, dpi) : 0;
    int maxw = box_dlu(dlg, 260, 0);
    int bw[BOX_MAX_BUTTONS];
    int roww = 0;
    int capw = 0;
    int tw;
    int th;
    int tl;
    int ch;
    int cw;
    int i;
    int x;
    int ww;
    int wh;
    RECT wr;
    MONITORINFO mi;
    NONCLIENTMETRICSW ncm;
    HDC dc = GetDC(dlg);
    HFONT f = (HFONT)SendMessageW(dlg, WM_GETFONT, 0u, 0);
    HGDIOBJ old = dc != NULL && f != NULL ? SelectObject(dc, f) : NULL;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(dlg, MONITOR_DEFAULTTOPRIMARY), &mi)) {
        (void)SetRect(&mi.rcWork, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    }
    if (maxw > (mi.rcWork.right - mi.rcWork.left) * 3 / 4) {
        maxw = (mi.rcWork.right - mi.rcWork.left) * 3 / 4;
    }
    box_measure(dc, b->text, DT_WORDBREAK | DT_EXPANDTABS | DT_NOPREFIX | DT_EDITCONTROL, maxw, &tw, &th);
    for (i = 0; i < b->kind->n; i++) {
        int lw;
        int lh;
        box_measure(dc, box_label(b->kind->ids[i]), DT_SINGLELINE, 0, &lw, &lh);
        bw[i] = lw + box_dlu(dlg, 16, 0);
        if (bw[i] < box_dlu(dlg, 50, 0)) {
            bw[i] = box_dlu(dlg, 50, 0);
        }
        roww += bw[i] + (i > 0 ? bgap : 0);
    }
    ncm.cbSize = sizeof ncm;                   /* the caption, in the caption's font, with the close box */
    if (dc != NULL && SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0u, dpi)) {
        HFONT cf = CreateFontIndirectW(&ncm.lfCaptionFont);
        if (cf != NULL) {
            int lh;
            HGDIOBJ prev = SelectObject(dc, cf);
            box_measure(dc, b->caption, DT_SINGLELINE | DT_NOPREFIX, 0, &capw, &lh);
            (void)SelectObject(dc, prev);
            (void)DeleteObject(cf);
            capw += 2 * GetSystemMetricsForDpi(SM_CXSIZE, dpi) + mx;
        }
    }
    if (old != NULL) {
        (void)SelectObject(dc, old);
    }
    if (dc != NULL) {
        (void)ReleaseDC(dlg, dc);
    }
    tl = mx + (ip > 0 ? ip + box_dlu(dlg, 8, 0) : 0);
    ch = th > ip ? th : ip;
    cw = tl + tw + mx;
    if (cw < 2 * mx + roww) {
        cw = 2 * mx + roww;
    }
    if (cw < capw) {
        cw = capw;
    }
    if (ip > 0) {
        HWND ic = GetDlgItem(dlg, IDC_BOX_ICON);
        (void)SendMessageW(ic, STM_SETICON, (WPARAM)b->icon, 0);
        (void)SetWindowPos(ic, NULL, mx, my, ip, ip, SWP_NOZORDER | SWP_NOACTIVATE);
        (void)ShowWindow(ic, SW_SHOWNA);
    }
    (void)SetWindowPos(GetDlgItem(dlg, IDC_BOX_TEXT), NULL, tl, my + (th < ip ? (ip - th) / 2 : 0), tw, th,
                       SWP_NOZORDER | SWP_NOACTIVATE);
    x = cw - mx - roww;
    for (i = 0; i < b->kind->n; i++) {
        (void)SetWindowPos(GetDlgItem(dlg, b->kind->ids[i]), NULL, x, my + ch + my + pad, bw[i], bh,
                           SWP_NOZORDER | SWP_NOACTIVATE);
        x += bw[i] + bgap;
    }
    b->band = my + ch + my;
    (void)SetRect(&wr, 0, 0, cw, b->band + pad + bh + pad);
    (void)AdjustWindowRectExForDpi(&wr, (DWORD)GetWindowLongPtrW(dlg, GWL_STYLE), FALSE,
                                   (DWORD)GetWindowLongPtrW(dlg, GWL_EXSTYLE), dpi);
    ww = wr.right - wr.left;
    wh = wr.bottom - wr.top;
    x = mi.rcWork.right - mi.rcWork.left > ww ? (mi.rcWork.right - mi.rcWork.left - ww) / 2 : 0;
    i = mi.rcWork.bottom - mi.rcWork.top > wh ? (mi.rcWork.bottom - mi.rcWork.top - wh) / 2 : 0;
    (void)SetWindowPos(dlg, NULL, mi.rcWork.left + x, mi.rcWork.top + i, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
}

/* the box's mode now: its title bar, and its background, text and buttons drawn again */
static void box_theme(HWND dlg, Box *b, int redraw)
{
    b->dark = theme_wanted();
    theme_window(dlg, b->dark);
    if (redraw) {
        (void)RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}

static void box_answer(HWND dlg, Box *b, int id)
{
    if (b->modal) {
        EndDialog(dlg, id);
    } else {
        b->answer = id;
    }
}

static INT_PTR CALLBACK box_proc(HWND dlg, UINT msg, WPARAM w, LPARAM l)
{
    Box *b = (Box *)GetWindowLongPtrW(dlg, DWLP_USER);
    switch (msg) {
    case WM_INITDIALOG: {
        int i;
        b = (Box *)l;
        SetWindowLongPtrW(dlg, DWLP_USER, (LONG_PTR)b);
        if (b->icon_kind > 0) {                /* IDI_HAND, _QUESTION, _EXCLAMATION, _ASTERISK at the DPI */
            UINT dpi = GetDpiForWindow(dlg);
            int px = GetSystemMetricsForDpi(SM_CXICON, dpi);
            b->icon = (HICON)LoadImageW(NULL, MAKEINTRESOURCEW(32512 + b->icon_kind), IMAGE_ICON, px, px, 0u);
            b->icon_owned = b->icon != NULL;
            if (b->icon == NULL) {
                b->icon = LoadIconW(NULL, MAKEINTRESOURCEW(32512 + b->icon_kind));
            }
        }
        (void)SetWindowTextW(dlg, b->caption);
        (void)SetDlgItemTextW(dlg, IDC_BOX_TEXT, b->text);
        for (i = 0; i < b->kind->n; i++) {
            (void)SetDlgItemTextW(dlg, b->kind->ids[i], box_label(b->kind->ids[i]));
        }
        if (b->kind->cancel == 0) {            /* no Cancel answer: the close box is grayed */
            (void)EnableMenuItem(GetSystemMenu(dlg, FALSE), SC_CLOSE, MF_BYCOMMAND | MF_GRAYED);
        }
        b->bg = CreateSolidBrush(THEME_DARK_BG);
        b->band_bg = CreateSolidBrush(THEME_DARK_FIELD);
        box_theme(dlg, b, 0);
        box_layout(dlg, b);
        (void)SendMessageW(dlg, DM_SETDEFID, (WPARAM)b->kind->ids[b->def], 0);
        (void)SetFocus(GetDlgItem(dlg, b->kind->ids[b->def]));
        return FALSE;                          /* the focus was set */
    }
    case WM_DESTROY:
        if (b != NULL) {
            if (b->bg != NULL) {
                (void)DeleteObject(b->bg);
                b->bg = NULL;
            }
            if (b->band_bg != NULL) {
                (void)DeleteObject(b->band_bg);
                b->band_bg = NULL;
            }
            if (b->icon_owned && b->icon != NULL) {
                (void)DestroyIcon(b->icon);
            }
            b->icon = NULL;
            b->icon_owned = 0;
        }
        break;
    case WM_SETTINGCHANGE:
        if (b != NULL && theme_setting(l)) {
            box_theme(dlg, b, 1);
        }
        break;
    case WM_DRAWITEM:
        if (b != NULL && w != IDC_BOX_ICON && w != IDC_BOX_TEXT) {
            const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)l;
            LRESULT def = SendMessageW(dlg, DM_GETDEFID, 0u, 0);
            int id = HIWORD(def) == DC_HASDEFID ? (int)LOWORD(def) : b->kind->ids[b->def];
            box_button(di, b->dark, b->band_bg, (int)di->CtlID == id);
            return TRUE;
        }
        break;
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:                    /* the text's area: the background, the icon and the text */
        if (b != NULL && b->dark && b->bg != NULL) {
            (void)SetTextColor((HDC)w, THEME_DARK_TEXT);
            (void)SetBkColor((HDC)w, THEME_DARK_BG);
            return (INT_PTR)b->bg;
        }
        if (b != NULL && !b->dark) {
            (void)SetTextColor((HDC)w, GetSysColor(COLOR_WINDOWTEXT));
            (void)SetBkColor((HDC)w, GetSysColor(COLOR_WINDOW));
            return (INT_PTR)GetSysColorBrush(COLOR_WINDOW);
        }
        break;
    case WM_PAINT:                             /* the button band below the text's area */
        if (b != NULL) {
            PAINTSTRUCT ps;
            RECT cr;
            HDC dc = BeginPaint(dlg, &ps);
            if (dc != NULL && GetClientRect(dlg, &cr)) {
                cr.top = b->band;
                (void)FillRect(dc, &cr,
                               b->dark && b->band_bg != NULL ? b->band_bg : GetSysColorBrush(COLOR_BTNFACE));
            }
            (void)EndPaint(dlg, &ps);
            return TRUE;
        }
        break;
    case WM_COMMAND: {
        int id = (int)LOWORD(w);
        int i;
        if (b == NULL) {
            break;
        }
        for (i = 0; i < b->kind->n; i++) {
            if (id == b->kind->ids[i]) {
                break;
            }
        }
        if (i < b->kind->n && HIWORD(w) == BN_SETFOCUS) {
            int j;
            (void)SendMessageW(dlg, DM_SETDEFID, (WPARAM)id, 0);   /* the default follows the focus */
            for (j = 0; j < b->kind->n; j++) {
                (void)InvalidateRect(GetDlgItem(dlg, b->kind->ids[j]), NULL, TRUE);
            }
            return TRUE;
        }
        if (HIWORD(w) != BN_CLICKED) {
            break;
        }
        if (i < b->kind->n) {
            box_answer(dlg, b, id);            /* a button, Enter on the default, its mnemonic */
            return TRUE;
        }
        if (id == IDCANCEL && b->kind->cancel != 0) {
            box_answer(dlg, b, b->kind->cancel);   /* Escape, the close box: OK in an MB_OK box */
            return TRUE;
        }
        return TRUE;                           /* neither (MB_YESNO, MB_ABORTRETRYIGNORE): nothing */
    }
    default:
        break;
    }
    return FALSE;
}

int hw_message_box(void *owner, const wchar_t *text, const wchar_t *caption, unsigned type)
{
    Box b;
    Tmpl t;
    INT_PTR r;
    const wchar_t *tx = text != NULL ? text : L"";
    const wchar_t *cp = caption != NULL ? caption : L"";
    if (!box_supported(type)) {
        return MessageBoxW((HWND)owner, tx, cp, type);
    }
    box_init(&b, tx, cp, type, 1);
    if (g_quiet) {                             /* tests: no dialog, the default answer */
        g_messages++;
        fprintf(stderr, "[box] %ls: %ls\n", cp, tx);
        return b.kind->ids[b.def];
    }
    if (g_hwnd == NULL) {
        theme_apply(0);                        /* before the host window: the menus' mode (F109) */
    }
    box_template(&t, &b);
    if ((type & MB_ICONMASK) != 0u) {
        (void)MessageBeep(type & MB_ICONMASK); /* the icon's sound, as MessageBoxW */
    }
    r = DialogBoxIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, (HWND)owner, box_proc,
                                (LPARAM)&b);
    if (r <= 0) {
        return MessageBoxW((HWND)owner, tx, cp, type);   /* the dialog could not be made */
    }
    return (int)r;
}

void *hw_box_open(const wchar_t *text, const wchar_t *caption, unsigned type)
{
    Box *b;
    Tmpl t;
    HWND d;
    if (!box_supported(type) || (b = (Box *)malloc(sizeof *b)) == NULL) {
        return NULL;
    }
    box_init(b, text, caption, type, 0);
    box_template(&t, b);
    d = CreateDialogIndirectParamW(GetModuleHandleW(NULL), (LPCDLGTEMPLATEW)t.buf, NULL, box_proc, (LPARAM)b);
    if (d == NULL) {
        free(b);
    }
    return d;
}

int hw_box_answer(void *box)
{
    const Box *b = box != NULL ? (const Box *)GetWindowLongPtrW((HWND)box, DWLP_USER) : NULL;
    return b != NULL ? b->answer : 0;
}

void hw_box_close(void *box)
{
    Box *b;
    if (box == NULL) {
        return;
    }
    b = (Box *)GetWindowLongPtrW((HWND)box, DWLP_USER);
    (void)DestroyWindow((HWND)box);
    free(b);
}
/* ---- extension UX4 (end) ------------------------------------------------------------------------------------- */

void hw_set_presentation(int policy, int filter, int aspect)
{
    present_set_options(policy, filter, aspect);
    refresh_cursor();
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
    hw_update_menu();
}

void hw_set_settings_hook(void (*fn)(void))
{
    g_settings_hook = fn;
}

/* OPT-STATE-003: the settings hook's last save (host_win32.h) */
static int g_settings_saved;

void hw_set_settings_saved(int state)
{
    g_settings_saved = state == HW_SETTINGS_UNSAVED || state == HW_SETTINGS_NO_FILE ? state : HW_SETTINGS_SAVED;
}

int hw_settings_saved(void)
{
    return g_settings_saved;
}

#include "game_windows.inc"              /* OPT-DISPLAY-NATIVE-WINDOWS-02/03 */

/* ---- extension WL (begin; host_win32.h) ---- */
/* what this build can show at all (the native windows not withdrawn) */
static unsigned display_caps_built(void);

static unsigned display_caps(void)
{
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    return PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_MENU;   /* no query, no canvas: Windowed only; the others need neither */
#else
    /* OPT-DISPLAY-NATIVE-WINDOWS-06: OS native windows in every observer build (the query reads the windows), until
       the bridge fails in this run (then until the player chooses them again: display_choose_native) */
    return PDISPLAY_CAN_WINDOWLESS | PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_MENU |
           (g_gw_withdrawn ? 0u : PDISPLAY_CAN_NATIVE);
#endif
}

static unsigned display_caps_built(void)
{
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    return PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_MENU;
#else
    return PDISPLAY_CAN_WINDOWLESS | PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_MENU | PDISPLAY_CAN_NATIVE;
#endif
}

/* MODERN-41: the OS native windows are shown in windowed play only. The subtype stays remembered (and in effect, the
 * Options' row) while windowless play shows, but its windows and the map window's fill (NW-08) are not published:
 * windowless play arranges the game screen itself, and the fill, admitted whenever the canvas briefly did not show
 * (wl.c shows_for: the screen of before), resized the game screen again, about once a second (the user's video of
 * 2026-11-07, docs/modern-performance.md 20) */
static int native_shown(const PDisplayAxes *a)
{
    return a->subtype == PDISPLAY_NATIVE && a->style != PDISPLAY_WINDOWLESS;
}

/* OPT-DISPLAY-NATIVE-WINDOWS-02: the native windows' class is staged before they are published; refused, nothing
 * shown changes */
static int display_prepare(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    if (native_shown(to) && !native_shown(from)) {
        return gw_prepare();
    }
    return 0;
}

/* the host windows of the native subtype go after the stage shows every window again */
static void display_retire(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    if (native_shown(from) && !native_shown(to)) {
        gw_retire_all();
    }
}

/* OPT-DISPLAY-MODEL-02: the presentation's part of a transition. Windowless play needs nothing staged (its canvas is
 * read at the next tick), so there is no prepare; publish switches the play style; nothing to retire. */
static void display_publish(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    if (from->style != to->style) {
        (void)present_set_windowless(to->style == PDISPLAY_WINDOWLESS);
        refresh_cursor();
        if (g_hwnd != NULL) {
            (void)InvalidateRect(g_hwnd, NULL, FALSE);
        }
        hw_update_menu();
    }
    if (from->menu != to->menu) {
        game_menu_sync();                      /* OPT-DISPLAY-NATIVE-MENU: asked of w16, shown when it applies it */
    }
    if (from->subtype != to->subtype) {
        w16_skin_want(to->subtype == PDISPLAY_SYSTEM75);   /* OPT-DISPLAY-SYS75: applied at the game's next peek */
    }
    if (native_shown(from) != native_shown(to)) {
        gw_publish(native_shown(to));          /* OPT-DISPLAY-NATIVE-WINDOWS: made at the next show (MODERN-41) */
    }
}

static const PDisplayOps g_display_ops = {display_prepare, display_publish, display_retire, NULL};

void hw_set_display(const PDisplayAxes *intent, int unknown)
{
    w16_native_menu_track_fn = game_menu_track;   /* OPT-DISPLAY-NATIVE-MENU */
    w16_native_menu_key_fn = game_menu_key;
    PDisplayAxes want = *intent;
    g_display_unknown = unknown;
    {
        static int dev_once;
        if (gw_dev() && !dev_once) {
            want.subtype = PDISPLAY_NATIVE;    /* OPT-DISPLAY-NATIVE-WINDOWS: the developer switch: the run's first choice */
            dev_once = 1;
        }
    }
    pdisplay_init(&g_display, &want, display_caps());
    if (g_display.effective.subtype == PDISPLAY_NATIVE && gw_prepare() != 0) {
        (void)pdisplay_withdraw(&g_display, PDISPLAY_CAN_NATIVE, NULL);   /* no class: Windows 3.1, as a fallback */
        g_gw_withdrawn = 1;
    }
    (void)present_set_windowless(g_display.effective.style == PDISPLAY_WINDOWLESS);
    w16_skin_want(g_display.effective.subtype == PDISPLAY_SYSTEM75);   /* OPT-DISPLAY-SYS75 */
    if (!native_shown(&g_display.effective)) {
        gw_retire_all();
    }
    gw_publish(native_shown(&g_display.effective));   /* MODERN-41: windowed play only */
    game_menu_sync();
    refresh_cursor();
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
    hw_update_menu();
}

int hw_display_unknown(void)
{
    return g_display_unknown;
}

int hw_display(PDisplayAxes *intent, PDisplayAxes *effective)
{
    if (intent != NULL) {
        *intent = g_display.intent;
    }
    if (effective != NULL) {
        *effective = g_display.effective;
    }
    return g_display.has_pending;
}

void hw_set_subtype_hook(void (*fn)(int subtype))
{
    g_subtype_hook = fn;
}

void hw_set_native_menu_hook(void (*fn)(int on))
{
    g_native_menu_hook = fn;
}

int hw_set_windowless(int on)
{
    PDisplayAxes want = g_display.intent;
    want.style = on ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
    hw_set_display(&want, g_display_unknown & ~PDISPLAY_BAD_STYLE);
    return present_windowless() == (on != 0);
}

/* the hooks of each axis whose intent changed since before, then the settings hook */
static void display_hooks(const PDisplayAxes *before)
{
    if (g_display.intent.style != before->style) {
        g_display_unknown &= ~PDISPLAY_BAD_STYLE;   /* written now: the value not understood is replaced */
        if (g_windowless_hook != NULL) {
            g_windowless_hook(g_display.intent.style == PDISPLAY_WINDOWLESS);
        }
    }
    if (g_display.intent.subtype != before->subtype) {
        g_display_unknown &= ~PDISPLAY_BAD_SUBTYPE;
        if (g_subtype_hook != NULL) {
            g_subtype_hook(g_display.intent.subtype);
        }
    }
    if (g_display.intent.menu != before->menu) {
        g_display_unknown &= ~PDISPLAY_BAD_MENU;
        if (g_native_menu_hook != NULL) {
            g_native_menu_hook(g_display.intent.menu);
        }
    }
    if (!pdisplay_equal(&g_display.intent, before) && g_settings_hook != NULL) {
        g_settings_hook();
    }
}

/* the player's choice of the play style or subtype (the command 0x1110, the Options rows): one transition, waiting
 * while the emulated capture is held; then the hooks. 0 when refused (nothing changed, no hook). */
static int display_choose(const PDisplayAxes *want)
{
    PDisplayAxes before = g_display.intent;
    if (pdisplay_request(&g_display, want, present_display_busy(), &g_display_ops) == PDISPLAY_REFUSED) {
        return 0;
    }
    display_hooks(&before);
    return 1;
}

/* OPT-DISPLAY-NATIVE-WINDOWS-06: the player chooses OS native windows (the Options row): Windowed with the native
 * subtype; after a fallback in this run the subtype is admitted again first (a retry: the class prepared anew, the
 * windows made at the next show; a new failure falls back again). 0 when refused. */
static int display_choose_native(void)
{
    PDisplayAxes want;
    if (!(display_caps_built() & PDISPLAY_CAN_NATIVE)) {
        return 0;                              /* not in this build */
    }
    if (g_gw_withdrawn) {
        g_gw_withdrawn = 0;
        g_gw_failure = HW_GW_FAIL_NONE;
        (void)pdisplay_admit(&g_display, PDISPLAY_CAN_NATIVE);
        g_gw_stats.retries++;
    }
    (void)hw_display(&want, NULL);
    want.style = PDISPLAY_WINDOWED;
    want.subtype = PDISPLAY_NATIVE;
    if (!display_choose(&want)) {
        return 0;
    }
    if (g_display.effective.subtype != PDISPLAY_NATIVE && g_gw_failure != HW_GW_FAIL_NONE) {
        g_gw_withdrawn = 1;                    /* prepared and refused (no class): withdrawn again */
    }
    return 1;
}

int hw_native_windows_choose(void)
{
    return display_choose_native();
}

/* the Options row's state: HW_GW_ROW_* */
int hw_native_windows_row(void)
{
    if (!(display_caps_built() & PDISPLAY_CAN_NATIVE)) {
        return HW_GW_ROW_NOT_BUILT;
    }
    if (g_gw_withdrawn) {
        return HW_GW_ROW_FELL_BACK;
    }
    /* NW-10: no HW_GW_ROW_PROFILE any more: the Amiga and Atari ST graphics show their panels as host windows */
    if (native_shown(&g_display.effective) && g_gw_admit > PNWIN_ADMITTED) {
        return HW_GW_ROW_ELSEWHERE;
    }
    return HW_GW_ROW_READY;
}

/* a waiting change at a host poll; refused there, the intent of before the request is back and is saved again */
static void display_boundary(void)
{
    PDisplayAxes before = g_display.intent;
    if (gw_take_failure()) {
        /* OPT-DISPLAY-NATIVE-WINDOWS-02: the bridge failed (hw_native_windows_failure): Simulated Windows 3.1 now, the
         * intent kept (no hook: nothing the player chose changed) */
        (void)pdisplay_withdraw(&g_display, PDISPLAY_CAN_NATIVE, &g_display_ops);
        g_gw_withdrawn = 1;                    /* 06: until the player chooses them again */
        hw_update_menu();
    }
    if (g_display.has_pending &&
        pdisplay_boundary(&g_display, present_display_busy(), &g_display_ops) == PDISPLAY_REFUSED) {
        display_hooks(&before);
    }
}

/* ---- OPT-DISPLAY-NATIVE-MENU (docs/native-menu-record.md): the OS native game menu ----
 * The window's menu bar shows the game's menus (w16's model: host.h w16_native_menu) while the native menu is on and
 * the Windows graphics show; the DOS, Amiga and Atari ST graphics draw their own menus from the same model, so
 * then w16 shows its bars again. Built again whenever the model changes (its generation), before each pump, so that
 * a menu the player opens is the model's now (the game does not run while the host pumps). The menu's loop runs
 * where w16's own would, inside the game's DefWindowProc (w16_native_menu_track_fn): from the game's keyboard after
 * its accelerators, and from a click on the bar, which goes to the game first as WM_SYSCOMMAND SC_MOUSEMENU. While
 * it runs, a timer steps the game's due messages (w16_native_menu_idle: its timers and paints, as w16's menu loop
 * dispatches them) and the game's time goes on: no PAU1 pause, which stays the window menu's. The chosen command
 * goes back to w16, which posts it as its own menu does (WM_COMMAND, lParam 0).
 * With OS native windows in effect and shown (NW-14, docs/native-windows-record.md 13) the menu is attached to the host
 * window of the Win16 window that owns it (the CIVILIZATION window, as in Windows 3.1) instead of the stage
 * (gw_menu_target): the same menu, the same model and the same loop, run on that window; the stage has no menu bar
 * then. While that host window is not made yet (the next show makes it) the menu waits unattached; when it goes, the
 * menu is taken off it first (DestroyWindow would destroy it) and attached again at the next sync. */
#define GAME_MENU_TIMER 0x4E4Du                /* the timer of the game's steps during the loop */
#define GAME_MENU_STEP_MS 15u
static uint16_t g_game_menu_owner;            /* the w16 window and generation built from last (or refused) */
static uint32_t g_game_menu_gen;
static int g_game_menu_adopted;                /* tests: a menu given by hw_native_menu_adopt, not built from w16 */
static POINT g_game_menu_click;                /* the click on the bar (screen), for the loop opened by it */
static uint16_t g_game_menu_sent;              /* a command the loop sent instead of posting (0: none) */
static uint32_t g_game_menu_steps;             /* the game's steps during the loops (tests) */

/* a w16 menu as a native one: its items in order, popups below (at most four levels), the Win16 flags kept (their
 * values are Win32's: grayed, disabled, checked, breaks, the right-hand Help); NULL when Windows refuses a part */
static HMENU game_menu_make(uint16_t hmenu, int depth)
{
    HMENU m = depth == 0 ? CreateMenu() : CreatePopupMenu();
    int pos;
    if (m == NULL) {
        return NULL;
    }
    for (pos = 0;; pos++) {
        uint16_t flags = 0u;
        uint16_t id = 0u;
        char text[80];
        wchar_t wide[80];
        UINT f;
        if (!w16_native_menu_item(hmenu, pos, &flags, &id, text, (int)sizeof text)) {
            break;
        }
        if ((flags & MF_SEPARATOR) != 0u) {
            if (!AppendMenuW(m, MF_SEPARATOR, 0u, NULL)) {
                break;
            }
            continue;
        }
        if (MultiByteToWideChar(1252, 0, text, -1, wide, (int)(sizeof wide / sizeof wide[0])) == 0) {
            wide[0] = L'\0';
        }
        f = MF_STRING | (flags & (MF_GRAYED | MF_DISABLED | MF_CHECKED | MF_MENUBARBREAK | MF_MENUBREAK | MF_HELP));
        if ((flags & MF_POPUP) != 0u) {
            HMENU sub = depth < 3 ? game_menu_make(id, depth + 1) : NULL;
            if (sub == NULL || !AppendMenuW(m, f | MF_POPUP, (UINT_PTR)sub, wide)) {
                if (sub != NULL) {
                    (void)DestroyMenu(sub);
                }
                (void)DestroyMenu(m);
                return NULL;
            }
        } else if (!AppendMenuW(m, f, (UINT_PTR)id, wide)) {
            (void)DestroyMenu(m);
            return NULL;
        }
    }
    return m;
}

/* NW-14: the menu taken off the window it is attached to (it stays made) */
static void game_menu_detach(void)
{
    HWND h = g_game_menu_wnd;
    g_game_menu_wnd = NULL;
    if (h != NULL && g_game_menu != NULL && GetMenu(h) == g_game_menu) {   /* a window gone has no menu */
        (void)SetMenu(h, NULL);
        if (h != g_hwnd) {
            gw_menu_changed(h, 0);             /* the host window's frame without the bar */
        } else {
            gw_keep_drop(&g_gw_keep_menu);     /* NW-08: the stage shrinks by the bar it grew by */
        }
    }
}

/* NW-14: the menu attached to window `to` (the stage, a host window, or NULL: none yet); a refusal leaves it
 * unattached, tried again at the next sync */
static void game_menu_attach(HWND to)
{
    if (g_game_menu == NULL || (g_game_menu_wnd == to && (to == NULL || GetMenu(to) == g_game_menu))) {
        return;
    }
    game_menu_detach();
    {
        RECT c0;
        int keep = to != NULL && to == g_hwnd && gw_shown() && GetClientRect(to, &c0);
        if (to != NULL && SetMenu(to, g_game_menu)) {
            g_game_menu_wnd = to;
            if (to != g_hwnd) {
                gw_menu_changed(to, 1);        /* the host window placed again with the bar above its client */
            } else if (keep) {
                gw_keep_add(&g_gw_keep_menu, &c0);   /* NW-08: the map window's bar: the stage's client kept */
            }
        }
    }
}

static void game_menu_drop(void)
{
    g_game_menu_hold = 0u;
    if (g_game_menu != NULL) {
        game_menu_detach();
        (void)DestroyMenu(g_game_menu);
        g_game_menu = NULL;
    }
    g_game_menu_wnd = NULL;
}

/* the native menu as the model has it now: asked of w16 (applied at the game's next PeekMessage), then attached,
 * built again or removed; a refused build keeps the menu before (tried again at the next change); NW-14: on the window
 * gw_menu_target gives (the stage, or with native windows shown the owner's host window) */
static void game_menu_sync(void)
{
    uint16_t hmenu = 0u;
    uint32_t gen = 0u;
    uint16_t owner;
    HWND to;
    HMENU m;
    if (g_game_menu_tracking) {
        return;                                /* the menu shown is the loop's until it ends */
    }
    if (g_game_menu_adopted) {
        game_menu_attach(g_hwnd != NULL ? gw_menu_target(g_game_menu_owner) : NULL);   /* tests: placed only */
        return;
    }
    /* NW-08: with the native windows shown the stage is the map window, whose menu is native as its frame is */
    /* NW-09: the native windows show under every graphics style whose play screen lies on the core's (pnwin_admit),
     * so the map window's menu is the stage's native menu there too (its bar lies outside the filled screen) */
    w16_native_menu_want((g_display.effective.menu && present_profile_visible() == PRESENT_PROFILE_WINDOWS) ||
                         gw_shown());
    owner = w16_native_menu(&hmenu, &gen);
    if (owner == 0u || g_hwnd == NULL) {
        game_menu_drop();
        g_game_menu_owner = 0u;
        return;
    }
    to = gw_menu_target(owner);
    if (g_game_menu_owner != owner || g_game_menu_gen != gen) {
        g_game_menu_owner = owner;
        g_game_menu_gen = gen;
        m = game_menu_make(hmenu, 0);
        if (m != NULL) {
            if (to != NULL && to == g_game_menu_wnd && g_game_menu != NULL) {
                /* the same window: the new menu attached before the old one is destroyed */
                if (!SetMenu(to, m)) {
                    (void)DestroyMenu(m);
                } else {
                    (void)DestroyMenu(g_game_menu);
                    g_game_menu = m;
                    if (to != g_hwnd) {
                        gw_menu_changed(to, 1);   /* the bar's height may have changed */
                    }
                }
            } else {
                if (g_game_menu != NULL) {
                    game_menu_detach();
                    (void)DestroyMenu(g_game_menu);
                }
                g_game_menu = m;
            }
        }
    }
    game_menu_attach(to);
}

/* MODERN-35 (host_layout_pending): the bar game_menu_sync gives the stage at the pump's next step is not on it yet:
 * the menu w16 shows natively (its want applied) goes to the stage (the map window's, NW-08, or the native menu
 * option's) and is not attached there. When it comes the stage's client shrinks by the bar, and the game's screen
 * follows that (F110). A refused build (the same owner and generation, no menu) brings no bar */
static int game_menu_pending(void)
{
    uint16_t hmenu = 0u;
    uint32_t gen = 0u;
    uint16_t owner;
    if (g_hwnd == NULL || g_game_menu_tracking || g_game_menu_adopted) {
        return 0;
    }
    owner = w16_native_menu(&hmenu, &gen);
    if (owner == 0u || gw_menu_target(owner) != g_hwnd) {
        return 0;                              /* none, or a host window's own (its frame placed around its client) */
    }
    if (g_game_menu == NULL) {
        return g_game_menu_owner != owner || g_game_menu_gen != gen;
    }
    return g_game_menu_wnd != g_hwnd || GetMenu(g_hwnd) != g_game_menu;
}

/* tests (host_win32.h): a native menu m taken as the game menu of Win16 window `owner`, placed as game_menu_sync
 * places the model's (NULL: dropped, the model's again) */
void hw_native_menu_adopt(void *m, uint16_t owner)
{
    game_menu_drop();
    g_game_menu_adopted = m != NULL;
    g_game_menu_owner = m != NULL ? owner : 0u;
    g_game_menu_gen = 0u;
    if (m != NULL) {
        g_game_menu = (HMENU)m;
        game_menu_sync();
    }
}

/* w16's track function (host.h w16_native_menu_track_fn): Windows' menu loop on the window's bar, from the keyboard
 * (SC_KEYMENU with the character, as Windows itself starts it) or from the click that opened it; the command chosen
 * (Windows posts it, or sends it: both are taken), 0 none. NW-14: on the window that holds the menu (the stage or the
 * owner's host window); the timer stays the stage's (the loop dispatches the thread's timers).  Windows' loop follows
 * the active window, not the one it is started on (with the stage active it opened the stage's window menu from the
 * keyboard and nothing from a click: the record's experiment), so a host window is lent the activation for the loop:
 * the host windows put back in w16's order at once (activation raises it), the stage's caption kept active and its
 * focus loss not the game's (the loop has the keys, as on the stage; an Alt held would be taken for Alt+Tab), the
 * stage active again after it; a focus gone elsewhere meanwhile is the game's focus loss then */
static uint16_t game_menu_track(int by_mouse, int ch)
{
    MSG m;
    uint16_t chosen = 0u;
    HWND mw = g_game_menu_wnd;
    if (g_hwnd == NULL || g_game_menu_tracking || !hw_native_menu_shown() || !IsWindowVisible(mw)) {
        return 0u;                             /* NW-14: also while its host window is hidden (minimized) */
    }
    g_game_menu_tracking = 1;
    pspeed_menu("track");                      /* MODERN-28: the speed log (the game took the key or the click) */
    g_game_menu_sent = 0u;
    g_game_menu_hold = 0u;                     /* the input held for the click is the loop's now */
    if (mw != g_hwnd) {                        /* NW-14: the host window active for the loop */
        g_game_menu_lent = 1;
        (void)SetActiveWindow(mw);
        gw_restack();
    }
    if (w16_native_menu_idle()) {              /* a first step: the keys the game had queued go to the loop first */
        (void)SetTimer(g_hwnd, GAME_MENU_TIMER, GAME_MENU_STEP_MS, NULL);
        if (by_mouse) {
            (void)DefWindowProcW(mw, WM_NCLBUTTONDOWN, HTMENU, MAKELPARAM(g_game_menu_click.x, g_game_menu_click.y));
        } else {
            (void)DefWindowProcW(mw, WM_SYSCOMMAND, SC_KEYMENU, (LPARAM)(unsigned)(ch & 0xFF));
        }
        (void)KillTimer(g_hwnd, GAME_MENU_TIMER);
    }
    pspeed_menu("track-end");                  /* MODERN-28 */
    g_game_menu_tracking = 0;
    if (g_game_menu_lent) {
        HWND act = GetActiveWindow();
        g_game_menu_lent = 0;
        if (act == mw || (act != NULL && act != g_hwnd && gw_owns(act))) {
            (void)SetActiveWindow(g_hwnd);
        } else if (act != g_hwnd) {
            PiOut o;
            (void)SendMessageW(g_hwnd, WM_NCACTIVATE, FALSE, 0);   /* its caption no longer kept active */
            gw_activation();
            pi_arrive_focus_lost(&o);
            arrived(&o);
        } else {
            gw_activation();                   /* the captions as they were */
        }
        gw_restack();
    }
    while (PeekMessageW(&m, mw, WM_COMMAND, WM_COMMAND, PM_REMOVE)) {
        if (chosen == 0u && HIWORD(m.wParam) == 0u && m.lParam == 0) {
            chosen = LOWORD(m.wParam);
        }
    }
    return chosen != 0u ? chosen : g_game_menu_sent;
}

/* w16's key hook (host.h w16_native_menu_key_fn): a key press or release the game had queued before its menu's loop
 * began is the loop's, as Windows 3.1's menu loop takes the queued keys: posted to the window, where the loop reads
 * it before the input that came after */
static void game_menu_key(uint16_t message, uint16_t vk, uint32_t lparam)
{
    if (g_game_menu_tracking && g_hwnd != NULL) {
        (void)PostMessageW(g_game_menu_lent ? g_game_menu_wnd : g_hwnd, message, vk, (LPARAM)lparam);   /* NW-14 */
    }
}

uint32_t hw_game_menu_steps(void)
{
    return g_game_menu_steps;
}

int hw_native_menu_shown(void)
{
    return g_game_menu != NULL && g_hwnd != NULL && g_game_menu_wnd != NULL && GetMenu(g_game_menu_wnd) == g_game_menu;
}

/* NW-14 (tests): the window holding the native menu (the stage or a host window), NULL none */
void *hw_native_menu_window(void)
{
    return hw_native_menu_shown() ? (void *)g_game_menu_wnd : NULL;
}

/* FB-1 (the user's feedback of 2026-10-29, "Os Native shall conform to active theme"): the native menu follows the
 * theme in effect (F109). Its popups do so already (SetPreferredAppMode), but Windows draws the bar itself light,
 * also under a dark title. With the dark theme the bar is drawn here: its background and its items through the
 * bar's owner-draw messages (WM_UAHDRAWMENU 0x91 and WM_UAHDRAWMENUITEM 0x92, undocumented, sent while the window
 * has a menu), and the light line Windows draws under the bar is painted over after the frame (WM_NCPAINT,
 * WM_NCACTIVATE). With the light theme, and where the title bar stays light (before build 17763), Windows draws all
 * of it. The colours are the dark title's and the dark popups'. */
#define WM_UAHDRAWMENU 0x0091u
#define WM_UAHDRAWMENUITEM 0x0092u
#define BAR_DARK_HOT RGB(53, 53, 53)           /* the item under the pointer */
#define BAR_DARK_OPEN RGB(65, 65, 65)          /* the item whose popup is open */
#define BAR_DARK_GRAYED RGB(128, 128, 128)     /* a grayed or disabled item's text */
#define BAR_DARK_INACTIVE RGB(170, 170, 170)   /* the text while another window is active */

typedef struct {                               /* the bar and the DC Windows passes (lParam of 0x91) */
    HMENU hmenu;
    HDC hdc;
    DWORD flags;
} UahMenu;
typedef struct {                               /* one item (lParam of 0x92): the item's DRAWITEMSTRUCT, the bar, */
    DRAWITEMSTRUCT dis;                        /* the item's position and Windows' metrics (not used) */
    UahMenu um;
    int position;
    DWORD item_metrics[8];
    DWORD popup_metrics[5];
} UahDrawMenuItem;

/* 1 while the bar is drawn here: the dark theme, a dark title and a menu on the window */
static int bar_dark(HWND h)
{
    return g_dark && g_os_build >= 17763u && GetMenu(h) != NULL;
}

static void bar_fill(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    if (b != NULL) {
        (void)FillRect(dc, r, b);
        (void)DeleteObject(b);
    }
}

/* the bar's background, in the window DC Windows passes */
static void bar_background(HWND h, const UahMenu *u)
{
    MENUBARINFO mb;
    RECT w;
    memset(&mb, 0, sizeof mb);
    mb.cbSize = sizeof mb;
    if (GetMenuBarInfo(h, OBJID_MENU, 0, &mb) && GetWindowRect(h, &w)) {
        (void)OffsetRect(&mb.rcBar, -w.left, -w.top);
        bar_fill(u->hdc, &mb.rcBar, THEME_DARK_BG);
    }
}

/* one item: the background of its state, its text (the '&' underlined, as the bar shows it: hidden until the
 * keyboard is used) in the menu font */
static void bar_item(HWND h, const UahDrawMenuItem *it)
{
    wchar_t text[96];
    MENUITEMINFOW mi;
    UINT st = it->dis.itemState;
    COLORREF bg = THEME_DARK_BG;
    COLORREF fg = THEME_DARK_TEXT;
    DWORD fmt = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
    RECT r = it->dis.rcItem;
    HTHEME th;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    mi.fMask = MIIM_STRING;
    mi.dwTypeData = text;
    mi.cch = (UINT)(sizeof text / sizeof text[0]) - 1u;
    text[0] = L'\0';
    if (!GetMenuItemInfoW(it->um.hmenu, (UINT)it->position, TRUE, &mi)) {
        text[0] = L'\0';
    }
    if ((st & ODS_SELECTED) != 0u) {
        bg = BAR_DARK_OPEN;
    } else if ((st & ODS_HOTLIGHT) != 0u) {
        bg = BAR_DARK_HOT;
    }
    if ((st & (ODS_GRAYED | ODS_DISABLED)) != 0u) {
        fg = BAR_DARK_GRAYED;
    } else if ((st & ODS_INACTIVE) != 0u) {
        fg = BAR_DARK_INACTIVE;
    }
    if ((st & ODS_NOACCEL) != 0u) {
        fmt |= DT_HIDEPREFIX;
    }
    bar_fill(it->um.hdc, &r, bg);
    th = OpenThemeData(h, L"Menu");
    if (th != NULL) {
        DTTOPTS o;
        memset(&o, 0, sizeof o);
        o.dwSize = sizeof o;
        o.dwFlags = DTT_TEXTCOLOR;
        o.crText = fg;
        (void)DrawThemeTextEx(th, it->um.hdc, MENU_BARITEM, MBI_NORMAL, text, -1, fmt, &r, &o);
        (void)CloseThemeData(th);
    } else {
        int mode = SetBkMode(it->um.hdc, TRANSPARENT);
        COLORREF old = SetTextColor(it->um.hdc, fg);
        (void)DrawTextW(it->um.hdc, text, -1, &r, fmt);
        (void)SetTextColor(it->um.hdc, old);
        (void)SetBkMode(it->um.hdc, mode);
    }
}

/* the line under the bar, which Windows draws light after the frame: the bar's colour */
static void bar_line(HWND h)
{
    RECT c;
    RECT w;
    HDC dc;
    if (!GetClientRect(h, &c) || !GetWindowRect(h, &w)) {
        return;
    }
    (void)MapWindowPoints(h, NULL, (POINT *)&c, 2u);
    (void)OffsetRect(&c, -w.left, -w.top);
    c.bottom = c.top;
    c.top--;
    dc = GetWindowDC(h);
    if (dc != NULL) {
        bar_fill(dc, &c, THEME_DARK_BG);
        (void)ReleaseDC(h, dc);
    }
}

/* MODERN-28: the speed log's steps of the game's native menu loop (its own messages on the window holding the menu):
 * a popup made, the first idle with it up (the popup shown, the loop waiting for input), a popup gone, the loop's
 * end; for the measurements only (the speed log off: nothing) */
static void game_menu_note(UINT msg, WPARAM w)
{
    static int idle_noted;
    if (!pspeed_on || !g_game_menu_tracking) {
        return;
    }
    switch (msg) {
    case WM_INITMENUPOPUP:
        idle_noted = 0;
        pspeed_menu("popup");
        break;
    case WM_ENTERIDLE:
        if (w == MSGF_MENU && !idle_noted) {
            idle_noted = 1;
            pspeed_menu("idle");
        }
        break;
    case WM_UNINITMENUPOPUP:
        pspeed_menu("popup-gone");
        break;
    case WM_EXITMENULOOP:
        pspeed_menu("exit");
        break;
    default:
        break;
    }
}

/* NW-14: the bar's messages, on whichever window holds the menu (the stage or a host window): a click on it goes to
 * the game (FB-1's dark drawing and the line under it; the command the loop sends). 1 when handled (*r the result) */
static int game_menu_bar_msg(HWND h, UINT msg, WPARAM w, LPARAM l, LRESULT *r)
{
    switch (msg) {
    case WM_NCLBUTTONDOWN:                     /* OPT-DISPLAY-NATIVE-MENU: a click on the game's bar goes to the game */
    case WM_NCLBUTTONDBLCLK:
        if (w == HTMENU && hw_native_menu_shown() && h == g_game_menu_wnd && !g_game_menu_tracking) {
            if (msg == WM_NCLBUTTONDOWN) {
                g_game_menu_click.x = (short)LOWORD(l);
                g_game_menu_click.y = (short)HIWORD(l);
                if (w16_native_menu_click()) {
                    g_game_menu_hold = GetTickCount() | 1u;   /* the input waits for the game's menu (pump) */
                }
            }
            *r = 0;
            return 1;
        }
        return 0;
    case WM_UAHDRAWMENU:                       /* FB-1: the native bar with the dark theme */
        if (l != 0 && bar_dark(h)) {
            bar_background(h, (const UahMenu *)l);
            *r = TRUE;
            return 1;
        }
        return 0;
    case WM_UAHDRAWMENUITEM:
        if (l != 0 && bar_dark(h)) {
            bar_item(h, (const UahDrawMenuItem *)l);
            *r = TRUE;
            return 1;
        }
        return 0;
    case WM_NCPAINT:                           /* FB-1: and the line under it */
        if (bar_dark(h)) {
            *r = DefWindowProcW(h, msg, w, l);
            bar_line(h);
            return 1;
        }
        return 0;
    case WM_COMMAND:                           /* OPT-DISPLAY-NATIVE-MENU: an item of the game's menu, if sent */
        if (HIWORD(w) == 0u && l == 0 && g_game_menu_tracking) {
            g_game_menu_sent = LOWORD(w);
            *r = 0;
            return 1;
        }
        return 0;
    case WM_INITMENU:                          /* NW-14: the loop on a host window over the current picture, as the
                                                  stage's (extension TLD) */
        if (h != g_hwnd && g_game_menu_tracking) {
            view_current();
        }
        return 0;
    default:
        return 0;
    }
}

void hw_set_windowless_hook(void (*fn)(int on))
{
    g_windowless_hook = fn;
}
/* ---- extension WL (end) ---- */

void hw_set_profile_hook(void (*fn)(int profile))
{
    g_profile_hook = fn;
}

void hw_set_dos_driver_hook(void (*fn)(int ega))
{
    g_dos_driver_hook = fn;
}

/* CUSTOM-03 (host_win32.h) */
void hw_set_custom_hooks(const HwCustomHooks *h)
{
    if (h != NULL) {
        g_custom = *h;
    } else {
        memset(&g_custom, 0, sizeof g_custom);
    }
}

void hw_player_profile(int profile)
{
    player_profile(profile);
}

void hw_set_zoom_hook(void (*fn)(int level))
{
    g_zoom_hook = fn;
}

void hw_set_wheel_hook(void (*fn)(int on))
{
    g_wheel_hook = fn;
}

/* extension UX3 (host_win32.h) */
void hw_set_aspect_hook(void (*fn)(int four_three))
{
    g_aspect_hook = fn;
}

/* extension A43 (host_win32.h) */
void hw_set_aspect_play_hook(void (*fn)(int four_three))
{
    g_aspect_play_hook = fn;
}

/* extension CRT (host_win32.h) */
void hw_set_crt_hook(void (*fn)(int on))
{
    g_crt_hook = fn;
}

void hw_set_one_to_one(int on)
{
    (void)present_set_one_to_one(on);
    refresh_cursor();                          /* the game's cursor at the new layout's factors */
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
    hw_update_menu();
}

void hw_set_one_to_one_hook(void (*fn)(int on))
{
    g_one_hook = fn;
}

/* MODERN-47 (host_win32.h) */
void hw_set_popup_scale(int n)
{
    (void)present_set_popup_scale(n);
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

void hw_set_popup_scale_hook(void (*fn)(int n))
{
    g_popup_hook = fn;
}

/* MODERN-56 (host_win32.h) */
void hw_set_tool_scale(int n)
{
    (void)present_set_tool_scale(n);
    if (g_hwnd != NULL) {
        (void)InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

void hw_set_tool_scale_hook(void (*fn)(int n))
{
    g_tool_hook = fn;
}

void hw_set_crt(int on)
{
    (void)present_set_crt(on);
    hw_update_menu();
}

void hw_set_wheel_zoom(int on)
{
    g_wheel_zoom = on != 0;
    pi_arrive_wheel_clear();                   /* no half step survives the switch */
    hw_update_menu();
}

int hw_wheel_zoom(void)
{
    return g_wheel_zoom;
}

void hw_set_locate_hook(void (*fn)(void))
{
    g_locate_hook = fn;
}
void hw_set_amiga_locate_hook(void (*fn)(void)) { g_amiga_locate_hook = fn; }

uint32_t hw_messages(void)
{
    return g_messages;
}

/* a system-menu command of ours: 1, else 0 */
static int civ_command(unsigned cmd)
{
    int policy;
    int filter;
    int aspect;
    present_get_options(&policy, &filter, &aspect);
    if (cmd >= SC_CIV_STATE_SAVE && cmd < SC_CIV_STATE_LOAD + 0x10u * HW_STATE_SLOTS) {
        /* FORUM-63 (state63): a slot's item of "Save State" or "Load State" (civ64 does it at the game's next step) */
        int load = cmd >= SC_CIV_STATE_LOAD;
        if (g_state.command != NULL) {
            g_state.command(load, (int)((cmd - (load ? SC_CIV_STATE_LOAD : SC_CIV_STATE_SAVE)) / 0x10u) + 1);
        }
        return 1;
    }
    switch (cmd) {
    case SC_CIV_INTEGER:
        policy = PRESENT_INTEGER;
        break;
    case SC_CIV_FIT:
        policy = PRESENT_FIT;
        break;
    case SC_CIV_NEAREST:
        filter = PRESENT_NEAREST;
        break;
    case SC_CIV_SHARP:
        filter = PRESENT_SHARP;
        break;
    case SC_CIV_SMOOTH:                        /* FILTER-65 */
        filter = PRESENT_SMOOTH;
        break;
    case SC_CIV_SCALENX:
        filter = PRESENT_SCALENX;
        break;
    case SC_CIV_ASPECT:
        aspect ^= PRESENT_ASPECT_4_3;          /* extension A43: the intro item's bit only */
        break;
    case SC_CIV_ALT_SOUNDS:                    /* extension AMS: the alternative sounds on or off */
        if (hw_alt_sounds_available()) {
            audio_choose(g_audio == PAUDIO_CUSTOM ? PAUDIO_WINDOWS : PAUDIO_CUSTOM);   /* OPT-AUDIO-CORE-02 */
        }
        return 1;
    case SC_CIV_CRT:                           /* extension CRT: the scanlines on or off */
        hw_set_crt(!present_crt());
        if (g_crt_hook != NULL) {
            g_crt_hook(present_crt());
        }
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
        return 1;
    case SC_CIV_ASPECT_PLAY:                   /* extension A43: the gameplay item's bit */
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
        return 1;                              /* no DOS profile: the item is grayed */
#else
        aspect ^= PRESENT_ASPECT_PLAY;
        break;
#endif
    case SC_CIV_OPTIONS:
        options_show();
        return 1;
    case SC_CIV_KIT:                           /* MODERN-57: this screen's context pictures into the mod kit */
        if (g_custom.action != NULL) (void)g_custom.action(HW_CUSTOM_KIT_SCREEN, -1, g_hwnd);
        return 1;
    case SC_CIV_ABOUT:
        hw_about();
        return 1;
    case SC_CIV_MODERN:                        /* MODERN-03c: the Modern card (a live switch, remembered as "modern") */
        player_profile(PRESENT_PROFILE_MODERN);
        return 1;
    case SC_CIV_POPUP1:                        /* MODERN-47: the popups' factor, then remembered (popup_scale) */
    case SC_CIV_POPUP2:
    case SC_CIV_POPUP3:
        hw_set_popup_scale(cmd == SC_CIV_POPUP3 ? 3 : cmd == SC_CIV_POPUP2 ? 2 : 1);
        if (g_popup_hook != NULL) {
            g_popup_hook(present_popup_scale());
        }
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
        return 1;
    case SC_CIV_TOOL1:                         /* MODERN-56: the World Map's and Status window's factor (tool_scale) */
    case SC_CIV_TOOL2:
    case SC_CIV_TOOL3:
        hw_set_tool_scale(cmd == SC_CIV_TOOL3 ? 3 : cmd == SC_CIV_TOOL2 ? 2 : 1);
        if (g_tool_hook != NULL) {
            g_tool_hook(present_tool_scale());
        }
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
        return 1;
    case SC_CIV_ONE:                           /* 1:1: on or off, then remembered (civ64: the key one_to_one) */
        hw_set_one_to_one(!present_one_to_one());
        if (g_one_hook != NULL) {
            g_one_hook(present_one_to_one());
        }
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
        return 1;
    case SC_CIV_PROF_WIN:                      /* the request, or the refusal (draft A 10.2) */
    case SC_CIV_PROF_AMIGA:
    case SC_CIV_PROF_ATARI:
    case SC_CIV_PROF_SNES:
        player_profile(cmd == SC_CIV_PROF_SNES ? PRESENT_PROFILE_SNES :
                       cmd == SC_CIV_PROF_ATARI ? PRESENT_PROFILE_ATARI_ST : cmd == SC_CIV_PROF_AMIGA ? PRESENT_PROFILE_AMIGA :
                       PRESENT_PROFILE_WINDOWS);
        return 1;
    case SC_CIV_PROF_DOS:                      /* OPT-GFX-EGA-07: DOS VGA or DOS EGA */
    case SC_CIV_PROF_DOS_EGA:
    case SC_CIV_PROF_DOS_P98:
        player_dos(cmd == SC_CIV_PROF_DOS_P98 ? 2 : cmd == SC_CIV_PROF_DOS_EGA);
        return 1;
    case SC_CIV_SWITCH:                        /* extension HM: "Switch graphics", the chord's own path */
        player_profile(PRESENT_PROFILE_TOGGLE);
        return 1;
    case SC_CIV_ZOOM_OUT:                      /* one step, or the reset: the chords' commands, centre anchor */
    case SC_CIV_ZOOM_DEF:                      /* (draft D 11, 13; the user's request of 2026-10-24) */
    case SC_CIV_ZOOM_IN:
        player_zoom(cmd == SC_CIV_ZOOM_OUT ? PI_CMD_ZOOM_OUT : cmd == SC_CIV_ZOOM_IN ? PI_CMD_ZOOM_IN : PI_CMD_ZOOM_RESET,
                    1, 0, 0, 0);
        return 1;
    case SC_CIV_WINDOWLESS:                    /* extension WL: the windowless play mode on or off */
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
        return 1;                              /* no query, no canvas: the item is grayed */
#else
    {
        PDisplayAxes want = g_display.intent; /* OPT-DISPLAY-MODEL-02: from the choice, which may still wait */
        want.style = want.style == PDISPLAY_WINDOWLESS ? PDISPLAY_WINDOWED : PDISPLAY_WINDOWLESS;
        (void)display_choose(&want);
        return 1;
    }
#endif
    case SC_CIV_WHEEL:                         /* extension LP: the wheel's zoom on or off */
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
        return 1;                              /* no map layer, no zoom: the item is grayed */
#else
        hw_set_wheel_zoom(!g_wheel_zoom);
        if (g_wheel_hook != NULL) {
            g_wheel_hook(g_wheel_zoom);
        }
        return 1;
#endif
    case SC_CIV_AMIGA_LOCATE:
        if (g_amiga_locate_hook != NULL) {
            g_host_box++; hw_pause_begin(); g_amiga_locate_hook(); hw_pause_end(); g_host_box--;
        }
        return 1;
    case SC_CIV_DOS_LOCATE:                    /* recorded for the next start (RV1-6) */
        if (g_locate_hook != NULL) {
            g_host_box++;                      /* UX1: its boxes are the back end's */
            hw_pause_begin();                  /* extension PAU1: they pause the game */
            g_locate_hook();
            hw_pause_end();
            g_host_box--;
        }
        hw_update_menu();                      /* extension HM: "DOS files present" at once after a success */
        return 1;
    case SC_CLOSE:                             /* UX1: the close button, the Exit item */
        exit_request(HW_QUIT_SYSCOMMAND);
        return 1;
    case SC_CIV_FULL:
        hw_set_fullscreen(!g_full);
        if (g_settings_hook != NULL) {
            g_settings_hook();
        }
        return 1;
    default:
        return 0;
    }
    hw_set_presentation(policy, filter, aspect);
    if (cmd == SC_CIV_ASPECT && g_aspect_hook != NULL) {
        g_aspect_hook((aspect & PRESENT_ASPECT_4_3) != 0);   /* extension UX3: the player's choice, then saved */
    }
    if (cmd == SC_CIV_ASPECT_PLAY && g_aspect_play_hook != NULL) {
        g_aspect_play_hook((aspect & PRESENT_ASPECT_PLAY) != 0);   /* extension A43: likewise */
    }
    if (g_settings_hook != NULL) {
        g_settings_hook();
    }
    return 1;
}

#include "host_options.inc"

static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    if (h == g_game_menu_wnd) {
        game_menu_note(msg, w);                /* MODERN-28: the speed log's steps of the game's menu loop */
    }
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (dc != NULL && g_memdc != NULL && g_bits != NULL) {
            gw_stage_paint(dc, &ps.rcPaint);   /* NW-08: in one pass, with the host windows' bands */
            present_trace_paint(ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);   /* MODERN-25 */
            cap_rect(2, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);
        } else if (dc != NULL) {
            (void)FillRect(dc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_SIZE:
        /* PERF-68 (outside item 5, the macOS window delegate's on Windows): a minimised window is not seen, so the
         * presentation draws nothing meanwhile and the whole client once when it is shown again (present.h
         * present_set_occluded); before view_resize, which may draw it at once */
        present_set_occluded(w == SIZE_MINIMIZED);
        if (w != SIZE_MINIMIZED) {
            (void)view_resize();
            refresh_cursor();                  /* the game's cursor at the new factors */
            (void)InvalidateRect(h, NULL, FALSE);
            gw_relayout();                     /* OPT-DISPLAY-NATIVE-WINDOWS: the host windows at the new layout */
            if (!g_full && (w == SIZE_MAXIMIZED) != g_last_max) {
                g_last_max = w == SIZE_MAXIMIZED;   /* F111: maximized or restored */
                if (g_settings_hook != NULL && IsWindowVisible(h)) {
                    g_settings_hook();
                }
            }
        }
        return 0;
    case WM_ENTERSIZEMOVE:                     /* extension TLD: the move or size loop over the current picture */
        view_current();
        hw_pause_begin();                      /* extension PAU1: the game pauses meanwhile */
        break;
    case WM_EXITSIZEMOVE:                      /* F111: the player ended a move or a size */
        hw_pause_end();                        /* extension PAU1 */
        if (!g_full && g_settings_hook != NULL) {
            g_settings_hook();
        }
        break;
    case WM_ENTERMENULOOP:                     /* extension PAU1: the window menu's loop: the game pauses */
        if (!g_game_menu_tracking) {           /* OPT-DISPLAY-NATIVE-MENU: the game's menu keeps its time */
            hw_pause_begin();
        }
        break;
    case WM_EXITMENULOOP:                      /* extension PAU1: and resumes where it was */
        if (!g_game_menu_tracking) {
            hw_pause_end();
        }
        break;
    case WM_TIMER:                             /* OPT-DISPLAY-NATIVE-MENU: the game's step during its menu's loop */
        if (w == GW_BAR_TIMER) {
            gw_bar_timer();                    /* NW-08: a press held on the map window's native bar */
            return 0;
        }
        if (w == GAME_MENU_TIMER) {
            if (g_game_menu_tracking) {
                g_game_menu_steps++;
                if (!w16_native_menu_idle()) {
                    (void)EndMenu();           /* the game's window went, or it took the capture back */
                }
            }
            return 0;
        }
        break;
    case WM_NCLBUTTONDOWN:                     /* OPT-DISPLAY-NATIVE-MENU: a click on the game's bar goes to the game */
    case WM_NCLBUTTONDBLCLK:
    case WM_UAHDRAWMENU:                       /* FB-1: the native bar with the dark theme */
    case WM_UAHDRAWMENUITEM: {
        LRESULT r;
        if ((msg == WM_NCLBUTTONDOWN || msg == WM_NCLBUTTONDBLCLK) && (w == HTVSCROLL || w == HTHSCROLL)) {
            POINT pt;
            pt.x = (short)LOWORD(l);
            pt.y = (short)HIWORD(l);
            if (gw_bar_press(w == HTVSCROLL, pt)) {
                return 0;                      /* NW-08: the map window's bar, followed without a native loop */
            }
        }
        if (game_menu_bar_msg(h, msg, w, l, &r)) {   /* NW-14: shared with the host window that may hold it */
            return r;
        }
        break;
    }
    case WM_NCPAINT:                           /* FB-1: and the line under it */
    case WM_NCACTIVATE:
        if (msg == WM_NCACTIVATE && g_game_menu_lent) {
            w = TRUE;                          /* NW-14: drawn active while the menu's host window has the loop */
        }
        if (bar_dark(h)) {
            LRESULT r = DefWindowProcW(h, msg, w, l);
            bar_line(h);
            return r;
        }
        break;
    case WM_GETMINMAXINFO: {                   /* at least a 640x480 client (extension S-1) */
        MINMAXINFO *mm = (MINMAXINFO *)l;
        RECT r = {0, 0, HW_W, HW_H};
        if (g_full) {
            break;                             /* the monitor's rectangle */
        }
        (void)AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), GetMenu(h) != NULL,
                                       (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE), GetDpiForWindow(h));
        if (g_gw_bars) {                       /* NW-08: and the native scroll bars beside it */
            r.right += GetSystemMetricsForDpi(SM_CXVSCROLL, GetDpiForWindow(h));
            r.bottom += GetSystemMetricsForDpi(SM_CYHSCROLL, GetDpiForWindow(h));
        }
        mm->ptMinTrackSize.x = r.right - r.left;
        mm->ptMinTrackSize.y = r.bottom - r.top;
        g_max_track = mm->ptMaxTrackSize;     /* extension UX4: the largest window Windows gives */
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DISPLAYCHANGE:                     /* the tick's period again (draft A 7.2) */
        tick_clock(1);
        screen_sync();                         /* extension CRT5b: the monitor's new size */
        break;
    case WM_WINDOWPOSCHANGED:                  /* NW-08: the host windows kept above the stage (its order changed) */
        if ((((const WINDOWPOS *)l)->flags & SWP_NOZORDER) == 0u) {
            gw_stage_zchanged();
        }
        break;                                 /* DefWindowProc: WM_MOVE and WM_SIZE */
    case WM_MOVE:                              /* another monitor: its period */
        tick_clock(0);
        screen_sync();                         /* extension CRT5b: and its full-screen size */
        gw_relayout();                         /* OPT-DISPLAY-NATIVE-WINDOWS: the host windows move with the stage */
        break;
    case WM_ACTIVATE:                          /* OPT-DISPLAY-NATIVE-WINDOWS: the host windows' captions follow */
        gw_activation();
        break;
    case WM_SHOWWINDOW:                        /* OPT-DISPLAY-NATIVE-WINDOWS: shown with the stage */
        gw_relayout();
        break;
    case WM_VSCROLL:                           /* NW-08: the bars' input is followed by the bridge (gw_bar_press) */
    case WM_HSCROLL:
        return 0;
    case WM_NCRBUTTONDOWN:                     /* NW-08: no native scroll bar menu (Windows 3.1's bars have none) */
    case WM_NCRBUTTONUP:
        if (g_gw_bars && (w == HTVSCROLL || w == HTHSCROLL)) {
            return 0;
        }
        break;
    case WM_CONTEXTMENU:
        if (g_gw_bars && (HWND)w == h && l != -1) {
            POINT pt;
            pt.x = (short)LOWORD(l);
            pt.y = (short)HIWORD(l);
            if (SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y)) == HTVSCROLL ||
                SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y)) == HTHSCROLL) {
                return 0;
            }
        }
        break;
    case WM_SETTINGCHANGE:                     /* F109: the colour preference changed */
        if (theme_setting(l)) {
            theme_apply(1);
            gw_theme();                        /* NW-09: the host windows' frames and titles, the scroll bars */
        } else if (w == SPI_SETNONCLIENTMETRICS || w == SPI_SETHIGHCONTRAST) {
            gw_theme();                        /* NW-09: the caption font or the high-contrast colours */
        }
        break;
    case WM_THEMECHANGED:                      /* NW-09: a new visual style (not the bars' own SetWindowTheme) */
    case WM_SYSCOLORCHANGE:
        gw_theme();
        break;
    case WM_CLOSE:                             /* UX1: from elsewhere (End task): the same path */
        exit_request(HW_QUIT_WM_CLOSE);
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        MSG m;
        memset(&m, 0, sizeof m);
        m.hwnd = h;
        m.message = msg;
        m.wParam = w;
        m.lParam = l;
        key_down(&m);
        return 0;
    }
    case WM_KEYUP:
    case WM_SYSKEYUP:
        key_up(w, l);
        return 0;
    case WM_SETFOCUS:
        present_set_focus(1);                  /* MODERN-17: Modern's pages show their focus edge and hover again */
        break;
    case WM_KILLFOCUS: {
        PiOut o;
        if (g_game_menu_lent) {
            break;                             /* NW-14: lent to the menu's host window for its loop (game_menu_track) */
        }
        present_set_focus(0);
        g_state_mods = 0;                      /* FORUM-63 (state63): the modifiers' releases go elsewhere */
        g_state_vk = 0u;
        pi_arrive_focus_lost(&o);
        arrived(&o);
        break;
    }
    case WM_CAPTURECHANGED:
        if (gw_bar_capture_changed()) {
            break;                             /* NW-08: the native bar's press, never the game's */
        }
        if ((HWND)l != h && !gw_owns((HWND)l)) {   /* OPT-DISPLAY-NATIVE-WINDOWS-04: a host window's is the same owner */
            PiOut o;
            pi_arrive_capture_lost(&o);
            arrived(&o);
        }
        break;
    case WM_CHAR:
    case WM_SYSCHAR: {
        int b = hw_char_1252((unsigned)w);
        if (b >= 0) {
            PiOut o;
            pi_arrive_char((uint16_t)b, scan_of(l), &o);
            arrived(&o);
        } else {
            g_dropped++;
        }
        return 0;
    }
    case WM_INITMENU:                          /* the system menu's marks as it opens (D3) */
        /* extension UX2: whatever menu it names.  The window has no menu bar, so the window menu is
         * the only one; opened from the icon or with Alt+Space, the handle named need not be
         * GetSystemMenu's (the user's report of 2026-10-16: DOS graphics restarted, Windows
         * graphics marked), so the old comparison could leave the start's marks in place */
        view_current();                        /* extension TLD: the menu's loop over the current picture */
        hw_update_menu();
        break;
    case WM_INITMENUPOPUP:                     /* extension UX2: the window menu as it drops down */
        /* extension HM: and each of its submenus (Display, Map zoom, Graphics), which Windows announces with
         * fSystemMenu 1 too (the record's probe), so "Locate DOS files..." / "DOS files present" is asked
         * again as the Graphics submenu opens */
        if (HIWORD(l) != 0u) {
            hw_update_menu();
        }
        break;
    case WM_COMMAND:                           /* OPT-DISPLAY-NATIVE-MENU: an item of the game's menu, if sent */
        if (HIWORD(w) == 0u && l == 0 && g_game_menu_tracking) {
            g_game_menu_sent = LOWORD(w);
            return 0;
        }
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0u) == SC_KEYMENU) {
            return 0;                          /* Alt and F10 belong to the game's menus */
        }
        if ((w & 0xFFF0u) == SC_VSCROLL || (w & 0xFFF0u) == SC_HSCROLL) {
            return 0;                          /* NW-08: no native scroll loop (gw_bar_press follows the bars) */
        }
        /* the window menu's commands and its submenus' (extension HM), all multiples of 16 */
        if (civ_command((unsigned)(w & 0xFFF0u))) {
            return 0;
        }
        break;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP: {
        int drag;
        if (gw_bar_mouse(msg)) {
            return 0;                          /* NW-08: a press on the native bar is being followed */
        }
        drag = gw_drag_map(&l);            /* OPT-DISPLAY-NATIVE-WINDOWS-05: a frame drag handed to the stage */
        mouse(msg, w, l);
        if (drag && msg == WM_LBUTTONUP) {
            g_gw_drag.on = 0;
        }
        /* extension CUR1: over a menu area the torch, also during the capture (no WM_SETCURSOR then) */
        cursor_show_at((int32_t)(short)(l & 0xFFFF), (int32_t)(short)((l >> 16) & 0xFFFF), 0);
        return 0;
    }
    case WM_MOUSEWHEEL: {                      /* I8: never an event; over the map it zooms (M) */
        PiOut o;
        POINT pt;
        if (!g_wheel_zoom) {                   /* LP: the item is off: the wheel does nothing, */
            pi_arrive_wheel_clear();           /* and still never reaches the game (I8) */
            return 0;
        }
        pt.x = (short)(l & 0xFFFF);
        pt.y = (short)((l >> 16) & 0xFFFF);
        (void)ScreenToClient(h, &pt);
        pi_arrive_wheel(pt.x, pt.y, (int16_t)GET_WHEEL_DELTA_WPARAM(w), &o);
        arrived(&o);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT pt;
            if (GetCursorPos(&pt) && ScreenToClient(h, &pt)) {
                cursor_show_at(pt.x, pt.y, 1); /* extension CUR1: the torch over a menu area */
            } else {
                (void)SetCursor(g_cursor_hidden ? NULL : g_cursor);
                g_menu_shown = 0;
            }
            return TRUE;
        }
        break;
    case WM_DPICHANGED: {                      /* the size Windows suggests for the new DPI; the */
        const RECT *r = (const RECT *)l;       /* factors follow from the new client (WM_SIZE) */
        if (g_full) {
            int fl;
            int ft;
            int fr;
            int fb;
            hw_full_rect(&fl, &ft, &fr, &fb);  /* full screen keeps covering its monitor */
            (void)SetWindowPos(h, NULL, fl, ft, fr - fl, fb - ft, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        (void)SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top,
                           SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, w, l);
}

intptr_t hw_window_message(unsigned message, uintptr_t wParam, intptr_t lParam)
{
    return (intptr_t)wndproc(g_hwnd, message, (WPARAM)wParam, (LPARAM)lParam);
}

static int fit_scale(DWORD style)
{
    HwPlaceRect wa;
    int k;
    primary_work(&wa);                         /* LP: the primary monitor's work area, where the */
    for (k = 8; k > 1; k--) {                  /* window is centred (it was the cursor's monitor) */
        RECT r = {0, 0, HW_W * k, HW_H * k};
        (void)AdjustWindowRectEx(&r, style, FALSE, 0);
        if (r.right - r.left <= wa.r - wa.l && r.bottom - r.top <= wa.b - wa.t) {
            return k;
        }
    }
    return 1;
}

int hw_create_window(int scale, int visible)
{
    return hw_create_window_ex(scale, 0, 0, 0, visible);
}

/* extension 5.7 "Window": the first client size from --window WxH (cw, ch > 0), else --scale k,
 * else the largest k <= 8 whose window fits the work area; then full screen when asked */
int hw_create_window_ex(int scale, int cw, int ch, int fullscreen, int visible)
{
    WNDCLASSEXW wc;
    RECT r;
    DWORD style = WS_OVERLAPPEDWINDOW;          /* resizable; maximize box */
    /* F111: the remembered placement unless --window or --scale gives the first size (extension LP:
     * then, as with none remembered, the window is centred in the primary work area) */
    int place = g_want_place && cw <= 0 && ch <= 0 && scale <= 0;
    HwPlaceRect work;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = 0u;                             /* UX1: no CS_NOCLOSE (F112 reversed): the close */
                                               /* button follows the menu's SC_CLOSE (add_menu) */
    wc.lpfnWndProc = wndproc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    /* the application icon, resource 1 (win64/civ64.rc: the user's civ64.ico); extension ICO1: loaded once,
     * also the window's own icons (app_icons_set) */
    app_icons_load();
    speed_log_open();                          /* MODERN-23: CIV64_SPEED_LOG, off without it */
    trace_open();                              /* MODERN-25: CIV64_PRESENT_TRACE, CIV64_CAPTURE, off without them */
    wc.hIcon = g_icon_big;
    wc.hIconSm = g_icon_small;
    wc.lpszClassName = L"Civ64Host";
    (void)RegisterClassExW(&wc);
    present_reset();
    g_scale = scale > 0 ? scale : fit_scale(style);
    g_cursor = wc.hCursor;                     /* until the game sets one (host_set_cursor) */
    present_modern_set_cursor_hook(modern_cursor_hook);   /* MODERN-03c: the pack's cursors, its glyph fonts */
    present_modern_set_rasteriser(gdi_raster, NULL);
    g_memdc = CreateCompatibleDC(NULL);
    if (g_memdc == NULL) {
        return -1;                             /* the drawing surface */
    }
    g_init_cw = cw > 0 && ch > 0 ? cw : HW_W * g_scale;
    g_init_ch = cw > 0 && ch > 0 ? ch : HW_H * g_scale;
    g_full = 0;                                /* (present_reset reset the arrival stage) */
    g_in_game = 0;                             /* UX1: a run starts before the game window */
    r.left = 0;
    r.top = 0;
    r.right = g_init_cw;
    r.bottom = g_init_ch;
    (void)AdjustWindowRectEx(&r, style, FALSE, 0);
    theme_apply(0);                            /* F109: the menus' mode before the window */
    /* the title the user chose (2026-10-11: "title bar text of host application shall be
     * \"Sid Meier's Civilization\""), and changed (2026-10-11 about 22:00 UTC, extension LP: "Make
     * host application title bar text to \"Sid Meier's Civilization 64bit\""); HOST_CAPTIONW
     * (platform/w16/host.h) is also the caption of every port-level message box (the user, about
     * 22:05 UTC: "yes update Error and message-box captions also") */
    /* extension LP: created at the primary work area's top-left (so on the primary monitor, at its
     * DPI, never CW_USEDEFAULT), then placed by hw_place_decide below, before it is shown */
    primary_work(&work);
    g_max_track.x = 0;                         /* extension UX4: WM_GETMINMAXINFO records it */
    g_max_track.y = 0;
    g_hwnd = CreateWindowExW(0, L"Civ64Host", HOST_CAPTIONW, style, work.l, work.t,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (g_hwnd == NULL) {
        return -2;                             /* the window */
    }
    app_icons_set(g_hwnd);                     /* extension ICO1: before it is shown, windowed or full screen */
    theme_window(g_hwnd, g_dark);              /* F109: its title bar before it is shown */
    {
        MonList ml;
        HwPlaceRect want;
        HwPlaceRect at;
        int32_t dw = r.right - r.left;
        int32_t dh = r.bottom - r.top;
        /* extension UX4 (begin) */
        HwPlaceFit fit;
        RECT got;
        int k;
        UINT dpi = GetDpiForWindow(g_hwnd);
        /* extension UX4 (end) */
        ml.n = 0;
        (void)EnumDisplayMonitors(NULL, NULL, mon_cb, (LPARAM)&ml);
        (void)outer_for_dpi(g_hwnd, GetDpiForWindow(g_hwnd), &dw, &dh);   /* the primary's DPI */
        want.l = g_want_rect.left;
        want.t = g_want_rect.top;
        want.r = g_want_rect.right;
        want.b = g_want_rect.bottom;
        /* extension UX4 (begin): the largest window Windows gives and the title bar strip; after the
         * move, the rectangle Windows actually gave (its largest size, a new monitor's DPI) once more */
        fit.max_w = g_max_track.x > 0 ? g_max_track.x : GetSystemMetricsForDpi(SM_CXMAXTRACK, dpi);
        fit.max_h = g_max_track.y > 0 ? g_max_track.y : GetSystemMetricsForDpi(SM_CYMAXTRACK, dpi);
        fit.strip = title_strip(g_hwnd);
        k = hw_place_decide(ml.r, ml.n, &work, place, &want, dw, dh, &fit, &at);
        (void)SetWindowPos(g_hwnd, NULL, at.l, at.t, at.r - at.l, at.b - at.t,
                           SWP_NOZORDER | SWP_NOACTIVATE);
        if (ml.n > 0 && GetWindowRect(g_hwnd, &got)) {
            HwPlaceRect g;
            g.l = got.left;
            g.t = got.top;
            g.r = got.right;
            g.b = got.bottom;
            if (!hw_place_usable(ml.r, ml.n, &g, title_strip(g_hwnd))) {
                hw_place_corner(&work, g.r - g.l, g.b - g.t, dw, dh, &at);
                (void)SetWindowPos(g_hwnd, NULL, at.l, at.t, at.r - at.l, at.b - at.t,
                                   SWP_NOZORDER | SWP_NOACTIVATE);
                k = HW_PLACE_MOVED;
            }
        }
        g_place_last = k;
        g_place_fit = fit;
        /* extension UX4 (end) */
    }
    add_menu();
    g_last_max = 0;
    if (fullscreen) {
        hw_set_fullscreen(1);
        if (place && g_want_max) {
            g_place.showCmd = SW_SHOWMAXIMIZED;   /* leaving full screen maximizes it again */
        }
    }
    if (view_resize() != 0 || g_bits == NULL) {
        return -1;                             /* the client's picture (a DIB section) */
    }
    tick_clock(1);                             /* the tick at the monitor's rate (draft A 7.2) */
    if (visible) {
        int max = place && g_want_max && !g_full;
        (void)ShowWindow(g_hwnd, max ? SW_SHOWMAXIMIZED : SW_SHOW);
        (void)UpdateWindow(g_hwnd);
        g_last_max = max;
    } else {
        g_state_hidden = place && g_want_max && !g_full ? 2 : 1;   /* FORUM-63 (state63): hw_state_reveal shows it */
    }
    return 0;
}

void hw_destroy_window(void)
{
    gw_retire_all();                           /* OPT-DISPLAY-NATIVE-WINDOWS: before their owner */
    game_menu_detach();                        /* NW-14: the native menu outlives the window it is on */
    if (g_hwnd != NULL) {
        (void)DestroyWindow(g_hwnd);
        g_hwnd = NULL;
    }
    gw_stage_gone();                           /* NW-08: its bars and the growth kept for them and the menu */
    g_full = 0;
    g_in_game = 0;                             /* UX1 */
    while (g_pause_depth > 0) {                /* extension PAU1: no pause outlives its window */
        hw_pause_end();
    }
    pi_reset();                                /* the arrival stage's held keys and buttons */
    pump();
    g_ev_head = g_ev_tail = 0;
    present_set_view(NULL, 0, 0);
    if (g_memdc != NULL) {
        if (g_dib != NULL) {
            (void)SelectObject(g_memdc, g_olddib);
        }
        (void)DeleteDC(g_memdc);
        g_memdc = NULL;
    }
    if (g_dib != NULL) {
        (void)DeleteObject(g_dib);
        g_dib = NULL;
    }
    g_bits = NULL;
    g_vw = 0;
    g_vh = 0;
    /* the cursors made for this window (a next window starts with the class arrow) */
    if (g_cursor_owned && g_cursor != NULL) {
        DestroyCursor(g_cursor);
    }
    g_cursor = NULL;
    g_cursor_owned = 0;
    g_cursor_hidden = 0;
    free(g_cursor_res);
    g_cursor_res = NULL;
    g_cursor_len = 0u;
    free(g_cpix);
    g_cpix = NULL;
    free(g_mcur);                              /* MODERN-03c */
    g_mcur = NULL;
    g_cursor_kx = 1;
    g_cursor_ky = 1;
    if (g_torch != NULL) {                     /* extension CUR1 */
        DestroyCursor(g_torch);
    }
    g_torch = NULL;
    g_torch_src = NULL;
    g_torch_kx = 0;
    g_torch_ky = 0;
    g_menu_shown = 0;
    g_tick_monitor = NULL;
    g_tick_hz = 0u;
}

void hw_view_size(int *cw, int *ch)
{
    *cw = g_vw;
    *ch = g_vh;
}

int hw_scale(void)
{
    return g_scale;
}

void hw_cursor_factors(int *kx, int *ky)
{
    *kx = g_cursor_kx;
    *ky = g_cursor_ky;
}

void *hw_cursor(void)
{
    return g_cursor;
}

void *hw_window(void)
{
    return g_hwnd;
}
