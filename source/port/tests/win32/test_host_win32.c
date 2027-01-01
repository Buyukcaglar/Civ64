/*
 * test_host_win32.c - Win32-headless tests of the Win32 back end (phase 5, P5-4): every service
 * of platform/win32/host_win32.c that host.h defines, and the bridge platform/w16/host_sync.c
 * over it.  The window is created hidden; files go to a fresh directory under <outdir>.
 *
 *   w32_test_host_win32.exe <gamedata> <outdir>
 *
 * Expected values are the Win32 API contracts and the port's own rules (DESIGN.md 5 "Win32 back
 * end", 6 item 5); no original-program behaviour is checked here.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>                              /* NW-09: the visible frame */
#include <mmsystem.h>
#include <uxtheme.h>                             /* NW-09: IsAppThemed */
#ifdef small
#undef small                                     /* rpcndr.h's (through dwmapi.h): this file names variables so */
#endif
#include <winver.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../../platform/w16/clock.h"
#include "../../platform/w16/dos.h"
#include "../../platform/w16/host.h"
#include "../../platform/w16/ne.h"
#include "../../platform/w16/queue.h"
#include "../../platform/w16/sha256.h"
#include "../../platform/w16/vm.h"
#include "../../platform/w16/w16_api.h"
#include "../../platform/w16/w16_int.h"
#include "../../platform/win32/host_win32.h"
#include "../../present/dosx/pdosx_api.h"       /* MODERN-52: the DOS drivers in use */
#include "../../present/dos/pdos_seq.h"
#include "../../present/map/pmap.h"
#include "../../present/paudio.h"
#include "../../present/pdisplay.h"
#include "../../present/pmod.h"                  /* MODERN-03c: the Modern card */
#include "../../present/pnwin.h"                 /* OPT-DISPLAY-NATIVE-WINDOWS */
#include "../../present/present.h"
#include "../../res/png.h"                       /* MODERN-14: the test pack's torch */
#include "../../win64/civ64_cfg.h"
#include "../../win64/civ64_start.h"

static int g_checks;
static int g_fail;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

/* the window menu's texts (host_win32.c add_menu): "About..." and, since the Options dialog (2026-10-28), "Options...",
 * both with HM's ellipsis U+2026 (2026-10-29: the dialog's first build had three full stops) */
#define HM_ABOUT L"&About\u2026"
#define HM_OPTIONS L"&Options\u2026"

static int next_event(HostEvent *e)
{
    memset(e, 0, sizeof *e);
    return host_poll_event(e);
}

#if CIV_OBSERVER
/* unit ZF: a zoom command of the window menu n times */
static void zf_steps(unsigned id, int n)
{
    while (n-- > 0) {
        (void)hw_window_message(WM_SYSCOMMAND, id, 0);
    }
}
#endif

static void drain(void)
{
    HostEvent e;
    while (next_event(&e)) {
    }
}

static void test_dirs(void)
{
    CHECK(hw_refused_dir(L"C:\\civ64-work\\original\\CIVWIN"), "the original directory");
    CHECK(hw_refused_dir(L"C:/civ64-work/ORIGINAL/civwin/"), "case and separators");
    CHECK(!hw_refused_dir(L"<civ64>\\source\\port\\build\\gamedata"), "a copy");
    CHECK(!hw_refused_dir(L"C:\\x\\original\\CIVWIN2"), "a longer name");
    CHECK(hw_options_pick_test(), "Options: a card's pick runs once when its closing dialog clicks the card again "
                                  "(GAMEDATA-61 fix: Cancel and a refused file end the pick)");
    CHECK(hw_refused_dir(L"\\\\?\\C:\\civ64-work\\original\\CIVWIN"),
          "a final path (the \\\\?\\ form of GetFinalPathNameByHandleW; audit A5)");
    CHECK(!hw_valid_relpath("CON") && !hw_valid_relpath("nul.sav") && !hw_valid_relpath("Com1.SAV") &&
              !hw_valid_relpath("LPT9") && !hw_valid_relpath("sub\\aux.txt") &&
              !hw_valid_relpath("con ") && !hw_valid_relpath("PRN."),
          "DOS device names are not file names (audit A6)");
    CHECK(hw_valid_relpath("CONQUEST.SAV") && hw_valid_relpath("COM.SAV") && hw_valid_relpath("LPT0") &&
              hw_valid_relpath("NULL.TXT") && hw_valid_relpath("CIVILIZ0.SAV"),
          "names that only begin like a device are file names");
    CHECK(hw_valid_relpath("CIV.PRF") && hw_valid_relpath("SUB\\GAME1.SAV"), "relative names");
    CHECK(!hw_valid_relpath("..\\CIV.PRF") && !hw_valid_relpath("C:CIV.PRF") &&
              !hw_valid_relpath("\\CIV.PRF") && !hw_valid_relpath("/CIV.PRF") &&
              !hw_valid_relpath("*.SAV") && !hw_valid_relpath("") &&
              !hw_valid_relpath("A\x01.TXT"),
          "refused names");
}

static void test_files(const char *outdir)
{
    char dir[1024];
    wchar_t wdir[1024];
    char names[8][13];
    char buf[16];
    int fid;
    int n;
    snprintf(dir, sizeof dir, "%s\\win32-files", outdir);
    (void)_mkdir(dir);
    MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, 1024);
    CHECK(hw_set_datadir(wdir) == 0, "data directory");
    (void)host_file_delete("T1.DAT");
    (void)host_file_delete("T2.SAV");
    CHECK(host_file_open("T1.DAT", HOST_OPEN_READ, 0, 0) == -1, "absent file: -1");
    fid = host_file_open("T1.DAT", HOST_OPEN_RW, 1, 1);
    CHECK(fid >= 0, "create");
    CHECK(host_file_write(fid, "ABCDEFGHIJ", 10u) == 10, "write 10");
    CHECK(host_file_size(fid) == 10, "size 10: %d", host_file_size(fid));
    CHECK(host_file_seek(fid, 4, 0) == 4, "seek set");
    CHECK(host_file_seek(fid, 2, 1) == 6, "seek cur");
    CHECK(host_file_seek(fid, -1, 2) == 9, "seek end");
    CHECK(host_file_seek(fid, 3, 0) == 3 && host_file_truncate(fid) == 0 &&
              host_file_size(fid) == 3,
          "truncate at 3");
    CHECK(host_file_seek(fid, 0, 0) == 0 && host_file_read(fid, buf, 16u) == 3 &&
              memcmp(buf, "ABC", 3) == 0,
          "read back");
    CHECK(host_file_read(fid, buf, 16u) == 0, "end of file: 0");
    CHECK(host_file_close(fid) == 0 && host_file_close(fid) == -1, "close once");
    CHECK(host_file_read(fid, buf, 1u) == -1, "closed id: -1");
    fid = host_file_open("T1.DAT", HOST_OPEN_WRITE, 1, 0);
    CHECK(fid >= 0 && host_file_size(fid) == 3, "open existing for writing keeps it");
    CHECK(host_file_close(fid) == 0, "close");
    fid = host_file_open("T2.SAV", HOST_OPEN_WRITE, 1, 1);
    CHECK(fid >= 0 && host_file_close(fid) == 0, "second file");
    CHECK(host_file_exists("T1.DAT") && !host_file_exists("T3.DAT"), "exists");
    n = host_dir_list("", "*.SAV", names, 8);
    CHECK(n == 1 && strcmp(names[0], "T2.SAV") == 0, "list *.SAV: %d %s", n, n ? names[0] : "");
    n = host_dir_list("", "*.*", names, 8);
    CHECK(n == 2, "list *.*: %d", n);
    CHECK(host_file_open("..\\ESCAPE.DAT", HOST_OPEN_WRITE, 1, 1) == -1 &&
              host_file_exists("..\\win32-files\\T1.DAT") == 0,
          "a path out of the data directory is refused");
    CHECK(host_file_delete("T1.DAT") == 0 && !host_file_exists("T1.DAT"), "delete");
    CHECK(host_file_delete("T1.DAT") == -1, "delete absent: -1");
    CHECK(host_file_delete("T2.SAV") == 0, "delete second");
}

static void test_time(void)
{
    HostDateTime t;
    uint64_t a = host_now_us();
    uint64_t b;
    host_local_datetime(&t);
    CHECK(t.year >= 2020u && t.month >= 1u && t.month <= 12u && t.day >= 1u && t.day <= 31u &&
              t.dow <= 6u && t.hour <= 23u && t.minute <= 59u && t.second <= 59u &&
              t.hundredths <= 99u,
          "local date and time %u-%u-%u", t.year, t.month, t.day);
    host_sleep_until_us(a + 20000u);
    b = host_now_us();
    CHECK(b >= a + 19000u && b < a + 500000u, "sleep until +20 ms: %llu us",
          (unsigned long long)(b - a));
    a = host_now_us();
    host_sleep_until_us(a - 1000u);
    CHECK(host_now_us() - a < 5000u, "a past time does not wait");
}

static void test_chars(void)
{
    CHECK(hw_char_1252('A') == 0x41, "A");
    CHECK(hw_char_1252(0x20ACu) == 0x80, "euro sign: 0x80");
    CHECK(hw_char_1252(0x0152u) == 0x8C, "OE ligature: 0x8C");
    CHECK(hw_char_1252(0x00E9u) == 0xE9, "e acute: 0xE9");
    CHECK(hw_char_1252(0x011Fu) == -1, "g breve has no 1252 code");
    CHECK(hw_char_1252(0x4E00u) == -1 && hw_char_1252(0u) == -1, "no code");
}

static void test_window(void)
{
    static uint8_t screen[640u * 480u];
    static uint8_t rgb[768];
    const uint32_t *px;
    HostEvent e;
    uint32_t dropped;
    int i;
    CHECK(hw_create_window(2, 0) == 0 && hw_window() != NULL && hw_scale() == 2,
          "hidden window, scale 2");
    if (hw_window() == NULL) {
        return;
    }
    drain();
    for (i = 0; i < 256; i++) {
        rgb[3 * i] = (uint8_t)i;
        rgb[3 * i + 1] = (uint8_t)(255 - i);
        rgb[3 * i + 2] = (uint8_t)(i ^ 0x55);
    }
    /* extension S1: the core's present goes through present/ (present_core), which converts the
     * dirty rectangle into the logical frame and draws it into the client's picture; at scale 2
     * (integer policy) each logical pixel is a 2x2 block of the 1280x960 picture */
    memset(screen, 7, sizeof screen);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
    px = present_shown_frame()->px;
    CHECK(px != NULL && px[0] == ((7u << 16) | (248u << 8) | (7u ^ 0x55u)), "palette to BGRX");
    screen[10u * 640u + 20u] = 200;
    screen[11u * 640u + 20u] = 201;
    present_core(screen, 640, 480, rgb, 20, 10, 21, 11);
    CHECK(px[10u * 640u + 20u] == ((200u << 16) | (55u << 8) | (200u ^ 0x55u)) &&
              (px[11u * 640u + 20u] & 0xFFFFFFu) == ((7u << 16) | (248u << 8) | (7u ^ 0x55u)),
          "only the dirty rectangle is converted");
    present_core(screen, 640, 480, rgb, -5, -5, 700, 500);
    CHECK((px[11u * 640u + 20u] >> 16) == 201u, "an oversized rectangle is clipped");
    {
        int vw = 0;
        int vh = 0;
        const uint32_t *v = hw_pixels();
        hw_view_size(&vw, &vh);
        CHECK(v != NULL && vw == 1280 && vh == 960 && v[20u * 1280u + 40u] == px[10u * 640u + 20u] &&
                  v[21u * 1280u + 41u] == px[10u * 640u + 20u] &&
                  v[22u * 1280u + 40u] == px[11u * 640u + 20u],
              "the client's picture shows 2x2 blocks (%dx%d)", vw, vh);
    }

    (void)hw_window_message(WM_KEYDOWN, 0x26u, (intptr_t)(1 | (0x48 << 16) | (1 << 24)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == 0x26u && e.scan == 0x148u &&
              e.ch == 0u,
          "VK_UP down: scan 0x148, no character");
    (void)hw_window_message(WM_KEYUP, 0x26u, (intptr_t)(1 | (0x48 << 16) | (1 << 24) | (3 << 30)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == 0x26u && e.scan == 0x148u,
          "VK_UP up");
    (void)hw_window_message(WM_KEYDOWN, 0x0Du, (intptr_t)(1 | (0x1C << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == 0x0Du &&
              (e.ch == 0u || e.ch == (0x8000u | 0x0Du)),
          "Enter down, its translation: 0x%04X", e.ch);
    drain();
    dropped = hw_dropped_chars();
    (void)hw_window_message(WM_CHAR, 0x20ACu, 1);
    CHECK(next_event(&e) && e.type == HOST_EV_CHAR && e.ch == 0x80u, "WM_CHAR euro: 0x80");
    (void)hw_window_message(WM_CHAR, 0x4E00u, 1);
    CHECK(!next_event(&e) && hw_dropped_chars() == dropped + 1u, "a character without a code");
    (void)hw_window_message(WM_MOUSEMOVE, 0u, (intptr_t)(100 | (61 << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 50 && e.y == 30 &&
              e.buttons == 0u,
          "mouse at (100,61) / 2: (%d,%d)", e.x, e.y);
    /* extension S2 (F100): a press outside the image is not delivered, so this press is on the
     * image's last column; its release outside (captured) is delivered at the clamped point */
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, (intptr_t)(1279 | (3 << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 639 && e.y == 1 &&
              e.buttons == (MK_LBUTTON | MK_SHIFT),
          "button down on the last column: (%d,%d) %u", e.x, e.y, e.buttons);
    (void)hw_window_message(WM_LBUTTONUP, 0u, (intptr_t)(0xFFF0 | (20 << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONUP && e.x == 0 && e.y == 10,
          "negative x (captured) clamped to 0: (%d,%d)", e.x, e.y);
    (void)hw_window_message(WM_RBUTTONDOWN, MK_RBUTTON, (intptr_t)(10 | (10 << 16)));
    (void)hw_window_message(WM_RBUTTONUP, 0u, (intptr_t)(10 | (10 << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_RBUTTONDOWN && e.buttons == MK_RBUTTON &&
              next_event(&e) && e.type == HOST_EV_RBUTTONUP,
          "right button");
    CHECK(hw_window_message(WM_SYSCOMMAND, SC_KEYMENU, 0) == 0 && !next_event(&e),
          "SC_KEYMENU: no host menu, no event");
    /* extension UX1: WM_CLOSE no longer asks the game (HOST_EV_QUIT); before the game window it ends
     * civ64 at once, so it is exercised in child processes (test_exit) */
    CHECK(hw_exit_state() == HW_IN_SETUP && hw_exit_decide(hw_exit_state(), HW_QUIT_WM_CLOSE) == HW_EXIT_NOW &&
              !next_event(&e),
          "UX1: before the game window a WM_CLOSE would exit at once (not sent here)");
    /* focus lost with Alt down (Alt+Tab): a Tab press, then every held key released (P5MT-2) */
    (void)hw_window_message(WM_KILLFOCUS, 0u, 0);   /* Enter above is still down */
    drain();
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, (intptr_t)(1 | (0x2A << 16)));
    drain();
    (void)hw_window_message(WM_KILLFOCUS, 0u, 0);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_TAB && e.scan == 0x0Fu &&
              next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_TAB &&
              next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_SHIFT && e.scan == 0x2Au &&
              next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_MENU && e.scan == 0x38u &&
              !next_event(&e),
          "focus lost: Tab, then Tab, Shift and Alt released");
    (void)hw_window_message(WM_KILLFOCUS, 0u, 0);
    CHECK(!next_event(&e), "focus lost again: nothing held, nothing released");
    /* the capture taken away while a button is down: released where the mouse was (P5MT-2) */
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON, (intptr_t)(40 | (60 << 16)));
    drain();
    (void)hw_window_message(WM_CAPTURECHANGED, 0u, 0);
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONUP && e.x == 20 && e.y == 30 &&
              e.buttons == 0u && !next_event(&e),
          "capture lost: the left button released at (%d,%d)", e.x, e.y);
    (void)ReleaseCapture();
    CHECK(!next_event(&e), "no second release");
    host_set_cursor(NULL, 0u, 32512u);
    host_set_cursor(NULL, 0u, 0u);
    CHECK(hw_window_message(WM_SETCURSOR, (uintptr_t)hw_window(), HTCLIENT) == TRUE,
          "WM_SETCURSOR in the client area is answered");
}

/* ---- extension S2 (7.2): window, full screen, DPI, cursor, chords, system menu, presented dumps -- */
static int g_hook_calls;
static void hook(void)
{
    g_hook_calls++;
}

static int g_ams_last = -2;              /* extension AMS: the item's hook */

static void ams_hook(int on)
{
    g_ams_last = on;
}

/* OPT-AUDIO-CORE-03: a test player that has alex.wav only, a WAV made for each play (malloc'd, the host frees it) */
static int g_clip_calls;
static int g_clip_ctx;
static void *g_clip_ctx_seen;
static int g_audio_last = -2;            /* the audio hook's source */

static int test_clip(void *ctx, int e, const uint8_t **wav, uint32_t *n, uint8_t **own)
{
    static const uint8_t tone[48] = {'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0,
                                     0, 0, 1, 0, 1, 0, 0x11, 0x2B, 0, 0, 0x11, 0x2B, 0, 0, 1, 0, 8, 0, 'd', 'a',
                                     't', 'a', 4, 0, 0, 0, 128, 128, 128, 128};
    g_clip_calls++;
    g_clip_ctx_seen = ctx;
    *own = NULL;
    if (e != paudio_event_of("alex.wav") || (*own = (uint8_t *)malloc(sizeof tone)) == NULL) {
        return -1;
    }
    memcpy(*own, tone, sizeof tone);
    *wav = *own;
    *n = (uint32_t)sizeof tone;
    return 0;
}

static void audio_hook(int source)
{
    g_audio_last = source;
}

/* OPT-AUDIO-IBM-04: a test stream player that keeps the ids it is given */
static int g_st_ids[8];
static int g_st_nids;
static void *g_st_ctx_seen;
static int g_st_ctx;

static size_t test_render(void *ctx, int16_t *pcm, size_t frames)
{
    (void)ctx;
    memset(pcm, 0, frames * sizeof *pcm);
    return frames;
}

static volatile LONG g_st_renders;       /* counted on the stream's thread */

static size_t count_render(void *ctx, int16_t *pcm, size_t frames)
{
    (void)ctx;
    (void)InterlockedIncrement(&g_st_renders);
    memset(pcm, 0, frames * sizeof *pcm);
    return frames / 2u;                      /* the host fills the rest with silence */
}

static void test_event(void *ctx, int id)
{
    g_st_ctx_seen = ctx;
    if (g_st_nids < 8) {
        g_st_ids[g_st_nids] = id;
    }
    g_st_nids++;
}

/* the hidden window's client set to cw x ch */
static void set_client(int cw, int ch)
{
    HWND h = (HWND)hw_window();
    RECT r = {0, 0, cw, ch};
    (void)AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE,
                                   (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE), GetDpiForWindow(h));
    (void)SetWindowPos(h, NULL, 0, 0, r.right - r.left, r.bottom - r.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static intptr_t lp(int x, int y)
{
    return (intptr_t)((uint32_t)(uint16_t)x | ((uint32_t)(uint16_t)y << 16));
}

/* item id's check mark in menu m; 0 for an item the menu does not have (GetMenuState's -1 has every bit set, so a
 * bare mask would call a missing item checked and grayed) */
static int marked(HMENU m, unsigned id)
{
    UINT st = GetMenuState(m, id, MF_BYCOMMAND);
    return st != (UINT)-1 && (st & MF_CHECKED) != 0u;
}

/* Since the Options dialog (2026-10-28) the window menu marks only Full screen and the zoom items (hw_update_menu);
 * the other choices are the Options dialog's controls, which quiet mode never opens, so the tests read the state
 * those controls show (host_options.inc opt_refresh):
 *   the profile to come: the pending request's, else the visible one (the Graphics page's selected style; HM's
 *     radio mark of Windows graphics / DOS graphics);
 *   the filters apply: fit without 1:1 (HM grayed the filter items under integer; since OPT-STATE-005 the Options
 *     page enables them whenever Fit is chosen or the shown frame is fitted, so this is the policy, not a control). */
static int profile_to_come(void)
{
    int p = present_profile_pending();
    return p >= 0 ? p : present_profile_visible();
}

static int filters_apply(void)
{
    int policy;
    int filter;
    int aspect;
    present_get_options(&policy, &filter, &aspect);
    return policy == PRESENT_FIT && !present_one_to_one();
}

/* a 32x32 monochrome Windows 3.x cursor resource, hotspot (5, 7) */
static void make_cursor_res(uint8_t res[4 + 40 + 8 + 256])
{
    int i;
    memset(res, 0, 4 + 40 + 8 + 256);
    res[0] = 5;
    res[2] = 7;
    res[4] = 40;
    res[8] = 32;
    res[12] = 64;
    res[16] = 1;
    res[18] = 1;
    res[4 + 40 + 4] = 0xFF;                    /* colour 1 white */
    res[4 + 40 + 5] = 0xFF;
    res[4 + 40 + 6] = 0xFF;
    for (i = 0; i < 128; i++) {
        res[4 + 40 + 8 + i] = (uint8_t)(i & 1 ? 0x0F : 0xF0);   /* XOR */
        res[4 + 40 + 8 + 128 + i] = (uint8_t)(i < 64 ? 0x00 : 0xFF); /* AND */
    }
}

/* a cursor's hot spot and size; *bits its colour bitmap's depth (0: monochrome) when bits is not NULL */
static int cursor_info(HCURSOR c, int *hx, int *hy, int *w, int *h, int *bits)
{
    ICONINFO ii;
    BITMAP bm;
    if (c == NULL || !GetIconInfo(c, &ii)) {
        return 0;
    }
    *hx = (int)ii.xHotspot;
    *hy = (int)ii.yHotspot;
    *w = *h = 0;
    if (ii.hbmMask != NULL && GetObjectW(ii.hbmMask, sizeof bm, &bm) != 0) {
        *w = bm.bmWidth;
        *h = ii.hbmColor == NULL ? bm.bmHeight / 2 : bm.bmHeight;
    }
    if (bits != NULL) {
        *bits = ii.hbmColor != NULL && GetObjectW(ii.hbmColor, sizeof bm, &bm) != 0 ? (int)bm.bmBitsPixel : 0;
    }
    if (ii.hbmMask != NULL) {
        DeleteObject(ii.hbmMask);
    }
    if (ii.hbmColor != NULL) {
        DeleteObject(ii.hbmColor);
    }
    return 1;
}

static int cursor_hotspot(int *hx, int *hy, int *w, int *h)
{
    return cursor_info((HCURSOR)hw_cursor(), hx, hy, w, h, NULL);
}

static void test_window_s2(const char *outdir)
{
    static uint8_t screen[640u * 480u];
    static uint8_t rgb[768];
    static uint8_t cur[4 + 40 + 8 + 256];
    HWND h = (HWND)hw_window();
    HMENU m;
    HostEvent e;
    MINMAXINFO mm;
    RECT wr;
    RECT dr;
    int l;
    int t;
    int r;
    int b;
    int vw;
    int vh;
    int kx;
    int ky;
    int hx = 0;
    int hy = 0;
    int cw = 0;
    int ch = 0;
    int policy;
    int filter;
    int aspect;
    LONG_PTR style;
    if (h == NULL) {
        return;
    }
    hw_set_settings_hook(hook);
    /* style, minimum size, maximize */
    style = GetWindowLongPtrW(h, GWL_STYLE);
    CHECK((style & WS_OVERLAPPEDWINDOW) == WS_OVERLAPPEDWINDOW && (style & WS_MAXIMIZEBOX) != 0,
          "WS_OVERLAPPEDWINDOW with a maximize box");
    memset(&mm, 0, sizeof mm);
    (void)hw_window_message(WM_GETMINMAXINFO, 0u, (intptr_t)&mm);
    {
        RECT a = {0, 0, 640, 480};
        (void)AdjustWindowRectExForDpi(&a, (DWORD)style, FALSE, (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE),
                                       GetDpiForWindow(h));
        CHECK(mm.ptMinTrackSize.x == a.right - a.left && mm.ptMinTrackSize.y == a.bottom - a.top,
              "minimum window: a 640x480 client (%ld x %ld)", mm.ptMinTrackSize.x, mm.ptMinTrackSize.y);
    }
    /* full screen: WS_POPUP over the monitor, not topmost; leaving restores */
    GetWindowRect(h, &wr);
    hw_set_fullscreen(1);
    hw_full_rect(&l, &t, &r, &b);
    GetWindowRect(h, &dr);
    hw_view_size(&vw, &vh);
    style = GetWindowLongPtrW(h, GWL_STYLE);
    CHECK(hw_fullscreen() && (style & WS_POPUP) != 0 && (style & WS_CAPTION) != WS_CAPTION &&
              (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0 && dr.left == l &&
              dr.top == t && dr.right == r && dr.bottom == b && vw == r - l && vh == b - t,
          "full screen covers the monitor %d,%d..%d,%d (view %dx%d)", l, t, r, b, vw, vh);
    hw_set_fullscreen(0);
    GetWindowRect(h, &dr);
    hw_view_size(&vw, &vh);
    style = GetWindowLongPtrW(h, GWL_STYLE);
    CHECK(!hw_fullscreen() && (style & WS_OVERLAPPEDWINDOW) == WS_OVERLAPPEDWINDOW &&
              (style & WS_POPUP) == 0 && EqualRect(&dr, &wr) && vw == 1280 && vh == 960,
          "leaving full screen restores style and placement (view %dx%d)", vw, vh);
    /* chords: Alt+Enter toggles full screen; neither its Alt nor its Enter reaches the game */
    drain();
    g_hook_calls = 0;
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
    (void)hw_window_message(WM_SYSKEYDOWN, VK_RETURN, (intptr_t)(1 | (0x1C << 16) | (1 << 29)));
    (void)hw_window_message(WM_SYSKEYDOWN, VK_RETURN,
                            (intptr_t)(1 | (0x1C << 16) | (1 << 29) | (1 << 30)));
    (void)hw_window_message(WM_SYSKEYUP, VK_RETURN,
                            (intptr_t)(1 | (0x1C << 16) | (1 << 29) | (3u << 30)));
    (void)hw_window_message(WM_KEYUP, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (3u << 30)));
    CHECK(hw_fullscreen() && !next_event(&e) && g_hook_calls == 1,
          "Alt+Enter: full screen (its repeat ignored), no event reaches the game, setting saved");
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
    (void)hw_window_message(WM_SYSKEYDOWN, VK_RETURN, (intptr_t)(1 | (0x1C << 16) | (1 << 29)));
    (void)hw_window_message(WM_SYSKEYDOWN, 'F', (intptr_t)(1 | (0x21 << 16) | (1 << 29)));
    CHECK(!hw_fullscreen() && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_MENU &&
              e.scan == 0x38u && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == 'F' &&
              !next_event(&e),
          "Alt+Enter, then Alt+F: Alt is delivered before F");
    (void)hw_window_message(WM_SYSKEYUP, VK_RETURN, (intptr_t)(1 | (0x1C << 16) | (1 << 29) | (3u << 30)));
    (void)hw_window_message(WM_SYSKEYUP, 'F', (intptr_t)(1 | (0x21 << 16) | (1 << 29) | (3u << 30)));
    (void)hw_window_message(WM_KEYUP, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (3u << 30)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == 'F' && next_event(&e) &&
              e.type == HOST_EV_KEYUP && e.vk == VK_MENU && !next_event(&e),
          "the chord's Enter release is not delivered; F and Alt releases are");
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
    CHECK(!next_event(&e), "an Alt press is held back");
    (void)hw_window_message(WM_SYSKEYUP, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (3u << 30)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_MENU && next_event(&e) &&
              e.type == HOST_EV_KEYUP && e.vk == VK_MENU && !next_event(&e),
          "Alt alone: its press and release reach the game (the menu bar's key)");
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
    (void)hw_window_message(WM_KILLFOCUS, 0u, 0);
    CHECK(!next_event(&e), "focus lost with a held-back Alt: nothing delivered");
    /* the window's commands (the Options dialog's, civ_command): policy, filter, aspect, full screen */
    m = GetSystemMenu(h, FALSE);
    g_hook_calls = 0;
    (void)hw_window_message(WM_SYSCOMMAND, 0x1020u, 0);
    present_get_options(&policy, &filter, &aspect);
    CHECK(policy == PRESENT_FIT && filters_apply() && g_hook_calls == 1,
          "the command 0x1020: fit (the filters apply, the Options dialog's enabled; saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1050u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&policy, &filter, &aspect);
    CHECK(filter == PRESENT_SHARP && aspect == PRESENT_ASPECT_4_3 && g_hook_calls == 3,
          "the commands 0x1050, 0x1060: sharp, 4:3 (each saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1010u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1040u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&policy, &filter, &aspect);
    CHECK(policy == PRESENT_INTEGER && filter == PRESENT_NEAREST && aspect == PRESENT_SQUARE && !filters_apply(),
          "the commands: back to integer (the filters do not apply), nearest, square");
    /* MODERN-47: the Options dialog's "Draw popup content at" 2x, 3x, 1x (the commands 0x11F0, 0x1200, 0x11E0) */
    g_hook_calls = 0;
    (void)hw_window_message(WM_SYSCOMMAND, 0x11F0u, 0);
    CHECK(present_popup_scale() == 2 && g_hook_calls == 1, "the command 0x11F0: popups at 2x (saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1200u, 0);
    CHECK(present_popup_scale() == 3 && g_hook_calls == 2, "the command 0x1200: popups at 3x (saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x11E0u, 0);
    CHECK(present_popup_scale() == 1 && g_hook_calls == 3, "the command 0x11E0: popups at 1x again (saved)");
    /* MODERN-56: "Draw World Map and Status Windows at" 2x, 3x, 1x (the commands 0x1220, 0x1230, 0x1210) */
    (void)hw_window_message(WM_SYSCOMMAND, 0x1220u, 0);
    CHECK(present_tool_scale() == 2 && g_hook_calls == 4, "the command 0x1220: the tool windows at 2x (saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1230u, 0);
    CHECK(present_tool_scale() == 3 && g_hook_calls == 5, "the command 0x1230: the tool windows at 3x (saved)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1210u, 0);
    CHECK(present_tool_scale() == 1 && g_hook_calls == 6 && present_popup_scale() == 1,
          "the command 0x1210: the tool windows at 1x again (saved), the popups' option untouched");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1070u, 0);
    CHECK(hw_fullscreen() && marked(m, 0x1070u), "system menu: full screen, checked");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1070u, 0);
    CHECK(!hw_fullscreen() && !marked(m, 0x1070u), "system menu: windowed again, unchecked");
    {
        /* F108: About... below a separator; stretch (0x1030) is gone (F105); in quiet mode the About box
         * does not open and changes no setting.  Since UX1 the last item is SC_CLOSE below About... and a
         * separator.  Since the Options dialog (2026-10-28; HM's submenus and AMS's item gone): above About...
         * and its separator the three zoom items, a separator, Options... and a separator, then Full screen;
         * test_hm checks every item and text. */
        wchar_t s[32];
        wchar_t o[32];
        int n = GetMenuItemCount(m);
        s[0] = L'\0';
        o[0] = L'\0';
        (void)GetMenuStringW(m, (UINT)(n - 3), s, 32, MF_BYPOSITION);
        (void)GetMenuStringW(m, (UINT)(n - 12), o, 32, MF_BYPOSITION);
        g_hook_calls = 0;
        (void)hw_window_message(WM_SYSCOMMAND, 0x1080u, 0);
        CHECK(n >= 14 && GetMenuItemID(m, n - 1) == SC_CLOSE &&
                  (GetMenuState(m, (UINT)(n - 2), MF_BYPOSITION) & MF_SEPARATOR) != 0 &&
                  GetMenuItemID(m, n - 3) == 0x1080u && wcscmp(s, HM_ABOUT) == 0 &&
                  (GetMenuState(m, (UINT)(n - 4), MF_BYPOSITION) & MF_SEPARATOR) != 0 &&
                  GetMenuItemID(m, n - 5) == 0x10E0u && GetMenuItemID(m, n - 6) == 0x10D0u &&
                  GetMenuItemID(m, n - 7) == 0x10C0u &&
                  (GetMenuState(m, (UINT)(n - 8), MF_BYPOSITION) & MF_SEPARATOR) != 0 &&
                  GetSubMenu(m, n - 9) != NULL && GetSubMenu(m, n - 10) != NULL &&   /* FORUM-63: the Save States */
                  (GetMenuState(m, (UINT)(n - 11), MF_BYPOSITION) & MF_SEPARATOR) != 0 &&
                  GetMenuItemID(m, n - 12) == 0x1180u && wcscmp(o, HM_OPTIONS) == 0 &&
                  (GetMenuState(m, (UINT)(n - 13), MF_BYPOSITION) & MF_SEPARATOR) != 0 &&
                  GetMenuItemID(m, n - 14) == 0x1070u &&
                  GetMenuState(m, 0x1030u, MF_BYCOMMAND) == (UINT)-1 && g_hook_calls == 0,
              "system menu: Close last (UX1), About... above it under a separator, the zoom items under a separator, "
              "the Save States' two submenus (FORUM-63) under a separator, Options... between separators, then Full screen; "
              "no Stretch item");
        CHECK(wcscmp(hw_about_title(), L"About Sid Meier's Civilization 64bit v1.3.7") == 0,
              "the About box's title is the user's (LP; v1.3.7 since FIX137)");
        CHECK(wcscmp(hw_about_url(), L"https://github.com/Buyukcaglar/Civ64") == 0,
              "PAU1: the About box's link is the user's Civ64 repository");
        {
            const wchar_t *lic = hw_about_license();
            CHECK(lic != NULL &&
                      wcsstr(lic, L"The licence covers this port's own code (Sid Meier's Civilization "
                                  L"64bit). Sid Meier's Civilization, its program and its data belong "
                                  L"to their owners; they are not part of this software, which needs a "
                                  L"copy of the original game to run.") != NULL &&
                      wcsstr(lic, L"Copyright (c) 2026 Onur BUYUKCAGLAR") != NULL &&
                      wcsstr(lic, L"IN NO EVENT SHALL THE AUTHORS") != NULL,
                  "the About box's licence text names this host application (LP); the MIT body and "
                  "the copyright line are as before");
        }
        {
            wchar_t caption[96];
            caption[0] = L'\0';
            (void)GetWindowTextW(h, caption, (int)(sizeof caption / sizeof caption[0]));
            CHECK(wcscmp(caption, L"Sid Meier's Civilization 64bit") == 0,
                  "the host window's title bar text is the user's (LP): \"%ls\"", caption);
            CHECK(strcmp(HOST_CAPTION, "Sid Meier's Civilization 64bit") == 0 &&
                      wcscmp(HOST_CAPTIONW, L"Sid Meier's Civilization 64bit") == 0 &&
                      wcscmp(caption, HOST_CAPTIONW) == 0,
                  "the message-box caption (HOST_CAPTION, narrow and wide) is the window's title");
        }
    }
    {
        /* UX1 (F112 reversed for the close button): one SC_CLOSE item, the last, enabled (so the
         * caption's close button is), "Close" (extension HM; UX1's "Exit Sid Meier's Civilization 64bit")
         * with Alt+F4, the menu's default item; the standard Close's old place left no two separators in a
         * row; the class has no CS_NOCLOSE */
        int n = GetMenuItemCount(m);
        int i;
        int doubled = 0;
        int closes = 0;
        wchar_t s[64];
        for (i = 0; i < n; i++) {
            if (i > 0 && (GetMenuState(m, (UINT)i, MF_BYPOSITION) & MF_SEPARATOR) != 0u &&
                (GetMenuState(m, (UINT)(i - 1), MF_BYPOSITION) & MF_SEPARATOR) != 0u) {
                doubled = 1;
            }
            closes += GetMenuItemID(m, i) == SC_CLOSE;
        }
        s[0] = L'\0';
        (void)GetMenuStringW(m, SC_CLOSE, s, 64, MF_BYCOMMAND);
        CHECK(closes == 1 && GetMenuItemID(m, n - 1) == SC_CLOSE &&
                  (GetMenuState(m, SC_CLOSE, MF_BYCOMMAND) & (MF_GRAYED | MF_DISABLED)) == 0u &&
                  wcscmp(s, L"&Close\tAlt+F4") == 0 &&
                  wcscmp(s, hw_exit_text(4)) == 0 && GetMenuDefaultItem(m, FALSE, 0u) == SC_CLOSE && !doubled &&
                  (GetClassLongPtrW(h, GCL_STYLE) & CS_NOCLOSE) == 0,
              "system menu: one enabled SC_CLOSE, last, \"%ls\", the default item; no doubled "
              "separator; the class has no CS_NOCLOSE (UX1)", s);
    }
    {
        /* F109: the title bar and the menus follow the system's app mode (AppsUseLightTheme 0:
         * dark), forced either way for the test, and again on WM_SETTINGCHANGE ImmersiveColorSet */
        DWORD v = 1u;
        DWORD n = sizeof v;
        int sys = RegGetValueW(HKEY_CURRENT_USER,
                               L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                               L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &n) == ERROR_SUCCESS && v == 0u;
        int at_start = hw_dark();
        int dark;
        int light;
        hw_set_theme(1);
        dark = hw_dark();
        hw_set_theme(0);
        light = hw_dark();
        (void)hw_window_message(WM_SETTINGCHANGE, 0u, (intptr_t)L"ImmersiveColorSet");
        CHECK(at_start == sys && dark == 1 && light == 0 && hw_dark() == 0,
              "colour preference: the system's at the start; forced dark, light; kept on a change");
        hw_set_theme(-1);
        (void)hw_window_message(WM_SETTINGCHANGE, 0u, (intptr_t)L"ImmersiveColorSet");
        CHECK(hw_dark() == sys, "colour preference: the system's again on WM_SETTINGCHANGE");
    }
    /* presses outside the image (a 1400x960 client: the 1280x960 image at x 60..1339) */
    set_client(1400, 960);
    drain();
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON, lp(10, 100));
    (void)hw_window_message(WM_MOUSEMOVE, MK_LBUTTON, lp(20, 100));
    (void)hw_window_message(WM_LBUTTONUP, 0u, lp(20, 100));
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 0 && e.y == 50 &&
              e.buttons == 0u && !next_event(&e),
          "a press outside the image and its release are not delivered; the move is, clamped");
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON, lp(100, 100));
    (void)hw_window_message(WM_LBUTTONUP, 0u, lp(1390, 100));
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 20 && next_event(&e) &&
              e.type == HOST_EV_LBUTTONUP && e.x == 639 && e.y == 50,
          "a press inside, its release outside: delivered at the clamped point (%d,%d)", e.x, e.y);
    (void)ReleaseCapture();
    drain();
    /* the cursor: whole factors with the hotspot */
    make_cursor_res(cur);
    host_set_cursor(cur, sizeof cur, 0u);
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 2 && ky == 2 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 10 && hy == 14 &&
              cw == 64 && ch == 64,
          "cursor at 2x2: hotspot (%d,%d), %dx%d", hx, hy, cw, ch);
    set_client(700, 500);
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 1 && ky == 1 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 5 && hy == 7 &&
              cw == 32 && ch == 32,
          "cursor remade at 1x1 after the resize: hotspot (%d,%d), %dx%d", hx, hy, cw, ch);
    hw_set_presentation(PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    set_client(1600, 900);                     /* fit: 1200x900, factor 1.875 */
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 2 && ky == 2 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 10 && hy == 14 &&
              cw == 64 && ch == 64,
          "fit 1600x900: cursor factors %dx%d (1.875, nearest whole), hotspot (%d,%d), %dx%d", kx,
          ky, hx, hy, cw, ch);
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    host_set_cursor(NULL, 0u, 32512u);
    /* WM_DPICHANGED: the suggested rectangle is taken; the factors follow the new client */
    {
        RECT s;
        GetWindowRect(h, &s);
        s.right = s.left + 900;
        s.bottom = s.top + 700;
        (void)hw_window_message(WM_DPICHANGED, MAKEWPARAM(144, 144), (intptr_t)&s);
        GetWindowRect(h, &dr);
        hw_view_size(&vw, &vh);
        GetClientRect(h, &wr);
        CHECK(EqualRect(&dr, &s) && vw == wr.right && vh == wr.bottom,
              "WM_DPICHANGED: the suggested rectangle, the view follows (%dx%d)", vw, vh);
    }
    /* --dump-presented: the presented logical frame, a 24-bit BMP of its own size */
    {
        char dir[1100];
        char path[1200];
        wchar_t wdir[CIV64_PATH];
        uint32_t before = hw_presented();
        FILE *f;
        long size = 0;
        uint8_t px[3] = {0, 0, 0};
        snprintf(dir, sizeof dir, "%s\\w32-presented", outdir);
        (void)CreateDirectoryA(dir, NULL);
        (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, CIV64_PATH);
        CHECK(hw_set_presented_dir(wdir) == 0, "--dump-presented directory");
        memset(rgb, 0, sizeof rgb);
        rgb[3 * 9] = 10;
        rgb[3 * 9 + 1] = 20;
        rgb[3 * 9 + 2] = 30;
        memset(screen, 9, sizeof screen);
        present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
        snprintf(path, sizeof path, "%s\\presented-%05u.bmp", dir, (unsigned)hw_frames());
        f = fopen(path, "rb");
        if (f != NULL) {
            (void)fseek(f, 0, SEEK_END);
            size = ftell(f);
            (void)fseek(f, 54, SEEK_SET);
            (void)fread(px, 1, 3, f);
            fclose(f);
        }
        CHECK(hw_presented() == before + 1u && size == 54 + 640 * 3 * 480 && px[0] == 30 &&
                  px[1] == 20 && px[2] == 10,
              "presented-%05u.bmp: %ld bytes, B,G,R %u,%u,%u", (unsigned)hw_frames(), size, px[0],
              px[1], px[2]);
        (void)hw_set_presented_dir(NULL);
    }
    set_client(1280, 960);
    hw_set_settings_hook(NULL);
    drain();
}

/* ---- extension CUR1 (the user's direction of 2026-10-22 about 11:40 UTC): the Windows graphics' menu bar and an
 * open popup show the game's torch cursor, also during a drag that started on the World Map (the window's capture,
 * under which Windows sends no WM_SETCURSOR: the moves themselves choose); elsewhere the game's cursor */
static void test_cur1_host(void)
{
    static uint8_t screen[640u * 480u];
    static uint8_t rgb[768];
    static uint8_t cur[4 + 40 + 8 + 256];
    static uint8_t torch[4 + 40 + 8 + 256];
    HWND h = (HWND)hw_window();
    PresentRect areas[2];
    HostEvent e;
    int ok;
    if (h == NULL) {
        return;
    }
    drain();
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    set_client(1280, 960);
    memset(screen, 5, sizeof screen);
    present_core(screen, 640, 480, rgb, 0, 0, 640, 480);   /* the frame at 2x, (0, 0) */
    make_cursor_res(cur);                      /* the game's cursor (the World Map's target, say) */
    host_set_cursor(cur, sizeof cur, 0u);
    make_cursor_res(torch);
    torch[0] = 3;                              /* the torch: another hot spot */
    torch[2] = 3;
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && hw_menu_cursor() == NULL,
          "CUR1: the Windows graphics, no torch before the game's cursor 129 was seen");
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(600, 60));
    CHECK(!hw_menu_cursor_shown(), "CUR1: no menu areas kept: the game's cursor over the bar's place");
    drain();
    areas[0].l = 168;                          /* the map window's menu bar */
    areas[0].t = 22;
    areas[0].r = 637;
    areas[0].b = 40;
    areas[1].l = 300;                          /* a popup open under it */
    areas[1].t = 40;
    areas[1].r = 420;
    areas[1].b = 200;
    present_menu_test(areas, 2, torch, sizeof torch);
    CHECK(hw_menu_cursor() != NULL && hw_menu_cursor() != hw_cursor(), "CUR1: the torch made, not the game's cursor");
    /* a press on the World Map (frame 50, 60), then dragged onto the bar, into the popup, back to the map */
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON, lp(100, 120));
    CHECK(!hw_menu_cursor_shown(), "CUR1: the press on the World Map: the game's cursor");
    (void)hw_window_message(WM_MOUSEMOVE, MK_LBUTTON, lp(600, 60));
    ok = hw_menu_cursor_shown();
    CHECK(ok && GetCursor() == (HCURSOR)hw_menu_cursor(),
          "CUR1: dragged onto the menu bar (captured, no WM_SETCURSOR): the torch shown (%d)", ok);
    (void)hw_window_message(WM_MOUSEMOVE, MK_LBUTTON, lp(700, 300));
    CHECK(hw_menu_cursor_shown() && GetCursor() == (HCURSOR)hw_menu_cursor(),
          "CUR1: dragged into the open popup: the torch");
    host_set_cursor(cur, sizeof cur, 0u);      /* the game sets its cursor again meanwhile */
    CHECK(hw_menu_cursor_shown(), "CUR1: the game's cursor set again over the popup: the torch stays chosen");
    (void)hw_window_message(WM_MOUSEMOVE, MK_LBUTTON, lp(1000, 600));
    CHECK(!hw_menu_cursor_shown() && GetCursor() == (HCURSOR)hw_cursor(),
          "CUR1: dragged on to the map: the game's cursor again");
    (void)hw_window_message(WM_MOUSEMOVE, MK_LBUTTON, lp(600, 60));
    (void)hw_window_message(WM_LBUTTONUP, 0u, lp(600, 60));
    CHECK(hw_menu_cursor_shown(), "CUR1: released over the bar: the torch");
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 50 && e.y == 60 && next_event(&e) &&
              e.type == HOST_EV_MOUSEMOVE && e.x == 300 && e.y == 30 && next_event(&e) && e.x == 350 && e.y == 150 &&
              next_event(&e) && e.x == 500 && e.y == 300 && next_event(&e) && e.x == 300 && e.y == 30 &&
              next_event(&e) && e.type == HOST_EV_LBUTTONUP && e.x == 300 && e.y == 30 && !next_event(&e),
          "CUR1: the game gets the press, the moves and the release as before (P0)");
    (void)ReleaseCapture();
    /* the menu areas gone (the menu closed): the next move over the old place shows the game's cursor */
    present_menu_test(areas, 0, torch, sizeof torch);
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(600, 60));
    CHECK(!hw_menu_cursor_shown() && GetCursor() == (HCURSOR)hw_cursor(),
          "CUR1: no menu there any more: the game's cursor");
    /* a hidden game cursor stays hidden */
    present_menu_test(areas, 2, torch, sizeof torch);
    host_set_cursor(NULL, 0u, 0u);
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(601, 61));
    CHECK(!hw_menu_cursor_shown(), "CUR1: a hidden game cursor is not replaced");
    present_menu_test(NULL, -1, NULL, 0u);
    host_set_cursor(NULL, 0u, 32512u);
    drain();
}

/* ---- extension D3 (ext-d1-draft-A.md 7.2, 7.3, 8.5, 13.4): the tick clock, a profile's own
 * pointer, the tick dumps.  A test profile in the DOS slot: a 320x200 frame, 8-bit on demand. */
static PresentFrame g_w32_tf;
static int g_w32_indexed;
static uint8_t g_w32_idx[320 * 200];

static int w32_available(const char **reason)
{
    (void)reason;
    return 1;
}

static int w32_shows_core(void)
{
    return 0;
}

static const PresentFrame *w32_frame(PresentRect *damage)
{
    *damage = g_w32_tf.damage;
    memset(&g_w32_tf.damage, 0, sizeof g_w32_tf.damage);
    return &g_w32_tf;
}

static const PresentFrame *w32_peek(void)
{
    return &g_w32_tf;
}

/* extension UX1: the test profile's own pointer on demand (3x3, hot spot (1, 2)), as the DOS one */
static int g_w32_ptr;
static const uint32_t g_w32_ptr_px[9] = {0xFF000000u, 0x00000000u, 0xFFFFFFFFu, 0xFF102030u, 0xFF405060u,
                                         0x00000000u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFF000000u};

static int w32_cursor(PresentCursor *out, int *changed)
{
    *changed = 0;
    if (!g_w32_ptr) {
        return 0;
    }
    out->argb = g_w32_ptr_px;
    out->w = 3;
    out->h = 3;
    out->hx = 1;
    out->hy = 2;
    return 1;
}

static int w32_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768])
{
    int i;
    if (!g_w32_indexed) {
        return 0;
    }
    *px = g_w32_idx;
    *w = 320;
    *h = 200;
    for (i = 0; i < 768; i++) {
        rgb768[i] = (uint8_t)(i / 3);
    }
    return 1;
}

static uint8_t w32_input_frame(void)
{
    return 1u;
}

/* extension UX3: the test profile's square_only (0 unless test_ux3 sets it) */
static int g_w32_square;
static int w32_square_only(void)
{
    return g_w32_square;
}

static const PresentProfile g_w32_tp = {"test", w32_available, NULL, NULL, NULL, NULL, NULL,
                                        w32_shows_core, w32_frame, w32_peek, w32_cursor,
                                        w32_indexed, w32_input_frame, w32_square_only};

/* the BMP's size and bit count, or 0 */
static long bmp_bits(const char *path, int *bits)
{
    uint8_t head[54];
    long size = 0;
    FILE *f = fopen(path, "rb");
    *bits = 0;
    if (f == NULL) {
        return 0;
    }
    if (fread(head, 1, sizeof head, f) == sizeof head) {
        *bits = head[28] | (head[29] << 8);
    }
    (void)fseek(f, 0, SEEK_END);
    size = ftell(f);
    fclose(f);
    return size;
}

static void test_window_d3(const char *outdir)
{
    static uint8_t screen[640u * 480u];
    static uint8_t rgb[768];
    static uint8_t cur[4 + 40 + 8 + 256];
    static const uint32_t px[9] = {0xFF000000u, 0x00000000u, 0xFFFFFFFFu, 0xFF102030u, 0xFF405060u,
                                   0x00000000u, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFF000000u};
    int clk = -1;
    uint32_t period = 0u;
    int hx = 0;
    int hy = 0;
    int cw = 0;
    int ch = 0;
    int kx = 0;
    int ky = 0;
    int policy;
    int filter;
    int aspect;
    if (hw_window() == NULL) {
        return;
    }
    /* the tick's clock (7.2): the host clock at the monitor's period */
    present_get_tick_clock(&clk, &period);
    CHECK(clk == PRESENT_TICK_HOST && period >= 4000u && period <= 41667u,
          "the tick clock: host, period %u us", (unsigned)period);
    (void)hw_window_message(WM_DISPLAYCHANGE, 32u, 0);
    present_get_tick_clock(&clk, &period);
    CHECK(clk == PRESENT_TICK_HOST && period >= 4000u && period <= 41667u,
          "WM_DISPLAYCHANGE: read again, period %u us", (unsigned)period);
    /* host_set_cursor_pixels (8.5): scaled by the pointer factors (extension UX1b over the 640x480
     * frame: the mean, a half up, of twice the Windows cursor's factors and the Windows cursor's), the
     * hot spot too */
    set_client(1280, 960);
    host_set_cursor_pixels(px, 3, 3, 1, 2);
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 3 && ky == 3 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 && hy == 6 &&
              cw == 9 && ch == 9,
          "a profile's pointer at 3x3 (the mean of 4 and 2): hot spot (%d,%d), %dx%d", hx, hy, cw, ch);
    set_client(700, 500);
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 2 && ky == 2 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 2 && hy == 4 &&
              cw == 6 && ch == 6,
          "made again at 2x2 after the resize (the mean of 2 and 1, a half up): hot spot (%d,%d), %dx%d", hx, hy,
          cw, ch);
    set_client(1280, 960);
    CHECK(cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 && hy == 6 && cw == 9 && ch == 9,
          "and at 3x3 again: hot spot (%d,%d), %dx%d", hx, hy, cw, ch);
    make_cursor_res(cur);
    host_set_cursor(cur, sizeof cur, 0u);
    CHECK(cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 10 && hy == 14 && cw == 64 && ch == 64,
          "the game's cursor replaces it: hot spot (%d,%d), %dx%d", hx, hy, cw, ch);
    host_set_cursor_pixels(NULL, 0, 0, 0, 0);
    CHECK(hw_cursor() == NULL, "a NULL pointer hides the cursor");
    host_set_cursor(NULL, 0u, 32512u);
    set_client(1280, 960);
    /* --dump-presented (7.3): presented-NNNNN.bmp under the Windows profile, unchanged;
     * tick-NNNNN.bmp of the VIEW and TICK shows of a profile that does not show the core frame:
     * 24-bit, or 8-bit when it has an 8-bit form */
    {
        char dir[1100];
        char path[1200];
        wchar_t wdir[CIV64_PATH];
        uint32_t ticks = hw_ticks_dumped();
        int bits = 0;
        long size;
        snprintf(dir, sizeof dir, "%s\\w32-presented-d3", outdir);
        (void)CreateDirectoryA(dir, NULL);
        (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, CIV64_PATH);
        CHECK(hw_set_presented_dir(wdir) == 0, "--dump-presented directory");
        memset(rgb, 0x40, sizeof rgb);
        memset(screen, 3, sizeof screen);
        present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
        snprintf(path, sizeof path, "%s\\presented-%05u.bmp", dir, (unsigned)hw_frames());
        size = bmp_bits(path, &bits);
        CHECK(hw_presented() == 1u && size == 54 + 640 * 3 * 480 && bits == 24 &&
                  hw_ticks_dumped() == ticks,
              "Windows: presented-NNNNN.bmp 24-bit (%ld bytes, %d bits), no tick dump", size, bits);
        present_frame_init(&g_w32_tf, 320, 200);
        present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
        CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "the test profile visible");
        snprintf(path, sizeof path, "%s\\tick-%05u.bmp", dir, (unsigned)hw_ticks_dumped());
        size = bmp_bits(path, &bits);
        CHECK(hw_ticks_dumped() == ticks + 1u && size == 54 + 320 * 3 * 200 && bits == 24,
              "its VIEW show: tick-%05u.bmp 24-bit (%ld bytes, %d bits)",
              (unsigned)hw_ticks_dumped(), size, bits);
        present_core(screen, 640, 480, rgb, 0, 0, 640, 480);
        CHECK(hw_presented() == 1u, "a core present while it is visible: no presented-NNNNN.bmp");
        g_w32_indexed = 1;
        present_get_options(&policy, &filter, &aspect);
        present_set_options(policy, filter, aspect);      /* the whole client again: VIEW */
        snprintf(path, sizeof path, "%s\\tick-%05u.bmp", dir, (unsigned)hw_ticks_dumped());
        size = bmp_bits(path, &bits);
        CHECK(hw_ticks_dumped() == ticks + 2u && size == 54 + 1024 + 320 * 200 && bits == 8,
              "an 8-bit frame: tick-%05u.bmp 8-bit (%ld bytes, %d bits)",
              (unsigned)hw_ticks_dumped(), size, bits);
        g_w32_indexed = 0;
        present_profile_register(PRESENT_PROFILE_DOS, NULL);
        present_set_options(policy, filter, aspect);      /* the Windows frame again */
        present_frame_free(&g_w32_tf);
        (void)hw_set_presented_dir(NULL);
    }
}

/* ---- extensions UX1, UX1b: the DOS pointer's size.  The test profile's own pointer is made at
 * present_pointer_factors: since UX1b the mean, a half up, of the Windows game cursor's factors (UX1)
 * and the factors before UX1 (over the 320x200 frame its own about twice larger ones; over a 640x480
 * frame, the A frame, twice the Windows cursor's); the hot spot follows; a resize and the 640x480
 * frame make it again. */
static void test_ux1_pointer(void)
{
    const PresentLayout *L;
    int policy;
    int filter;
    int aspect;
    int kx = 0;
    int ky = 0;
    int hx = 0;
    int hy = 0;
    int cw = 0;
    int ch = 0;
    int fx = 0;
    int fy = 0;
    if (hw_window() == NULL) {
        return;
    }
    present_get_options(&policy, &filter, &aspect);
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    set_client(1280, 960);
    present_frame_init(&g_w32_tf, 320, 200);
    g_w32_ptr = 1;
    present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "UX1: the test profile visible");
    L = present_view_layout();
    present_cursor_factors_of(L, &fx, &fy);
    hw_cursor_factors(&kx, &ky);
    CHECK(L != NULL && L->w == 320 && fx == 4 && fy == 4 && kx == 3 && ky == 3 &&
              cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 && hy == 6 && cw == 9 && ch == 9,
          "UX1b: over the 320x200 frame at %dx%d the pointer is made at %dx%d (the mean of 4 and the Windows "
          "cursor's 2): hot spot (%d,%d), %dx%d",
          fx, fy, kx, ky, hx, hy, cw, ch);
    set_client(700, 500);                      /* the frame at 2x, the Windows cursor at 1x */
    hw_cursor_factors(&kx, &ky);
    CHECK(kx == 2 && ky == 2 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 2 && hy == 4 && cw == 6 &&
              ch == 6,
          "UX1b: 700x500: made again at 2x2 (the mean of 2 and 1, a half up), hot spot (%d,%d), %dx%d", hx, hy,
          cw, ch);
    set_client(1280, 960);
    present_frame_free(&g_w32_tf);
    present_frame_init(&g_w32_tf, 640, 480);   /* the A frame's size: re-laid out at the tick */
    present_tick_at(host_now_us());
    L = present_view_layout();
    hw_cursor_factors(&kx, &ky);
    CHECK(L != NULL && L->w == 640 && kx == 3 && ky == 3 && cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 &&
              hy == 6 && cw == 9 && ch == 9,
          "UX1b: a 640x480 frame: 3x3 (the mean of the old 2x image at 2x and UX1's 2), hot spot (%d,%d), %dx%d",
          hx, hy, cw, ch);
    g_w32_ptr = 0;
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    hw_set_presentation(policy, filter, aspect);   /* the Windows frame again */
    present_frame_free(&g_w32_tf);
    host_set_cursor(NULL, 0u, 32512u);
    drain();
}

/* ---- extension D3b2 (ext-d1-draft-A.md 10.2, 11, 13.4): the arrival stage through the window
 * procedure (present/arrive.c; test_input.c has its cases in full): the profile chord and the hold
 * rule, a held key's masked MK bit, the wheel, the system menu's profile items and "Locate DOS
 * files...", the refusal cadence.  The test profile of test_window_d3 stands in for the DOS one. */
static int g_prof_calls;
static int g_prof_last = -2;
static int g_locate_calls;

static void profile_hook(int profile)
{
    g_prof_calls++;
    g_prof_last = profile;
}

/* OPT-GFX-EGA-07: the DOS driver hook (the Options dialog's DOS cards) */
static int g_dos_calls;
static int g_dos_last = -2;

static void dos_hook(int ega)
{
    g_dos_calls++;
    g_dos_last = ega;
}

static void locate_hook(void)
{
    g_locate_calls++;
}

static int g_wheel_calls;
static int g_wheel_last = -2;

static void wheel_hook(int on)
{
    g_wheel_calls++;
    g_wheel_last = on;
}

/* a WM_MOUSEWHEEL lParam: the screen point of the client point (cx, cy) */
static intptr_t wheel_lp(HWND h, int cx, int cy)
{
    POINT pt;
    pt.x = cx;
    pt.y = cy;
    (void)ClientToScreen(h, &pt);
    return lp(pt.x, pt.y);
}

/* a WM_KEYDOWN / WM_KEYUP lParam: count 1, the scan code, the previous-state and transition bits */
static intptr_t klp(unsigned scan, int up, int repeat)
{
    return (intptr_t)(1u | (scan << 16) | (up || repeat ? 1u << 30 : 0u) | (up ? 1u << 31 : 0u));
}

/* Ctrl+Shift+Backspace with one auto-repeat, released in reverse order */
static void profile_chord(void)
{
    (void)hw_window_message(WM_KEYDOWN, VK_CONTROL, klp(0x1Du, 0, 0));
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, klp(0x2Au, 0, 0));
    (void)hw_window_message(WM_KEYDOWN, VK_BACK, klp(0x0Eu, 0, 0));
    (void)hw_window_message(WM_KEYDOWN, VK_BACK, klp(0x0Eu, 0, 1));
    (void)hw_window_message(WM_KEYUP, VK_BACK, klp(0x0Eu, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
}

static void test_window_d3b2(void)
{
    HWND h = (HWND)hw_window();
    HMENU m;
    HostEvent e;
    uint32_t msgs;
    uint32_t sounds;
    wchar_t s[64];
    if (h == NULL) {
        return;
    }
    m = GetSystemMenu(h, FALSE);
    set_client(1280, 960);
    drain();
    hw_set_profile_hook(profile_hook);
    hw_set_locate_hook(locate_hook);
    /* the profile to come at the start: Windows.  Since the Options dialog (2026-10-28) the window menu has no
     * Windows graphics, DOS graphics or Locate DOS files... item (HM's Graphics submenu; the Options dialog's
     * Graphics page holds the styles and the file locations); their commands 0x1090, 0x10A0 and 0x10B0 remain and
     * are exercised below, the DOS refusal included (its message, then beeps) */
    CHECK(profile_to_come() == PRESENT_PROFILE_WINDOWS && present_profile_pending() == -1,
          "the profile to come: Windows, no request");
    {
        /* extension M (ext-d1-draft-D.md 13): the zoom items, Normal zoom checked at 0; Zoom out and Zoom in one
         * step each (the user's request of 2026-10-24; no map window here: kept for one), grayed at the last
         * level; without the observer grayed.  Since the Options dialog (2026-10-28) at the window menu's top
         * level, the mnemonics u, z and i (o belongs to Options...) */
        static const UINT ids[3] = {0x10C0u, 0x10D0u, 0x10E0u};
        static const wchar_t *const texts[3] = {L"Zoom o&ut\tCtrl+Shift+Minus",
                                                /* extension UX4b: both reset chords; extension HM: the
                                                 * user's "Normal zoom" with "Ctrl+Shift+0, Home" */
                                                L"Normal &zoom\tCtrl+Shift+0, Home",
                                                L"Zoom &in\tCtrl+Shift+Plus"};
        int k;
        int texts_ok = 1;
        for (k = 0; k < 3; k++) {
            s[0] = L'\0';
            (void)GetMenuStringW(m, ids[k], s, 64, MF_BYCOMMAND);
            texts_ok = texts_ok && wcscmp(s, texts[k]) == 0;
        }
        CHECK(texts_ok && pmap_level() == 0 && marked(m, 0x10D0u) && !marked(m, 0x10C0u) &&
                  !marked(m, 0x10E0u),
              "system menu: the zoom items, Normal zoom marked");
#if CIV_OBSERVER
        (void)hw_window_message(WM_SYSCOMMAND, 0x10C0u, 0);
        CHECK(pmap_level() == -1 && !marked(m, 0x10C0u) && !marked(m, 0x10D0u) &&
                  (GetMenuState(m, 0x10C0u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
              "system menu: Zoom out one step, level -1, unmarked");
        zf_steps(0x10C0u, 6);
        CHECK(pmap_level() == PMAP_ZOOM_OUT && (GetMenuState(m, 0x10C0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
              "system menu: Zoom out six times more (repeated), level -7, grayed there");
        (void)hw_window_message(WM_SYSCOMMAND, 0x10C0u, 0);
        CHECK(pmap_level() == PMAP_ZOOM_OUT, "system menu: no level further out");
        zf_steps(0x10E0u, 8);
        CHECK(pmap_level() == 1 && (GetMenuState(m, 0x10E0u, MF_BYCOMMAND) & MF_GRAYED) == 0u &&
                  (GetMenuState(m, 0x10C0u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
              "system menu: Zoom in eight steps, level +1 (no map window: not refused)");
        zf_steps(0x10E0u, 6);
        CHECK(pmap_level() == PMAP_ZOOM_IN && (GetMenuState(m, 0x10E0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
              "system menu: Zoom in six times more, level +7, grayed there");
        (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
        CHECK(pmap_level() == 0 && marked(m, 0x10D0u), "system menu: Normal zoom, level 0");
#else
        (void)hw_window_message(WM_SYSCOMMAND, 0x10C0u, 0);
        CHECK(pmap_level() == 0 && (GetMenuState(m, 0x10C0u, MF_BYCOMMAND) & MF_GRAYED) != 0u &&
                  (GetMenuState(m, 0x10E0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
              "system menu: the zoom items grayed without the observer; a level is refused");
#endif
    }
    {
        /* extension LP (the user's request of 2026-10-11): "Mouse wheel zooms the map" (the command 0x10F0;
         * extension HM: "Mouse wheel zooms map", in the Map zoom submenu; since the Options dialog (2026-10-28)
         * its Display page's check box, no window menu item), on by default; chosen, it flips and calls the
         * wheel hook; off, the wheel gives no zoom command (and never an event, I8) while the
         * zoom items still work; the half step of the wheel is dropped at the switch.  Without the
         * observer there is no zoom: the check box is disabled and the command changes nothing. */
        CHECK(hw_wheel_zoom() == 1 && GetMenuState(m, 0x10F0u, MF_BYCOMMAND) == (UINT)-1,
              "Mouse wheel zooms map: on by default (no window menu item since the Options dialog)");
        hw_set_wheel_hook(wheel_hook);
        g_wheel_calls = 0;
        g_wheel_last = -2;
#if CIV_OBSERVER
        {
            PmapMap pm;
            PmapView pv;
            PresentRect hr;
            const PresentLayout *L;
            HostEvent we;
            intptr_t wp;
            int hx = 0;
            int hy = 0;
            memset(&pm, 0, sizeof pm);
            memset(&pv, 0, sizeof pv);
            pm.hwnd = 0x1234u;                 /* a map window of the test seam, as test_map has it */
            pm.shown = 1u;
            pm.cx = 100;
            pm.cy = 40;
            pm.cw = 320;
            pm.ch = 240;
            pm.nvis = 1;
            pm.vis[0].l = 100;
            pm.vis[0].t = 40;
            pm.vis[0].r = 420;
            pm.vis[0].b = 280;
            pv.xv = 0;
            pv.yv = 0;
            pv.cw = 320;
            pv.ch = 240;
            pv.cols = 10;
            pv.rows = 7;
            pv.hwnd = 0x1234u;
            pv.gen = 1u;
            pmap_test_map(&pm, &pv, 0);
            L = present_view_layout();
            memset(&hr, 0, sizeof hr);
            if (L != NULL) {
                present_host_rect_inner(L, &pm.vis[0], &hr);
            }
            hx = (hr.l + hr.r) / 2;
            hy = (hr.t + hr.b) / 2;
            drain();
            CHECK(L != NULL && hr.r > hr.l && pmap_hit(hx, hy) && pmap_level() == 0,
                  "the test map window is hit at the host point (%d, %d)", hx, hy);
            wp = wheel_lp(h, hx, hy);
            /* on (the default): a notch forward over the map zooms in, and is no event */
            CHECK(hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), wp) == 0 && pmap_level() == 1 &&
                      !next_event(&we),
                  "the wheel over the map (the item on): zoom +1 (level %d), no event", pmap_level());
            (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
            CHECK(pmap_level() == 0, "Normal zoom again");
            /* a half step while on, then off and on again: the sum is dropped, 60 alone is no step */
            (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 60), wp);
            (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
            CHECK(hw_wheel_zoom() == 0 && g_wheel_calls == 1 && g_wheel_last == 0,
                  "the command 0x10F0: off, the hook told 0");
            drain();
            CHECK(hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), wp) == 0 && pmap_level() == 0 &&
                      hw_window_message(WM_MOUSEWHEEL, (uintptr_t)MAKEWPARAM(0, (WORD)-240), wp) == 0 &&
                      pmap_level() == 0 && !next_event(&we),
                  "the wheel over the map (the item off): no zoom in either direction, no event");
            (void)hw_window_message(WM_SYSCOMMAND, 0x10E0u, 0);
            CHECK(pmap_level() == 1 && !marked(m, 0x10D0u) && hw_wheel_zoom() == 0,
                  "the zoom items still work with the wheel off");
            (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
            (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
            CHECK(hw_wheel_zoom() == 1 && g_wheel_calls == 2 && g_wheel_last == 1 && pmap_level() == 0,
                  "chosen again: on, the hook told 1; the zoom level untouched");
            (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 60), wp);
            CHECK(pmap_level() == 0,
                  "on again: the 60 sent before the switch were dropped (a half step is no zoom)");
            (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 60), wp);
            CHECK(pmap_level() == 1, "and 60 more make the notch (the item on)");
            (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
            /* hw_set_wheel_zoom: the start state (civ64: the settings key), no hook */
            hw_set_wheel_zoom(0);
            CHECK(hw_wheel_zoom() == 0 && g_wheel_calls == 2, "hw_set_wheel_zoom(0): off, the hook not called");
            (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), wp);
            CHECK(pmap_level() == 0, "the wheel over the map after hw_set_wheel_zoom(0): no zoom");
            hw_set_wheel_zoom(1);
            CHECK(hw_wheel_zoom() == 1 && g_wheel_calls == 2, "hw_set_wheel_zoom(1): on, the hook not called");
            /* off the map the wheel was and stays nothing */
            (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), wheel_lp(h, 2, 2));
            CHECK(pmap_level() == 0 && !next_event(&we), "the wheel off the map: nothing");
            memset(&pm, 0, sizeof pm);
            pmap_test_map(&pm, NULL, 0);       /* no map window again */
        }
#else
        (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
        CHECK(hw_wheel_zoom() == 1 && g_wheel_calls == 0,
              "without the observer the wheel command changes nothing (the Options dialog's check box disabled)");
#endif
        hw_set_wheel_hook(NULL);
    }
    /* the chord with a registered profile: a request, recorded through the hook, the profile to come */
    present_frame_init(&g_w32_tf, 320, 200);
    present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
    g_prof_calls = 0;
    profile_chord();
    CHECK(!next_event(&e) && present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 1 &&
              g_prof_last == PRESENT_PROFILE_DOS && profile_to_come() == PRESENT_PROFILE_DOS,
          "Ctrl+Shift+Backspace: nothing reaches the game; the DOS profile requested, recorded, to come");
    profile_chord();
    CHECK(!next_event(&e) && present_profile_pending() == -1 && g_prof_calls == 2 &&
              g_prof_last == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "again before the tick: the request withdrawn, Windows recorded and to come");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 3 &&
              g_prof_last == PRESENT_PROFILE_DOS && profile_to_come() == PRESENT_PROFILE_DOS,
          "the command 0x10A0 (DOS graphics): requested");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 3,
          "chosen again: nothing");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1090u, 0);
    CHECK(present_profile_pending() == -1 && g_prof_calls == 4 &&
              g_prof_last == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "the command 0x1090 (Windows graphics) withdraws the request");
    /* OPT-GFX-EGA-07, MODERN-52: the DOS cards switch live.  With the EGA and PC-98 instances not in use, 0x11A0 and
       0x11B0 beep and call nothing; in use, each is the driver's request (the DOS driver hook first) and the DOS
       profile's; with the DOS profile to come already, the driver alone changes (no second profile request) */
    hw_set_dos_driver_hook(dos_hook);
    pdosx_enable(1u, 0);
    g_dos_calls = 0;
    {
        uint32_t snd0 = hw_sounds();
        (void)hw_window_message(WM_SYSCOMMAND, 0x11A0u, 0);
        (void)hw_window_message(WM_SYSCOMMAND, 0x11B0u, 0);
        CHECK(g_dos_calls == 0 && hw_sounds() == snd0 + 2u && present_profile_pending() == -1 && g_prof_calls == 4 &&
                  present_dos_driver_to_come() == 0,
              "MODERN-52: the EGA and PC-98 drivers not in use: 0x11A0 and 0x11B0 beep, nothing requested");
    }
    pdosx_enable(7u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x11A0u, 0);
    CHECK(g_dos_calls == 1 && g_dos_last == 1 && present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 5 &&
              g_prof_last == PRESENT_PROFILE_DOS && present_dos_driver_to_come() == 1 && present_dos_driver_shown() == 0,
          "MODERN-52: 0x11A0 (DOS EGA): the hook 1, the EGA driver and the DOS profile requested");
    (void)hw_window_message(WM_SYSCOMMAND, 0x11B0u, 0);
    CHECK(g_dos_calls == 2 && g_dos_last == 2 && present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 5 &&
              present_dos_driver_to_come() == 2,
          "MODERN-52: then 0x11B0 (PC-98): the hook 2, the driver alone changes");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(g_dos_calls == 3 && g_dos_last == 0 && present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 5 &&
              present_dos_driver_to_come() == 0,
          "MODERN-52: and 0x10A0 (DOS VGA): the hook 0, the shown driver to come again (no request left)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1090u, 0);
    CHECK(present_profile_pending() == -1 && g_prof_calls == 6 && present_dos_driver_to_come() == 0,
          "MODERN-52: 0x1090 (Windows graphics) withdraws the DOS request");
    pdosx_enable(1u, 0);
    /* WM_INITMENU: since the Options dialog (2026-10-28) the window menu marks no profile (D3/UX2's radio marks
     * of the profile to come as the menu opens); its opening leaves the request as it is */
    (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
    (void)hw_window_message(WM_INITMENU, (uintptr_t)m, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_DOS && profile_to_come() == PRESENT_PROFILE_DOS,
          "WM_INITMENU: a pending DOS request kept");
    (void)present_player_profile(PRESENT_PROFILE_WINDOWS);
    (void)hw_window_message(WM_INITMENU, (uintptr_t)m, 0);
    CHECK(profile_to_come() == PRESENT_PROFILE_WINDOWS && present_profile_pending() == -1, "and Windows again");
    /* not the chord: Ctrl+Backspace reaches the game, the held Ctrl first */
    (void)hw_window_message(WM_KEYDOWN, VK_CONTROL, klp(0x1Du, 0, 0));
    CHECK(!next_event(&e), "a Ctrl press is held back (K3)");
    (void)hw_window_message(WM_KEYDOWN, VK_BACK, klp(0x0Eu, 0, 0));
    (void)hw_window_message(WM_KEYUP, VK_BACK, klp(0x0Eu, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && e.scan == 0x1Du &&
              next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_BACK && next_event(&e) &&
              e.type == HOST_EV_KEYUP && e.vk == VK_BACK && next_event(&e) &&
              e.type == HOST_EV_KEYUP && e.vk == VK_CONTROL && !next_event(&e),
          "Ctrl+Backspace: Ctrl, Backspace and their releases");
    /* RV1-15: a held Shift's MK_SHIFT is masked in a move; a press delivers Shift first */
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, klp(0x2Au, 0, 0));
    (void)hw_window_message(WM_MOUSEMOVE, MK_SHIFT, lp(100, 61));
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 50 && e.y == 30 &&
              e.buttons == 0u && !next_event(&e),
          "a move while Shift is held back: MK_SHIFT masked (%u)", e.buttons);
    (void)hw_window_message(WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, lp(100, 61));
    (void)hw_window_message(WM_LBUTTONUP, MK_SHIFT, lp(100, 61));
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) &&
              e.type == HOST_EV_LBUTTONDOWN && e.buttons == (MK_LBUTTON | MK_SHIFT) &&
              next_event(&e) && e.type == HOST_EV_LBUTTONUP && e.buttons == MK_SHIFT &&
              next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_SHIFT && !next_event(&e),
          "a press: Shift first, then the press and its release with MK_SHIFT");
    (void)ReleaseCapture();
    drain();
    CHECK(hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), lp(100, 61)) == 0 && !next_event(&e),
          "the wheel: no event (I8)");
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_frame_free(&g_w32_tf);
    /* the refusal cadence (RV1-8): one message in the run, then beeps; nothing recorded */
    g_prof_calls = 0;
    msgs = hw_messages();
    sounds = hw_sounds();
    CHECK(present_player_refusals() == 0u, "no refusal yet in this run");
    profile_chord();
    CHECK(!next_event(&e) && hw_messages() == msgs + 1u && hw_sounds() == sounds &&
              g_prof_calls == 0 && present_profile_pending() == -1,
          "no DOS profile: the chord's first refusal shows one message, nothing reaches the game");
    profile_chord();
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(!next_event(&e) && hw_messages() == msgs + 1u && hw_sounds() == sounds + 2u &&
              g_prof_calls == 0 && present_player_refusals() == 3u && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "later refusals (the chord, the DOS graphics command): a beep each; Windows stays to come");
    g_dos_calls = 0;
    (void)hw_window_message(WM_SYSCOMMAND, 0x11A0u, 0);
    CHECK(hw_messages() == msgs + 1u && hw_sounds() == sounds + 3u && g_dos_calls == 0 && g_prof_calls == 0 &&
              profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "EGA-07: without the DOS profile 0x11A0 (DOS EGA) is refused too (a beep), nothing remembered");
    (void)hw_window_message(WM_SYSCOMMAND, 0x11B0u, 0);
    CHECK(hw_messages() == msgs + 1u && hw_sounds() == sounds + 4u && g_dos_calls == 0 && g_prof_calls == 0 &&
              profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "PC98-07: without the DOS profile 0x11B0 (PC-98) is refused too (a beep), nothing remembered");
    hw_set_dos_driver_hook(NULL);
    /* the Locate DOS files... command 0x10B0 (no window menu item since the Options dialog, 2026-10-28): the hook
     * (civ64: civ64_locate_dos_choose, test_locate.c), nothing else */
    (void)hw_window_message(WM_SYSCOMMAND, 0x10B0u, 0);
    CHECK(g_locate_calls == 1 && present_profile(PRESENT_PROFILE_DOS) == NULL && g_prof_calls == 0 &&
              !next_event(&e),
          "the command 0x10B0 (Locate DOS files...): the locate hook; the run's profiles unchanged");
    hw_set_profile_hook(NULL);
    hw_set_locate_hook(NULL);
    drain();
}

/* ---- extension UX4 (begin; the user's M-3 result of 2026-10-16: "Ctrl+Shift+0 is not working both on numlock
 * and keyboard row"): the keypad's 0 with Ctrl+Shift is the zoom reset as Windows delivers it.  With Num Lock off
 * it is VK_INSERT with the keypad's scan code 0x52 (not extended); with Num Lock on Windows first releases Shift
 * itself, marked FAKE_KEYSTROKE (lParam bit 25), or, posted together with the keypad key, recognised by the
 * peek (fake_key).  The gray Insert key (0x52 extended) stays the game's key; the main row's 0 (scan 0x0B) is
 * the chord when its messages arrive.  Without the observer nothing is a zoom chord and every key reaches the
 * game, Windows' own Shift release at once as before. ---- */
#define UX4_FAKE ((intptr_t)1 << 25)

/* the zoom level made +1 by the system menu (no map window: kept), so that the reset shows */
static void ux4_level1(void)
{
    (void)hw_window_message(WM_SYSCOMMAND, 0x10E0u, 0);
}

static void ux4_ctrl_shift(int up)
{
    if (!up) {
        (void)hw_window_message(WM_KEYDOWN, VK_CONTROL, klp(0x1Du, 0, 0));
        (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, klp(0x2Au, 0, 0));
    } else {
        (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0));
        (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
    }
}

/* posts Windows' Shift release (without bit 25) and the keypad's 0 press and release, as the system queues them
 * at one message time; 1 when the two key messages in the queue have the same time (else they are removed and
 * 0 returned: the peek's rule needs one time, which a tick between the posts breaks) */
static int ux4_post_pad0(HWND h)
{
    MSG a;
    MSG b;
    (void)PostMessageW(h, WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0));
    (void)PostMessageW(h, WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 0));
    (void)PostMessageW(h, WM_KEYUP, VK_INSERT, klp(0x52u, 1, 0));
    if (PeekMessageW(&a, h, WM_KEYUP, WM_KEYUP, PM_NOREMOVE) &&
        PeekMessageW(&b, h, WM_KEYDOWN, WM_KEYDOWN, PM_NOREMOVE) && a.time == b.time) {
        return 1;
    }
    while (PeekMessageW(&a, h, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE)) {
    }
    return 0;
}

static void test_ux4_keys(void)
{
    HWND h = (HWND)hw_window();
    HostEvent e;
    if (h == NULL) {
        return;
    }
    drain();
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
#if CIV_OBSERVER
    {
        int tries;
        int posted = 0;
        /* Num Lock off: Ctrl+Shift+keypad 0 is VK_INSERT, scan 0x52 */
        ux4_level1();
        ux4_ctrl_shift(0);
        (void)hw_window_message(WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 0));
        (void)hw_window_message(WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 1));
        (void)hw_window_message(WM_KEYUP, VK_INSERT, klp(0x52u, 1, 0));
        ux4_ctrl_shift(1);
        CHECK(pmap_level() == 0 && !next_event(&e),
              "UX4: Ctrl+Shift+keypad 0 with Num Lock off (VK_INSERT, scan 0x52): the zoom reset, no event");
        /* Num Lock on: Windows' own Shift release (bit 25) before VK_INSERT, Shift released by the player later */
        ux4_level1();
        ux4_ctrl_shift(0);
        (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0) | UX4_FAKE);
        CHECK(!next_event(&e) && pmap_level() == 1, "UX4: Windows' own Shift release is held back (no event)");
        (void)hw_window_message(WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 0));
        (void)hw_window_message(WM_KEYUP, VK_INSERT, klp(0x52u, 1, 0));
        ux4_ctrl_shift(1);
        CHECK(pmap_level() == 0 && !next_event(&e),
              "UX4: Ctrl+Shift+keypad 0 with Num Lock on (Windows' Shift release, VK_INSERT): the reset, no event");
        /* Num Lock on, the release without bit 25 but queued with the keypad key (the peek) */
        for (tries = 0; tries < 5 && !posted; tries++) {
            ux4_level1();
            ux4_ctrl_shift(0);
            posted = ux4_post_pad0(h);
            if (!posted) {
                ux4_ctrl_shift(1);
                (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
                drain();
            }
        }
        CHECK(posted, "UX4: the posted Shift release and keypad 0 share one message time");
        if (posted) {
            CHECK(!next_event(&e) && pmap_level() == 0,
                  "UX4: a Shift release queued with the keypad's 0 at its time is Windows' own: the reset, no event");
            ux4_ctrl_shift(1);
            CHECK(!next_event(&e), "UX4: and the player's releases afterwards: no event");
        }
        /* the main row's 0 */
        ux4_level1();
        ux4_ctrl_shift(0);
        (void)hw_window_message(WM_KEYDOWN, '0', klp(0x0Bu, 0, 0));
        (void)hw_window_message(WM_KEYUP, '0', klp(0x0Bu, 1, 0));
        ux4_ctrl_shift(1);
        CHECK(pmap_level() == 0 && !next_event(&e), "UX4: Ctrl+Shift+0 on the main row (scan 0x0B): the reset");
        /* the gray Insert key (0x52 extended) is no chord: Ctrl, Shift and Insert reach the game */
        ux4_level1();
        ux4_ctrl_shift(0);
        (void)hw_window_message(WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 0) | ((intptr_t)1 << 24));
        CHECK(pmap_level() == 1 && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL &&
                  next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) &&
                  e.type == HOST_EV_KEYDOWN && e.vk == VK_INSERT && e.scan == 0x152u && !next_event(&e),
              "UX4: Ctrl+Shift+gray Insert (0x152): no zoom, the keys reach the game");
        (void)hw_window_message(WM_KEYUP, VK_INSERT, klp(0x52u, 1, 0) | ((intptr_t)1 << 24));
        ux4_ctrl_shift(1);
        drain();
        /* Windows' Shift release before another keypad key (keypad 7, VK_HOME): taken first, as before UX4 */
        ux4_ctrl_shift(0);
        (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0) | UX4_FAKE);
        (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0));
        CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && next_event(&e) &&
                  e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYUP &&
                  e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_HOME &&
                  !next_event(&e) && pmap_level() == 1,
              "UX4: Windows' Shift release before keypad 7: Ctrl, Shift, its release, Home (the events of before)");
        (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0));
        (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
        drain();
    }
#else
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0) | UX4_FAKE);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && next_event(&e) &&
              e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYUP &&
              e.vk == VK_SHIFT && !next_event(&e),
          "UX4 (no observer): Windows' own Shift release is taken at once (no zoom chord to serve)");
    (void)hw_window_message(WM_KEYDOWN, VK_INSERT, klp(0x52u, 0, 0));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_INSERT && e.scan == 0x52u && !next_event(&e) &&
              pmap_level() == 0,
          "UX4 (no observer): the keypad's 0 reaches the game");
    (void)hw_window_message(WM_KEYUP, VK_INSERT, klp(0x52u, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
    drain();
#endif
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
    drain();
}

/* the message boxes in the colour preference's mode (the user's LP-5 remark of 2026-10-16), hidden and
 * modeless (hw_box_open): the caption and text, the icon, the buttons with their answers and Windows' labels,
 * the default, Escape and the close box, the dark background; and hw_message_box in quiet mode */
static int ux4_box_buttons(HWND d, const int *ids, int n)
{
    int i;
    int count = 0;
    HWND c = NULL;
    while ((c = FindWindowExW(d, c, L"Button", NULL)) != NULL) {
        count++;
    }
    for (i = 0; i < n; i++) {
        if (GetDlgItem(d, ids[i]) == NULL) {
            return 0;
        }
    }
    return count == n;
}

static int ux4_defid(HWND d)
{
    LRESULT r = SendMessageW(d, DM_GETDEFID, 0u, 0);
    return HIWORD(r) == DC_HASDEFID ? (int)LOWORD(r) : 0;
}

static void test_ux4_box(void)
{
    static const int ok[1] = {IDOK};
    static const int yn[2] = {IDYES, IDNO};
    static const int okc[2] = {IDOK, IDCANCEL};
    static const int ync[3] = {IDYES, IDNO, IDCANCEL};
    static const int ari[3] = {IDABORT, IDRETRY, IDIGNORE};
    static const int rc[2] = {IDRETRY, IDCANCEL};
    static const int ctc[3] = {IDCANCEL, IDTRYAGAIN, IDCONTINUE};
    const wchar_t *msg = L"PLANET.SAV already exists.\nDo you want to replace it?";
    wchar_t s[256];
    HWND d;
    HWND t;
    RECT tr = {0, 0, 0, 0};
    RECT dr = {0, 0, 0, 0};
    uint32_t msgs;
    hw_set_theme(0);
    d = (HWND)hw_box_open(msg, L"Save As", MB_YESNO | MB_ICONWARNING);
    CHECK(d != NULL && !IsWindowVisible(d), "UX4 box: made hidden");
    if (d == NULL) {
        hw_set_theme(-1);
        return;
    }
    s[0] = L'\0';
    (void)GetWindowTextW(d, s, 256);
    CHECK(wcscmp(s, L"Save As") == 0, "UX4 box: the caption (\"%ls\")", s);
    s[0] = L'\0';
    (void)GetDlgItemTextW(d, HW_BOX_TEXT, s, 256);
    CHECK(wcscmp(s, msg) == 0, "UX4 box: the text");
    CHECK(SendDlgItemMessageW(d, HW_BOX_ICON, STM_GETICON, 0u, 0) != 0 &&
              (GetWindowLongPtrW(GetDlgItem(d, HW_BOX_ICON), GWL_STYLE) & WS_VISIBLE) != 0,
          "UX4 box: the warning icon shown");
    CHECK(ux4_box_buttons(d, yn, 2) && ux4_defid(d) == IDYES, "UX4 box: MB_YESNO: Yes and No, Yes the default");
    s[0] = L'\0';
    (void)GetDlgItemTextW(d, IDYES, s, 256);
    CHECK(s[0] != L'\0', "UX4 box: the Yes button's label is Windows' own (\"%ls\")", s);
    t = GetDlgItem(d, HW_BOX_TEXT);
    CHECK(t != NULL && GetWindowRect(t, &tr) && GetWindowRect(d, &dr) && tr.right > tr.left &&
              tr.bottom - tr.top >= 2 * 8 && tr.left >= dr.left && tr.right <= dr.right && tr.bottom <= dr.bottom,
          "UX4 box: the text's two lines laid out inside the box (%ld x %ld)", (long)(tr.right - tr.left),
          (long)(tr.bottom - tr.top));
    (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
    CHECK(hw_box_answer(d) == 0, "UX4 box: MB_YESNO: Escape and the close box answer nothing");
    CHECK((GetMenuState(GetSystemMenu(d, FALSE), SC_CLOSE, MF_BYCOMMAND) & MF_GRAYED) != 0u,
          "UX4 box: MB_YESNO: the close box grayed");
    {
        HDC dc = GetDC(d);
        (void)SetTextColor(dc, RGB(1, 2, 3));
        (void)SendMessageW(d, WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)GetDlgItem(d, HW_BOX_TEXT));
        CHECK(GetTextColor(dc) != RGB(255, 255, 255), "UX4 box: light: the system's colours (not the dark text)");
        (void)ReleaseDC(d, dc);
    }
    (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDNO, BN_CLICKED), (LPARAM)GetDlgItem(d, IDNO));
    CHECK(hw_box_answer(d) == IDNO, "UX4 box: No answers IDNO");
    hw_box_close(d);
    hw_set_theme(1);
    d = (HWND)hw_box_open(L"x", HOST_CAPTIONW, MB_OK | MB_ICONEXCLAMATION | MB_TASKMODAL);
    CHECK(d != NULL && ux4_box_buttons(d, ok, 1) && ux4_defid(d) == IDOK, "UX4 box: MB_OK: OK, the default");
    if (d != NULL) {
        HDC dc = GetDC(d);
        CHECK(SendMessageW(d, WM_CTLCOLORDLG, (WPARAM)dc, (LPARAM)d) != 0 &&
                  SendMessageW(d, WM_CTLCOLORSTATIC, (WPARAM)dc, (LPARAM)GetDlgItem(d, HW_BOX_TEXT)) != 0 &&
                  GetTextColor(dc) == RGB(255, 255, 255),
              "UX4 box: dark: the dark background and white text");
        (void)ReleaseDC(d, dc);
        (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
        CHECK(hw_box_answer(d) == IDOK, "UX4 box: MB_OK: Escape answers IDOK");
        s[0] = L'\0';
        (void)GetWindowTextW(d, s, 256);
        CHECK(wcscmp(s, HOST_CAPTIONW) == 0, "UX4 box: the port's caption");
        hw_box_close(d);
    }
    hw_set_theme(0);
    d = (HWND)hw_box_open(L"Choose?", HOST_CAPTIONW, MB_OKCANCEL | MB_ICONINFORMATION | MB_DEFBUTTON2);
    CHECK(d != NULL && ux4_box_buttons(d, okc, 2) && ux4_defid(d) == IDCANCEL,
          "UX4 box: MB_OKCANCEL | MB_DEFBUTTON2: Cancel the default");
    if (d != NULL) {
        (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDOK, BN_SETFOCUS), (LPARAM)GetDlgItem(d, IDOK));
        CHECK(ux4_defid(d) == IDOK, "UX4 box: the default follows the focus");
        (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
        CHECK(hw_box_answer(d) == IDCANCEL, "UX4 box: MB_OKCANCEL: Escape answers IDCANCEL");
        hw_box_close(d);
    }
    d = (HWND)hw_box_open(L"?", L"c", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON3);
    CHECK(d != NULL && ux4_box_buttons(d, ync, 3) && ux4_defid(d) == IDCANCEL,
          "UX4 box: MB_YESNOCANCEL | MB_DEFBUTTON3");
    hw_box_close(d);
    d = (HWND)hw_box_open(L"?", L"c", MB_ABORTRETRYIGNORE | MB_ICONHAND | MB_DEFBUTTON4);
    CHECK(d != NULL && ux4_box_buttons(d, ari, 3) && ux4_defid(d) == IDABORT,
          "UX4 box: MB_ABORTRETRYIGNORE, a default past the buttons: the first");
    if (d != NULL) {
        (void)SendMessageW(d, WM_COMMAND, MAKEWPARAM(IDCANCEL, BN_CLICKED), 0);
        CHECK(hw_box_answer(d) == 0, "UX4 box: MB_ABORTRETRYIGNORE: Escape answers nothing");
        hw_box_close(d);
    }
    d = (HWND)hw_box_open(L"?", L"c", MB_RETRYCANCEL);
    CHECK(d != NULL && ux4_box_buttons(d, rc, 2) &&
              SendDlgItemMessageW(d, HW_BOX_ICON, STM_GETICON, 0u, 0) == 0 &&
              (GetWindowLongPtrW(GetDlgItem(d, HW_BOX_ICON), GWL_STYLE) & WS_VISIBLE) == 0,
          "UX4 box: MB_RETRYCANCEL without an icon: none shown");
    hw_box_close(d);
    d = (HWND)hw_box_open(L"?", L"c", MB_CANCELTRYCONTINUE);
    CHECK(d != NULL && ux4_box_buttons(d, ctc, 3) && ux4_defid(d) == IDCANCEL, "UX4 box: MB_CANCELTRYCONTINUE");
    hw_box_close(d);
    CHECK(hw_box_open(L"?", L"c", MB_OK | MB_TOPMOST) == NULL && hw_box_open(L"?", L"c", MB_OK | MB_HELP) == NULL &&
              hw_box_open(L"?", L"c", MB_OK | MB_USERICON) == NULL && hw_box_open(L"?", L"c", 7u) == NULL,
          "UX4 box: other flags are MessageBoxW's (no box of ours)");
    {
        /* a long text wraps: the box no wider than its line limit and the work area */
        wchar_t longtext[700];
        RECT wa = {0, 0, 0, 0};
        int i;
        for (i = 0; i < 699; i++) {
            longtext[i] = (i % 9 == 8) ? L' ' : L'a';
        }
        longtext[699] = L'\0';
        d = (HWND)hw_box_open(longtext, L"c", MB_OK | MB_ICONEXCLAMATION);
        CHECK(d != NULL && GetWindowRect(d, &dr) &&
                  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0) && dr.right - dr.left < wa.right - wa.left &&
                  GetWindowRect(GetDlgItem(d, HW_BOX_TEXT), &tr) && tr.bottom - tr.top > 3 * 8,
              "UX4 box: a long text wraps into several lines inside the work area's width");
        hw_box_close(d);
        for (i = 0; i < 699; i++) {            /* one long word (a path): broken as an edit control breaks it */
            longtext[i] = (wchar_t)(L'a' + i % 26);
        }
        d = (HWND)hw_box_open(longtext, L"c", MB_OK);
        CHECK(d != NULL && GetWindowRect(d, &dr) && dr.right - dr.left < wa.right - wa.left &&
                  GetWindowRect(GetDlgItem(d, HW_BOX_TEXT), &tr) && tr.bottom - tr.top > 3 * 8,
              "UX4 box: a long word without spaces is broken into lines too (%ld x %ld)",
              (long)(tr.right - tr.left), (long)(tr.bottom - tr.top));
        hw_box_close(d);
    }
    msgs = hw_messages();
    CHECK(hw_message_box(NULL, L"q", L"c", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDNO &&
              hw_message_box(NULL, L"q", L"c", MB_OKCANCEL) == IDOK && hw_messages() == msgs + 2u,
          "UX4 box: quiet mode: no box, the default's answer, counted");
    hw_set_theme(-1);
}
/* ---- extension UX4 (end) ---- */

/* ---- extension UX4b (begin; the user's choice of 2026-10-16 about 15:05 UTC: "Add Ctrl+Shift+Home"): Home with
 * Ctrl+Shift is the zoom reset as the window procedure receives it: the gray Home key (scan 0x47 with the extended
 * bit, 0x147) and the keypad's 7 with Num Lock off (0x47).  With Num Lock on Windows releases Shift before the
 * keypad's 7 and that release is taken first: no chord, the keys reach the game as before.  Home without Ctrl+Shift
 * reaches the game.  Without the observer nothing is a zoom chord. ---- */
#define UX4B_EXT ((intptr_t)1 << 24)

static void test_ux4b_home(void)
{
    HWND h = (HWND)hw_window();
    HostEvent e;
    if (h == NULL) {
        return;
    }
    drain();
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
#if CIV_OBSERVER
    /* the gray Home key, with one auto-repeat */
    ux4_level1();
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0) | UX4B_EXT);
    CHECK(pmap_level() == 0 && !next_event(&e), "UX4b: Ctrl+Shift+gray Home (scan 0x147): the zoom reset, no event");
    ux4_level1();
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 1) | UX4B_EXT);
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0) | UX4B_EXT);
    ux4_ctrl_shift(1);
    CHECK(pmap_level() == 1 && !next_event(&e),
          "UX4b: its auto-repeat makes no step, and the chord's releases reach nothing");
    /* the keypad's 7 with Num Lock off: VK_HOME, scan 0x47 */
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0));
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0));
    ux4_ctrl_shift(1);
    CHECK(pmap_level() == 0 && !next_event(&e),
          "UX4b: Ctrl+Shift+keypad Home with Num Lock off (scan 0x47): the zoom reset, no event");
    /* the keypad's 7 with Num Lock on: Windows' own Shift release first, taken first: no chord */
    ux4_level1();
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0) | UX4_FAKE);
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && next_event(&e) &&
              e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYUP &&
              e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_HOME &&
              !next_event(&e) && pmap_level() == 1,
          "UX4b: Ctrl+Shift+keypad 7 with Num Lock on: no reset; Ctrl, Shift, its release, Home reach the game");
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
    drain();
    /* Home alone, Shift+Home and Ctrl+Home: the game's keys, the zoom unchanged */
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0) | UX4B_EXT);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_HOME && e.scan == 0x147u && !next_event(&e) &&
              pmap_level() == 1,
          "UX4b: Home alone reaches the game (scan 0x147), the zoom unchanged");
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0) | UX4B_EXT);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_HOME && !next_event(&e),
          "UX4b: and its release");
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, klp(0x2Au, 0, 0));
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0) | UX4B_EXT);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) &&
              e.type == HOST_EV_KEYDOWN && e.vk == VK_HOME && !next_event(&e) && pmap_level() == 1,
          "UX4b: Shift+Home: Shift, Home reach the game, the zoom unchanged");
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0) | UX4B_EXT);
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, klp(0x2Au, 1, 0));
    drain();
    (void)hw_window_message(WM_KEYDOWN, VK_CONTROL, klp(0x1Du, 0, 0));
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && next_event(&e) &&
              e.type == HOST_EV_KEYDOWN && e.vk == VK_HOME && e.scan == 0x47u && !next_event(&e) &&
              pmap_level() == 1,
          "UX4b: Ctrl+keypad Home: Ctrl, Home reach the game, the zoom unchanged");
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, klp(0x1Du, 1, 0));
    drain();
#else
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYDOWN, VK_HOME, klp(0x47u, 0, 0) | UX4B_EXT);
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_CONTROL && next_event(&e) &&
              e.type == HOST_EV_KEYDOWN && e.vk == VK_SHIFT && next_event(&e) && e.type == HOST_EV_KEYDOWN &&
              e.vk == VK_HOME && e.scan == 0x147u && !next_event(&e) && pmap_level() == 0,
          "UX4b (no observer): Ctrl+Shift+Home reaches the game (no zoom chord)");
    (void)hw_window_message(WM_KEYUP, VK_HOME, klp(0x47u, 1, 0) | UX4B_EXT);
    ux4_ctrl_shift(1);
    drain();
#endif
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
    drain();
}
/* ---- extension UX4b (end) ---- */

/* the remaining services in quiet mode (no dialog, no sound), and host_fault / host_exit in a
 * child process of this program (they end the process) */
static int child(const char *mode, const char *outfile)
{
    char exe[MAX_PATH];
    char cmd[3 * MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0xFFFFFFFFu;
    if (GetModuleFileNameA(NULL, exe, sizeof exe) == 0u) {
        return -1;
    }
    snprintf(cmd, sizeof cmd, "\"%s\" %s \"%s\"", exe, mode, outfile);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return -1;
    }
    if (WaitForSingleObject(pi.hProcess, 30000u) == WAIT_TIMEOUT) {
        /* extension HM: never left running (it would hold this program's file for the next link) */
        (void)TerminateProcess(pi.hProcess, 97u);
        (void)WaitForSingleObject(pi.hProcess, 5000u);
    }
    (void)GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

static int file_has(const char *path, const char *text)
{
    char buf[1024];
    size_t n;
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    n = fread(buf, 1, sizeof buf - 1u, f);
    fclose(f);
    buf[n] = '\0';
    return strstr(buf, text) != NULL;
}

static void test_misc(const char *outdir)
{
    char name[13] = "UNCHANGED";
    char path[1100];
    uint8_t *p = (uint8_t *)host_alloc(100u);
    uint32_t sounds = hw_sounds();
    int i;
    int zero = 1;
    for (i = 0; i < 100; i++) {
        zero &= p[i] == 0u;
    }
    CHECK(zero, "host_alloc: zero-filled");
    host_free(p);
    host_log("test_host_win32: host_log");
    host_coverage(0x10080000u, "test");
    host_message("test", "host_message in quiet mode goes to stderr");
    CHECK(host_choose_file(0, "Load", "SAV", name) == 0 && strcmp(name, "UNCHANGED") == 0,
          "quiet: the file choice is cancelled");
    CHECK(host_confirm_overwrite("X.SAV") == 0, "quiet: no overwrite");
    host_play_sound("NOSUCH.WAV", 0);
    host_play_sound("..\\X.WAV", 1);
    host_play_sound(NULL, 0);
    host_beep();
    CHECK(hw_sounds() == sounds + 2u, "quiet: a sound and a beep counted, the bad path refused");
    {
        /* extension AMS: the 24 names, the replacement played from memory while it is on, the others and the off
         * state the game's own file; not available without a replacement, its command and hook.  Since the Options
         * dialog (2026-10-28) the choice is its Audio page's (Windows / Custom, Custom disabled without a
         * replacement: hw_alt_sounds_available), no window menu item; the command 0x1140 remains */
        static const uint8_t wav[48] = {'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0,
                                        0, 0, 1, 0, 1, 0, 0x11, 0x2B, 0, 0, 0x11, 0x2B, 0, 0, 1, 0, 8, 0, 'd', 'a',
                                        't', 'a', 4, 0, 0, 0, 128, 128, 128, 128};
        uint32_t played = hw_alt_sounds_played();
        int idx = hw_alt_sound_index("ALEX.WAV");
        CHECK(hw_alt_sound_name(0) != NULL && strcmp(hw_alt_sound_name(0), "airnuke.wav") == 0 &&
                  strcmp(hw_alt_sound_name(23), "wintune.wav") == 0 && hw_alt_sound_name(24) == NULL && idx == 1 &&
                  hw_alt_sound_index("They_Die.Wav") == 21 && hw_alt_sound_index("alex.wa") == -1 &&
                  hw_alt_sound_index("xalex.wav") == -1,
              "AMS: the 24 names, matched ignoring ASCII case");
        CHECK(!hw_alt_sounds_available() && hw_set_alt_sounds(1) == 0 && !hw_alt_sounds(),
              "AMS: without a replacement not available, and it cannot be turned on");
        if (hw_window() != NULL) {
            g_hook_calls = 0;
            hw_set_alt_sounds_hook(ams_hook);
            hw_set_settings_hook(hook);
            g_ams_last = -2;
            (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
            CHECK(!hw_alt_sounds() && g_ams_last == -2 && g_hook_calls == 0,
                  "AMS: without a replacement the command 0x1140 changes nothing, calls no hook");
            hw_set_alt_sounds_hook(NULL);
            hw_set_settings_hook(NULL);
        }
        hw_set_alt_sound(idx, wav, (uint32_t)sizeof wav);
        CHECK(hw_alt_sounds_available() && hw_set_alt_sounds(1) == 1 && hw_alt_sounds(), "AMS: a replacement: on");
        sounds = hw_sounds();
        host_play_sound("ALEX.WAV", 1);
        host_play_sound("Sound\\alex.wav", 0);
        host_play_sound("CANNON.WAV", 1);
        CHECK(hw_alt_sounds_played() == played + 2u && hw_sounds() == sounds + 3u,
              "AMS: alex.wav (any case, any folder) replaced twice, cannon.wav the game's own");
        if (hw_window() != NULL) {
            CHECK(hw_alt_sounds_available() && hw_alt_sounds(), "AMS: available and on");
            g_hook_calls = 0;
            hw_set_alt_sounds_hook(ams_hook);
            hw_set_settings_hook(hook);
            (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
            CHECK(!hw_alt_sounds() && g_ams_last == 0 && g_hook_calls == 1,
                  "AMS: the player turns it off (the command 0x1140): off, the hook with 0, then the settings hook");
            host_play_sound("ALEX.WAV", 1);
            CHECK(hw_alt_sounds_played() == played + 2u, "AMS: off: the game's own alex.wav");
            (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
            CHECK(hw_alt_sounds() && g_ams_last == 1 && g_hook_calls == 2, "AMS: and turns it on again");
            hw_set_alt_sounds_hook(NULL);
            hw_set_settings_hook(NULL);
        }
        hw_set_alt_sound(idx, NULL, 0u);
        CHECK(hw_set_alt_sounds(1) == 0 && !hw_alt_sounds_available(), "AMS: the replacement removed: off");
        /* OPT-AUDIO-CUSTOM-02: the reasons civ64 gives for the Options list */
        hw_set_alt_sound_reason(idx, HW_ALT_NOT_WAV);
        hw_set_alt_sound_reason(0, 99);
        CHECK(hw_alt_sound_reason(idx) == HW_ALT_NOT_WAV && hw_alt_sound_reason(0) == HW_ALT_MISSING &&
                  hw_alt_sound_reason(-1) == HW_ALT_MISSING && hw_alt_sound_reason(24) == HW_ALT_MISSING,
              "AMS: a sound's reason kept; an unknown reason, or a name outside 0..23: missing");
        hw_set_alt_sound(idx, wav, (uint32_t)sizeof wav);
        CHECK(hw_alt_sound_reason(idx) == HW_ALT_LOADED, "AMS: a replacement counts as loaded");
        hw_set_alt_sound(idx, NULL, 0u);
        hw_set_alt_sound_reason(idx, HW_ALT_LOADED);
        CHECK(hw_alt_sound_reason(idx) == HW_ALT_MISSING, "AMS: loaded without a replacement: missing");
        hw_set_alt_sound_reason(idx, HW_ALT_MISSING);
        {
            /* OPT-AUDIO-CORE-01..04: the audio source.  Windows always ready, Custom built in (its media the pack),
             * another source built while a player is registered; a chosen source that is not ready leaves Windows
             * playing.  A player gives the events it has; for the others the game's own file plays. */
            uint32_t events;
            CHECK(hw_audio_source() == PAUDIO_WINDOWS && hw_audio_ready(PAUDIO_WINDOWS) == PAUDIO_READY &&
                      hw_audio_ready(PAUDIO_CUSTOM) == PAUDIO_BUILT && hw_audio_ready(PAUDIO_DOS_ADLIB) == 0 &&
                      hw_audio_ready(-1) == 0 && hw_audio_ready(PAUDIO_SOURCES) == 0,
                  "audio: Windows ready, Custom built without a pack, the others not built");
            CHECK(hw_set_audio_source(PAUDIO_DOS_ADLIB) == PAUDIO_WINDOWS && hw_audio_intent() == PAUDIO_DOS_ADLIB &&
                      hw_audio_source() == PAUDIO_WINDOWS,
                  "audio: a source without a player: chosen, Windows plays");
            hw_set_audio_player(PAUDIO_DOS_ADLIB, test_clip, &g_clip_ctx, 0);
            CHECK(hw_audio_ready(PAUDIO_DOS_ADLIB) == PAUDIO_BUILT && hw_set_audio_source(PAUDIO_DOS_ADLIB) == PAUDIO_WINDOWS,
                  "audio: a player without its files: built, not ready");
            hw_set_audio_player(PAUDIO_DOS_ADLIB, test_clip, &g_clip_ctx, 1);
            CHECK(hw_audio_ready(PAUDIO_DOS_ADLIB) == PAUDIO_READY && hw_set_audio_source(PAUDIO_DOS_ADLIB) == PAUDIO_DOS_ADLIB &&
                      hw_audio_source() == PAUDIO_DOS_ADLIB && !hw_alt_sounds(),
                  "audio: player and files: ready, in effect (not Custom)");
            events = hw_audio_events(PAUDIO_DOS_ADLIB);
            sounds = hw_sounds();
            g_clip_calls = 0;
            host_play_sound("ALEX.WAV", 1);
            host_play_sound("CANNON.WAV", 1);
            CHECK(hw_audio_events(PAUDIO_DOS_ADLIB) == events + 1u && g_clip_calls == 2 && g_clip_ctx_seen == &g_clip_ctx &&
                      hw_sounds() == sounds + 2u,
                  "audio: alex.wav the player's, cannon.wav (none there) the game's own (%u %d)",
                  (unsigned)(hw_audio_events(PAUDIO_DOS_ADLIB) - events), g_clip_calls);
            hw_set_audio_player(PAUDIO_CUSTOM, test_clip, NULL, 1);
            hw_set_audio_player(PAUDIO_WINDOWS, test_clip, NULL, 1);
            CHECK(hw_audio_ready(PAUDIO_CUSTOM) == PAUDIO_BUILT && hw_audio_ready(PAUDIO_WINDOWS) == PAUDIO_READY,
                  "audio: Windows' and Custom's players are built in, never registered");
            if (hw_window() != NULL) {
                /* the command 0x1140 between Custom and the source in effect: the audio hook, the AMS hook, the settings
                 * hook; without a pack nothing */
                hw_set_audio_hook(audio_hook);
                hw_set_alt_sounds_hook(ams_hook);
                hw_set_settings_hook(hook);
                g_audio_last = -2;
                g_ams_last = -2;
                g_hook_calls = 0;
                (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
                CHECK(hw_audio_source() == PAUDIO_DOS_ADLIB && g_audio_last == -2 && g_hook_calls == 0,
                      "audio: no pack: the command 0x1140 changes nothing");
                hw_set_alt_sound(idx, wav, (uint32_t)sizeof wav);
                (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
                CHECK(hw_audio_source() == PAUDIO_CUSTOM && hw_alt_sounds() && g_audio_last == PAUDIO_CUSTOM &&
                          g_ams_last == 1 && g_hook_calls == 1,
                      "audio: a pack: 0x1140 chooses Custom, the audio hook, the AMS hook, then the settings hook");
                (void)hw_window_message(WM_SYSCOMMAND, 0x1140u, 0);
                CHECK(hw_audio_source() == PAUDIO_WINDOWS && g_audio_last == PAUDIO_WINDOWS && g_ams_last == 0 &&
                          g_hook_calls == 2,
                      "audio: and Windows again");
                hw_set_alt_sound(idx, NULL, 0u);
                hw_set_audio_hook(NULL);
                hw_set_alt_sounds_hook(NULL);
                hw_set_settings_hook(NULL);
            }
            hw_set_audio_player(PAUDIO_DOS_ADLIB, NULL, NULL, 1);
            CHECK(hw_audio_ready(PAUDIO_DOS_ADLIB) == 0 && hw_set_audio_source(PAUDIO_DOS_ADLIB) == PAUDIO_WINDOWS &&
                      hw_set_audio_source(PAUDIO_WINDOWS) == PAUDIO_WINDOWS,
                  "audio: the player removed: not built; Windows again");
            {
                /* OPT-AUDIO-IBM-04: a streaming player.  Built while registered, ready with its media; in effect it
                 * gets the game's sound ids and host_play_sound plays nothing; another source gets none; quiet mode
                 * opens no device */
                uint32_t st_events;
                hw_set_audio_stream(PAUDIO_DOS_IBM, test_render, NULL, &g_st_ctx, 44100u, 1);
                hw_set_audio_stream(PAUDIO_DOS_TANDY, test_render, test_event, &g_st_ctx, 4000u, 1);
                hw_set_audio_stream(PAUDIO_CUSTOM, test_render, test_event, &g_st_ctx, 44100u, 1);
                CHECK(hw_audio_ready(PAUDIO_DOS_IBM) == 0 && hw_audio_ready(PAUDIO_DOS_TANDY) == 0 &&
                          hw_audio_ready(PAUDIO_CUSTOM) == PAUDIO_BUILT,
                      "audio stream: no event function, a rate outside 8000..192000, Custom: not registered");
                hw_set_audio_stream(PAUDIO_DOS_IBM, test_render, test_event, &g_st_ctx, 44100u, 0);
                CHECK(hw_audio_ready(PAUDIO_DOS_IBM) == PAUDIO_BUILT && hw_set_audio_source(PAUDIO_DOS_IBM) == PAUDIO_WINDOWS,
                      "audio stream: without its media: built, not ready");
                hw_set_audio_stream(PAUDIO_DOS_IBM, test_render, test_event, &g_st_ctx, 44100u, 1);
                g_st_nids = 0;
                hw_audio_sound_id(5);
                CHECK(g_st_nids == 0, "audio stream: not in effect: no events");
                CHECK(hw_audio_ready(PAUDIO_DOS_IBM) == PAUDIO_READY && hw_set_audio_source(PAUDIO_DOS_IBM) == PAUDIO_DOS_IBM &&
                          hw_audio_streaming() == -1,
                      "audio stream: ready, in effect; quiet mode: no device");
                st_events = hw_audio_events(PAUDIO_DOS_IBM);
                sounds = hw_sounds();
                hw_audio_sound_id(5);
                hw_audio_sound_id(0);
                host_play_sound("ALEX.WAV", 1);
                host_play_sound("CANNON.WAV", 0);
                CHECK(g_st_nids == 2 && g_st_ids[0] == 5 && g_st_ids[1] == 0 && g_st_ctx_seen == &g_st_ctx &&
                          hw_audio_events(PAUDIO_DOS_IBM) == st_events + 2u && hw_sounds() == sounds,
                      "audio stream: the ids to the player, counted; host_play_sound plays nothing (%d, %u)", g_st_nids,
                      (unsigned)(hw_sounds() - sounds));
                (void)hw_set_audio_source(PAUDIO_WINDOWS);
                hw_audio_sound_id(7);
                host_play_sound("ALEX.WAV", 1);
                CHECK(g_st_nids == 2 && hw_sounds() == sounds + 1u,
                      "audio stream: Windows in effect: no ids; the game's file plays");
                if (waveOutGetNumDevs() > 0u) {
                    /* the device: blocks pulled on the stream's thread as they play, none while the host pause holds
                     * it, again after; a change of source stops it and gives the player 0 */
                    LONG r0;
                    LONG r1;
                    LONG r2;
                    hw_set_audio_stream(PAUDIO_DOS_IBM, count_render, test_event, &g_st_ctx, 44100u, 1);
                    g_st_renders = 0;
                    g_st_nids = 0;
                    hw_set_audio_stream_device(1);
                    CHECK(hw_set_audio_source(PAUDIO_DOS_IBM) == PAUDIO_DOS_IBM && hw_audio_streaming() == PAUDIO_DOS_IBM,
                          "audio stream device: opened for the source in effect");
                    Sleep(400);
                    r0 = InterlockedCompareExchange(&g_st_renders, 0, 0);
                    hw_pause_begin();
                    CHECK(hw_audio_stream_paused(), "audio stream device: the host pause holds it");
                    Sleep(150);
                    r1 = InterlockedCompareExchange(&g_st_renders, 0, 0);
                    Sleep(300);
                    r2 = InterlockedCompareExchange(&g_st_renders, 0, 0);
                    hw_pause_end();
                    Sleep(300);
                    CHECK(r0 >= 15 && r2 == r1 && InterlockedCompareExchange(&g_st_renders, 0, 0) > r2 + 10 &&
                              !hw_audio_stream_paused(),
                          "audio stream device: blocks pulled as they play (%ld in 400 ms), none paused (%ld %ld), "
                          "again after (%ld)", (long)r0, (long)r1, (long)r2,
                          (long)InterlockedCompareExchange(&g_st_renders, 0, 0));
                    (void)hw_set_audio_source(PAUDIO_WINDOWS);
                    r0 = InterlockedCompareExchange(&g_st_renders, 0, 0);
                    Sleep(100);
                    CHECK(hw_audio_streaming() == -1 && InterlockedCompareExchange(&g_st_renders, 0, 0) == r0 &&
                              g_st_nids == 1 && g_st_ids[0] == 0,
                          "audio stream device: stopped with the source change, the player given 0");
                    hw_set_audio_stream_device(0);
                } else {
                    printf("audio stream device: no wave output device, not run\n");
                }
                g_st_nids = 0;
                hw_set_audio_player(PAUDIO_DOS_IBM, test_clip, &g_clip_ctx, 1);
                CHECK(hw_set_audio_source(PAUDIO_DOS_IBM) == PAUDIO_DOS_IBM && (hw_audio_sound_id(9), g_st_nids == 0),
                      "audio stream: a clip player replaces it (one player a source)");
                hw_set_audio_player(PAUDIO_DOS_IBM, NULL, NULL, 0);
                CHECK(hw_audio_ready(PAUDIO_DOS_IBM) == 0 && hw_set_audio_source(PAUDIO_WINDOWS) == PAUDIO_WINDOWS,
                      "audio stream: removed: not built; Windows again");
            }
        }
    }
    /* OPT-STATE-003: the settings save state the Options dialog shows (civ64's save_settings sets it) */
    CHECK(hw_settings_saved() == HW_SETTINGS_SAVED, "settings: nothing unsaved before a save");
    hw_set_settings_saved(HW_SETTINGS_UNSAVED);
    CHECK(hw_settings_saved() == HW_SETTINGS_UNSAVED, "settings: a failed save kept");
    hw_set_settings_saved(HW_SETTINGS_NO_FILE);
    CHECK(hw_settings_saved() == HW_SETTINGS_NO_FILE, "settings: no settings folder kept");
    hw_set_settings_saved(7);
    CHECK(hw_settings_saved() == HW_SETTINGS_SAVED, "settings: an unknown state reads as saved");
    snprintf(path, sizeof path, "%s\\w32-fault.txt", outdir);
    CHECK(child("--fault", path) == 3 &&
              file_has(path, "General protection fault (kind 3) at 12D0:0066 in statement "
                             "1220:0ADA: invalid selector"),
          "host_fault: the report, exit code 3");
    snprintf(path, sizeof path, "%s\\w32-exit.txt", outdir);
    CHECK(child("--exit", path) == 7, "host_exit: exit code 7");
}

static void test_font(void)
{
    uint32_t size = 0u;
    const uint8_t *f = host_system_font(&size);
    CHECK(f == NULL || (size > 64u && f[0] == 'M' && f[1] == 'Z'), "vgasys.fon: %u bytes",
          (unsigned)size);
    CHECK(host_system_font(&size) == f, "read once");
}

/* the pinned civ.exe of the test data copy, loaded as tests/headless/harness.c loads it (w16_reset
 * reads the program's data segment, for example g_staticSystemColors at 12D0:0066) */
static int load_program(const char *gamedata)
{
    static NeFile ne;
    static uint8_t *data;
    char path[1100];
    FILE *f;
    long n;
    snprintf(path, sizeof path, "%s\\civ.exe", gamedata);
    f = fopen(path, "rb");
    if (f == NULL) {
        return -1;
    }
    (void)fseek(f, 0, SEEK_END);
    n = ftell(f);
    (void)fseek(f, 0, SEEK_SET);
    data = (uint8_t *)malloc((size_t)(n > 0 ? n : 1));
    if (data == NULL || n != (long)CIV_EXE_SIZE || fread(data, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return -1;
    }
    fclose(f);
    vm_init();
    return (ne_parse(&ne, data, (uint32_t)n) == 0 && ne_load(&ne) == 0) ? 0 : -1;
}

/* the bridge (host_sync.c) over this back end */
static void test_sync(const char *gamedata)
{
    HostEvent e;
    uint16_t h;
    uint16_t sel;
    uint64_t a;
    uint64_t v;
    uint8_t keys[256];
    CHECK(load_program(gamedata) == 0, "civ.exe loaded from %s", gamedata);
    dos_init();
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_queue_set_hooks(NULL, NULL, NULL);
    w16_queue_set_mouse_hooks(NULL, NULL);
    w16_reset();
    drain();
    w16_host_start(W16_TIMING_HOST);
    CHECK(w16_host_timing == W16_TIMING_HOST, "host timing on");
    (void)hw_window_message(WM_KEYDOWN, 0x41u, (intptr_t)(1 | (0x1E << 16)));
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_queue_input_count() == 1u, "a host key reaches the emulated queue: %u",
          (unsigned)w16_queue_input_count());
    a = host_now_us();
    host_sleep_until_us(a + 30000u);
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_clock_us() >= 25000u, "host timing: the clock follows the host clock (%llu us)",
          (unsigned long long)w16_clock_us());
    w16_clock_advance(60000u);
    a = host_now_us();
    w16_host_sync(W16_SYNC_POLL);
    CHECK(host_now_us() - a < 20000u, "a poll never sleeps");
    a = host_now_us();
    w16_host_sync(W16_SYNC_WAIT);
    CHECK(host_now_us() - a < 20000u,
          "time charged before a poll is not slept off at the next wait (P5MT-11): %llu us",
          (unsigned long long)(host_now_us() - a));
    w16_clock_advance(60000u);
    a = host_now_us();
    w16_host_sync(W16_SYNC_WAIT);
    CHECK(host_now_us() - a >= 40000u, "a wait sleeps while the emulated clock is ahead (%llu us)",
          (unsigned long long)(host_now_us() - a));
    w16_host_start(W16_TIMING_CLASSIC);
    v = w16_clock_us();
    host_sleep_until_us(host_now_us() + 30000u);
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_clock_us() == v, "classic timing: the clock does not jump to the host clock");
    /* the keypad under the emulated NumLock toggle: Num 1 without host NumLock (VK_END) */
    sel = vm_block_alloc(256u, 0x40u, &h);
    memset(keys, 0, sizeof keys);
    keys[0x90] = 0x01u;
    mem_write_bytes(VM_PTR(sel, 0u), keys, 256u);
    w16_SetKeyboardState(VM_PTR(sel, 0u));
    w16_queue_reset();
    mem_write_bytes(VM_PTR(sel, 0u), keys, 256u);
    w16_SetKeyboardState(VM_PTR(sel, 0u));
    (void)hw_window_message(WM_KEYDOWN, 0x23u, (intptr_t)(1 | (0x4F << 16)));
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 2u)) == 0x0100u && mem_rd16(VM_PTR(sel, 4u)) == 0x61u,
          "keypad 1 is VK_NUMPAD1 under the emulated NumLock: message %04X wParam %04X",
          mem_rd16(VM_PTR(sel, 2u)), mem_rd16(VM_PTR(sel, 4u)));
    CHECK(mem_rd32(VM_PTR(sel, 6u)) == (1u | (0x4Fu << 16)), "its lParam: %08lX",
          (unsigned long)mem_rd32(VM_PTR(sel, 6u)));
    /* the key up follows the key down although the emulated NumLock is now off (P5MT-4) */
    mem_write_bytes(VM_PTR(sel, 0u), keys, 256u);
    w16_GetKeyboardState(VM_PTR(sel, 0u));
    mem_wr8(VM_PTR(sel, 0x90u), 0u);
    w16_SetKeyboardState(VM_PTR(sel, 0u));
    (void)hw_window_message(WM_KEYUP, 0x23u, (intptr_t)(1 | (0x4F << 16) | (3u << 30)));
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 2u)) == 0x0101u && mem_rd16(VM_PTR(sel, 4u)) == 0x61u &&
              mem_rd32(VM_PTR(sel, 6u)) == (1u | (0x4Fu << 16) | (3u << 30)),
          "keypad 1 up: VK_NUMPAD1, lParam %08lX", (unsigned long)mem_rd32(VM_PTR(sel, 6u)));
    /* with Shift down the keypad key passes as the host gives it (P5MT-3) */
    mem_wr8(VM_PTR(sel, 0x90u), 1u);
    w16_SetKeyboardState(VM_PTR(sel, 0u));
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, (intptr_t)(1 | (0x2A << 16)));
    (void)hw_window_message(WM_KEYDOWN, 0x23u, (intptr_t)(1 | (0x4F << 16)));
    (void)hw_window_message(WM_KEYDOWN, 0x23u, (intptr_t)(1 | (0x4F << 16) | (1u << 30)));
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 4u)) == VK_SHIFT &&
              w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 4u)) == 0x23u &&
              mem_rd32(VM_PTR(sel, 6u)) == (1u | (0x4Fu << 16)) &&
              w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 4u)) == 0x23u &&
              mem_rd32(VM_PTR(sel, 6u)) == (1u | (0x4Fu << 16) | (1u << 30)),
          "Shift+keypad 1 is the host's VK_END; a repeat has the previous-state bit");
    (void)hw_window_message(WM_KILLFOCUS, 0u, 0);
    w16_host_sync(W16_SYNC_POLL);
    CHECK(w16_host_dropped() == 0u, "no input dropped");
    /* F86: a PeekMessage without a message range takes host input only when it ends finding
     * nothing, so the key goes to the next call (MenuZ's IsKeyPending pump, 11E8:02FB); a
     * PeekMessage restricted to the key range takes it when it starts */
    while (w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE)) {
    }
    (void)hw_window_message(WM_KEYDOWN, 0x4Cu, (intptr_t)(1 | (0x26 << 16)));
    CHECK(!w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE),
          "a key that arrived before an unranged PeekMessage is not returned by it (F86)");
    CHECK(w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0x0100u, 0x0108u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 2u)) == 0x0100u && mem_rd16(VM_PTR(sel, 4u)) == 0x4Cu,
          "the next PeekMessage (key range) returns it: message %04X wParam %04X",
          mem_rd16(VM_PTR(sel, 2u)), mem_rd16(VM_PTR(sel, 4u)));
    (void)hw_window_message(WM_KEYUP, 0x4Cu, (intptr_t)(1 | (0x26 << 16) | (3u << 30)));
    CHECK(w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0x0100u, 0x0108u, W16_PM_REMOVE) &&
              mem_rd16(VM_PTR(sel, 2u)) == 0x0101u,
          "a PeekMessage restricted to the key range takes host input when it starts (F86)");
    /* P47b (review finding 1 of P47-R2): a loop of unranged PeekMessage calls that does not
     * dispatch a window's WM_PAINT (RunListBoxDialog 1098:1BEE, IsDialogMessage only) gets it again;
     * the repeat is an idle poll, a wait that takes host input, so a key pressed meanwhile is
     * returned by the next call, ahead of the WM_PAINT (before P47b: never, the game hung) */
    {
        uint16_t dlg = w16_create_window(0u, "#32770", 0u, 0u, 0x90000000u, 100, 100, 200, 100, 0u, 0u,
                                         0u, 0u);   /* WS_POPUP | WS_VISIBLE: its client needs painting */
        int got = -1;
        int k;
        CHECK(dlg != 0u && w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
                  mem_rd16(VM_PTR(sel, 2u)) == 0x000Fu && mem_rd16(VM_PTR(sel, 0u)) == dlg,
              "P47b: a window's WM_PAINT, not dispatched");
        (void)hw_window_message(WM_KEYDOWN, 0x0Du, (intptr_t)(1 | (0x1C << 16)));
        for (k = 0; k < 4 && got < 0; k++) {
            if (w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0u, 0u, W16_PM_REMOVE) &&
                mem_rd16(VM_PTR(sel, 2u)) == 0x0100u && mem_rd16(VM_PTR(sel, 4u)) == 0x0Du) {
                got = k;
            }
        }
        CHECK(got == 1, "P47b: the WM_PAINT again (an idle poll that takes host input), then the key "
              "pressed meanwhile, ahead of it (call %d)", got);
        (void)hw_window_message(WM_KEYUP, 0x0Du, (intptr_t)(1 | (0x1C << 16) | (3u << 30)));
        (void)w16_DestroyWindow(dlg);
        while (w16_PeekMessage(VM_PTR(sel, 0u), 0u, 0x0100u, 0x0108u, W16_PM_REMOVE)) {
        }
    }
    /* extension PAU1: a window-menu span is no game time: the emulated clock, GetTickCount and the timers do not
     * move over it, and no timer falls due because of it afterwards (no burst) */
    {
        W16TimerMsg tm;
        uint16_t tid;
        uint64_t c0;
        uint32_t k0;
        w16_host_start(W16_TIMING_HOST);
        w16_host_sync(W16_SYNC_POLL);
        while (w16_timer_take(1, 0u, NULL, &tm, 1)) {
        }
        tid = w16_SetTimer(0u, 0u, 220u, 0u);  /* four ticks */
        (void)hw_window_message(WM_ENTERMENULOOP, TRUE, 0);
        w16_host_sync(W16_SYNC_POLL);          /* the clock up to the pause's start */
        c0 = w16_clock_us();
        k0 = w16_clock_tick_count();
        Sleep(400u);
        w16_host_sync(W16_SYNC_POLL);          /* a sync point within the pause */
        CHECK(w16_clock_us() == c0, "PAU1: the emulated clock stands still while the window menu is open");
        (void)hw_window_message(WM_EXITMENULOOP, TRUE, 0);
        w16_host_sync(W16_SYNC_POLL);
        CHECK(tid != 0u && w16_clock_us() - c0 < 100000u && w16_clock_tick_count() - k0 < 100u,
              "PAU1: after the menu the game's clock and GetTickCount went on without the 400 ms span (%llu us, %u ms)",
              (unsigned long long)(w16_clock_us() - c0), (unsigned)(w16_clock_tick_count() - k0));
        CHECK(!w16_timer_take(1, 0u, NULL, &tm, 0), "PAU1: no timer falls due because of the menu's span");
        (void)w16_KillTimer(0u, tid);
    }
    w16_host_timing = W16_TIMING_NONE;
    (void)next_event(&e);
}

/* civ64's start-up checks (win64/civ64_start.c, phase 6): each failure names its cause */
static int parse(Civ64Options *o, char *err, size_t n, const wchar_t *a1, const wchar_t *a2,
                 const wchar_t *a3, const wchar_t *a4)
{
    wchar_t *argv[5];
    int argc = 1;
    argv[0] = L"civ64.exe";
    if (a1 != NULL) {
        argv[argc++] = (wchar_t *)a1;
    }
    if (a2 != NULL) {
        argv[argc++] = (wchar_t *)a2;
    }
    if (a3 != NULL) {
        argv[argc++] = (wchar_t *)a3;
    }
    if (a4 != NULL) {
        argv[argc++] = (wchar_t *)a4;
    }
    err[0] = '\0';
    return civ64_parse_args(argc, argv, o, err, n);
}

static int write_file(const char *path, const uint8_t *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    size_t put;
    if (f == NULL) {
        return -1;
    }
    put = fwrite(data, 1, n, f);
    fclose(f);
    return put == n ? 0 : -1;
}

static int open_data(const char *dir, char *err, size_t n, uint32_t *size)
{
    wchar_t w[CIV64_PATH];
    wchar_t full[CIV64_PATH];
    uint8_t *data = NULL;
    int r;
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, w, CIV64_PATH);
    err[0] = '\0';
    r = civ64_open_data(w, full, &data, size, err, n);
    free(data);
    return r;
}

static void test_start(const char *gamedata, const char *outdir)
{
    static uint8_t exe[CIV_EXE_SIZE];
    static uint8_t screen[640 * 480];
    static uint8_t rgb[768];
    Civ64Options o;
    char err[1024];
    char dir[1100];
    char path[1200];
    wchar_t wdir[CIV64_PATH];
    uint32_t size = 0u;
    uint32_t frames;
    FILE *f;
    size_t got = 0u;
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.scale == 0 &&
              o.timing == W16_TIMING_CLASSIC && o.data[0] == L'\0' && o.dump[0] == L'\0',
          "no options: auto scale, classic timing, the program's directory");
    CHECK(parse(&o, err, sizeof err, L"--scale", L"auto", L"--timing", L"classic") == 0 &&
              o.scale == 0 && o.timing == W16_TIMING_CLASSIC,
          "--scale auto --timing classic");
    CHECK(parse(&o, err, sizeof err, L"--scale", L"3", L"--data", L"D:\\civ") == 0 &&
              o.scale == 3 && wcscmp(o.data, L"D:\\civ") == 0,
          "--scale 3 --data");
    CHECK(parse(&o, err, sizeof err, L"--scale", L"8", NULL, NULL) == 0 && o.scale == 8,
          "--scale 8 (extension 5.7)");
    CHECK(parse(&o, err, sizeof err, L"--scale", L"9", NULL, NULL) != 0 &&
              strstr(err, "from 1 to 8") != NULL,
          "--scale 9 refused: %s", err);
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.policy == -1 &&
              o.filter == -1 && o.aspect == -1 && o.fullscreen == 0 && o.window_w == 0,
          "no presentation options: civ64.cfg or the defaults decide");
    CHECK(parse(&o, err, sizeof err, L"--scale-mode", L"fit", L"--filter", L"sharp") == 0 &&
              o.policy == PRESENT_FIT && o.filter == PRESENT_SHARP,
          "--scale-mode fit --filter sharp");
    CHECK(parse(&o, err, sizeof err, L"--aspect", L"4:3", L"--fullscreen", NULL) == 0 &&
              o.aspect == PRESENT_ASPECT_4_3 && o.fullscreen == 1,
          "--aspect 4:3 --fullscreen");
    CHECK(parse(&o, err, sizeof err, L"--window", L"1920x1080", L"--dump-presented", L"P") == 0 &&
              o.window_w == 1920 && o.window_h == 1080 && wcscmp(o.dump_presented, L"P") == 0,
          "--window 1920x1080 --dump-presented");
    CHECK(parse(&o, err, sizeof err, L"--window", L"600x400", NULL, NULL) != 0 &&
              strstr(err, "at least 640x480") != NULL,
          "--window below 640x480 refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--window", L"1920x1080", L"--scale", L"2") != 0 &&
              strstr(err, "cannot be combined") != NULL,
          "--window with --scale refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--scale-mode", L"zoom", NULL, NULL) != 0 &&
              strstr(err, "integer or fit") != NULL,
          "--scale-mode zoom refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--dos-data", L"none", NULL, NULL) == 0 &&
              wcscmp(o.dos_data, L"none") == 0,
          "--dos-data none");
    CHECK(parse(&o, err, sizeof err, L"--timing", L"fast", NULL, NULL) != 0 &&
              strstr(err, "classic or host") != NULL,
          "--timing fast refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--data", NULL, NULL, NULL) != 0 &&
              strstr(err, "Usage:") != NULL,
          "--data without a value: the usage");
    CHECK(parse(&o, err, sizeof err, L"--seed-time", L"0", NULL, NULL) != 0 &&
              strstr(err, "Usage:") != NULL,
          "a harness option refused: the usage");
    CHECK(parse(&o, err, sizeof err, L"--dump-frames", L"F", NULL, NULL) == 0 &&
              wcscmp(o.dump, L"F") == 0,
          "--dump-frames");
    /* extension D3 (draft A 11): --graphics windows|dos, -1 when not given; since the Amiga and Atari ST
     * profiles also amiga and atarist (civ64_start.c) */
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.graphics == -1,
          "--graphics not given: -1 (the settings key, else windows)");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"dos", NULL, NULL) == 0 &&
              o.graphics == PRESENT_PROFILE_DOS, "--graphics dos");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"windows", L"--aspect", L"square") == 0 &&
              o.graphics == PRESENT_PROFILE_WINDOWS && o.aspect == PRESENT_SQUARE,
          "--graphics windows");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"amiga", NULL, NULL) == 0 &&
              o.graphics == PRESENT_PROFILE_AMIGA &&
              parse(&o, err, sizeof err, L"--graphics", L"atarist", NULL, NULL) == 0 &&
              o.graphics == PRESENT_PROFILE_ATARI_ST,
          "--graphics amiga, --graphics atarist");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"snes", NULL, NULL) == 0 && o.graphics == PRESENT_PROFILE_SNES,
          "--graphics snes");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"modern", NULL, NULL) == 0 && o.graphics == PRESENT_PROFILE_MODERN,
          "--graphics modern (MODERN-03c)");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"custom", NULL, NULL) == 0 && o.graphics == CIV64_GRAPHICS_CUSTOM &&
              o.dos_ega == -1,
          "--graphics custom (CUSTOM-03): the list's selected mod decides");
    CHECK(parse(&o, err, sizeof err, L"--modern-pack", L"C:\\packs\\Civ-Modern.zip", NULL, NULL) == 0 &&
              wcscmp(o.modern_pack, L"C:\\packs\\Civ-Modern.zip") == 0 &&
              parse(&o, err, sizeof err, L"--modern-pack", NULL, NULL, NULL) != 0,
          "--modern-pack <path>, and without a value refused (MODERN-03c)");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"mac", NULL, NULL) != 0 &&
              strstr(err, "--graphics takes windows, dos, dos-ega, dos-pc98, amiga, atarist, snes, modern or custom.") != NULL,
          "--graphics mac refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--graphics", NULL, NULL, NULL) != 0 &&
              strstr(err, "[--graphics windows|dos|dos-ega|dos-pc98|amiga|atarist|snes|modern|custom]") != NULL,
          "--graphics without a value: the usage names it");
    /* OPT-GFX-EGA-07: dos-ega is the DOS profile with its EGA driver */
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"dos-ega", NULL, NULL) == 0 &&
              o.graphics == PRESENT_PROFILE_DOS && o.dos_ega == 1 &&
              parse(&o, err, sizeof err, L"--graphics", L"dos", NULL, NULL) == 0 && o.dos_ega == 0 &&
              parse(&o, err, sizeof err, L"--graphics", L"amiga", NULL, NULL) == 0 && o.dos_ega == -1 &&
              parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.dos_ega == -1,
          "EGA-07: --graphics dos-ega: DOS, driver 1; dos: 0; another style or none: -1");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"dos-pc98", NULL, NULL) == 0 &&
              o.graphics == PRESENT_PROFILE_DOS && o.dos_ega == 2,
          "PC98-07: --graphics dos-pc98: the DOS profile with driver 2 (the PC-98's)");
    /* extension M (ext-d1-draft-D.md 13, C1): --zoom default|-7..+7 (unit ZF) */
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.zoom_given == 0,
          "--zoom not given (the settings key, else 0)");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"-1", NULL, NULL) == 0 && o.zoom_given &&
              o.zoom == -1, "--zoom -1");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"+1", NULL, NULL) == 0 && o.zoom == 1, "--zoom +1");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"-7", NULL, NULL) == 0 && o.zoom == -7, "--zoom -7");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"+7", NULL, NULL) == 0 && o.zoom == 7, "--zoom +7");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"+8", NULL, NULL) != 0 &&
              parse(&o, err, sizeof err, L"--zoom", L"-8", NULL, NULL) != 0 &&
              parse(&o, err, sizeof err, L"--zoom", L"+10", NULL, NULL) != 0 &&
              parse(&o, err, sizeof err, L"--zoom", L"+", NULL, NULL) != 0,
          "ZF: --zoom +8, -8, +10 and + refused");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"default", NULL, NULL) == 0 && o.zoom_given &&
              o.zoom == 0, "--zoom default");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"0", NULL, NULL) == 0 && o.zoom == 0, "--zoom 0");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"3", NULL, NULL) != 0 &&
              strstr(err, "--zoom takes default, 0, -7 to -1 (half size at -7) or +1 to +7 (double at +7)") != NULL,
          "--zoom 3 refused: %s", err);
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"2", NULL, NULL) != 0, "--zoom 2 refused (+2)");
    CHECK(parse(&o, err, sizeof err, L"--zoom", L"1", NULL, NULL) != 0, "--zoom 1 refused (+1)");
    /* extension WL: --windowless 0|1 */
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.windowless == -1,
          "WL: --windowless not given (the settings key, else off)");
    CHECK(parse(&o, err, sizeof err, L"--windowless", L"1", NULL, NULL) == 0 && o.windowless == 1, "WL: --windowless 1");
    CHECK(parse(&o, err, sizeof err, L"--windowless", L"0", NULL, NULL) == 0 && o.windowless == 0, "WL: --windowless 0");
    CHECK(parse(&o, err, sizeof err, L"--windowless", L"on", NULL, NULL) != 0 &&
              strstr(err, "--windowless takes 0 or 1") != NULL,
          "WL: --windowless on refused: %s", err);
    /* the data directory */
    CHECK(open_data("C:\\x\\original\\CIVWIN", err, sizeof err, &size) != 0 &&
              strstr(err, "refused") != NULL,
          "the original directory refused: %s", err);
    snprintf(dir, sizeof dir, "%s\\w32-no-such-dir", outdir);
    CHECK(open_data(dir, err, sizeof err, &size) != 0 && strstr(err, "does not exist") != NULL,
          "a missing directory: %s", err);
    snprintf(dir, sizeof dir, "%s\\w32-empty", outdir);
    (void)CreateDirectoryA(dir, NULL);
    CHECK(open_data(dir, err, sizeof err, &size) != 0 && strstr(err, "has no civ.exe") != NULL,
          "no civ.exe: %s", err);
    snprintf(dir, sizeof dir, "%s\\w32-small", outdir);
    (void)CreateDirectoryA(dir, NULL);
    snprintf(path, sizeof path, "%s\\civ.exe", dir);
    CHECK(write_file(path, (const uint8_t *)"MZ short", 8u) == 0 &&
              open_data(dir, err, sizeof err, &size) != 0 && strstr(err, "its size") != NULL,
          "a civ.exe of another size: %s", err);
    snprintf(path, sizeof path, "%s\\civ.exe", gamedata);
    f = fopen(path, "rb");
    if (f != NULL) {
        got = fread(exe, 1, sizeof exe, f);
        fclose(f);
    }
    exe[0x4000] ^= 0x01u;
    snprintf(dir, sizeof dir, "%s\\w32-hash", outdir);
    (void)CreateDirectoryA(dir, NULL);
    snprintf(path, sizeof path, "%s\\civ.exe", dir);
    CHECK(got == CIV_EXE_SIZE && write_file(path, exe, sizeof exe) == 0 &&
              open_data(dir, err, sizeof err, &size) != 0 && strstr(err, "SHA-256") != NULL,
          "a civ.exe with one byte changed: %s", err);
    snprintf(dir, sizeof dir, "%s\\", gamedata);
    CHECK(open_data(dir, err, sizeof err, &size) == 0 && size == CIV_EXE_SIZE,
          "the test data copy (with a trailing separator) is accepted: %s", err);
    /* --dump-frames */
    snprintf(dir, sizeof dir, "%s\\w32-no-frames", outdir);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, CIV64_PATH);
    CHECK(civ64_open_dump(wdir, err, sizeof err) != 0 && strstr(err, "does not exist") != NULL,
          "--dump-frames into a missing directory: %s", err);
    snprintf(dir, sizeof dir, "%s\\w32-frames", outdir);
    (void)CreateDirectoryA(dir, NULL);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, CIV64_PATH);
    memset(screen, 7, sizeof screen);
    rgb[21] = 0x12u;
    CHECK(civ64_open_dump(wdir, err, sizeof err) == 0, "--dump-frames into %s", dir);
    host_present(screen, 640, 480, rgb, 0, 0, 640, 480);
    frames = hw_frames();
    (void)hw_set_dump_dir(NULL);
    snprintf(path, sizeof path, "%s\\frame-%05u.bmp", dir, (unsigned)frames);
    f = fopen(path, "rb");
    got = 0u;
    if (f != NULL) {
        static uint8_t bmp[14 + 40 + 1024 + 640 * 480 + 1];
        got = fread(bmp, 1, sizeof bmp, f);
        fclose(f);
        CHECK(got == 14u + 40u + 1024u + 640u * 480u && bmp[0] == 'B' && bmp[1] == 'M' &&
                  bmp[28] == 8u && bmp[54 + 4 * 7 + 2] == 0x12u && bmp[14 + 40 + 1024] == 7u,
              "frame-%05u.bmp: an 8-bit BMP of the screen and palette (%u bytes)",
              (unsigned)frames, (unsigned)got);
    } else {
        CHECK(0, "frame-%05u.bmp written", (unsigned)frames);
    }
    host_present(screen, 640, 480, rgb, 0, 0, 640, 480);
    snprintf(path, sizeof path, "%s\\frame-%05u.bmp", dir, (unsigned)(frames + 1u));
    CHECK(GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES, "no frame after the dump ends");
    CHECK((civ64_check_fonts(err, sizeof err) == 0) == (host_system_font(&size) != NULL),
          "the system font check agrees with host_system_font");
}

/* F111: the remembered placement is taken by the next window unless a first size is given and
 * only on a monitor; hw_placement reports it (in full screen the placement it returns to); the
 * end of a move or a size runs the settings hook */
/* ---- extension LP (the user's direction of 2026-10-11 about 22:15 UTC): where the window starts.
 * hw_place_decide is pure (host_win32.h): first start centred in the primary work area, a remembered
 * rectangle kept while it meets any monitor ("entirely off-screen" is the rule, the user's decision
 * of about 22:20 UTC), else the work area's top-left corner.  Extension UX4: kept only while Windows
 * gives it as it is and a usable part of its title bar strip is in a work area ---- */
static int place_is(const HwPlaceRect *a, int32_t l, int32_t t, int32_t r, int32_t b)
{
    return a->l == l && a->t == t && a->r == r && a->b == b;
}

static void test_place_decide(void)
{
    static const HwPlaceRect one[1] = {{0, 0, 1920, 1080}};
    static const HwPlaceRect two[2] = {{0, 0, 1920, 1080}, {1920, 0, 3840, 1080}};
    static const HwPlaceRect left[2] = {{-1920, 0, 0, 1080}, {0, 0, 1920, 1080}};
    static const HwPlaceRect work = {0, 0, 1920, 1040};          /* a taskbar of 40 at the bottom */
    static const HwPlaceRect work_top = {0, 40, 1920, 1080};     /* a taskbar of 40 at the top */
    static const HwPlaceRect work_left = {60, 0, 1920, 1080};    /* a taskbar of 60 at the left */
    /* extension UX4: the largest window Windows gives (the virtual screen's size and 20) and a title bar strip of
     * 31 (100 %) */
    static const HwPlaceFit f1 = {1940, 1100, 31};
    static const HwPlaceFit f2 = {3860, 1100, 31};
    HwPlaceRect w;
    HwPlaceRect o;
    int k;
    /* the first start: centred horizontally and vertically in the work area */
    k = hw_place_decide(one, 1, &work, 0, NULL, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED && place_is(&o, 312, 20, 1608, 1019),
          "place: nothing remembered: centred in the work area (%d,%d..%d,%d)", (int)o.l, (int)o.t,
          (int)o.r, (int)o.b);
    k = hw_place_decide(one, 1, &work_top, 0, NULL, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED && place_is(&o, 312, 60, 1608, 1059),
          "place: a top taskbar: centred in the work area below it");
    k = hw_place_decide(one, 1, &work_left, 0, NULL, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED && place_is(&o, 60 + 282, 40, 60 + 282 + 1296, 40 + 999),
          "place: a left taskbar: centred in the work area right of it");
    w = (HwPlaceRect){100, 120, 1000, 820};
    k = hw_place_decide(one, 1, &work, 0, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED && place_is(&o, 312, 20, 1608, 1019),
          "place: --window or --scale gives the size (have 0): centred, the remembered one unused");
    k = hw_place_decide(one, 1, &work, 0, NULL, 3000, 2000, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED && place_is(&o, 0, 0, 3000, 2000),
          "place: a default size larger than the work area is never placed above or left of it");
    /* remembered, inside */
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, 100, 120, 1000, 820), "place: remembered inside: kept");
    /* remembered, straddling two adjacent monitors */
    w = (HwPlaceRect){1500, 100, 2500, 800};
    k = hw_place_decide(two, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, 1500, 100, 2500, 800),
          "place: straddling two monitors: kept");
    /* partly off-screen keeps its position (the user's rule: only entirely off-screen moves it) */
    w = (HwPlaceRect){1800, 1000, 2400, 1500};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, 1800, 1000, 2400, 1500),
          "place: partly off-screen (right and below): kept");
    w = (HwPlaceRect){-500, 100, 100, 600};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, -500, 100, 100, 600),
          "place: partly off-screen (left): kept");
    /* entirely off-screen: the work area's top-left corner, the remembered size when it fits */
    w = (HwPlaceRect){-200000, -200000, -199000, -199000};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1000, 1000),
          "place: entirely off-screen: the top-left corner, the remembered size");
    w = (HwPlaceRect){5000, 100, 5900, 800};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 900, 700),
          "place: entirely to the right of the display: the top-left corner");
    k = hw_place_decide(one, 1, &work_top, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 40, 900, 740),
          "place: a top taskbar does not cover the title bar (the work area's corner)");
    k = hw_place_decide(one, 1, &work_left, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 60, 0, 960, 700),
          "place: a left taskbar does not cover the title bar");
    w = (HwPlaceRect){0, 1080, 800, 1500};                       /* touches the edge only */
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 800, 420),
          "place: only touching a monitor's edge is not meeting it");
    /* remembered bigger than the work area (and entirely off-screen): the default size, clamped */
    w = (HwPlaceRect){5000, 5000, 7500, 6500};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999),
          "place: remembered larger than the work area: the default first size at the top-left");
    k = hw_place_decide(one, 1, &work, 1, &w, 3000, 2000, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1920, 1040),
          "place: and the default clamped to the work area");
    w = (HwPlaceRect){5000, 5000, 5900, 7000};                   /* only too tall */
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999),
          "place: remembered taller than the work area: the default size");
    /* extension UX4: a remembered rectangle larger than Windows' largest window is not kept (LP kept it while it
     * met a display; Windows would give its largest size at that corner instead) */
    w = (HwPlaceRect){-100, -100, 2500, 1500};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999),
          "place: larger than Windows' largest window: the corner, the default size (UX4; LP kept it)");
    /* larger than the work area, not than the largest window, title bar on the display: kept */
    w = (HwPlaceRect){-10, 0, 1930, 1100};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, -10, 0, 1930, 1100),
          "place: exactly the largest window, larger than the work area, title bar shown: kept");
    w = (HwPlaceRect){-10, 0, 1931, 1100};
    k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999),
          "place: one pixel wider than the largest window: the corner, the default size");
    /* a monitor with negative coordinates to the left of the primary one */
    w = (HwPlaceRect){-1500, 100, -600, 700};
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, -1500, 100, -600, 700),
          "place: on a monitor left of the primary one (negative coordinates): kept");
    w = (HwPlaceRect){-1000, 100, 1000, 700};
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, -1000, 100, 1000, 700),
          "place: straddling the negative-coordinate monitor and the primary one: kept");
    w = (HwPlaceRect){-3000, 100, -2100, 700};
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 900, 600),
          "place: beyond the negative-coordinate monitor: the PRIMARY work area's top-left");
    w = (HwPlaceRect){-2900, 0, -1920, 500};                     /* ends where the monitor starts */
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 980, 500),
          "place: ending at the negative monitor's left edge is off-screen");
    /* extension UX4: one pixel of the title bar on a display is not usable (LP kept it); twice the strip is */
    w = (HwPlaceRect){-2900, 0, -1919, 500};                     /* one pixel on it */
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 981, 500),
          "place: one pixel on the negative-coordinate monitor: the corner (UX4; LP kept it)");
    w = (HwPlaceRect){-2900, 0, -1858, 500};                     /* 62 pixels on it */
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_KEPT && place_is(&o, -2900, 0, -1858, 500),
          "place: twice the strip's height (62) of its title bar on the monitor: kept");
    w = (HwPlaceRect){-2900, 0, -1859, 500};                     /* 61 */
    k = hw_place_decide(left, 2, &work, 1, &w, 1296, 999, &f2, &o);
    CHECK(k == HW_PLACE_TOPLEFT, "place: 61 pixels of the title bar: the corner");
    /* a remembered window with no monitor known (cannot be shown): the corner */
    w = (HwPlaceRect){100, 120, 1000, 820};
    k = hw_place_decide(NULL, 0, &work, 1, &w, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 900, 700), "place: no monitor known: the corner");
    /* have without a rectangle is the first start */
    k = hw_place_decide(one, 1, &work, 1, NULL, 1296, 999, &f1, &o);
    CHECK(k == HW_PLACE_CENTRED, "place: have without a rectangle: centred");
    /* ---- extension UX4 (begin; the user's LP-8 result of 2026-10-16) ---- */
    {
        static const HwPlaceRect a8[1] = {{0, 0, 5120, 1552}};   /* a 5120 x 1600 display, a taskbar of 48 */
        static const HwPlaceFit f8 = {5140, 1620, 31};
        static const HwPlaceRect got8 = {-4050, -5130, 1090, -3510};   /* what Windows gave (base host) */
        static const HwPlaceRect bottom[1] = {{0, 0, 1920, 1040}};
        HwPlaceRect c;
        w = (HwPlaceRect){-4050, -5130, 2137, 1412};             /* the user's window=-4050,-5130,2137,1412 */
        k = hw_place_decide(a8, 1, &a8[0], 1, &w, 1296, 999, NULL, &o);
        CHECK(k == HW_PLACE_KEPT, "place: LP's rule (no fit) kept the user's LP-8 value: the defect");
        CHECK(!hw_place_usable(a8, 1, &got8, 31) && !hw_place_usable(a8, 1, &got8, 0),
              "place: the rectangle Windows gave it (5140 x 1620 at -4050,-5130) is on no display");
        k = hw_place_decide(a8, 1, &a8[0], 1, &w, 1296, 999, &f8, &o);
        CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999),
              "place: the user's LP-8 value (6187 x 6542, larger than the largest window): the corner, the "
              "default size (%d,%d..%d,%d)", (int)o.l, (int)o.t, (int)o.r, (int)o.b);
        /* the title bar strip: at least half its height in a work area */
        w = (HwPlaceRect){100, -16, 900, 600};
        k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 800, 616),
              "place: 15 of the title bar's 31 rows on the display: the corner, the remembered size");
        w = (HwPlaceRect){100, -15, 900, 600};
        k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_KEPT && place_is(&o, 100, -15, 900, 600), "place: 16 of its 31 rows: kept");
        /* the title bar under a bottom taskbar (the work areas, not the monitors, are checked) */
        w = (HwPlaceRect){100, 1030, 900, 1500};
        k = hw_place_decide(bottom, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 800, 470),
              "place: the title bar under the taskbar (10 rows in the work area): the corner");
        /* a sliver at the right edge */
        w = (HwPlaceRect){1890, 100, 2690, 700};
        k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 800, 600), "place: 30 pixels of the title bar: the corner");
        w = (HwPlaceRect){1858, 100, 2658, 700};
        k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_KEPT, "place: 62 pixels of the title bar at the right edge: kept");
        /* empty rectangles: never kept; the corner with the default size */
        w = (HwPlaceRect){100, 100, 100, 500};
        k = hw_place_decide(one, 1, &work, 1, &w, 1296, 999, &f1, &o);
        CHECK(k == HW_PLACE_TOPLEFT && place_is(&o, 0, 0, 1296, 999), "place: an empty rectangle: the default");
        CHECK(!hw_place_usable(one, 1, &w, 31) && !hw_place_usable(one, 1, &w, 0),
              "place: an empty rectangle is never usable");
        w = (HwPlaceRect){1919, 1079, 2500, 1500};
        CHECK(hw_place_usable(one, 1, &w, 0) && !hw_place_usable(one, 1, &w, 31),
              "place: strip 0 is LP's any overlap; strip 31 asks for a usable title bar");
        hw_place_corner(&work_left, 0, 500, 1296, 999, &c);
        CHECK(place_is(&c, 60, 0, 1356, 999), "place: the corner rule: an empty size takes the default");
        hw_place_corner(&work_left, 1860, 1080, 1296, 999, &c);
        CHECK(place_is(&c, 60, 0, 1920, 1080), "place: the corner rule: a size that fits the work area is kept");
    }
    /* ---- extension UX4 (end) ---- */
}

static void test_placement(void)
{
    int l = 0;
    int t = 0;
    int r = 0;
    int b = 0;
    int mx = 0;
    WINDOWPLACEMENT p;
    MONITORINFO pmi;
    POINT origin = {0, 0};
    int dx;
    int dy;
    hw_destroy_window();
    pmi.cbSize = sizeof pmi;
    CHECK(GetMonitorInfoW(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), &pmi),
          "the primary monitor's information");
    dx = pmi.rcWork.left - pmi.rcMonitor.left;                 /* workspace to screen coordinates */
    dy = pmi.rcWork.top - pmi.rcMonitor.top;
    CHECK(hw_placement(&l, &t, &r, &b, &mx) == 0, "no window: no placement");
    /* nothing remembered: the first start is centred in the primary monitor's work area */
    hw_set_placement(0, 0, 0, 0, 0);
    CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
              l >= pmi.rcWork.left && t >= pmi.rcWork.top && r <= pmi.rcWork.right &&
              b <= pmi.rcWork.bottom && abs((l - pmi.rcWork.left) - (pmi.rcWork.right - r)) <= 1 &&
              abs((t - pmi.rcWork.top) - (pmi.rcWork.bottom - b)) <= 1,
          "the first start is centred in the primary work area (%d,%d..%d,%d in %ld,%ld..%ld,%ld)",
          l, t, r, b, (long)pmi.rcWork.left, (long)pmi.rcWork.top, (long)pmi.rcWork.right,
          (long)pmi.rcWork.bottom);
    hw_destroy_window();
    hw_set_placement(100, 120, 1000, 820, 0);
    CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
              l == 100 && t == 120 && r == 1000 && b == 820 && mx == 0,
          "the remembered placement is taken (%d,%d..%d,%d)", l, t, r, b);
    memset(&p, 0, sizeof p);
    p.length = sizeof p;
    CHECK(GetWindowPlacement((HWND)hw_window(), &p) && p.rcNormalPosition.left + dx == 100 &&
              p.rcNormalPosition.bottom + dy == 820,
          "the window's own normal rectangle (workspace coordinates)");
    g_hook_calls = 0;
    hw_set_settings_hook(hook);
    (void)hw_window_message(WM_EXITSIZEMOVE, 0u, 0);
    CHECK(g_hook_calls == 1, "the end of a move or a size runs the settings hook");
    hw_set_settings_hook(NULL);
    hw_destroy_window();
    CHECK(hw_create_window_ex(0, 800, 600, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
              !(l == 100 && t == 120 && r == 1000 && b == 820) &&
              abs((l - pmi.rcWork.left) - (pmi.rcWork.right - r)) <= 1 &&
              abs((t - pmi.rcWork.top) - (pmi.rcWork.bottom - b)) <= 1,
          "--window gives the first size: the placement is not taken, the window is centred");
    hw_destroy_window();
    hw_set_placement(-200000, -200000, -199000, -199000, 0);
    CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
              l == pmi.rcWork.left && t == pmi.rcWork.top,
          "entirely off-screen (no monitor): the primary work area's top-left (%d,%d)", l, t);
    hw_destroy_window();
    hw_set_placement(pmi.rcWork.right - 150, pmi.rcWork.bottom - 150, pmi.rcWork.right + 850,
                     pmi.rcWork.bottom + 850, 0);                /* partly off-screen: kept */
    CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
              l == pmi.rcWork.right - 150 && t == pmi.rcWork.bottom - 150,
          "partly off-screen: the remembered position is kept (%d,%d)", l, t);
    hw_destroy_window();
    hw_set_placement(100, 120, 1000, 820, 1);
    CHECK(hw_create_window_ex(0, 0, 0, 1, 0) == 0 && hw_fullscreen() &&
              hw_placement(&l, &t, &r, &b, &mx) && l == 100 && r == 1000 && mx == 1,
          "full screen: the remembered placement, maximized, is the one it returns to");
    hw_destroy_window();
    /* ---- extension UX4 (begin; the user's LP-8 result of 2026-10-16): the edited value
     * window=-4050,-5130,2137,1412 met the primary monitor, so LP kept it, and Windows gave the window its largest
     * size at that corner, entirely above the displays, which civ64 then wrote back.  Now the window starts at the
     * primary work area's top-left corner, and hw_placement (what civ64 writes back at exit) is that rectangle. */
    {
        HwPlaceFit fit;
        RECT wr;
        int k;
        hw_set_placement(-4050, -5130, 2137, 1412, 0);
        CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_placement(&l, &t, &r, &b, &mx) &&
                  l == pmi.rcWork.left && t == pmi.rcWork.top && r > l && b > t && r <= pmi.rcWork.right &&
                  b <= pmi.rcWork.bottom && mx == 0,
              "UX4: the user's LP-8 value: the primary work area's top-left, inside it (%d,%d..%d,%d)", l, t, r, b);
        k = hw_place_last(&fit);
        CHECK((k == HW_PLACE_TOPLEFT || k == HW_PLACE_MOVED) && fit.max_w > 0 && fit.max_h > 0 && fit.strip > 0,
              "UX4: decided by the fit (largest %d x %d, strip %d): result %d", (int)fit.max_w, (int)fit.max_h,
              (int)fit.strip, k);
        CHECK(GetWindowRect((HWND)hw_window(), &wr) &&
                  MonitorFromRect(&wr, MONITOR_DEFAULTTONULL) != NULL && wr.top >= pmi.rcWork.top,
              "UX4: the window Windows gave is on a display, its title bar in the work area");
        hw_destroy_window();
        /* a value Windows gives as it is, title bar shown: kept, result KEPT */
        hw_set_placement(pmi.rcWork.left + 100, pmi.rcWork.top + 120, pmi.rcWork.left + 1000,
                         pmi.rcWork.top + 820, 0);
        CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_place_last(NULL) == HW_PLACE_KEPT &&
                  hw_placement(&l, &t, &r, &b, &mx) && l == pmi.rcWork.left + 100 && t == pmi.rcWork.top + 120,
              "UX4: a remembered rectangle with its title bar on the display: kept");
        hw_destroy_window();
        /* the title bar above the work area (when no monitor is there): the corner, the remembered size */
        wr.left = pmi.rcWork.left + 100;
        wr.top = pmi.rcWork.top - 700;
        wr.right = pmi.rcWork.left + 1000;
        wr.bottom = pmi.rcWork.top - 600;
        if (MonitorFromRect(&wr, MONITOR_DEFAULTTONULL) == NULL) {
            hw_set_placement(pmi.rcWork.left + 100, pmi.rcWork.top - 700, pmi.rcWork.left + 1000,
                             pmi.rcWork.top + 20, 0);
            CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && hw_place_last(NULL) == HW_PLACE_TOPLEFT &&
                      hw_placement(&l, &t, &r, &b, &mx) && l == pmi.rcWork.left && t == pmi.rcWork.top &&
                      r - l == 900 && b - t == 720,
                  "UX4: only the bottom of the window on the display: the corner, the remembered size "
                  "(%d,%d..%d,%d)", l, t, r, b);
            hw_destroy_window();
        }
    }
    /* ---- extension UX4 (end) ---- */
    hw_set_placement(0, 0, 0, 0, 0);
}

/* ---- extension ICO1 (the user's report of 2026-10-22): started in full screen and switched to windowed with
 * Alt+Enter, the title bar had no application icon.  The window carries the application icon itself (WM_SETICON
 * ICON_BIG / ICON_SMALL, resource 1 at the system's icon sizes) from its creation, and every full-screen switch
 * clears and sets it again (hw_icon_sets) so that Windows takes it for the title bar again.  Base: WM_GETICON returns
 * no icon (only the class had them).  This program has no icon resource: the icon comes from civ64.exe beside it,
 * loaded as a resource file (hw_set_icon_module). */
static int ico1_size(HICON icon, int *w, int *h)
{
    ICONINFO ii;
    BITMAP bm;
    int ok;
    *w = 0;
    *h = 0;
    if (icon == NULL || !GetIconInfo(icon, &ii)) {
        return 0;
    }
    ok = GetObjectW(ii.hbmColor != NULL ? ii.hbmColor : ii.hbmMask, sizeof bm, &bm) != 0;
    if (ok) {
        *w = bm.bmWidth;
        *h = ii.hbmColor != NULL ? bm.bmHeight : bm.bmHeight / 2;
    }
    if (ii.hbmColor != NULL) {
        (void)DeleteObject(ii.hbmColor);
    }
    if (ii.hbmMask != NULL) {
        (void)DeleteObject(ii.hbmMask);
    }
    return ok;
}

static HICON g_ico1_big;
static HICON g_ico1_small;

static int ico1_icons(const char *when, uint32_t sets)
{
    HWND h = (HWND)hw_window();
    HICON big = h != NULL ? (HICON)SendMessageW(h, WM_GETICON, ICON_BIG, 0) : NULL;
    HICON small = h != NULL ? (HICON)SendMessageW(h, WM_GETICON, ICON_SMALL, 0) : NULL;
    int bw = 0;
    int bh = 0;
    int sw = 0;
    int sh = 0;
    int ok = big != NULL && small != NULL && big != small && (g_ico1_big == NULL || big == g_ico1_big) &&
             (g_ico1_small == NULL || small == g_ico1_small) && ico1_size(big, &bw, &bh) && ico1_size(small, &sw, &sh) && bw == GetSystemMetrics(SM_CXICON) &&
             bh == GetSystemMetrics(SM_CYICON) && sw == GetSystemMetrics(SM_CXSMICON) &&
             sh == GetSystemMetrics(SM_CYSMICON) && hw_icon_sets() == sets;
    CHECK(ok, "ICO1: %s: WM_GETICON gives the application icon, large %p (%dx%d) and small %p (%dx%d), set %u times",
          when, (void *)big, bw, bh, (void *)small, sw, sh, (unsigned)hw_icon_sets());
    if (ok) {
        g_ico1_big = big;                      /* the same handles in every later step */
        g_ico1_small = small;
    }
    return ok;
}

static void test_ico1_host(void)
{
    uint32_t n;
    LONG_PTR style;
    wchar_t exe[MAX_PATH];
    wchar_t *slash;
    HMODULE res = NULL;
    hw_destroy_window();
    hw_set_placement(0, 0, 0, 0, 0);
    if (GetModuleFileNameW(NULL, exe, MAX_PATH) > 0u && (slash = wcsrchr(exe, L'\\')) != NULL) {
        wcscpy(slash + 1, L"civ64.exe");
        res = LoadLibraryExW(exe, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    }
    CHECK(res != NULL, "ICO1: civ64.exe beside this program, loaded as a resource file");
    hw_set_icon_module(res);
    /* started in full screen (--fullscreen, the remembered setting): created windowed, the icons set, then full */
    n = hw_icon_sets();
    CHECK(hw_create_window_ex(0, 0, 0, 1, 0) == 0 && hw_fullscreen(), "ICO1: the window created in full screen");
    style = GetWindowLongPtrW((HWND)hw_window(), GWL_STYLE);
    CHECK((style & WS_POPUP) != 0 && (style & WS_CAPTION) != WS_CAPTION,
          "ICO1: full screen: a popup without a caption");
    (void)ico1_icons("started in full screen", n + 2u);
    /* Alt+Enter: windowed, the caption and the window menu back, the icons cleared and set again */
    hw_set_fullscreen(0);
    style = GetWindowLongPtrW((HWND)hw_window(), GWL_STYLE);
    CHECK(!hw_fullscreen() && (style & WS_CAPTION) == WS_CAPTION && (style & WS_SYSMENU) != 0 &&
              (style & WS_POPUP) == 0,
          "ICO1: Alt+Enter: windowed with a caption and a window menu (style %#llx)", (unsigned long long)style);
    (void)ico1_icons("full screen, then windowed", n + 3u);
    hw_set_fullscreen(1);
    (void)ico1_icons("windowed, then full screen again", n + 4u);
    hw_set_fullscreen(0);
    (void)ico1_icons("and windowed again", n + 5u);
    hw_destroy_window();
    /* started windowed: the same icons through full screen and back */
    n = hw_icon_sets();
    CHECK(hw_create_window_ex(0, 0, 0, 0, 0) == 0 && !hw_fullscreen(), "ICO1: the window created windowed");
    (void)ico1_icons("started windowed", n + 1u);
    hw_set_fullscreen(1);
    (void)ico1_icons("windowed, then full screen", n + 2u);
    hw_set_fullscreen(0);
    (void)ico1_icons("full screen, then windowed", n + 3u);
    hw_set_fullscreen(0);                      /* already windowed: nothing changes */
    CHECK(hw_icon_sets() == n + 3u, "ICO1: no switch, no new set");
    hw_destroy_window();
    hw_set_icon_module(NULL);                  /* the icons stay alive (not destroyed): the module stays loaded */
}

/* ---- OPT-AUDIO-MT32-03 (the user's decision of 2026-10-29: libmt32emu inside civ64.exe, its licence in the About
 * box): civ64.exe's RCDATA 3 is libmt32emu's COPYING.LESSER.txt byte for byte; the About box's text is the port's
 * licence, the third-party notice and that licence with CRLF line ends and no page breaks; without the resource
 * (this program's own module) a sentence says the LGPL is missing ---- */
static void test_mt32_licence(const char *gamedata)
{
    static char file[32768];
    static wchar_t want[65536];
    static wchar_t bare[8192];
    char path[1200];
    wchar_t exe[MAX_PATH];
    wchar_t *slash;
    const wchar_t *about;
    const wchar_t *gap;
    const char *data = NULL;
    HMODULE res = NULL;
    HRSRC r = NULL;
    DWORD size = 0u;
    size_t n = 0u, k = 0u, i, head = 0u;
    FILE *f;
    snprintf(path, sizeof path, "%s\\..\\..\\third_party\\mt32emu\\COPYING.LESSER.txt", gamedata);
    f = fopen(path, "rb");
    if (f != NULL) {
        n = fread(file, 1, sizeof file, f);
        fclose(f);
    }
    CHECK(n > 26000u && n < sizeof file, "MT32-03: libmt32emu's licence file %s (%u bytes)", path, (unsigned)n);
    for (i = 0u; i < n && k + 2u < sizeof want / sizeof want[0]; i++) {
        if (file[i] == '\f') {
            continue;
        }
        if (file[i] == '\n') {
            want[k++] = L'\r';
        }
        want[k++] = (wchar_t)(unsigned char)file[i];
    }
    want[k] = L'\0';
    about = hw_about_license();                /* this program's module: no RCDATA 3 */
    gap = wcsstr(about, L"(The GNU Lesser General Public License, version 2.1, is missing from this program's "
                        L"resources.)");
    if (gap != NULL && (size_t)(gap - about) < sizeof bare / sizeof bare[0]) {
        head = (size_t)(gap - about);
        wmemcpy(bare, about, head);
        bare[head] = L'\0';
    }
    CHECK(head > 0u && wcsncmp(about, L"MIT License\r\n", 13u) == 0,
          "MT32-03: without the resource: the port's licence, the notice, then a sentence that the LGPL is missing");
    CHECK(wcsstr(bare, L"\r\n\r\nThird-party software\r\n\r\nThe DOS MT-32 sound uses libmt32emu 2.8.3, a part of "
                       L"the Munt project (https://github.com/munt/munt), compiled into this program unchanged.") !=
                  NULL &&
              wcsstr(bare, L"Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Dean Beeler, Jerome Fisher\r\n"
                           L"Copyright (C) 2011-2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev\r\n"
                           L"Copyright (C) 2015-2022 Sergey V. Mikayev\r\n") != NULL &&
              wcsstr(bare, L"either version 2.1 of the License, or (at your option) any later version.") != NULL &&
              wcsstr(bare, L"not endorsed by or affiliated with Roland Corporation.") != NULL &&
              wcsstr(bare, L"libmt32emu incorporates a SHA-1 implementation (https://code.google.com/archive/p/"
                           L"smallsha1/), distributed under the BSD 3-clause license:\r\n\r\n Copyright (c) 2011, "
                           L"Micael Hildenborg\r\n All rights reserved.\r\n") != NULL &&
              wcsstr(bare, L" SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.\r\n\r\n") != NULL &&
              wcsstr(bare, L"\x201C" L"Chicago 12.1\x201D (https://fontstruct.com/fontstructions/show/2230457) by "
                           L"\x201C" L"kamekku14\x201D") != NULL &&
              wcsstr(bare, L"by Damien Guard, which is licensed under a Creative Commons Attribution Share Alike "
                           L"license (http://creativecommons.org/licenses/by-sa/3.0/).") != NULL &&
              wcsstr(bare, L"needs a copy of the original game to run.") != NULL &&
              wcsstr(bare, L"needs a copy of the original game to run.") < wcsstr(bare, L"Third-party software"),
          "MT32-03: the notice after the port's licence: libmt32emu 2.8.3 of Munt, unchanged, its three copyright "
          "lines, the LGPL 2.1 or later, Roland not affiliated; the BSD notice of its SHA-1 (smallsha1); SYS75: "
          "Chicago 12.1's CC BY-SA credit (kamekku14, after Damien Guard's Chicago 12)");
    if (GetModuleFileNameW(NULL, exe, MAX_PATH) > 0u && (slash = wcsrchr(exe, L'\\')) != NULL) {
        wcscpy(slash + 1, L"civ64.exe");
        res = LoadLibraryExW(exe, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    }
    r = res != NULL ? FindResourceW(res, MAKEINTRESOURCEW(3), MAKEINTRESOURCEW(10)) : NULL;
    if (r != NULL) {
        HGLOBAL g = LoadResource(res, r);
        data = g != NULL ? (const char *)LockResource(g) : NULL;
        size = SizeofResource(res, r);
    }
    CHECK(data != NULL && n > 0u && size == n && memcmp(data, file, n) == 0,
          "MT32-03: civ64.exe's RCDATA 3 is COPYING.LESSER.txt byte for byte (%u and %u bytes)", (unsigned)size,
          (unsigned)n);
    hw_set_icon_module(res);
    about = hw_about_license();
    CHECK(res != NULL && head > 0u && wcsncmp(about, bare, head) == 0 && wcscmp(about + head, want) == 0 &&
              wcsstr(about, L"\t\t  GNU LESSER GENERAL PUBLIC LICENSE\r\n\t\t       Version 2.1, February 1999\r\n") ==
                  about + head &&
              wcsstr(about, L"\f") == NULL,
          "MT32-03: with civ64.exe's resources: the port's licence, the notice, then the LGPL 2.1 whole (%u "
          "characters, CRLF, no page breaks)", (unsigned)wcslen(want));
    hw_set_icon_module(NULL);
    if (res != NULL) {
        (void)FreeLibrary(res);
    }
}

/* ---- extension LP (the user's requests of 2026-10-11): the settings key wheel_zoom behind the system
 * menu's "Mouse wheel zooms the map", and civ64.exe's version information 1.0 ---- */
static const wchar_t *ver_str(const void *data, const wchar_t *name)
{
    wchar_t q[96];
    void *p = NULL;
    UINT n = 0u;
    (void)swprintf(q, sizeof q / sizeof q[0], L"\\StringFileInfo\\040904B0\\%ls", name);
    return VerQueryValueW(data, q, &p, &n) && p != NULL && n > 0u ? (const wchar_t *)p : NULL;
}

static void test_lp(const char *outdir)
{
    static Civ64Cfg a;
    static Civ64Cfg b;
    static BYTE vdata[8192];
    char dir[1100];
    char file[1200];
    char text[512];
    wchar_t wroot[CIV64_PATH];
    wchar_t path[MAX_PATH];
    wchar_t *slash;
    FILE *f;
    size_t got = 0u;
    DWORD z = 0u;
    DWORD vsz;
    DWORD n;
    void *p = NULL;
    UINT pn = 0u;
    size_t i;
    static const wchar_t *const bad[] = {L"2", L"yes", L"", L" 1", L"01", L"-1", L"true", L"0 "};
    snprintf(dir, sizeof dir, "%s\\lp", outdir);
    (void)_mkdir(dir);
    snprintf(file, sizeof file, "%s\\civ64.cfg", dir);
    (void)remove(file);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wroot, CIV64_PATH);
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_wheel_zoom(&a) == -1, "settings: no wheel_zoom key: absent (the default, on, applies)");
    CHECK(civ64_cfg_set_wheel_zoom(&a, 0) == 0 && civ64_cfg_wheel_zoom(&a) == 0 &&
              civ64_cfg_save(&a) == 0,
          "settings: wheel_zoom 0 set and saved");
    memset(text, 0, sizeof text);
    f = fopen(file, "rb");
    if (f != NULL) {
        got = fread(text, 1u, sizeof text - 1u, f);
        (void)fclose(f);
    }
    CHECK(got > 0u && strstr(text, "wheel_zoom=0") != NULL, "settings: the file holds wheel_zoom=0");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_wheel_zoom(&b) == 0, "settings: read back: 0 (off)");
    CHECK(civ64_cfg_set_wheel_zoom(&b, 1) == 0 && civ64_cfg_save(&b) == 0, "settings: wheel_zoom 1 saved");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_wheel_zoom(&a) == 1 && wcscmp(civ64_cfg_get(&a, "wheel_zoom"), L"1") == 0,
          "settings: read back: 1 (on)");
    for (i = 0u; i < sizeof bad / sizeof bad[0]; i++) {
        (void)civ64_cfg_set(&a, "wheel_zoom", bad[i]);
        if (civ64_cfg_wheel_zoom(&a) != -1) {
            CHECK(0, "settings: the value \"%ls\" must read as absent", bad[i]);
        }
    }
    CHECK(civ64_cfg_wheel_zoom(&a) == -1, "settings: an invalid wheel_zoom value is ignored");
    f = fopen(file, "wb");
    if (f != NULL) {
        (void)fputs("wheel_zoom=maybe\r\nscale_mode=fit\r\n", f);
        (void)fclose(f);
    }
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_wheel_zoom(&b) == -1 && civ64_cfg_get(&b, "scale_mode") != NULL &&
              wcscmp(civ64_cfg_get(&b, "scale_mode"), L"fit") == 0,
          "settings: an invalid wheel_zoom in the file is ignored, the other keys are read");
    (void)remove(file);
    /* civ64.exe, beside this program: VERSIONINFO 1.3.7 (WL3 1.2, PAU1 1.2.1, V122 1.2.2, DV 1.2.3, ZS 1.2.4, ONE 1.2.5, MODERN-60 1.3, FORUM-63 1.3.1,
     * FORUM-67 1.3.2, PERF-68 1.3.3, FB-134 1.3.4, F366 1.3.5, ZF 1.3.6, FIX137 1.3.7) and civ64's own
     * names (GetFileVersionInfoW) */
    n = GetModuleFileNameW(NULL, path, MAX_PATH);
    slash = n > 0u && n < MAX_PATH ? wcsrchr(path, L'\\') : NULL;
    vsz = 0u;
    if (slash != NULL) {
        wcscpy(slash + 1, L"civ64.exe");
        vsz = GetFileVersionInfoSizeW(path, &z);
    }
    CHECK(vsz > 0u && vsz <= sizeof vdata && GetFileVersionInfoW(path, 0u, vsz, vdata),
          "civ64.exe has version information (%lu bytes)", (unsigned long)vsz);
    if (vsz > 0u && vsz <= sizeof vdata) {
        const VS_FIXEDFILEINFO *fi = NULL;
        const wchar_t *s;
        if (VerQueryValueW(vdata, L"\\", &p, &pn) && p != NULL && pn >= sizeof *fi) {
            fi = (const VS_FIXEDFILEINFO *)p;
        }
        CHECK(fi != NULL && fi->dwSignature == 0xFEEF04BDu && fi->dwFileVersionMS == 0x00010003u &&
                  fi->dwFileVersionLS == 0x00070000u && fi->dwProductVersionMS == 0x00010003u &&
                  fi->dwProductVersionLS == 0x00070000u && fi->dwFileType == VFT_APP &&
                  fi->dwFileOS == VOS_NT_WINDOWS32,
              "civ64.exe: FILEVERSION and PRODUCTVERSION 1,3,7,0, an application for Windows NT");
        s = ver_str(vdata, L"FileVersion");
        CHECK(s != NULL && wcscmp(s, L"1.3.7") == 0, "civ64.exe: FileVersion \"1.3.7\"");
        s = ver_str(vdata, L"ProductVersion");
        CHECK(s != NULL && wcscmp(s, L"1.3.7") == 0, "civ64.exe: ProductVersion \"1.3.7\"");
        s = ver_str(vdata, L"ProductName");
        CHECK(s != NULL && wcscmp(s, L"Sid Meier's Civilization 64bit") == 0,
              "civ64.exe: ProductName \"Sid Meier's Civilization 64bit\"");
        s = ver_str(vdata, L"FileDescription");
        CHECK(s != NULL && wcscmp(s, L"Sid Meier's Civilization 64bit (civ64)") == 0,
              "civ64.exe: FileDescription");
        s = ver_str(vdata, L"OriginalFilename");
        CHECK(s != NULL && wcscmp(s, L"civ64.exe") == 0, "civ64.exe: OriginalFilename \"civ64.exe\"");
        CHECK(VerQueryValueW(vdata, L"\\VarFileInfo\\Translation", &p, &pn) && p != NULL && pn >= 4u &&
                  ((const WORD *)p)[0] == 0x0409u && ((const WORD *)p)[1] == 1200u,
              "civ64.exe: translation 0x0409, 1200 (Unicode)");
    }
    /* extension PAU1 (the user's decision of 2026-10-22 about 13:25 UTC): civ64.exe carries the windowless menus'
     * image civ-winmenu-bg.png as RCDATA 2 (win64/civ64.rc), which the menus accept; no file beside it is needed */
    {
        HMODULE em = slash != NULL ? LoadLibraryExW(path, NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)
                                   : NULL;
        HRSRC er = em != NULL ? FindResourceW(em, MAKEINTRESOURCEW(2), MAKEINTRESOURCEW(10)) : NULL;
        HGLOBAL eg = er != NULL ? LoadResource(em, er) : NULL;
        const uint8_t *ed = eg != NULL ? (const uint8_t *)LockResource(eg) : NULL;
        DWORD esz = er != NULL ? SizeofResource(em, er) : 0u;
        CHECK(ed != NULL && esz == 5419u && memcmp(ed, "\x89PNG\r\n\x1a\n", 8) == 0,
              "PAU1: civ64.exe has the menu image as RCDATA 2 (%lu bytes; the user's file has 5419)",
              (unsigned long)esz);
        CHECK(ed != NULL && present_set_menu_png(ed, (uint32_t)esz) == 1,
              "PAU1: the embedded image is accepted as the windowless menus' picture");
        (void)present_set_menu_png(NULL, 0u);  /* back to the tile for the later tests */
        if (em != NULL) {
            (void)FreeLibrary(em);
        }
    }
}

/* ---- extension UX2 (the user's results of 2026-10-16): the start profile (the command line before the
 * key graphics; the Windows fallback) is marked in the system menu as it starts, and the marks follow
 * the state whenever the menu opens.  UX2's aspect checks (the square default, the key aspect_320x200)
 * are superseded by extension UX3 (test_ux3: the 4:3 default again, the key aspect_4_3). */
static void write_cfg(const char *file, const char *text)
{
    FILE *f = fopen(file, "wb");
    if (f != NULL) {
        (void)fputs(text, f);
        (void)fclose(f);
    }
}

static void test_ux2(const char *outdir)
{
    static Civ64Cfg a;
    static Civ64Cfg b;
    Civ64Options o;
    char err[512];
    char dir[1100];
    char file[1200];
    wchar_t wroot[CIV64_PATH];
    HMENU m;
    snprintf(dir, sizeof dir, "%s\\ux2", outdir);
    (void)_mkdir(dir);
    snprintf(file, sizeof file, "%s\\civ64.cfg", dir);
    (void)remove(file);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wroot, CIV64_PATH);
    /* extension UX3: UX2's aspect checks (its square default and the key aspect_320x200) went to test_ux3 */
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    /* the start profile's choice: the command line before the key graphics */
    write_cfg(file, "graphics=dos\r\n");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_start_graphics(&o, &a) == PRESENT_PROFILE_DOS, "UX2: graphics=dos remembered: DOS");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"windows", NULL, NULL) == 0 &&
              civ64_start_graphics(&o, &a) == PRESENT_PROFILE_WINDOWS,
          "UX2: --graphics windows over the remembered dos");
    write_cfg(file, "graphics=windows\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"dos", NULL, NULL) == 0 &&
              civ64_start_graphics(&o, &b) == PRESENT_PROFILE_DOS,
          "UX2: --graphics dos over the remembered windows");
    write_cfg(file, "graphics=DOS\r\n");
    civ64_cfg_load(&b, wroot);
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    CHECK(civ64_start_graphics(&o, &b) == PRESENT_PROFILE_WINDOWS &&
              civ64_start_graphics(&o, NULL) == PRESENT_PROFILE_WINDOWS,
          "UX2: an invalid graphics value, or no file: Windows");
    /* OPT-GFX-EGA-07: the run's DOS driver: the command line, the key graphics, the key dos_graphics, else VGA */
    CHECK(civ64_start_dos_ega(&o, &b) == 0 && civ64_start_dos_ega(&o, NULL) == 0, "EGA-07: no DOS style kept: VGA");
    write_cfg(file, "graphics=dos-ega\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_start_graphics(&o, &b) == PRESENT_PROFILE_DOS && civ64_start_dos_ega(&o, &b) == 1,
          "EGA-07: graphics=dos-ega remembered: the DOS profile with the EGA driver");
    CHECK(parse(&o, err, sizeof err, L"--graphics", L"dos", NULL, NULL) == 0 && civ64_start_dos_ega(&o, &b) == 0 &&
              parse(&o, err, sizeof err, L"--graphics", L"windows", NULL, NULL) == 0 &&
              civ64_start_graphics(&o, &b) == PRESENT_PROFILE_WINDOWS && civ64_start_dos_ega(&o, &b) == 1,
          "EGA-07: --graphics dos over it: VGA; --graphics windows: Windows, the remembered DOS style's EGA kept");
    write_cfg(file, "graphics=windows\r\ndos_graphics=ega\r\n");
    civ64_cfg_load(&b, wroot);
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    CHECK(civ64_start_graphics(&o, &b) == PRESENT_PROFILE_WINDOWS && civ64_start_dos_ega(&o, &b) == 1,
          "EGA-07: graphics=windows, dos_graphics=ega: Windows, the DOS profile's driver EGA");
    write_cfg(file, "graphics=dos\r\ndos_graphics=ega\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_start_dos_ega(&o, &b) == 0, "EGA-07: graphics=dos decides before dos_graphics: VGA");
    write_cfg(file, "graphics=dos-pc98\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_start_graphics(&o, &b) == PRESENT_PROFILE_DOS && civ64_start_dos_ega(&o, &b) == 2,
          "PC98-07: graphics=dos-pc98 remembered: the DOS profile with the PC-98 driver");
    write_cfg(file, "graphics=windows\r\ndos_graphics=pc98\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_start_graphics(&o, &b) == PRESENT_PROFILE_WINDOWS && civ64_start_dos_ega(&o, &b) == 2 &&
              parse(&o, err, sizeof err, L"--graphics", L"dos-ega", NULL, NULL) == 0 && civ64_start_dos_ega(&o, &b) == 1,
          "PC98-07: graphics=windows, dos_graphics=pc98: Windows, the DOS driver PC-98; --graphics dos-ega over it: EGA");
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    write_cfg(file, "graphics=custom\r\ndos_graphics=ega\r\n");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_start_graphics(&o, &b) == CIV64_GRAPHICS_CUSTOM && civ64_start_dos_ega(&o, &b) == 1 &&
              parse(&o, err, sizeof err, L"--graphics", L"windows", NULL, NULL) == 0 &&
              civ64_start_graphics(&o, &b) == PRESENT_PROFILE_WINDOWS,
          "CUSTOM-03: graphics=custom remembered: the Custom style (the DOS driver from dos_graphics); --graphics over it");
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    write_cfg(file, "graphics=windows\r\n");
    civ64_cfg_load(&b, wroot);
    (void)remove(file);
    if (hw_window() == NULL || (m = GetSystemMenu((HWND)hw_window(), FALSE)) == NULL) {
        return;
    }
    /* the profile at the start: the window, created first, with Windows.  Since the Options dialog (2026-10-28) the
     * window menu marks no profile (UX2's radio marks); the profile to come is what the Options dialog's Graphics
     * page selects */
    (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    hw_update_menu();
    CHECK(profile_to_come() == PRESENT_PROFILE_WINDOWS, "UX2: before the start: Windows to come");
    present_frame_init(&g_w32_tf, 320, 200);
    present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
    CHECK(hw_start_profile(civ64_start_graphics(&o, &a)) == PRESENT_PROFILE_DOS &&
              present_profile_visible() == PRESENT_PROFILE_DOS && present_profile_pending() == -1 &&
              profile_to_come() == PRESENT_PROFILE_DOS,
          "UX2: graphics=dos remembered: the run starts in DOS, DOS to come at once");
    (void)parse(&o, err, sizeof err, L"--graphics", L"windows", NULL, NULL);
    CHECK(hw_start_profile(civ64_start_graphics(&o, &a)) == PRESENT_PROFILE_WINDOWS &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "UX2: --graphics windows over graphics=dos: Windows");
    (void)parse(&o, err, sizeof err, L"--graphics", L"dos", NULL, NULL);
    CHECK(hw_start_profile(civ64_start_graphics(&o, &b)) == PRESENT_PROFILE_DOS &&
              profile_to_come() == PRESENT_PROFILE_DOS,
          "UX2: --graphics dos: DOS");
#if CIV_OBSERVER
    /* the marks follow the state as the menu opens, whatever menu WM_INITMENU names; since the Options dialog
     * (2026-10-28) shown with the window menu's own marks (Normal zoom's here; UX2 had the profiles'): a zoom level
     * set without the host's marks, as civ64's start sets the remembered one */
    (void)pmap_request_zoom(1, 0, 0, 0, NULL);
    CHECK(pmap_level() == 1 && marked(m, 0x10D0u),
          "UX2: a level set without the host's marks leaves Normal zoom checked (the old pattern)");
    (void)hw_window_message(WM_INITMENU, 0u, 0);
    CHECK(!marked(m, 0x10D0u), "UX2: WM_INITMENU naming another menu: Normal zoom unchecked at +1");
    (void)pmap_request_zoom(0, 0, 0, 0, NULL);
    (void)hw_window_message(WM_INITMENUPOPUP, (uintptr_t)m, (intptr_t)MAKELPARAM(0, TRUE));
    CHECK(pmap_level() == 0 && marked(m, 0x10D0u), "UX2: WM_INITMENUPOPUP of the window menu: Normal zoom checked at 0");
#endif
    (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && present_profile_pending() == -1, "UX2: the DOS start");
    /* the profile to come after the player's switches from the DOS start: the chord, the DOS graphics command,
     * each switched at the next tick; the menu opened after each (WM_INITMENU naming another menu) */
    hw_set_profile_hook(profile_hook);
    g_prof_calls = 0;
    profile_chord();
    CHECK(present_profile_pending() == PRESENT_PROFILE_WINDOWS && g_prof_calls == 1 &&
              g_prof_last == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "UX2: from the DOS start, Ctrl+Shift+Backspace: Windows requested, recorded and to come");
    present_tick_at(host_now_us());
    (void)hw_window_message(WM_INITMENU, 0u, 0);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && present_profile_pending() == -1,
          "UX2: switched at the tick: Windows shown");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 2 &&
              profile_to_come() == PRESENT_PROFILE_DOS,
          "UX2: the DOS graphics command: DOS requested and to come");
    present_tick_at(host_now_us());
    (void)hw_window_message(WM_INITMENU, 0u, 0);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && present_profile_pending() == -1 &&
              g_prof_last == PRESENT_PROFILE_DOS,
          "UX2: switched at the tick: DOS shown");
    profile_chord();
    present_tick_at(host_now_us());
    (void)hw_window_message(WM_INITMENU, 0u, 0);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && present_profile_pending() == -1 &&
              g_prof_calls == 3 && g_prof_last == PRESENT_PROFILE_WINDOWS,
          "UX2: the chord again, switched at the tick: Windows shown");
    hw_set_profile_hook(NULL);
    drain();
#if CIV_OBSERVER
    /* the zoom items: a level set without the host's marks (the start's remembered zoom) */
    (void)pmap_request_zoom(PMAP_ZOOM_OUT, 0, 0, 0, NULL);
    (void)hw_window_message(WM_INITMENUPOPUP, (uintptr_t)m, (intptr_t)MAKELPARAM(0, TRUE));
    CHECK(pmap_level() == PMAP_ZOOM_OUT && !marked(m, 0x10D0u) && (GetMenuState(m, 0x10C0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
          "UX2: a zoom level set before the menu opens is shown as it opens (Normal zoom unchecked, Zoom out "
          "grayed at -7)");
    (void)pmap_request_zoom(0, 0, 0, 0, NULL);
#endif
    /* the fallback: graphics=dos remembered without the DOS profile (its files missing) */
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    CHECK(hw_start_profile(civ64_start_graphics(&o, &a)) == PRESENT_PROFILE_WINDOWS &&
              present_profile_visible() == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "UX2: graphics=dos without the DOS files: Windows");
    present_frame_free(&g_w32_tf);
    hw_update_menu();
}

/* ---- extension UX3 (the user's direction of 2026-10-16 about 10:21) ----
 * The settings rule of "4:3 aspect ratio for 320 x 200 screens": the default 4:3 again; the key aspect_4_3
 * (1 or 0) read, anything else absent; the old keys aspect and aspect_320x200 never read and removed at every
 * save, aspect_4_3 kept as it is when the run made no choice; --aspect over the key.  The aspect hook called
 * with the new state only for the player's choice of 4:3 (the command 0x1060; the menu's texts and mnemonics
 * left with HM's Display submenu, since the Options dialog of 2026-10-28), before the settings hook.  A profile
 * whose square_only gives 1 keeps a 320x200 frame square under
 * 4:3; its change alone re-lays out at the tick, the window's mouse points and the pointer's factors follow
 * the shown layout under both shapes (fit at 1280x960: square 1280x800 at 0,80, 4:3 1280x960). */
static int g_ux3_calls;
static int g_ux3_last = -2;
static int g_ux3_at_settings = -1;

static void ux3_aspect_hook(int four_three)
{
    g_ux3_calls++;
    g_ux3_last = four_three;
}

static int g_a43_calls;                  /* extension A43: the gameplay item's hook */
static int g_a43_last = -2;
static int g_a43_at_settings = -1;

static void ux3_settings_hook(void)
{
    g_ux3_at_settings = g_ux3_calls;
    g_a43_at_settings = g_a43_calls;
}

static void a43_play_hook(int four_three)
{
    g_a43_calls++;
    g_a43_last = four_three;
}

static int g_crt_calls;                  /* extension CRT: the scanlines item's hook */
static int g_crt_last = -2;

static void crt_hook(int on)
{
    g_crt_calls++;
    g_crt_last = on;
}

/* how many items of menu m have the mnemonic c (case-insensitive); extension HM: every item of m, the system's
 * included (UX3 counted civ64's ids 0x1010..0x10F0 of the one-level menu; HM gave it a submenu; since the Options
 * dialog, 2026-10-28, test_hm gives the one-level window menu again) */
static int mnemonic_count(HMENU m, wchar_t c)
{
    int n = GetMenuItemCount(m);
    int k = 0;
    int i;
    for (i = 0; i < n; i++) {
        wchar_t t[128];
        const wchar_t *a;
        t[0] = L'\0';
        if (GetMenuStringW(m, (UINT)i, t, 128, MF_BYPOSITION) <= 0) {
            continue;
        }
        a = wcschr(t, L'&');
        if (a != NULL && a[1] != L'\0' && towlower(a[1]) == towlower(c)) {
            k++;
        }
    }
    return k;
}

static void test_ux3(const char *outdir)
{
    static Civ64Cfg a;
    static Civ64Cfg b;
    static const char *const bad[] = {"aspect_4_3=2\r\n", "aspect_4_3=\r\n", "aspect_4_3=4:3\r\n",
                                      "aspect_4_3=square\r\n", "aspect_4_3= 1\r\n", "aspect_4_3=01\r\n"};
    Civ64Options o;
    char err[512];
    char dir[1100];
    char file[1200];
    wchar_t wroot[CIV64_PATH];
    const PresentLayout *L;
    HostEvent e;
    int policy;
    int filter;
    int aspect;
    int kx = 0;
    int ky = 0;
    int hx = 0;
    int hy = 0;
    int cw = 0;
    int ch = 0;
    int i;
    snprintf(dir, sizeof dir, "%s\\ux3", outdir);
    (void)_mkdir(dir);
    snprintf(file, sizeof file, "%s\\civ64.cfg", dir);
    (void)remove(file);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wroot, CIV64_PATH);
    /* the default: 4:3 */
    civ64_cfg_load(&a, wroot);
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.aspect == -1 && civ64_cfg_aspect(&a) == -1 &&
              civ64_start_aspect(&o, &a) == PRESENT_ASPECT_4_3 && civ64_start_aspect(&o, NULL) == PRESENT_ASPECT_4_3,
          "UX3: no --aspect, no settings file: 4:3");
    /* the old keys: never read, removed at the next save; no choice in the run: no aspect_4_3 written */
    write_cfg(file, "scale_mode=integer\r\nfilter=nearest\r\naspect=square\r\naspect_320x200=square\r\n"
                    "fullscreen=0\r\n");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_get(&a, "aspect") != NULL && civ64_cfg_get(&a, "aspect_320x200") != NULL &&
              civ64_cfg_aspect(&a) == -1 && civ64_start_aspect(&o, &a) == PRESENT_ASPECT_4_3,
          "UX3: aspect=square and aspect_320x200=square (builds before UX3): not read, 4:3");
    CHECK(civ64_cfg_set_aspect(&a, -1) == 0 && civ64_cfg_get(&a, "aspect") == NULL &&
              civ64_cfg_get(&a, "aspect_320x200") == NULL && civ64_cfg_get(&a, "aspect_4_3") == NULL &&
              civ64_cfg_save(&a) == 0,
          "UX3: a save with no choice in the run: both old keys removed, no aspect_4_3 written");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_get(&b, "aspect") == NULL && civ64_cfg_get(&b, "aspect_320x200") == NULL &&
              civ64_cfg_get(&b, "aspect_4_3") == NULL && civ64_cfg_get(&b, "scale_mode") != NULL &&
              civ64_cfg_get(&b, "fullscreen") != NULL && civ64_start_aspect(&o, &b) == PRESENT_ASPECT_4_3,
          "UX3: read back: no aspect key, the other keys kept, 4:3");
    /* the player's choice: written, then kept by saves without a choice */
    CHECK(civ64_cfg_set_aspect(&b, 0) == 0 && civ64_cfg_get(&b, "aspect_4_3") != NULL &&
              wcscmp(civ64_cfg_get(&b, "aspect_4_3"), L"0") == 0 && civ64_cfg_save(&b) == 0,
          "UX3: the player's square written: aspect_4_3=0");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_aspect(&a) == 0 && civ64_start_aspect(&o, &a) == PRESENT_SQUARE,
          "UX3: read back: the remembered square holds");
    CHECK(civ64_cfg_set_aspect(&a, -1) == 0 && civ64_cfg_aspect(&a) == 0 && civ64_cfg_save(&a) == 0,
          "UX3: a later run with no choice keeps aspect_4_3=0");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_aspect(&b) == 0 && civ64_start_aspect(&o, &b) == PRESENT_SQUARE, "UX3: still square");
    CHECK(civ64_cfg_set_aspect(&b, 1) == 0 && civ64_cfg_save(&b) == 0, "UX3: the player's 4:3 written");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_aspect(&a) == 1 && civ64_start_aspect(&o, &a) == PRESENT_ASPECT_4_3 &&
              wcscmp(civ64_cfg_get(&a, "aspect_4_3"), L"1") == 0,
          "UX3: read back: aspect_4_3=1, 4:3");
    /* extension A43: the key aspect_play_4_3 (off unless "1"), written only by a choice; --aspect gameplay|both */
    CHECK(civ64_cfg_aspect_play(&a) == -1 && civ64_cfg_set_aspect_play(&a, -1) == 0 &&
              civ64_cfg_get(&a, "aspect_play_4_3") == NULL,
          "A43: no aspect_play_4_3: absent, and a save without a choice writes none");
    CHECK(civ64_cfg_set_aspect_play(&a, 1) == 0 && civ64_cfg_save(&a) == 0, "A43: the player's gameplay 4:3 written");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_aspect_play(&b) == 1 && civ64_start_aspect(&o, &b) == (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY) &&
              wcscmp(civ64_cfg_get(&b, "aspect_play_4_3"), L"1") == 0,
          "A43: read back: aspect_play_4_3=1, both bits");
    CHECK(civ64_cfg_set_aspect_play(&b, 0) == 0 && civ64_cfg_aspect_play(&b) == 0 &&
              civ64_start_aspect(&o, &b) == PRESENT_ASPECT_4_3,
          "A43: the player's unchecking: aspect_play_4_3=0, the intro bit alone");
    CHECK(parse(&o, err, sizeof err, L"--aspect", L"gameplay", NULL, NULL) == 0 &&
              civ64_start_aspect(&o, &b) == PRESENT_ASPECT_PLAY &&
              parse(&o, err, sizeof err, L"--aspect", L"both", NULL, NULL) == 0 &&
              civ64_start_aspect(&o, &b) == (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY) &&
              parse(&o, err, sizeof err, L"--aspect", L"square", NULL, NULL) == 0 &&
              civ64_start_aspect(&o, &b) == PRESENT_SQUARE &&
              parse(&o, err, sizeof err, L"--aspect", L"wide", NULL, NULL) != 0,
          "A43: --aspect gameplay, both, square for the run; anything else refused");
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.crt == -1 &&
              parse(&o, err, sizeof err, L"--crt", L"1", NULL, NULL) == 0 && o.crt == 1 &&
              parse(&o, err, sizeof err, L"--crt", L"0", NULL, NULL) == 0 && o.crt == 0 &&
              parse(&o, err, sizeof err, L"--crt", L"on", NULL, NULL) != 0,
          "CRT: --crt 0|1 (-1 without it); anything else refused");
    CHECK(parse(&o, err, sizeof err, NULL, NULL, NULL, NULL) == 0 && o.music[0] == L'\0' &&
              parse(&o, err, sizeof err, L"--music-sfx", L"none", NULL, NULL) == 0 && wcscmp(o.music, L"none") == 0,
          "AMS: --music-sfx (empty without it)");
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    write_cfg(file, "aspect=4:3\r\naspect_320x200=4:3\r\naspect_4_3=0\r\n");
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_start_aspect(&o, &a) == PRESENT_SQUARE, "UX3: only aspect_4_3 counts (0 over the old keys' 4:3)");
    /* the command line before the file (never written: civ64_main.c writes only the menu's choice) */
    CHECK(parse(&o, err, sizeof err, L"--aspect", L"4:3", NULL, NULL) == 0 &&
              civ64_start_aspect(&o, &a) == PRESENT_ASPECT_4_3,
          "UX3: --aspect 4:3 over the remembered square");
    write_cfg(file, "aspect_4_3=1\r\n");
    civ64_cfg_load(&a, wroot);
    CHECK(parse(&o, err, sizeof err, L"--aspect", L"square", NULL, NULL) == 0 &&
              civ64_start_aspect(&o, &a) == PRESENT_SQUARE,
          "UX3: --aspect square over the remembered 4:3");
    (void)parse(&o, err, sizeof err, NULL, NULL, NULL, NULL);
    for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); i++) {
        write_cfg(file, bad[i]);
        civ64_cfg_load(&a, wroot);
        CHECK(civ64_cfg_aspect(&a) == -1 && civ64_start_aspect(&o, &a) == PRESENT_ASPECT_4_3,
              "UX3: an invalid aspect_4_3 (%d) reads as absent: 4:3", i);
    }
    (void)remove(file);
    if (hw_window() == NULL) {
        return;
    }
    /* the menu's texts and mnemonics (UX3, HM, A43: "Integer scaling (whole steps)", the two "4:3 aspect ratio for
     * 320 x 200 ..." items in the Display submenu) are not checked since the Options dialog (2026-10-28): those
     * choices are its Display page's controls (host_options.inc), which quiet mode never opens, and the window menu
     * has no such items (test_hm); their commands 0x1010, 0x1060 and 0x1120 remain */
    /* the aspect hook: the 4:3 command only, with its new state, before the settings hook */
    present_get_options(&policy, &filter, &aspect);
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    hw_set_aspect_hook(ux3_aspect_hook);
    hw_set_settings_hook(ux3_settings_hook);
    g_ux3_calls = 0;
    hw_set_presentation(PRESENT_FIT, PRESENT_SHARP, PRESENT_SQUARE);
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    CHECK(g_ux3_calls == 0, "UX3: hw_set_presentation (the start, the program) never calls the aspect hook");
    g_ux3_at_settings = -1;
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&kx, &ky, &i);
    CHECK(g_ux3_calls == 1 && g_ux3_last == 0 && i == PRESENT_SQUARE && g_ux3_at_settings == 1,
          "UX3: the player turns 4:3 off: square, the aspect hook with 0, then the settings hook");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&kx, &ky, &i);
    CHECK(g_ux3_calls == 2 && g_ux3_last == 1 && i == PRESENT_ASPECT_4_3,
          "UX3: and on again: 4:3, the aspect hook with 1");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1020u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1050u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1040u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1010u, 0);
    CHECK(g_ux3_calls == 2 && g_ux3_at_settings == 2,
          "UX3: the scaling and filter commands call the settings hook, never the aspect hook");
    hw_set_aspect_hook(NULL);
    /* extension A43: the gameplay choice: its own bit and hook, before the settings hook; the intro choice leaves
     * it */
    hw_set_aspect_play_hook(a43_play_hook);
    g_ux3_calls = 0;
    g_a43_calls = 0;
    g_ux3_at_settings = -1;
    (void)hw_window_message(WM_SYSCOMMAND, 0x1120u, 0);
    present_get_options(&kx, &ky, &i);
#if CIV_OBSERVER
    CHECK(g_a43_calls == 1 && g_a43_last == 1 && g_ux3_calls == 0 && g_a43_at_settings == 1 &&
              i == (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY),
          "A43: the player turns the gameplay 4:3 on: its hook with 1, then the settings hook; both bits");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&kx, &ky, &i);
    CHECK(g_a43_calls == 1 && g_ux3_calls == 0 && i == PRESENT_ASPECT_PLAY,
          "A43: the intro 4:3 off: the gameplay bit stays, its hook not called");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1120u, 0);
    present_get_options(&kx, &ky, &i);
    CHECK(g_a43_calls == 2 && g_a43_last == 0 && i == PRESENT_ASPECT_4_3,
          "A43: and the gameplay 4:3 off: its hook with 0, the intro bit alone");
#else
    CHECK(g_a43_calls == 0 && i == PRESENT_ASPECT_4_3,
          "A43: without the observer the gameplay command changes nothing (the Options dialog's check box disabled)");
#endif
    hw_set_aspect_play_hook(NULL);
    hw_set_settings_hook(NULL);
    /* square_only through the window: fit at 1280x960 under 4:3 */
    hw_set_presentation(PRESENT_FIT, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    set_client(1280, 960);
    present_frame_init(&g_w32_tf, 320, 200);
    g_w32_ptr = 1;
    g_w32_square = 1;
    present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
    CHECK(present_start_profile(PRESENT_PROFILE_DOS, NULL) == 0, "UX3: the test profile visible");
    present_tick_at(host_now_us());
    L = present_view_layout();
    hw_cursor_factors(&kx, &ky);
    CHECK(L != NULL && L->an == 1 && L->sw == 1280 && L->sh == 800 && L->oy == 80 && kx == 3 && ky == 3 &&
              cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 && hy == 6 && cw == 9 && ch == 9,
          "UX3: square_only 1: square 1280x800 at 0,80, the pointer at %dx%d (hot spot (%d,%d), %dx%d)", kx, ky, hx,
          hy, cw, ch);
    drain();
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(100, 100));
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 25 && e.y == 5 && !next_event(&e),
          "UX3: square: the client point (100, 100) arrives as (25, 5): (%d, %d)", e.x, e.y);
    g_w32_square = 0;                          /* the scene changes, the frame does not */
    Sleep(2u);                                 /* PERF-68: past the 1 ms tick gate (present.c poll_rest): no core frame */
    present_tick_at(host_now_us());
    L = present_view_layout();
    hw_cursor_factors(&kx, &ky);
    CHECK(L != NULL && L->an == 6 && L->sw == 1280 && L->sh == 960 && L->oy == 0 && kx == 3 && ky == 4 &&
              cursor_hotspot(&hx, &hy, &cw, &ch) && hx == 3 && hy == 8 && cw == 9 && ch == 12,
          "UX3: square_only 0: re-laid out at the tick, 4:3 1280x960, the pointer made again at %dx%d (hot spot "
          "(%d,%d), %dx%d)", kx, ky, hx, hy, cw, ch);
    drain();
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(100, 100));
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 25 && e.y == 20 && !next_event(&e),
          "UX3: 4:3: the same client point arrives as (25, 20): (%d, %d)", e.x, e.y);
    g_w32_square = 1;
    Sleep(2u);                                 /* PERF-68: past the tick gate, as above */
    present_tick_at(host_now_us());
    hw_cursor_factors(&kx, &ky);
    drain();
    (void)hw_window_message(WM_MOUSEMOVE, 0u, lp(100, 100));
    CHECK(kx == 3 && ky == 3 && next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == 25 && e.y == 5,
          "UX3: square_only 1 again: 3x3, (25, 5): (%d, %d)", e.x, e.y);
    g_w32_square = 0;
    g_w32_ptr = 0;
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    hw_set_presentation(policy, filter, aspect);   /* the Windows frame again */
    present_frame_free(&g_w32_tf);
    host_set_cursor(NULL, 0u, 32512u);
    drain();
}
/* ---- extension UX3 (end) ---- */

/* ---- extension UX1: the host's exit.  The pure decision (state x request), the texts, the state
 * (the setup screens until host_game_screen, the game from then on), and in the game with the quiet
 * answer Cancel: the close button / Exit item (SC_CLOSE), Alt+F4 and WM_CLOSE each ask once and
 * change nothing (no event reaches the game, Alt and F4 included; the window stays).  The exits
 * themselves end the process, so they run in children (child_close): before the game at once, in
 * the game after Exit Anyway, both with exit code 0 and F111's settings hook called; Cancel lets
 * the child go on. */
static void test_exit(const char *outdir)
{
    static const int requests[3] = {HW_QUIT_SYSCOMMAND, HW_QUIT_ALT_F4, HW_QUIT_WM_CLOSE};
    static const int states[3] = {HW_IN_SETUP, HW_IN_GAME, HW_IN_HOST_BOX};
    static const int want[3] = {HW_EXIT_NOW, HW_EXIT_ASK, HW_EXIT_IGNORE};
    const intptr_t alt = (intptr_t)(1 | (0x38 << 16) | (1 << 29));
    const intptr_t f4 = (intptr_t)(1 | (0x3E << 16) | (1 << 29));
    HostEvent e;
    char path[1100];
    uint32_t asks;
    int32_t gw = 0;
    int32_t gh = 0;
    int bad = 0;
    int s;
    int r;
    for (s = 0; s < 3; s++) {
        for (r = 0; r < 3; r++) {
            bad += hw_exit_decide(states[s], requests[r]) != want[s];
        }
    }
    CHECK(bad == 0 && hw_exit_decide(HW_IN_GAME, 3) == HW_EXIT_IGNORE &&
              hw_exit_decide(-1, HW_QUIT_ALT_F4) == HW_EXIT_IGNORE && hw_exit_decide(3, HW_QUIT_SYSCOMMAND) == HW_EXIT_IGNORE,
          "UX1 decision: every request exits at once before the game, asks in the game, is ignored while a "
          "host box is open; unknown states and requests are ignored");
    CHECK(wcscmp(hw_exit_text(0), L"Sid Meier's Civilization 64bit") == 0 &&
              wcscmp(hw_exit_text(0), HOST_CAPTIONW) == 0 &&
              wcsstr(hw_exit_text(1), L"unsaved progress will be lost") != NULL &&
              wcscmp(hw_exit_text(2), L"Exit Anyway") == 0 && wcscmp(hw_exit_text(3), L"Cancel") == 0 &&
              wcscmp(hw_exit_text(4), L"&Close\tAlt+F4") == 0 && hw_exit_text(5) == NULL,
          "UX1 texts: the caption, the message (\"%ls\"), Exit Anyway, Cancel, the menu item (HM: \"Close\")",
          hw_exit_text(1));
    if (hw_window() == NULL) {
        return;
    }
    drain();
    CHECK(hw_exit_state() == HW_IN_SETUP, "UX1: before the game window: the setup state");
    (void)host_game_screen(&gw, &gh);          /* what w16 calls as WdwMapOpen opens the map window */
    CHECK(hw_exit_state() == HW_IN_GAME, "UX1: from the game window on: the game");
    hw_set_exit_answer(0);
    asks = hw_exit_asks();
    (void)hw_window_message(WM_SYSCOMMAND, SC_CLOSE, 0);   /* the close button, the Exit item */
    CHECK(hw_exit_asks() == asks + 1u && IsWindow((HWND)hw_window()) && !next_event(&e),
          "UX1: SC_CLOSE in the game asks; Cancel: the window stays, nothing reaches the game");
    (void)hw_window_message(WM_CLOSE, 0u, 0);                /* End task */
    CHECK(hw_exit_asks() == asks + 2u && !next_event(&e), "UX1: WM_CLOSE takes the same path");
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, alt);
    (void)hw_window_message(WM_SYSKEYDOWN, VK_F4, f4);
    (void)hw_window_message(WM_SYSKEYDOWN, VK_F4, f4 | (intptr_t)(1 << 30));   /* a repeat */
    (void)hw_window_message(WM_SYSKEYUP, VK_F4, f4 | (intptr_t)(1 << 30));
    (void)hw_window_message(WM_KEYUP, VK_MENU, (intptr_t)(1 | (0x38 << 16)));
    CHECK(hw_exit_asks() == asks + 3u && IsWindow((HWND)hw_window()) && !next_event(&e),
          "UX1: Alt+F4 asks once (not its repeat); Cancel: neither Alt nor F4 reached the game");
    /* F4 alone is the game's key; an F4 already delivered down makes no chord with Alt */
    (void)hw_window_message(WM_KEYDOWN, VK_F4, (intptr_t)(1 | (0x3E << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_F4 && !next_event(&e),
          "UX1: F4 alone reaches the game");
    (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, alt);
    (void)hw_window_message(WM_SYSKEYDOWN, VK_F4, f4 | (intptr_t)(1 << 30));
    CHECK(hw_exit_asks() == asks + 3u && next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_MENU &&
              next_event(&e) && e.type == HOST_EV_KEYDOWN && e.vk == VK_F4,
          "UX1: Alt with an F4 already down: no chord, the keys reach the game");
    (void)hw_window_message(WM_SYSKEYUP, VK_F4, f4 | (intptr_t)(1 << 30));
    (void)hw_window_message(WM_KEYUP, VK_MENU, (intptr_t)(1 | (0x38 << 16)));
    CHECK(next_event(&e) && e.type == HOST_EV_KEYUP && e.vk == VK_F4 && next_event(&e) &&
              e.type == HOST_EV_KEYUP && e.vk == VK_MENU && !next_event(&e),
          "UX1: and their releases too");
    /* the exits, in children */
    snprintf(path, sizeof path, "%s\\w32-close-setup.txt", outdir);
    CHECK(child("--close-setup", path) == 0 && file_has(path, "[settings]") && !file_has(path, "[went on]"),
          "UX1: before the game the close button ends civ64 at once: exit code 0, the settings written");
    snprintf(path, sizeof path, "%s\\w32-close-game.txt", outdir);
    CHECK(child("--close-game", path) == 0 && file_has(path, "[settings]") && !file_has(path, "[went on]"),
          "UX1: in the game Alt+F4 and Exit Anyway end civ64: exit code 0, the settings written");
    snprintf(path, sizeof path, "%s\\w32-close-cancel.txt", outdir);
    CHECK(child("--close-cancel", path) == 5 && file_has(path, "[went on]"),
          "UX1: in the game Alt+F4 and Cancel: the run goes on");
}

/* a child of test_exit: a hidden window, the settings hook writing "[settings]" to stderr (the file),
 * then one exit; "[went on]" when the run continues, then host_exit(5) */
static void child_settings(void)
{
    fprintf(stderr, "[settings]\n");
    (void)fflush(stderr);
}

static int child_close(const char *mode)
{
    int32_t gw = 0;
    int32_t gh = 0;
    hw_set_quiet(1);
    if (hw_create_window(1, 0) != 0) {
        return 90;
    }
    hw_set_settings_hook(child_settings);
    if (strcmp(mode, "--close-setup") == 0) {
        (void)hw_window_message(WM_SYSCOMMAND, SC_CLOSE, 0);   /* host_exit(0): never returns */
    } else {
        (void)host_game_screen(&gw, &gh);
        hw_set_exit_answer(strcmp(mode, "--close-game") == 0);
        (void)hw_window_message(WM_SYSKEYDOWN, VK_MENU, (intptr_t)(1 | (0x38 << 16) | (1 << 29)));
        (void)hw_window_message(WM_SYSKEYDOWN, VK_F4, (intptr_t)(1 | (0x3E << 16) | (1 << 29)));
    }
    fprintf(stderr, "[went on]\n");
    (void)fflush(stderr);
    host_exit(5);
    return 91;
}

/* ---- extension HM (begin; the user's interim task of 2026-10-17 about 10:08 UTC, docs/verify/BRIEF-hm.md) -------
 * Since the Options dialog (2026-10-28; host_options.inc) the window menu has one level again (add_menu): the
 * system's Restore, Move, Size, Minimize and Maximize, Full screen, a separator, Options..., a separator, Zoom out,
 * Normal zoom and Zoom in, a separator, About..., a separator and Close; every item's kind, id and text, the
 * mnemonics unique.  HM's submenus Display, Map zoom and Graphics and AMS's item left the menu with their ids; their
 * commands remain (the Options dialog's, civ_command).  The marks the menu still has (Full screen checked; Normal
 * zoom checked at level 0, Zoom out and Zoom in grayed at the last levels) after each command, chord, the wheel and
 * the start's level; the other choices through the state the Options dialog shows (profile_to_come, filters_apply,
 * the options); "Switch graphics" (the chord's command) and "Locate DOS files..." (the locate hook) as commands;
 * Close (SC_CLOSE, the default item).  HM's "DOS files present" left with the Graphics submenu (hw_update_menu no
 * longer asks, and its hook is gone).  The real menu loop (an item's command reaching the window procedure as
 * WM_SYSCOMMAND, Close ending the run) runs in a child on a private desktop (child_hm_loop). */
typedef struct HmItem {
    UINT id;                                   /* the command; 0 a separator */
    const wchar_t *text;                       /* NULL: a separator */
} HmItem;

/* add_menu's items below the system's five (HM's separator above Full screen gone with the submenus) */
#define HM_SUBMENU ((UINT)-1)                   /* FORUM-63 (state63): an item that opens a submenu */
static const HmItem g_hm_top[14] = {{0x1070u, L"&Full screen\tAlt+Enter"},
                                   {0u, NULL},
                                   {0x1180u, HM_OPTIONS},
                                   {0u, NULL},
                                   {HM_SUBMENU, L"Sa&ve State"},     /* FORUM-63 (state63): the Save States */
                                   {HM_SUBMENU, L"&Load State"},
                                   {0u, NULL},
                                   {0x10C0u, L"Zoom o&ut\tCtrl+Shift+Minus"},
                                   {0x10D0u, L"Normal &zoom\tCtrl+Shift+0, Home"},
                                   {0x10E0u, L"Zoom &in\tCtrl+Shift+Plus"},
                                   {0u, NULL},
                                   {0x1080u, HM_ABOUT},
                                   {0u, NULL},
                                   {SC_CLOSE, L"&Close\tAlt+F4"}};
/* the ids of HM's submenus' items (Display, the wheel, Graphics), AMS's item and the Amiga and Atari ST commands:
 * none is a window menu item since the Options dialog (the commands remain); 0x1030 is Stretch's, gone since F105 */
static const UINT g_hm_gone[19] = {0x1010u, 0x1020u, 0x1030u, 0x1040u, 0x1050u, 0x1060u, 0x1090u,
                                   0x10A0u, 0x10B0u, 0x10F0u, 0x1100u, 0x1110u, 0x1120u, 0x1130u,
                                   0x1140u, 0x1150u, 0x1160u, 0x1170u, 0x1190u};

/* 1 when menu m holds exactly first + count items and, from position first on, want's kinds, ids and texts (no
 * submenu) */
static int hm_items(HMENU m, int first, const HmItem *want, int count, const char *what)
{
    int i;
    int ok = GetMenuItemCount(m) == first + count;
    if (!ok) {
        printf("  HM %s: %d items, %d wanted\n", what, GetMenuItemCount(m), first + count);
    }
    for (i = 0; ok && i < count; i++) {
        UINT pos = (UINT)(first + i);
        UINT st = GetMenuState(m, pos, MF_BYPOSITION);
        wchar_t t[128];
        t[0] = L'\0';
        (void)GetMenuStringW(m, pos, t, 128, MF_BYPOSITION);
        if (want[i].text == NULL) {
            ok = st != (UINT)-1 && (st & MF_SEPARATOR) != 0u;
        } else {
            ok = st != (UINT)-1 && (st & MF_SEPARATOR) == 0u &&
                 (GetSubMenu(m, (int)pos) != NULL) == (want[i].id == HM_SUBMENU) &&
                 GetMenuItemID(m, (int)pos) == want[i].id && wcscmp(t, want[i].text) == 0;
        }
        if (!ok) {
            printf("  HM %s: item %d (id 0x%X, state 0x%X, \"%ls\") differs\n", what, first + i,
                   (unsigned)GetMenuItemID(m, (int)pos), (unsigned)st, t);
        }
    }
    return ok;
}

/* the mnemonics of menu m (every item with a text, the system's included) given to more than one item */
static int hm_clashes(HMENU m)
{
    int seen[128];
    int n = GetMenuItemCount(m);
    int k = 0;
    int i;
    memset(seen, 0, sizeof seen);
    for (i = 0; i < n; i++) {
        wchar_t t[128];
        const wchar_t *a;
        t[0] = L'\0';
        if (GetMenuStringW(m, (UINT)i, t, 128, MF_BYPOSITION) <= 0) {
            continue;
        }
        for (a = wcschr(t, L'&'); a != NULL && a[1] == L'&'; a = wcschr(a + 2, L'&')) {
        }
        if (a != NULL && a[1] != L'\0' && (unsigned)towlower(a[1]) < 128u && seen[towlower(a[1])]++ > 0) {
            k++;
        }
    }
    return k;
}

/* item id's mark: 1 a radio mark (MFT_RADIOCHECK and checked), 2 a check mark, 0 none; -1 no such item */
static int hm_mark(HMENU m, UINT id)
{
    MENUITEMINFOW mi;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    mi.fMask = MIIM_FTYPE | MIIM_STATE;
    if (!GetMenuItemInfoW(m, id, FALSE, &mi)) {
        return -1;
    }
    if ((mi.fState & MFS_CHECKED) == 0u) {
        return 0;
    }
    return (mi.fType & MFT_RADIOCHECK) != 0u ? 1 : 2;
}

/* 1 when item id is grayed; 0 for an item the menu does not have (as marked) */
static int hm_grayed(HMENU m, UINT id)
{
    UINT st = GetMenuState(m, id, MF_BYCOMMAND);
    return st != (UINT)-1 && (st & MF_GRAYED) != 0u;
}

static int g_hm_locates;

static void hm_locate(void)
{
    g_hm_locates++;
}

#if CIV_OBSERVER
/* Ctrl+Shift with a key (the zoom chords), pressed and released; ext: an extended key (Home) */
static void hm_chord(unsigned vk, unsigned scan, int ext)
{
    intptr_t x = ext ? (intptr_t)1 << 24 : 0;
    ux4_ctrl_shift(0);
    (void)hw_window_message(WM_KEYDOWN, vk, klp(scan, 0, 0) | x);
    (void)hw_window_message(WM_KEYUP, vk, klp(scan, 1, 0) | x);
    ux4_ctrl_shift(1);
}
#endif

/* the menu-loop child's run (test_hm's last check): Close ended it with code 0 after every step's marker, with no
 * step's menu closed by its timer, no watchdog and nothing after Close */
static int hm_loop_ok(const char *path, int code)
{
    int zoom = 1;
#if CIV_OBSERVER
    zoom = file_has(path, "[zoom out]") && file_has(path, "[zoom normal]") && file_has(path, "[zoom in]");
#endif
    return code == 0 && file_has(path, "[desktop]") && zoom && file_has(path, "[options]") &&
           file_has(path, "[about]") && file_has(path, "[full]") && file_has(path, "[close]") &&
           !file_has(path, "[went on]") && !file_has(path, "[watchdog]") && !file_has(path, "[menu closed]");
}

static void test_hm(const char *outdir)
{
    HWND h = (HWND)hw_window();
    HMENU m;
    HostEvent e;
    char path[1100];
    int policy;
    int filter;
    int aspect;
    int p2 = -1;
    int f2 = -1;
    int a2 = -1;
    int first = -1;
    int gone = 0;
    int n;
    int k;
    if (h == NULL || (m = GetSystemMenu(h, FALSE)) == NULL) {
        return;
    }
    drain();
    hw_set_settings_hook(NULL);
    (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    present_get_options(&policy, &filter, &aspect);
    hw_set_presentation(PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_ASPECT_4_3);
    hw_set_wheel_zoom(1);
    (void)pmap_request_zoom(0, 0, 0, 0, NULL);
    hw_update_menu();
    /* the structure and the texts */
    n = GetMenuItemCount(m);
    for (k = 0; k < (int)(sizeof g_hm_gone / sizeof g_hm_gone[0]); k++) {
        if (GetMenuState(m, g_hm_gone[k], MF_BYCOMMAND) != (UINT)-1) {
            printf("  HM: the id 0x%X is in the window menu\n", (unsigned)g_hm_gone[k]);
            gone++;
        }
    }
    CHECK(n == 19 && GetMenuItemID(m, 0) == SC_RESTORE && GetMenuItemID(m, 1) == SC_MOVE &&
              GetMenuItemID(m, 2) == SC_SIZE && GetMenuItemID(m, 3) == SC_MINIMIZE &&
              GetMenuItemID(m, 4) == SC_MAXIMIZE && hm_items(m, 5, g_hm_top, 14, "top level"),
          "the window menu: Restore, Move, Size, Minimize, Maximize (the system's), Full screen (Alt+Enter), "
          "separator, Options..., separator, Save State and Load State (FORUM-63: the two submenus), separator, Zoom out (Ctrl+Shift+Minus), Normal zoom (\"Ctrl+Shift+0, Home\"), "
          "Zoom in (Ctrl+Shift+Plus), separator, About..., separator, Close (Alt+F4); no other submenu; %d items", n);
    CHECK(gone == 0,
          "the window menu has none of HM's submenu items, AMS's item, the Amiga and Atari ST commands or Stretch "
          "(0x1030) since the Options dialog (%d there)", gone);
    CHECK(hm_clashes(m) == 0 && mnemonic_count(m, L'f') == 1 && mnemonic_count(m, L'o') == 1 &&
              mnemonic_count(m, L'u') == 1 && mnemonic_count(m, L'z') == 1 && mnemonic_count(m, L'i') == 1 &&
              mnemonic_count(m, L'a') == 1 && mnemonic_count(m, L'c') == 1,
          "no mnemonic twice in the window menu (the system's items included: %d); f o u z i a c civ64's",
          hm_clashes(m));
    CHECK(GetMenuDefaultItem(m, FALSE, 0u) == SC_CLOSE && !hm_grayed(m, SC_CLOSE) &&
              GetMenuItemID(m, n - 1) == SC_CLOSE && !hm_grayed(m, 0x1180u) && !hm_grayed(m, 0x1080u) &&
              !hm_grayed(m, 0x1070u),
          "HM: Close (SC_CLOSE) last, enabled, the default item; Options..., About... and Full screen enabled");
    /* the marks as the menu opens: check marks on Full screen and Normal zoom only; the other choices as the
     * Options dialog shows them */
    present_get_options(&p2, &f2, &a2);
    CHECK(hm_mark(m, 0x1070u) == 0 && hm_mark(m, 0x10D0u) == 2 && hm_mark(m, 0x10C0u) == 0 &&
              hm_mark(m, 0x10E0u) == 0 && hm_mark(m, 0x1180u) == 0 && hm_mark(m, 0x1080u) == 0 &&
              !hw_fullscreen() && pmap_level() == 0 && p2 == PRESENT_INTEGER && f2 == PRESENT_NEAREST &&
              !filters_apply() && a2 == PRESENT_ASPECT_4_3 && hw_wheel_zoom() == 1 &&
              profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "HM: Normal zoom checked, Full screen and the rest unmarked; integer and nearest (the filters do not "
          "apply), 4:3, the wheel on, Windows graphics to come");
    /* Display (the Options dialog's page; HM's submenu): each command, the state it shows */
    (void)hw_window_message(WM_SYSCOMMAND, 0x1020u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(p2 == PRESENT_FIT && filters_apply(), "HM: Fit to window (0x1020): fit, the filters apply");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1050u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(f2 == PRESENT_SHARP && p2 == PRESENT_FIT, "HM: Sharp filter (0x1050): sharp");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(a2 == PRESENT_SQUARE, "HM: 4:3 for 320 x 200 DOS intro screens off (0x1060): square");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1060u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(a2 == PRESENT_ASPECT_4_3, "HM: and on again: 4:3");
    {
        /* extension CRT: "CRT scanlines" (0x1130) in both builds: the option, its hook, then the settings hook */
        int calls = g_hook_calls;
        hw_set_crt_hook(crt_hook);
        hw_set_settings_hook(hook);              /* test_hm runs without one */
        g_crt_calls = 0;
        (void)hw_window_message(WM_SYSCOMMAND, 0x1130u, 0);
        CHECK(present_crt() == 1 && g_crt_calls == 1 && g_crt_last == 1 && g_hook_calls == calls + 1,
              "CRT: the command turns the scanlines on: the hook with 1, then the settings hook");
        (void)hw_window_message(WM_SYSCOMMAND, 0x1130u, 0);
        CHECK(present_crt() == 0 && g_crt_calls == 2 && g_crt_last == 0 && g_hook_calls == calls + 2,
              "CRT: and off again: the hook with 0");
        hw_set_crt(1);
        CHECK(present_crt() == 1 && g_crt_calls == 2 && g_hook_calls == calls + 2,
              "CRT: hw_set_crt(1), the start state: on, no hook");
        hw_set_crt(0);
        hw_set_crt_hook(NULL);
        hw_set_settings_hook(NULL);
    }
    (void)hw_window_message(WM_SYSCOMMAND, 0x1120u, 0);   /* extension A43 */
    present_get_options(&p2, &f2, &a2);
#if CIV_OBSERVER
    CHECK(a2 == (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY), "A43: 4:3 for DOS gameplay on (0x1120): both bits");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1120u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(a2 == PRESENT_ASPECT_4_3, "A43: and off again");
#else
    CHECK(a2 == PRESENT_ASPECT_4_3,
          "A43: without the observer the DOS gameplay command changes nothing (the Options dialog's check box "
          "disabled)");
#endif
    (void)hw_window_message(WM_SYSCOMMAND, 0x1040u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x1010u, 0);
    present_get_options(&p2, &f2, &a2);
    CHECK(f2 == PRESENT_NEAREST && p2 == PRESENT_INTEGER && !filters_apply(),
          "HM: Nearest-pixel filter (0x1040), Integer scaling (0x1010) again, the filters do not apply");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1070u, 0);
    CHECK(hw_fullscreen() && hm_mark(m, 0x1070u) == 2, "HM: Full screen checked");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1070u, 0);
    CHECK(!hw_fullscreen() && hm_mark(m, 0x1070u) == 0, "HM: and unchecked");
    /* the map zoom: the items, the chords, the wheel, the start's level (--zoom, civ64.cfg) */
#if CIV_OBSERVER
    /* the user's request of 2026-10-24: Zoom out and Zoom in are one step each, repeatable, never marked; grayed at
     * the last level; Normal zoom checked at 0 */
    (void)hw_window_message(WM_SYSCOMMAND, 0x10C0u, 0);
    CHECK(pmap_level() == -1 && hm_mark(m, 0x10C0u) == 0 && hm_mark(m, 0x10D0u) == 0 && !hm_grayed(m, 0x10C0u),
          "HM: Zoom out: one step, level -1, unmarked");
    zf_steps(0x10C0u, 6);
    CHECK(pmap_level() == PMAP_ZOOM_OUT && hm_mark(m, 0x10C0u) == 0 && hm_grayed(m, 0x10C0u) && !hm_grayed(m, 0x10E0u),
          "HM: Zoom out six times more: level -7 (half), Zoom out grayed");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10E0u, 0);
    CHECK(pmap_level() == PMAP_ZOOM_OUT + 1 && !hm_grayed(m, 0x10C0u), "HM: Zoom in: one step, level -6");
    zf_steps(0x10E0u, 7);
    CHECK(pmap_level() == 1 && hm_mark(m, 0x10E0u) == 0 && hm_mark(m, 0x10D0u) == 0 && !hm_grayed(m, 0x10E0u),
          "HM: Zoom in seven times more: level +1, unmarked");
    zf_steps(0x10E0u, 6);
    CHECK(pmap_level() == PMAP_ZOOM_IN && hm_grayed(m, 0x10E0u), "HM: Zoom in six times more: level +7 (double), Zoom in grayed");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
    CHECK(pmap_level() == 0 && hm_mark(m, 0x10D0u) == 2 && !hm_grayed(m, 0x10C0u) && !hm_grayed(m, 0x10E0u),
          "HM: Normal zoom: level 0, checked");
    drain();
    hm_chord(0xBDu, 0x0Cu, 0);                 /* VK_OEM_MINUS */
    CHECK(pmap_level() == -1 && hm_mark(m, 0x10D0u) == 0 && !next_event(&e), "HM: Ctrl+Shift+Minus: one step out");
    for (int zk = 0; zk < 6; zk++) {
        hm_chord(0xBDu, 0x0Cu, 0);
    }
    CHECK(pmap_level() == PMAP_ZOOM_OUT && hm_grayed(m, 0x10C0u) && !next_event(&e),
          "HM: Ctrl+Shift+Minus six times more: level -7, Zoom out grayed");
    hm_chord('0', 0x0Bu, 0);
    CHECK(pmap_level() == 0 && hm_mark(m, 0x10D0u) == 2, "HM: Ctrl+Shift+0: Normal zoom checked");
    hm_chord(0xBBu, 0x0Du, 0);                 /* VK_OEM_PLUS */
    CHECK(pmap_level() == 1 && hm_mark(m, 0x10D0u) == 0, "HM: Ctrl+Shift+Plus: one step in");
    for (int zk = 0; zk < 6; zk++) {
        hm_chord(0xBBu, 0x0Du, 0);
    }
    CHECK(pmap_level() == PMAP_ZOOM_IN && hm_grayed(m, 0x10E0u), "HM: Ctrl+Shift+Plus six times more: level +7, Zoom in grayed");
    hm_chord(VK_HOME, 0x47u, 1);
    CHECK(pmap_level() == 0 && hm_mark(m, 0x10D0u) == 2 && !next_event(&e),
          "HM: Ctrl+Shift+Home: Normal zoom checked");
    {
        /* the wheel over a map window of the test seam (as test_window_d3b2's) */
        PmapMap pm;
        PmapView pv;
        PresentRect hr;
        const PresentLayout *L;
        memset(&pm, 0, sizeof pm);
        memset(&pv, 0, sizeof pv);
        set_client(1280, 960);
        pm.hwnd = 0x1234u;
        pm.shown = 1u;
        pm.cx = 100;
        pm.cy = 40;
        pm.cw = 320;
        pm.ch = 240;
        pm.nvis = 1;
        pm.vis[0].l = 100;
        pm.vis[0].t = 40;
        pm.vis[0].r = 420;
        pm.vis[0].b = 280;
        pv.cw = 320;
        pv.ch = 240;
        pv.cols = 10;
        pv.rows = 7;
        pv.hwnd = 0x1234u;
        pv.gen = 1u;
        pmap_test_map(&pm, &pv, 0);
        L = present_view_layout();
        memset(&hr, 0, sizeof hr);
        if (L != NULL) {
            present_host_rect_inner(L, &pm.vis[0], &hr);
        }
        (void)hw_window_message(WM_MOUSEWHEEL, MAKEWPARAM(0, 120), wheel_lp(h, (hr.l + hr.r) / 2, (hr.t + hr.b) / 2));
        CHECK(L != NULL && pmap_level() == 1 && hm_mark(m, 0x10D0u) == 0,
              "HM: the wheel over the map: one step in, Normal zoom unchecked (level %d)", pmap_level());
        memset(&pm, 0, sizeof pm);
        pmap_test_map(&pm, NULL, 0);
    }
    (void)pmap_request_zoom(PMAP_ZOOM_OUT, 0, 0, 0, NULL);  /* civ64_main.c's start: --zoom or the key map_zoom_step */
    hw_update_menu();
    CHECK(pmap_level() == PMAP_ZOOM_OUT && hm_mark(m, 0x10D0u) == 0 && hm_grayed(m, 0x10C0u),
          "HM: the start's level (--zoom, civ64.cfg) shown at once (Zoom out grayed at -7)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10D0u, 0);
    /* "Mouse wheel zooms map" (the command 0x10F0; since the Options dialog its Display page's check box) */
    (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
    CHECK(hw_wheel_zoom() == 0, "HM: Mouse wheel zooms map off (0x10F0)");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
    CHECK(hw_wheel_zoom() == 1, "HM: and on again");
    hw_set_wheel_zoom(0);                      /* civ64.cfg's remembered wheel_zoom=0 */
    CHECK(hw_wheel_zoom() == 0, "HM: the remembered wheel off: off at once");
    hw_set_wheel_zoom(1);
#else
    (void)hw_window_message(WM_SYSCOMMAND, 0x10C0u, 0);
    (void)hw_window_message(WM_SYSCOMMAND, 0x10F0u, 0);
    CHECK(hm_grayed(m, 0x10C0u) && hm_grayed(m, 0x10D0u) && hm_grayed(m, 0x10E0u) && pmap_level() == 0 &&
              hm_mark(m, 0x10D0u) == 2 && hw_wheel_zoom() == 1,
          "HM: without the observer the zoom items are grayed and the zoom and wheel commands change nothing (as "
          "before HM)");
#endif
    CHECK(hm_mark(m, 0x10D0u) == 2 && pmap_level() == 0, "HM: Normal zoom checked at the end");
    /* Graphics (the Options dialog's page; HM's submenu): the start profile (K7), the commands, Switch graphics,
     * the chord; the profile to come as the page selects it */
    present_frame_init(&g_w32_tf, 320, 200);
    present_profile_register(PRESENT_PROFILE_DOS, &g_w32_tp);
    hw_set_profile_hook(profile_hook);
    g_prof_calls = 0;
    CHECK(hw_start_profile(PRESENT_PROFILE_DOS) == PRESENT_PROFILE_DOS && profile_to_come() == PRESENT_PROFILE_DOS &&
              g_prof_calls == 0,
          "HM: a DOS start (the key graphics, K7): DOS to come, nothing recorded");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1100u, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_WINDOWS && g_prof_calls == 1 &&
              g_prof_last == PRESENT_PROFILE_WINDOWS && profile_to_come() == PRESENT_PROFILE_WINDOWS &&
              !next_event(&e),
          "HM: Switch graphics (0x1100): Windows requested, recorded (the profile hook), to come, nothing to the game");
    present_tick_at(host_now_us());
    (void)hw_window_message(WM_SYSCOMMAND, 0x1100u, 0);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS &&
              present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 2 &&
              g_prof_last == PRESENT_PROFILE_DOS && profile_to_come() == PRESENT_PROFILE_DOS,
          "HM: switched at the tick; Switch graphics again: DOS requested and to come");
    profile_chord();
    CHECK(present_profile_pending() == -1 && g_prof_calls == 3 && g_prof_last == PRESENT_PROFILE_WINDOWS &&
              profile_to_come() == PRESENT_PROFILE_WINDOWS && !next_event(&e),
          "HM: Ctrl+Shift+Backspace the same: the request withdrawn, Windows to come");
    (void)hw_window_message(WM_SYSCOMMAND, 0x10A0u, 0);
    CHECK(present_profile_pending() == PRESENT_PROFILE_DOS && g_prof_calls == 4 &&
              profile_to_come() == PRESENT_PROFILE_DOS,
          "HM: DOS graphics (0x10A0): requested, to come");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1090u, 0);
    CHECK(present_profile_pending() == -1 && g_prof_calls == 5 && profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "HM: Windows graphics (0x1090): withdrawn, Windows to come");
    present_profile_register(PRESENT_PROFILE_DOS, NULL);
    present_frame_free(&g_w32_tf);
    {
        uint32_t refusals = present_player_refusals();
        uint32_t said = hw_messages() + hw_sounds();
        (void)hw_window_message(WM_SYSCOMMAND, 0x1100u, 0);
        CHECK(present_player_refusals() == refusals + 1u && hw_messages() + hw_sounds() == said + 1u &&
                  g_prof_calls == 5 && present_profile_pending() == -1 && profile_to_come() == PRESENT_PROFILE_WINDOWS,
              "HM: Switch graphics without the DOS profile: the chord's refusal (a message or a beep), nothing "
              "recorded, Windows stays to come");
    }
    hw_set_profile_hook(NULL);
    /* "Locate DOS files...": the command 0x10B0 (no window menu item since the Options dialog; its Graphics page
     * locates the files through hw_set_options_sources' browse) still calls the locate hook in both builds, and the
     * window menu stays as it is ("DOS files present" left with HM's Graphics submenu) */
    hw_set_locate_hook(hm_locate);
    g_hm_locates = 0;
    (void)hw_window_message(WM_SYSCOMMAND, 0x10B0u, 0);
    CHECK(g_hm_locates == 1 && GetMenuItemCount(m) == n && GetMenuState(m, 0x10B0u, MF_BYCOMMAND) == (UINT)-1 &&
              !next_event(&e),
          "HM: Locate DOS files... (0x10B0): the locate hook; the window menu unchanged, nothing to the game");
    hw_set_locate_hook(NULL);
    (void)hw_window_message(WM_SYSCOMMAND, 0x10B0u, 0);
    CHECK(g_hm_locates == 1, "HM: without a locate hook the command does nothing");
    hw_set_presentation(policy, filter, aspect);
    drain();
    /* the real menu loop: an item reaches the window procedure; Close ends the run.  A first run that does not
     * complete (a hang ended by the child's watchdog, code 6; a menu its step's timer closed; any other code) is
     * run once more, with a NOTE line and its output kept: under heavy load the child hung once (the record,
     * "Tests").  The check fails only when the second run does not complete either. */
    snprintf(path, sizeof path, "%s\\w32-hm-loop.txt", outdir);
    n = child("--hm-loop", path);
    if (!hm_loop_ok(path, n)) {
        char kept[1100];
        const char *why = "";
        if (n == 6) {
            why = ", ended by its watchdog after 14 s";
        } else if (n == 97) {
            why = ", ended after 30 s";
        } else if (file_has(path, "[menu closed]")) {
            why = ", a step's menu closed by its timer after 3 s";
        }
        snprintf(kept, sizeof kept, "%s\\w32-hm-loop-1.txt", outdir);
        (void)remove(kept);
        (void)rename(path, kept);
        printf("NOTE: test_hm: the menu-loop child's first run did not complete (code %d%s; its output: %s); "
               "running it once more (a failure only if the second run does not complete either)\n",
               n, why, kept);
        first = n;
        n = child("--hm-loop", path);
    }
    CHECK(hm_loop_ok(path, n),
          "HM: the real window menu (a child on a private desktop): Zoom out, Normal zoom and Zoom in (with the "
          "observer), Options..., About... and Full screen chosen by their mnemonics reach the window procedure as "
          "WM_SYSCOMMAND; Close ends the run with code 0 (code %d; first run's code %d, -1: no second run)",
          n, first);
}

/* the child of test_hm: the host window on a private desktop of this window station (never switched to: nothing
 * shows on the screen), the window menu opened as Alt+Space opens it (DefWindowProcW with SC_KEYMENU ' ': civ64's
 * window procedure keeps SC_KEYMENU, Alt and F10 for the game) and an item chosen by its mnemonics posted as
 * WM_CHAR, which the menu loop reads; the item's command, posted by the loop, is dispatched to the window procedure.
 * Each step writes its marker when its effect is there; Close ends the run (host_exit(0)), else "[went on]". */
static void CALLBACK hm_menu_timer(HWND w, UINT msg, UINT_PTR id, DWORD t)
{
    (void)w;
    (void)msg;
    (void)id;
    (void)t;
    fprintf(stderr, "[menu closed]\n");        /* the step's keys did not end its menu: a failed run */
    (void)fflush(stderr);
    (void)EndMenu();
}

static void hm_loop_step(HWND h, const wchar_t *keys)
{
    MSG msg;
    DWORD end;
    size_t i;
    UINT_PTR timer;
    fprintf(stderr, "[step %ls]\n", keys);
    (void)fflush(stderr);
    for (i = 0u; keys[i] != L'\0'; i++) {
        (void)PostMessageW(h, WM_CHAR, keys[i], 1);
    }
    timer = SetTimer(NULL, 0u, 3000u, hm_menu_timer);   /* the menu loop dispatches the thread's timers */
    (void)DefWindowProcW(h, WM_SYSCOMMAND, SC_KEYMENU, L' ');
    if (timer != 0u) {
        (void)KillTimer(NULL, timer);
    }
    end = GetTickCount() + 100u;
    do {
        while (PeekMessageW(&msg, NULL, 0u, 0u, PM_REMOVE)) {
            (void)DispatchMessageW(&msg);
        }
        Sleep(5u);
    } while ((int)(end - GetTickCount()) > 0);
    drain();
}

static void hm_mark_out(const char *marker)
{
    fprintf(stderr, "%s\n", marker);
    (void)fflush(stderr);
}

static DWORD WINAPI hm_watchdog(LPVOID p)
{
    (void)p;
    Sleep(14000u);                             /* a hang outside a menu; well within child()'s 30 s wait */
    hm_mark_out("[watchdog]");
    ExitProcess(6u);
}

static DWORD WINAPI hm_loop(LPVOID p)
{
    HWND h;
    if (!SetThreadDesktop((HDESK)p)) {
        hm_mark_out("[no desktop]");
        return 92u;
    }
    hm_mark_out("[desktop]");
    if (hw_create_window(1, 1) != 0 || (h = (HWND)hw_window()) == NULL) {
        return 90u;
    }
    (void)ShowWindow(h, SW_SHOWNORMAL);        /* shown whatever the start-up information says */
    hm_mark_out(IsWindowVisible(h) ? "[shown]" : "[hidden]");
    {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0u, 0u, PM_REMOVE)) {   /* the showing's own messages first */
            (void)DispatchMessageW(&msg);
        }
        drain();
    }
    hw_set_settings_hook(NULL);
    /* since the Options dialog (2026-10-28) every civ64 item is at the top level: HM's steps through Display,
     * Map zoom and Graphics (Fit, Integer, WL's Windowless play, Switch graphics, Windows graphics, Locate DOS
     * files...) have no menu path any more; the commands themselves are test_hm's */
#if CIV_OBSERVER
    hm_loop_step(h, L"u");                     /* Zoom out */
    if (pmap_level() == -1) {
        hm_mark_out("[zoom out]");
    }
    hm_loop_step(h, L"z");                     /* Normal zoom */
    if (pmap_level() == 0) {
        hm_mark_out("[zoom normal]");
    }
    hm_loop_step(h, L"i");                     /* Zoom in (no map window: not refused) */
    if (pmap_level() == 1) {
        hm_mark_out("[zoom in]");
    }
#endif
    /* Options... and About...: quiet mode opens neither box, so the step's evidence is the menu ended by the item
     * (no "[menu closed]") and the run going on */
    hm_loop_step(h, L"o");
    hm_mark_out("[options]");
    hm_loop_step(h, L"a");
    hm_mark_out("[about]");
    hm_loop_step(h, L"f");                     /* Full screen */
    if (hw_fullscreen()) {
        hm_mark_out("[full]");
    }
    hw_set_fullscreen(0);                      /* the full-screen popup has no window menu (no WS_SYSMENU) */
    hm_mark_out("[close]");
    hm_loop_step(h, L"c");                     /* host_exit(0): never returns */
    hm_mark_out("[went on]");
    host_exit(5);
    return 91u;
}

static int child_hm_loop(void)
{
    wchar_t name[64];
    HDESK desk;
    HANDLE t;
    DWORD code = 93u;
    hw_set_quiet(1);
    (void)swprintf(name, sizeof name / sizeof name[0], L"civ64-hm-test-%lu", (unsigned long)GetCurrentProcessId());
    desk = CreateDesktopW(name, NULL, NULL, 0u,
                          DESKTOP_CREATEWINDOW | DESKTOP_CREATEMENU | DESKTOP_READOBJECTS | DESKTOP_WRITEOBJECTS |
                              DESKTOP_ENUMERATE | DESKTOP_HOOKCONTROL,
                          NULL);
    if (desk == NULL) {
        hm_mark_out("[no desktop]");
        return 92;
    }
    (void)CreateThread(NULL, 0u, hm_watchdog, NULL, 0u, NULL);
    t = CreateThread(NULL, 0u, hm_loop, desk, 0u, NULL);
    if (t != NULL) {
        (void)WaitForSingleObject(t, INFINITE);
        (void)GetExitCodeThread(t, &code);
        CloseHandle(t);
    }
    (void)CloseDesktop(desk);
    return (int)code;
}
/* ---- extension HM (end) ---- */

/* extension D4b4: civ64 starts with the Birth auto-continue on (civ64_present_defaults, called by
 * civ64_main.c after obs_init); the presentation's own default, which the harness and the unit tests
 * keep, is off */
/* MODERN-03c: the Options dialog's Modern card (SC_CIV_MODERN 0x11D0) and the chord's cycle.  Without a pack the card
 * cannot be chosen and says where the pack goes, its command refused (a message or a beep) with Windows to come; with
 * a synthetic pack loaded and the provenance on, the card is available and switches at once from the visible Windows
 * profile (Modern active, to come), the Windows card switches back, and Ctrl+Shift+Backspace with only Windows and
 * Modern available alternates between the two. */
/* MODERN-48: the Custom card with the built-in Modern entry in use (fake civ64 hooks: the built-in entry alone, or
 * before a user's entry; no modern_state, so the Modern style's own state): the old Modern card's readiness and
 * status, "Modern" for "Available", marked while Modern is to come and Custom's own bit is off */
static int g_bi_count = 1, g_bi_selected, g_bi_state;
static int bi_count(void) { return g_bi_count; }
static const wchar_t *bi_name(int i) { return i == 0 ? L"Modern" : i == 1 ? L"Tiles A" : L""; }
static int bi_kind(int i) { return i == 0 ? HW_MOD_MODERN | HW_MOD_BUILTIN | HW_MOD_NOW : i == 1 ? HW_MOD_CIVWIN : 0; }
static int bi_selected(void) { return g_bi_selected; }
static int bi_state(void) { return g_bi_state; }
static const wchar_t *bi_card(int *ready, int *chosen)
{
    HwCustomHooks h;
    const wchar_t *st;
    memset(&h, 0, sizeof h);
    h.count = bi_count;
    h.name = bi_name;
    h.kind = bi_kind;
    h.selected = bi_selected;
    h.state = bi_state;
    hw_set_custom_hooks(&h);
    *ready = -1;
    *chosen = -1;
    st = hw_options_custom_card(ready, chosen);
    hw_set_custom_hooks(NULL);
    return st;
}

static void test_modern_card(const char *outdir)
{
#if CIV_OBSERVER
    char dir[1024];
    char path[1100];
    FILE *f;
    int ready = -1, chosen = -1;
    uint32_t said;
    const wchar_t *st;
    (void)present_player_profile(PRESENT_PROFILE_WINDOWS);
    present_modern_enable(0);
    (void)present_modern_set_pack(NULL);
    st = hw_options_modern_card(&ready);
    CHECK(ready == 0 && wcscmp(st, L"Put pack in GameData\\Civ-Modern") == 0,
          "no pack: the Modern card disabled, its status says where the pack goes");
    st = bi_card(&ready, &chosen);
    CHECK(ready == 0 && chosen == 0 && wcscmp(st, L"Put pack in GameData\\Civ-Modern") == 0,
          "MODERN-48: no pack: the Custom card with the built-in Modern entry disabled, where the pack goes (%ls)", st);
    said = hw_messages() + hw_sounds();
    (void)hw_window_message(WM_SYSCOMMAND, 0x11D0u, 0);
    CHECK(hw_messages() + hw_sounds() == said + 1u && present_profile_to_come() == PRESENT_PROFILE_WINDOWS &&
              !present_modern_enabled(),
          "no pack: the Modern command refused (a message or a beep), Windows to come");
    snprintf(dir, sizeof dir, "%s\\modern-card", outdir);
    (void)CreateDirectoryA(dir, NULL);
    snprintf(path, sizeof path, "%s\\manifest.json", dir);
    f = fopen(path, "wb");
    if (f != NULL) {                           /* MODERN-14: with the torch's art, 64 x 64 at 4, hot spot (12, 20) */
        fputs("{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Card\",\n"
              " \"cursors\": [{\"cursor\": \"civ.exe/GROUP_CURSOR/129\", \"file\": \"torch.png\", \"scale\": 4,"
              " \"hotspot\": [12, 20]}]}", f);
        fclose(f);
    }
    {
        static uint32_t px[64 * 64];
        size_t n = 0u;
        uint8_t *png;
        int i;
        for (i = 0; i < 64 * 64; i++) {
            px[i] = i % 64 < 32 ? 0xC0204080u : 0u;    /* the left half translucent blue */
        }
        png = png_encode(px, 64, 64, 1, &n);
        snprintf(path, sizeof path, "%s\\torch.png", dir);
        f = png != NULL ? fopen(path, "wb") : NULL;
        if (f != NULL) {
            (void)fwrite(png, 1u, n, f);
            fclose(f);
        }
        host_free(png);
    }
    (void)present_modern_set_pack(dir);
    st = hw_options_modern_card(&ready);
    CHECK(ready == 0 && wcscmp(st, L"Pack refused (see the log)") == 0,
          "a pack without the provenance on since the start: refused, the card says so");
    CHECK(present_modern_prepare() == 0 && present_modern_ready(), "prepared: the pack ready");
    st = hw_options_modern_card(&ready);
    CHECK(ready == 1 && wcscmp(st, L"Available") == 0, "the Modern card available (%ls)", st);
    st = bi_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 0 && wcscmp(st, L"Modern") == 0,
          "MODERN-48: Windows to come: the Custom card with the built-in entry choosable, unmarked, 'Modern' (%ls)", st);
    (void)hw_window_message(WM_SYSCOMMAND, 0x11D0u, 0);
    CHECK(present_modern_active() && present_profile_visible() == PRESENT_PROFILE_WINDOWS &&
              present_profile_pending() == -1 && present_profile_to_come() == PRESENT_PROFILE_MODERN,
          "the Modern card: Modern at once over the visible Windows profile, to come");
    st = bi_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 1 && wcscmp(st, L"Modern") == 0,
          "MODERN-48: Modern to come: the Custom card with the built-in entry marked, 'Modern' (%ls)", st);
    g_bi_count = 2;
    g_bi_selected = 1;
    g_bi_state = HW_CUSTOM_RESTART;
    st = bi_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 0 && wcscmp(st, L"Restart to use") == 0,
          "MODERN-48: a user's CivWin mod selected instead: the Custom card is that entry's (%ls), unmarked", st);
    g_bi_selected = 0;
    g_bi_state = HW_CUSTOM_CHOSEN;
    st = bi_card(&ready, &chosen);
    CHECK(chosen == 0, "MODERN-48: the built-in entry: Custom's own bit does not mark the card");
    g_bi_count = 1;
    g_bi_state = 0;
    {
        /* MODERN-14: over the menu areas (extension CUR1) the pack's torch while Modern shows, an alpha cursor of
         * 16 x 16 logical pixels with its hot spot (3, 5) at the factors; the classic torch (32 x 32, hot spot
         * (5, 7)) when Modern is off */
        static uint8_t torch[4 + 40 + 8 + 256];
        PresentRect area;
        int mx = 0, my = 0, mw = 0, mh = 0, mb = 0;
        int cx = 0, cy = 0, cw = 0, ch = 0, cb = 0;
        int k;
        area.l = 168;
        area.t = 22;
        area.r = 637;
        area.b = 40;
        make_cursor_res(torch);
        present_menu_test(&area, 1, torch, sizeof torch);
        (void)cursor_info((HCURSOR)hw_menu_cursor(), &mx, &my, &mw, &mh, &mb);
        (void)hw_window_message(WM_SYSCOMMAND, 0x1090u, 0);
        CHECK(!present_modern_active() && present_profile_to_come() == PRESENT_PROFILE_WINDOWS,
              "the Windows card: Modern off again");
        (void)cursor_info((HCURSOR)hw_menu_cursor(), &cx, &cy, &cw, &ch, &cb);
        k = cw / 32;
        CHECK(k >= 1 && cw == 32 * k && cx == 5 * k && cy == 7 * k && mw == 16 * k && mh == 16 * k && mx == 3 * k &&
                  my == 5 * k && mb == 32,
              "MODERN-14: the menu areas' torch from the pack under Modern (%d x %d, hot spot %d,%d, %d bits), the "
              "classic one without (%d x %d, hot spot %d,%d)", mw, mh, mx, my, mb, cw, ch, cx, cy);
        present_menu_test(NULL, -1, NULL, 0u);
    }
    profile_chord();
    CHECK(present_modern_active() && present_profile_to_come() == PRESENT_PROFILE_MODERN,
          "Ctrl+Shift+Backspace from Windows (no other profile registered): Modern, after SNES in the cycle");
    profile_chord();
    CHECK(!present_modern_active() && present_profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "Ctrl+Shift+Backspace from Modern: Windows");
    drain();
    present_modern_enable(0);
    (void)present_modern_set_pack(NULL);
#else
    int ready = -1, chosen = -1;
    (void)outdir;
    CHECK(hw_options_modern_card(&ready) != NULL && ready == 0, "no observer: the Modern card not in this build");
    CHECK(wcscmp(bi_card(&ready, &chosen), L"Not in this build") == 0 && ready == 0,
          "MODERN-48 no observer: the Custom card with the built-in entry not in this build");
#endif
}

/* CUSTOM-03: the Custom card through civ64's hooks (fake ones here: civ64_main.c is not linked) */
static int g_fc_count, g_fc_selected, g_fc_state, g_fc_cycles, g_fc_cycle_takes, g_fc_modern;
static const wchar_t *fc_name(int i)
{
    return i == 0 ? L"Tiles A" : i == 1 ? L"Modern pack B" : L"";
}
static int fc_count(void) { return g_fc_count; }
static int fc_selected(void) { return g_fc_selected; }
static int fc_state(void) { return g_fc_state; }
static int fc_modern(void) { return g_fc_modern; }
static int fc_cycle(void)
{
    g_fc_cycles++;
    return g_fc_cycle_takes;
}

/* OPT-DISPLAY-NATIVE-WINDOWS-02/03 (docs/native-windows-record.md, game_windows.inc): the developer switch admits
 * the subtype and makes it the run's; a snapshot's windows get host windows owned by the stage, of their chrome's
 * style, never activated, placed with their client over the body's view pixels, in w16's order; the same snapshot
 * keeps them; a recycled handle (new serial) destroys the old host window and makes a new one; hidden and gone
 * windows; covered parts; the picture's damage reaches them; a failed creation rolls back and falls back to Simulated
 * Windows 3.1 at the next poll with the intent kept; the switch off: not admitted, nothing made */
static PNWinEntry nw_entry(uint16_t h16, uint32_t serial, int chrome, int l, int t, int r, int bb)
{
    PNWinEntry e;
    memset(&e, 0, sizeof e);
    e.kind = PNWIN_KIND_WINDOW;
    e.h16 = h16;
    e.serial = serial;
    e.chrome = (uint8_t)chrome;
    e.style = chrome == PNWIN_CHROME_CAPTION ? 0x02FF0000u : 0x80000000u;
    e.shown = 1;
    e.enabled = 1;
    e.vis_all = 1;
    e.has_menu = chrome == PNWIN_CHROME_CAPTION;
    e.wr.l = l - 4;
    e.wr.t = t - 23;
    e.wr.r = r + 4;
    e.wr.b = bb + 4;
    e.body.l = l;
    e.body.t = t;
    e.body.r = r;
    e.body.b = bb;
    (void)strcpy(e.text, "Civilization");
    return e;
}

static int nw_find(uint16_t h16, HwNativeWindow *out)
{
    HwNativeWindow all[PNWIN_MAX];
    int n = hw_native_windows(all, PNWIN_MAX);
    int i;
    for (i = 0; i < n && i < PNWIN_MAX; i++) {
        if (all[i].h16 == h16) {
            *out = all[i];
            return 1;
        }
    }
    return 0;
}

static int g_nw_subtype = -1;
static void nw_subtype_hook(int subtype)
{
    g_nw_subtype = subtype;
}

/* 1 when host window a's client lies exactly over its view rectangle at the stage's screen place (the body's pixels) */
static int nw_client_over_view(HWND stage, const HwNativeWindow *a)
{
    RECT cr;
    POINT o;
    POINT so;
    o.x = 0;
    o.y = 0;
    so.x = a->view.l;
    so.y = a->view.t;
    if (!GetClientRect((HWND)a->hwnd, &cr) || !ClientToScreen((HWND)a->hwnd, &o) || !ClientToScreen(stage, &so)) {
        return 0;
    }
    return cr.right == a->view.r - a->view.l && cr.bottom == a->view.b - a->view.t && o.x == so.x && o.y == so.y;
}

/* NW-14: the stage and the shown host windows in Windows' order, the topmost first */
static int nw_ours(HWND stage, HWND *out, int max)
{
    HWND w;
    int n = 0;
    for (w = GetTopWindow(NULL); w != NULL && n < max; w = GetWindow(w, GW_HWNDNEXT)) {
        wchar_t c[32];
        if (w == stage || (IsWindowVisible(w) && GetClassNameW(w, c, 32) && wcscmp(c, L"Civ64GameWindow") == 0)) {
            out[n++] = w;
        }
    }
    return n;
}

/* NW-14 (docs/native-windows-record.md 13): with OS native windows shown, the native game menu of Win16 window 0x40 is
 * attached to that window's host window, not to the stage; the host client stays exactly over the body's view pixels
 * below the bar, also when the bar wraps on a narrow window; the bar hits HTMENU; the host window destroyed: the menu
 * kept, waiting unattached, then on the new host window; the native windows off: the stage holds it again, as before
 * (the menu's model, text and commands are w16's: game_menu_sync builds it; here a native menu stands for it) */
static void nw_menu(PNWinSnap *s, HWND stage)
{
    static const wchar_t *const items[] = {L"&File", L"&Edit", L"&Orders", L"&Advisors", L"&World", L"&Civilopedia",
                                           L"&Game"};
    HMENU m = CreateMenu();
    HwNativeWindow a;
    HwNativeWindowsStats st;
    PNWinEntry keep = s->e[0];
    PDisplayAxes in;
    PDisplayAxes want;
    int i;
    for (i = 0; m != NULL && i < (int)(sizeof items / sizeof items[0]); i++) {
        (void)AppendMenuW(m, MF_STRING, (UINT_PTR)(100 + i), items[i]);
    }
    if (m == NULL) {
        CHECK(0, "NW-14: a native menu");
        return;
    }
    s->e[0].vis_all = 1;
    s->e[0].nvis = 0;
    (void)hw_native_windows_apply(s);
    host_show(0, 0, 1, 1, NULL, 0, 0);    /* a show: the admission as gw_sync reads it */
    hw_native_windows_stats(&st);
    CHECK(st.on && st.admission == PNWIN_ADMITTED, "NW-14: the native windows shown (%d)", st.admission);
    hw_native_menu_adopt(m, 0x40);
    drain();
    CHECK(nw_find(0x40, &a) && a.menu && GetMenu((HWND)a.hwnd) == m && GetMenu(stage) == NULL &&
              hw_native_menu_shown() && hw_native_menu_window() == a.hwnd,
          "NW-14: the native menu on the host window of the Win16 window that owns it, not on the stage");
    CHECK(nw_client_over_view(stage, &a), "NW-14: its client still exactly over the body's view pixels, the bar above");
    {
        MENUBARINFO mb;
        RECT wr;
        POINT o;
        memset(&mb, 0, sizeof mb);
        mb.cbSize = sizeof mb;
        o.x = 0;
        o.y = 0;
        (void)ClientToScreen((HWND)a.hwnd, &o);
        (void)GetWindowRect((HWND)a.hwnd, &wr);
        CHECK(GetMenuBarInfo((HWND)a.hwnd, OBJID_MENU, 0, &mb) && mb.rcBar.bottom <= o.y && mb.rcBar.top > wr.top &&
                  SendMessageW((HWND)a.hwnd, WM_NCHITTEST, 0,
                               MAKELPARAM((mb.rcBar.left + mb.rcBar.right) / 2, (mb.rcBar.top + mb.rcBar.bottom) / 2)) ==
                      HTMENU,
              "NW-14: the bar between the native caption and the client, a click on it HTMENU (the game's menu)");
    }
    /* the menu's loop lends the host window the activation (Windows' loop follows the active window; the activation
     * raises it): with another host window above it, the stage active again after it, the windows in w16's order,
     * the menu and the client kept (no game runs here, so w16 starts no loop: the lend and its return only; the loop
     * itself is the user's check NW-14) */
    {
        PNWinEntry own = s->e[0];
        HWND before[PNWIN_MAX + 1];
        HWND after[PNWIN_MAX + 1];
        int nb;
        int na;
        uint16_t r = 1u;
        s->e[0] = nw_entry(0x42, 2, PNWIN_CHROME_NONE, 200, 200, 330, 290);
        s->e[1] = own;
        s->n = 2;
        (void)hw_native_windows_apply(s);
        drain();
        (void)SetActiveWindow(stage);
        nb = nw_ours(stage, before, PNWIN_MAX + 1);
        if (w16_native_menu_track_fn != NULL) {
            r = w16_native_menu_track_fn(0, 'f');
        }
        drain();
        na = nw_ours(stage, after, PNWIN_MAX + 1);
        CHECK(r == 0u && GetActiveWindow() == stage && nb == 3 && na == nb &&
                  memcmp(before, after, (size_t)nb * sizeof before[0]) == 0 && nw_find(0x40, &a) &&
                  before[1] == (HWND)a.hwnd && GetMenu((HWND)a.hwnd) == m && nw_client_over_view(stage, &a),
              "NW-14: the menu's loop on the host window below another: the stage active again after it, the "
              "windows' order as before (%d, %d windows; the menu's second), the menu and the client kept (command %u)",
              nb, na, (unsigned)r);
        s->e[0] = own;
        s->n = 1;
        (void)hw_native_windows_apply(s);
        drain();
        (void)nw_find(0x40, &a);
    }
    /* a narrow window: the bar wraps to more rows; the client still where the body is */
    s->e[0].body.r = s->e[0].body.l + 90;
    s->e[0].wr.r = s->e[0].body.r + 4;
    (void)hw_native_windows_apply(s);
    {
        MENUBARINFO mb;
        memset(&mb, 0, sizeof mb);
        mb.cbSize = sizeof mb;
        CHECK(nw_find(0x40, &a) && a.menu && GetMenuBarInfo((HWND)a.hwnd, OBJID_MENU, 0, &mb) &&
                  mb.rcBar.bottom - mb.rcBar.top > GetSystemMetrics(SM_CYMENU) + 2 && nw_client_over_view(stage, &a),
              "NW-14: a narrow window's bar of %ld rows: the frame corrected, the client still over the body",
              (long)(mb.rcBar.bottom - mb.rcBar.top));
    }
    s->e[0] = keep;
    s->e[0].vis_all = 1;
    s->e[0].nvis = 0;
    (void)hw_native_windows_apply(s);
    CHECK(nw_find(0x40, &a) && a.menu && nw_client_over_view(stage, &a), "NW-14: wide again: one row, placed again");
    /* the host window goes: the menu is kept, waits, and comes back on the new one */
    s->n = 0;
    (void)hw_native_windows_apply(s);
    drain();
    CHECK(IsMenu(m) && hw_native_menu_window() == NULL && GetMenu(stage) == NULL,
          "NW-14: the owner's host window destroyed: the menu kept (not destroyed with it), waiting for the next one");
    s->n = 1;
    (void)hw_native_windows_apply(s);
    drain();
    CHECK(nw_find(0x40, &a) && a.menu && GetMenu((HWND)a.hwnd) == m && nw_client_over_view(stage, &a),
          "NW-14: the new host window holds it");
    /* the native windows off: the stage holds the menu again (the native menu's own behaviour) */
    (void)hw_display(&in, NULL);
    want = in;
    want.subtype = PDISPLAY_WIN31;
    hw_set_display(&want, 0);
    drain();
    CHECK(hw_native_windows(NULL, 0) == 0 && GetMenu(stage) == m && hw_native_menu_window() == stage,
          "NW-14: Simulated Windows 3.1: the menu on the civ64 window, as before");
    want.subtype = PDISPLAY_NATIVE;
    hw_set_display(&want, 0);
    (void)hw_native_windows_apply(s);
    host_show(0, 0, 1, 1, NULL, 0, 0);
    drain();
    CHECK(nw_find(0x40, &a) && a.menu && GetMenu((HWND)a.hwnd) == m && GetMenu(stage) == NULL,
          "NW-14: OS native windows again: back on the host window");
    hw_native_menu_adopt(NULL, 0u);
    CHECK(nw_find(0x40, &a) && !a.menu && GetMenu((HWND)a.hwnd) == NULL && !IsMenu(m) && nw_client_over_view(stage, &a),
          "NW-14: the menu dropped: the host window without a bar, its client in place");
    s->e[0] = keep;
    (void)hw_native_windows_apply(s);
}

/* OPT-DISPLAY-NATIVE-WINDOWS-04/05: a host window's mouse into the stage's path at the view pixel its client point
 * shows (the frame point pnwin_point gives), the capture its own; a press on a native frame part delivered at the Win16
 * part's visible point and the drag moved by the real pointer; a part with no visible point refused; another window's
 * close a double click on its system-menu box */
static void nw_input(const PresentLayout *L, PNWinSnap *s, HWND stage, HWND ha, HWND hb)
{
    HostEvent e;
    HwNativeWindowsStats st;
    HwNativeWindow a;
    PresentRect av;
    int32_t lx;
    int32_t ly;
    (void)stage;
    (void)hb;
    if (!nw_find(0x40, &a)) {
        CHECK(0, "NW 04: the map window");
        return;
    }
    av.l = a.view.l;
    av.t = a.view.t;
    av.r = a.view.r;
    av.b = a.view.b;
    drain();
    hw_native_windows_stats(&st);
    {
        uint32_t inputs = st.inputs;
        (void)pnwin_point(L, &av, 31, 17, &lx, &ly);
        (void)SendMessageW(ha, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(31, 17));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == lx && e.y == ly && GetCapture() == ha,
              "NW 04: a press in the client: the frame point pnwin_point gives (%d %d, want %d %d), the capture its own",
              e.x, e.y, (int)lx, (int)ly);
        (void)pnwin_point(L, &av, -40, 9, &lx, &ly);
        (void)SendMessageW(ha, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)(short)-40, 9));
        CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == lx && e.y == ly,
              "NW 04: captured, a move outside the client: the stage's point beside it (%d %d)", e.x, e.y);
        (void)SendMessageW(ha, WM_LBUTTONUP, 0, MAKELPARAM(31, 17));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONUP && GetCapture() != ha,
              "NW 04: the release: delivered, the capture released");
        (void)SendMessageW(ha, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(2, 3));
        (void)SendMessageW(ha, WM_RBUTTONUP, 0, MAKELPARAM(2, 3));
        CHECK(next_event(&e) && e.type == HOST_EV_RBUTTONDOWN && next_event(&e) && e.type == HOST_EV_RBUTTONUP,
              "NW 04: the right button");
        hw_native_windows_stats(&st);
        CHECK(st.inputs == inputs + 5u, "NW 04: five messages delivered (%u)", (unsigned)(st.inputs - inputs));
        {
            POINT cp;
            if (GetCursorPos(&cp)) {           /* (none on a desktop without input: the tests' hidden desktop) */
                CHECK(SendMessageW(ha, WM_SETCURSOR, (WPARAM)ha, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE)) == TRUE,
                      "NW 04: the cursor over a client: the stage's (the game's cursor)");
            }
        }
    }
    drain();
    /* 05: the caption: a press at the Win16 caption's visible point, the drag moved by the pointer */
    s->e[0].parts = (uint16_t)((1u << PNWIN_PART_CAPTION) | (1u << PNWIN_PART_MINIMIZE));
    s->e[0].ax[PNWIN_PART_CAPTION] = 250;
    s->e[0].ay[PNWIN_PART_CAPTION] = 47;
    s->e[0].ax[PNWIN_PART_MINIMIZE] = 380;
    s->e[0].ay[PNWIN_PART_MINIMIZE] = 47;
    s->e[1].style = 0x80080000u;          /* WS_POPUP | WS_SYSMENU (no caption: the close needs the part) */
    s->e[1].parts = (uint16_t)(1u << PNWIN_PART_SYSMENU);
    s->e[1].ax[PNWIN_PART_SYSMENU] = 205;
    s->e[1].ay[PNWIN_PART_SYSMENU] = 195;
    (void)hw_native_windows_apply(s);
    {
        RECT wr;
        POINT down;
        int32_t vx = 0;
        int32_t vy = 0;
        int32_t fx;
        int32_t fy;
        (void)GetWindowRect(ha, &wr);
        down.x = (wr.left + wr.right) / 2;
        down.y = wr.top + 6;
        CHECK(SendMessageW(ha, WM_NCHITTEST, 0, MAKELPARAM(down.x, down.y)) == HTCAPTION,
              "NW 05: the native caption is a part (HTCAPTION)");
        CHECK(pnwin_view_point(L, 250, 47, &vx, &vy) == 1, "NW 05: the Win16 point's view pixel");
        (void)SendMessageW(ha, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(down.x, down.y));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 250 && e.y == 47 && GetCapture() == ha,
              "NW 05: a press on the native caption: the Win16 caption's press at (250, 47) (%d %d)", e.x, e.y);
        {
            POINT c;
            c.x = down.x + 24;
            c.y = down.y + 12;
            (void)ScreenToClient(ha, &c);
            (void)present_map_point(L, vx + 24, vy + 12, &fx, &fy);
            (void)SendMessageW(ha, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)(short)c.x, (WORD)(short)c.y));
            CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == fx && e.y == fy,
                  "NW 05: the drag: the Win16 point moved by the pointer's 24, 12 screen pixels (%d %d, want %d %d)",
                  e.x, e.y, (int)fx, (int)fy);
            (void)SendMessageW(ha, WM_LBUTTONUP, 0, MAKELPARAM((WORD)(short)c.x, (WORD)(short)c.y));
            CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONUP && e.x == fx && e.y == fy && GetCapture() != ha,
                  "NW 05: the release ends the drag where the pointer is");
        }
        /* the minimize button: the Win16 box's press */
        (void)SendMessageW(ha, WM_NCLBUTTONDOWN, HTMINBUTTON, MAKELPARAM(down.x, down.y));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 380 && e.y == 47,
              "NW 05: the minimize button: the Win16 minimize box's press (%d %d)", e.x, e.y);
        (void)SendMessageW(ha, WM_LBUTTONUP, 0, 0);
        drain();
        /* a part without a visible point: refused, nothing delivered */
        hw_native_windows_stats(&st);
        {
            uint32_t refused = st.refused;
            (void)SendMessageW(ha, WM_NCLBUTTONDOWN, HTMAXBUTTON, MAKELPARAM(down.x, down.y));
            hw_native_windows_stats(&st);
            CHECK(!next_event(&e) && st.refused == refused + 1u && GetCapture() != ha,
                  "NW 05: the maximize box covered (no visible point): refused, nothing delivered");
            (void)SendMessageW(ha, WM_NCLBUTTONDOWN, HTBORDER, MAKELPARAM(down.x, down.y));
            hw_native_windows_stats(&st);
            CHECK(!next_event(&e) && st.refused == refused + 1u, "NW 05: a plain border: nothing, no beep");
        }
        /* the close button of another window: a double click on its system-menu box */
        {
            HwNativeWindow b;
            int n = 0;
            int ok = 1;
            if (nw_find(0x42, &b)) {
                (void)SendMessageW((HWND)b.hwnd, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(down.x, down.y));
                while (next_event(&e)) {
                    ok &= e.x == 205 && e.y == 195 &&
                          e.type == ((n & 1) ? HOST_EV_LBUTTONUP : HOST_EV_LBUTTONDOWN);
                    n++;
                }
            }
            CHECK(n == 4 && ok, "NW 05: another window's close: a double click on its Win16 system-menu box (%d)", n);
        }
        CHECK(SendMessageW(ha, WM_NCRBUTTONUP, HTCAPTION, MAKELPARAM(down.x, down.y)) == 0 && !next_event(&e),
              "NW 05: no native window menu");
    }
    s->e[0].parts = 0u;
    s->e[1].style = 0x80000000u;
    s->e[1].parts = 0u;
    (void)hw_native_windows_apply(s);
    drain();
}

/* NW-09 (docs/native-windows-record.md 15): a captioned host window's frame and the visible frame of window h */
static RECT nw9_ext(HWND h)
{
    RECT r;
    if (DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r) != S_OK || r.right <= r.left) {
        (void)GetWindowRect(h, &r);
    }
    return r;
}

/* NW-09b (docs/native-windows-record.md 15): the World Map's compact strip: no Windows caption (the sizing frame
 * only), the frame's top 19 pixels at 96 DPI drawn by the bridge: the title centred on the visible frame left of the
 * close button, the background and text of the mode, the hit test's parts */
static void nw9b_strip(const HwNativeWindow *a, const HwNativeTitle *t)
{
    HWND h = (HWND)a->hwnd;
    RECT ext = nw9_ext(h);
    RECT wr;
    POINT c;
    UINT dpi = GetDpiForWindow(h);
    LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
    int32_t cap;
    int32_t bw;
    int32_t avail = 0;
    int32_t x;
    HIGHCONTRASTW hc;
    dpi = dpi != 0u ? dpi : 96u;
    cap = MulDiv(19, (int)dpi, 96);
    bw = MulDiv(24, (int)dpi, 96);
    c.x = 0;
    c.y = 0;
    (void)ClientToScreen(h, &c);
    (void)GetWindowRect(h, &wr);
    CHECK(t->title == a->hwnd && (style & WS_CAPTION) == 0 && (style & WS_THICKFRAME) != 0 &&
              (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) == 0,
          "NW-09b: the World Map: no Windows caption, the sizing frame (style %08lX)", (unsigned long)style);
    CHECK(t->cap == cap && c.y - ext.top == cap && wr.top + cap == c.y,
          "NW-09b: the strip %ld pixels high (want %ld; the client's top %ld below the visible frame's, %ld below the "
          "window's)", (long)t->cap, (long)cap, (long)(c.y - ext.top), (long)(c.y - wr.top));
    x = pnwin_title_x(ext.left, ext.right, ext.right - bw, t->text_w, MulDiv(10, (int)dpi, 96), &avail);
    CHECK(t->text_w > 0 && t->l == x && t->r == x + avail && avail > 0 && t->t == ext.top && t->b == c.y,
          "NW-09b: the title in the strip (%ld..%ld x %ld..%ld), placed as pnwin_title_x gives (%ld, %ld wide)",
          (long)t->l, (long)t->r, (long)t->t, (long)t->b, (long)x, (long)avail);
    CHECK(avail < t->text_w || x + avail >= ext.right - bw - MulDiv(10, (int)dpi, 96) ||
              ((2 * x + t->text_w) / 2 - (ext.left + ext.right) / 2 <= 1 &&
               (2 * x + t->text_w) / 2 - (ext.left + ext.right) / 2 >= -1),
          "NW-09b: the title centred on the frame (%ld, the frame's middle %ld)", (long)((2 * x + t->text_w) / 2),
          (long)((ext.left + ext.right) / 2));
    CHECK(SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM((ext.left + ext.right) / 2, (ext.top + c.y) / 2)) == HTCAPTION &&
              SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.right - bw / 2, (ext.top + c.y) / 2)) == HTCLOSE &&
              SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM((ext.left + ext.right) / 2, ext.top + 1)) == HTTOP &&
              SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.left + 1, ext.top + 1)) == HTTOPLEFT &&
              SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM((ext.left + ext.right) / 2, c.y + 4)) == HTCLIENT,
          "NW-09b: the strip's parts: the caption, the close button, the top sizing edge and corner; the client");
    {
        /* NW-09d: the sizing edges inside the visible frame; Windows' invisible border (when there is one) passes the
         * mouse to the stage */
        int32_t mid_y = (c.y + ext.bottom) / 2;
        int32_t mid_x = (ext.left + ext.right) / 2;
        LRESULT hl = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.left, mid_y));
        LRESULT hr = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.right - 1, mid_y));
        LRESULT hb = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(mid_x, ext.bottom - 1));
        LRESULT hbr = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.right - 1, ext.bottom - 1));
        LRESULT hm = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(mid_x, mid_y));
        CHECK(hl == HTLEFT && hr == HTRIGHT && hb == HTBOTTOM && hbr == HTBOTTOMRIGHT && hm == HTCLIENT,
              "NW-09d: the sizing edges inside the visible frame (%ld %ld %ld %ld), the client's middle (%ld)",
              (long)hl, (long)hr, (long)hb, (long)hbr, (long)hm);
        CHECK((wr.left == ext.left ||
               SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.left - 1, mid_y)) == HTTRANSPARENT) &&
                  (wr.bottom == ext.bottom ||
                   SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(mid_x, ext.bottom)) == HTTRANSPARENT) &&
                  (wr.right == ext.right ||
                   SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(ext.right, mid_y)) == HTTRANSPARENT),
              "NW-09d: outside the visible frame: the stage's (window %ld %ld %ld %ld, visible %ld %ld %ld %ld)",
              (long)wr.left, (long)wr.top, (long)wr.right, (long)wr.bottom, (long)ext.left, (long)ext.top,
              (long)ext.right, (long)ext.bottom);
    }
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    if (!(SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0u) && (hc.dwFlags & HCF_HIGHCONTRASTON)) &&
        !t->active) {
        CHECK(t->opacity == 102 && t->color == (hw_dark() ? 0xFFFFFFu : 0u) &&
                  (hw_dark() ? t->bg == 0x202020u : (t->bg == 0xF3F3F3u || t->bg == 0xFFFFFFu)),
              "NW-09b: the inactive strip: background %06lX, text %06lX at %d", (unsigned long)t->bg,
              (unsigned long)t->color, t->opacity);
    }
    {
        /* its pixels: the background at the strip's left, the text's colour somewhere in its middle */
        HDC dc = GetWindowDC(h);
        if (dc != NULL) {
            COLORREF px = GetPixel(dc, ext.left - wr.left + 3, (ext.top - wr.top + c.y - wr.top) / 2);
            CHECK(px == (COLORREF)t->bg, "NW-09b: the strip drawn (%06lX, want %06lX)", (unsigned long)px,
                  (unsigned long)t->bg);
            ReleaseDC(h, dc);
        }
    }
}

/* NW-09b: the strip's close button: under the pointer, pressed, released elsewhere (nothing), released over it (the
 * Win16 system-menu box double-clicked: Windows 3.1's close); a right click on the strip: one click on that box */
static void nw9b_close(PNWinSnap *s)
{
    const PresentLayout *L = present_view_layout();
    HwNativeWindow a;
    HwNativeTitle t;
    HostEvent e;
    PNWinEntry keep = s->e[0];
    RECT ext;
    POINT c;
    int32_t vx = 0;
    int32_t vy = 0;
    int32_t bw;
    int n;
    s->e[0].parts = (uint16_t)(1u << PNWIN_PART_SYSMENU);
    s->e[0].ax[PNWIN_PART_SYSMENU] = 12;
    s->e[0].ay[PNWIN_PART_SYSMENU] = 14;
    (void)hw_native_windows_apply(s);
    drain();
    if (L == NULL || !nw_find(0x50, &a) || pnwin_view_point(L, 12, 14, &vx, &vy) != 1 ||
        hw_native_windows_title(a.hwnd, &t) != 1 || !t.compact) {
        CHECK(0, "NW-09b: the World Map's strip and its system-menu box");
        s->e[0] = keep;
        (void)hw_native_windows_apply(s);
        return;
    }
    ext = nw9_ext((HWND)a.hwnd);
    c.x = 0;
    c.y = 0;
    (void)ClientToScreen((HWND)a.hwnd, &c);
    bw = MulDiv(24, (int)(GetDpiForWindow((HWND)a.hwnd) ? GetDpiForWindow((HWND)a.hwnd) : 96u), 96);
    (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, MAKELPARAM(ext.right - bw / 2, (ext.top + c.y) / 2));
    CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 1, "NW-09b: the close button under the pointer");
    (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSELEAVE, 0, 0);
    CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 0, "NW-09b: and not after the pointer left");
    {
        /* the user's report of 2026-11-03 ("'x' (close) icon stays no red higlighting"): red only while over it */
        LPARAM on = MAKELPARAM(ext.right - bw / 2, (ext.top + c.y) / 2);
        POINT cur;
        int real_on;
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCAPTION, MAKELPARAM((ext.left + ext.right) / 2, (ext.top + c.y) / 2));
        CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 0, "NW-09b: the pointer on to the strip's title: not red");
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(5, 40));
        CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 0, "NW-09b: the pointer into the client: not red");
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_MOUSELEAVE, 0, 0);
        CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 0, "NW-09b: WM_MOUSELEAVE: not red");
        real_on = GetCursorPos(&cur) && WindowFromPoint(cur) == (HWND)a.hwnd && cur.x >= ext.right - bw &&
                  cur.x < ext.right && cur.y >= ext.top && cur.y < c.y;
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_NCACTIVATE, FALSE, 0);
        CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && (t.close_state == 0 || real_on),
              "NW-09b: a lost leave: drawn again (deactivated) with the real pointer elsewhere, not red (%d)", t.close_state);
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_NCLBUTTONDOWN, HTCLOSE, on);
        (void)SendMessageW((HWND)a.hwnd, WM_CAPTURECHANGED, 0, 0);
        (void)ReleaseCapture();
        CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && (t.close_state == 0 || real_on),
              "NW-09b: the press's capture taken: raised and, the real pointer elsewhere, not red (%d)", t.close_state);
        drain();
        (void)SendMessageW((HWND)a.hwnd, WM_NCMOUSEMOVE, HTCLOSE, on);   /* hovered again before the press below */
    }
    (void)SendMessageW((HWND)a.hwnd, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(ext.right - bw / 2, (ext.top + c.y) / 2));
    CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 2 && GetCapture() == (HWND)a.hwnd &&
              !next_event(&e),
          "NW-09b: the close button pressed: the capture held, nothing for the game yet");
    (void)SendMessageW((HWND)a.hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(5, 40));
    CHECK(hw_native_windows_title(a.hwnd, &t) == 1 && t.close_state == 0, "NW-09b: the pointer off it: drawn raised");
    (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(5, 40));
    CHECK(GetCapture() != (HWND)a.hwnd && !next_event(&e) && hw_native_windows_title(a.hwnd, &t) == 1 &&
              t.close_state == 0,
          "NW-09b: released off it: not closed, and not red although it was hovered before the press");
    (void)SendMessageW((HWND)a.hwnd, WM_NCLBUTTONDOWN, HTCLOSE, MAKELPARAM(ext.right - bw / 2, (ext.top + c.y) / 2));
    {
        POINT p;
        p.x = ext.right - bw / 2;
        p.y = (ext.top + c.y) / 2;
        (void)ScreenToClient((HWND)a.hwnd, &p);
        (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    }
    n = 0;
    while (next_event(&e)) {
        n += (e.type == HOST_EV_LBUTTONDOWN || e.type == HOST_EV_LBUTTONUP) && e.x == 12 && e.y == 14;
    }
    CHECK(n == 4 && GetCapture() != (HWND)a.hwnd,
          "NW-09b: released over it: the Win16 system-menu box double-clicked (%d presses and releases)", n);
    (void)SendMessageW((HWND)a.hwnd, WM_NCRBUTTONUP, HTCAPTION, MAKELPARAM((ext.left + ext.right) / 2, (ext.top + c.y) / 2));
    n = 0;
    while (next_event(&e)) {
        n += (e.type == HOST_EV_LBUTTONDOWN || e.type == HOST_EV_LBUTTONUP) && e.x == 12 && e.y == 14;
    }
    CHECK(n == 2, "NW-09b: a right click on the strip: one click on the Win16 system-menu box (%d)", n);
    drain();
    s->e[0] = keep;
    (void)hw_native_windows_apply(s);
    drain();
}

/* NW-09: the World Map's caption without its icon and own text; the title window over the caption, its text centred
 * between the frame's visible edges (moved left of the caption buttons when it would reach them), directly above the
 * host window, click-through and never activated; its colour and opacity the active or inactive caption's */
static void nw9_title(const HwNativeWindow *a)
{
    HwNativeTitle t;
    HIGHCONTRASTW hc;
    int got = hw_native_windows_title(a->hwnd, &t);
    memset(&hc, 0, sizeof hc);
    hc.cbSize = sizeof hc;
    if (!IsAppThemed()) {
        CHECK(!t.hidden_text || t.compact, "NW-09: no visual styles: the caption's own text kept (its icon off)");
        return;
    }
    CHECK(got == 1 && t.hidden_text && t.title != NULL && IsWindowVisible((HWND)t.title),
          "NW-09: the World Map's caption: its own text and icon off, the title window shown (%d %d)", got, t.hidden_text);
    if (got != 1) {
        return;
    }
    if (t.compact) {
        nw9b_strip(a, &t);
        return;
    }
    {
        HWND h = (HWND)a->hwnd;
        HWND tw = (HWND)t.title;
        RECT ext = nw9_ext(h);
        RECT tr;
        TITLEBARINFOEX ti;
        LONG_PTR ex = GetWindowLongPtrW(tw, GWL_EXSTYLE);
        UINT dpi = GetDpiForWindow(h);
        int32_t btn = ext.right;
        int32_t avail = 0;
        int32_t x;
        int k;
        POINT c;
        memset(&ti, 0, sizeof ti);
        ti.cbSize = sizeof ti;
        (void)SendMessageW(h, WM_GETTITLEBARINFOEX, 0, (LPARAM)&ti);
        for (k = 2; k <= 5; k++) {
            if ((ti.rgstate[k] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) == 0u &&
                ti.rgrect[k].right > ti.rgrect[k].left && ti.rgrect[k].left < btn) {
                btn = ti.rgrect[k].left;
            }
        }
        dpi = dpi != 0u ? dpi : 96u;
        x = pnwin_title_x(ext.left, ext.right, btn, t.text_w, MulDiv(10, (int)dpi, 96), &avail);
        (void)GetWindowRect(tw, &tr);
        c.x = 0;
        c.y = 0;
        (void)ClientToScreen(h, &c);
        CHECK(t.text_w > 0 && t.l == x && t.r == x + avail && avail > 0 && t.t == ext.top && t.b <= c.y &&
                  tr.left == t.l && tr.top == t.t && tr.right == t.r && tr.bottom == t.b,
              "NW-09: the title over the caption (%ld..%ld x %ld..%ld), placed as pnwin_title_x gives (%ld, %ld wide; "
              "text %ld)",
              (long)t.l, (long)t.r, (long)t.t, (long)t.b, (long)x, (long)avail, (long)t.text_w);
        CHECK(avail < t.text_w || x + avail >= btn - MulDiv(10, (int)dpi, 96) ||
                  ((2 * x + t.text_w) / 2 - (ext.left + ext.right) / 2 <= 1 &&
                   (2 * x + t.text_w) / 2 - (ext.left + ext.right) / 2 >= -1),
              "NW-09: the title's text centred on the frame (%ld + %ld / 2 = %ld, the frame's middle %ld)", (long)x,
              (long)t.text_w, (long)((2 * x + t.text_w) / 2), (long)((ext.left + ext.right) / 2));
        CHECK(GetWindow(tw, GW_HWNDNEXT) == h && GetWindow(tw, GW_OWNER) == h &&
                  (ex & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)) ==
                      (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE) &&
                  SendMessageW(tw, WM_NCHITTEST, 0, MAKELPARAM((t.l + t.r) / 2, (t.t + t.b) / 2)) == HTTRANSPARENT &&
                  SendMessageW(tw, WM_MOUSEACTIVATE, (WPARAM)h, 0) == MA_NOACTIVATE,
              "NW-09: the title window directly above its host window, owned by it, click-through, never activated");
        if (!(SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0u) && (hc.dwFlags & HCF_HIGHCONTRASTON))) {
            CHECK(t.active ? t.opacity == 255 : t.opacity == 102,
                  "NW-09: the %s caption's text: opacity %d", t.active ? "active" : "inactive", t.opacity);
            if (!t.active) {
                CHECK(t.color == (hw_dark() ? 0xFFFFFFu : 0u), "NW-09: the inactive text %s (%06lX)",
                      hw_dark() ? "white" : "black", (unsigned long)t.color);
            }
        }
    }
}

/* FORUM-63 (N1; docs/forum-63-record.md): before Windows 10 Windows draws the sizing frame's top part over the top of
 * the non-client area (Windows 7's glass: the tester's screenshots), so the compact strip lies below it there: forced
 * on here (hw_native_windows_thick), the World Map's client is the frame's own top plus a 15-pixel strip (at 96 DPI)
 * below the window's top, still exactly over its view pixels' columns; the strip is as wide as the client and ends on
 * its top; its parts hit as before, the frame's top above it sizes; off again, everything is as it was */
static void f63_thick(PNWinSnap *s, const HwNativeWindow *a0)
{
    HWND h = (HWND)a0->hwnd;
    HwNativeWindow a;
    HwNativeTitle t;
    RECT wr0;
    RECT wr;
    RECT cr;
    RECT adj;
    POINT c0;
    POINT c;
    UINT dpi = GetDpiForWindow(h);
    LONG cap;
    LONG bw;
    LONG ftop;
    dpi = dpi != 0u ? dpi : 96u;
    cap = MulDiv(15, (int)dpi, 96);
    bw = MulDiv(24, (int)dpi, 96);
    c0.x = 0;
    c0.y = 0;
    (void)ClientToScreen(h, &c0);
    (void)GetWindowRect(h, &wr0);
    SetRectEmpty(&adj);
    (void)AdjustWindowRectExForDpi(&adj, (DWORD)GetWindowLongPtrW(h, GWL_STYLE), FALSE,
                                   (DWORD)GetWindowLongPtrW(h, GWL_EXSTYLE), dpi);
    ftop = -adj.top;
    hw_native_windows_thick(1);
    (void)hw_native_windows_apply(s);
    drain();
    c.x = 0;
    c.y = 0;
    (void)ClientToScreen(h, &c);
    (void)GetWindowRect(h, &wr);
    (void)GetClientRect(h, &cr);
    CHECK(ftop > 0 && nw_find(a0->h16, &a) && a.hwnd == a0->hwnd && c.y - wr.top == ftop + cap && c.x == c0.x &&
              cr.right == a.view.r - a.view.l + a.extra_w && cr.bottom == a.view.b - a.view.t,
          "FORUM-63: the frame of before Windows 10: the client %ld below the window's top (the frame's %ld + the "
          "strip's %ld), its columns and size kept (%ld, was %ld)",
          (long)(c.y - wr.top), (long)ftop, (long)cap, (long)c.x, (long)c0.x);
    (void)RedrawWindow(h, NULL, NULL, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW);
    CHECK(hw_native_windows_title(h, &t) == 1 && t.compact && t.cap == cap && t.t == c.y - cap && t.b == c.y &&
              t.l >= c.x && t.r <= c.x + cr.right && t.text_w > 0,
          "FORUM-63: the strip %ld high right above the client, inside its columns (%ld..%ld x %ld..%ld; the client "
          "%ld..%ld, top %ld)",
          (long)t.cap, (long)t.l, (long)t.r, (long)t.t, (long)t.b, (long)c.x, (long)(c.x + cr.right), (long)c.y);
    CHECK(SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(c.x + cr.right / 2, c.y - cap / 2)) == HTCAPTION &&
              SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(c.x + cr.right - bw / 2, c.y - cap / 2)) == HTCLOSE,
          "FORUM-63: the strip's middle the caption, its right end the close button");
    {
        LRESULT top = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(c.x + cr.right / 2, wr.top + ftop / 2));
        CHECK(top == HTTOP || top == HTBORDER || top == HTTRANSPARENT,
              "FORUM-63: the frame's own top above the strip is the frame's (%ld), not the caption", (long)top);
    }
    hw_native_windows_thick(-1);
    (void)hw_native_windows_apply(s);
    drain();
    c.x = 0;
    c.y = 0;
    (void)ClientToScreen(h, &c);
    (void)GetWindowRect(h, &wr);
    CHECK(EqualRect(&wr, &wr0) && c.x == c0.x && c.y == c0.y,
          "FORUM-63: off again: the window and its client where they were (%ld,%ld; %ld,%ld)", (long)wr.top,
          (long)c.y, (long)wr0.top, (long)c0.y);
}

/* NW-09: a caption drag of the World Map whose frame comes within the threshold of the play area's left edge (inside)
 * is moved further onto it: the Win16 point delivered for the snapped place, the snap counted */
static void nw9_snap(PNWinSnap *s, HWND stage)
{
    const PresentLayout *L = present_view_layout();
    HwNativeWindow a;
    HwNativeSnapStats ss;
    HostEvent e;
    PNWinEntry keep = s->e[0];
    RECT ext;
    POINT o;
    POINT down;
    POINT p;
    int32_t inner;
    int32_t vx = 0;
    int32_t vy = 0;
    int32_t fx = 0;
    int32_t fy = 0;
    int32_t mx;
    int32_t thr;
    uint32_t snaps;
    s->e[0].parts = (uint16_t)(1u << PNWIN_PART_CAPTION);
    s->e[0].ax[PNWIN_PART_CAPTION] = 80;
    s->e[0].ay[PNWIN_PART_CAPTION] = 15;
    (void)hw_native_windows_apply(s);
    drain();
    if (L == NULL || !nw_find(0x50, &a) || pnwin_view_point(L, 80, 15, &vx, &vy) != 1) {
        CHECK(0, "NW-09: the World Map and its caption's point");
        s->e[0] = keep;
        (void)hw_native_windows_apply(s);
        return;
    }
    ext = nw9_ext((HWND)a.hwnd);
    o.x = 0;
    o.y = 0;
    (void)ClientToScreen(stage, &o);
    inner = (L->ox > 0 ? L->ox : 0) + o.x;   /* the play area's left edge on the screen */
    thr = MulDiv(10, (int)(GetDpiForWindow((HWND)a.hwnd) ? GetDpiForWindow((HWND)a.hwnd) : 96u), 96);
    hw_native_windows_snap_stats(&ss);
    snaps = ss.snaps;
    o.x = 0;
    o.y = 0;
    (void)ClientToScreen((HWND)a.hwnd, &o);
    down.x = (ext.left + ext.right) / 2;
    down.y = (ext.top + o.y) / 2;      /* the caption's middle (its top rows are the sizing frame's) */
    CHECK(SendMessageW((HWND)a.hwnd, WM_NCHITTEST, 0, MAKELPARAM(down.x, down.y)) == HTCAPTION,
          "NW-09: the World Map's caption is a part");
    (void)SendMessageW((HWND)a.hwnd, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(down.x, down.y));
    CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == 80 && e.y == 15,
          "NW-09: the press at the Win16 caption's point (%d %d)", e.x, e.y);
    /* the frame's left edge moved to 4 pixels right of the play area's left edge, 40 pixels down: snapped onto it */
    mx = inner + 4 - ext.left;
    p.x = down.x + mx;
    p.y = down.y + 40;
    (void)ScreenToClient((HWND)a.hwnd, &p);
    (void)present_map_point(L, vx + mx - 4, vy + 40, &fx, &fy);
    (void)SendMessageW((HWND)a.hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    hw_native_windows_snap_stats(&ss);
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == fx && e.y == fy && ss.snaps == snaps + 1u &&
              (ss.edges & PNWIN_EDGE_L) != 0 && ss.dx == -4 && ss.dy == 0 && ss.threshold == thr,
          "NW-09: 4 pixels from the play area's left edge: moved onto it (%d %d, want %d %d; edges %d, %d %d, "
          "threshold %d)",
          e.x, e.y, (int)fx, (int)fy, ss.edges, (int)ss.dx, (int)ss.dy, (int)ss.threshold);
    /* further out than the threshold: the pointer's own place */
    mx = inner + thr + 6 - ext.left;
    p.x = down.x + mx;
    p.y = down.y + 40;
    (void)ScreenToClient((HWND)a.hwnd, &p);
    (void)present_map_point(L, vx + mx, vy + 40, &fx, &fy);
    (void)SendMessageW((HWND)a.hwnd, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    hw_native_windows_snap_stats(&ss);
    CHECK(next_event(&e) && e.type == HOST_EV_MOUSEMOVE && e.x == fx && e.y == fy && ss.snaps == snaps + 1u,
          "NW-09: %d pixels away (over the threshold): not moved (%d %d, want %d %d)", (int)(thr + 6), e.x, e.y,
          (int)fx, (int)fy);
    (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    drain();
    s->e[0] = keep;
    (void)hw_native_windows_apply(s);
    drain();
}

/* NW-09: the stage's scroll bars: the dark theme (DarkMode_Explorer) in the dark mode, the system's in the light mode,
 * given again when the mode changes; the World Map's title follows */
static void nw9_bars_theme(void)
{
    HwNativeWindow a;
    HwNativeTitle t;
    int dark = hw_dark();
    hw_native_windows_bars_sync();
    CHECK(hw_native_windows_bars_theme() == (dark ? 1 : 0), "NW-09: the bars' theme follows the mode (%d, dark %d)",
          hw_native_windows_bars_theme(), dark);
    hw_set_theme(1);
    hw_native_windows_bars_sync();
    CHECK(hw_dark() && hw_native_windows_bars_theme() == 1, "NW-09: dark: the bars dark (%d)",
          hw_native_windows_bars_theme());
    if (IsAppThemed() && nw_find(0x50, &a) && hw_native_windows_title(a.hwnd, &t) == 1 && !t.active) {
        CHECK(t.color == 0xFFFFFFu && t.opacity == 102, "NW-09: dark: the World Map's inactive title white at 40 %% "
              "(%06lX, %d)", (unsigned long)t.color, t.opacity);
    }
    hw_set_theme(0);
    hw_native_windows_bars_sync();
    CHECK(!hw_dark() && hw_native_windows_bars_theme() == 0, "NW-09: light: the system's bars (%d)",
          hw_native_windows_bars_theme());
    if (IsAppThemed() && nw_find(0x50, &a) && hw_native_windows_title(a.hwnd, &t) == 1 && !t.active) {
        CHECK(t.color == 0u, "NW-09: light: the World Map's inactive title black (%06lX)", (unsigned long)t.color);
    }
    hw_set_theme(-1);
    hw_native_windows_bars_sync();
    CHECK(hw_native_windows_bars_theme() == (hw_dark() ? 1 : 0), "NW-09: the system's mode again (%d)",
          hw_native_windows_bars_theme());
}

/* NW-08 (docs/native-windows-record.md 14): the game's map window (class CIV) is the stage: no host window of its own,
 * a window below it not shown; the World Map's host window has a native caption with the application's icon, its
 * system menu and sizing frame; the map window's native menu is the stage's; the stage shows the map window's scroll
 * bars (disabled here: no Win16 bar), a press on a disabled bar is taken without a native loop or input; a damage over
 * a window's band draws the band from its source line; the map window gone: the bars hidden, the stage as before */
/* the first left-button press among the events (its game point); the rest drained */
static int nw9c_press(int *x, int *y)
{
    HostEvent e;
    int got = 0;
    while (next_event(&e)) {
        if (!got && e.type == HOST_EV_LBUTTONDOWN) {
            *x = e.x;
            *y = e.y;
            got = 1;
        }
    }
    return got;
}

/* NW-09c (the user's "make Status window width same as World Map one", 2026-11-03; docs/native-windows-record.md 15):
 * the Status host window as wide as the World Map's (its client the view rectangle plus the difference, the panel's last
 * column repeated there, the pointer there the panel's last column); its own width again when the World Map is hidden
 * or narrower; the snapshot of nw_map restored afterwards */
static void nw9c_width(PNWinSnap *s, HWND stage)
{
    static PNWinSnap keep;
    HwNativeWindow m;
    HwNativeWindow a;
    keep = *s;
    s->n = 4;
    s->e[3] = keep.e[2];
    s->e[2] = keep.e[1];
    s->e[1] = nw_entry(0x56, 24, PNWIN_CHROME_CAPTION, 10, 150, 147, 400);   /* 3 Win16 pixels narrower */
    (void)strcpy(s->e[1].cls, "WdwStatus");
    (void)strcpy(s->e[1].text, "Status");
    s->e[1].style = 0x80CC0000u;
    s->e[1].has_menu = 0;
    s->e[1].sizable = 1;
    s->e[0].body.r = 150;                      /* the World Map 140 wide, Status 137 */
    s->e[0].wr.r = 154;
    (void)hw_native_windows_apply(s);
    drain();
    if (!nw_find(0x50, &m) || !nw_find(0x56, &a) || !a.shown || !m.shown) {
        CHECK(0, "NW-09c: the World Map's and the Status window's host windows");
    } else {
        int32_t mw = m.view.r - m.view.l;
        int32_t sw = a.view.r - a.view.l;
        RECT me = nw9_ext((HWND)m.hwnd);
        RECT se = nw9_ext((HWND)a.hwnd);
        RECT c;
        POINT o;
        POINT so;
        o.x = 0;
        o.y = 0;
        so.x = 0;
        so.y = 0;
        (void)GetClientRect((HWND)a.hwnd, &c);
        (void)ClientToScreen((HWND)a.hwnd, &o);
        (void)ClientToScreen(stage, &so);
        CHECK(mw > sw && a.extra_w == mw - sw && m.extra_w == 0,
              "NW-09c: Status gets the World Map's width less its own (%ld; views %ld and %ld)", (long)a.extra_w,
              (long)mw, (long)sw);
        CHECK(se.right - se.left == me.right - me.left && c.right == mw && c.bottom == a.view.b - a.view.t,
              "NW-09c: the Status window's frame as wide as the World Map's (%ld, %ld), its client the view and the "
              "added width (%ld x %ld)",
              (long)(se.right - se.left), (long)(me.right - me.left), (long)c.right, (long)c.bottom);
        CHECK(a.extra_l == a.extra_w / 2 && o.x == so.x + a.view.l,
              "NW-09c: the panel centred (%ld of the added pixels left of it), the window's left edge on the Win16 "
              "window's (no shift when the core narrows it)",
              (long)a.extra_l);
        {
            HDC dc;
            int32_t y = (a.view.b - a.view.t) / 2;
            COLORREF last;
            COLORREF added;
            COLORREF first;
            COLORREF left;
            (void)RedrawWindow((HWND)a.hwnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
            dc = GetDC((HWND)a.hwnd);
            first = GetPixel(dc, a.extra_l, y);
            left = GetPixel(dc, 0, y);
            last = GetPixel(dc, a.extra_l + sw - 1, y);
            added = GetPixel(dc, mw - 1, y);
            if (dc != NULL) {
                ReleaseDC((HWND)a.hwnd, dc);
            }
            CHECK(last != CLR_INVALID && added == last && (a.extra_l == 0 || left == first),
                  "NW-09c: the added width drawn as the panel's edge columns (%06lX, %06lX; %06lX, %06lX)",
                  (unsigned long)added, (unsigned long)last, (unsigned long)left, (unsigned long)first);
        }
        {
            int x1 = -1;
            int y1 = -1;
            int x2 = -2;
            int y2 = -2;
            int x3 = -3;
            int y3 = -3;
            int x4 = -4;
            int y4 = -4;
            int32_t xl = a.extra_l;
            drain();
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(xl + sw - 1, 5));
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(xl + sw - 1, 5));
            (void)nw9c_press(&x1, &y1);
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(mw - 1, 5));
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(mw - 1, 5));
            (void)nw9c_press(&x2, &y2);
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(xl, 5));
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(xl, 5));
            (void)nw9c_press(&x3, &y3);
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(0, 5));
            (void)SendMessageW((HWND)a.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(0, 5));
            (void)nw9c_press(&x4, &y4);
            CHECK(x1 >= 0 && x1 == x2 && y1 == y2 && x3 >= 0 && x3 < x1 && x3 == x4 && y3 == y4,
                  "NW-09c: a press in the added width: the panel's last or first column for the game (%d,%d; %d,%d; "
                  "%d,%d; %d,%d)",
                  x2, y2, x1, y1, x4, y4, x3, y3);
        }
    }
    s->e[0].shown = 0;                         /* the World Map hidden (the Window menu): Status its own width */
    (void)hw_native_windows_apply(s);
    drain();
    CHECK(nw_find(0x56, &a) && a.extra_w == 0, "NW-09c: the World Map hidden: Status at its own width (%ld)",
          (long)a.extra_w);
    s->e[0].shown = 1;
    s->e[0].body.r = 100;                      /* the World Map sized narrower than the Status panel */
    s->e[0].wr.r = 104;
    (void)hw_native_windows_apply(s);
    drain();
    CHECK(nw_find(0x56, &a) && a.extra_w == 0 && nw_find(0x50, &m) && m.extra_w == 0,
          "NW-09c: a World Map narrower than the Status panel: neither widened, the panel not cut (%ld)", (long)a.extra_w);
    s->e[0].body.r = 150;
    s->e[0].wr.r = 154;
    (void)hw_native_windows_apply(s);
    drain();
    CHECK(nw_find(0x56, &a) && a.extra_w > 0, "NW-09c: wider again: linked again (%ld)", (long)a.extra_w);
    {
        /* NW-09e: Status dragged 30 Win16 pixels left, past the picture's left edge (its view cut by 20): the outline
         * is the frame it gets there, the added width grown by the cut (the probe of 2026-11-03) */
        int16_t r0[4];
        int16_t cur[4];
        int32_t got[4] = { 0, 0, 0, 0 };
        uint32_t draws = 0u;
        int32_t xw0 = a.extra_w;
        int have;
        RECT after;
        r0[0] = (int16_t)s->e[1].wr.l;
        r0[1] = (int16_t)s->e[1].wr.t;
        r0[2] = (int16_t)s->e[1].wr.r;
        r0[3] = (int16_t)s->e[1].wr.b;
        cur[0] = (int16_t)(r0[0] - 30);
        cur[1] = r0[1];
        cur[2] = (int16_t)(r0[2] - 30);
        cur[3] = r0[3];
        hw_native_windows_track(0x56, 1, r0, cur);
        have = hw_native_windows_outline(got, &draws);
        s->e[1].wr.l -= 30;
        s->e[1].wr.r -= 30;
        s->e[1].body.l -= 30;
        s->e[1].body.r -= 30;
        (void)hw_native_windows_apply(s);
        drain();
        if (!nw_find(0x56, &a)) {
            CHECK(0, "NW-09e: the Status window's host window past the left edge");
        } else {
            after = nw9_ext((HWND)a.hwnd);
            CHECK(have && got[0] == after.left && got[1] == after.top && got[2] == after.right &&
                      got[3] == after.bottom && a.extra_w > xw0,
                  "NW-09e: Status past the left edge lands on its outline (outline %ld %ld %ld %ld, the frame after "
                  "%ld %ld %ld %ld; the added width %ld, before %ld)",
                  (long)got[0], (long)got[1], (long)got[2], (long)got[3], (long)after.left, (long)after.top,
                  (long)after.right, (long)after.bottom, (long)a.extra_w, (long)xw0);
        }
        hw_native_windows_track(0x56, 0, r0, cur);
        s->e[1].wr.l += 30;
        s->e[1].wr.r += 30;
        s->e[1].body.l += 30;
        s->e[1].body.r += 30;
    }
    *s = keep;
    (void)hw_native_windows_apply(s);
    drain();
}

/* NW-09e: a frameless window's move/size outline is its visible frame where the host window goes when the Win16
 * window takes the outline's rectangle; click-through, above the host window; gone at the loop's end */
static int nw9e_outline_is(const RECT *want, int32_t *got)
{
    uint32_t draws = 0u;
    return hw_native_windows_outline(got, &draws) && got[0] == want->left && got[1] == want->top &&
           got[2] == want->right && got[3] == want->bottom;
}

static void nw9e_outline(PNWinSnap *s)
{
    static PNWinSnap keep;
    HwNativeWindow m;
    PNWinEntry e;
    int16_t r0[4];
    int16_t cur[4];
    int32_t got[4] = { 0, 0, 0, 0 };
    uint32_t draws = 0u;
    RECT ext;
    RECT after;
    HWND ol = NULL;
    HWND h;
    keep = *s;
    e = s->e[0];
    if (!nw_find(e.h16, &m) || !m.shown) {
        CHECK(0, "NW-09e: the World Map's host window");
        return;
    }
    ext = nw9_ext((HWND)m.hwnd);
    r0[0] = (int16_t)e.wr.l;
    r0[1] = (int16_t)e.wr.t;
    r0[2] = (int16_t)e.wr.r;
    r0[3] = (int16_t)e.wr.b;
    hw_native_windows_track(e.h16, 1, r0, r0);
    CHECK(nw9e_outline_is(&ext, got),
          "NW-09e: the outline at the start is the visible frame (%ld %ld %ld %ld; the frame %ld %ld %ld %ld)",
          (long)got[0], (long)got[1], (long)got[2], (long)got[3], (long)ext.left, (long)ext.top, (long)ext.right,
          (long)ext.bottom);
    for (h = GetWindow((HWND)m.hwnd, GW_HWNDPREV); h != NULL; h = GetWindow(h, GW_HWNDPREV)) {
        wchar_t c[64];
        if (GetClassNameW(h, c, 64) > 0 && wcscmp(c, L"Civ64DragOutline") == 0) {
            ol = h;
            break;
        }
    }
    CHECK(ol != NULL && IsWindowVisible(ol) && SendMessageW(ol, WM_NCHITTEST, 0, MAKELPARAM(ext.left, ext.top)) ==
                                                    HTTRANSPARENT,
          "NW-09e: the outline's window above the host window, shown, click-through (%p)", (void *)ol);
    /* moved by 7, 5 Win16 pixels: then the Win16 window there: the host window's visible frame on the outline */
    cur[0] = (int16_t)(r0[0] + 7);
    cur[1] = (int16_t)(r0[1] + 5);
    cur[2] = (int16_t)(r0[2] + 7);
    cur[3] = (int16_t)(r0[3] + 5);
    hw_native_windows_track(e.h16, 1, r0, cur);
    (void)hw_native_windows_outline(got, &draws);
    s->e[0].wr.l += 7;
    s->e[0].wr.r += 7;
    s->e[0].wr.t += 5;
    s->e[0].wr.b += 5;
    s->e[0].body.l += 7;
    s->e[0].body.r += 7;
    s->e[0].body.t += 5;
    s->e[0].body.b += 5;
    (void)hw_native_windows_apply(s);
    drain();
    after = nw9_ext((HWND)m.hwnd);
    CHECK(got[0] == after.left && got[1] == after.top && got[2] == after.right && got[3] == after.bottom &&
              after.left > ext.left && after.top > ext.top,
          "NW-09e: moved: the window lands on the outline (outline %ld %ld %ld %ld, the frame after %ld %ld %ld %ld)",
          (long)got[0], (long)got[1], (long)got[2], (long)got[3], (long)after.left, (long)after.top,
          (long)after.right, (long)after.bottom);
    /* sized: the right edge 10 and the bottom 8 Win16 pixels further */
    r0[0] = (int16_t)s->e[0].wr.l;
    r0[1] = (int16_t)s->e[0].wr.t;
    r0[2] = (int16_t)s->e[0].wr.r;
    r0[3] = (int16_t)s->e[0].wr.b;
    cur[0] = r0[0];
    cur[1] = r0[1];
    cur[2] = (int16_t)(r0[2] + 10);
    cur[3] = (int16_t)(r0[3] + 8);
    hw_native_windows_track(e.h16, 1, r0, cur);
    (void)hw_native_windows_outline(got, &draws);
    s->e[0].wr.r += 10;
    s->e[0].wr.b += 8;
    s->e[0].body.r += 10;
    s->e[0].body.b += 8;
    (void)hw_native_windows_apply(s);
    drain();
    ext = after;
    after = nw9_ext((HWND)m.hwnd);
    CHECK(got[0] == after.left && got[1] == after.top && got[2] == after.right && got[3] == after.bottom &&
              after.right > ext.right && after.bottom > ext.bottom && after.left == ext.left,
          "NW-09e: sized: the window lands on the outline (outline %ld %ld %ld %ld, the frame after %ld %ld %ld %ld)",
          (long)got[0], (long)got[1], (long)got[2], (long)got[3], (long)after.left, (long)after.top,
          (long)after.right, (long)after.bottom);
    hw_native_windows_track(e.h16, 0, r0, cur);
    CHECK(!hw_native_windows_outline(got, &draws) && (ol == NULL || !IsWindowVisible(ol)),
          "NW-09e: the loop's end: no outline");
    hw_native_windows_track(0x7FFF, 1, r0, cur);
    CHECK(!hw_native_windows_outline(got, &draws), "NW-09e: an unknown window: no outline");
    *s = keep;
    (void)hw_native_windows_apply(s);
    drain();
}

static void nw_map(PNWinSnap *s, HWND stage)
{
    static PNWinSnap saved;
    HwNativeWindow a;
    HwNativeWindow b;
    HwNativeWindowsStats st;
    HwNativeBar hb;
    HwNativeBar vb;
    uint16_t h16 = 0u;
    uint32_t serial = 0u;
    HMENU m = CreateMenu();
    RECT before;
    RECT wbefore;
    wchar_t exe[MAX_PATH];
    wchar_t *slash;
    HMODULE res = NULL;
    if (GetModuleFileNameW(NULL, exe, MAX_PATH) > 0u && (slash = wcsrchr(exe, L'\\')) != NULL) {
        wcscpy(slash + 1, L"civ64.exe");   /* the icons from civ64.exe beside this program (as ICO1) */
        res = LoadLibraryExW(exe, NULL, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    }
    hw_set_icon_module(res);
    saved = *s;
    (void)GetClientRect(stage, &before);
    (void)GetWindowRect(stage, &wbefore);
    memset(s, 0, sizeof *s);
    s->n = 3;
    s->e[0] = nw_entry(0x50, 21, PNWIN_CHROME_CAPTION, 10, 30, 160, 120);
    (void)strcpy(s->e[0].cls, "WdwSmMap");
    (void)strcpy(s->e[0].text, "World Map");
    s->e[0].style = 0x80CC0000u;
    s->e[0].has_menu = 0;
    s->e[0].sizable = 1;
    s->e[1] = nw_entry(0x52, 22, PNWIN_CHROME_CAPTION, 0, 0, 640, 480);
    (void)strcpy(s->e[1].cls, "CIV");
    s->e[2] = nw_entry(0x54, 23, PNWIN_CHROME_NONE, 300, 300, 400, 400);
    CHECK(hw_native_windows_apply(s) == 0 && hw_native_windows(NULL, 0) == 2 && !nw_find(0x52, &a) &&
              hw_native_windows_main(&h16, &serial) == 1 && h16 == 0x52 && serial == 22u,
          "NW-08: the map window gets no host window: the stage is it (%04X %u)", h16, (unsigned)serial);
    CHECK(nw_find(0x54, &b) && !b.shown && !b.visible, "NW-08: a window below the map window: behind it, not shown");
    if (nw_find(0x50, &a)) {
        LONG_PTR style = GetWindowLongPtrW((HWND)a.hwnd, GWL_STYLE);
        LONG_PTR ex = GetWindowLongPtrW((HWND)a.hwnd, GWL_EXSTYLE);
        HICON small = (HICON)SendMessageW((HWND)a.hwnd, WM_GETICON, ICON_SMALL, 0);
        CHECK(a.shown && (style & WS_CAPTION) == 0 && (style & WS_THICKFRAME) != 0 &&
                  (style & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) == 0 &&
                  (ex & (WS_EX_TOOLWINDOW | WS_EX_DLGMODALFRAME)) == 0 && small != NULL,
              "NW-08/09b: the World Map's host window: the compact strip (the user's report of 2026-11-03), no Windows "
              "caption, the sizing frame, the application's icons set (style %08lX ex %08lX icon %p, the stage's %p)",
              (unsigned long)style, (unsigned long)ex, (void *)small,
              (void *)SendMessageW(stage, WM_GETICON, ICON_SMALL, 0));
        {
            /* the screen's top window: its taller native caption kept off the stage's menu bar (the frame's top on the
             * stage's client, the window moved down by that much) */
            RECT wr;
            POINT o;
            POINT c;
            o.x = 0;
            o.y = 0;
            c.x = 0;
            c.y = 0;
            (void)ClientToScreen(stage, &o);
            (void)ClientToScreen((HWND)a.hwnd, &c);
            (void)GetWindowRect((HWND)a.hwnd, &wr);
            /* NW-09b: the strip (19 pixels at 96 DPI) fits above this window's body: not moved */
            UINT dpi = GetDpiForWindow((HWND)a.hwnd);
            LONG cap = MulDiv(19, (int)(dpi != 0u ? dpi : 96u), 96);
            LONG want = o.y + a.view.t - cap < o.y ? o.y : o.y + a.view.t - cap;
            CHECK(wr.top == want && c.y == wr.top + cap && c.x == o.x + a.view.l,
                  "NW-08/09b: the World Map's frame not above the stage's client top (%ld, want %ld; the stage's %ld), its "
                  "client below the strip (%ld, view %ld)",
                  (long)wr.top, (long)want, (long)o.y, (long)c.y, (long)(o.y + a.view.t));
        }
        /* the stage made topmost from outside (an "always on top" tool, the probe): its host windows still above it */
        (void)SetWindowPos(stage, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        drain();
        CHECK(GetWindow(stage, GW_HWNDPREV) == (HWND)a.hwnd,
              "NW-08: the stage made topmost: the World Map's host window still just above it (%p, %p)",
              (void *)GetWindow(stage, GW_HWNDPREV), a.hwnd);
        (void)SetWindowPos(stage, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        drain();
        CHECK(GetWindow(stage, GW_HWNDPREV) == (HWND)a.hwnd, "NW-08: and after it is not topmost again");
        hw_native_windows_stats(&st);
        {
            uint32_t bands = st.bands;
            host_show(a.cover.l, a.cover.t, a.cover.r, a.cover.b, NULL, 0, 0);
            hw_native_windows_stats(&st);
            CHECK(st.bands > bands, "NW-08: a damage over the World Map's band: drawn from its source lines (%u)",
                  (unsigned)(st.bands - bands));
        }
        nw9_title(&a);                     /* NW-09: no icon, the title centred (NW-09b: the strip) */
        f63_thick(s, &a);                  /* FORUM-63: the strip below the frame's top (before Windows 10) */
        nw9_snap(s, stage);                /* NW-09: the magnetic edges */
        nw9b_close(s);                     /* NW-09b: the strip's close button and right click */
        nw9c_width(s, stage);              /* NW-09c: Status as wide as the World Map */
        nw9e_outline(s);                   /* NW-09e: the move/size outline */
    } else {
        CHECK(0, "NW-08: the World Map's host window");
    }
    if (m != NULL) {
        RECT c0;
        RECT w0;
        RECT c;
        RECT w;
        (void)AppendMenuW(m, MF_STRING, 100u, L"&Game");
        (void)GetClientRect(stage, &c0);
        (void)GetWindowRect(stage, &w0);
        hw_native_menu_adopt(m, 0x52);
        (void)GetClientRect(stage, &c);
        (void)GetWindowRect(stage, &w);
        CHECK(GetMenu(stage) == m, "NW-08: the map window's native menu is the stage's");
        CHECK(EqualRect(&c, &c0) && w.bottom - w.top > w0.bottom - w0.top,
              "NW-08: the stage grew by the menu bar, its client kept (%ld x %ld, the window %ld high, was %ld)",
              (long)c.right, (long)c.bottom, (long)(w.bottom - w.top), (long)(w0.bottom - w0.top));
        hw_native_menu_adopt(NULL, 0u);
        (void)GetClientRect(stage, &c);
        (void)GetWindowRect(stage, &w);
        CHECK(GetMenu(stage) != NULL ||
                  (EqualRect(&c, &c0) && w.right - w.left == w0.right - w0.left && w.bottom - w.top == w0.bottom - w0.top),
              "NW-08: the menu gone: the stage as before (%ld x %ld)", (long)(w.right - w.left), (long)(w.bottom - w.top));
    }
    hw_native_windows_bars_sync();
    CHECK(hw_native_windows_bars(&hb, &vb) == 1 && !hb.on && !vb.on &&
              (GetWindowLongPtrW(stage, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)) == (WS_HSCROLL | WS_VSCROLL),
          "NW-08: the stage shows the map window's scroll bars (disabled: no Win16 bar here)");
    nw9_bars_theme();                      /* NW-09: the bars in the OS theme */
    {
        RECT c;
        RECT w;
        int pl;
        int pt;
        int pr;
        int pb;
        int pm;
        (void)GetClientRect(stage, &c);
        (void)GetWindowRect(stage, &w);
        CHECK(EqualRect(&c, &before) && w.right - w.left > wbefore.right - wbefore.left &&
                  w.bottom - w.top > wbefore.bottom - wbefore.top,
              "NW-08: the stage grew by its bars, its client kept (%ld x %ld; the window %ld x %ld, was %ld x %ld): the "
              "game screen keeps its scale",
              (long)c.right, (long)c.bottom, (long)(w.right - w.left), (long)(w.bottom - w.top),
              (long)(wbefore.right - wbefore.left), (long)(wbefore.bottom - wbefore.top));
        CHECK(hw_placement(&pl, &pt, &pr, &pb, &pm) && pr - pl == wbefore.right - wbefore.left &&
                  pb - pt == wbefore.bottom - wbefore.top,
              "NW-08: the remembered placement leaves the growth out (%d x %d)", pr - pl, pb - pt);
    }
    {
        SCROLLBARINFO sbi;
        memset(&sbi, 0, sizeof sbi);
        sbi.cbSize = sizeof sbi;
        hw_native_windows_stats(&st);
        if (GetScrollBarInfo(stage, OBJID_VSCROLL, &sbi)) {
            uint32_t scrolls = st.scrolls;
            int x = (sbi.rcScrollBar.left + sbi.rcScrollBar.right) / 2;
            int y = (sbi.rcScrollBar.top + sbi.rcScrollBar.bottom) / 2;
            CHECK(hw_window_message(WM_NCLBUTTONDOWN, HTVSCROLL, (intptr_t)MAKELPARAM(x, y)) == 0 && GetCapture() != stage,
                  "NW-08: a press on the disabled bar: taken, no native loop, no capture");
            hw_native_windows_stats(&st);
            CHECK(st.scrolls == scrolls, "NW-08: and nothing posted");
        } else {
            CHECK(0, "NW-08: the stage's vertical bar");
        }
    }
    *s = saved;
    CHECK(hw_native_windows_apply(s) == 0 && hw_native_windows_main(&h16, &serial) == 0,
          "NW-08: the map window gone: none");
    hw_set_icon_module(NULL);              /* the icons stay alive (not destroyed): the module stays loaded */
    hw_native_windows_bars_sync();
    {
        RECT after;
        RECT wafter;
        (void)GetClientRect(stage, &after);
        (void)GetWindowRect(stage, &wafter);
        CHECK(hw_native_windows_bars(&hb, &vb) == 0 &&
                  (GetWindowLongPtrW(stage, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)) == 0 && EqualRect(&before, &after) &&
                  wafter.right - wafter.left == wbefore.right - wbefore.left &&
                  wafter.bottom - wafter.top == wbefore.bottom - wbefore.top,
              "NW-08: and the stage's bars hidden, its client and its size as before");
    }
    CHECK(hw_native_windows_bars_theme() == -1, "NW-09: the bars gone: the stage's theme taken back (%d)",
          hw_native_windows_bars_theme());
}

/* NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST panels as host windows of their own. The test's stage
 * shows the Windows graphics, so the panels' pixels are the stage layout's at their view rectangles; their places,
 * strip, drag, outline, magnetic edges, remembered places and client input are the bridge's own */
static RECT nw10_area(HWND stage)
{
    const PresentLayout *L = present_view_layout();
    RECT a;
    POINT o;
    o.x = 0;
    o.y = 0;
    (void)GetClientRect(stage, &a);
    if (L != NULL && L->w > 0 && L->h > 0) {
        LONG l = L->ox + (LONG)(((int64_t)80 * L->sw + L->w - 1) / L->w);
        LONG t = L->oy + (LONG)(((int64_t)8 * L->sh + L->h - 1) / L->h);
        LONG r = L->ox + L->sw;
        LONG b = L->oy + L->sh;
        a.left = l > a.left ? l : a.left;
        a.top = t > a.top ? t : a.top;
        a.right = r < a.right ? r : a.right;
        a.bottom = b < a.bottom ? b : a.bottom;
    }
    (void)ClientToScreen(stage, &o);
    OffsetRect(&a, o.x, o.y);
    return a;                          /* the play area on the screen */
}

static int nw10_panel(uint32_t which, HwNativeWindow *out)
{
    HwNativeWindow all[PNWIN_MAX];
    int n = hw_native_windows(all, PNWIN_MAX);
    int i;
    for (i = 0; i < n && i < PNWIN_MAX; i++) {
        if (all[i].kind == PNWIN_KIND_PANEL && all[i].serial == which) {
            *out = all[i];
            return 1;
        }
    }
    return 0;
}

/* a press on the strip of panel h at its middle, moved by (dx, dy) screen pixels; released there when `drop`; the
 * pointer's last point (client) */
static POINT nw10_drag(HWND h, LONG dx, LONG dy, int drop)
{
    RECT ext = nw9_ext(h);
    POINT c;
    POINT p;
    POINT down;
    c.x = 0;
    c.y = 0;
    (void)ClientToScreen(h, &c);
    down.x = (ext.left + ext.right) / 2;
    down.y = (ext.top + c.y) / 2;
    (void)SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(down.x, down.y));
    p.x = down.x + dx;
    p.y = down.y + dy;
    (void)ScreenToClient(h, &p);
    (void)SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    if (drop) {
        (void)SendMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM((WORD)(short)p.x, (WORD)(short)p.y));
    }
    return p;
}

static void nw10_panels(PNWinSnap *s, HWND stage)
{
    static const uint32_t pens[PNWIN_PENS] = {0xFFFFFFu, 0x555555u, 0x000000u, 0xAAAAAAu};
    static PNWinSnap saved;
    static PNWinSnap ps;
    const PresentLayout *L = present_view_layout();
    HwNativeWindow m;
    HwNativeWindow st;
    HwNativePanelStats ps0;
    HwNativePanelStats ps1;
    HwNativePanelPlace pl[2];
    HwNativeTitle t;
    HostEvent e;
    RECT area = nw10_area(stage);
    RECT mext;
    RECT sext;
    RECT now;
    int32_t got[4] = {0, 0, 0, 0};
    uint32_t draws = 0u;
    wchar_t text[96];
    saved = *s;
    hw_native_windows_panels_set(NULL);
    memset(&ps, 0, sizeof ps);
    ps.n = 2;
    (void)pnwin_panel_entry(PNWIN_PANEL_MAP, PNWIN_LOOK_WORKBENCH, pens, &ps.e[0]);
    (void)pnwin_panel_entry(PNWIN_PANEL_STATUS, PNWIN_LOOK_WORKBENCH, pens, &ps.e[1]);
    hw_native_windows_panel_stats(&ps0);
    CHECK(hw_native_windows_apply(&ps) == 0 && hw_native_windows(NULL, 0) == 2, "NW-10: the two panels made");
    drain();
    if (L == NULL || !nw10_panel(PNWIN_PANEL_MAP, &m) || !nw10_panel(PNWIN_PANEL_STATUS, &st)) {
        CHECK(0, "NW-10: the panels' host windows");
        *s = saved;
        (void)hw_native_windows_apply(s);
        return;
    }
    hw_native_windows_panel_stats(&ps1);
    {
        LONG_PTR style = GetWindowLongPtrW((HWND)m.hwnd, GWL_STYLE);
        RECT cr;
        (void)GetClientRect((HWND)m.hwnd, &cr);
        CHECK(m.shown && m.visible && st.shown && m.look == PNWIN_LOOK_WORKBENCH && (style & WS_CAPTION) == 0 &&
                  (style & WS_SYSMENU) == 0 && cr.right == m.view.r - m.view.l && cr.bottom == m.view.b - m.view.t &&
                  ps1.renders >= ps0.renders + 2u,
              "NW-10: the panels: shown, the page's look, the compact strip without a close button, the client the "
              "panel's view size, rendered (%ld x %ld; %u renders)",
              (long)cr.right, (long)cr.bottom, (unsigned)(ps1.renders - ps0.renders));
    }
    /* the default places: the World Map's visible frame at the play area's corner, the status panel right below it */
    mext = nw9_ext((HWND)m.hwnd);
    sext = nw9_ext((HWND)st.hwnd);
    CHECK(mext.left == area.left && mext.top == area.top,
          "NW-10: the World Map at the play area's corner (%ld %ld, want %ld %ld)", (long)mext.left, (long)mext.top,
          (long)area.left, (long)area.top);
    CHECK(sext.left == mext.left && sext.top == mext.bottom,
          "NW-10: the status panel right below it (%ld %ld, want %ld %ld)", (long)sext.left, (long)sext.top,
          (long)mext.left, (long)mext.bottom);
    {
        POINT mid;
        POINT c;
        c.x = 0;
        c.y = 0;
        (void)ClientToScreen((HWND)m.hwnd, &c);
        mid.y = (mext.top + c.y) / 2;
        mid.x = mext.right - 3;
        CHECK(SendMessageW((HWND)m.hwnd, WM_NCHITTEST, 0, MAKELPARAM(mid.x, mid.y)) == HTCAPTION &&
                  SendMessageW((HWND)m.hwnd, WM_NCHITTEST, 0, MAKELPARAM((mext.left + mext.right) / 2, mext.top)) ==
                      HTCAPTION,
              "NW-10: the strip is all caption: no close button, no sizing edge");
        CHECK(SendMessageW((HWND)m.hwnd, WM_NCHITTEST, 0, MAKELPARAM(mext.left + 1, mext.bottom - 2)) != HTBOTTOMLEFT &&
                  SendMessageW((HWND)m.hwnd, WM_NCHITTEST, 0, MAKELPARAM(mext.right - 1, mext.bottom - 1)) !=
                      HTBOTTOMRIGHT,
              "NW-10: no sizing corners");
    }
    CHECK(hw_native_windows_title(m.hwnd, &t) == 1 && t.compact && t.text_w > 0 && t.l >= mext.left &&
              t.r <= mext.right,
          "NW-10: the title drawn on the strip (without the page's font here: the system's), centred inside it");
    /* the client's mouse: the stage's at the panel's view pixels */
    {
        int32_t fx = 0;
        int32_t fy = 0;
        drain();
        (void)present_map_point(L, m.view.l + 6, m.view.t + 9, &fx, &fy);
        (void)SendMessageW((HWND)m.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(6, 9));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONDOWN && e.x == fx && e.y == fy,
              "NW-10: a press in the World Map panel: the game's press at that pixel (%d %d, want %d %d)", e.x, e.y,
              (int)fx, (int)fy);
        (void)SendMessageW((HWND)m.hwnd, WM_LBUTTONUP, 0, MAKELPARAM(6, 9));
        CHECK(next_event(&e) && e.type == HOST_EV_LBUTTONUP, "NW-10: and its release");
        if (GetCapture() != NULL) {
            (void)ReleaseCapture();
        }
        drain();
    }
    /* the drag: the outline the visible frame moved; the game sees nothing; the release places the panel there */
    {
        POINT last = nw10_drag((HWND)m.hwnd, 37, 23, 0);
        hw_native_windows_panel_stats(&ps1);
        now = mext;
        OffsetRect(&now, 37, 23);
        CHECK(ps1.drag_on && hw_native_windows_outline(got, &draws) && got[0] == now.left && got[1] == now.top &&
                  got[2] == now.right && got[3] == now.bottom && GetCapture() == (HWND)m.hwnd,
              "NW-10: the drag: the outline is the visible frame moved by 37, 23 (%ld %ld %ld %ld, want %ld %ld %ld %ld)",
              (long)got[0], (long)got[1], (long)got[2], (long)got[3], (long)now.left, (long)now.top, (long)now.right,
              (long)now.bottom);
        CHECK(!next_event(&e), "NW-10: the game gets nothing of a panel's drag");
        (void)SendMessageW((HWND)m.hwnd, WM_LBUTTONUP, 0, MAKELPARAM((WORD)(short)last.x, (WORD)(short)last.y));
    }
    drain();
    hw_native_windows_panel_stats(&ps1);
    mext = nw9_ext((HWND)m.hwnd);
    sext = nw9_ext((HWND)st.hwnd);
    hw_native_windows_panels_get(pl);
    CHECK(!ps1.drag_on && ps1.drops == ps0.drops + 1u && EqualRect(&mext, &now) &&
              !hw_native_windows_outline(got, &draws) && pl[0].set && !pl[1].set && !pl[0].dock_r && !pl[0].dock_b,
          "NW-10: dropped: the World Map exactly on the outline, its place remembered (%ld %ld %ld %ld, the outline "
          "%ld %ld %ld %ld; drops %u, set %d %d, dock %d %d)",
          (long)mext.left, (long)mext.top, (long)mext.right, (long)mext.bottom, (long)now.left, (long)now.top,
          (long)now.right, (long)now.bottom, (unsigned)(ps1.drops - ps0.drops), pl[0].set, pl[1].set, pl[0].dock_r,
          pl[0].dock_b);
    CHECK(sext.top == mext.bottom && sext.left == mext.left,
          "NW-10: the status panel (not moved yet) follows below it (%ld %ld)", (long)sext.left, (long)sext.top);
    /* the magnetic edges: the World Map's left edge 4 pixels from the play area's left: onto it */
    (void)nw10_drag((HWND)m.hwnd, area.left + 4 - mext.left, 0, 0);
    CHECK(hw_native_windows_outline(got, &draws) && got[0] == area.left,
          "NW-10: 4 pixels from the play area's left edge: the outline on it (%ld, want %ld)", (long)got[0],
          (long)area.left);
    (void)ReleaseCapture();            /* the capture lost: the drag cancelled, the panel stays */
    hw_native_windows_panel_stats(&ps1);
    CHECK(!ps1.drag_on && ps1.cancels >= 1u && !hw_native_windows_outline(got, &draws) &&
              EqualRect(&mext, &now),
          "NW-10: the capture lost: cancelled, no outline, the panel where it was");
    /* the status panel dropped 3 pixels above the play area's bottom: snapped, docked to the bottom */
    (void)nw10_drag((HWND)st.hwnd, 0, area.bottom - 3 - sext.bottom, 1);
    drain();
    sext = nw9_ext((HWND)st.hwnd);
    hw_native_windows_panels_get(pl);
    CHECK(pl[1].set && pl[1].dock_b && sext.bottom == area.bottom,
          "NW-10: the status panel on the play area's bottom: docked (%ld, want %ld)", (long)sext.bottom,
          (long)area.bottom);
    /* remembered through a retirement (another graphics style, the map screen left) */
    {
        PNWinSnap none;
        memset(&none, 0, sizeof none);
        (void)hw_native_windows_apply(&none);
        CHECK(hw_native_windows(NULL, 0) == 0, "NW-10: the panels retired");
        (void)hw_native_windows_apply(&ps);
        drain();
        CHECK(nw10_panel(PNWIN_PANEL_MAP, &m) && nw10_panel(PNWIN_PANEL_STATUS, &st) &&
                  EqualRect(&mext, &now) && nw9_ext((HWND)st.hwnd).bottom == area.bottom,
              "NW-10: made again at their remembered places");
        mext = nw9_ext((HWND)m.hwnd);
        CHECK(EqualRect(&mext, &now), "NW-10: the World Map at its place (%ld %ld)", (long)mext.left, (long)mext.top);
    }
    /* the civ64.cfg text, read back */
    CHECK(hw_native_windows_panels_text(text, 96) == 1, "NW-10: the places as civ64.cfg's text (%ls)", text);
    {
        HwNativePanelPlace back[2];
        CHECK(hw_native_windows_panels_parse(text) == 1, "NW-10: read back");
        hw_native_windows_panels_get(back);
        CHECK(memcmp(back, pl, sizeof back) == 0 || (back[0].x == pl[0].x && back[0].y == pl[0].y &&
                                                     back[1].dock_b == pl[1].dock_b && back[1].set == pl[1].set),
              "NW-10: the same places");
        CHECK(hw_native_windows_panels_parse(L"12,x;-") == 0 && hw_native_windows_panels_parse(L"1,2,9;-") == 0 &&
                  hw_native_windows_panels_parse(L"1,2,0") == 0,
              "NW-10: a text not understood: refused, the places kept");
        CHECK(hw_native_windows_panels_parse(L"-;-") == 1 && hw_native_windows_panels_text(text, 96) == 0,
              "NW-10: none set: nothing to remember");
    }
    hw_native_windows_panels_set(NULL);
    *s = saved;
    (void)hw_native_windows_apply(s);
    drain();
}

static void test_native_windows_host(void)
{
    static PNWinSnap s;
    PDisplayAxes start;
    PDisplayAxes in;
    PDisplayAxes eff;
    HwNativeWindowsStats st;
    HwNativeWindow a;
    HwNativeWindow b2;
    HwNativeWindow c;
    HWND stage;
    const PresentLayout *L;
    int was_visible;
    int own = hw_window() == NULL;
    if (own && hw_create_window(1, 0) != 0) {
        CHECK(0, "NW: a stage window");
        return;
    }
    stage = (HWND)hw_window();
    start.style = PDISPLAY_WINDOWED;
    start.subtype = PDISPLAY_WIN31;
    start.menu = 0;
    hw_set_native_windows_dev(0);
    hw_set_display(&start, 0);
    hw_native_windows_reset_stats();
    memset(&s, 0, sizeof s);
    s.n = 1;
    s.e[0] = nw_entry(0x40, 1, PNWIN_CHROME_CAPTION, 100, 60, 400, 300);
    hw_native_windows_stats(&st);
    CHECK(!st.on && hw_native_windows_apply(&s) == -1 && hw_native_windows(NULL, 0) == 0,
          "NW: without the switch the subtype is not in effect and nothing is made");
    start.subtype = PDISPLAY_NATIVE;
    hw_set_display(&start, 0);
#if CIV_OBSERVER
    CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE && eff.subtype == PDISPLAY_NATIVE &&
              hw_native_windows_row() == HW_GW_ROW_READY,
          "NW 06: a remembered native without the switch: in effect (the Options row admits it)");
#else
    CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE && eff.subtype == PDISPLAY_WIN31 &&
              hw_native_windows_row() == HW_GW_ROW_NOT_BUILT,
          "NW 06: no observer: a remembered native is Windows 3.1, the row not in this build");
#endif
    start.subtype = PDISPLAY_WIN31;
    hw_set_display(&start, 0);
#if CIV_OBSERVER
    if (stage == NULL) {
        CHECK(0, "NW: the stage window");
        return;
    }
    was_visible = IsWindowVisible(stage);
    (void)ShowWindow(stage, SW_SHOWNA);
    hw_set_native_windows_dev(1);
    start.subtype = PDISPLAY_WIN31;
    hw_set_display(&start, 0);
    hw_native_windows_stats(&st);
    CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE && eff.subtype == PDISPLAY_NATIVE && st.on,
          "NW: the switch: native windows chosen for the run and in effect");
    L = present_view_layout();
    CHECK(L != NULL, "NW: a view");
    s.n = 2;
    s.e[1] = nw_entry(0x42, 2, PNWIN_CHROME_NONE, 200, 200, 330, 290);
    CHECK(hw_native_windows_apply(&s) == 0 && hw_native_windows(NULL, 0) == 2, "NW: two Win16 windows, two made");
    if (L != NULL && nw_find(0x40, &a) && nw_find(0x42, &b2)) {
        PresentRect v;
        RECT cr;
        POINT o;
        HWND hb = (HWND)b2.hwnd;
        HWND ha = (HWND)a.hwnd;
        LONG_PTR style = GetWindowLongPtrW(ha, GWL_STYLE);
        LONG_PTR ex = GetWindowLongPtrW(ha, GWL_EXSTYLE);
        pnwin_view_rect(L, &s.e[0].body, &v);
        (void)GetClientRect(ha, &cr);
        o.x = 0;
        o.y = 0;
        (void)ClientToScreen(ha, &o);
        {
            POINT so;
            so.x = v.l;
            so.y = v.t;
            (void)ClientToScreen(stage, &so);
            CHECK(a.shown && a.visible && a.view.l == v.l && a.view.t == v.t && a.view.r == v.r && a.view.b == v.b &&
                      cr.right == v.r - v.l && cr.bottom == v.b - v.t && o.x == so.x && o.y == so.y,
                  "NW: the client over the body's view pixels, at the stage's screen place (%ld %ld at %ld %ld, "
                  "want %ld %ld at %ld %ld)",
                  (long)cr.right, (long)cr.bottom, (long)o.x, (long)o.y, (long)(v.r - v.l), (long)(v.b - v.t),
                  (long)so.x, (long)so.y);
        }
        CHECK((style & WS_CAPTION) == WS_CAPTION && (style & WS_THICKFRAME) == 0 && (style & WS_MAXIMIZEBOX) != 0 &&
                  (style & WS_MINIMIZEBOX) != 0 && (style & WS_SYSMENU) != 0 && (ex & WS_EX_NOACTIVATE) != 0 &&
                  (ex & WS_EX_TOOLWINDOW) == 0 &&
                  GetWindow(ha, GW_OWNER) == stage,
              "NW: the map window's host window: a native caption with the Win16 window's boxes, no sizing frame (not "
              "sizable), owned by the stage, never activated");
        {
            /* NW-09b: without the menu and the boxes (as World Map, Status): the compact strip, in place; back */
            PNWinEntry keep = s.e[0];
            HwNativeWindow t;
            HwNativeTitle tt;
            RECT c1;
            RECT c2;
            (void)GetClientRect(ha, &c1);
            s.e[0].has_menu = 0;
            s.e[0].style = 0x80CC0000u;
            (void)hw_native_windows_apply(&s);
            (void)GetClientRect(ha, &c2);
            CHECK(nw_find(0x40, &t) && t.hwnd == a.hwnd && (GetWindowLongPtrW(ha, GWL_STYLE) & WS_CAPTION) == 0 &&
                      (GetWindowLongPtrW(ha, GWL_STYLE) & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) == 0 &&
                      hw_native_windows_title(a.hwnd, &tt) == 1 && tt.compact && tt.title == a.hwnd &&
                      EqualRect(&c1, &c2),
                  "NW-09b: a captioned window without a menu or boxes: the compact strip, the same window, the same "
                  "client (%ld x %ld, was %ld x %ld)", (long)c2.right, (long)c2.bottom, (long)c1.right, (long)c1.bottom);
            s.e[0].style = 0x80CE0000u;   /* and a minimize box: the normal caption with its button */
            (void)hw_native_windows_apply(&s);
            CHECK((GetWindowLongPtrW(ha, GWL_STYLE) & WS_CAPTION) == WS_CAPTION &&
                      (GetWindowLongPtrW(ha, GWL_STYLE) & WS_MINIMIZEBOX) != 0 &&
                      hw_native_windows_title(a.hwnd, &tt) == 1 && !tt.compact,
                  "NW-09b: with a minimize box: the normal caption with that button, its title window again");
            s.e[0] = keep;
            (void)hw_native_windows_apply(&s);
            CHECK((GetWindowLongPtrW(ha, GWL_STYLE) & WS_CAPTION) == WS_CAPTION &&
                      (GetWindowLongPtrW(ha, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) == 0,
                  "NW-09b: the main window again: the normal caption");
        }
        CHECK((GetWindowLongPtrW(hb, GWL_STYLE) & (WS_CAPTION | WS_BORDER | WS_DLGFRAME)) == 0, "NW: a plain popup");
        {
            HWND w = ha;
            int below = 0;
            while ((w = GetWindow(w, GW_HWNDNEXT)) != NULL) {
                below |= w == hb;
            }
            CHECK(below, "NW: w16's order: the first entry above the second");
        }
        {
            POINT mid;
            mid.x = (a.view.l + a.view.r) / 2;
            mid.y = (a.view.t + a.view.b) / 2;
            (void)ClientToScreen(stage, &mid);
            CHECK(SendMessageW(ha, WM_NCHITTEST, 0, MAKELPARAM(mid.x, mid.y)) == HTCLIENT &&
                      SendMessageW(ha, WM_MOUSEACTIVATE, (WPARAM)stage, 0) == MA_NOACTIVATE,
                  "NW 04: the client takes its own mouse, never activated");
        }
        nw_input(L, &s, stage, ha, hb);
        {
            int32_t lx;
            int32_t ly;
            PresentRect av;
            av.l = a.view.l;
            av.t = a.view.t;
            av.r = a.view.r;
            av.b = a.view.b;
            CHECK(pnwin_point(L, &av, 0, 0, &lx, &ly) && lx == 100 && ly == 60,
                  "NW: the inverse point of the client's corner is the body's corner (%d %d)", (int)lx, (int)ly);
        }
        hw_native_windows_stats(&st);
        {
            uint32_t blits = st.blits;
            PresentRect d;
            d.l = a.view.l;
            d.t = a.view.t;
            d.r = a.view.l + 8;
            d.b = a.view.t + 8;
            host_show(d.l, d.t, d.r, d.b, NULL, 0, 0);
            hw_native_windows_stats(&st);
            CHECK(st.blits == blits + 1u, "NW: the picture's damage reaches the host window it meets (%u)",
                  (unsigned)(st.blits - blits));
        }
        /* the same snapshot: kept */
        hw_native_windows_stats(&st);
        {
            uint32_t made = st.created;
            CHECK(hw_native_windows_apply(&s) == 0 && nw_find(0x40, &c) && c.hwnd == a.hwnd, "NW: the same: kept");
            hw_native_windows_stats(&st);
            CHECK(st.created == made, "NW: nothing made again");
        }
        /* a recycled handle: a new identity */
        s.e[1].serial = 7;
        CHECK(hw_native_windows_apply(&s) == 0 && nw_find(0x42, &c) && c.hwnd != b2.hwnd && c.serial == 7 &&
                  !IsWindow(hb),
              "NW: 0x42 freed and given to a new window: the old host window destroyed, a new one");
        /* hidden: kept, not shown */
        s.e[1].shown = 0;
        CHECK(hw_native_windows_apply(&s) == 0 && nw_find(0x42, &c) && !c.shown && !c.visible && IsWindow((HWND)c.hwnd),
              "NW: hidden in w16: the host window hidden, kept");
        /* covered by another window */
        s.e[0].vis_all = 0;
        s.e[0].nvis = 1;
        s.e[0].vis[0] = s.e[0].body;
        s.e[0].vis[0].r = 250;
        CHECK(hw_native_windows_apply(&s) == 0 && nw_find(0x40, &c) && c.ncovered == 1, "NW: a covered part");
        /* gone */
        s.n = 1;
        CHECK(hw_native_windows_apply(&s) == 0 && hw_native_windows(NULL, 0) == 1, "NW: a Win16 window gone: its host "
                                                                                   "window destroyed");
        /* the stage moves: the host windows follow */
        {
            RECT sr;
            RECT before;
            RECT after;
            (void)GetWindowRect(stage, &sr);
            (void)GetWindowRect((HWND)a.hwnd, &before);
            (void)SetWindowPos(stage, NULL, sr.left + 16, sr.top + 8, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            (void)GetWindowRect((HWND)a.hwnd, &after);
            CHECK(after.left == before.left + 16 && after.top == before.top + 8, "NW: the stage moved, they follow");
            (void)SetWindowPos(stage, NULL, sr.left, sr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        nw_menu(&s, stage);                /* NW-14: the native game menu on the owner's host window */
        nw_map(&s, stage);                 /* NW-08: the map window is the stage */
        nw10_panels(&s, stage);            /* NW-10: the Amiga and Atari ST panels */
        /* a failed creation: this sync's candidates rolled back, every one retired, the fallback at the next poll */
        s.n = 3;
        s.e[1] = nw_entry(0x44, 9, PNWIN_CHROME_DIALOG, 300, 300, 360, 340);
        s.e[2] = nw_entry(0x46, 10, PNWIN_CHROME_BORDER, 20, 20, 60, 60);
        hw_native_windows_stats(&st);
        {
            uint32_t made = st.created;
            uint32_t gone = st.destroyed;
            hw_native_windows_fail_next(2);    /* the first new one is made, the second fails */
            CHECK(hw_native_windows_apply(&s) == -1 && hw_native_windows(NULL, 0) == 0 &&
                      hw_native_windows_failure() == HW_GW_FAIL_CREATE,
                  "NW: a host window that cannot be made: every one retired, the reason kept");
            hw_native_windows_stats(&st);
            CHECK(st.created == made + 1u && st.destroyed == gone + 2u && st.failures >= 1u,
                  "NW: the candidate made in that sync destroyed with the one before (%u made, %u destroyed)",
                  (unsigned)(st.created - made), (unsigned)(st.destroyed - gone));
        }
        drain();
        CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE && eff.subtype == PDISPLAY_WIN31,
              "NW: at the next poll Simulated Windows 3.1 in effect, OS native windows still chosen");
        CHECK(hw_native_windows_apply(&s) == -1, "NW: and nothing is made any more");
        CHECK(hw_native_windows_row() == HW_GW_ROW_FELL_BACK, "NW 06: the Options row: could not open");
        start.subtype = PDISPLAY_NATIVE;
        hw_set_display(&start, 0);
        CHECK(hw_display(&in, &eff) == 0 && eff.subtype == PDISPLAY_WIN31,
              "NW 06: a new start of the display in this run does not readmit it by itself");
        /* the player chooses OS native again: a retry */
        hw_native_windows_stats(&st);
        {
            uint32_t tries = st.retries;
            CHECK(hw_native_windows_choose() == 1 && hw_display(&in, &eff) == 0 && eff.subtype == PDISPLAY_NATIVE &&
                      hw_native_windows_row() == HW_GW_ROW_READY && hw_native_windows_failure() == HW_GW_FAIL_NONE,
                  "NW 06: chosen again after the fallback: in effect, the row ready");
            hw_native_windows_stats(&st);
            CHECK(st.retries == tries + 1u, "NW 06: counted as a retry");
        }
        s.n = 1;
        CHECK(hw_native_windows_apply(&s) == 0 && hw_native_windows(NULL, 0) == 1, "NW: the retry: made");
        s.overflow = 1;
        CHECK(hw_native_windows_apply(&s) == -1 && hw_native_windows(NULL, 0) == 0 &&
                  hw_native_windows_failure() == HW_GW_FAIL_OVERFLOW,
              "NW: more Win16 windows than kept: refused, retired");
        s.overflow = 0;
        drain();
        CHECK(hw_native_windows_choose() == 1 && hw_native_windows_apply(&s) == 0 && hw_native_windows(NULL, 0) == 1,
              "NW: chosen again: made again");
        /* the Options row's choice while Windows 3.1 is chosen: Windowed with OS native windows, remembered */
        start.subtype = PDISPLAY_WIN31;
        hw_set_display(&start, 0);
        g_nw_subtype = -1;
        hw_set_subtype_hook(nw_subtype_hook);
        CHECK(hw_native_windows_choose() == 1 && hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE &&
                  eff.subtype == PDISPLAY_NATIVE && g_nw_subtype == PDISPLAY_NATIVE,
              "NW 06: the Options row from Windows 3.1: chosen, in effect, the subtype hook told (remembered)");
        hw_set_subtype_hook(NULL);
    }
    hw_set_native_windows_dev(0);
    start.subtype = PDISPLAY_WIN31;
    hw_set_display(&start, 0);
    CHECK(hw_native_windows(NULL, 0) == 0, "NW: Windows 3.1 at the start: the host windows retired");
    if (!was_visible) {
        (void)ShowWindow(stage, SW_HIDE);
    }
#else
    (void)stage;
    (void)L;
    (void)was_visible;
    (void)a;
    (void)b2;
    (void)c;
    hw_set_native_windows_dev(1);
    start.subtype = PDISPLAY_NATIVE;
    hw_set_display(&start, 0);
    CHECK(hw_display(NULL, &eff) == 0 && eff.subtype == PDISPLAY_WIN31,
          "NW: without the observer the switch admits nothing (Windows 3.1)");
    hw_set_native_windows_dev(0);
#endif
    hw_set_native_windows_dev(-1);
    start.subtype = PDISPLAY_WIN31;
    hw_set_display(&start, 0);
    if (own) {
        hw_destroy_window();
    }
}

static void test_custom_card(void)
{
    HwCustomHooks h;
    int ready = -1, chosen = -1;
    const wchar_t *st;
    hw_set_custom_hooks(NULL);
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 0 && chosen == 0 && wcscmp(st, L"No mods added") == 0, "no hooks: No mods added (%ls)", st);
    memset(&h, 0, sizeof h);
    h.count = fc_count;
    h.name = fc_name;
    h.selected = fc_selected;
    h.state = fc_state;
    h.cycle = fc_cycle;
    hw_set_custom_hooks(&h);
    g_fc_count = 0;
    g_fc_selected = -1;
    g_fc_state = HW_CUSTOM_CHOSEN;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 0 && chosen == 0 && wcscmp(st, L"No mods added") == 0, "an empty list: No mods added, unmarked");
    g_fc_count = 2;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 0 && chosen == 0 && wcscmp(st, L"No mod chosen") == 0, "nothing selected: No mod chosen");
    g_fc_selected = 5;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 0 && wcscmp(st, L"No mod chosen") == 0, "a selection out of range: No mod chosen");
    g_fc_selected = 1;
    g_fc_state = 0;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 0 && wcscmp(st, L"Modern pack B") == 0, "a live entry: its name (%ls)", st);
    g_fc_state = HW_CUSTOM_CHOSEN | HW_CUSTOM_LIVE;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 1 && wcscmp(st, L"Modern pack B") == 0, "Custom shown: marked, its name");
    g_fc_selected = 0;
    g_fc_state = HW_CUSTOM_RESTART | HW_CUSTOM_MOD_WIN;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 0 && wcscmp(st, L"Restart to use") == 0, "a mod for the next run: Restart to use");
    g_fc_state = HW_CUSTOM_RESTART | HW_CUSTOM_CHOSEN;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 1 && chosen == 1 && wcscmp(st, L"After a restart") == 0, "Custom chosen for the next run: After a restart");
    g_fc_state = HW_CUSTOM_REFUSED | HW_CUSTOM_CHOSEN;
    st = hw_options_custom_card(&ready, &chosen);
    CHECK(ready == 0 && wcscmp(st, L"Mod cannot be used") == 0, "a refused entry: Mod cannot be used, not choosable");
    /* the toggle: the cycle hook first; when it takes the step the host's own cycle does not run */
    (void)present_player_profile(PRESENT_PROFILE_WINDOWS);
    drain();
    g_fc_cycles = 0;
    g_fc_cycle_takes = 1;
    profile_chord();
    CHECK(g_fc_cycles == 1 && present_profile_to_come() == PRESENT_PROFILE_WINDOWS,
          "Ctrl+Shift+Backspace: civ64's cycle takes the step (%d calls)", g_fc_cycles);
    g_fc_cycle_takes = 0;
    profile_chord();
    CHECK(g_fc_cycles == 2, "Ctrl+Shift+Backspace: asked again, the host's cycle when civ64's declines");
    (void)present_player_profile(PRESENT_PROFILE_WINDOWS);
    present_modern_enable(0);
    drain();
    hw_player_profile(PRESENT_PROFILE_TOGGLE);
    CHECK(g_fc_cycles == 3, "hw_player_profile(TOGGLE): the same cycle");
    (void)present_player_profile(PRESENT_PROFILE_WINDOWS);
    present_modern_enable(0);
    drain();
#if CIV_OBSERVER
    /* the Modern card's state from civ64 when given (the pack loaded may be Custom's) */
    h.modern_state = fc_modern;
    hw_set_custom_hooks(&h);
    g_fc_modern = HW_SOURCE_NOT_BUILT;
    (void)hw_options_modern_card(&ready);
    CHECK(ready == 0, "the Modern card: civ64's NOT_BUILT");
    g_fc_modern = HW_SOURCE_READY;
    (void)hw_options_modern_card(&ready);
    CHECK(ready == 1, "the Modern card: civ64's READY");
#else
    (void)fc_modern;
#endif
    hw_set_custom_hooks(NULL);
}

static void test_birth_continue(void)
{
    CHECK(pdos_seq_autocontinue_on() == 0, "the presentation's default: the Birth auto-continue off");
    civ64_present_defaults();
    CHECK(pdos_seq_autocontinue_on() == 1, "civ64's default: the Birth auto-continue on (D4b4)");
    pdos_seq_set_autocontinue(0);
}

/* ---- extension TLD (begin): the game's current picture under the back end's own modal boxes and loops ----------
 * The window menu's opening (WM_INITMENU), the start of a move or size (WM_ENTERSIZEMOVE), the exit warning (in the
 * game) and the profile chord or item (its refusal's box) first show the output w16 has not presented yet
 * (view_current -> w16_present_view, hw_view_flushes): w16 presents a screen, then one pixel changes with its
 * rectangle dirty and no present; after each entry the shown frame has the new pixel, no frame was presented
 * (hw_frames) and the next w16_present still presents (the dirty rectangle kept: the core frame trace unchanged). */
static void tld_pixel(int x, int y, uint8_t v)
{
    W16Rect r;
    w16_screen()[(size_t)y * (size_t)W16_SCREEN_W + (size_t)x] = v;
    r.l = (int16_t)x;
    r.t = (int16_t)y;
    r.r = (int16_t)(x + 1);
    r.b = (int16_t)(y + 1);
    w16_screen_dirty(&r);
}

static int tld_shown(int x, int y, uint8_t v)
{
    const PresentFrame *f = present_shown_frame();
    const uint8_t *c = w16_system_rgb() + 3u * v;
    return f != NULL && f->px != NULL && x < f->w && y < f->h &&
           (f->px[(size_t)y * (size_t)f->w + (size_t)x] & 0xFFFFFFu) ==
               (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]);
}

static void test_tld_view(void)
{
    static const struct {
        UINT msg;
        WPARAM w;
        const char *what;
    } entries[4] = {{WM_INITMENU, 0u, "the window menu's opening (WM_INITMENU)"},
                    {WM_ENTERSIZEMOVE, 0u, "a move or size (WM_ENTERSIZEMOVE)"},
                    {WM_CLOSE, 0u, "the exit warning in the game (WM_CLOSE, Cancel)"},
                    {WM_SYSCOMMAND, 0x1090u, "the profile command (Windows graphics) and the chord's path"}};
    int32_t gw = 0;
    int32_t gh = 0;
    uint32_t flushes;
    uint32_t frames;
    uint32_t asks;
    int i;
    if (hw_window() == NULL) {
        return;
    }
    drain();
    if (hw_exit_state() != HW_IN_GAME) {
        (void)host_game_screen(&gw, &gh);      /* the game: an exit asks (UX1) */
    }
    hw_set_exit_answer(0);
    CHECK(hw_exit_state() == HW_IN_GAME && present_profile_visible() == PRESENT_PROFILE_WINDOWS &&
              W16_SCREEN_W > 5 && W16_SCREEN_H > 5,
          "TLD: in the game, the Windows graphics shown (screen %dx%d)", W16_SCREEN_W, W16_SCREEN_H);
    tld_pixel(5, 5, 0u);
    w16_present(1);                            /* a present: the known state */
    CHECK(tld_shown(5, 5, 0u), "TLD: the presented pixel shown");
    for (i = 0; i < 4; i++) {
        uint8_t v = (uint8_t)(i % 2 == 0 ? 255u : 0u);
        tld_pixel(5, 5, v);                    /* drawn, not presented (the throttle) */
        flushes = hw_view_flushes();
        frames = hw_frames();
        asks = hw_exit_asks();
        CHECK(!tld_shown(5, 5, v), "TLD: before %s the pending pixel is not shown", entries[i].what);
        (void)hw_window_message(entries[i].msg, entries[i].w, 0);
        CHECK(hw_view_flushes() == flushes + 1u && tld_shown(5, 5, v) && hw_frames() == frames &&
                  IsWindow((HWND)hw_window()) && (entries[i].msg != WM_CLOSE || hw_exit_asks() == asks + 1u),
              "TLD: %s shows the pending pixel first, without a present (flushes %u -> %u, frames %u -> %u)",
              entries[i].what, flushes, hw_view_flushes(), frames, hw_frames());
        if (entries[i].msg == WM_ENTERSIZEMOVE) {   /* extension PAU1: the move or size pauses until its end */
            CHECK(hw_paused(), "PAU1: a move or size pauses the game");
            hw_pause_end();
            CHECK(!hw_paused(), "PAU1: its end resumes the game");
        }
        w16_present(1);
        CHECK(hw_frames() == frames + 1u && tld_shown(5, 5, v),
              "TLD: after %s the next present still presents (the dirty rectangle kept)", entries[i].what);
    }
    frames = hw_frames();
    (void)hw_window_message(WM_INITMENU, 0u, 0);
    CHECK(hw_frames() == frames, "TLD: nothing pending: nothing presented");
    drain();
}
/* ---- extension TLD (end) ---------------------------------------------------------------------------------------- */

/* ---- extension WL (docs/ext-WL-record.md): "Windowless play" (HM's Display item; since the Options dialog its
 * Display page's), its command and hooks, the start state, the settings key windowless; the canvas itself is
 * test_wl's ---- */
static int g_wl_calls;
static int g_wl_last = -1;
static void wl_hook(int on)
{
    g_wl_calls++;
    g_wl_last = on;
}

static void test_wl_host(const char *outdir)
{
    static Civ64Cfg a;
    static Civ64Cfg b;
    char dir[1100];
    char file[1200];
    char text[512];
    wchar_t wroot[CIV64_PATH];
    FILE *f;
    size_t got = 0u;
    if (hw_window() == NULL) {
        return;
    }
    drain();
    /* since the Options dialog (2026-10-28) "Windowless play" is its Display page's choice (Windowed / Windowless),
     * no item of a Display submenu: WL's place, separator, mark and enabled state in the window menu are not
     * checked any more; the command 0x1110 remains */
    g_hook_calls = 0;
    g_wl_calls = 0;
    hw_set_settings_hook(hook);
    hw_set_windowless_hook(wl_hook);
    (void)hw_set_windowless(0);
    hw_update_menu();
    CHECK(!present_windowless() && g_wl_calls == 0, "WL: off, no hook");
#if CIV_OBSERVER
    (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
    CHECK(present_windowless() && g_wl_calls == 1 && g_wl_last == 1 && g_hook_calls == 1,
          "WL: the command 0x1110 turns it on: the hook with 1, then the settings hook");
    (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
    CHECK(!present_windowless() && g_wl_calls == 2 && g_wl_last == 0 && g_hook_calls == 2,
          "WL: and off again: the hook with 0");
    CHECK(hw_set_windowless(1) == 1 && present_windowless() && g_wl_calls == 2 && g_hook_calls == 2,
          "WL: hw_set_windowless(1), the start state: on, no hook");
    (void)hw_set_windowless(0);
#else
    (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
    CHECK(!present_windowless() && g_wl_calls == 0,
          "WL: without the observer its command changes nothing (the Options dialog's choice disabled)");
    CHECK(hw_set_windowless(1) == 0 && !present_windowless(), "WL: without the observer hw_set_windowless(1) refused");
#endif
    /* OPT-DISPLAY-MODEL-01..03 (present/pdisplay.h): the start's axes, a remembered subtype and menu without their
     * adapters, a change waiting while the emulated capture is held and published at the first poll after */
    {
        PDisplayAxes in;
        PDisplayAxes eff;
        PDisplayAxes start;
        start.style = PDISPLAY_WINDOWED;
        start.subtype = PDISPLAY_SYSTEM75;
        start.menu = 0;
        hw_set_display(&start, 0);
        CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_SYSTEM75 && eff.subtype == PDISPLAY_SYSTEM75,
              "SYS75: System 7 chosen at the start is in effect (the skin needs neither the observer nor native "
              "windows)");
        start.subtype = PDISPLAY_NATIVE;
        start.menu = 1;
        g_hook_calls = 0;
        g_wl_calls = 0;
        hw_set_display(&start, PDISPLAY_BAD_STYLE);
        CHECK(hw_display(&in, &eff) == 0 && in.subtype == PDISPLAY_NATIVE && in.menu == 1 &&
                  eff.style == PDISPLAY_WINDOWED && eff.subtype == (CIV_OBSERVER ? PDISPLAY_NATIVE : PDISPLAY_WIN31) &&
                  eff.menu == 1 && hw_display_unknown() == PDISPLAY_BAD_STYLE && !present_windowless() &&
                  g_hook_calls == 0,
              "DM: the start keeps OS native windows as chosen, in effect with the observer (OPT-DISPLAY-NATIVE-WINDOWS-06; "
              "Windows 3.1 without it); the native menu in effect; no hook");
        drain();
        CHECK(!hw_native_menu_shown() && GetMenu((HWND)hw_window()) == NULL,
              "NM: no game window with a menu: no native menu on the window");
        {
            /* FB-1: with the dark theme the bar is drawn dark, through the bar's owner-draw messages as Windows sends
             * them while the window has a menu (their layout: the host's UahMenu, UahDrawMenuItem); with the light
             * theme they go to DefWindowProc, and Windows draws the bar */
            typedef struct {
                HMENU hmenu;
                HDC hdc;
                DWORD flags;
            } TUahMenu;
            typedef struct {
                DRAWITEMSTRUCT dis;
                TUahMenu um;
                int position;
                DWORD item_metrics[8];
                DWORD popup_metrics[5];
            } TUahItem;
            typedef LONG(WINAPI * VersionFn)(OSVERSIONINFOW *);
            HWND hw = (HWND)hw_window();
            HMENU bar = CreateMenu();
            HMENU pop = CreatePopupMenu();
            HDC screen = GetDC(NULL);
            HDC mem = CreateCompatibleDC(screen);
            HBITMAP bm = CreateCompatibleBitmap(screen, 600, 300);
            HGDIOBJ old = SelectObject(mem, bm);
            RECT all = {0, 0, 600, 300};
            RECT item = {10, 200, 110, 230};
            HMODULE nt = GetModuleHandleW(L"ntdll.dll");
            VersionFn ver = nt != NULL ? (VersionFn)(void (*)(void))GetProcAddress(nt, "RtlGetVersion") : NULL;
            OSVERSIONINFOW v;
            MENUBARINFO mb;
            RECT wr;
            TUahMenu um;
            TUahItem it;
            int bx = -1;
            int by = -1;
            int dark_bar;
            int dark_item;
            int lit = 0;
            int light;
            int x;
            int y;
            memset(&v, 0, sizeof v);
            v.dwOSVersionInfoSize = sizeof v;
            (void)AppendMenuW(pop, MF_STRING, 101u, L"&Save");
            (void)AppendMenuW(bar, MF_POPUP, (UINT_PTR)pop, L"&File");
            (void)SetMenu(hw, bar);
            memset(&mb, 0, sizeof mb);
            mb.cbSize = sizeof mb;
            if (GetMenuBarInfo(hw, OBJID_MENU, 0, &mb) && GetWindowRect(hw, &wr)) {
                bx = mb.rcBar.left - wr.left + 200;
                by = mb.rcBar.top - wr.top + 2;
            }
            (void)FillRect(mem, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
            hw_set_theme(1);
            memset(&um, 0, sizeof um);
            um.hmenu = bar;
            um.hdc = mem;
            dark_bar = hw_window_message(0x0091u, 0u, (intptr_t)&um) != 0 && bx >= 0 && bx < 600 && by >= 0 &&
                       by < 300 && GetPixel(mem, bx, by) == RGB(32, 32, 32);
            memset(&it, 0, sizeof it);
            it.dis.itemState = ODS_HOTLIGHT;
            it.dis.rcItem = item;
            it.um = um;
            it.position = 0;
            dark_item = hw_window_message(0x0092u, 0u, (intptr_t)&it) != 0 && GetPixel(mem, 11, 201) == RGB(53, 53, 53);
            for (y = item.top; y < item.bottom; y++) {
                for (x = item.left; x < item.right; x++) {
                    if (GetGValue(GetPixel(mem, x, y)) > 160u) {
                        lit++;                 /* the text's light pixels */
                    }
                }
            }
            if (ver != NULL && ver(&v) == 0 && v.dwMajorVersion >= 10u && v.dwBuildNumber >= 17763u) {
                CHECK(dark_bar && dark_item && lit > 0,
                      "FB-1: dark theme: the native bar drawn in the dark title's colour, a hot item darker grey with "
                      "its text light (%d light pixels)", lit);
            } else {
                CHECK(!dark_bar && !dark_item, "FB-1: before build 17763 the title stays light: Windows draws the bar");
            }
            (void)FillRect(mem, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
            hw_set_theme(0);
            light = hw_window_message(0x0091u, 0u, (intptr_t)&um) == 0 && bx >= 0 && bx < 600 && by >= 0 &&
                    by < 300 && GetPixel(mem, bx, by) == RGB(255, 255, 255);
            CHECK(light, "FB-1: light theme: the bar's messages to DefWindowProc, nothing drawn by civ64");
            hw_set_theme(-1);
            (void)SetMenu(hw, NULL);
            (void)DestroyMenu(bar);
            (void)SelectObject(mem, old);
            (void)DeleteObject(bm);
            (void)DeleteDC(mem);
            (void)ReleaseDC(NULL, screen);
            drain();
        }
#if CIV_OBSERVER
        (void)w16_SetCapture(0x1234u);
        (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
        CHECK(hw_display(&in, &eff) == 1 && in.style == PDISPLAY_WINDOWLESS && eff.style == PDISPLAY_WINDOWED &&
                  !present_windowless() && g_wl_calls == 1 && g_wl_last == 1 && g_hook_calls == 1 &&
                  hw_display_unknown() == 0 && in.subtype == PDISPLAY_NATIVE,
              "DM: with the capture held Windowless waits: chosen and saved, not shown; the unknown value replaced");
        drain();
        CHECK(hw_display(NULL, NULL) == 1 && !present_windowless(), "DM: still held: the polls leave it waiting");
        w16_ReleaseCapture();
        drain();
        CHECK(hw_display(&in, &eff) == 0 && eff.style == PDISPLAY_WINDOWLESS && present_windowless() &&
                  g_wl_calls == 1 && g_hook_calls == 1,
              "DM: released: the first poll shows it, without a second hook");
        (void)w16_SetCapture(0x1234u);
        (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
        CHECK(hw_display(&in, NULL) == 1 && in.style == PDISPLAY_WINDOWED && present_windowless(),
              "DM: Windowed waits");
        (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
        CHECK(hw_display(&in, NULL) == 0 && in.style == PDISPLAY_WINDOWLESS && g_wl_calls == 3 && g_hook_calls == 3,
              "DM: Windowless again before the release: the waiting change dropped, each choice saved");
        w16_ReleaseCapture();
        drain();
        CHECK(present_windowless() && hw_display(NULL, &eff) == 0 && eff.style == PDISPLAY_WINDOWLESS,
              "DM: and nothing switches after the release");
        CHECK(hw_set_windowless(0) == 1 && hw_display(&in, &eff) == 0 && in.style == PDISPLAY_WINDOWED &&
                  in.subtype == PDISPLAY_NATIVE && !present_windowless() && g_wl_calls == 3,
              "DM: hw_set_windowless(0), the start for the style alone: the subtype kept, no hook");
#else
        (void)hw_window_message(WM_SYSCOMMAND, 0x1110u, 0);
        start.style = PDISPLAY_WINDOWLESS;
        hw_set_display(&start, 0);
        CHECK(hw_display(&in, &eff) == 0 && in.style == PDISPLAY_WINDOWLESS && eff.style == PDISPLAY_WINDOWED &&
                  !present_windowless() && g_wl_calls == 0,
              "DM: without the observer a remembered Windowless is kept as chosen, Windowed in effect");
        start.style = PDISPLAY_WINDOWED;
        hw_set_display(&start, 0);
#endif
        start.subtype = PDISPLAY_WIN31;
        start.menu = 0;
        hw_set_display(&start, 0);
    }
    hw_set_windowless_hook(NULL);
    hw_set_settings_hook(NULL);
    /* the settings key windowless */
    snprintf(dir, sizeof dir, "%s\\wl", outdir);
    (void)_mkdir(dir);
    snprintf(file, sizeof file, "%s\\civ64.cfg", dir);
    (void)remove(file);
    (void)MultiByteToWideChar(CP_ACP, 0, dir, -1, wroot, CIV64_PATH);
    civ64_cfg_load(&a, wroot);
    CHECK(civ64_cfg_windowless(&a) == -1, "WL settings: no windowless key: absent (off applies)");
    CHECK(civ64_cfg_set_windowless(&a, 1) == 0 && civ64_cfg_windowless(&a) == 1 && civ64_cfg_save(&a) == 0,
          "WL settings: windowless 1 set and saved");
    memset(text, 0, sizeof text);
    f = fopen(file, "rb");
    if (f != NULL) {
        got = fread(text, 1u, sizeof text - 1u, f);
        (void)fclose(f);
    }
    CHECK(got > 0u && strstr(text, "windowless=1") != NULL, "WL settings: the file holds windowless=1");
    civ64_cfg_load(&b, wroot);
    CHECK(civ64_cfg_windowless(&b) == 1, "WL settings: read back: 1");
    CHECK(civ64_cfg_set_windowless(&b, 0) == 0 && civ64_cfg_windowless(&b) == 0, "WL settings: 0");
    (void)civ64_cfg_set(&b, "windowless", L"yes");
    CHECK(civ64_cfg_windowless(&b) == -1, "WL settings: an invalid value reads as absent");
    (void)remove(file);
}

/* ---- extension PAU1 (docs/ext-PAU1-record.md): the host pause.  The window menu's loop (simulated: its
 * WM_ENTERMENULOOP .. WM_EXITMENULOOP, as Windows sends them) stops the host clock the game follows and leaves the
 * span out afterwards; waits return at once meanwhile; pauses nest; a playing sound pauses and resumes; the WAV
 * reader of the pausable sound ---- */
static uint32_t pau1_le32(uint8_t *b, uint32_t at, uint32_t v)
{
    b[at] = (uint8_t)v;
    b[at + 1u] = (uint8_t)(v >> 8);
    b[at + 2u] = (uint8_t)(v >> 16);
    b[at + 3u] = (uint8_t)(v >> 24);
    return at + 4u;
}

/* a RIFF WAVE file: 16-bit mono PCM at 8000 Hz, `ms` milliseconds of silence, with an odd-sized "LIST" chunk (one pad
 * byte) between "fmt " and "data"; its size */
static uint32_t pau1_wav(uint8_t *b, uint32_t cap, uint32_t ms)
{
    uint32_t data = 16u * ms;                  /* 8000 samples/s, 2 bytes each */
    uint32_t n = 12u + 24u + 8u + 3u + 1u + 8u + data;
    uint32_t at = 0u;
    if (n > cap) {
        return 0u;
    }
    memset(b, 0, n);
    memcpy(b, "RIFF", 4);
    at = pau1_le32(b, 4u, n - 8u);
    memcpy(b + at, "WAVE", 4);
    at += 4u;
    memcpy(b + at, "fmt ", 4);
    at = pau1_le32(b, at + 4u, 16u);
    b[at] = 1u;                                /* WAVE_FORMAT_PCM */
    b[at + 2u] = 1u;                           /* mono */
    (void)pau1_le32(b, at + 4u, 8000u);
    (void)pau1_le32(b, at + 8u, 16000u);
    b[at + 12u] = 2u;                          /* block align */
    b[at + 14u] = 16u;                         /* bits */
    at += 16u;
    memcpy(b + at, "LIST", 4);
    at = pau1_le32(b, at + 4u, 3u) + 4u;       /* 3 bytes and the pad */
    memcpy(b + at, "data", 4);
    (void)pau1_le32(b, at + 4u, data);
    return n;
}

static void test_pau1_host(void)
{
    static uint8_t wav[16384 + 64];
    uint32_t p0 = hw_pauses();
    uint64_t span0 = hw_paused_us();
    uint64_t a;
    uint64_t c;
    ULONGLONG t0;
    uint32_t fo = 0u;
    uint32_t fl = 0u;
    uint32_t dof = 0u;
    uint32_t dl = 0u;
    uint32_t n;
    int played;
    CHECK(!hw_paused(), "PAU1: no pause at first");
    (void)hw_window_message(WM_ENTERMENULOOP, TRUE, 0);
    CHECK(hw_paused() && hw_pauses() == p0 + 1u, "PAU1: the window menu's loop pauses the game");
    a = host_now_us();
    Sleep(120u);
    CHECK(host_now_us() == a, "PAU1: the host clock the game follows stands still while the menu is open");
    t0 = GetTickCount64();
    host_sleep_until_us(a + 1000000u);
    CHECK(GetTickCount64() - t0 < 200u, "PAU1: a wait returns at once while paused (%llu ms)",
          (unsigned long long)(GetTickCount64() - t0));
    hw_pause_begin();                          /* a box opened from the menu: nested */
    hw_pause_end();
    CHECK(hw_paused() && hw_pauses() == p0 + 1u, "PAU1: a nested pause leaves the outer one in place");
    (void)hw_window_message(WM_EXITMENULOOP, TRUE, 0);
    c = host_now_us();
    CHECK(!hw_paused() && hw_paused_us() - span0 >= 100000u,
          "PAU1: the menu's end resumes; the paused span (%llu us) is counted",
          (unsigned long long)(hw_paused_us() - span0));
    CHECK(c >= a && c - a < 60000u, "PAU1: the host clock goes on from where it stood, without the span (%llu us)",
          (unsigned long long)(c - a));
    hw_pause_end();                            /* unpaired: ignored */
    Sleep(20u);
    CHECK(!hw_paused() && host_now_us() - c >= 15000u, "PAU1: after the pause the clock runs again");
    /* the WAV reader */
    n = pau1_wav(wav, sizeof wav, 1000u);
    CHECK(n == 16056u && hw_wav_parse(wav, n, &fo, &fl, &dof, &dl) == 0 && fo == 20u && fl == 16u && dof == 56u &&
              dl == 16000u,
          "PAU1: a WAV's fmt (%u, %u) and data (%u, %u) chunks, past an odd chunk and its pad", fo, fl, dof, dl);
    CHECK(hw_wav_parse(wav, n - 1000u, &fo, &fl, &dof, &dl) == 0 && dl == 15000u,
          "PAU1: a short data chunk plays what is there (%u)", dl);
    wav[0] = 'X';
    CHECK(hw_wav_parse(wav, n, &fo, &fl, &dof, &dl) == -1, "PAU1: not RIFF: refused");
    wav[0] = 'R';
    wav[16] = 8u;                              /* fmt length 8 < 16 */
    CHECK(hw_wav_parse(wav, n, &fo, &fl, &dof, &dl) == -1, "PAU1: a short fmt chunk: refused");
    wav[16] = 16u;
    CHECK(hw_wav_parse(wav, 40u, &fo, &fl, &dof, &dl) == -1, "PAU1: no data chunk: refused");
    /* the sound: one second of silence through waveOut, paused by the menu's loop and resumed (no audio device: the
     * sound is not played and the pause has nothing to hold) */
    n = pau1_wav(wav, sizeof wav, 1000u);
    played = hw_sound_test(wav, n);
    {
        uint32_t s0 = hw_sound_pauses();
        int held;
        (void)hw_window_message(WM_ENTERMENULOOP, TRUE, 0);
        held = hw_sound_paused() && hw_sound_pauses() == s0 + 1u;
        (void)hw_window_message(WM_EXITMENULOOP, TRUE, 0);
        CHECK(!played || (held && !hw_sound_paused()),
              "PAU1: the playing sound pauses with the menu and resumes after it (played %d)", played);
        if (!played) {
            printf("note: no waveOut device: the sound's pause not exercised\n");
        }
    }
    hw_sound_stop();
    CHECK(!hw_sound_paused() && !hw_paused(), "PAU1: the sound stopped, no pause left");
}

/* FORUM-63 (state63): the Save States' part of the back end: the slot files' names and folder, the shortcuts, the
 * system menu's two submenus and their commands, the file chooser's answer.  civ64's own part is test_locate's. */
static int g_st_cmds[8];
static int g_st_ncmd;
static int g_st_choose;                        /* the chooser hook's answer */
static int g_st_chooses;

static void st_command(int load, int slot)
{
    if (g_st_ncmd < 8) {
        g_st_cmds[g_st_ncmd++] = load ? -slot : slot;
    }
}

static int st_label(int slot, wchar_t *out, int max)
{
    out[0] = L'\0';
    if (slot == 2) {
        (void)wcsncpy_s(out, (size_t)max, L"Romans, Caesar, 3540 BC, saved 2026-11-16 21:05", _TRUNCATE);
        return 1;
    }
    if (slot == 4) {
        (void)wcsncpy_s(out, (size_t)max, L"not a saved game", _TRUNCATE);
    }
    return 0;
}

static int st_chooser(int save, char name[13])
{
    (void)save;
    g_st_chooses++;
    if (g_st_choose > 0) {
        strcpy(name, "STATE0.SAV");
    }
    return g_st_choose;
}

static void test_state_host(const char *outdir)
{
    static const HwStateHooks hooks = {st_command, st_label, st_chooser, NULL};
    HMENU m = GetSystemMenu((HWND)hw_window(), FALSE);
    HMENU sv = NULL;
    HMENU ld = NULL;
    wchar_t s[160];
    wchar_t wdir[1024];
    wchar_t p[1024];
    wchar_t want[1100];
    char dir[1024];
    char name[13];
    HostEvent e;
    int i;
    int n;
    int fid;
    CHECK(hw_state_slot("STATE0.SAV") == 0 && hw_state_slot("STATE5.SAV") == 5 && hw_state_slot("state3.sav") == 3 &&
              hw_state_slot("STATE2") == 2 && hw_state_slot("STATE4.MAP") == 4,
          "Save States: the slot files' names, the save in progress 0, any case, any extension");
    CHECK(hw_state_slot("STATE6.SAV") == -1 && hw_state_slot("STATE.SAV") == -1 && hw_state_slot("STATE12.SAV") == -1 &&
              hw_state_slot("ASTATE1.SAV") == -1 && hw_state_slot("STATES.SAV") == -1 &&
              hw_state_slot("CIVIL0.SAV") == -1 && hw_state_slot("") == -1 && hw_state_slot(NULL) == -1 &&
              hw_state_slot("STATE1\\X.SAV") == -1,
          "Save States: every other name is the player's own");
    CHECK(hw_state_shortcut(VK_F1, 1, 0) == 1 && hw_state_shortcut(VK_F5, 1, 0) == 5 &&
              hw_state_shortcut(VK_F1, 1, 1) == -1 && hw_state_shortcut(VK_F5, 1, 1) == -5,
          "Save States: Ctrl+F1..F5 save, Ctrl+Shift+F1..F5 load");
    CHECK(hw_state_shortcut(VK_F1, 0, 0) == 0 && hw_state_shortcut(VK_F3, 0, 1) == 0 &&
              hw_state_shortcut(VK_F6, 1, 0) == 0 && hw_state_shortcut(VK_F10, 1, 1) == 0 &&
              hw_state_shortcut('S', 1, 0) == 0,
          "Save States: the function keys alone (the DOS advisors') and every other key are not shortcuts");
    /* the files: a slot's name is in the state folder, never in the save folder */
    snprintf(dir, sizeof dir, "%s\\win32-files\\States", outdir);
    (void)_mkdir(dir);
    MultiByteToWideChar(CP_ACP, 0, dir, -1, wdir, 1024);
    CHECK(hw_set_statedir(wdir) == 0 && hw_state_path("STATE3.SAV", p, 1024) == 0, "Save States: the state folder");
    (void)swprintf(want, 1100, L"%ls\\STATE3.SAV", wdir);
    CHECK(_wcsicmp(p, want) == 0, "Save States: a slot's path %ls", p);
    (void)host_file_delete("STATE3.SAV");
    fid = host_file_open("STATE3.SAV", HOST_OPEN_WRITE, 1, 1);
    CHECK(fid >= 0 && host_file_write(fid, "abc", 3u) == 3 && host_file_close(fid) == 0 &&
              GetFileAttributesW(want) != INVALID_FILE_ATTRIBUTES && host_file_exists("STATE3.SAV"),
          "Save States: the game's file calls on a slot's name work in the state folder");
    snprintf(dir, sizeof dir, "%s\\win32-files\\STATE3.SAV", outdir);
    CHECK(GetFileAttributesA(dir) == INVALID_FILE_ATTRIBUTES, "Save States: no slot file in the save folder");
    (void)host_file_delete("STATE3.SAV");
    CHECK(GetFileAttributesW(want) == INVALID_FILE_ATTRIBUTES, "Save States: deleted there");
    /* the menu */
    n = GetMenuItemCount(m);
    for (i = 0; i < n; i++) {
        s[0] = L'\0';
        (void)GetMenuStringW(m, (UINT)i, s, 160, MF_BYPOSITION);
        if (wcscmp(s, L"Sa&ve State") == 0) {
            sv = GetSubMenu(m, i);
        } else if (wcscmp(s, L"&Load State") == 0) {
            ld = GetSubMenu(m, i);
        }
    }
    CHECK(sv != NULL && ld != NULL && GetMenuItemCount(sv) == HW_STATE_SLOTS && GetMenuItemCount(ld) == HW_STATE_SLOTS,
          "Save States: the system menu has Save State and Load State, five slots each");
    if (sv == NULL || ld == NULL) {
        return;
    }
    hw_set_state_hooks(NULL);
    hw_update_menu();
    CHECK((GetMenuState(sv, 0x1250u, MF_BYCOMMAND) & MF_GRAYED) != 0u &&
              (GetMenuState(ld, 0x12A0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
          "Save States: without civ64's part every item is grayed");
    g_st_ncmd = 0;
    (void)hw_window_message(WM_SYSCOMMAND, 0x1250u, 0);
    CHECK(g_st_ncmd == 0, "Save States: and a command does nothing");
    hw_set_state_hooks(&hooks);
    hw_update_menu();
    (void)GetMenuStringW(sv, 0x1260u, s, 160, MF_BYCOMMAND);
    CHECK(wcscmp(s, L"&2   Romans, Caesar, 3540 BC, saved 2026-11-16 21:05\tCtrl+F2") == 0 &&
              (GetMenuState(sv, 0x1260u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
          "Save States: a used slot's Save item: %ls", s);
    (void)GetMenuStringW(ld, 0x12B0u, s, 160, MF_BYCOMMAND);
    CHECK(wcscmp(s, L"&2   Romans, Caesar, 3540 BC, saved 2026-11-16 21:05\tCtrl+Shift+F2") == 0 &&
              (GetMenuState(ld, 0x12B0u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
          "Save States: a used slot's Load item: %ls", s);
    (void)GetMenuStringW(sv, 0x1250u, s, 160, MF_BYCOMMAND);
    CHECK(wcscmp(s, L"&1   empty\tCtrl+F1") == 0 && (GetMenuState(sv, 0x1250u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
          "Save States: an empty slot can be saved to: %ls", s);
    (void)GetMenuStringW(ld, 0x12A0u, s, 160, MF_BYCOMMAND);
    CHECK(wcscmp(s, L"&1   empty\tCtrl+Shift+F1") == 0 && (GetMenuState(ld, 0x12A0u, MF_BYCOMMAND) & MF_GRAYED) != 0u,
          "Save States: an empty slot's Load item is grayed: %ls", s);
    (void)GetMenuStringW(ld, 0x12D0u, s, 160, MF_BYCOMMAND);
    CHECK(wcscmp(s, L"&4   not a saved game\tCtrl+Shift+F4") == 0 &&
              (GetMenuState(ld, 0x12D0u, MF_BYCOMMAND) & MF_GRAYED) != 0u &&
              (GetMenuState(sv, 0x1280u, MF_BYCOMMAND) & MF_GRAYED) == 0u,
          "Save States: a slot whose file is no saved game cannot be loaded, can be saved over: %ls", s);
    /* the commands */
    g_st_ncmd = 0;
    drain();
    for (i = 0; i < HW_STATE_SLOTS; i++) {
        CHECK(hw_window_message(WM_SYSCOMMAND, 0x1250u + 0x10u * (unsigned)i, 0) == 0, "Save States: command taken");
        (void)hw_window_message(WM_SYSCOMMAND, 0x12A0u + 0x10u * (unsigned)i, 0);
    }
    CHECK(g_st_ncmd == 8 && g_st_cmds[0] == 1 && g_st_cmds[1] == -1 && g_st_cmds[2] == 2 && g_st_cmds[3] == -2 &&
              g_st_cmds[6] == 4 && g_st_cmds[7] == -4,
          "Save States: the menu's items are Save State n and Load State n (%d)", g_st_ncmd);
    /* the keys: Ctrl+F2, then Ctrl+Shift+F5; the game gets neither function key nor its release */
    g_st_ncmd = 0;
    drain();
    (void)hw_window_message(WM_KEYDOWN, VK_CONTROL, (intptr_t)(1 | (0x1D << 16)));
    (void)hw_window_message(WM_KEYDOWN, VK_F2, (intptr_t)(1 | (0x3C << 16)));
    (void)hw_window_message(WM_KEYDOWN, VK_F2, (intptr_t)(1 | (0x3C << 16) | (1 << 30)));   /* repeating */
    (void)hw_window_message(WM_KEYUP, VK_F2, (intptr_t)(1 | (0x3C << 16) | (3 << 30)));
    CHECK(g_st_ncmd == 1 && g_st_cmds[0] == 2, "Save States: Ctrl+F2 is Save State 2, once (%d)", g_st_ncmd);
    (void)hw_window_message(WM_KEYDOWN, VK_SHIFT, (intptr_t)(1 | (0x2A << 16)));
    (void)hw_window_message(WM_KEYDOWN, VK_F5, (intptr_t)(1 | (0x3F << 16)));
    (void)hw_window_message(WM_KEYUP, VK_F5, (intptr_t)(1 | (0x3F << 16) | (3 << 30)));
    (void)hw_window_message(WM_KEYUP, VK_SHIFT, (intptr_t)(1 | (0x2A << 16) | (3 << 30)));
    (void)hw_window_message(WM_KEYUP, VK_CONTROL, (intptr_t)(1 | (0x1D << 16) | (3 << 30)));
    CHECK(g_st_ncmd == 2 && g_st_cmds[1] == -5, "Save States: Ctrl+Shift+F5 is Load State 5 (%d)", g_st_ncmd);
    n = 0;
    while (next_event(&e)) {
        n += (e.type == HOST_EV_KEYDOWN || e.type == HOST_EV_KEYUP) && (e.vk == VK_F2 || e.vk == VK_F5);
    }
    CHECK(n == 0, "Save States: the game never sees a shortcut's function key (%d)", n);
    (void)hw_window_message(WM_KEYDOWN, VK_F2, (intptr_t)(1 | (0x3C << 16)));
    (void)hw_window_message(WM_KEYUP, VK_F2, (intptr_t)(1 | (0x3C << 16) | (3 << 30)));
    CHECK(g_st_ncmd == 2, "Save States: F2 alone (Ctrl released) is not a shortcut");
    n = 0;
    while (next_event(&e)) {
        n += e.type == HOST_EV_KEYDOWN && e.vk == VK_F2;
    }
    CHECK(n >= 1, "Save States: F2 alone goes to the game (%d)", n);
    /* the chooser: the hook's name without a dialog; its cancel; the Save's name needs no overwrite question */
    hw_set_quiet(0);
    g_st_choose = 1;
    g_st_chooses = 0;
    strcpy(name, "UNCHANGED");
    CHECK(host_choose_file(1, "Save", "SAV", name) == 1 && strcmp(name, "STATE0.SAV") == 0 && g_st_chooses == 1,
          "Save States: the Save chooser answered by civ64's part: %s", name);
    CHECK(host_confirm_overwrite("STATE0.SAV") == 1, "Save States: and its file is replaced without a question");
    strcpy(name, "UNCHANGED");
    CHECK(host_choose_file(0, "Load", "SAV", name) == 1 && strcmp(name, "STATE0.SAV") == 0,
          "Save States: the Load chooser answered likewise");
    g_st_choose = 0;
    strcpy(name, "UNCHANGED");
    CHECK(host_choose_file(1, "Save", "SAV", name) == 0 && strcmp(name, "UNCHANGED") == 0,
          "Save States: a late request's chooser is cancelled, no dialog");
    hw_set_quiet(1);
    hw_set_state_hooks(NULL);
    (void)hw_set_statedir(NULL);
    hw_update_menu();
    drain();
}

int main(int argc, char **argv)
{
    if (argc == 3 && (strcmp(argv[1], "--fault") == 0 || strcmp(argv[1], "--exit") == 0)) {
        (void)freopen(argv[2], "w", stderr);   /* the child of test_misc */
        hw_set_quiet(1);
        if (strcmp(argv[1], "--fault") == 0) {
            host_fault(3, 0x12D00066u, 0x12200ADAu, "invalid selector");
        }
        host_exit(7);
    }
    if (argc == 3 && strncmp(argv[1], "--close-", 8) == 0) {
        (void)freopen(argv[2], "w", stderr);   /* the children of test_exit (UX1) */
        return child_close(argv[1]);
    }
    if (argc == 3 && strcmp(argv[1], "--hm-loop") == 0) {
        (void)freopen(argv[2], "w", stderr);   /* the child of test_hm (extension HM) */
        return child_hm_loop();
    }
    if (argc < 3) {
        fprintf(stderr, "usage: w32_test_host_win32 <gamedata> <outdir>\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    hw_set_quiet(1);
    test_dirs();
    test_files(argv[2]);
    test_time();
    test_chars();
    test_window();
    test_state_host(argv[2]);                  /* FORUM-63 (state63): the Save States' back end part */
    test_window_s2(argv[2]);
    test_cur1_host();                          /* extension CUR1: the torch over the menus */
    test_window_d3(argv[2]);
    test_ux1_pointer();
    test_window_d3b2();
    test_ux4_keys();                           /* extension UX4 */
    test_ux4_box();                            /* extension UX4 */
    test_ux4b_home();                          /* extension UX4b */
    test_lp(argv[2]);
    test_ux2(argv[2]);                         /* UX2: after test_lp, before the exits */
    test_ux3(argv[2]);                         /* extension UX3 */
    test_hm(argv[2]);                          /* extension HM: the window menu's layout */
    test_wl_host(argv[2]);                     /* extension WL: Display's Windowless play, the settings key */
    test_pau1_host();                          /* extension PAU1: the host pause */
    test_misc(argv[2]);
    test_font();
    test_sync(argv[1]);
    test_start(argv[1], argv[2]);
    test_place_decide();
    test_exit(argv[2]);                        /* UX1; leaves the game state until test_placement */
    test_tld_view();                           /* extension TLD: in test_exit's game state and window */
    test_placement();
    test_ico1_host();                          /* extension ICO1: the title bar's icon after full screen */
    test_mt32_licence(argv[1]);                /* OPT-AUDIO-MT32-03: libmt32emu's licence in the About box */
    test_birth_continue();
    test_modern_card(argv[2]);                 /* MODERN-03c */
    test_custom_card();                        /* CUSTOM-03 */
    test_native_windows_host();                /* OPT-DISPLAY-NATIVE-WINDOWS-02/03 */
    hw_destroy_window();
    printf("test_host_win32: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks,
           g_fail);
    return g_fail ? 1 : 0;
}
