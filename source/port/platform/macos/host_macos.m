/*
 * host_macos.m - the macOS back end (unit MAC1, docs/verify/BRIEF-mac.md): the services of platform/w16/host.h for
 * the macOS civ64 over AppKit, Core Animation and AVFoundation, and host_macos.h's for the program shell.  It is
 * the counterpart of platform/win32/host_win32.c, section by section, and keeps its rules unless a section names
 * a macOS difference; tests/headless/host_headless.c remains the headless twin.
 *
 * Host isolation (prompt 2.1, as the Win32 back end): files only under the data directory (relative 8.3 paths,
 * no "..", no leading separator); fonts read, never installed; sounds of the data directory or the alternative
 * set only; the game's file choice is a box listing the data directory (no system dialog, no recent-items list).
 *
 * Threads (host_macos.h): one.  pump() takes AppKit's events at the game's polls, presents and waits, as the
 * Win32 back end's pump() takes the window's messages; the game never returns to a run loop of its own.
 * Presentation (extension S1): the window's content view is layer-backed; its picture is a 32-bit buffer of the
 * view's size in device pixels (Retina: the backing scale), which present/ draws completely and host_show hands
 * to the layer.  Mouse points map to the same device pixels, so present/'s layout is the Win32 client's.
 * Input: AppKit's key codes become the Windows virtual keys and set-1 scan codes of a US keyboard (key_table;
 * letters and digits take the virtual key of the character the layout gives them, as Windows does), modifier
 * changes become key presses and releases (Option is Alt, Control is Ctrl; Command is the Mac's own and never
 * reaches the game), the characters become Windows-1252; all go through the arrival stage (present/input.h).
 * The window menu's items (Display, Map zoom, Graphics, Audio, About, Full screen) are in the
 * app menu "civ64" (the user's decision of 2026-10-20).  The game's own menus stay the emulated ones in this
 * unit (MAC3 moves them into the menu bar).
 */
#import <AppKit/AppKit.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <IOSurface/IOSurface.h>
#import <QuartzCore/QuartzCore.h>

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../../present/gmod.h"
#include "../../present/input.h"
#include "../../present/map/pmap.h"
#include "../../present/paudio.h"
#include "../../present/pmod.h"              /* MODERN-03c: present_modern_active */
#include "../../present/present.h"
#include "../../present/profile.h"
#include "../../present/pspeed.h"            /* PERF-68: the speed log and the damage check (host_win32.c's wiring) */
#include "../../present/scale.h"
#include "../../present/slots.h"
#include "../../res/zip.h"
#include "../w16/host.h"
#include "../w16/queue.h"
#include "../w16/w16_api.h"
#include "../w16/w16_int.h"
#include "../w16/w16_obs.h"
#include "host_macos.h"

#define HM_MAX_FILES 64
#define HM_EVENTS 1024
#define HM_W 640
#define HM_H 480

static char g_datadir[PATH_MAX];
static int g_files[HM_MAX_FILES];
static uint8_t g_file_state[HM_MAX_FILES];     /* FORUM-63 (state63): the file is a Save State's (hm_state_writing) */
static int g_files_init;
static HostEvent g_ev[HM_EVENTS];
static int g_ev_head, g_ev_tail;
static uint32_t g_ev_lost;
static uint32_t g_dropped;              /* characters without a Windows-1252 code */
static uint16_t g_key_vk[128];          /* by AppKit key code: 1 + the virtual key its press was delivered with */
static int g_quiet;
static char g_dumpdir[PATH_MAX];
static uint32_t g_frames;
static char g_presdir[PATH_MAX];
static uint32_t g_presented;
static uint32_t g_ticks_dumped;
static int g_in_game;                   /* UX1: the game window opened (host_game_screen) */
static int g_host_box;                  /* the back end's modal boxes open now (nested count) */
static void (*g_settings_hook)(void);
static void (*g_profile_hook)(int profile);
static void (*g_zoom_hook)(int level);
static void (*g_wheel_hook)(int on);
static void (*g_aspect_hook)(int four_three);
static void (*g_aspect_play_hook)(int four_three);
static void (*g_crt_hook)(int on);
static void (*g_one_hook)(int on);     /* 1:1: the player's "1:1 Pixels in Gameplay" item (host_win32.c SC_CIV_ONE) */
static void (*g_windowless_hook)(int on);
static void (*g_locate_hook)(void);
static void (*g_amiga_locate_hook)(void);
static void (*g_atari_locate_hook)(void);
static int (*g_dos_present_hook)(void);
static void (*g_alt_hook)(int on);
static void (*g_dos_driver_hook)(int driver);   /* OPT-GFX-EGA-07: the player's DOS driver (host_win32.c's) */
static int (*g_cycle_hook)(void);               /* the switch chord's step taken first (host_win32.c g_custom.cycle) */
static int (*g_edition_hook)(int ed);           /* GAMEDATA-61: an edition's files chosen (mac_locate_edition_choose) */
static void (*g_subtype_hook)(int subtype);     /* OPT-DISPLAY-MODEL-03 */
static void (*g_native_menu_hook)(int on);      /* OPT-DISPLAY-NATIVE-MENU */
static void (*g_popup_hook)(int n);             /* MODERN-47 */
static void (*g_tool_hook)(int n);              /* MODERN-56 */
static int g_wheel_zoom = 1;
/* OPT-DISPLAY-MODEL-01..03 (present/pdisplay.h): the play style, the windowed subtype and the OS native menu, the
 * player's intent and the axes in effect (host_win32.c g_display) */
static PDisplayState g_display;
static int g_display_unknown;                   /* the PDISPLAY_BAD_* keys of the start not yet replaced */
static int g_nm_tracking;                       /* OPT-DISPLAY-NATIVE-MENU: the native menu's pop-up is open */

/* OPT-DISPLAY-NATIVE-MENU: w16 shows the game's menu bars natively (no bar drawn in the window) while the native menu
 * is in effect and the Windows graphics show; the DOS, Amiga and Atari ST graphics draw their own menus from the same
 * model, so then w16 shows its bars again (host_win32.c game_menu_sync's want).  Asked at each pump, applied by w16
 * at the game's next PeekMessage. */
static void native_menu_sync(void)
{
#if CIV_OBSERVER
    w16_native_menu_want(g_display.effective.menu && present_profile_visible() == PRESENT_PROFILE_WINDOWS);
#endif
}

static void pump(void);
static void pump_ex(int force);
static void speed_log_open(void);               /* PERF-68 */
static void exit_request(int request);
static void view_current(void);
static void hm_menu_build(void);

enum { HM_QUIT_SYSCOMMAND = 1, HM_QUIT_ALT_F4 = 2, HM_QUIT_WM_CLOSE = 3 };

/* ---- strings ------------------------------------------------------------------------------------------------- */
static NSString *from_1252(const char *s)
{
    NSString *r = s != NULL ? [[NSString alloc] initWithBytes:s length:strlen(s) encoding:NSWindowsCP1252StringEncoding]
                            : nil;
    return r != nil ? r : @"";
}

static NSString *from_utf8(const char *s)
{
    NSString *r = s != NULL ? [NSString stringWithUTF8String:s] : nil;
    return r != nil ? r : (s != NULL ? from_1252(s) : @"");
}

/* ---- messages, memory and diagnostics ------------------------------------------------------------------------ */
void hm_pause_begin(void);
void hm_pause_end(void);

static int box(NSString *text, NSString *caption, unsigned type)
{
    NSAlert *a = [[NSAlert alloc] init];
    unsigned kind = type & 0xFu;
    unsigned icon = type & 0xF0u;
    NSModalResponse r;
    a.messageText = caption != nil ? caption : @"";
    a.informativeText = text != nil ? text : @"";
    a.alertStyle = icon == HM_MB_ICONHAND ? NSAlertStyleCritical
                   : icon == HM_MB_ICONEXCLAMATION ? NSAlertStyleWarning : NSAlertStyleInformational;
    switch (kind) {
    case HM_MB_OKCANCEL:
        [a addButtonWithTitle:@"OK"];
        [a addButtonWithTitle:@"Cancel"];
        break;
    case HM_MB_YESNO:
        [a addButtonWithTitle:@"Yes"];
        [a addButtonWithTitle:@"No"];
        break;
    case HM_MB_YESNOCANCEL:
        [a addButtonWithTitle:@"Yes"];
        [a addButtonWithTitle:@"No"];
        [a addButtonWithTitle:@"Cancel"];
        break;
    default:
        [a addButtonWithTitle:@"OK"];
        break;
    }
    g_host_box++;                              /* UX1: a close request meanwhile is ignored */
    hm_pause_begin();                          /* PAU1: the back end's box pauses the game */
    [NSApp activateIgnoringOtherApps:YES];
    r = [a runModal];
    hm_pause_end();
    g_host_box--;
    switch (kind) {
    case HM_MB_OKCANCEL:
        return r == NSAlertFirstButtonReturn ? HM_IDOK : HM_IDCANCEL;
    case HM_MB_YESNO:
        return r == NSAlertFirstButtonReturn ? HM_IDYES : HM_IDNO;
    case HM_MB_YESNOCANCEL:
        return r == NSAlertFirstButtonReturn ? HM_IDYES : r == NSAlertSecondButtonReturn ? HM_IDNO : HM_IDCANCEL;
    default:
        return HM_IDOK;
    }
}

int hm_message_box(const char *text, const char *caption, unsigned type)
{
    hm_init_app();
    return box(from_utf8(text), from_utf8(caption), type);
}

void host_message(const char *title, const char *text)
{
    if (g_quiet) {
        fprintf(stderr, "[message] %s: %s\n", title != NULL ? title : "", text != NULL ? text : "");
        return;
    }
    hm_init_app();
    (void)box(from_1252(text), from_1252(title), HM_MB_OK | HM_MB_ICONEXCLAMATION);
}

void *host_alloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (p == NULL) {
        host_message(HOST_CAPTION, "Out of host memory.");
        exit(4);
    }
    return p;
}

void host_free(void *p)
{
    free(p);
}

/* ---- MODERN-18 (host.h): the presentation's worker thread (host_win32.c's twin) ------------------------------- */
static pthread_t g_wk_thread;
static int g_wk_running;
static pthread_mutex_t g_wk_lock = PTHREAD_MUTEX_INITIALIZER;
static void (*g_wk_fn)(void *arg);
static void *g_wk_arg;

static void *wk_main(void *unused)
{
    (void)unused;
    g_wk_fn(g_wk_arg);
    return NULL;
}

/* MODERN-27 (host_worker_urge): the worker's policy, its normal and its below-normal priority, whether urged */
static pthread_mutex_t g_wk_ulock = PTHREAD_MUTEX_INITIALIZER;
static int g_wk_policy;
static int g_wk_prio[2];
static int g_wk_urged;

int host_worker_start(void (*fn)(void *arg), void *arg)
{
    pthread_attr_t at;
    struct sched_param sp;
    int policy = 0;
    if (g_wk_running || fn == NULL) {
        return -1;
    }
    g_wk_fn = fn;
    g_wk_arg = arg;
    if (pthread_attr_init(&at) != 0) {
        return -1;
    }
    if (pthread_create(&g_wk_thread, &at, wk_main, NULL) != 0) {
        pthread_attr_destroy(&at);
        return -1;
    }
    pthread_attr_destroy(&at);
    (void)pthread_mutex_lock(&g_wk_ulock);
    g_wk_urged = 0;
    g_wk_prio[0] = g_wk_prio[1] = -1;
    if (pthread_getschedparam(g_wk_thread, &policy, &sp) == 0) {
        int lo = sched_get_priority_min(policy);
        g_wk_policy = policy;
        g_wk_prio[1] = sp.sched_priority;
        sp.sched_priority = sp.sched_priority > lo ? sp.sched_priority - 1 : lo;   /* below normal */
        g_wk_prio[0] = sp.sched_priority;
        (void)pthread_setschedparam(g_wk_thread, policy, &sp);
    }
    g_wk_running = 1;
    (void)pthread_mutex_unlock(&g_wk_ulock);
    return 0;
}

void host_worker_join(void)
{
    if (g_wk_running) {
        (void)pthread_join(g_wk_thread, NULL);
        (void)pthread_mutex_lock(&g_wk_ulock);   /* MODERN-27: not while host_worker_urge uses it */
        g_wk_running = 0;
        (void)pthread_mutex_unlock(&g_wk_ulock);
    }
}

void host_worker_lock(void)
{
    (void)pthread_mutex_lock(&g_wk_lock);
}

void host_worker_unlock(void)
{
    (void)pthread_mutex_unlock(&g_wk_lock);
}

void host_worker_nap(void)
{
    (void)usleep(1000);
}

/* MODERN-27 (host.h) */
void host_worker_urge(int on)
{
    (void)pthread_mutex_lock(&g_wk_ulock);
    if (g_wk_running && g_wk_urged != (on != 0) && g_wk_prio[on != 0] >= 0) {
        struct sched_param sp;
        memset(&sp, 0, sizeof sp);
        sp.sched_priority = g_wk_prio[on != 0];
        g_wk_urged = on != 0;
        (void)pthread_setschedparam(g_wk_thread, g_wk_policy, &sp);
    }
    (void)pthread_mutex_unlock(&g_wk_ulock);
}

/* MODERN-24/26/27/44 (host.h): the compose's thread pool, the twin of host_par.inc (macOS 1.3) */
#include "host_par_posix.inc"

/* MOD-02 (present/gmod.h, docs/graphics-mods-record.md; the twin of the Win32 back end's memory files): the merged
 * CivData files of the active graphics mod, read only from memory; g_files[i] HM_MEM_FD marks one */
#define HM_MEM_FD (-2)
static uint8_t *g_mem[HM_MAX_FILES];           /* malloc */
static uint32_t g_mem_size[HM_MAX_FILES];
static uint32_t g_mem_pos[HM_MAX_FILES];

static void close_files(void)
{
    int i;
    for (i = 0; g_files_init && i < HM_MAX_FILES; i++) {
        if (g_files[i] >= 0) {
            close(g_files[i]);
            g_files[i] = -1;
        } else if (g_files[i] == HM_MEM_FD) {
            free(g_mem[i]);
            g_mem[i] = NULL;
            g_files[i] = -1;
        }
    }
}

void host_fault(int kind, uint32_t address, uint32_t site, const char *what)
{
    char msg[512];
    snprintf(msg, sizeof msg,
             "General protection fault (kind %d) at %04X:%04X in statement %04X:%04X: %s\n\n"
             "civ64 stops here, as the original program would have been stopped.",
             kind, (unsigned)(address >> 16), (unsigned)(address & 0xFFFFu), (unsigned)(site >> 16),
             (unsigned)(site & 0xFFFFu), what != NULL ? what : "");
    host_message(HOST_CAPTION, msg);
    present_diag_log();                        /* draft A 5.3: the debug log */
    close_files();
    exit(3);
}

static NSWindow *g_win;
static void stream_stop(void);

void host_exit(int code)
{
    if (g_win != nil && g_settings_hook != NULL) {
        g_settings_hook();                     /* F111: the placement at the game's end too */
    }
    present_diag_log();
    stream_stop();                             /* OPT-AUDIO-IBM-04: the queue stopped, its thread ended */
    close_files();
    exit(code);
}

void host_log(const char *msg)
{
    fprintf(stderr, "%s\n", msg != NULL ? msg : "");
}

void host_coverage(uint32_t addr, const char *name)
{
    (void)addr;
    (void)name;
}

/* ---- files of the data directory ----------------------------------------------------------------------------- */
static void files_init(void)
{
    int i;
    if (!g_files_init) {
        for (i = 0; i < HM_MAX_FILES; i++) {
            g_files[i] = -1;
        }
        g_files_init = 1;
    }
}

int hm_set_datadir(const char *dir)
{
    size_t n = strlen(dir);
    if (n == 0u || n >= sizeof g_datadir - 16u) {
        return -1;
    }
    memcpy(g_datadir, dir, n + 1u);
    while (n > 1u && g_datadir[n - 1u] == '/') {
        g_datadir[--n] = '\0';
    }
    files_init();
    return 0;
}

int hm_refused_dir(const char *dir)
{
    static const char tail[] = "/original/civwin";
    char buf[PATH_MAX];
    size_t n = strlen(dir);
    size_t t = sizeof tail - 1u;
    size_t i;
    if (n >= sizeof buf) {
        return 1;
    }
    for (i = 0; i <= n; i++) {
        buf[i] = dir[i] == '\\' ? '/' : dir[i];
    }
    while (n > 0u && buf[n - 1u] == '/') {
        buf[--n] = '\0';
    }
    return n >= t && strcasecmp(buf + n - t, tail) == 0;
}

/* a DOS device name as the whole first part of a name component (CON, PRN, AUX, NUL, COM1..9, LPT1..9): refused
 * as on Windows (phase 8 audit A6), so that a save name behaves the same on both hosts */
static int is_device_name(const char *c, size_t len)
{
    static const char *const names[] = {"CON", "PRN", "AUX", "NUL"};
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

static int valid_relpath(const char *rel)
{
    size_t i;
    size_t n = strlen(rel);
    size_t start = 0u;
    if (n == 0u || n > 127u || rel[0] == '\\' || rel[0] == '/') {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)rel[i];
        if (c < 0x20u || c >= 0x7Fu || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
            c == '|') {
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

int hm_find_name(const char *dir, const char *name, int want_dir, char *out, size_t n)
{
    DIR *d;
    struct dirent *e;
    char best[256];
    int found = 0;
    size_t la = strlen(dir);
    while (la > 1u && dir[la - 1u] == '/') {
        la--;
    }
    {
        char path[PATH_MAX];
        if (la >= sizeof path) {
            return 0;
        }
        memcpy(path, dir, la);
        path[la] = '\0';
        d = opendir(path);
    }
    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        char p[PATH_MAX];
        struct stat st;
        int isd;
        if (strcasecmp(e->d_name, name) != 0) {
            continue;
        }
        if ((size_t)snprintf(p, sizeof p, "%.*s/%s", (int)la, dir, e->d_name) >= sizeof p || stat(p, &st) != 0) {
            continue;
        }
        isd = S_ISDIR(st.st_mode) ? 1 : 0;
        if (isd == (want_dir != 0) && (!found || strcmp(e->d_name, best) < 0)) {
            snprintf(best, sizeof best, "%s", e->d_name);
            found = 1;
        }
    }
    closedir(d);
    if (!found || (size_t)snprintf(out, n, "%.*s/%s", (int)la, dir, best) >= n) {
        return 0;
    }
    return 1;
}

/* ---- FORUM-63 (state63; host_macos.h "Save States"): the state folder and its files' names (host_win32.c) ---- */
static HmStateHooks g_state;                   /* civ64's hooks (all NULL: none) */
static char g_statedir[PATH_MAX];              /* <the data directory>/States ("": none) */
static int g_state_quiet;                      /* a restore in progress: no sound, its waits not sat out */
static uint16_t g_state_code;                  /* a shortcut's key (AppKit code + 1), down: its repeats and release */
static int g_state_hidden;                     /* the window was made hidden (hm_state_reveal shows it) */
static int g_state_full;                       /* and full screen was asked for it */

int hm_state_slot(const char *rel)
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
    return rel[5] >= '0' && rel[5] <= '0' + HM_STATE_SLOTS && (rel[6] == '.' || rel[6] == '\0') &&
           strpbrk(rel + 6, "\\/") == NULL ? rel[5] - '0' : -1;
}

int hm_set_statedir(const char *dir)
{
    size_t n = dir != NULL ? strlen(dir) : 0u;
    if (n >= sizeof g_statedir - 16u) {
        return -1;
    }
    memcpy(g_statedir, n > 0u ? dir : "", n + 1u);
    return 0;
}

/* The full path of a relative 8.3 path of the data directory, its components found ignoring ASCII case as the
 * case-insensitive Windows file system finds them (a component not present keeps the game's spelling, so that a
 * new file is created as the game names it): 0, or -1. */
static int path_of(const char *rel, char *out, size_t n)
{
    char comp[128];
    size_t at;
    size_t i = 0u;
    if (g_datadir[0] == '\0' || !valid_relpath(rel)) {
        return -1;
    }
    if (g_statedir[0] != '\0' && hm_state_slot(rel) >= 0) {
        /* FORUM-63 (state63): a Save State's file lives in the state folder, never among the player's saves */
        char u[16];
        size_t k;
        for (k = 0u; rel[k] != '\0' && k + 1u < sizeof u; k++) {
            u[k] = (char)((rel[k] >= 'a' && rel[k] <= 'z') ? rel[k] - 32 : rel[k]);
        }
        u[k] = '\0';
        return (size_t)snprintf(out, n, "%s/%s", g_statedir, u) < n ? 0 : -1;
    }
    at = (size_t)snprintf(out, n, "%s", g_datadir);
    if (at >= n) {
        return -1;
    }
    while (rel[i] != '\0') {
        size_t k = 0u;
        char found[PATH_MAX];
        while (rel[i] != '\0' && rel[i] != '\\' && rel[i] != '/' && k + 1u < sizeof comp) {
            comp[k++] = rel[i++];
        }
        comp[k] = '\0';
        if (rel[i] == '\\' || rel[i] == '/') {
            i++;
        }
        if (k == 0u) {
            continue;
        }
        out[at] = '\0';
        if (hm_find_name(out, comp, 0, found, sizeof found) || hm_find_name(out, comp, 1, found, sizeof found)) {
            if (strlen(found) >= n) {
                return -1;
            }
            strcpy(out, found);
            at = strlen(out);
        } else {
            if (at + 1u + k + 1u > n) {
                return -1;
            }
            out[at++] = '/';
            memcpy(out + at, comp, k + 1u);
            at += k;
        }
    }
    return 0;
}

static int fd_of(int fid)
{
    return (g_files_init && fid >= 0 && fid < HM_MAX_FILES) ? g_files[fid] : -1;
}

static int mem_of(int fid)
{
    return fd_of(fid) == HM_MEM_FD ? fid : -1;
}

static int data_read_plain(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);

int host_file_open(const char *relpath, int mode, int create, int truncate)
{
    char p[PATH_MAX];
    int flags = mode == HOST_OPEN_READ ? O_RDONLY : mode == HOST_OPEN_WRITE ? O_WRONLY : O_RDWR;
    int i;
    int fd;
    int k;
    files_init();
    if (path_of(relpath, p, sizeof p) != 0) {
        return -1;
    }
    for (i = 0; i < HM_MAX_FILES && g_files[i] != -1; i++) {
    }
    if (i == HM_MAX_FILES) {
        return -1;
    }
    if (mode == HOST_OPEN_READ && !create && !truncate && (k = gmod_rsc_index(relpath)) >= 0) {
        /* MOD-02: civdataN.rsc of the active graphics mod, merged with the original found as host_data_read finds
         * it, read only from memory; the original's own path otherwise */
        uint8_t *img = NULL;
        uint32_t n = 0u;
        if (gmod_rsc_read(k, relpath, data_read_plain, &img, &n)) {
            g_mem[i] = (uint8_t *)malloc(n);
            if (g_mem[i] != NULL) {
                memcpy(g_mem[i], img, n);
            }
            host_free(img);
            if (g_mem[i] == NULL) {
                return -1;
            }
            g_mem_size[i] = n;
            g_mem_pos[i] = 0u;
            g_files[i] = HM_MEM_FD;
            return i;
        }
    }
    if (create) {
        flags |= O_CREAT;
    }
    if (truncate) {
        flags |= O_TRUNC;
    }
    fd = open(p, flags, 0644);
    if (fd < 0) {
        return -1;
    }
    {
        struct stat st;
        if (fstat(fd, &st) != 0 || S_ISDIR(st.st_mode)) {
            close(fd);
            return -1;
        }
    }
    g_files[i] = fd;
    g_file_state[i] = (uint8_t)(g_statedir[0] != '\0' && hm_state_slot(relpath) >= 0);
    return i;
}

/* FORUM-63 (state63): 1 while the game has a Save State's file open (Windows: its exclusive open fails then) */
int hm_state_writing(void)
{
    int i;
    for (i = 0; g_files_init && i < HM_MAX_FILES; i++) {
        if (g_files[i] >= 0 && g_file_state[i]) {
            return 1;
        }
    }
    return 0;
}

int32_t host_file_read(int fid, void *buf, uint32_t n)
{
    int fd = fd_of(fid);
    int m = mem_of(fid);
    ssize_t r;
    if (m >= 0) {
        uint32_t k = g_mem_pos[m] < g_mem_size[m] ? g_mem_size[m] - g_mem_pos[m] : 0u;
        k = k < n ? k : n;
        if (k > 0u) {
            memcpy(buf, g_mem[m] + g_mem_pos[m], k);
        }
        g_mem_pos[m] += k;
        return (int32_t)k;
    }
    if (fd < 0) {
        return -1;
    }
    r = read(fd, buf, n);
    return r < 0 ? -1 : (int32_t)r;
}

int32_t host_file_write(int fid, const void *buf, uint32_t n)
{
    int fd = fd_of(fid);
    ssize_t r;
    if (fd < 0) {
        return -1;
    }
    r = write(fd, buf, n);
    return r < 0 ? -1 : (int32_t)r;
}

int32_t host_file_seek(int fid, int32_t off, int whence)
{
    int fd = fd_of(fid);
    int m = mem_of(fid);
    off_t r;
    if (m >= 0) {
        int64_t at = (int64_t)(whence == 1 ? g_mem_pos[m] : whence == 2 ? g_mem_size[m] : 0u) + off;
        if (at < 0 || at > 0x7FFFFFFF) {
            return -1;
        }
        g_mem_pos[m] = (uint32_t)at;
        return (int32_t)at;
    }
    if (fd < 0) {
        return -1;
    }
    r = lseek(fd, (off_t)off, whence == 1 ? SEEK_CUR : whence == 2 ? SEEK_END : SEEK_SET);
    return r < 0 || r > 0x7FFFFFFF ? -1 : (int32_t)r;
}

int32_t host_file_size(int fid)
{
    int fd = fd_of(fid);
    struct stat st;
    if (mem_of(fid) >= 0) {
        return (int32_t)g_mem_size[fid];
    }
    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size > 0x7FFFFFFF) {
        return -1;
    }
    return (int32_t)st.st_size;
}

int host_file_truncate(int fid)
{
    int fd = fd_of(fid);
    off_t pos;
    if (fd < 0 || (pos = lseek(fd, 0, SEEK_CUR)) < 0) {
        return -1;
    }
    return ftruncate(fd, pos) == 0 ? 0 : -1;
}

int host_file_close(int fid)
{
    int fd = fd_of(fid);
    if (mem_of(fid) >= 0) {
        free(g_mem[fid]);                      /* MOD-02 */
        g_mem[fid] = NULL;
        g_files[fid] = -1;
        return 0;
    }
    if (fd < 0) {
        return -1;
    }
    close(fd);
    g_files[fid] = -1;
    g_file_state[fid] = 0u;
    return 0;
}

int host_file_exists(const char *relpath)
{
    char p[PATH_MAX];
    struct stat st;
    if (path_of(relpath, p, sizeof p) != 0) {
        return 0;
    }
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

int host_file_delete(const char *relpath)
{
    char p[PATH_MAX];
    if (path_of(relpath, p, sizeof p) != 0) {
        return -1;
    }
    return unlink(p) == 0 ? 0 : -1;
}

/* a DOS name for a directory entry: the name when it is 8.3 ASCII, upper case as DOS lists it; 0 when it is not
 * (macOS has no short names: a long name is not listed, Windows lists its 8.3 alias; FIDELITY entry of MAC1) */
static int dos_name(const char *src, char out[13])
{
    size_t n = strlen(src);
    size_t i;
    const char *dot = strchr(src, '.');
    int ok = n <= 12u && (dot == NULL ? n <= 8u
                                      : (dot - src <= 8 && strlen(dot + 1) <= 3u && strchr(dot + 1, '.') == NULL));
    for (i = 0; ok && i < n; i++) {
        ok = src[i] > 0x20 && src[i] < 0x7F;
    }
    if (!ok) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        char c = src[i];
        out[i] = (char)((c >= 'a' && c <= 'z') ? c - 32 : c);
    }
    out[n] = '\0';
    return 1;
}

static int name_cmp(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

int host_dir_list(const char *reldir, const char *pattern, char (*names)[13], int max)
{
    char p[PATH_MAX];
    DIR *d;
    struct dirent *e;
    int count = 0;
    const char *pat = pattern != NULL && pattern[0] != '\0' ? pattern : "*.*";
    if (reldir != NULL && reldir[0] != '\0') {
        if (path_of(reldir, p, sizeof p) != 0) {
            return 0;
        }
    } else {
        snprintf(p, sizeof p, "%s", g_datadir);
    }
    if (strchr(pat, '\\') != NULL || strchr(pat, '/') != NULL || (d = opendir(p)) == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL && count < max) {
        char full[PATH_MAX];
        char upper[13];
        struct stat st;
        int match;
        if ((size_t)snprintf(full, sizeof full, "%s/%s", p, e->d_name) >= sizeof full || stat(full, &st) != 0 ||
            S_ISDIR(st.st_mode) || !dos_name(e->d_name, upper)) {
            continue;
        }
        /* Windows' "*.*" matches every name, also one without a dot */
        match = strcmp(pat, "*.*") == 0 || strcmp(pat, "*") == 0 ||
                [[NSPredicate predicateWithFormat:@"SELF LIKE[c] %@", from_1252(pat)]
                    evaluateWithObject:from_1252(e->d_name)];
        if (match) {
            memcpy(names[count++], upper, 13u);
        }
    }
    closedir(d);
    qsort(names, (size_t)count, 13u, name_cmp);  /* NTFS lists by name (upper case here) */
    return count;
}

/* ---- the DOS version's files (extension D2): read only ----------------------------------------------------------- */
static char g_dos_dir[PATH_MAX];
static ZipArchive g_dos_zip;
static int g_dos_has_zip;
static char g_dos_prefix[ZIP_MAX_NAME + 1u];
static char g_dos_where[PATH_MAX];       /* host_dos_where: Windows-1252 */

int hm_set_dos_source(const char *from, const uint8_t *zip, uint32_t zip_size)
{
    char err[600];
    size_t prefix = 0u;
    int i;
    if (g_dos_has_zip) {
        zip_close(&g_dos_zip);
    }
    g_dos_has_zip = 0;
    g_dos_dir[0] = '\0';
    g_dos_prefix[0] = '\0';
    g_dos_where[0] = '\0';
    if (from == NULL || from[0] == '\0') {
        return 0;
    }
    if (strlen(from) >= sizeof g_dos_dir) {
        return -1;
    }
    if (zip != NULL) {
        if (zip_open(&g_dos_zip, zip, zip_size, err, sizeof err) != 0) {
            return -1;
        }
        i = zip_find_base(&g_dos_zip, "civ.exe", &prefix);
        if (i == -1) {
            i = zip_find_base(&g_dos_zip, "civ_unp.exe", &prefix);
        }
        if (i < 0 || prefix > ZIP_MAX_NAME) {
            zip_close(&g_dos_zip);
            return -1;
        }
        memcpy(g_dos_prefix, g_dos_zip.entries[i].name, prefix);
        g_dos_prefix[prefix] = '\0';
        g_dos_has_zip = 1;
    } else {
        strcpy(g_dos_dir, from);
    }
    {
        NSData *d = [from_utf8(from) dataUsingEncoding:NSWindowsCP1252StringEncoding allowLossyConversion:YES];
        size_t len = d.length < sizeof g_dos_where - 1u ? d.length : sizeof g_dos_where - 1u;
        memcpy(g_dos_where, d.bytes, len);
        g_dos_where[len] = '\0';
    }
    return 0;
}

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
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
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

/* a whole file of at most `cap` bytes: its size in *size; 0 read, 1 larger than cap (not read), -1 an error */
static int read_whole(const char *path, uint8_t *buf, uint32_t cap, uint32_t *size)
{
    int fd = open(path, O_RDONLY);
    struct stat st;
    uint32_t got = 0u;
    if (fd < 0) {
        return -1;
    }
    if (fstat(fd, &st) != 0 || st.st_size < 0 || st.st_size > 0x7FFFFFFF) {
        close(fd);
        return -1;
    }
    *size = (uint32_t)st.st_size;
    if (*size > cap) {
        close(fd);
        return 1;
    }
    while (got < *size) {
        ssize_t r = read(fd, buf + got, *size - got);
        if (r <= 0) {
            close(fd);
            return -1;
        }
        got += (uint32_t)r;
    }
    close(fd);
    return 0;
}

int host_dos_read(const char *name, uint8_t *buf, uint32_t size)
{
    if (!g_dos_has_zip && g_dos_dir[0] == '\0') {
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
        return zip_extract(&g_dos_zip, (uint32_t)e, buf, err, sizeof err) == 0 ? HOST_DOS_OK : HOST_DOS_ERROR;
    } else {
        char path[PATH_MAX];
        uint32_t got = 0u;
        int r;
        if (!hm_find_name(g_dos_dir, name, 0, path, sizeof path)) {
            return HOST_DOS_MISSING;
        }
        r = read_whole(path, buf, size, &got);
        if (r < 0) {
            return HOST_DOS_ERROR;
        }
        return got != size ? HOST_DOS_SIZE : HOST_DOS_OK;
    }
}

const char *host_dos_where(void)
{
    return g_dos_where;
}

/* ---- extension BS1: the data directory's files for the presentation ------------------------------------------- */
/* MOD-02: CivDataN.rsc of the active graphics mod is the merged image (present/gmod.h); data_read_plain is the read
 * without it */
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
    char path[PATH_MAX];
    uint32_t n = 0u;
    int r;
    if (size != NULL) {
        *size = 0u;
    }
    if (g_datadir[0] == '\0' || name == NULL || !dos_plain_name(name) ||
        !hm_find_name(g_datadir, name, 0, path, sizeof path)) {
        return HOST_DATA_MISSING;
    }
    if (buf == NULL) {
        cap = 0u;
    }
    r = read_whole(path, buf, cap, &n);
    if (size != NULL) {
        *size = n;
    }
    return r < 0 ? HOST_DATA_ERROR : r > 0 ? HOST_DATA_SIZE : HOST_DATA_OK;
}

/* extension SL: the data directory's saved games for the DOS slot screen (their times in Windows' FILETIME units,
 * 100 ns since 1601, as the Win32 back end gives them) */
int host_data_list(const char *ext, HostDataFile *out, int max)
{
    DIR *d;
    struct dirent *e;
    int n = 0;
    size_t el = ext != NULL ? strlen(ext) : 0u;
    if (g_datadir[0] == '\0' || out == NULL || max <= 0 || el == 0u || el > 3u || (d = opendir(g_datadir)) == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL && n < max) {
        char full[PATH_MAX];
        struct stat st;
        const char *dot;
        size_t len = strlen(e->d_name);
        if (len > 12u || !dos_plain_name(e->d_name) || (dot = strrchr(e->d_name, '.')) == NULL ||
            strcasecmp(dot + 1, ext) != 0 ||
            (size_t)snprintf(full, sizeof full, "%s/%s", g_datadir, e->d_name) >= sizeof full ||
            stat(full, &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }
        memcpy(out[n].name, e->d_name, len + 1u);
        out[n].mtime = ((uint64_t)st.st_mtimespec.tv_sec + 11644473600ull) * 10000000ull +
                       (uint64_t)st.st_mtimespec.tv_nsec / 100u;
        n++;
    }
    closedir(d);
    return n;
}

/* ---- time ------------------------------------------------------------------------------------------------------- */
void host_local_datetime(HostDateTime *t)
{
    struct timeval tv;
    struct tm lt;
    gettimeofday(&tv, NULL);
    localtime_r(&tv.tv_sec, &lt);
    t->year = (uint16_t)(lt.tm_year + 1900);
    t->month = (uint8_t)(lt.tm_mon + 1);
    t->day = (uint8_t)lt.tm_mday;
    t->dow = (uint8_t)lt.tm_wday;
    t->hour = (uint8_t)lt.tm_hour;
    t->minute = (uint8_t)lt.tm_min;
    t->second = (uint8_t)lt.tm_sec;
    t->hundredths = (uint8_t)(tv.tv_usec / 10000);
}

/* ---- extension PAU1: the host pause (host_win32.c's rules; here the app menu's and the boxes' loops and the live
 * resize, which AppKit runs on the game's thread) ---------------------------------------------------------------- */
static int g_pause_depth;
static uint64_t g_pause_at;
static uint64_t g_paused_us;
static uint32_t g_pauses;               /* PERF-68: outermost pauses so far (the speed log's, host_win32.c) */
static void sound_pause(int on);

static uint64_t raw_now_us(void)
{
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) / 1000u;
}

/* PERF-67: AppKit's queue is drained at most every HM_PUMP_US of real time.  The game polls its clock and input in
 * tight loops (each GetTickCount reaches host_poll_event); Windows' PeekMessage is cheap at that rate, an entry into
 * AppKit's run loop is not (it alone was over half the main thread's time).  Input waits at most HM_PUMP_US more,
 * far below a frame; a longer wait of host_sleep_until_us still wakes on an
 * event; a shorter one is a plain sleep (pump drains when due). */
#define HM_PUMP_US 4000u
static uint64_t g_drained_us;
static int g_drained;

void hm_pause_begin(void)
{
    if (g_pause_depth++ == 0) {
        g_pause_at = raw_now_us();
        g_pauses++;
        sound_pause(1);
    }
}

void hm_pause_end(void)
{
    if (g_pause_depth <= 0) {
        return;
    }
    if (--g_pause_depth == 0) {
        g_paused_us += raw_now_us() - g_pause_at;
        sound_pause(0);
    }
}

/* PERF-68: the speed log's clock facts (pspeed_host_clock; host_win32.c hw_paused_us, hw_pauses) */
static uint64_t hm_paused_us(void)
{
    return g_paused_us + (g_pause_depth > 0 ? raw_now_us() - g_pause_at : 0u);
}

static uint32_t hm_pauses(void)
{
    return g_pauses;
}

static uint64_t g_state_ahead_us;      /* FORUM-63 (state63): the waits a restore did not sit out (below) */

uint64_t host_now_us(void)
{
    return (g_pause_depth > 0 ? g_pause_at : raw_now_us()) - g_paused_us + g_state_ahead_us;
}

/* the next AppKit event, waiting until `until` at most (nil: none waiting) */
static NSEvent *next_event(NSDate *until)
{
    return [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
}

/* waits for real time to reach t, taking AppKit's events; returns early when input arrives (host_win32.c) */
void host_sleep_until_us(uint64_t t)
{
    for (;;) {
        uint64_t now = host_now_us();
        NSEvent *e;
        if (now + 500u >= t || g_ev_head != g_ev_tail || g_pause_depth > 0 || g_nm_tracking) {
            return;                            /* OPT-DISPLAY-NATIVE-MENU: the pop-up's loop has the events */
        }
        if (g_state_quiet) {
            /* FORUM-63 (state63): a restore's intro and title run unseen: the game's time is at t at once (every
             * reader of host_now_us sees one clock, and nothing is owed later); AppKit's events still taken */
            g_state_ahead_us += t - now;
            @autoreleasepool {
                NSEvent *e = next_event(nil);
                if (e != nil) {
                    [NSApp sendEvent:e];
                }
            }
            pump();
            return;
        }
        if (t - now < HM_PUMP_US) {            /* PERF-67: no run-loop entry for a wait shorter than a drain's */
            struct timespec ts;
            ts.tv_sec = 0;
            ts.tv_nsec = (long)(t - now) * 1000L;
            (void)nanosleep(&ts, NULL);
            if (pspeed_on) {                   /* PERF-68: the speed log's time not busy (a plain sleep: input */
                uint64_t back = host_now_us(); /* does not end it, so no pspeed_pump here) */
                pspeed_waited(back > now ? back - now : 0u);
            }
            pump();
            continue;
        }
        @autoreleasepool {
            e = next_event([NSDate dateWithTimeIntervalSinceNow:(double)(t - now) / 1e6]);
            if (pspeed_on) {                   /* PERF-68: the speed log's time not busy (host_win32.c) */
                uint64_t back = host_now_us();
                pspeed_waited(back > now ? back - now : 0u);
                pspeed_pump(back, 1);          /* (input would have ended the wait) */
            }
            if (e != nil) {
                [NSApp sendEvent:e];
            }
        }
        pump();
    }
}

/* ---- input --------------------------------------------------------------------------------------------------------- */
/* PERF-68: the speed log's times of each event in the ring (host_win32.c push; filled while the log is on): when it
 * came, when it was made (the AppKit event's own time when under a second old, else when it came), its age whole
 * (PSP_AGE_UNKNOWN: no usable time, as a scripted event's) and the host's paused time when it came */
static uint64_t g_ev_came[HM_EVENTS];
static uint64_t g_ev_made[HM_EVENTS];
static uint64_t g_ev_age[HM_EVENTS];
static uint64_t g_ev_pz[HM_EVENTS];

static void push(const HostEvent *ev)
{
    int next = (g_ev_tail + 1) % HM_EVENTS;
    if (next == g_ev_head) {
        if (g_ev_lost++ == 0u) {
            host_log("host input dropped: the event ring is full");
        }
        if (pspeed_on && (ev->type == HOST_EV_KEYDOWN || ev->type == HOST_EV_LBUTTONDOWN ||
                          ev->type == HOST_EV_RBUTTONDOWN)) {
            pspeed_input_dropped(ev->type == HOST_EV_KEYDOWN ? PSP_IN_KEY : PSP_IN_CLICK, host_now_us());
        }
        return;
    }
    g_ev[g_ev_tail] = *ev;
    if (pspeed_on) {                           /* PERF-68: the speed log's times (above) */
        uint64_t now = host_now_us();
        NSEvent *ce = NSApp.currentEvent;      /* (this push comes from its handling) */
        double age_s = ce != nil && ce.timestamp > 0.0 ? NSProcessInfo.processInfo.systemUptime - ce.timestamp : -1.0;
        uint64_t age = age_s >= 0.0 && age_s < 2147483.0 ? (uint64_t)(age_s * 1e6) : PSP_AGE_UNKNOWN;
        g_ev_came[g_ev_tail] = now;
        g_ev_made[g_ev_tail] = age < 1000000u && age < now ? now - age : now;
        g_ev_age[g_ev_tail] = age;
        g_ev_pz[g_ev_tail] = hm_paused_us();
    }
    g_ev_tail = next;
}

#if CIV_OBSERVER
static void game_menu_post(void);
static void game_menu_sync(void);
#endif

int host_poll_event(HostEvent *ev)
{
    pump();
#if CIV_OBSERVER
    game_menu_post();                          /* MAC3: a command chosen in the menu bar */
#endif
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
                          g_ev_pz[g_ev_head]);  /* PERF-68: the speed log's IN line (host_win32.c) */
    }
    g_ev_head = (g_ev_head + 1) % HM_EVENTS;
    return 1;
}

/* the US layout's Windows virtual key and set-1 scan code (+0x100 extended) of each macOS key code (kVK_*); 0: no
 * Windows key.  The keypad is Windows' with Num Lock on (host_sync.c then applies the emulated Num Lock). */
typedef struct KeyMap {
    uint16_t vk, scan;
} KeyMap;
static const KeyMap key_table[128] = {
    [0x00] = {'A', 0x1E}, [0x01] = {'S', 0x1F}, [0x02] = {'D', 0x20}, [0x03] = {'F', 0x21},
    [0x04] = {'H', 0x23}, [0x05] = {'G', 0x22}, [0x06] = {'Z', 0x2C}, [0x07] = {'X', 0x2D},
    [0x08] = {'C', 0x2E}, [0x09] = {'V', 0x2F}, [0x0A] = {0xE2, 0x56}, [0x0B] = {'B', 0x30},
    [0x0C] = {'Q', 0x10}, [0x0D] = {'W', 0x11}, [0x0E] = {'E', 0x12}, [0x0F] = {'R', 0x13},
    [0x10] = {'Y', 0x15}, [0x11] = {'T', 0x14}, [0x12] = {'1', 0x02}, [0x13] = {'2', 0x03},
    [0x14] = {'3', 0x04}, [0x15] = {'4', 0x05}, [0x16] = {'6', 0x07}, [0x17] = {'5', 0x06},
    [0x18] = {0xBB, 0x0D}, [0x19] = {'9', 0x0A}, [0x1A] = {'7', 0x08}, [0x1B] = {0xBD, 0x0C},
    [0x1C] = {'8', 0x09}, [0x1D] = {'0', 0x0B}, [0x1E] = {0xDD, 0x1B}, [0x1F] = {'O', 0x18},
    [0x20] = {'U', 0x16}, [0x21] = {0xDB, 0x1A}, [0x22] = {'I', 0x17}, [0x23] = {'P', 0x19},
    [0x24] = {0x0D, 0x1C}, [0x25] = {'L', 0x26}, [0x26] = {'J', 0x24}, [0x27] = {0xDE, 0x28},
    [0x28] = {'K', 0x25}, [0x29] = {0xBA, 0x27}, [0x2A] = {0xDC, 0x2B}, [0x2B] = {0xBC, 0x33},
    [0x2C] = {0xBF, 0x35}, [0x2D] = {'N', 0x31}, [0x2E] = {'M', 0x32}, [0x2F] = {0xBE, 0x34},
    [0x30] = {0x09, 0x0F}, [0x31] = {0x20, 0x39}, [0x32] = {0xC0, 0x29}, [0x33] = {0x08, 0x0E},
    [0x35] = {0x1B, 0x01},
    [0x41] = {0x6E, 0x53}, [0x43] = {0x6A, 0x37}, [0x45] = {0x6B, 0x4E}, [0x47] = {0x0C, 0x4C},
    [0x4B] = {0x6F, 0x135}, [0x4C] = {0x0D, 0x11C}, [0x4E] = {0x6D, 0x4A},
    [0x52] = {0x60, 0x52}, [0x53] = {0x61, 0x4F}, [0x54] = {0x62, 0x50}, [0x55] = {0x63, 0x51},
    [0x56] = {0x64, 0x4B}, [0x57] = {0x65, 0x4C}, [0x58] = {0x66, 0x4D}, [0x59] = {0x67, 0x47},
    [0x5B] = {0x68, 0x48}, [0x5C] = {0x69, 0x49},
    [0x60] = {0x74, 0x3F}, [0x61] = {0x75, 0x40}, [0x62] = {0x76, 0x41}, [0x63] = {0x72, 0x3D},
    [0x64] = {0x77, 0x42}, [0x65] = {0x78, 0x43}, [0x67] = {0x7A, 0x57}, [0x6D] = {0x79, 0x44},
    [0x6F] = {0x7B, 0x58}, [0x72] = {0x2D, 0x152}, [0x73] = {0x24, 0x147}, [0x74] = {0x21, 0x149},
    [0x75] = {0x2E, 0x153}, [0x76] = {0x73, 0x3E}, [0x77] = {0x23, 0x14F}, [0x78] = {0x71, 0x3C},
    [0x79] = {0x22, 0x151}, [0x7A] = {0x70, 0x3B}, [0x7B] = {0x25, 0x14B}, [0x7C] = {0x27, 0x14D},
    [0x7D] = {0x28, 0x150}, [0x7E] = {0x26, 0x148},
};

/* the modifier keys (flagsChanged): AppKit's key code, its device flag (NX_DEVICE*KEYMASK), the Windows key */
typedef struct ModKey {
    uint16_t code;
    uint32_t device;
    uint16_t vk, scan;
} ModKey;
static const ModKey mod_keys[] = {
    {0x38, 0x00000002u, 0x10, 0x2A},  /* left Shift */
    {0x3C, 0x00000004u, 0x10, 0x36},  /* right Shift */
    {0x3B, 0x00000001u, 0x11, 0x1D},  /* left Control */
    {0x3E, 0x00002000u, 0x11, 0x11D}, /* right Control */
    {0x3A, 0x00000020u, 0x12, 0x38},  /* left Option: Alt */
    {0x3D, 0x00000040u, 0x12, 0x138}, /* right Option: Alt Gr's key */
};

static uint8_t mods_of(NSEventModifierFlags f)
{
    return (uint8_t)(((f & NSEventModifierFlagOption) != 0 ? PI_ALT : 0) |
                     ((f & NSEventModifierFlagControl) != 0 ? PI_CTRL : 0) |
                     ((f & NSEventModifierFlagShift) != 0 ? PI_SHIFT : 0));
}

/* one unichar as Windows-1252, or -1 */
static int char_1252(unichar u)
{
    NSString *s;
    NSData *d;
    if (u == 0u) {
        return -1;
    }
    if (u < 0x80u) {
        return (int)u;
    }
    s = [NSString stringWithCharacters:&u length:1];
    d = [s dataUsingEncoding:NSWindowsCP1252StringEncoding allowLossyConversion:NO];
    return d != nil && d.length == 1u ? (int)((const uint8_t *)d.bytes)[0] : -1;
}

static int player_profile(int p);
static void player_zoom(int cmd, int steps, int at, int32_t hx, int32_t hy);
static void cursor_show_at(int32_t hx, int32_t hy, int force);

/* the arrival stage's output: its events into the ring and its command (the capture is implicit on macOS: a
 * dragged mouse's events go to the view that took the press) */
static void arrived(const PiOut *o)
{
    int i;
    for (i = 0; i < o->n; i++) {
        push(&o->ev[i]);
    }
    if (o->cmd == PI_CMD_FULLSCREEN) {
        hm_set_fullscreen(!hm_fullscreen());   /* Alt+Enter (S2); the settings hook follows the transition */
    } else if (o->cmd == PI_CMD_PROFILE) {
        player_profile(PRESENT_PROFILE_TOGGLE);
    } else if (o->cmd == PI_CMD_ZOOM_IN || o->cmd == PI_CMD_ZOOM_OUT || o->cmd == PI_CMD_ZOOM_RESET) {
        player_zoom(o->cmd, o->cmd_steps, o->cmd_at, o->cmd_hx, o->cmd_hy);
    } else if (o->cmd == PI_CMD_CLOSE) {
        exit_request(HM_QUIT_ALT_F4);
    }
}

/* a key press: the virtual key, the scan code and the character the layout gives it (Windows-1252: Backspace 08,
 * Ctrl+Backspace 7F, Return 0D, Ctrl+Return 0A, as Windows' TranslateMessage); with Alt (and no Ctrl) the character
 * without Option's (Windows' WM_SYSCHAR: Alt+F gives 'f') */
static void key_down(NSEvent *e)
{
    PiKey k;
    PiOut o;
    uint16_t code = e.keyCode;
    NSEventModifierFlags f = e.modifierFlags;
    NSString *chars;
    if (code >= 128u || (key_table[code].vk == 0u && key_table[code].scan == 0u)) {
        return;                                /* no Windows key (the Mac's media and function keys) */
    }
    memset(&k, 0, sizeof k);
    k.down = 1u;
    k.repeat = e.isARepeat ? 1u : 0u;
    k.mods = mods_of(f);
    k.vk = key_table[code].vk;
    k.scan = key_table[code].scan;
    chars = ((k.mods & PI_ALT) != 0 && (k.mods & PI_CTRL) == 0) ? e.charactersIgnoringModifiers : e.characters;
    {
        NSString *bare = e.charactersIgnoringModifiers;
        unichar b = bare.length == 1u ? [bare characterAtIndex:0] : 0u;
        if ((k.vk >= 'A' && k.vk <= 'Z') || (k.vk >= '0' && k.vk <= '9')) {
            if (b >= 'a' && b <= 'z') {
                k.vk = (uint16_t)(b - 32u);    /* the layout's letter, as Windows' virtual key */
            } else if ((b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9')) {
                k.vk = b;
            }
        }
    }
    g_key_vk[code] = (uint16_t)(k.vk + 1u);    /* pressed: released with this virtual key (as host_sync.c) */
    if (code == 0x33u) {
        k.ch = (uint16_t)(0x8000u | ((k.mods & PI_CTRL) != 0 ? 0x7Fu : 0x08u));
    } else if (code == 0x24u || code == 0x4Cu) {
        k.ch = (uint16_t)(0x8000u | ((k.mods & PI_CTRL) != 0 ? 0x0Au : 0x0Du));
    } else if (code == 0x30u) {
        k.ch = 0x8009u;
    } else if (code == 0x35u) {
        k.ch = 0x801Bu;
    } else if (chars.length >= 1u) {
        unichar u = [chars characterAtIndex:0];
        if (u < 0xF700u || u > 0xF8FFu) {      /* not the function keys' private characters */
            int b = char_1252(u);
            if (b >= 0) {
                k.ch = (uint16_t)(0x8000u | (unsigned)b);
            } else {
                g_dropped++;
            }
        }
    }
    pi_arrive_key(&k, &o);
    arrived(&o);
}

/* a key's release: the virtual key its press was delivered with (a layout change meanwhile changes nothing) */
static void key_up_code(uint16_t code)
{
    PiKey k;
    PiOut o;
    if (code >= 128u || (key_table[code].vk == 0u && key_table[code].scan == 0u)) {
        return;
    }
    memset(&k, 0, sizeof k);
    k.vk = g_key_vk[code] != 0u ? (uint16_t)(g_key_vk[code] - 1u) : key_table[code].vk;
    k.scan = key_table[code].scan;
    g_key_vk[code] = 0u;
    pi_arrive_key(&k, &o);
    arrived(&o);
}

static void key_up(NSEvent *e)
{
    key_up_code(e.keyCode);
}

/* AppKit drops a key's release when a full-screen transition or a change of the key window comes between the press
 * and the release (observed: Alt+Enter's Return).  The arrival stage would then hold the key as down, and keep a
 * chord key reserved, so after each transition and focus change every key delivered as pressed and no longer down on
 * the keyboard (CGEventSourceKeyState) is released here; a key still held stays down. */
static void release_stale_keys(void)
{
    uint16_t code;
    for (code = 0u; code < 128u; code++) {
        if (g_key_vk[code] != 0u &&
            !CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, (CGKeyCode)code)) {
            key_up_code(code);
        }
    }
}

static uint32_t g_mod_down;             /* the modifier keys down (mod_keys' device flags) */

static void flags_changed(NSEvent *e)
{
    size_t i;
    uint32_t dev = (uint32_t)(e.modifierFlags & 0xFFFFu);
    for (i = 0; i < sizeof mod_keys / sizeof mod_keys[0]; i++) {
        const ModKey *m = &mod_keys[i];
        int down = (dev & m->device) != 0u;
        int was = (g_mod_down & m->device) != 0u;
        if (down != was) {
            PiKey k;
            PiOut o;
            memset(&k, 0, sizeof k);
            k.down = (uint8_t)down;
            k.mods = down ? mods_of(e.modifierFlags) : 0u;
            k.vk = m->vk;
            k.scan = m->scan;
            g_mod_down ^= m->device;
            pi_arrive_key(&k, &o);
            arrived(&o);
        }
    }
    if (e.keyCode == 0x39u) {                  /* Caps Lock: a press and a release at each change of its light */
        PiKey k;
        PiOut o;
        memset(&k, 0, sizeof k);
        k.down = 1u;
        k.vk = 0x14u;
        k.scan = 0x3Au;
        pi_arrive_key(&k, &o);
        arrived(&o);
        k.down = 0u;
        pi_arrive_key(&k, &o);
        arrived(&o);
    }
}

static void focus_lost(void)
{
    PiOut o;
    pi_arrive_focus_lost(&o);
    arrived(&o);
    pi_arrive_capture_lost(&o);
    arrived(&o);
    g_mod_down = 0u;
    memset(g_key_vk, 0, sizeof g_key_vk);   /* pi_arrive_focus_lost released them */
    g_state_code = 0u;                         /* FORUM-63 (state63): the shortcut's release goes elsewhere */
}

/* FORUM-63 (state63; host_win32.c hw_state_shortcut): the Windows chords of the Save States, Control+F1..F5 save and
 * Control+Shift+F1..F5 load (F1..F5 as function keys: with Fn, or with "Use F1, F2, etc. keys as standard function
 * keys"; macOS's own keyboard-navigation shortcuts may take Control+F1..F5 first), before the arrival stage: 1 taken
 * (the game never sees the function key, its repeats or its release; the Control and Shift presses held back serve
 * it, as a chord's).  Not while one of the back end's boxes is open, nor with Option or Command.  The menu items'
 * own equivalents (Control+Command+1..5, Control+Option+Command+1..5) are AppKit's. */
static int state_key_down(NSEvent *e)
{
    uint16_t code = e.keyCode;
    NSEventModifierFlags f = e.modifierFlags;
    unsigned vk;
    int slot;
    if (g_state_code != 0u && code + 1u == g_state_code) {
        return 1;                              /* the shortcut's key repeating */
    }
    if (g_state.command == NULL || g_host_box > 0 || code >= 128u || (f & NSEventModifierFlagControl) == 0 ||
        (f & (NSEventModifierFlagOption | NSEventModifierFlagCommand)) != 0) {
        return 0;
    }
    vk = key_table[code].vk;
    if (vk < 0x70u || vk >= 0x70u + HM_STATE_SLOTS) {
        return 0;
    }
    slot = (int)(vk - 0x70u) + 1;
    g_state_code = (uint16_t)(code + 1u);
    pi_arrive_host_shortcut();
    g_state.command((f & NSEventModifierFlagShift) != 0, slot);
    return 1;
}

static int state_key_up(NSEvent *e)
{
    if (g_state_code != 0u && e.keyCode + 1u == g_state_code) {
        g_state_code = 0u;                     /* the shortcut's key released */
        return 1;
    }
    return 0;
}

/* ---- presentation ---------------------------------------------------------------------------------------------- */
@interface CivView : NSView
@end

static CivView *g_view;
static uint32_t *g_bits;                /* the client's picture (present/ draws it), device pixels */
static int g_vw, g_vh;
static int g_full;                      /* in full screen (or going there) */
static int g_scale = 1;
static CGColorSpaceRef g_cs;
static uint16_t g_buttons;              /* MK_LBUTTON 1, MK_RBUTTON 2, MK_MBUTTON 0x10 down now */

static double backing(void)
{
    return g_win != nil ? g_win.backingScaleFactor : (NSScreen.mainScreen != nil ? NSScreen.mainScreen.backingScaleFactor
                                                                               : 1.0);
}

/* extension CRT5b: the full-screen client of the window's screen, in device pixels */
static void screen_sync(void)
{
    NSScreen *s = g_win != nil && g_win.screen != nil ? g_win.screen : NSScreen.mainScreen;
    if (s != nil) {
        present_set_screen((int32_t)lround(s.frame.size.width * s.backingScaleFactor),
                           (int32_t)lround(s.frame.size.height * s.backingScaleFactor));
    }
}

static int view_resize(void)
{
    NSRect px;
    int cw;
    int ch;
    uint32_t *bits;
    if (g_view == nil) {
        return 0;
    }
    px = [g_view convertRectToBacking:g_view.bounds];
    cw = (int)lround(px.size.width);
    ch = (int)lround(px.size.height);
    if (cw <= 0 || ch <= 0) {
        return 0;
    }
    g_view.layer.contentsScale = backing();
    if (g_bits != NULL && cw == g_vw && ch == g_vh) {
        screen_sync();
        return 0;
    }
    bits = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
    if (bits == NULL) {
        return -1;                             /* the last picture stays */
    }
    present_set_view(NULL, 0, 0);
    screen_sync();
    free(g_bits);
    g_bits = bits;
    g_vw = cw;
    g_vh = ch;
    present_set_view(g_bits, g_vw, g_vh);
    return 0;
}

static void dump_tick(const uint32_t *logical, int32_t w, int32_t h);

/* PERF-67 (a tester's report: two thirds of a core on a 6K display): the picture reaches the layer through a ring
 * of IOSurfaces tagged sRGB.  Each show copies only its damage (host_win32.c's blit of x0..x1, y0..y1) into a
 * surface the window server is not reading, and Core Animation's colour matching to the display runs on the GPU.
 * The former path, a CGImage of the whole buffer per show, made Core Animation copy and colour-convert every
 * device pixel on the CPU (vImage) at each show; it remains for the CIV64_SNAPSHOT tests only (renderInContext
 * draws a CGImage's contents, not an IOSurface's). */
#define HM_SURFACES 3
static IOSurfaceRef g_surf[HM_SURFACES];
/* PERF-68 (step 1): what a surface lacks is no longer one rectangle (the union of all damage since it was written:
 * with three surfaces 92 % of the idle shows copied 90 % of the view or more, 49.5 Mpx/s for 20.6 damaged).  The last
 * HM_HIST shows' changed pixels are kept (g_hist: the show's region, present_show_region, or its rectangle whole
 * where the presentation gave none); a surface that holds show s takes the pixels of the shows after s from the
 * picture.  A show that leaves the history first joins, as a rectangle, the stale part of every surface that does
 * not hold it: g_stale is so the part no kept show holds (the whole surface when it is made).  Invariant: the
 * surface given to the layer equals g_bits (the damage check's surf stage, surf_check) */
static PresentRect g_stale[HM_SURFACES];       /* each surface's part older than g_bits that no kept show holds */
#define HM_HIST 8
static PresentRegion g_hist[HM_HIST];          /* show number n's changed pixels at n % HM_HIST */
static uint64_t g_show_no;                     /* the last show's number (0: none) */
static uint64_t g_surf_seen[HM_SURFACES];      /* the last show each surface holds */
static int g_surf_w, g_surf_h;
static int g_surf_last = -1;                   /* the surface the layer shows, -1 none */

static void surf_release(void)
{
    int i;
    for (i = 0; i < HM_SURFACES; i++) {
        if (g_surf[i] != NULL) {
            CFRelease(g_surf[i]);
            g_surf[i] = NULL;
        }
    }
    g_surf_w = 0;
    g_surf_h = 0;
    g_surf_last = -1;
}

static int surf_make(void)
{
    NSDictionary *p = @{
        (__bridge NSString *)kIOSurfaceWidth : @(g_vw),
        (__bridge NSString *)kIOSurfaceHeight : @(g_vh),
        (__bridge NSString *)kIOSurfaceBytesPerElement : @4,
        (__bridge NSString *)kIOSurfacePixelFormat : @((uint32_t)'BGRA'),
    };
    CFPropertyListRef cs;
    int i;
    surf_release();
    if (g_cs == NULL) {
        g_cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    }
    cs = g_cs != NULL ? CGColorSpaceCopyPropertyList(g_cs) : NULL;
    for (i = 0; i < HM_SURFACES; i++) {
        g_surf[i] = IOSurfaceCreate((__bridge CFDictionaryRef)p);
        if (g_surf[i] == NULL) {
            break;
        }
        if (cs != NULL) {
            IOSurfaceSetValue(g_surf[i], kIOSurfaceColorSpace, cs);
        }
        g_stale[i].l = 0;
        g_stale[i].t = 0;
        g_stale[i].r = g_vw;
        g_stale[i].b = g_vh;
        g_surf_seen[i] = g_show_no;            /* PERF-68: (whole from the picture at its first show: no show owed) */
    }
    if (cs != NULL) {
        CFRelease(cs);
    }
    if (i < HM_SURFACES) {
        surf_release();
        return -1;
    }
    g_surf_w = g_vw;
    g_surf_h = g_vh;
    return 0;
}

/* PERF-68: columns [l, r) of the picture's row y into a locked surface (the X byte made opaque: the layer's alpha is
 * not the picture's); the pixels copied */
static uint64_t surf_row(uint8_t *base, size_t stride, int32_t y, int32_t l, int32_t r)
{
    const uint32_t *src = g_bits + (size_t)y * (size_t)g_vw + (size_t)l;
    uint32_t *dst = (uint32_t *)(base + (size_t)y * stride) + l;
    int32_t w = r - l;
    int32_t x;
    for (x = 0; x < w; x++) {
        dst[x] = src[x] | 0xFF000000u;
    }
    return (uint64_t)w;
}

/* PERF-68: this show (its rectangle d, not empty; rg its changed pixels or NULL: d whole) takes its number and its
 * place in the history; the show whose place it takes joins the stale part of each surface that does not hold it */
static void surf_note(const PresentRect *d, const PresentRegion *rg)
{
    uint64_t n = ++g_show_no;
    PresentRegion *slot = &g_hist[n % HM_HIST];
    int i;
    if (n > HM_HIST) {
        uint64_t old = n - HM_HIST;            /* the show the slot holds */
        PresentRect e = slot->box;
        present_rect_clip(&e, g_vw, g_vh);
        for (i = 0; i < HM_SURFACES && !present_rect_empty(&e); i++) {
            if (g_surf_seen[i] < old) {
                present_rect_union(&g_stale[i], &e);
            }
        }
    }
    if (rg != NULL) {
        present_region_copy(slot, rg);
    } else {
        present_region_whole(slot, d);
    }
}

/* the picture to the layer through the next surface; 0 shown, -1 not (the caller takes the CGImage path) */
static int show_surface(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    PresentRect d;
    PresentRect *s;
    const PresentRegion *rg;
    IOSurfaceRef sf;
    uint8_t *base;
    size_t stride;
    uint64_t n;
    uint64_t m;
    int k = -1;
    int i;
    if (g_surf_w != g_vw || g_surf_h != g_vh || g_surf[0] == NULL) {
        if (surf_make() != 0) {
            return -1;
        }
    }
    d.l = x0 < 0 ? 0 : x0;
    d.t = y0 < 0 ? 0 : y0;
    d.r = x1 > g_vw ? g_vw : x1;
    d.b = y1 > g_vh ? g_vh : y1;
    /* PERF-68: the pixels of the picture this show changed, when the presentation knows them for this rectangle */
    rg = present_show_region();
    if (rg != NULL && (!rg->rows || rg->box.l != x0 || rg->box.t != y0 || rg->box.r != x1 || rg->box.b != y1)) {
        rg = NULL;
    }
    if (rg != NULL && rg->n == 0 && g_surf_last >= 0) {
        return 0;                              /* no pixel changed: the surface shown holds the picture already */
    }
    if (!present_rect_empty(&d)) {
        surf_note(&d, rg);
    }
    n = g_show_no;
    for (i = 1; i <= HM_SURFACES; i++) {       /* the next surface the window server does not hold */
        int c = (g_surf_last + i + HM_SURFACES) % HM_SURFACES;
        if (c != g_surf_last && !IOSurfaceIsInUse(g_surf[c])) {
            k = c;
            break;
        }
    }
    if (k < 0) {
        k = (g_surf_last + 1) % HM_SURFACES;   /* all held: the oldest */
    }
    sf = g_surf[k];
    s = &g_stale[k];
    present_rect_clip(s, g_vw, g_vh);
    m = g_surf_seen[k] + 1u;                   /* the first show the surface lacks that the history holds */
    if (n >= HM_HIST && m < n - HM_HIST + 1u) {
        m = n - HM_HIST + 1u;                  /* (the ones before it are in its stale part: surf_note) */
    }
    if (!present_rect_empty(s) || m <= n) {
        uint64_t px = 0u;
        uint64_t q;
        int32_t y;
        if (IOSurfaceLock(sf, 0, NULL) != kIOReturnSuccess) {
            return -1;
        }
        base = (uint8_t *)IOSurfaceGetBaseAddress(sf);
        stride = IOSurfaceGetBytesPerRow(sf);
        /* the shows since that are rectangles whole join the stale part: one rectangle copied once, as before (three
         * whole-map shows are one copy of the map, not three) */
        for (q = m; q <= n; q++) {
            const PresentRegion *h = &g_hist[q % HM_HIST];
            if (!h->rows) {
                PresentRect b = h->box;
                present_rect_clip(&b, g_vw, g_vh);
                present_rect_union(s, &b);
            }
        }
        if (!present_rect_empty(s)) {
            for (y = s->t; y < s->b; y++) {
                px += surf_row(base, stride, y, s->l, s->r);
            }
        }
        for (q = m; q <= n; q++) {             /* the others: their changed pixels as the picture holds them now */
            const PresentRegion *h = &g_hist[q % HM_HIST];
            PresentRect b = h->box;
            present_rect_clip(&b, g_vw, g_vh);
            for (y = b.t; y < b.b && h->rows && !present_rect_empty(&b); y++) {
                const PresentSpan *sp = NULL;
                PresentSpan one;
                int32_t ns = present_region_row(h, y, &sp, &one);
                int in = !present_rect_empty(s) && y >= s->t && y < s->b;   /* a row of the rectangle just copied */
                int32_t j;
                for (j = 0; j < ns; j++) {
                    int32_t l = sp[j].l > b.l ? sp[j].l : b.l;
                    int32_t r = sp[j].r < b.r ? sp[j].r : b.r;
                    if (l < r && !(in && l >= s->l && r <= s->r)) {
                        px += surf_row(base, stride, y, l, r);
                    }
                }
            }
        }
        (void)IOSurfaceUnlock(sf, 0, NULL);
        if (pspeed_on) {
            pspeed_copied(px);                 /* PERF-68: the speed log's cpy= */
        }
        memset(s, 0, sizeof *s);
    }
    g_surf_seen[k] = n;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    g_view.layer.contents = (__bridge id)sf;
    [CATransaction commit];
    [CATransaction flush];
    g_surf_last = k;
    return 0;
}

/* PERF-68: the damage check (pspeed.h PSC_SURF; a test aid, CIV64_VERIFY): the surface the layer was just given
 * against the window's picture, every pixel (a surface's stale part too small leaves an older pixel in it) */
static void surf_check(void)
{
    IOSurfaceRef sf = g_surf_last >= 0 ? g_surf[g_surf_last] : NULL;
    const uint8_t *base;
    size_t stride;
    PresentRect box;
    uint64_t nd = 0u;
    int32_t x;
    int32_t y;
    if (sf == NULL || g_surf_w != g_vw || g_surf_h != g_vh ||
        IOSurfaceLock(sf, kIOSurfaceLockReadOnly, NULL) != kIOReturnSuccess) {
        pspeed_check_skip(PSC_SURF);
        return;
    }
    memset(&box, 0, sizeof box);
    base = (const uint8_t *)IOSurfaceGetBaseAddress(sf);
    stride = IOSurfaceGetBytesPerRow(sf);
    for (y = 0; y < g_vh; y++) {
        const uint32_t *src = g_bits + (size_t)y * (size_t)g_vw;
        const uint32_t *dst = (const uint32_t *)(base + (size_t)y * stride);
        for (x = 0; x < g_vw; x++) {
            if (dst[x] != (src[x] | 0xFF000000u)) {
                PresentRect c;
                c.l = x;
                c.t = y;
                c.r = x + 1;
                c.b = y + 1;
                present_rect_union(&box, &c);
                nd++;
            }
        }
    }
    (void)IOSurfaceUnlock(sf, kIOSurfaceLockReadOnly, NULL);
    pspeed_check(PSC_SURF, nd, (uint64_t)g_vw * (uint64_t)g_vh, box.l, box.t, box.r, box.b);
}

static int snapshot_wanted(void)
{
    static int wanted = -1;
    if (wanted < 0) {
        const char *p = getenv("CIV64_SNAPSHOT");
        wanted = p != NULL && p[0] != '\0';
    }
    return wanted;
}

/* the picture to the layer: a copy of the buffer as the layer's image (the buffer is drawn again meanwhile) */
static void show_picture(void)
{
    CGDataProviderRef dp;
    CGImageRef img;
    size_t bytes;
    if (g_view == nil || g_bits == NULL || g_vw <= 0 || g_vh <= 0) {
        return;
    }
    bytes = (size_t)g_vw * (size_t)g_vh * 4u;
    {
        CFDataRef data = CFDataCreate(NULL, (const UInt8 *)g_bits, (CFIndex)bytes);
        if (data == NULL) {
            return;
        }
        dp = CGDataProviderCreateWithCFData(data);
        CFRelease(data);
    }
    if (g_cs == NULL) {
        g_cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    }
    img = CGImageCreate((size_t)g_vw, (size_t)g_vh, 8u, 32u, (size_t)g_vw * 4u, g_cs,
                        kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, dp, NULL, false,
                        kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    if (img == NULL) {
        return;
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    g_view.layer.contents = (__bridge id)img;
    [CATransaction commit];
    [CATransaction flush];
    CGImageRelease(img);
    if (pspeed_on) {
        pspeed_copied((uint64_t)g_vw * (uint64_t)g_vh);   /* PERF-68: the speed log's cpy= (the whole buffer) */
    }
}

/* Tests (unit MAC1): with the environment variable CIV64_SNAPSHOT=<file.png>, the window's layer tree as Core
 * Animation composites it (the picture's orientation, colours and scale) is written once, at the show numbered
 * CIV64_SNAPSHOT_AT (default 200); nothing else changes. */
static void snapshot_to(const char *path)
{
    if (path == NULL || path[0] == '\0' || g_view == nil) {
        return;
    }
    @autoreleasepool {
        NSRect b = g_view.bounds;
        double s = backing();
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:NULL pixelsWide:(NSInteger)lround(b.size.width * s)
                          pixelsHigh:(NSInteger)lround(b.size.height * s) bitsPerSample:8 samplesPerPixel:4
                            hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0
                        bitsPerPixel:32];
        NSGraphicsContext *gc = rep != nil ? [NSGraphicsContext graphicsContextWithBitmapImageRep:rep] : nil;
        if (gc == nil) {
            return;
        }
        if (g_surf_last >= 0) {                /* PERF-67: renderInContext does not draw an IOSurface: the CGImage */
            show_picture();
            surf_release();                    /* the next show writes a surface whole again */
        }
        CGContextScaleCTM(gc.CGContext, s, s);
        if (g_view.isFlipped) {                /* renderInContext draws in the layer's own (flipped) space */
            CGContextTranslateCTM(gc.CGContext, 0, b.size.height);
            CGContextScaleCTM(gc.CGContext, 1, -1);
        }
        [g_view.layer renderInContext:gc.CGContext];
        [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:from_utf8(path)
                                                                                 atomically:YES];
    }
}

static void snapshot(void)
{
    static long at = -1;
    static long shows;
    const char *path = getenv("CIV64_SNAPSHOT");
    if (path == NULL || path[0] == '\0') {
        return;
    }
    if (at < 0) {
        const char *s = getenv("CIV64_SNAPSHOT_AT");
        at = s != NULL ? strtol(s, NULL, 10) : 200;
    }
    if (++shows == at) {
        snapshot_to(path);
    }
}

void host_show(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint32_t *logical, int32_t w, int32_t h)
{
    uint64_t psp0 = pspeed_on ? host_now_us() : 0u;   /* PERF-68: the speed log's show= (host_win32.c host_show) */
    if (g_presdir[0] != '\0' && logical != NULL &&
        (present_show_reason() == PRESENT_SHOW_TICK || present_show_reason() == PRESENT_SHOW_VIEW) &&
        !present_visible_shows_core()) {
        dump_tick(logical, w, h);
    }
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    if (g_view == nil || g_bits == NULL || g_vw <= 0 || g_vh <= 0) {
        return;
    }
    if (snapshot_wanted() || show_surface(x0, y0, x1, y1) != 0) {
        surf_release();                        /* PERF-67: the whole picture again if the surfaces come back */
        show_picture();
        if (pspeed_check_on) {
            pspeed_check_skip(PSC_SURF);       /* PERF-68: (no surface: the whole buffer's image) */
        }
    } else if (pspeed_check_on) {
        surf_check();                          /* PERF-68: the damage check: the surface shown */
    }
    pspeed_add(PSP_SHOW, psp0);
    snapshot();
}

/* ---- --dump-frames and --dump-presented (host_win32.c's formats) ------------------------------------------------ */
int hm_set_dump_dir(const char *dir)
{
    struct stat st;
    if (dir == NULL || dir[0] == '\0') {
        g_dumpdir[0] = '\0';
        return 0;
    }
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || strlen(dir) + 20u >= sizeof g_dumpdir) {
        return -1;
    }
    strcpy(g_dumpdir, dir);
    return 0;
}

int hm_set_presented_dir(const char *dir)
{
    struct stat st;
    if (dir == NULL || dir[0] == '\0') {
        g_presdir[0] = '\0';
        return 0;
    }
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || strlen(dir) + 24u >= sizeof g_presdir) {
        return -1;
    }
    strcpy(g_presdir, dir);
    g_presented = 0u;
    g_ticks_dumped = 0u;
    return 0;
}

static void put_le(uint8_t *p, uint32_t v, int bytes)
{
    int i;
    for (i = 0; i < bytes; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static void write_bmp8(const char *path, const uint8_t *screen, int w, int h, const uint8_t *rgb)
{
    static const uint8_t pad[4] = {0, 0, 0, 0};
    uint8_t head[14 + 40 + 1024];
    uint32_t off = (uint32_t)sizeof head;
    uint32_t stride = ((uint32_t)w + 3u) & ~3u;
    FILE *f;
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
    f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    (void)fwrite(head, 1u, sizeof head, f);
    for (y = h - 1; y >= 0; y--) {
        (void)fwrite(screen + (size_t)y * (size_t)w, 1u, (size_t)w, f);
        if (stride > (uint32_t)w) {
            (void)fwrite(pad, 1u, stride - (uint32_t)w, f);
        }
    }
    fclose(f);
}

static int write_bmp24(const char *path, const uint32_t *px, int32_t w, int32_t h)
{
    uint8_t head[54];
    uint8_t *row;
    uint32_t stride;
    FILE *f;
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
    f = fopen(path, "wb");
    if (f == NULL) {
        free(row);
        return -1;
    }
    (void)fwrite(head, 1u, sizeof head, f);
    for (y = h - 1; y >= 0; y--) {
        const uint32_t *s = px + (size_t)y * (size_t)w;
        int32_t x;
        for (x = 0; x < w; x++) {
            row[3 * x] = (uint8_t)(s[x] & 0xFFu);
            row[3 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[3 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
        }
        (void)fwrite(row, 1u, stride, f);
    }
    fclose(f);
    free(row);
    return 0;
}

static void dump_tick(const uint32_t *logical, int32_t w, int32_t h)
{
    static uint8_t rgb[768];
    const uint8_t *px = NULL;
    int32_t iw = 0;
    int32_t ih = 0;
    char path[PATH_MAX];
    g_ticks_dumped++;
    snprintf(path, sizeof path, "%s/tick-%05u.bmp", g_presdir, (unsigned)g_ticks_dumped);
    if (present_shown_indexed(&px, &iw, &ih, rgb) && px != NULL && iw > 0 && ih > 0) {
        write_bmp8(path, px, (int)iw, (int)ih, rgb);
    } else {
        (void)write_bmp24(path, logical, w, h);
    }
}

static void dump_presented(void)
{
    const PresentFrame *f = present_shown_frame();
    char path[PATH_MAX];
    if (f == NULL) {
        return;
    }
    snprintf(path, sizeof path, "%s/presented-%05u.bmp", g_presdir, (unsigned)g_frames);
    if (write_bmp24(path, f->px, f->w, f->h) == 0) {
        g_presented++;
    }
}

void host_present(const uint8_t *screen, int w, int h, const uint8_t *rgb256x3, int x0, int y0, int x1, int y1)
{
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    g_frames++;
    if (g_dumpdir[0] != '\0') {
        char path[PATH_MAX];
        snprintf(path, sizeof path, "%s/frame-%05u.bmp", g_dumpdir, (unsigned)g_frames);
        write_bmp8(path, screen, w, h, rgb256x3);
    }
    if (g_presdir[0] != '\0' && present_visible_shows_core()) {
        dump_presented();
    }
    pump();
}

int host_game_screen(int32_t *w, int32_t *h)
{
    g_in_game = 1;                             /* UX1: from now on an exit asks first */
    return present_game_screen(2726, 1600, w, h);
}

int host_game_screen_follow(int32_t *w, int32_t *h)
{
    return present_game_screen_follow(2726, 1600, w, h);
}

/* MODERN-26 (host.h): w16's answer (the screen, the map's fill, a pending paint, the native menu's want not yet
 * applied).  The rest of host_win32.c's (the native windows' admission, the stage's own bars) is Win32's: the macOS
 * window has no bar of its own (the game's menus are in the macOS menu bar, MAC3) */
int host_layout_pending(int32_t fw, int32_t fh)
{
    return w16_layout_pending(fw, fh);
}

/* ---- cursors ------------------------------------------------------------------------------------------------- */
static NSCursor *g_cursor;              /* the game's cursor made at the factors (or a profile's pointer) */
static int g_cursor_hidden;
static uint8_t *g_cursor_res;
static uint32_t g_cursor_len;
static uint16_t g_cursor_idc;
static uint32_t *g_cpix;
static int32_t g_cpix_w, g_cpix_h, g_cpix_hx, g_cpix_hy;
static int g_cursor_kx = 1, g_cursor_ky = 1;
static NSCursor *g_torch;
static const uint8_t *g_torch_src;
static int g_torch_kx, g_torch_ky;
static int g_menu_shown;
static uint32_t g_menu_gen_seen;
static NSCursor *g_blank;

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

/* an RGBA image (w x h, top-down) as a cursor with hot spot (hx, hy) in device pixels */
static NSCursor *rgba_cursor(const uint8_t *rgba, int w, int h, int hx, int hy)
{
    double s = backing();
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:w pixelsHigh:h
                                                                 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
                                                                      isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:(NSInteger)w * 4 bitsPerPixel:32];
    NSImage *img;
    if (rep == nil) {
        return nil;
    }
    memcpy(rep.bitmapData, rgba, (size_t)w * (size_t)h * 4u);
    rep.size = NSMakeSize(w / s, h / s);       /* device pixels at the backing scale */
    img = [[NSImage alloc] initWithSize:rep.size];
    [img addRepresentation:rep];
    return [[NSCursor alloc] initWithImage:img hotSpot:NSMakePoint(hx / s, hy / s)];
}

/* A Windows 3.x cursor resource (hot spot words, BITMAPINFOHEADER, colour table, the XOR then the AND bitmap,
 * bottom-up, rows padded to 32 bits) at kx x ky by nearest neighbour: 1 and 4 and 8 bits per pixel with their table,
 * 24 and 32 without; a pixel the AND mask makes transparent with XOR colour non-black is the screen's inversion,
 * drawn black (macOS cursors cannot invert; FIDELITY entry of MAC1). */
static NSCursor *res_cursor(const uint8_t *res, uint32_t len, int kx, int ky)
{
    uint32_t w, h, bpp, colors, hdr, sx, sm, y, x;
    uint8_t *rgba;
    NSCursor *c;
    const uint8_t *pal;
    const uint8_t *xorb;
    const uint8_t *andb;
    if (len < 4u + 40u || rd32le(res + 4) != 40u || rd32le(res + 20) != 0u) {
        return nil;
    }
    w = rd32le(res + 8);
    h = rd32le(res + 12) / 2u;
    bpp = (uint32_t)(res[18] | (res[19] << 8));
    colors = rd32le(res + 36) != 0u ? rd32le(res + 36) : (bpp <= 8u ? 1u << bpp : 0u);
    if (w == 0u || w > 256u || h == 0u || h > 256u || (bpp != 1u && bpp != 4u && bpp != 8u && bpp != 24u &&
                                                        bpp != 32u) || colors > 256u) {
        return nil;
    }
    hdr = 4u + 40u + 4u * colors;
    sx = (w * bpp + 31u) / 32u * 4u;
    sm = (w + 31u) / 32u * 4u;
    if (len < hdr + sx * h + sm * h) {
        return nil;
    }
    pal = res + 44u;
    xorb = res + hdr;
    andb = xorb + sx * h;
    rgba = (uint8_t *)calloc((size_t)w * kx * h * ky, 4u);
    if (rgba == NULL) {
        return nil;
    }
    for (y = 0u; y < h * (uint32_t)ky; y++) {
        uint32_t row = h - 1u - y / (uint32_t)ky;   /* bottom-up */
        for (x = 0u; x < w * (uint32_t)kx; x++) {
            uint32_t px = x / (uint32_t)kx;
            uint8_t *o = rgba + ((size_t)y * w * kx + x) * 4u;
            int transparent = (andb[row * sm + (px >> 3)] >> (7u - (px & 7u))) & 1u;
            uint8_t r = 0, g = 0, b = 0;
            if (bpp <= 8u) {
                uint32_t idx;
                const uint8_t *q = xorb + row * sx;
                if (bpp == 1u) {
                    idx = (q[px >> 3] >> (7u - (px & 7u))) & 1u;
                } else if (bpp == 4u) {
                    idx = (q[px >> 1] >> ((px & 1u) ? 0u : 4u)) & 0xFu;
                } else {
                    idx = q[px];
                }
                if (idx < colors) {
                    b = pal[4u * idx];
                    g = pal[4u * idx + 1u];
                    r = pal[4u * idx + 2u];
                }
            } else {
                const uint8_t *q = xorb + row * sx + px * (bpp / 8u);
                b = q[0];
                g = q[1];
                r = q[2];
            }
            if (transparent && (r | g | b) == 0u) {
                continue;                      /* transparent */
            }
            if (transparent) {
                r = g = b = 0;                 /* the inversion, drawn black */
            }
            o[0] = r;
            o[1] = g;
            o[2] = b;
            o[3] = 255;
        }
    }
    c = rgba_cursor(rgba, (int)(w * kx), (int)(h * ky), (int)((res[0] | (res[1] << 8)) * kx),
                    (int)((res[2] | (res[3] << 8)) * ky));
    free(rgba);
    return c;
}

static NSCursor *pixel_cursor(int kx, int ky)
{
    int32_t dw = g_cpix_w * kx;
    int32_t dh = g_cpix_h * ky;
    uint8_t *rgba = (uint8_t *)calloc((size_t)dw * (size_t)dh, 4u);
    NSCursor *c;
    int32_t x;
    int32_t y;
    if (rgba == NULL) {
        return nil;
    }
    for (y = 0; y < dh; y++) {
        for (x = 0; x < dw; x++) {
            uint32_t v = g_cpix[(size_t)(y / ky) * (size_t)g_cpix_w + (size_t)(x / kx)];
            uint8_t *o = rgba + ((size_t)y * (size_t)dw + (size_t)x) * 4u;
            if ((v >> 24) != 0u) {
                o[0] = (uint8_t)(v >> 16);
                o[1] = (uint8_t)(v >> 8);
                o[2] = (uint8_t)v;
                o[3] = 255;
            }
        }
    }
    c = rgba_cursor(rgba, dw, dh, g_cpix_hx * kx, g_cpix_hy * ky);
    free(rgba);
    return c;
}

static NSCursor *idc_cursor(uint16_t idc)
{
    switch (idc) {
    case 32513:
        return NSCursor.IBeamCursor;
    case 32515:
        return NSCursor.crosshairCursor;
    case 32648:
        return NSCursor.operationNotAllowedCursor;
    case 32649:
        return NSCursor.pointingHandCursor;
    default:
        return NSCursor.arrowCursor;           /* IDC_ARROW, and IDC_WAIT: macOS has no public wait cursor */
    }
}

static void make_cursor(void)
{
    int kx;
    int ky;
    cursor_factors(&kx, &ky);
    g_cursor_kx = kx;
    g_cursor_ky = ky;
    g_cursor = nil;
    if (g_cpix != NULL) {
        g_cursor = pixel_cursor(kx, ky);
    } else if (g_cursor_res != NULL) {
        g_cursor = res_cursor(g_cursor_res, g_cursor_len, kx, ky);
    } else if (g_cursor_idc != 0u) {
        g_cursor = idc_cursor(g_cursor_idc);
    }
}

static NSCursor *blank_cursor(void)
{
    if (g_blank == nil) {
        uint8_t px[4] = {0, 0, 0, 0};
        g_blank = rgba_cursor(px, 1, 1, 0, 0);
    }
    return g_blank;
}

/* extension CUR1: the torch over the Windows graphics' menu areas */
static NSCursor *torch_cursor(void)
{
    const uint8_t *res = NULL;
    uint32_t len = 0u;
    int kx;
    int ky;
    if (!present_menu_cursor(&res, &len) || res == NULL) {
        return nil;
    }
    present_cursor_factors_of(present_view_layout(), &kx, &ky);
    if (g_torch == nil || res != g_torch_src || kx != g_torch_kx || ky != g_torch_ky) {
        g_torch = res_cursor(res, len, kx, ky);
        g_torch_src = res;
        g_torch_kx = kx;
        g_torch_ky = ky;
    }
    return g_torch;
}

static NSCursor *cursor_at(int32_t hx, int32_t hy, int *menu)
{
    NSCursor *t;
    *menu = 0;
    if (g_cursor_hidden) {
        return blank_cursor();
    }
    if (g_cpix == NULL && present_menu_at(hx, hy) && (t = torch_cursor()) != nil) {
        *menu = 1;
        return t;
    }
    return g_cursor != nil ? g_cursor : NSCursor.arrowCursor;
}

/* the pointer's client point (device pixels) when it is over the view: 1 */
static int pointer_here(int32_t *hx, int32_t *hy)
{
    NSPoint p;
    double s = backing();
    if (g_win == nil || g_view == nil) {
        return 0;
    }
    p = [g_view convertPoint:[g_win mouseLocationOutsideOfEventStream] fromView:nil];
    if (!NSPointInRect(p, g_view.bounds)) {
        return 0;
    }
    *hx = (int32_t)floor(p.x * s);
    *hy = (int32_t)floor(p.y * s);
    return 1;
}

static void cursor_show_at(int32_t hx, int32_t hy, int force)
{
    int menu = 0;
    NSCursor *c = cursor_at(hx, hy, &menu);
    if (force || menu != g_menu_shown) {
        [c set];
        g_menu_shown = menu;
    } else {
        [c set];                               /* AppKit resets the cursor at will: set again at every move */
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

static void cursor_menu_check(void)
{
    uint32_t gen = present_menu_gen();
    if (gen != g_menu_gen_seen) {
        g_menu_gen_seen = gen;
        cursor_show(0);
    }
}

static void refresh_cursor(void)
{
    int kx;
    int ky;
    cursor_factors(&kx, &ky);
    if ((kx != g_cursor_kx || ky != g_cursor_ky) && (g_cursor_res != NULL || g_cpix != NULL)) {
        make_cursor();
        cursor_show(1);
    }
}

void host_set_cursor(const uint8_t *res, uint32_t len, uint16_t idc)
{
    g_cursor = nil;
    g_cursor_hidden = 0;
    free(g_cpix);
    g_cpix = NULL;
    free(g_cursor_res);
    g_cursor_res = NULL;
    g_cursor_len = 0u;
    g_cursor_idc = 0u;
    if (res != NULL && len > 4u) {
        g_cursor_res = (uint8_t *)malloc(len);
        if (g_cursor_res != NULL) {
            memcpy(g_cursor_res, res, len);
            g_cursor_len = len;
        }
    } else if (idc != 0u) {
        g_cursor_idc = idc;
    } else {
        g_cursor_hidden = 1;
    }
    make_cursor();
    cursor_show(1);
}

void host_set_cursor_pixels(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y)
{
    g_cursor = nil;
    g_cursor_hidden = 0;
    free(g_cursor_res);
    g_cursor_res = NULL;
    g_cursor_len = 0u;
    g_cursor_idc = 0u;
    free(g_cpix);
    g_cpix = NULL;
    if (argb != NULL && w >= 1 && h >= 1 && w <= 256 && h <= 256) {
        g_cpix = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
        if (g_cpix != NULL) {
            memcpy(g_cpix, argb, (size_t)w * (size_t)h * sizeof(uint32_t));
            g_cpix_w = w;
            g_cpix_h = h;
            g_cpix_hx = hot_x < 0 ? 0 : (hot_x >= w ? w - 1 : hot_x);
            g_cpix_hy = hot_y < 0 ? 0 : (hot_y >= h ? h - 1 : hot_y);
        }
    } else {
        g_cursor_hidden = 1;
    }
    make_cursor();
    g_menu_shown = 0;
    cursor_show(1);
}

/* ---- sound (extension PAU1's rules: one sound at a time; an asynchronous one pauses and resumes with the host
 * pause; a synchronous one keeps the game waiting until it ends, as PlaySoundW's SND_SYNC) ------------------------- */
static AVAudioPlayer *g_player;
static int g_quiet_sounds;
static const char *const g_alt_names[HM_ALT_N] = {
    "airnuke.wav", "alex.wav",  "cannon.wav", "ceas.wav",   "eliz.wav",   "fred.wav",     "gand.wav",   "geng.wav",
    "hama.wav",    "linc.wav",  "lose2.wav",  "mao.wav",    "mont.wav",   "napo.wav",     "opening.wav", "rams.wav",
    "shak.wav",    "stal.wav",  "s_beep.wav", "s_land.wav", "s_nuke.wav", "they_die.wav", "we_die.wav", "wintune.wav"};
static const uint8_t *g_alt_wav[HM_ALT_N];
static uint32_t g_alt_size[HM_ALT_N];
static int g_alt_reason[HM_ALT_N];
static uint32_t g_alt_played;

/* OPT-AUDIO-CORE-01..04 (host_win32.c's source model): the source asked for, the source in effect, and each
 * source's player (a clip source or a stream; Windows and Custom are the host's own) */
static int g_audio_intent = PAUDIO_WINDOWS;
static int g_audio = PAUDIO_WINDOWS;
static HmAudioClip g_audio_clip[PAUDIO_SOURCES];
static void *g_audio_ctx[PAUDIO_SOURCES];
static int g_audio_media[PAUDIO_SOURCES];
static uint32_t g_audio_events[PAUDIO_SOURCES];
static HmAudioRender g_audio_render[PAUDIO_SOURCES];
static HmAudioEvent g_audio_event[PAUDIO_SOURCES];
static uint32_t g_audio_rate[PAUDIO_SOURCES];
static void (*g_audio_hook)(int source);
static void stream_pause(int on);
static void stream_stop(void);
static int audio_clip(int e, const uint8_t **b, uint32_t *n, uint8_t **own);

static void sound_stop(void)
{
    if (g_player != nil) {
        [g_player stop];
        g_player = nil;
    }
}

/* the host pause on the sound playing now and on the stream (OPT-AUDIO-IBM-04) */
static void sound_pause(int on)
{
    stream_pause(on);
    if (g_player == nil) {
        return;
    }
    if (on) {
        [g_player pause];
    } else {
        [g_player play];
    }
}

/* 1 when AVFoundation took the sound, else 0 (silent, as a refused PlaySoundW) */
static int sound_play(NSData *d, int async)
{
    NSError *err = nil;
    sound_stop();
    if (d == nil) {
        return 0;
    }
    g_player = [[AVAudioPlayer alloc] initWithData:d error:&err];
    if (g_player == nil) {
        return 0;                              /* not a sound AVFoundation plays */
    }
    [g_player prepareToPlay];
    if (g_pause_depth > 0 && async) {
        return 1;                              /* started within a pause: it waits for the resume */
    }
    [g_player play];
    if (!async) {
        uint64_t end = raw_now_us() + (uint64_t)(g_player.duration * 1e6) + 50000u;
        while (g_player.playing && raw_now_us() < end) {
            usleep(5000);
        }
        sound_stop();
    }
    return 1;
}

void host_play_sound(const char *relpath, int async)
{
    char p[PATH_MAX];
    const uint8_t *b = NULL;
    uint32_t n = 0u;
    uint8_t *own = NULL;
    int ev;
    if (relpath == NULL) {
        sound_stop();
        return;
    }
    if (path_of(relpath, p, sizeof p) != 0 || g_state_quiet) {
        return;                                /* FORUM-63 (state63): a restore runs the intro and the title unheard */
    }
    if (g_audio_render[g_audio] != NULL) {
        return;                                /* OPT-AUDIO-IBM-04: a streaming source plays the game's events itself */
    }
    /* OPT-AUDIO-CORE-03: one of the 24 events gives the source in effect its sound (Custom: the replacement; a clip
     * source: its clip); without one, the game's own file plays: the one fallback */
    ev = paudio_event_of(relpath);
    if (ev >= 0 && audio_clip(ev, &b, &n, &own) == 0) {
        if (g_quiet || g_quiet_sounds) {
            free(own);
            return;
        }
        if (sound_play(own != NULL ? [NSData dataWithBytesNoCopy:own length:n freeWhenDone:YES]
                                   : [NSData dataWithBytes:b length:n],
                       async)) {
            return;
        }
        /* not a sound AVFoundation plays: the game's own file, below */
    }
    if (g_quiet || g_quiet_sounds) {
        return;
    }
    (void)sound_play([NSData dataWithContentsOfFile:from_utf8(p)], async);
}

void host_beep(void)
{
    if (!g_quiet) {
        NSBeep();
    }
}

/* ---- OPT-AUDIO-IBM-04 (begin): a source that plays as a stream (host_win32.c's waveOut stream on an AudioQueue)
 * While a streaming source is in effect an AudioQueue of its own keeps HM_ST_BUFS buffers of HM_ST_MS ms queued;
 * its callback thread (the queue's own, as st_main) renders each buffer again as the device gives it back, under the
 * lock that also serialises the player's event calls (hm_audio_sound_id).  The host pause pauses the queue: no
 * buffer comes back, so the player's clock stops with it and resumes where it was, with no catch-up.  A change of
 * source stops the stream: the queue stops at once and is disposed, then the player is given 0 (the stop).  Quiet
 * mode opens no device.  While a streaming source is in effect host_play_sound plays nothing. */
#define HM_ST_BUFS 5
#define HM_ST_MS 20u
static pthread_mutex_t g_st_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_st_source = -1;           /* the source streaming now, -1: none */
static int g_st_live;                  /* the callback renders (under the lock); 0 while the queue stops */
static AudioQueueRef g_st_q;
static AudioQueueBufferRef g_st_buf[HM_ST_BUFS];
static size_t g_st_frames;
static int g_st_paused;                /* AudioQueuePause applied */
static int g_st_device;                /* tests: a device even in quiet mode */

/* renders buffer b and queues it again (the lock held) */
static void st_fill(AudioQueueRef q, AudioQueueBufferRef b)
{
    int16_t *pcm = (int16_t *)b->mAudioData;
    size_t n = g_audio_render[g_st_source](g_audio_ctx[g_st_source], pcm, g_st_frames);
    if (n < g_st_frames) {
        memset(pcm + n, 0, (g_st_frames - n) * sizeof *pcm);
    }
    if (g_state_quiet) {
        memset(pcm, 0, g_st_frames * sizeof *pcm);   /* FORUM-63 (state63): rendered (the source's time), unheard */
    }
    b->mAudioDataByteSize = (UInt32)(g_st_frames * sizeof *pcm);
    (void)AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static void st_callback(void *user, AudioQueueRef q, AudioQueueBufferRef b)
{
    (void)user;
    pthread_mutex_lock(&g_st_lock);
    if (g_st_live && g_st_source >= 0 && q == g_st_q) {
        st_fill(q, b);
    }
    pthread_mutex_unlock(&g_st_lock);
}

static void stream_stop(void)
{
    int source = g_st_source;
    if (g_st_q != NULL) {
        pthread_mutex_lock(&g_st_lock);
        g_st_live = 0;
        pthread_mutex_unlock(&g_st_lock);
        (void)AudioQueueStop(g_st_q, true);    /* at once: every buffer given back, the callbacks ended */
        (void)AudioQueueDispose(g_st_q, true); /* its buffers with it */
        g_st_q = NULL;
    }
    memset(g_st_buf, 0, sizeof g_st_buf);
    pthread_mutex_lock(&g_st_lock);
    g_st_source = -1;
    pthread_mutex_unlock(&g_st_lock);
    if (source >= 0 && g_audio_event[source] != NULL) {
        pthread_mutex_lock(&g_st_lock);
        g_audio_event[source](g_audio_ctx[source], 0);
        pthread_mutex_unlock(&g_st_lock);
    }
    g_st_paused = 0;
}

/* opens the queue for source's player and starts it; on any refusal nothing streams */
static void stream_start(int source)
{
    AudioStreamBasicDescription f;
    uint32_t rate = g_audio_rate[source];
    int i;
    g_st_frames = (size_t)rate * HM_ST_MS / 1000u;
    memset(&f, 0, sizeof f);
    f.mSampleRate = rate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    f.mBytesPerPacket = 2;
    f.mFramesPerPacket = 1;
    f.mBytesPerFrame = 2;
    f.mChannelsPerFrame = 1;
    f.mBitsPerChannel = 16;
    if (AudioQueueNewOutput(&f, st_callback, NULL, NULL, NULL, 0, &g_st_q) != noErr) {
        g_st_q = NULL;
        return;
    }
    for (i = 0; i < HM_ST_BUFS; i++) {
        if (AudioQueueAllocateBuffer(g_st_q, (UInt32)(g_st_frames * 2u), &g_st_buf[i]) != noErr) {
            (void)AudioQueueDispose(g_st_q, true);
            g_st_q = NULL;
            memset(g_st_buf, 0, sizeof g_st_buf);
            return;
        }
    }
    pthread_mutex_lock(&g_st_lock);
    g_st_source = source;
    g_st_live = 1;
    for (i = 0; i < HM_ST_BUFS; i++) {
        st_fill(g_st_q, g_st_buf[i]);
    }
    pthread_mutex_unlock(&g_st_lock);
    if (g_pause_depth > 0) {
        g_st_paused = 1;                       /* started within a pause: it waits for the resume */
        return;
    }
    if (AudioQueueStart(g_st_q, NULL) != noErr) {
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
        sound_stop();                          /* a WAV playing ends: a sound is never played twice */
        stream_start(want);
    }
}

static void stream_pause(int on)
{
    if (g_st_q == NULL) {
        return;
    }
    if (on && !g_st_paused) {
        if (AudioQueuePause(g_st_q) == noErr) {
            g_st_paused = 1;
        }
    } else if (!on && g_st_paused) {
        if (AudioQueueStart(g_st_q, NULL) == noErr) {
            g_st_paused = 0;
        }
    }
}

void hm_set_audio_stream(int source, HmAudioRender render, HmAudioEvent event, void *ctx, uint32_t rate, int media)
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

void hm_audio_sound_id(int id)
{
    if (g_audio_event[g_audio] == NULL) {
        return;
    }
    g_audio_events[g_audio]++;
    pthread_mutex_lock(&g_st_lock);
    g_audio_event[g_audio](g_audio_ctx[g_audio], id);
    pthread_mutex_unlock(&g_st_lock);
}

int hm_audio_streaming(void)
{
    return g_st_source;
}

int hm_audio_stream_paused(void)
{
    return g_st_q != NULL && g_st_paused;
}

void hm_set_audio_stream_device(int on)
{
    g_st_device = on != 0;
    stream_apply();
}
/* ---- OPT-AUDIO-IBM-04 (end) ---- */

/* ---- extension AMS: Custom's replacements ---- */
const char *hm_alt_sound_name(int i)
{
    return i >= 0 && i < HM_ALT_N ? g_alt_names[i] : NULL;
}

int hm_alt_sound_index(const char *name)
{
    int i;
    for (i = 0; name != NULL && i < HM_ALT_N; i++) {
        if (strcasecmp(g_alt_names[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

void hm_set_alt_sound(int i, const uint8_t *wav, uint32_t size)
{
    if (i >= 0 && i < HM_ALT_N) {
        g_alt_wav[i] = size > 0u ? wav : NULL;
        g_alt_size[i] = wav != NULL ? size : 0u;
    }
}

void hm_set_alt_sound_reason(int i, int reason)
{
    if (i >= 0 && i < HM_ALT_N) {
        g_alt_reason[i] = reason >= HM_ALT_MISSING && reason <= HM_ALT_TWICE ? reason : HM_ALT_MISSING;
    }
}

/* the reason the shell gave; a replacement given without one counts as loaded */
int hm_alt_sound_reason(int i)
{
    if (i < 0 || i >= HM_ALT_N) {
        return HM_ALT_MISSING;
    }
    return g_alt_wav[i] != NULL ? HM_ALT_LOADED : g_alt_reason[i] == HM_ALT_LOADED ? HM_ALT_MISSING : g_alt_reason[i];
}

int hm_alt_sounds_available(void)
{
    int i;
    for (i = 0; i < HM_ALT_N; i++) {
        if (g_alt_wav[i] != NULL) {
            return 1;
        }
    }
    return 0;
}

int hm_set_alt_sounds(int on)
{
    return hm_set_audio_source(on ? PAUDIO_CUSTOM : PAUDIO_WINDOWS) == PAUDIO_CUSTOM;
}

int hm_alt_sounds(void)
{
    return g_audio == PAUDIO_CUSTOM;
}

uint32_t hm_alt_sounds_played(void)
{
    return g_alt_played;
}

void hm_set_alt_sounds_hook(void (*fn)(int on))
{
    g_alt_hook = fn;
}

/* ---- OPT-AUDIO-CORE-01..04: the source model ---- */
int hm_audio_ready(int source)
{
    if (source == PAUDIO_WINDOWS) {
        return PAUDIO_READY;                   /* the game's own files */
    }
    if (source == PAUDIO_CUSTOM) {
        return PAUDIO_BUILT | (hm_alt_sounds_available() ? PAUDIO_MEDIA : 0);
    }
    if (source <= PAUDIO_WINDOWS || source >= PAUDIO_SOURCES ||
        (g_audio_clip[source] == NULL && g_audio_render[source] == NULL)) {
        return 0;
    }
    return PAUDIO_BUILT | (g_audio_media[source] ? PAUDIO_MEDIA : 0);
}

int hm_set_audio_source(int source)
{
    int ready[PAUDIO_SOURCES];
    int i;
    for (i = 0; i < PAUDIO_SOURCES; i++) {
        ready[i] = hm_audio_ready(i);
    }
    g_audio_intent = source >= 0 && source < PAUDIO_SOURCES ? source : PAUDIO_WINDOWS;
    g_audio = paudio_effective(g_audio_intent, ready);
    stream_apply();
    hm_update_menu();
    return g_audio;
}

int hm_audio_source(void)
{
    return g_audio;
}

int hm_audio_intent(void)
{
    return g_audio_intent;
}

void hm_set_audio_player(int source, HmAudioClip clip, void *ctx, int media)
{
    if (source > PAUDIO_WINDOWS && source < PAUDIO_SOURCES && source != PAUDIO_CUSTOM) {
        if (g_st_source == source) {
            stream_stop();                     /* one player a source */
        }
        g_audio_render[source] = NULL;
        g_audio_event[source] = NULL;
        g_audio_clip[source] = clip;
        g_audio_ctx[source] = clip != NULL ? ctx : NULL;
        g_audio_media[source] = clip != NULL && media != 0;
    }
}

uint32_t hm_audio_events(int source)
{
    return source >= 0 && source < PAUDIO_SOURCES ? g_audio_events[source] : 0u;
}

void hm_set_audio_hook(void (*fn)(int source))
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

static void settings_changed(void);

/* OPT-AUDIO-CORE-02: the player's choice of a source (the app menu's Audio items; Options' rows): taken when the
 * source is ready, then the audio hook, the AMS hook and the settings hook */
int hm_audio_choose(int source)
{
    if ((hm_audio_ready(source) & PAUDIO_READY) != PAUDIO_READY) {
        return g_audio;
    }
    (void)hm_set_audio_source(source);
    if (g_audio_hook != NULL) {
        g_audio_hook(g_audio);
    }
    if (g_alt_hook != NULL) {
        g_alt_hook(g_audio == PAUDIO_CUSTOM);
    }
    settings_changed();
    return g_audio;
}

/* ---- fonts: the player's own VGA system font (decision 3) ---------------------------------------------------------- */
static uint8_t *read_alloc(const char *path, uint32_t max, uint32_t *n)
{
    uint32_t size = 0u;
    uint8_t *b;
    if (read_whole(path, NULL, 0u, &size) < 0 || size == 0u || size > max) {
        return NULL;
    }
    b = (uint8_t *)malloc(size);
    if (b != NULL && read_whole(path, b, size, n) != 0) {
        free(b);
        b = NULL;
    }
    return b;
}

const uint8_t *host_system_font(uint32_t *size)
{
    static uint8_t *data;
    static uint32_t len;
    static int tried;
    if (!tried) {
        char p[PATH_MAX];
        tried = 1;
        if (g_datadir[0] != '\0' && hm_find_name(g_datadir, "vgasys.fon", 0, p, sizeof p)) {
            data = read_alloc(p, 1u << 24, &len);
        }
        if (data == NULL) {
            NSString *app = NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent;
            if (app != nil && hm_find_name(app.fileSystemRepresentation, "vgasys.fon", 0, p, sizeof p)) {
                data = read_alloc(p, 1u << 24, &len);
            }
        }
        if (data == NULL) {
            len = 0u;
        }
    }
    *size = len;
    return data;
}

/* ---- the game's file choice: a box listing the data directory (the Win32 back end's in-memory dialog) -------------- */
static char g_slot_name[13];

/* extension SL: the DOS slot screen in place of the chooser (host_win32.c slot_screen) */
static int slot_screen(int save, char name[13])
{
    static HostEvent keep[HM_EVENTS];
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
        g_ev_head = (g_ev_head + 1) % HM_EVENTS;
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
            @autoreleasepool {
                NSEvent *e = next_event([NSDate dateWithTimeIntervalSinceNow:0.016]);
                if (e != nil) {
                    [NSApp sendEvent:e];
                }
            }
            continue;
        }
        if (ev.type == HOST_EV_QUIT) {
            if (nkeep < HM_EVENTS - 1) {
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
    (void)present_slots_tick();
    if (present_slots_native()) {
        /* Preserve already-arrived physical ups before dropping modal tail. */
        for (i = g_ev_head; i != g_ev_tail; i = (i + 1) % HM_EVENTS)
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

int host_choose_file(int save, const char *title, const char *defext, char name[13])
{
    char names[256][13];
    char pat[16];
    int n;
    int i;
    NSComboBox *combo;
    NSAlert *a;
    if (g_quiet) {
        return 0;
    }
    g_slot_name[0] = '\0';
    if (g_state.chooser != NULL) {
        /* FORUM-63 (state63): a Save State's own Save or Load: its file, no screen, no box, no overwrite question */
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
    snprintf(pat, sizeof pat, "*.%s", (defext != NULL && defext[0] != '\0' && strlen(defext) <= 3u) ? defext : "*");
    n = host_dir_list("", pat, names, 256);
    for (;;) {
        NSModalResponse r;
        NSString *t;
        a = [[NSAlert alloc] init];
        a.messageText = title != NULL && title[0] != '\0' ? from_1252(title) : (save ? @"Save As" : @"Open");
        a.informativeText = save ? @"Type a file name, or choose a saved game to replace."
                                 : @"Choose a saved game, or type its file name.";
        [a addButtonWithTitle:@"OK"];
        [a addButtonWithTitle:@"Cancel"];
        combo = [[NSComboBox alloc] initWithFrame:NSMakeRect(0, 0, 240, 26)];
        combo.completes = YES;
        combo.numberOfVisibleItems = 12;
        for (i = 0; i < n; i++) {
            [combo addItemWithObjectValue:from_1252(names[i])];
        }
        a.accessoryView = combo;
        a.window.initialFirstResponder = combo;
        g_host_box++;
        [NSApp activateIgnoringOtherApps:YES];
        r = [a runModal];
        g_host_box--;
        if (r != NSAlertFirstButtonReturn) {
            return 0;
        }
        t = combo.stringValue.uppercaseString;
        {
            NSData *d = [t dataUsingEncoding:NSWindowsCP1252StringEncoding allowLossyConversion:NO];
            const uint8_t *b = (const uint8_t *)d.bytes;
            int ok = d != nil && d.length >= 1u && d.length <= 12u;
            for (i = 0; ok && i < (int)d.length; i++) {
                ok = b[i] > 0x20u && b[i] < 0x7Fu;
            }
            if (!ok) {
                NSBeep();
                continue;
            }
            memcpy(name, b, d.length);
            name[d.length] = '\0';
            return 1;
        }
    }
}

int host_confirm_overwrite(const char *name)
{
    char msg[96];
    if (g_quiet) {
        return 0;
    }
    if (g_slot_name[0] != '\0' && name != NULL && strcasecmp(name, g_slot_name) == 0) {
        g_slot_name[0] = '\0';                 /* extension SL: the slot screen's file (DOS asks none) */
        return 1;
    }
    snprintf(msg, sizeof msg, "%s already exists.\nDo you want to replace it?", name != NULL ? name : "");
    return box(from_1252(msg), @"Save As", HM_MB_YESNO | HM_MB_ICONEXCLAMATION) == HM_IDYES;
}

/* ---- the profile switch and the map zoom (host_win32.c) ---------------------------------------------------------- */
static void view_current(void)
{
    w16_present_view();
}

/* CUSTOM-03 (host_macos.h HmCustomHooks; host_win32.c's g_custom): the Custom style's hooks, zero: none */
static HmCustomHooks g_custom;

void hm_set_custom_hooks(const HmCustomHooks *h)
{
    if (h != NULL) {
        g_custom = *h;
    } else {
        memset(&g_custom, 0, sizeof g_custom);
    }
}

const HmCustomHooks *hm_custom_hooks(void)
{
    return &g_custom;
}

void hm_player_profile(int p)
{
    (void)player_profile(p);
}

/* the player's profile switch (the chord, the Graphics items): an accepted one is recorded through the profile hook
 * with the style to come (MODERN-03c: present_profile_to_come); a refusal shows the run's one message, then beeps.
 * The chord's step (PRESENT_PROFILE_TOGGLE) is offered to the cycle hook first (host_win32.c: CUSTOM-03's
 * g_custom.cycle; a later unit's Modern / Custom step).  present_player_profile's answer: 0, 1 or -1. */
static int player_profile(int p)
{
    int r;
    if (p == PRESENT_PROFILE_TOGGLE && g_cycle_hook != NULL && g_cycle_hook()) {
        return 0;                              /* the hook took the cycle's step */
    }
    view_current();
    r = present_player_profile(p);
    if (r == 0) {
        int next = present_profile_to_come();
        hm_update_menu();
        if (g_profile_hook != NULL) {
            g_profile_hook(next);
        }
    }
    return r;
}

/* OPT-GFX-EGA-07 / OPT-GFX-PC98-03 / MODERN-52 (host_win32.c player_dos): a DOS style, VGA (0), EGA (1) or PC-98 (2),
 * each an instance of the DOS profile running from the run's start: the driver's request, the DOS driver hook (civ64
 * remembers it), then the DOS profile's request as for any style (nothing more when the DOS profile is already the
 * one to come).  A driver not in use this run beeps; without the DOS profile its refusal, nothing remembered.
 * 0 requested (or already the style), -1 refused. */
static int player_dos(int d)
{
    if (present_profile(PRESENT_PROFILE_DOS) == NULL) {
        return player_profile(PRESENT_PROFILE_DOS) < 0 ? -1 : 0;
    }
    if (present_request_dos_driver(d) != 0) {
        host_beep();
        return -1;
    }
    if (g_dos_driver_hook != NULL) {
        g_dos_driver_hook(d);
    }
    if (present_profile_to_come() == PRESENT_PROFILE_DOS) {
        hm_update_menu();
        return 0;
    }
    return player_profile(PRESENT_PROFILE_DOS) < 0 ? -1 : 0;
}

/* host_macos.h: the styles' profiles and DOS drivers */
static const int g_gfx_profile[HM_GFX_STYLES] = {PRESENT_PROFILE_WINDOWS, PRESENT_PROFILE_DOS, PRESENT_PROFILE_DOS,
                                                 PRESENT_PROFILE_AMIGA, PRESENT_PROFILE_ATARI_ST, PRESENT_PROFILE_DOS,
                                                 PRESENT_PROFILE_SNES};
static const int g_gfx_driver[HM_GFX_STYLES] = {-1, 0, 1, -1, -1, 2, -1};

int hm_graphics_state(int style)
{
    int p, d, r = 0;
    if (style < 0 || style >= HM_GFX_STYLES) {
        return 0;
    }
    p = g_gfx_profile[style];
    d = g_gfx_driver[style];
    if (present_profile(p) != NULL && (d < 0 || present_dos_driver_ready(d))) {
        r |= HM_GFX_READY;
    }
    if (present_profile_to_come() == p && (d < 0 || present_dos_driver_to_come() == d)) {
        r |= HM_GFX_CHOSEN;                    /* Modern to come (PRESENT_PROFILE_MODERN) marks none of these */
    }
    if (present_profile_visible() == p && (d < 0 || present_dos_driver_shown() == d) &&
        !(p == PRESENT_PROFILE_WINDOWS && present_modern_active())) {
        r |= HM_GFX_SHOWN;
    }
    return r;
}

int hm_graphics_choose(int style)
{
    if (style < 0 || style >= HM_GFX_STYLES) {
        return 0;
    }
    if (g_gfx_driver[style] >= 0) {
        return player_dos(g_gfx_driver[style]) == 0;
    }
    return player_profile(g_gfx_profile[style]) >= 0;
}

void hm_set_dos_driver_hook(void (*fn)(int driver))
{
    g_dos_driver_hook = fn;
}

void hm_set_profile_cycle_hook(int (*fn)(void))
{
    g_cycle_hook = fn;
}

static void player_zoom(int cmd, int steps, int at, int32_t hx, int32_t hy)
{
    const char *why = "";
    if (pmap_zoom_command(cmd, steps, at, hx, hy, &why) == 0) {
        hm_update_menu();
        if (g_zoom_hook != NULL) {
            g_zoom_hook(pmap_level());
        }
    }
}

/* ---- the About box and the exit warning ---------------------------------------------------------------------------- */
#define ABOUT_URL "https://github.com/Buyukcaglar/Civ64"

static NSString *license_text(void)
{
    return @"MIT License\n\n"
            "Copyright (c) 2026 Onur BUYUKCAGLAR\n\n"
            "Permission is hereby granted, free of charge, to any person obtaining a copy of this software and "
            "associated documentation files (the \"Software\"), to deal in the Software without restriction, including "
            "without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell "
            "copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the "
            "following conditions:\n\n"
            "The above copyright notice and this permission notice shall be included in all copies or substantial "
            "portions of the Software.\n\n"
            "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT "
            "LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO "
            "EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN "
            "AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE "
            "OR OTHER DEALINGS IN THE SOFTWARE.\n\n"
            "The licence covers this port's own code (" HOST_CAPTION "). Sid Meier's Civilization, its program and its "
            "data belong to their owners; they are not part of this software, which needs a copy of the original game "
            "to run.";
}

/* macOS 1.3 (OPT-AUDIO-MT32-03, OPT-DISPLAY-SYS75 on the Mac): the third-party notices of host_win32.c's
 * g_third_party, then libmt32emu's GNU LGPL 2.1 (Contents/Resources/COPYING.LESSER.txt, copied by build-mac.sh) */
static NSString *third_party_text(void)
{
    return
            @"\n"
            "\n"
            "Third-party software\n"
            "\n"
            "The DOS MT-32 sound uses libmt32emu 2.8.3, a part of the Munt project (https://github.com/munt/munt), compiled into this program unchanged.\n"
            "\n"
            "Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009 Dean Beeler, Jerome Fisher\n"
            "Copyright (C) 2011-2026 Dean Beeler, Jerome Fisher, Sergey V. Mikayev\n"
            "Copyright (C) 2015-2022 Sergey V. Mikayev\n"
            "\n"
            "libmt32emu is free software: you can redistribute it and/or modify it under the terms of the GNU Lesser General Public License as published by the Free Software Foundation, either version 2.1 of the License, or (at your option) any later version. It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License, at the end, for more details. libmt32emu emulates the Roland MT-32; it is not endorsed by or affiliated with Roland Corporation.\n"
            "\n"
            "libmt32emu incorporates a SHA-1 implementation (https://code.google.com/archive/p/smallsha1/), distributed under the BSD 3-clause license:\n"
            "\n"
            " Copyright (c) 2011, Micael Hildenborg\n"
            " All rights reserved.\n"
            "\n"
            " Redistribution and use in source and binary forms, with or without\n"
            " modification, are permitted provided that the following conditions are met:\n"
            "    * Redistributions of source code must retain the above copyright\n"
            "      notice, this list of conditions and the following disclaimer.\n"
            "    * Redistributions in binary form must reproduce the above copyright\n"
            "      notice, this list of conditions and the following disclaimer in the\n"
            "      documentation and/or other materials provided with the distribution.\n"
            "    * Neither the name of Micael Hildenborg nor the\n"
            "      names of its contributors may be used to endorse or promote products\n"
            "      derived from this software without specific prior written permission.\n"
            "\n"
            " THIS SOFTWARE IS PROVIDED BY Micael Hildenborg ''AS IS'' AND ANY\n"
            " EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED\n"
            " WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE\n"
            " DISCLAIMED. IN NO EVENT SHALL Micael Hildenborg BE LIABLE FOR ANY\n"
            " DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES\n"
            " (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;\n"
            " LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND\n"
            " ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT\n"
            " (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS\n"
            " SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.\n"
            "\n"
            "The Simulated Apple System 7 window style draws its text with a bitmap rendering of the FontStruction “Chicago 12.1” (https://fontstruct.com/fontstructions/show/2230457) by “kamekku14”, licensed under a Creative Commons Attribution Share Alike license (http://creativecommons.org/licenses/by-sa/3.0/). “Chicago 12.1” was originally cloned (copied) from the FontStruction “Chicago 12” (https://fontstruct.com/fontstructions/show/918536) by Damien Guard, which is licensed under a Creative Commons Attribution Share Alike license (http://creativecommons.org/licenses/by-sa/3.0/). The rendering in this program is licensed under the same license.\n"
            "\n";
}

static NSString *about_text(void)
{
    NSString *path = [NSBundle.mainBundle pathForResource:@"COPYING.LESSER" ofType:@"txt"];
    NSString *lgpl = path != nil ? [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL] : nil;
    if (lgpl == nil) {
        lgpl = @"(The GNU Lesser General Public License, version 2.1, is missing from this application's resources.)";
    }
    lgpl = [lgpl stringByReplacingOccurrencesOfString:@"\f" withString:@""];
    return [NSString stringWithFormat:@"%@%@%@", license_text(), third_party_text(), lgpl];
}

@interface CivLinkTarget : NSObject
- (void)open:(id)sender;
@end
@implementation CivLinkTarget
- (void)open:(id)sender
{
    (void)sender;
    [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@ABOUT_URL]];
}
@end

static void about(void)
{
    NSAlert *a;
    NSView *acc;
    NSButton *link;
    NSTextField *label;
    NSScrollView *sv;
    NSTextView *tv;
    static CivLinkTarget *target;
    if (g_quiet) {
        return;
    }
    if (target == nil) {
        target = [[CivLinkTarget alloc] init];
    }
    a = [[NSAlert alloc] init];
    {
        /* the application's version from Info.plist (1.2.2 since the macOS release, 1.2.3 since unit DV; the user's
           requests of 2026-10-23) */
        NSString *v = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
        a.messageText = v != nil ? [NSString stringWithFormat:@"About %@ v%@", @HOST_CAPTION, v] : @"About " HOST_CAPTION;
    }
    a.informativeText = @"64bit version by Onur BUYUKCAGLAR\nwith Anthropic Claude AI assistance";
    acc = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 400, 214)];
    link = [NSButton buttonWithTitle:@ABOUT_URL target:target action:@selector(open:)];
    link.bordered = NO;
    link.attributedTitle = [[NSAttributedString alloc]
        initWithString:@ABOUT_URL
            attributes:@{NSForegroundColorAttributeName : NSColor.linkColor,
                         NSUnderlineStyleAttributeName : @(NSUnderlineStyleSingle)}];
    link.frame = NSMakeRect(0, 190, 400, 22);
    link.alignment = NSTextAlignmentLeft;
    [acc addSubview:link];
    label = [NSTextField labelWithString:@"License:"];
    label.frame = NSMakeRect(0, 166, 400, 18);
    [acc addSubview:label];
    sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 400, 160)];
    sv.hasVerticalScroller = YES;
    sv.borderType = NSBezelBorder;
    tv = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, 384, 160)];
    tv.editable = NO;
    tv.string = about_text();
    tv.font = [NSFont systemFontOfSize:11];
    tv.textContainerInset = NSMakeSize(4, 4);
    tv.verticallyResizable = YES;
    tv.autoresizingMask = NSViewWidthSizable;
    sv.documentView = tv;
    [acc addSubview:sv];
    a.accessoryView = acc;
    [a addButtonWithTitle:@"OK"];
    g_host_box++;
    hm_pause_begin();                          /* PAU1: the About box pauses the game */
    [NSApp activateIgnoringOtherApps:YES];
    (void)[a runModal];
    hm_pause_end();
    g_host_box--;
}

/* UX1: at once before the game window opens, after the warning from then on; ignored while a host box is open */
static int exit_warning(void)
{
    NSAlert *a;
    NSModalResponse r;
    view_current();
    a = [[NSAlert alloc] init];
    a.alertStyle = NSAlertStyleWarning;
    a.messageText = @HOST_CAPTION;
    a.informativeText = @"A game is in progress. If you exit now, any unsaved progress will be lost.";
    [a addButtonWithTitle:@"Cancel"];          /* the default (Return) and Escape's answer, as on Windows */
    [a addButtonWithTitle:@"Exit Anyway"];
    g_host_box++;
    hm_pause_begin();
    [NSApp activateIgnoringOtherApps:YES];
    r = [a runModal];
    hm_pause_end();
    g_host_box--;
    return r == NSAlertSecondButtonReturn;
}

static void exit_request(int request)
{
    (void)request;
    if (g_host_box > 0) {
        return;                                /* a host box is open: ignored (UX1) */
    }
    if (g_in_game && !exit_warning()) {
        return;
    }
    host_exit(0);
}

/* ---- FORUM-63 (state63; host_macos.h "Save States"): the host's part (host_win32.c) ---- */
void hm_set_state_hooks(const HmStateHooks *h)
{
    if (h != NULL) {
        g_state = *h;
    } else {
        memset(&g_state, 0, sizeof g_state);
    }
    hm_update_menu();
}

void hm_state_quiet(int on)
{
    g_state_quiet = on != 0;
}

int hm_exit_state(void)
{
    return g_host_box > 0 ? HM_IN_HOST_BOX : (g_in_game ? HM_IN_GAME : HM_IN_SETUP);
}

uint32_t hm_frames(void)
{
    return g_frames;
}

/* the window made hidden for a restore (hm_create_window_ex, visible 0) shown as a visible start shows it, in front */
void hm_state_reveal(void)
{
    if (g_win == nil || g_state_hidden == 0) {
        return;
    }
    [g_win makeKeyAndOrderFront:nil];
    if (g_state_hidden == 2 && !g_win.zoomed) {
        [g_win zoom:nil];
    }
    g_state_hidden = 0;
    [NSApp activateIgnoringOtherApps:YES];
    if (g_state_full) {
        g_state_full = 0;
        hm_set_fullscreen(1);
    }
    hm_update_menu();
    pump_ex(1);
}

/* this program's executable (the new process of a restore), NULL when unknown */
const char *hm_executable_path(void)
{
    static char path[PATH_MAX];
    if (path[0] == '\0') {
        NSString *p = NSBundle.mainBundle.executablePath;
        if (p == nil || strlen(p.fileSystemRepresentation) >= sizeof path) {
            return NULL;
        }
        strcpy(path, p.fileSystemRepresentation);
    }
    return path;
}

/* the application of process pid brought to the front (this one is active: macOS lets it hand the focus on) */
void hm_activate_process(long pid)
{
    NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t)pid];
    if (app != nil) {
        [app activateWithOptions:NSApplicationActivateAllWindows];
    }
}

/* AppKit's events taken for ms milliseconds while a restore's new process starts: the window stays as it is, the
 * player's keys and clicks are dropped (the game does not run meanwhile) */
void hm_state_wait(unsigned ms)
{
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:(double)ms / 1000.0];
    for (;;) {
        @autoreleasepool {
            NSEvent *e = next_event(until);
            if (e == nil) {
                return;
            }
            switch (e.type) {
            case NSEventTypeKeyDown:
            case NSEventTypeKeyUp:
            case NSEventTypeFlagsChanged:
            case NSEventTypeLeftMouseDown:
            case NSEventTypeLeftMouseUp:
            case NSEventTypeRightMouseDown:
            case NSEventTypeRightMouseUp:
            case NSEventTypeOtherMouseDown:
            case NSEventTypeOtherMouseUp:
            case NSEventTypeScrollWheel:
                break;
            default:
                [NSApp sendEvent:e];
                break;
            }
        }
    }
}

/* the process ends for a restore's new one: as host_exit without the settings hook (civ64 saved the settings before
 * it started the new process, which may have written its own since) */
void hm_state_leave(int code)
{
    present_diag_log();
    stream_stop();
    sound_stop();
    close_files();
    exit(code);
}

/* ---- the app menu (the Windows window menu's items) -------------------------------------------------------------- */
/* HM_EDITIONS: mac_locate.h's editions (MAC_ED_WINDOWS .. MAC_ED_SNES, then MAC_ED_MUSIC) */
#define HM_EDITIONS 7
enum {
    CMD_INTEGER = 1, CMD_FIT, CMD_NEAREST, CMD_SHARP, CMD_SMOOTH, CMD_SCALENX, CMD_ASPECT, CMD_ASPECT_PLAY, CMD_CRT,
    CMD_FULL, CMD_ABOUT, CMD_SWITCH, CMD_ZOOM_OUT, CMD_ZOOM_DEF,
    CMD_ZOOM_IN, CMD_WHEEL, CMD_AUDIO, CMD_AUDIO_LAST = CMD_AUDIO + PAUDIO_SOURCES - 1, CMD_ONE,
    CMD_GFX, CMD_GFX_LAST = CMD_GFX + HM_GFX_STYLES - 1,           /* the graphics styles (host_macos.h HM_GFX_*) */
    CMD_EDITION, CMD_EDITION_LAST = CMD_EDITION + HM_EDITIONS - 1,  /* GAMEDATA-61: Choose Files, one an edition */
    CMD_STYLE_WIN31, CMD_STYLE_SYS7, CMD_STYLE_WINDOWLESS,          /* OPT-DISPLAY-MODEL-03: the window styles */
    CMD_NATIVE_MENU,                                                /* OPT-DISPLAY-NATIVE-MENU */
    CMD_POPUP, CMD_POPUP_LAST = CMD_POPUP + 2,                      /* MODERN-47: Popup Scale 1x..3x */
    CMD_TOOL, CMD_TOOL_LAST = CMD_TOOL + 2,                         /* MODERN-56: Tool Window Scale 1x..3x */
    CMD_STATE_SAVE, CMD_STATE_SAVE_LAST = CMD_STATE_SAVE + HM_STATE_SLOTS - 1,   /* FORUM-63 (state63) */
    CMD_STATE_LOAD, CMD_STATE_LOAD_LAST = CMD_STATE_LOAD + HM_STATE_SLOTS - 1,
    CMD_OPTIONS,                                                    /* "Options…" (host_options_mac.inc) */
    CMD_QUIT
};
static void options_show(void);
static int options_shots_wanted(void);         /* tests: a run that only renders the Options window (its file's end) */

static NSMenuItem *g_items[CMD_QUIT + 1];

/* FILTER-65 (host_options.inc opt_filter_ok): the filters in the list's order (Sharp pixels, Smooth, Smooth with crisp
 * edges, Scale2x / Scale3x); a row whose filter cannot change the picture shown now is grayed: Smooth with crisp
 * edges unless the picture is at an uneven scale, Smooth and Scale2x / Scale3x while the art's pixels are the
 * screen's (present_filter_effect) */
static const char *const g_filter_names[4] = {"Sharp pixels", "Smooth", "Smooth, crisp edges", "Scale2x / Scale3x"};

static int filter_row(int filter)
{
    return filter == PRESENT_SMOOTH ? 1 : filter == PRESENT_SHARP ? 2 : filter == PRESENT_SCALENX ? 3 : 0;
}

static int filter_ok(int row)
{
    const PresentLayout *L;
    if (row == 0) {
        return 1;
    }
    if (row == 2) {
        L = present_view_layout();
        return L != NULL && L->w > 0 && L->h > 0 && (L->sw % L->w != 0 || L->sh % L->h != 0);
    }
    return present_filter_effect();
}

static void mark(int cmd, int on)
{
    if (g_items[cmd] != nil) {
        g_items[cmd].state = on ? NSControlStateValueOn : NSControlStateValueOff;
    }
}

static void enable(int cmd, int on)
{
    if (g_items[cmd] != nil) {
        g_items[cmd].enabled = on ? YES : NO;
    }
}

void hm_update_menu(void)
{
    int policy;
    int filter;
    int aspect;
    int prof;
    if (g_items[CMD_INTEGER] == nil) {
        return;
    }
    present_get_options(&policy, &filter, &aspect);
    mark(CMD_INTEGER, policy != PRESENT_FIT);
    mark(CMD_FIT, policy == PRESENT_FIT);
    {
        int row;                               /* FILTER-65: the four filters, the chosen one marked */
        for (row = 0; row < 4; row++) {
            int cmd = row == 0 ? CMD_NEAREST : row == 1 ? CMD_SMOOTH : row == 2 ? CMD_SHARP : CMD_SCALENX;
            mark(cmd, filter_row(filter) == row);
            enable(cmd, filter_ok(row) || filter_row(filter) == row);
        }
    }
    mark(CMD_ASPECT, (aspect & PRESENT_ASPECT_4_3) != 0);
    mark(CMD_ASPECT_PLAY, (aspect & PRESENT_ASPECT_PLAY) != 0);
    mark(CMD_CRT, present_crt());
    mark(CMD_ONE, present_one_to_one());
    {
        int a;                                 /* OPT-AUDIO-CORE-01: the source in effect marked; one not ready grayed */
        for (a = 0; a < PAUDIO_SOURCES; a++) {
            mark(CMD_AUDIO + a, g_audio == a);
            enable(CMD_AUDIO + a, (hm_audio_ready(a) & PAUDIO_READY) == PAUDIO_READY);
        }
    }
    mark(CMD_FULL, g_full);
    for (prof = 0; prof < HM_GFX_STYLES; prof++) {
        /* the style to come marked (a pending switch already), one not in use this run grayed */
        int st = hm_graphics_state(prof);
        mark(CMD_GFX + prof, (st & HM_GFX_CHOSEN) != 0);
        enable(CMD_GFX + prof, (st & HM_GFX_READY) != 0);
    }
    for (prof = 0; prof < HM_EDITIONS; prof++) {
        enable(CMD_EDITION + prof, g_edition_hook != NULL);
    }
    for (prof = 0; prof < HM_STATE_SLOTS; prof++) {
        /* FORUM-63 (state63): each slot's number and what it holds (civ64's label hook; "empty"); a Load item of an
         * empty slot grayed, every item without civ64's hooks */
        char what[160];
        int used = 0;
        what[0] = '\0';
        if (g_state.label != NULL) {
            used = g_state.label(prof + 1, what, (int)sizeof what);
        }
        if (what[0] == '\0') {
            snprintf(what, sizeof what, "empty");
        }
        if (g_items[CMD_STATE_SAVE + prof] != nil) {
            NSString *t = [NSString stringWithFormat:@"%d   %@", prof + 1, from_utf8(what)];
            g_items[CMD_STATE_SAVE + prof].title = t;
            g_items[CMD_STATE_LOAD + prof].title = t;
        }
        enable(CMD_STATE_SAVE + prof, g_state.command != NULL);
        enable(CMD_STATE_LOAD + prof, g_state.command != NULL && used);
    }
    mark(CMD_ZOOM_DEF, pmap_level() == 0);      /* Zoom Out / In are one step each (the user's request of 2026-10-24) */
    mark(CMD_WHEEL, g_wheel_zoom);
    {
        /* OPT-DISPLAY-MODEL-03 (host_options.inc opt_refresh): the play style as chosen while it waits for the mouse;
         * a subtype as in effect, marked with Windowed only */
        PDisplayAxes di, de;
        int waits = hm_display(&di, &de);
        int style = waits ? di.style : de.style;
        mark(CMD_STYLE_WINDOWLESS, style == PDISPLAY_WINDOWLESS);
        mark(CMD_STYLE_WIN31, style == PDISPLAY_WINDOWED && de.subtype == PDISPLAY_WIN31);
        mark(CMD_STYLE_SYS7, style == PDISPLAY_WINDOWED && de.subtype == PDISPLAY_SYSTEM75);
        mark(CMD_NATIVE_MENU, waits ? di.menu : de.menu);
        enable(CMD_STYLE_WINDOWLESS, (g_display.caps & PDISPLAY_CAN_WINDOWLESS) != 0);
        enable(CMD_STYLE_SYS7, (g_display.caps & PDISPLAY_CAN_SYSTEM75) != 0);
        enable(CMD_NATIVE_MENU, (g_display.caps & PDISPLAY_CAN_MENU) != 0);
    }
    for (prof = 0; prof < 3; prof++) {
        /* MODERN-47 / MODERN-56: with 1:1 chosen */
        mark(CMD_POPUP + prof, present_popup_scale() == prof + 1);
        enable(CMD_POPUP + prof, present_one_to_one());
        mark(CMD_TOOL + prof, present_tool_scale() == prof + 1);
        enable(CMD_TOOL + prof, present_one_to_one());
    }
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    enable(CMD_ASPECT_PLAY, 0);
    enable(CMD_ZOOM_OUT, 0);
    enable(CMD_ZOOM_DEF, 0);
    enable(CMD_ZOOM_IN, 0);
    enable(CMD_WHEEL, 0);
#else
    /* 1:1 (unit ONE, the user's request of 2026-10-25): normal is the last level out while 1:1 applies */
    enable(CMD_ZOOM_OUT, pmap_level() > (present_one_to_one_active() ? 0 : PMAP_ZOOM_OUT));
    enable(CMD_ZOOM_IN, !pmap_in_refused());
#endif
}

static void settings_changed(void)
{
    if (g_settings_hook != NULL) {
        g_settings_hook();
    }
}

void hm_set_presentation(int policy, int filter, int aspect)
{
    present_set_options(policy, filter, aspect);
    refresh_cursor();
    hm_update_menu();
}

static void command(int cmd)
{
    int policy;
    int filter;
    int aspect;
    present_get_options(&policy, &filter, &aspect);
    if (cmd >= CMD_AUDIO && cmd <= CMD_AUDIO_LAST) {
        if (g_audio != cmd - CMD_AUDIO) {      /* OPT-AUDIO-CORE-02: the player's choice of a source */
            (void)hm_audio_choose(cmd - CMD_AUDIO);
        }
        return;
    }
    if (cmd >= CMD_GFX && cmd <= CMD_GFX_LAST) {
        (void)hm_graphics_choose(cmd - CMD_GFX);   /* the request, or the refusal (draft A 10.2) */
        return;
    }
    if (cmd >= CMD_EDITION && cmd <= CMD_EDITION_LAST) {
        (void)hm_edition_choose(cmd - CMD_EDITION);
        return;
    }
    if (cmd >= CMD_POPUP && cmd <= CMD_POPUP_LAST) {
        hm_choose_popup_scale(cmd - CMD_POPUP + 1);
        return;
    }
    if (cmd >= CMD_STATE_SAVE && cmd <= CMD_STATE_LOAD_LAST) {
        /* FORUM-63 (state63): a slot's item of "Save State" or "Load State" (civ64 does it at the game's next step) */
        int load = cmd >= CMD_STATE_LOAD;
        if (g_state.command != NULL) {
            g_state.command(load, cmd - (load ? CMD_STATE_LOAD : CMD_STATE_SAVE) + 1);
        }
        return;
    }
    if (cmd >= CMD_TOOL && cmd <= CMD_TOOL_LAST) {
        hm_choose_tool_scale(cmd - CMD_TOOL + 1);
        return;
    }
    switch (cmd) {
    case CMD_INTEGER:
        policy = PRESENT_INTEGER;
        break;
    case CMD_FIT:
        policy = PRESENT_FIT;
        break;
    case CMD_NEAREST:
        filter = PRESENT_NEAREST;
        break;
    case CMD_SHARP:
        filter = PRESENT_SHARP;
        break;
    case CMD_SMOOTH:                           /* FILTER-65 */
        filter = PRESENT_SMOOTH;
        break;
    case CMD_SCALENX:
        filter = PRESENT_SCALENX;
        break;
    case CMD_ASPECT:
        aspect ^= PRESENT_ASPECT_4_3;
        break;
    case CMD_ASPECT_PLAY:
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
        return;
#else
        aspect ^= PRESENT_ASPECT_PLAY;
        break;
#endif
    case CMD_CRT:
        hm_set_crt(!present_crt());
        if (g_crt_hook != NULL) {
            g_crt_hook(present_crt());
        }
        settings_changed();
        return;
    case CMD_ONE:                               /* 1:1: on or off, then remembered (civ64: the key one_to_one) */
        hm_set_one_to_one(!present_one_to_one());
        if (g_one_hook != NULL) {
            g_one_hook(present_one_to_one());
        }
        settings_changed();
        return;
    case CMD_ABOUT:
        about();
        return;
    case CMD_OPTIONS:
        options_show();
        return;
    case CMD_SWITCH:
        (void)player_profile(PRESENT_PROFILE_TOGGLE);
        return;
    case CMD_ZOOM_OUT:                          /* one step, or the reset: the chords' commands (host_win32.c) */
    case CMD_ZOOM_DEF:
    case CMD_ZOOM_IN:
        player_zoom(cmd == CMD_ZOOM_OUT ? PI_CMD_ZOOM_OUT : cmd == CMD_ZOOM_IN ? PI_CMD_ZOOM_IN : PI_CMD_ZOOM_RESET,
                    1, 0, 0, 0);
        return;
    case CMD_STYLE_WINDOWLESS:                  /* OPT-DISPLAY-MODEL-03: the window styles, one transition each */
        (void)hm_display_choose_style(1);
        return;
    case CMD_STYLE_WIN31:
        (void)hm_display_choose_subtype(PDISPLAY_WIN31);
        return;
    case CMD_STYLE_SYS7:
        (void)hm_display_choose_subtype(PDISPLAY_SYSTEM75);
        return;
    case CMD_NATIVE_MENU: {                     /* OPT-DISPLAY-NATIVE-MENU: on or off, from the choice as shown */
        PDisplayAxes di, de;
        int shown = hm_display(&di, &de) ? di.menu : de.menu;
        (void)hm_display_choose_native_menu(!shown);
        return;
    }
    case CMD_WHEEL:
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
        return;
#else
        hm_set_wheel_zoom(!g_wheel_zoom);
        if (g_wheel_hook != NULL) {
            g_wheel_hook(g_wheel_zoom);
        }
        return;
#endif
    case CMD_FULL:
        hm_set_fullscreen(!g_full);
        return;
    case CMD_QUIT:
        exit_request(HM_QUIT_SYSCOMMAND);
        return;
    default:
        return;
    }
    hm_set_presentation(policy, filter, aspect);
    if (cmd == CMD_ASPECT && g_aspect_hook != NULL) {
        g_aspect_hook((aspect & PRESENT_ASPECT_4_3) != 0);
    }
    if (cmd == CMD_ASPECT_PLAY && g_aspect_play_hook != NULL) {
        g_aspect_play_hook((aspect & PRESENT_ASPECT_PLAY) != 0);
    }
    settings_changed();
}

@interface CivMenuTarget : NSObject <NSMenuDelegate>
- (void)command:(NSMenuItem *)item;
@end
@implementation CivMenuTarget
- (void)command:(NSMenuItem *)item
{
    command((int)item.tag);
}
- (void)menuNeedsUpdate:(NSMenu *)menu
{
    (void)menu;
    hm_update_menu();
}
- (BOOL)validateMenuItem:(NSMenuItem *)item
{
    return item.enabled;
}
@end

static CivMenuTarget *g_menu_target;

static NSMenuItem *item(NSMenu *m, NSString *title, int cmd, NSString *key, NSEventModifierFlags mods)
{
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:title action:@selector(command:) keyEquivalent:key];
    it.target = g_menu_target;
    it.tag = cmd;
    it.keyEquivalentModifierMask = mods;
    [m addItem:it];
    g_items[cmd] = it;
    return it;
}

static NSMenu *submenu(NSMenu *parent, NSString *title)
{
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:title action:NULL keyEquivalent:@""];
    NSMenu *m = [[NSMenu alloc] initWithTitle:title];
    m.autoenablesItems = NO;
    m.delegate = g_menu_target;
    it.submenu = m;
    [parent addItem:it];
    return m;
}

/* The app menu "civ64" with the Windows window menu's items in its layout (extension HM: Full screen, Display, Map
 * zoom, Graphics, Audio (the ten audio sources of Options, in its order), About; Close becomes Quit), and the standard Hide, Hide Others, Show All
 * and Window menu.  The chords stay the arrival stage's own (Alt+Enter, Ctrl+Shift+Backspace, Ctrl+Shift+Minus, Plus,
 * 0 and Home), with the Control key as on Windows.  Unit MACB1 (the user's report of 2026-10-22: "Graphics switch short
 * cut does not work"): a Mac user presses Command for "Ctrl", and the Command key belongs to macOS, never to the game,
 * so the items also have the Mac's own equivalents with Command: Switch Graphics Shift+Command+Delete, the zoom
 * Command+Minus, Command+0 and Command+= (the Mac's usual zoom keys; macOS takes them before the game's keys; a Control
 * chord still goes through the hold rule unchanged); Full Screen Control+Command+F. */
static void hm_menu_build(void)
{
    NSMenu *bar = [[NSMenu alloc] init];
    NSMenuItem *appItem = [[NSMenuItem alloc] init];
    NSMenu *app = [[NSMenu alloc] initWithTitle:@"civ64"];
    NSMenu *display;
    NSMenu *zoom;
    NSMenu *graphics;
    NSMenuItem *winItem = [[NSMenuItem alloc] init];
    NSMenu *window = [[NSMenu alloc] initWithTitle:@"Window"];
    g_menu_target = [[CivMenuTarget alloc] init];
    app.autoenablesItems = NO;
    app.delegate = g_menu_target;
    [bar addItem:appItem];
    appItem.submenu = app;
    item(app, @"About " HOST_CAPTION, CMD_ABOUT, @"", 0);
    [app addItem:[NSMenuItem separatorItem]];
    item(app, @"Options…", CMD_OPTIONS, @",", NSEventModifierFlagCommand);   /* the macOS place of preferences */
    [app addItem:[NSMenuItem separatorItem]];
    {
        /* FORUM-63 (state63; host_win32.c state_menu_add): "Save State" and "Load State", one item a slot (their
         * texts: hm_update_menu); Control+Command+n saves, Control+Option+Command+n loads (the Windows chords
         * Control+F1..F5 and Control+Shift+F1..F5 also, in the game's window: state_key_down) */
        NSMenu *save = submenu(app, @"Save State");
        NSMenu *load = submenu(app, @"Load State");
        int k;
        for (k = 0; k < HM_STATE_SLOTS; k++) {
            NSString *n = [NSString stringWithFormat:@"%d", k + 1];
            item(save, n, CMD_STATE_SAVE + k, n, NSEventModifierFlagControl | NSEventModifierFlagCommand);
            item(load, n, CMD_STATE_LOAD + k, n,
                 NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagCommand);
        }
    }
    [app addItem:[NSMenuItem separatorItem]];
    item(app, @"Full Screen (Alt+Enter)", CMD_FULL, @"f", NSEventModifierFlagControl | NSEventModifierFlagCommand);
    display = submenu(app, @"Display");
    /* OPT-DISPLAY-MODEL-03: the window styles (radio), then OPT-DISPLAY-NATIVE-MENU's check; OS native windows are
     * not built on macOS (hm_native_windows_row) */
    item(display, @"Simulated Windows 3.1", CMD_STYLE_WIN31, @"", 0);
    item(display, @"Simulated Apple System 7", CMD_STYLE_SYS7, @"", 0);
    item(display, @"Windowless", CMD_STYLE_WINDOWLESS, @"", 0);
    [display addItem:[NSMenuItem separatorItem]];
    item(display, @"OS Native Menu", CMD_NATIVE_MENU, @"", 0);
    [display addItem:[NSMenuItem separatorItem]];
    item(display, @"Integer Scaling (Whole Steps)", CMD_INTEGER, @"", 0);
    item(display, @"Fit to Window", CMD_FIT, @"", 0);
    item(display, @"1:1 Pixels in Gameplay", CMD_ONE, @"", 0);   /* 1:1 (unit ONE): below Fit to Window */
    {
        /* MODERN-47 / MODERN-56: the factors of the popups and of the World Map and Status windows under 1:1 */
        NSMenu *popup = submenu(display, @"Popup Scale");
        NSMenu *tool = submenu(display, @"Tool Window Scale");
        int k;
        for (k = 0; k < 3; k++) {
            NSString *t = [NSString stringWithFormat:@"%dx", k + 1];
            item(popup, t, CMD_POPUP + k, @"", 0);
            item(tool, t, CMD_TOOL + k, @"", 0);
        }
    }
    [display addItem:[NSMenuItem separatorItem]];
    {
        /* FILTER-65: the Options dialog's Filter list */
        NSMenu *filters = submenu(display, @"Filter");
        item(filters, @"Sharp Pixels", CMD_NEAREST, @"", 0);
        item(filters, @"Smooth", CMD_SMOOTH, @"", 0);
        item(filters, @"Smooth, Crisp Edges", CMD_SHARP, @"", 0);
        item(filters, @"Scale2x / Scale3x", CMD_SCALENX, @"", 0);
    }
    [display addItem:[NSMenuItem separatorItem]];
    item(display, @"CRT Scanlines", CMD_CRT, @"", 0);
    [display addItem:[NSMenuItem separatorItem]];
    item(display, @"4:3 Aspect Ratio for 320 x 200 DOS Intro Screens", CMD_ASPECT, @"", 0);
    item(display, @"4:3 Aspect Ratio for 320 x 200 DOS Gameplay", CMD_ASPECT_PLAY, @"", 0);
    zoom = submenu(app, @"Map Zoom");
    item(zoom, @"Zoom Out", CMD_ZOOM_OUT, @"-", NSEventModifierFlagCommand);
    item(zoom, @"Normal Zoom", CMD_ZOOM_DEF, @"0", NSEventModifierFlagCommand);
    item(zoom, @"Zoom In", CMD_ZOOM_IN, @"=", NSEventModifierFlagCommand);
    [zoom addItem:[NSMenuItem separatorItem]];
    item(zoom, @"Mouse Wheel Zooms Map", CMD_WHEEL, @"", 0);
    graphics = submenu(app, @"Graphics");
    {
        /* the graphics styles (host_options.inc's cards, radio-style; one not in use this run grayed).  Hook point: a
         * later unit adds its styles (Modern, Custom) to this list after them */
        static NSString *const names[HM_GFX_STYLES] = {@"Windows", @"DOS VGA", @"DOS EGA", @"Amiga", @"Atari ST",
                                                       @"PC-98", @"SNES"};
        static const int order[HM_GFX_STYLES] = {HM_GFX_WINDOWS, HM_GFX_DOS_VGA, HM_GFX_DOS_EGA, HM_GFX_AMIGA,
                                                 HM_GFX_ATARI_ST, HM_GFX_PC98, HM_GFX_SNES};
        int k;
        for (k = 0; k < HM_GFX_STYLES; k++) {
            item(graphics, names[order[k]], CMD_GFX + order[k], @"", 0);
        }
    }
    [graphics addItem:[NSMenuItem separatorItem]];
    item(graphics, @"Switch Graphics", CMD_SWITCH, @"\x7f", NSEventModifierFlagShift | NSEventModifierFlagCommand);
    [graphics addItem:[NSMenuItem separatorItem]];
    {
        /* GAMEDATA-61: each edition's files, copied into GameData for the next start (mac_locate_edition_choose) */
        static NSString *const editions[HM_EDITIONS - 1] = {@"Windows", @"DOS", @"Amiga", @"Atari ST", @"PC-98",
                                                            @"SNES"};
        NSMenu *files = submenu(graphics, @"Choose Files");
        int k;
        for (k = 0; k < HM_EDITIONS - 1; k++) {
            item(files, [NSString stringWithFormat:@"%@ Files…", editions[k]], CMD_EDITION + k, @"", 0);
        }
    }
    {
        /* OPT-AUDIO-CORE-01: the audio sources, the Windows Options rows' names in their order (host_options.inc) */
        static NSString *const names[PAUDIO_SOURCES] = {
            @"Windows", @"DOS IBM Sounds", @"DOS Tandy sounds", @"DOS AdLib/Sound Blaster",
            @"DOS Roland MT-32 MIDI board", @"Amiga", @"Atari ST", @"SNES", @"NEC PC-98", @"Custom"};
        NSMenu *audio = submenu(app, @"Audio");
        int a;
        for (a = 0; a < PAUDIO_SOURCES; a++) {
            item(audio, names[a], CMD_AUDIO + a, @"", 0);
        }
    }
    [app addItem:[NSMenuItem separatorItem]];
    [app addItemWithTitle:@"Hide civ64" action:@selector(hide:) keyEquivalent:@"h"];
    {
        NSMenuItem *o = [app addItemWithTitle:@"Hide Others" action:@selector(hideOtherApplications:)
                                keyEquivalent:@"h"];
        o.keyEquivalentModifierMask = NSEventModifierFlagOption | NSEventModifierFlagCommand;
    }
    [app addItemWithTitle:@"Show All" action:@selector(unhideAllApplications:) keyEquivalent:@""];
    [app addItem:[NSMenuItem separatorItem]];
    item(app, @"Quit civ64", CMD_QUIT, @"q", NSEventModifierFlagCommand);
    [bar addItem:winItem];
    winItem.submenu = window;
    [window addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [window addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
    NSApp.mainMenu = bar;
    NSApp.windowsMenu = window;
    hm_update_menu();
}

/* ---- unit MAC3: the game's menus mirrored in the macOS menu bar (the user's decision of 2026-10-22: "Mirror the
 * game's menus in the macOS menu bar and keep the Win 3.1 menu bar in the game window as it is (no layout change).")
 *
 * The game's menu (MENU 128 of its map window, with the texts and states the game sets: EnableMenuItem,
 * CheckMenuItem, ModifyMenu) stays where Windows 3.1 has it, on the emulated window, and works as before; the menu
 * bar shows the same menus between the app menu and Window.  Read only: the bar's titles are taken from w16's menu
 * of the visible top-level window that has one (the menu owner), checked at every pump and rebuilt when they
 * change; a menu's items are taken as it opens (menuNeedsUpdate), so grayed, disabled and checked items and the
 * texts are the game's of that moment (the game is paused while a menu is open, PAU1).  An item that is grayed or
 * disabled, or every item while the owner window is disabled (the game's modal dialogs), cannot be chosen, as in the
 * emulated menu.  A chosen item does what the emulated menu loop does with a chosen item (user_menutrack.c): it posts
 * WM_COMMAND(id, 0) to the owner, ahead of the input, at the game's next input sync (host_poll_event), not while
 * the emulated menu loop runs; the game handles none of WM_INITMENU, WM_INITMENUPOPUP or WM_MENUSELECT (user_menu.c),
 * which the emulated loop sends and this path leaves out.  Accelerator texts after a tab show in parentheses; no
 * key equivalent is given, so the keys still reach the game's own accelerators.  Without the observer (the test
 * variant CheckedNoObs) there is no mirror. */
#if CIV_OBSERVER
#define HM_WM_COMMAND 0x0111u
#define HM_MF_GRAYED 0x0001u
#define HM_MF_DISABLED 0x0002u
#define HM_MF_CHECKED 0x0008u
#define HM_MF_POPUP 0x0010u
#define HM_MF_BYPOSITION 0x0400u
#define HM_MF_SEPARATOR 0x0800u
#define HM_WS_DISABLED 0x08000000u
#define HM_GAME_MENUS 16

static NSMenuItem *g_game_titles[HM_GAME_MENUS];
static int g_game_n;
static char g_game_sig[1024];            /* the bar's titles and owner as last mirrored */
static uint16_t g_game_owner;
static uint16_t g_game_hmenu;
/* PERF-68: the owner, its menu and w16's menu generation at the last look (game_menu_sync: nothing of the titles
 * can have changed while all three stand, host_win32.c game_menu_sync) */
static int g_game_seen;
static uint16_t g_game_seen_owner;
static uint16_t g_game_seen_hmenu;
static uint32_t g_game_seen_gen;
static uint16_t g_menu_cmd;              /* a chosen command waiting for the next input sync, 0: none */
static uint16_t g_menu_cmd_hwnd;
static uint32_t g_menu_cmds;             /* commands posted (tests) */

/* the visible top-level window with a menu: 0 when there is none (the intro, the title, Birth) */
static uint16_t game_menu_owner(void)
{
    uint16_t desk = w16_wnd_desktop();
    uint16_t h;
    for (h = desk != 0u ? w16_wnd_first_child(desk) : 0u; h != 0u; h = w16_wnd_next(h)) {
        if (w16_wnd_visible(h) && w16_GetMenu(h) != 0u) {
            return h;
        }
    }
    return 0u;
}

/* an item's title: its display text ('&' removed, cut at the tab) and the accelerator text after the tab */
static NSString *game_item_title(const char *raw)
{
    char shown[256];
    int mn = -1;
    const char *tab = raw != NULL ? strchr(raw, '\t') : NULL;
    NSString *t;
    (void)w16_menu_display(raw != NULL ? raw : "", shown, (int)sizeof shown, &mn);
    t = from_1252(shown);
    if (tab != NULL && tab[1] != '\0') {
        t = [NSString stringWithFormat:@"%@ (%@)", t, from_1252(tab + 1)];
    }
    return t;
}

@interface CivGameMenuTarget : NSObject <NSMenuDelegate>
- (void)choose:(NSMenuItem *)item;
@end

static CivGameMenuTarget *g_game_target;

static void game_menu_fill(NSMenu *m, uint16_t hmenu, int owner_enabled)
{
    int n = w16_menu_count(hmenu);
    int i;
    [m removeAllItems];
    for (i = 0; i < n; i++) {
        int flags = w16_menu_item_flags(hmenu, (uint16_t)i, HM_MF_BYPOSITION);
        int32_t id = w16_menu_item_id(hmenu, (uint16_t)i);
        NSMenuItem *it;
        if (flags < 0) {
            continue;
        }
        if ((flags & HM_MF_SEPARATOR) != 0) {
            [m addItem:[NSMenuItem separatorItem]];
            continue;
        }
        it = [[NSMenuItem alloc] initWithTitle:game_item_title(w16_menu_item_text(hmenu, (uint16_t)i, HM_MF_BYPOSITION))
                                        action:NULL
                                 keyEquivalent:@""];
        it.enabled = owner_enabled && (flags & (HM_MF_GRAYED | HM_MF_DISABLED)) == 0;
        it.state = (flags & HM_MF_CHECKED) != 0 ? NSControlStateValueOn : NSControlStateValueOff;
        if ((flags & HM_MF_POPUP) != 0 && id > 0) {
            NSMenu *sub = [[NSMenu alloc] initWithTitle:it.title];
            sub.autoenablesItems = NO;
            game_menu_fill(sub, (uint16_t)id, owner_enabled);
            it.submenu = sub;
        } else if (id >= 0) {
            it.action = @selector(choose:);
            it.target = g_game_target;
            it.tag = id;
        }
        [m addItem:it];
    }
}

@implementation CivGameMenuTarget
- (void)choose:(NSMenuItem *)item
{
    g_menu_cmd = (uint16_t)item.tag;
    g_menu_cmd_hwnd = g_game_owner;
}
- (void)menuNeedsUpdate:(NSMenu *)menu
{
    int i;
    uint16_t owner = game_menu_owner();
    for (i = 0; i < g_game_n; i++) {
        if (g_game_titles[i].submenu == menu) {
            int32_t popup = owner != 0u ? w16_menu_item_id(w16_GetMenu(owner), (uint16_t)i) : -1;
            if (owner == g_game_owner && popup > 0) {
                game_menu_fill(menu, (uint16_t)popup, (w16_wnd_style(owner) & HM_WS_DISABLED) == 0u);
            } else {
                [menu removeAllItems];
            }
        }
    }
}
@end

/* the bar's titles: rebuilt when the owner, its menu or a title changed; OPT-DISPLAY-NATIVE-MENU: w16's want first */
static void game_menu_sync(void)
{
    char sig[1024];
    native_menu_sync();
    size_t used = 0u;
    uint16_t owner = game_menu_owner();
    uint16_t hmenu = owner != 0u ? w16_GetMenu(owner) : 0u;
    uint32_t gen = w16_menu_generation();
    int n;
    int i;
    NSMenu *bar;
    /* PERF-68: this runs at every poll of the game (pump_ex).  The titles' text below is read from w16's menus,
     * which change only with the generation (user_menu.c: a menu made, destroyed or modified), and whose menu the
     * bar's is follows the owner and its menu: while all three stand the signature below is the last one, and is not
     * made again.  (A look without a main menu yet is not remembered: the first one with it builds, as before.) */
    if (g_game_seen && owner == g_game_seen_owner && hmenu == g_game_seen_hmenu && gen == g_game_seen_gen) {
        return;
    }
    bar = NSApp.mainMenu;
    if (bar == nil) {
        return;
    }
    g_game_seen = 1;
    g_game_seen_owner = owner;
    g_game_seen_hmenu = hmenu;
    g_game_seen_gen = gen;
    n = hmenu != 0u ? w16_menu_count(hmenu) : 0;
    used = (size_t)snprintf(sig, sizeof sig, "%u/%u/%d", (unsigned)owner, (unsigned)hmenu, n);
    for (i = 0; i < n && used < sizeof sig; i++) {
        const char *t = w16_menu_item_text(hmenu, (uint16_t)i, HM_MF_BYPOSITION);
        used += (size_t)snprintf(sig + used, sizeof sig - used, "|%s", t != NULL ? t : "");
    }
    if (strcmp(sig, g_game_sig) == 0) {
        return;
    }
    memcpy(g_game_sig, sig, sizeof sig);
    for (i = 0; i < g_game_n; i++) {
        [bar removeItem:g_game_titles[i]];
        g_game_titles[i] = nil;
    }
    g_game_n = 0;
    g_game_owner = owner;
    g_game_hmenu = hmenu;
    if (g_game_target == nil) {
        g_game_target = [[CivGameMenuTarget alloc] init];
    }
    for (i = 0; i < n && g_game_n < HM_GAME_MENUS; i++) {
        int flags = w16_menu_item_flags(hmenu, (uint16_t)i, HM_MF_BYPOSITION);
        NSMenuItem *it;
        NSMenu *sub;
        if (flags < 0 || (flags & HM_MF_SEPARATOR) != 0 || (flags & HM_MF_POPUP) == 0) {
            continue;                          /* the game's bar has only popups (a command on the bar: not mirrored) */
        }
        it = [[NSMenuItem alloc] initWithTitle:game_item_title(w16_menu_item_text(hmenu, (uint16_t)i, HM_MF_BYPOSITION))
                                        action:NULL
                                 keyEquivalent:@""];
        sub = [[NSMenu alloc] initWithTitle:it.title];
        sub.autoenablesItems = NO;
        sub.delegate = g_game_target;
        [sub addItemWithTitle:@"" action:NULL keyEquivalent:@""];   /* filled as it opens */
        it.submenu = sub;
        [bar insertItem:it atIndex:(NSInteger)(1 + g_game_n)];        /* after the app menu, before Window */
        g_game_titles[g_game_n++] = it;
    }
}

/* the chosen command, at an input sync of the game (host_poll_event) */
static void game_menu_post(void)
{
    uint16_t id = g_menu_cmd;
    uint16_t hwnd = g_menu_cmd_hwnd;
    if (id == 0u || w16_sys_loop_active()) {
        return;                                /* none, or the emulated menu loop runs: later */
    }
    g_menu_cmd = 0u;
    if (hwnd != 0u && w16_wnd_is_window(hwnd) && w16_GetMenu(hwnd) == g_game_hmenu &&
        (w16_wnd_style(hwnd) & HM_WS_DISABLED) == 0u) {
        int st = w16_menu_command_state(g_game_hmenu, id);
        if (st == 0) {                         /* still enabled */
            (void)w16_queue_post(hwnd, HM_WM_COMMAND, id, 0u);
            g_menu_cmds++;
        }
    }
}

/* ---- OPT-DISPLAY-NATIVE-MENU (host_win32.c game_menu_track, game_menu_key): the OS native game menu's loop ----
 * While w16 shows the game's bars natively (native_menu_sync) the window has no bar to click; the macOS menu bar's
 * mirror (above) takes the clicks.  From the keyboard (Alt or F10; Alt with a letter) w16 runs this loop where its
 * own would run (inside the owner's DefWindowProc, w16_native_menu_track_fn): the game's menu bar as a pop-up NSMenu
 * at the window's top-left corner (Alt+letter: the bar menu of that mnemonic only, none: no menu, as Windows 3.1's
 * SC_KEYMENU with an unknown letter), made from w16's model (w16_native_menu_item) as it is now.  While it is open a
 * timer steps the game's due messages (w16_native_menu_idle), so the game's time goes on (no PAU1 pause), and the
 * pump leaves AppKit's events to the menu's own loop.  The chosen command goes back to w16, which posts it as its own
 * menu does.  The keys the game had queued before the loop (native_menu_key): Escape, Alt and F10 close the menu (an
 * NSMenu takes no synthetic keys); the others are dropped. */
static NSMenu *g_nm_menu;
static uint16_t g_nm_chosen;

@interface CivNativeMenuTarget : NSObject
- (void)choose:(NSMenuItem *)item;
- (void)step:(NSTimer *)timer;
@end

static CivNativeMenuTarget *g_nm_target;

@implementation CivNativeMenuTarget
- (void)choose:(NSMenuItem *)item
{
    g_nm_chosen = (uint16_t)item.tag;
}
- (void)step:(NSTimer *)timer
{
    (void)timer;
    if (g_nm_tracking && !w16_native_menu_idle()) {
        [g_nm_menu cancelTracking];            /* the owner went, the capture was taken, or WM_QUIT */
    }
}
@end

/* a w16 menu as an NSMenu: its items in order, popups below (at most four levels), grayed, disabled and checked */
static NSMenu *native_menu_make(uint16_t hmenu, int depth, NSString *title)
{
    NSMenu *m = [[NSMenu alloc] initWithTitle:title];
    int pos;
    m.autoenablesItems = NO;
    for (pos = 0;; pos++) {
        uint16_t flags = 0u;
        uint16_t id = 0u;
        char text[80];
        NSMenuItem *it;
        if (!w16_native_menu_item(hmenu, pos, &flags, &id, text, (int)sizeof text)) {
            break;
        }
        if ((flags & HM_MF_SEPARATOR) != 0u) {
            [m addItem:[NSMenuItem separatorItem]];
            continue;
        }
        it = [[NSMenuItem alloc] initWithTitle:game_item_title(text) action:NULL keyEquivalent:@""];
        it.enabled = (flags & (HM_MF_GRAYED | HM_MF_DISABLED)) == 0u;
        it.state = (flags & HM_MF_CHECKED) != 0u ? NSControlStateValueOn : NSControlStateValueOff;
        if ((flags & HM_MF_POPUP) != 0u) {
            if (depth < 3) {
                it.submenu = native_menu_make(id, depth + 1, it.title);
            }
        } else {
            it.action = @selector(choose:);
            it.target = g_nm_target;
            it.tag = id;
        }
        [m addItem:it];
    }
    return m;
}

/* the bar's popup whose mnemonic is ch (ASCII case ignored), nil when none */
static NSMenu *native_menu_of(uint16_t hmenu, int ch)
{
    int pos;
    for (pos = 0;; pos++) {
        uint16_t flags = 0u;
        uint16_t id = 0u;
        char text[80];
        char shown[80];
        int mn = -1;
        if (!w16_native_menu_item(hmenu, pos, &flags, &id, text, (int)sizeof text)) {
            return nil;
        }
        if ((flags & HM_MF_POPUP) == 0u || (flags & (HM_MF_GRAYED | HM_MF_DISABLED)) != 0u) {
            continue;
        }
        (void)w16_menu_display(text, shown, (int)sizeof shown, &mn);
        if (mn >= 0 && mn < (int)sizeof shown && shown[mn] != '\0' &&
            tolower((unsigned char)shown[mn]) == tolower(ch & 0xFF)) {
            return native_menu_make(id, 1, game_item_title(text));
        }
    }
}

static uint16_t native_menu_track(int by_mouse, int ch)
{
    uint16_t hmenu = 0u;
    uint32_t gen = 0u;
    NSMenu *menu;
    if (g_nm_tracking || g_view == nil || g_win == nil || !g_win.visible || w16_native_menu(&hmenu, &gen) == 0u ||
        hmenu == 0u) {
        return 0u;
    }
    if (g_nm_target == nil) {
        g_nm_target = [[CivNativeMenuTarget alloc] init];
    }
    menu = !by_mouse && ch != 0 ? native_menu_of(hmenu, ch) : native_menu_make(hmenu, 0, @"");
    if (menu == nil || menu.numberOfItems == 0) {
        return 0u;
    }
    g_nm_tracking = 1;
    g_nm_chosen = 0u;
    g_nm_menu = menu;
    if (w16_native_menu_idle()) {              /* a first step: the keys the game had queued go to the loop first */
        NSTimer *timer = [NSTimer timerWithTimeInterval:0.015 target:g_nm_target selector:@selector(step:)
                                               userInfo:nil repeats:YES];
        [NSRunLoop.currentRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
        if (g_nm_menu != nil) {
            [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0.0, 0.0) inView:g_view];
        }
        [timer invalidate];
    }
    g_nm_menu = nil;
    g_nm_tracking = 0;
    return g_nm_chosen;
}

static void native_menu_key(uint16_t message, uint16_t vk, uint32_t lparam)
{
    (void)lparam;
    if (g_nm_tracking && g_nm_menu != nil && (message == 0x0100u || message == 0x0104u) &&
        (vk == 0x1Bu || vk == 0x12u || vk == 0x79u)) {   /* WM_(SYS)KEYDOWN of Escape, Alt, F10 */
        [g_nm_menu cancelTracking];
        g_nm_menu = nil;                       /* before the pop-up opened: it does not open */
    }
}
#endif

/* ---- the application and its delegates ---------------------------------------------------------------------------- */
@interface CivAppDelegate : NSObject <NSApplicationDelegate>
@end
@implementation CivAppDelegate
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender
{
    (void)sender;
    exit_request(HM_QUIT_SYSCOMMAND);          /* the Dock's Quit, a logout: the Close path (returns only on Cancel) */
    return NSTerminateCancel;
}
@end

static CivAppDelegate *g_app_delegate;

/* PAU1 on macOS: the menu bar's tracking (any of its menus) and the window's live resize run AppKit's loops on the
 * game's thread; each is a pause, with the current picture shown first (TLD) */
static void menu_began(NSNotification *n)
{
    (void)n;
    view_current();
    hm_update_menu();
    hm_pause_begin();
}

static void menu_ended(NSNotification *n)
{
    (void)n;
    hm_pause_end();
}

void hm_init_app(void)
{
    static int done;
    if (done) {
        return;
    }
    done = 1;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:options_shots_wanted() ? NSApplicationActivationPolicyProhibited
                                                          : NSApplicationActivationPolicyRegular];
        g_app_delegate = [[CivAppDelegate alloc] init];
        NSApp.delegate = g_app_delegate;
        hm_menu_build();
        [NSApp finishLaunching];
        [NSNotificationCenter.defaultCenter addObserverForName:NSMenuDidBeginTrackingNotification
                                                        object:NSApp.mainMenu
                                                         queue:nil
                                                    usingBlock:^(NSNotification *n) { menu_began(n); }];
        [NSNotificationCenter.defaultCenter addObserverForName:NSMenuDidEndTrackingNotification
                                                        object:NSApp.mainMenu
                                                         queue:nil
                                                    usingBlock:^(NSNotification *n) { menu_ended(n); }];
        [NSApp activateIgnoringOtherApps:YES];
    }
}

int hm_pick(const char *title, int kind, char *out, size_t n)
{
    NSOpenPanel *p;
    hm_init_app();
    p = [NSOpenPanel openPanel];
    p.message = from_utf8(title);
    p.canChooseFiles = YES;
    p.canChooseDirectories = YES;
    p.allowsMultipleSelection = NO;
    p.prompt = @"Choose";
    (void)kind;
    [NSApp activateIgnoringOtherApps:YES];
    if ([p runModal] != NSModalResponseOK || p.URL == nil) {
        return 0;
    }
    if ((size_t)snprintf(out, n, "%s", p.URL.fileSystemRepresentation) >= n) {
        return 0;
    }
    return 1;
}

/* ---- the window ----------------------------------------------------------------------------------------------- */
@interface CivWindowDelegate : NSObject <NSWindowDelegate>
@end

static CivWindowDelegate *g_win_delegate;
static char g_want_frame[256];
static int g_want_max;
static NSString *g_windowed_frame;       /* the frame full screen returns to */
static uint32_t g_tick_hz;

static void tick_clock(int force)
{
    NSScreen *s = g_win != nil && g_win.screen != nil ? g_win.screen : NSScreen.mainScreen;
    uint32_t hz = 60u;
    if (s != nil) {
        NSInteger f = s.maximumFramesPerSecond;
        hz = f > 1 ? (uint32_t)f : 60u;
    }
    if (hz != g_tick_hz || force) {
        g_tick_hz = hz;
        present_set_tick_clock(PRESENT_TICK_HOST, (uint32_t)((1000000u + hz / 2u) / hz));
    }
}

/* PERF-68 (outside item 5): no part of the window can be seen (minimised, wholly covered, on a Space not shown, the
 * application hidden, the display asleep): the presentation draws nothing meanwhile and the whole client once when
 * it can be seen again (present.h present_set_occluded).  What reads the layer meanwhile sees the last picture shown
 * before: the Dock's tile of the minimised window keeps the picture of the moment it was minimised (its live update
 * would cost the whole drawing that the minimise saves), and a window capture of a covered window shows the picture
 * of the moment it was covered.  Mission Control shows a window it lays out, which makes it visible (its occlusion
 * state), so it is drawn again there (not observed here: inferred from the state's definition) */
static int g_occluded;

static void occlusion_sync(void)
{
    int o = g_win != nil && (g_win.isMiniaturized || (g_win.occlusionState & NSWindowOcclusionStateVisible) == 0);
    if (o != g_occluded) {
        g_occluded = o;
        present_set_occluded(o);
    }
}

@implementation CivWindowDelegate
- (BOOL)windowShouldClose:(NSWindow *)sender
{
    (void)sender;
    exit_request(HM_QUIT_WM_CLOSE);
    return NO;
}
- (void)windowDidChangeOcclusionState:(NSNotification *)n
{
    (void)n;
    occlusion_sync();                          /* PERF-68 (outside item 5) */
}
- (void)windowDidMiniaturize:(NSNotification *)n
{
    (void)n;
    occlusion_sync();
}
- (void)windowDidDeminiaturize:(NSNotification *)n
{
    (void)n;
    occlusion_sync();
}
- (void)windowDidResize:(NSNotification *)n
{
    (void)n;
    (void)view_resize();
    refresh_cursor();
}
- (void)windowWillStartLiveResize:(NSNotification *)n
{
    (void)n;
    view_current();
    hm_pause_begin();
}
- (void)windowDidEndLiveResize:(NSNotification *)n
{
    (void)n;
    hm_pause_end();
    if (!g_full) {
        settings_changed();
    }
}
- (void)windowDidMove:(NSNotification *)n
{
    (void)n;
    tick_clock(0);
    screen_sync();
    if (!g_full) {
        settings_changed();
    }
}
- (void)windowDidChangeScreen:(NSNotification *)n
{
    (void)n;
    tick_clock(1);
    screen_sync();
}
- (void)windowDidChangeBackingProperties:(NSNotification *)n
{
    (void)n;
    (void)view_resize();
    refresh_cursor();
}
- (void)windowDidBecomeKey:(NSNotification *)n
{
    (void)n;
    release_stale_keys();
}
- (void)windowDidResignKey:(NSNotification *)n
{
    (void)n;
    focus_lost();
}
- (void)windowWillEnterFullScreen:(NSNotification *)n
{
    (void)n;
    g_windowed_frame = g_win.stringWithSavedFrame;
    g_full = 1;
    hm_update_menu();
}
- (void)windowDidEnterFullScreen:(NSNotification *)n
{
    (void)n;
    release_stale_keys();
    (void)view_resize();
    settings_changed();
}
- (void)windowWillExitFullScreen:(NSNotification *)n
{
    (void)n;
    g_full = 0;
    hm_update_menu();
}
- (void)windowDidExitFullScreen:(NSNotification *)n
{
    (void)n;
    release_stale_keys();
    (void)view_resize();
    settings_changed();
}
- (NSSize)windowWillResize:(NSWindow *)sender toSize:(NSSize)frameSize
{
    (void)sender;
    return frameSize;
}
@end

@implementation CivView
- (BOOL)isFlipped
{
    return YES;
}
- (BOOL)acceptsFirstResponder
{
    return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent *)e
{
    (void)e;
    return YES;
}
- (BOOL)wantsUpdateLayer
{
    return YES;
}
- (void)updateLayer
{
}
- (void)updateTrackingAreas
{
    NSArray<NSTrackingArea *> *old = [self.trackingAreas copy];
    for (NSTrackingArea *t in old) {
        [self removeTrackingArea:t];
    }
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:NSZeroRect
                                   options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow |
                                           NSTrackingInVisibleRect | NSTrackingCursorUpdate |
                                           NSTrackingMouseEnteredAndExited
                                     owner:self
                                  userInfo:nil]];
    [super updateTrackingAreas];
}
/* unit MACB2 (the user's report of 2026-10-23: "the problem occurs when I let go shift and cmd ... on my keyboard"):
 * a key with Command is the Mac's (a menu's key equivalent such as Shift+Command+Delete, or nothing), and AppKit
 * offers it here first, before the menu bar takes it; the Shift, Control or Option press the arrival stage holds
 * back belongs to it, so it never reaches the game, not at its release either (a lone key ended the intro) */
- (BOOL)performKeyEquivalent:(NSEvent *)e
{
    if (e.type == NSEventTypeKeyDown && (e.modifierFlags & NSEventModifierFlagCommand) != 0) {
        pi_arrive_host_shortcut();
    }
    return [super performKeyEquivalent:e];
}
- (void)keyDown:(NSEvent *)e
{
    if ((e.modifierFlags & NSEventModifierFlagCommand) != 0) {
        return;                                /* Command combinations are the Mac's (menus), never the game's */
    }
    if (state_key_down(e)) {
        return;                                /* FORUM-63 (state63): a Save State shortcut */
    }
    key_down(e);
}
- (void)keyUp:(NSEvent *)e
{
    if ((e.modifierFlags & NSEventModifierFlagCommand) != 0 || state_key_up(e)) {
        return;
    }
    key_up(e);
}
- (void)flagsChanged:(NSEvent *)e
{
    flags_changed(e);
}
- (void)mouse:(NSEvent *)e type:(uint16_t)type
{
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    double s = backing();
    PiOut o;
    int32_t hx = (int32_t)floor(p.x * s);
    int32_t hy = (int32_t)floor(p.y * s);
    uint16_t mk = (uint16_t)(g_buttons | ((e.modifierFlags & NSEventModifierFlagShift) ? 0x04u : 0u) |
                             ((e.modifierFlags & NSEventModifierFlagControl) ? 0x08u : 0u));
    pi_arrive_mouse(type, hx, hy, mk, &o);
    arrived(&o);
    if (NSPointInRect(p, self.bounds)) {
        cursor_show_at(hx, hy, 0);
    } else {
        [NSCursor.arrowCursor set];            /* unit MACB1: outside the play area the system's arrow (a drag too) */
        g_menu_shown = 0;
    }
}
- (void)mouseMoved:(NSEvent *)e
{
    [self mouse:e type:HOST_EV_MOUSEMOVE];
}
- (void)mouseDragged:(NSEvent *)e
{
    [self mouse:e type:HOST_EV_MOUSEMOVE];
}
- (void)rightMouseDragged:(NSEvent *)e
{
    [self mouse:e type:HOST_EV_MOUSEMOVE];
}
- (void)mouseDown:(NSEvent *)e
{
    g_buttons |= 0x01u;
    [self mouse:e type:HOST_EV_LBUTTONDOWN];
}
- (void)mouseUp:(NSEvent *)e
{
    g_buttons &= (uint16_t)~0x01u;
    [self mouse:e type:HOST_EV_LBUTTONUP];
}
- (void)rightMouseDown:(NSEvent *)e
{
    g_buttons |= 0x02u;
    [self mouse:e type:HOST_EV_RBUTTONDOWN];
}
- (void)rightMouseUp:(NSEvent *)e
{
    g_buttons &= (uint16_t)~0x02u;
    [self mouse:e type:HOST_EV_RBUTTONUP];
}
- (void)scrollWheel:(NSEvent *)e
{
    NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
    double s = backing();
    PiOut o;
    double d = e.hasPreciseScrollingDeltas ? e.scrollingDeltaY * 4.0 : e.scrollingDeltaY * 120.0;
    if (!g_wheel_zoom) {
        pi_arrive_wheel_clear();
        return;
    }
    if (d > 32767.0) {
        d = 32767.0;
    } else if (d < -32767.0) {
        d = -32767.0;
    }
    if ((int16_t)d == 0) {
        return;
    }
    pi_arrive_wheel((int32_t)floor(p.x * s), (int32_t)floor(p.y * s), (int16_t)d, &o);
    arrived(&o);
}
- (void)cursorUpdate:(NSEvent *)e
{
    (void)e;
    cursor_show(1);
}
- (void)mouseEntered:(NSEvent *)e
{
    (void)e;
    cursor_show(1);
}
/* unit MACB1 (the user's report of 2026-10-22: "outside the play windows cursor does not return to default OS cursor"):
 * the back end sets the game's cursor itself, so AppKit does not put the arrow back when the pointer leaves */
- (void)mouseExited:(NSEvent *)e
{
    (void)e;
    [NSCursor.arrowCursor set];
    g_menu_shown = 0;
}
@end

void hm_set_placement(const char *frame, int maximized)
{
    snprintf(g_want_frame, sizeof g_want_frame, "%s", frame != NULL ? frame : "");
    g_want_max = maximized != 0;
}

int hm_placement(char *frame, size_t n, int *maximized)
{
    NSString *f;
    if (g_win == nil) {
        return 0;
    }
    f = g_full ? g_windowed_frame : g_win.stringWithSavedFrame;
    if (f == nil || (size_t)snprintf(frame, n, "%s", f.UTF8String) >= n) {
        return 0;
    }
    *maximized = !g_full && g_win.zoomed;
    return 1;
}

/* the largest k <= 8 whose window (640k x 480k device pixels and the title bar) fits the main screen's visible area */
static int fit_scale(void)
{
    NSScreen *s = NSScreen.mainScreen;
    int k;
    double b;
    if (s == nil) {
        return 1;
    }
    b = s.backingScaleFactor;
    for (k = 8; k > 1; k--) {
        NSRect r = [NSWindow frameRectForContentRect:NSMakeRect(0, 0, HM_W * k / b, HM_H * k / b)
                                           styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                     NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable];
        if (r.size.width <= s.visibleFrame.size.width && r.size.height <= s.visibleFrame.size.height) {
            return k;
        }
    }
    return 1;
}

int hm_create_window(int scale, int cw, int ch, int fullscreen)
{
    return hm_create_window_ex(scale, cw, ch, fullscreen, 1);
}

/* FORUM-63 (state63): visible 0 makes the window hidden (a restore's), hm_state_reveal shows it */
int hm_create_window_ex(int scale, int cw, int ch, int fullscreen, int visible)
{
    NSRect content;
    double b;
    int place = g_want_frame[0] != '\0' && cw <= 0 && ch <= 0 && scale <= 0;
    hm_init_app();
    present_reset();
    if (options_shots_wanted()) {
        visible = 0;                           /* tests: the Options window's renders show no window */
    }
    @autoreleasepool {
        b = NSScreen.mainScreen != nil ? NSScreen.mainScreen.backingScaleFactor : 1.0;
        g_scale = scale > 0 ? scale : fit_scale();
        if (cw <= 0 || ch <= 0) {
            cw = HM_W * g_scale;
            ch = HM_H * g_scale;
        }
        content = NSMakeRect(0, 0, cw / b, ch / b);
        g_win = [[NSWindow alloc] initWithContentRect:content
                                            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                      NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
        if (g_win == nil) {
            return -2;
        }
        g_win.releasedWhenClosed = NO;
        g_win.title = @HOST_CAPTION;
        g_win.contentMinSize = NSMakeSize(HM_W / b, HM_H / b);   /* at least a 640x480 client (S-1), device pixels */
        g_win.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
        g_win.acceptsMouseMovedEvents = YES;
        g_win.backgroundColor = NSColor.blackColor;
        g_win_delegate = [[CivWindowDelegate alloc] init];
        g_win.delegate = g_win_delegate;
        g_view = [[CivView alloc] initWithFrame:content];
        g_view.wantsLayer = YES;
        g_view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
        g_view.layer.backgroundColor = NSColor.blackColor.CGColor;
        g_view.layer.magnificationFilter = kCAFilterNearest;
        g_view.layer.minificationFilter = kCAFilterNearest;
        g_view.layer.contentsGravity = kCAGravityResize;
        g_win.contentView = g_view;
        [g_win makeFirstResponder:g_view];
        if (place) {
            [g_win setFrameFromString:from_utf8(g_want_frame)];
        } else {
            [g_win center];
        }
        g_in_game = 0;
        g_full = 0;
        if (view_resize() != 0 || g_bits == NULL) {
            return -1;
        }
        tick_clock(1);
        speed_log_open();                      /* PERF-68: CIV64_SPEED_LOG, off without it */
        if (!visible) {
            g_state_hidden = place && g_want_max ? 2 : 1;
            g_state_full = fullscreen != 0;
            hm_update_menu();
            pump_ex(1);
            return 0;
        }
        [g_win makeKeyAndOrderFront:nil];
        if (place && g_want_max && !g_win.zoomed) {
            [g_win zoom:nil];
        }
        [NSApp activateIgnoringOtherApps:YES];
        if (fullscreen) {
            hm_set_fullscreen(1);
        }
        hm_update_menu();
    }
    pump_ex(1);
    return 0;
}

void hm_set_fullscreen(int on)
{
    on = on != 0;
    if (g_win == nil || on == (int)((g_win.styleMask & NSWindowStyleMaskFullScreen) != 0)) {
        return;
    }
    [g_win toggleFullScreen:nil];              /* the delegate follows the transition (g_full, the settings) */
}

int hm_fullscreen(void)
{
    return g_full;
}

void *hm_window(void)
{
    return (__bridge void *)g_win;
}

int hm_start_profile(int profile)
{
    if (present_start_profile(profile, NULL) != 0) {
        profile = PRESENT_PROFILE_WINDOWS;
        (void)present_start_profile(PRESENT_PROFILE_WINDOWS, NULL);
    }
    hm_update_menu();
    return profile;
}

void hm_set_crt(int on)
{
    (void)present_set_crt(on);
    hm_update_menu();
}

void hm_set_one_to_one(int on)
{
    (void)present_set_one_to_one(on);
    refresh_cursor();                           /* the game's cursor at the new layout's factors */
    hm_update_menu();
}

void hm_set_wheel_zoom(int on)
{
    g_wheel_zoom = on != 0;
    pi_arrive_wheel_clear();
    hm_update_menu();
}

/* ---- OPT-DISPLAY-MODEL-01..03 (host_win32.c hw_set_display, display_choose, display_boundary): the display model ----
 * macOS has the play styles, Simulated Windows 3.1, Simulated Apple System 7 (w16's skin) and the OS native menu
 * (w16's bars removed, the menu opened as a pop-up NSMenu; the macOS menu bar mirrors the game's menus either way,
 * MAC3).  OS native windows (host_win32.c game_windows.inc) are not built here: never a capability, so a remembered
 * native subtype falls back to Windows 3.1 in effect and stays the intent. */
static unsigned display_caps(void)
{
#if defined(CIV_OBSERVER) && !CIV_OBSERVER
    return PDISPLAY_CAN_SYSTEM75;   /* no query, no canvas: Windowed only; no native menu without the mirror's code */
#else
    return PDISPLAY_CAN_WINDOWLESS | PDISPLAY_CAN_SYSTEM75 | PDISPLAY_CAN_MENU;
#endif
}

/* the presentation's part of a transition: the play style, the native menu's want, the skin (each applied by w16 or
 * the presentation at its next step); nothing to prepare or retire */
static void display_publish(void *ctx, const PDisplayAxes *from, const PDisplayAxes *to)
{
    (void)ctx;
    if (from->style != to->style) {
        (void)present_set_windowless(to->style == PDISPLAY_WINDOWLESS);
        refresh_cursor();
        hm_update_menu();
    }
    if (from->menu != to->menu) {
        native_menu_sync();
    }
    if (from->subtype != to->subtype) {
        w16_skin_want(to->subtype == PDISPLAY_SYSTEM75);   /* OPT-DISPLAY-SYS75: applied at the game's next peek */
    }
}

static const PDisplayOps g_display_ops = {NULL, display_publish, NULL, NULL};

#if CIV_OBSERVER
static uint16_t native_menu_track(int by_mouse, int ch);
static void native_menu_key(uint16_t message, uint16_t vk, uint32_t lparam);
#endif

void hm_set_display(const PDisplayAxes *intent, int unknown)
{
#if CIV_OBSERVER
    w16_native_menu_track_fn = native_menu_track;   /* OPT-DISPLAY-NATIVE-MENU */
    w16_native_menu_key_fn = native_menu_key;
#endif
    g_display_unknown = unknown;
    pdisplay_init(&g_display, intent, display_caps());
    (void)present_set_windowless(g_display.effective.style == PDISPLAY_WINDOWLESS);
    w16_skin_want(g_display.effective.subtype == PDISPLAY_SYSTEM75);   /* OPT-DISPLAY-SYS75 */
    native_menu_sync();
    refresh_cursor();
    hm_update_menu();
}

int hm_display(PDisplayAxes *intent, PDisplayAxes *effective)
{
    if (intent != NULL) {
        *intent = g_display.intent;
    }
    if (effective != NULL) {
        *effective = g_display.effective;
    }
    return g_display.has_pending;
}

int hm_display_unknown(void)
{
    return g_display_unknown;
}

int hm_set_windowless(int on)
{
    PDisplayAxes want = g_display.intent;
    want.style = on ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
    hm_set_display(&want, g_display_unknown & ~PDISPLAY_BAD_STYLE);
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

/* the player's choice: one transition, waiting while the emulated capture is held; then the hooks.  0 refused */
static int display_choose(const PDisplayAxes *want)
{
    PDisplayAxes before = g_display.intent;
    if (pdisplay_request(&g_display, want, present_display_busy(), &g_display_ops) == PDISPLAY_REFUSED) {
        return 0;
    }
    display_hooks(&before);
    hm_update_menu();
    return 1;
}

/* a waiting change at the pump; refused there, the intent of before the request is back and is saved again */
static void display_boundary(void)
{
    PDisplayAxes before = g_display.intent;
    if (g_display.has_pending &&
        pdisplay_boundary(&g_display, present_display_busy(), &g_display_ops) == PDISPLAY_REFUSED) {
        display_hooks(&before);
    }
}

int hm_display_choose_style(int windowless)
{
    PDisplayAxes want = g_display.intent;     /* from the choice, which may still wait */
    want.style = windowless ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
    return display_choose(&want);
}

int hm_display_choose_subtype(int subtype)
{
    PDisplayAxes want = g_display.intent;
    if (subtype != PDISPLAY_WIN31 && subtype != PDISPLAY_SYSTEM75) {
        return 0;                              /* OS native windows: not built on macOS */
    }
    want.style = PDISPLAY_WINDOWED;            /* Windowed with the subtype, both chosen (host_options.inc) */
    want.subtype = subtype;
    return display_choose(&want);
}

int hm_display_choose_native_menu(int on)
{
    PDisplayAxes want = g_display.intent;
    want.menu = on != 0;
    return display_choose(&want);
}

int hm_native_windows_row(void)
{
    return HM_GW_ROW_NOT_BUILT;                /* host_win32.c HW_GW_ROW_NOT_BUILT: game_windows.inc is Win32's */
}

int hm_native_menu_shown(void)
{
    return w16_native_menu_shown();
}

void hm_set_subtype_hook(void (*fn)(int subtype))
{
    g_subtype_hook = fn;
}

void hm_set_native_menu_hook(void (*fn)(int on))
{
    g_native_menu_hook = fn;
}

/* ---- MODERN-47 / MODERN-56: the popups' and the tool windows' factors under 1:1 (host_win32.c) ---- */
void hm_set_popup_scale(int n)
{
    (void)present_set_popup_scale(n);
    hm_update_menu();
}

void hm_set_tool_scale(int n)
{
    (void)present_set_tool_scale(n);
    hm_update_menu();
}

void hm_choose_popup_scale(int n)
{
    if (n < 1 || n > 3 || n == present_popup_scale()) {
        return;
    }
    hm_set_popup_scale(n);
    if (g_popup_hook != NULL) {
        g_popup_hook(present_popup_scale());
    }
    settings_changed();
}

void hm_choose_tool_scale(int n)
{
    if (n < 1 || n > 3 || n == present_tool_scale()) {
        return;
    }
    hm_set_tool_scale(n);
    if (g_tool_hook != NULL) {
        g_tool_hook(present_tool_scale());
    }
    settings_changed();
}

void hm_set_popup_scale_hook(void (*fn)(int n))
{
    g_popup_hook = fn;
}

void hm_set_tool_scale_hook(void (*fn)(int n))
{
    g_tool_hook = fn;
}

/* ---- GAMEDATA-61: Choose Files (host_macos.h hm_edition_choose) ---- */
int hm_edition_choose(int ed)
{
    int r = 0;
    if (ed < 0 || ed >= HM_EDITIONS || g_host_box > 0) {
        return 0;
    }
    g_host_box++;
    hm_pause_begin();
    if (g_edition_hook != NULL) {
        r = g_edition_hook(ed);
    } else if (ed == 1 && g_locate_hook != NULL) {   /* the older hooks: DOS, Amiga, Atari ST */
        g_locate_hook();
    } else if (ed == 2 && g_amiga_locate_hook != NULL) {
        g_amiga_locate_hook();
    } else if (ed == 3 && g_atari_locate_hook != NULL) {
        g_atari_locate_hook();
    }
    hm_pause_end();
    g_host_box--;
    hm_update_menu();
    return r;
}

void hm_set_edition_locate_hook(int (*fn)(int ed))
{
    g_edition_hook = fn;
    hm_update_menu();
}

void hm_set_settings_hook(void (*fn)(void))
{
    g_settings_hook = fn;
}

/* OPT-STATE-003 (host_win32.c hw_set_settings_saved): the last save's outcome, for the Options footer */
static int g_settings_saved;

void hm_set_settings_saved(int state)
{
    g_settings_saved = state == HM_SETTINGS_UNSAVED || state == HM_SETTINGS_NO_FILE ? state : HM_SETTINGS_SAVED;
}

int hm_settings_saved(void)
{
    return g_settings_saved;
}

/* ---- the Options window (the port of host_options.inc) ---- */
#include "host_options_mac.inc"
void hm_set_profile_hook(void (*fn)(int profile))
{
    g_profile_hook = fn;
}
void hm_set_zoom_hook(void (*fn)(int level))
{
    g_zoom_hook = fn;
}
void hm_set_wheel_hook(void (*fn)(int on))
{
    g_wheel_hook = fn;
}
void hm_set_aspect_hook(void (*fn)(int four_three))
{
    g_aspect_hook = fn;
}
void hm_set_aspect_play_hook(void (*fn)(int four_three))
{
    g_aspect_play_hook = fn;
}
void hm_set_crt_hook(void (*fn)(int on))
{
    g_crt_hook = fn;
}
void hm_set_one_to_one_hook(void (*fn)(int on))
{
    g_one_hook = fn;
}
void hm_set_windowless_hook(void (*fn)(int on))
{
    g_windowless_hook = fn;
}
void hm_set_locate_hook(void (*fn)(void))
{
    g_locate_hook = fn;
}
void hm_set_amiga_locate_hook(void (*fn)(void)) { g_amiga_locate_hook = fn; }
void hm_set_atari_locate_hook(void (*fn)(void)) { g_atari_locate_hook = fn; }
void hm_set_dos_present_hook(int (*fn)(void))
{
    g_dos_present_hook = fn;
    hm_update_menu();
}

/* ---- tests (unit MAC1): synthetic input in the application's own event queue -------------------------------------
 * With the environment variable CIV64_EVENTS, a schedule of AppKit events is posted into this application's own queue
 * ([NSApp postEvent:], no permission needed), so they take the path the player's events take (sendEvent, the view,
 * the key map, the arrival stage).  Entries are separated by ';', each "<ms>:<what>[:<arg>]" with <ms> the time since
 * the first pump:
 *   key:<code>[:<chars>]   a press and a release of AppKit key code <code> (decimal) with its characters
 *                          (sp, cr, esc, tab, del or literal text; none by default); down / up: only one of them
 *   mods:<flags>           the modifier flags of the following key entries (a sum of shift 1, ctrl 2, alt 4, command 8)
 *   fdown / fup:<code>     a modifier key's press or release (56 Shift, 59 Control, 58 Option ...) as flagsChanged;
 *                          the flags then hold for the following entries
 *   click / rclick:<x>,<y> a left (right) press and release at client point (x, y) in device pixels; move likewise
 *   snap:<file.png>        the layer tree as Core Animation composites it, written to the file
 *   menu:<Title>/<item>    a menu bar item (MAC3's game menus or the app menu) chosen as by the player
 *   quit                   the process ends (exit code 0)
 * Nothing in a normal run reads it. */
static void snapshot_to(const char *path);

typedef struct TestEv {
    long ms;
    char what[8];
    char arg[480];
} TestEv;
static TestEv *g_tev;
static int g_tev_n, g_tev_next;
static uint64_t g_tev_t0;
static NSEventModifierFlags g_tev_mods;
static NSEventModifierFlags g_tev_dev;  /* the device flags of the modifier keys pressed by fdown */

static void test_events_load(void)
{
    static int loaded;
    const char *s = getenv("CIV64_EVENTS");
    if (loaded) {
        return;
    }
    loaded = 1;
    g_tev_t0 = raw_now_us();
    if (s == NULL || s[0] == '\0') {
        return;
    }
    g_tev = (TestEv *)calloc(strlen(s) + 1u, sizeof *g_tev);
    while (g_tev != NULL && *s != '\0') {
        TestEv *t = &g_tev[g_tev_n];
        const char *end = strchr(s, ';');
        size_t len = end != NULL ? (size_t)(end - s) : strlen(s);
        char item[512];
        char *c1;
        char *c2;
        if (len < sizeof item) {
            memcpy(item, s, len);
            item[len] = '\0';
            c1 = strchr(item, ':');
            if (c1 != NULL) {
                *c1++ = '\0';
                c2 = strchr(c1, ':');
                if (c2 != NULL) {
                    *c2++ = '\0';
                }
                t->ms = strtol(item, NULL, 10);
                snprintf(t->what, sizeof t->what, "%s", c1);
                snprintf(t->arg, sizeof t->arg, "%s", c2 != NULL ? c2 : "");
                g_tev_n++;
            }
        }
        s += len;
        if (*s == ';') {
            s++;
        }
    }
}

static NSString *test_chars(const char *a)
{
    if (strcmp(a, "sp") == 0) {
        return @" ";
    }
    if (strcmp(a, "cr") == 0) {
        return @"\r";
    }
    if (strcmp(a, "esc") == 0) {
        return @"\x1b";
    }
    if (strcmp(a, "tab") == 0) {
        return @"\t";
    }
    if (strcmp(a, "del") == 0) {
        return @"\x7f";                       /* the Delete (Backspace) key's character */
    }
    return from_utf8(a);
}

static void test_post_key(NSEventType type, int code, NSString *chars)
{
    NSEvent *e = [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:g_tev_mods timestamp:0
                              windowNumber:g_win.windowNumber context:nil characters:chars
               charactersIgnoringModifiers:chars isARepeat:NO keyCode:(unsigned short)code];
    [NSApp postEvent:e atStart:NO];
}

static void test_post_mouse(NSEventType type, const char *arg)
{
    int x = 0;
    int y = 0;
    double s = backing();
    NSEvent *e;
    if (sscanf(arg, "%d,%d", &x, &y) != 2 || g_view == nil) {
        return;
    }
    e = [NSEvent mouseEventWithType:type
                           location:NSMakePoint(x / s, g_view.bounds.size.height - y / s)
                      modifierFlags:g_tev_mods
                          timestamp:0
                       windowNumber:g_win.windowNumber
                            context:nil
                        eventNumber:0
                         clickCount:1
                           pressure:type == NSEventTypeMouseMoved ? 0.0f : 1.0f];
    [NSApp postEvent:e atStart:NO];
}

static void test_events(void)
{
    long now;
    test_events_load();
    if (g_tev_next >= g_tev_n || g_win == nil) {
        return;
    }
    now = (long)((raw_now_us() - g_tev_t0) / 1000u);
    while (g_tev_next < g_tev_n && g_tev[g_tev_next].ms <= now) {
        TestEv *t = &g_tev[g_tev_next++];
        char *colon = strchr(t->arg, ':');
        int code = (int)strtol(t->arg, NULL, 10);
        NSString *chars = colon != NULL ? test_chars(colon + 1) : @"";
        if (strcmp(t->what, "key") == 0 || strcmp(t->what, "down") == 0) {
            test_post_key(NSEventTypeKeyDown, code, chars);
        }
        if (strcmp(t->what, "key") == 0 || strcmp(t->what, "up") == 0) {
            test_post_key(NSEventTypeKeyUp, code, chars);
        }
        if (strcmp(t->what, "fdown") == 0 || strcmp(t->what, "fup") == 0) {
            /* a modifier key's press or release (mod_keys' codes), as AppKit's flagsChanged event */
            size_t i;
            for (i = 0; i < sizeof mod_keys / sizeof mod_keys[0]; i++) {
                if (mod_keys[i].code == code) {
                    NSEventModifierFlags gen = mod_keys[i].vk == 0x10   ? NSEventModifierFlagShift
                                               : mod_keys[i].vk == 0x11 ? NSEventModifierFlagControl
                                                                        : NSEventModifierFlagOption;
                    int down = strcmp(t->what, "fdown") == 0;
                    g_tev_dev = down ? (g_tev_dev | mod_keys[i].device) : (g_tev_dev & ~mod_keys[i].device);
                    g_tev_mods = down ? (g_tev_mods | gen) : (g_tev_mods & ~gen);
                    [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeFlagsChanged location:NSZeroPoint
                                                 modifierFlags:g_tev_mods | g_tev_dev timestamp:0
                                                  windowNumber:g_win.windowNumber context:nil characters:@""
                                   charactersIgnoringModifiers:@"" isARepeat:NO keyCode:(unsigned short)code]
                             atStart:NO];
                }
            }
        }
        if (strcmp(t->what, "mods") == 0) {
            g_tev_mods = (((code & 1) != 0) ? NSEventModifierFlagShift : 0) |
                         (((code & 2) != 0) ? NSEventModifierFlagControl : 0) |
                         (((code & 4) != 0) ? NSEventModifierFlagOption : 0) |
                         (((code & 8) != 0) ? NSEventModifierFlagCommand : 0);
        }
        if (strcmp(t->what, "move") == 0) {
            test_post_mouse(NSEventTypeMouseMoved, t->arg);
        }
        if (strcmp(t->what, "click") == 0) {
            test_post_mouse(NSEventTypeLeftMouseDown, t->arg);
            test_post_mouse(NSEventTypeLeftMouseUp, t->arg);
        }
        if (strcmp(t->what, "ldown") == 0) {       /* DISPLAY-69: a press held until "lup" */
            test_post_mouse(NSEventTypeLeftMouseDown, t->arg);
        }
        if (strcmp(t->what, "lup") == 0) {
            test_post_mouse(NSEventTypeLeftMouseUp, t->arg);
        }
        if (strcmp(t->what, "rclick") == 0) {
            test_post_mouse(NSEventTypeRightMouseDown, t->arg);
            test_post_mouse(NSEventTypeRightMouseUp, t->arg);
        }
        if (strcmp(t->what, "snap") == 0) {
            snapshot_to(t->arg);
        }
        if (strcmp(t->what, "menu") == 0) {
            /* a menu bar item "<Title>/<item>" (the item's title starting with it): its menu filled as when it
             * opens (menuNeedsUpdate), then the item performed, as the player's choice */
            char *slash = strchr(t->arg, '/');
            NSInteger i;
            if (slash != NULL) {
                NSString *title;
                NSString *want;
                *slash = '\0';
                title = from_utf8(t->arg);
                want = from_utf8(slash + 1);
                for (i = 0; i < NSApp.mainMenu.numberOfItems; i++) {
                    NSMenu *m = [NSApp.mainMenu itemAtIndex:i].submenu;
                    NSInteger k;
                    if (m == nil || ![m.title isEqualToString:title]) {
                        continue;
                    }
                    /* DISPLAY-69: "<Title>/<submenu>/.../<item>" walks submenus (civ64/Display/CRT Scanlines) */
                    for (;;) {
                        NSArray<NSString *> *parts = [want componentsSeparatedByString:@"/"];
                        NSMenu *sub = nil;
                        if ([m.delegate respondsToSelector:@selector(menuNeedsUpdate:)]) {
                            [m.delegate menuNeedsUpdate:m];
                        }
                        for (k = 0; k < m.numberOfItems; k++) {
                            if ([[m itemAtIndex:k].title hasPrefix:parts[0]] && [m itemAtIndex:k].enabled) {
                                if (parts.count > 1) {
                                    sub = [m itemAtIndex:k].submenu;
                                } else {
                                    [m performActionForItemAtIndex:k];
                                }
                                break;
                            }
                        }
                        if (sub == nil) {
                            break;
                        }
                        m = sub;
                        want = [want substringFromIndex:parts[0].length + 1];
                    }
                }
            }
        }
        if (strcmp(t->what, "quit") == 0) {
            exit(0);
        }
    }
}

/* ---- PERF-68: the speed log (present/pspeed.h), as host_win32.c's speed_log_open and speed_poll.
 * CIV64_SPEED_LOG=<file> appends the speed log's lines; opened with the first window, off and without cost otherwise
 * (pspeed_on).  The damage check (CIV64_VERIFY=<file>, a test aid: each stage's kept picture against the stage
 * computed whole; here the surface shown against the window's picture, surf_check) and CIV64_REGIONS are opened and
 * read by the presentation layer itself (present.c env_once), for every back end. */
static void speed_poll(void)
{
    static uint64_t last;
    uint64_t now = host_now_us();
    if (last == 0u || now - last >= 1000000u) {
        uint64_t cpu = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) / 1000u;   /* the main thread's */
        pspeed_poll(now, cpu, g_vw, g_vh);
        last = now;
    }
}

static void speed_log_open(void)
{
    static int tried;
    const char *p;
    char about[200];
    char when[80];
    struct tm lt;
    struct tm ut;
    time_t t;
    FILE *f;
    if (tried) {
        return;
    }
    tried = 1;
    t = time(NULL);
    memset(&lt, 0, sizeof lt);
    memset(&ut, 0, sizeof ut);
    (void)localtime_r(&t, &lt);
    (void)gmtime_r(&t, &ut);
    (void)snprintf(when, sizeof when, "started %04d-%02d-%02d %02d:%02d:%02d local time (%02d:%02d:%02d UTC)",
                   lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec, ut.tm_hour,
                   ut.tm_min, ut.tm_sec);
    p = getenv("CIV64_SPEED_LOG");
    /* appended: every run after the earlier ones, each from its "# civ64 speed log" line */
    if (p != NULL && p[0] != '\0' && (f = fopen(p, "a")) != NULL) {
        (void)snprintf(about, sizeof about, "civ64 speed log (MODERN-23), %s", when);
        pspeed_host_clock(hm_paused_us, hm_pauses);
        (void)pspeed_open(f, about);
    }
    /* (PERF-68: CIV64_REGIONS and CIV64_VERIFY are the presentation layer's own, read there for every back end:
     * present.c env_once, at the first present_set_view) */
}

/* ---- the event pump ------------------------------------------------------------------------------------------- */
static void pump_ex(int force)
{
    uint64_t now;
    if (pspeed_on) {
        speed_poll();                          /* PERF-68: the speed log's lines once a second */
    }
    if (g_nm_tracking) {
        return;                                /* OPT-DISPLAY-NATIVE-MENU: the pop-up's own loop has the events */
    }
    test_events();
    now = raw_now_us();
    if (force || !g_drained || now - g_drained_us >= HM_PUMP_US) {
        @autoreleasepool {
            NSEvent *e;
            while ((e = next_event(NSDate.distantPast)) != nil) {
                [NSApp sendEvent:e];
            }
        }
        g_drained_us = raw_now_us();
        g_drained = 1;
        if (pspeed_on) {
            pspeed_pump(host_now_us(), 0);     /* PERF-68: the main thread looked at its input queue (pgap=, pumps=) */
        }
        /* PERF-68: with the drain, not at every poll of the game (1,300 to 4,600 a second): the menu areas change at
         * the presentation's reads (every 8 ms at most, present.c MENU_READ_EVERY_US), and a display change waits
         * for the capture's end, which an event taken here brings; a forced pump (force) still does both at once */
        cursor_menu_check();
        display_boundary();                    /* OPT-DISPLAY-MODEL-02: a change that waited for the capture */
    }
#if CIV_OBSERVER
    game_menu_sync();                          /* MAC3: the game's menus in the menu bar */
#endif
}

static void pump(void)
{
    pump_ex(0);
}
