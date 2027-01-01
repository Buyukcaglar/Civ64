/*
 * mac_state.c - FORUM-63 (state63) on macOS: Save States (mac_state.h; the port of win64/civ64_state.inc, the Windows
 * original, to POSIX and the macOS back end).  Nothing here reaches the core except through the emulated input queue
 * (the game's own Ctrl+S, the title menu's own keys) and the host's file chooser answer, as a player's hands would.
 *
 * Differences from Windows: paths and the menus' lines are UTF-8 (the save's names Windows-1252, converted here); the
 * new process is posix_spawn'ed from the application's own executable with main's arguments; it signals the waiting
 * civ64 with SIGUSR1 (Windows: a named event); the waiting civ64 keeps its window, takes AppKit's events (their input
 * is dropped) and brings the new one to the front before it ends.
 *
 * tests/test_mac_state.c compiles the pure part only (MAC_STATE_PURE_ONLY).
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../present/dos/pdos_scn_slots.h"
#include "mac_state.h"

/* ---- the pure parts ------------------------------------------------------------------------------------------ */

int mac_state_file(int slot, char name[13])
{
    if (slot < 0 || slot > MAC_STATE_SLOTS) {
        name[0] = '\0';
        return -1;
    }
    (void)snprintf(name, 13u, "STATE%d.SAV", slot);
    return 0;
}

/* Windows-1252 text (NUL-terminated, at most n bytes) as UTF-8 into out (max bytes); 0x81, 0x8D, 0x8F, 0x90 and 0x9D
 * (undefined) as '?' */
static void from_1252(const char *s, size_t n, char *out, size_t max)
{
    static const uint16_t c1[32] = {0x20AC, 0x003F, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x003F, 0x017D, 0x003F,
                                    0x003F, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x003F, 0x017E, 0x0178};
    size_t i;
    size_t k = 0u;
    if (max == 0u) {
        return;
    }
    for (i = 0u; i < n && s[i] != '\0'; i++) {
        unsigned b = (unsigned char)s[i];
        unsigned u = b >= 0x80u && b < 0xA0u ? c1[b - 0x80u] : b;
        if (u < 0x80u) {
            if (k + 1u >= max) break;
            out[k++] = (char)u;
        } else if (u < 0x800u) {
            if (k + 2u >= max) break;
            out[k++] = (char)(0xC0u | (u >> 6));
            out[k++] = (char)(0x80u | (u & 0x3Fu));
        } else {
            if (k + 3u >= max) break;
            out[k++] = (char)(0xE0u | (u >> 12));
            out[k++] = (char)(0x80u | ((u >> 6) & 0x3Fu));
            out[k++] = (char)(0x80u | (u & 0x3Fu));
        }
    }
    out[k] = '\0';
}

int mac_state_describe(const uint8_t *file, size_t n, int year, int month, int day, int hour, int minute, char *out,
                       size_t max)
{
    static uint8_t scratch[PDOS_SLOTS_IMAGE];
    PdosSlotHeader h;
    char leader[PDOS_SLOTS_LEADER * 3 + 1];
    char civ[PDOS_SLOTS_CIV * 3 + 1];
    int y;
    if (max == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (file == NULL || n == 0u || !pdos_slots_header(file, n, scratch, &h)) {
        return 0;
    }
    from_1252((const char *)h.leader, PDOS_SLOTS_LEADER, leader, sizeof leader);
    from_1252((const char *)h.civ, PDOS_SLOTS_CIV, civ, sizeof civ);
    y = h.year;
    (void)snprintf(out, max, "%s, %s, %d %s, saved %04d-%02d-%02d %02d:%02d", civ, leader, y < 0 ? -y : y,
                   y < 0 ? "BC" : "AD", year, month, day, hour, minute);
    return 1;
}

int mac_state_argv(int argc, char **argv, const char *exe, unsigned drop, int slot, long pid, char **out, int max,
                   char num[2][24])
{
    static const struct { const char *name; unsigned drop; int value; } gone[] = {
        {"--graphics", MAC_STATE_DROP_GRAPHICS, 1}, {"--zoom", MAC_STATE_DROP_ZOOM, 1},
        {"--windowless", MAC_STATE_DROP_WINDOWLESS, 1}, {"--crt", MAC_STATE_DROP_CRT, 1},
        {"--aspect", MAC_STATE_DROP_ASPECT, 1}, {"--fullscreen", 0u, 0}, {"--scale-mode", 0u, 1},
        {"--filter", 0u, 1}, {"--state-load", 0u, 1}, {"--state-from", 0u, 1}};
    int k = 0;
    int i;
    if (max < 6 || slot < 1 || slot > MAC_STATE_SLOTS || exe == NULL) {
        return -1;
    }
    out[k++] = (char *)exe;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        size_t g;
        int skip = 0;
        if (strncmp(a, "-psn_", 5) == 0) {
            continue;                          /* macOS's own: a process serial number */
        }
        if (a[0] == '-' && a[1] != '-' && (strncmp(a, "-NS", 3) == 0 || strncmp(a, "-Apple", 6) == 0)) {
            i++;                               /* a user default given on the command line, with its value */
            continue;
        }
        for (g = 0u; g < sizeof gone / sizeof gone[0]; g++) {
            if (strcmp(a, gone[g].name) == 0 && (gone[g].drop == 0u || (drop & gone[g].drop) != 0u)) {
                skip = 1 + gone[g].value;
                break;
            }
        }
        if (skip != 0) {
            i += skip - 1;
            continue;
        }
        if (k + 5 >= max) {
            return -1;
        }
        out[k++] = argv[i];
    }
    (void)snprintf(num[0], 24u, "%d", slot);
    (void)snprintf(num[1], 24u, "%ld", pid);
    out[k++] = "--state-load";
    out[k++] = num[0];
    out[k++] = "--state-from";
    out[k++] = num[1];
    out[k] = NULL;
    return k;
}

int mac_state_save_ask(MacStateSave *s, int slot, uint64_t now)
{
    if (slot < 1 || slot > MAC_STATE_SLOTS || (s->stage != MAC_STATE_IDLE && s->stage != MAC_STATE_LATE)) {
        return 0;
    }
    s->stage = MAC_STATE_ASKED;
    s->slot = slot;
    s->at = now;
    return 1;
}

int mac_state_save_chooser(MacStateSave *s, uint64_t now)
{
    if (s->stage == MAC_STATE_SENT) {
        s->stage = MAC_STATE_WRITING;
        s->at = now;
        return 1;
    }
    if (s->stage == MAC_STATE_LATE) {
        s->stage = MAC_STATE_IDLE;             /* the keys of a request already refused reached the game after all */
        return 0;
    }
    return -1;
}

int mac_state_save_tick(MacStateSave *s, uint64_t now)
{
    if (s->stage == MAC_STATE_SENT && now - s->at >= MAC_STATE_SENT_MS) {
        s->stage = MAC_STATE_LATE;
        s->at = now;
        return 1;
    }
    if (s->stage == MAC_STATE_WRITING && now - s->at >= MAC_STATE_WRITE_MS) {
        s->stage = MAC_STATE_IDLE;
        return 2;
    }
    if (s->stage == MAC_STATE_LATE && now - s->at >= MAC_STATE_LATE_MS) {
        s->stage = MAC_STATE_IDLE;
    }
    return 0;
}

#ifndef MAC_STATE_PURE_ONLY

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../platform/macos/host_macos.h"
#include "../platform/w16/host.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../platform/w16/w16_obs.h"
#include "../present/profile.h"

extern char **environ;

static uint64_t now_ms(void)
{
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) / 1000000u;
}

/* ---- the slots' files -------------------------------------------------------------------------------------- */

static MacStateEnv g_st_env;
static char g_st_dir[1024];                    /* <the data directory>/States */
static MacStateSave g_st_save;                 /* the save request */
static int g_st_load;                          /* the restore asked for (1..5), 0: none */
static struct {
    int known;                                 /* the label below is of the file with this size and time */
    int used;
    off_t size;
    struct timespec time;
    char label[160];
} g_st_slot[MAC_STATE_SLOTS + 1];

static int state_path(int slot, char out[1100])
{
    char name[13];
    if (g_st_dir[0] == '\0' || mac_state_file(slot, name) != 0) {
        return -1;
    }
    return snprintf(out, 1100u, "%s/%s", g_st_dir, name) < 1100 ? 0 : -1;
}

/* slot's file whole (malloc; NULL: none, empty or too large) */
static uint8_t *state_read(int slot, uint32_t *n)
{
    char p[1100];
    FILE *f;
    long len;
    uint8_t *b = NULL;
    *n = 0u;
    if (state_path(slot, p) != 0 || (f = fopen(p, "rb")) == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= (long)PDOS_SLOTS_FILE_CAP &&
        fseek(f, 0, SEEK_SET) == 0 && (b = (uint8_t *)malloc((size_t)len)) != NULL) {
        if (fread(b, 1u, (size_t)len, f) == (size_t)len) {
            *n = (uint32_t)len;
        } else {
            free(b);
            b = NULL;
        }
    }
    fclose(f);
    return b;
}

/* the host's label hook: what slot holds (cached by the file's size and time) */
static int state_label(int slot, char *out, int max)
{
    char p[1100];
    struct stat st;
    if (max > 0) {
        out[0] = '\0';
    }
    if (slot < 1 || slot > MAC_STATE_SLOTS || max <= 0 || state_path(slot, p) != 0) {
        return 0;
    }
    if (stat(p, &st) != 0 || !S_ISREG(st.st_mode)) {
        g_st_slot[slot].known = 0;
        return 0;
    }
    if (!g_st_slot[slot].known || g_st_slot[slot].size != st.st_size ||
        g_st_slot[slot].time.tv_sec != st.st_mtimespec.tv_sec ||
        g_st_slot[slot].time.tv_nsec != st.st_mtimespec.tv_nsec) {
        uint32_t n = 0u;
        uint8_t *b = state_read(slot, &n);
        struct tm lt;
        time_t t = st.st_mtimespec.tv_sec;
        memset(&lt, 0, sizeof lt);
        (void)localtime_r(&t, &lt);
        g_st_slot[slot].used = b != NULL && mac_state_describe(b, n, lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                                                               lt.tm_hour, lt.tm_min, g_st_slot[slot].label,
                                                               sizeof g_st_slot[slot].label);
        if (!g_st_slot[slot].used) {
            (void)snprintf(g_st_slot[slot].label, sizeof g_st_slot[slot].label, "not a saved game");
        }
        free(b);
        g_st_slot[slot].known = 1;
        g_st_slot[slot].size = st.st_size;
        g_st_slot[slot].time = st.st_mtimespec;
    }
    (void)snprintf(out, (size_t)max, "%s", g_st_slot[slot].label);
    return g_st_slot[slot].used;
}

static void state_say(const char *text, int slot)
{
    char line[300];
    (void)snprintf(line, sizeof line, text, slot);
    host_message(HOST_CAPTION, line);
}

/* ---- Save State ---------------------------------------------------------------------------------------------- */

/* the game's Save Game item (command 101, "&Save Game") in a menu, popups below: 1 enabled, 0 grayed, -1 not there */
static int state_menu_save(uint16_t hmenu, int depth)
{
    int pos;
    for (pos = 0; pos < 64; pos++) {
        uint16_t flags = 0u;
        uint16_t id = 0u;
        char text[80];
        if (!w16_native_menu_item(hmenu, pos, &flags, &id, text, (int)sizeof text)) {
            break;
        }
        if ((flags & 0x0010u) != 0u) {         /* MF_POPUP: id is its handle */
            int r = depth < 3 ? state_menu_save(id, depth + 1) : -1;
            if (r >= 0) {
                return r;
            }
        } else if (id == 101u && strstr(text, "ave") != NULL) {
            return (flags & 0x0003u) == 0u;    /* MF_GRAYED | MF_DISABLED */
        }
    }
    return -1;
}

/* 1 where the game takes its own Save Game from the keyboard (civ64_state.inc state_can_save) */
static int state_can_save(void)
{
    uint16_t a = w16_wnd_active();
    uint16_t s;
    if (hm_exit_state() != HM_IN_GAME || a == 0u || !w16_IsWindowEnabled(a) || w16_wnd_class_is(a, "CIVDIALOG") ||
        w16_wnd_capture() != 0u) {
        return 0;
    }
    for (s = w16_wnd_first_child(w16_GetDesktopWindow()); s != 0u; s = w16_wnd_next(s)) {
        uint16_t m = w16_GetMenu(s);
        if (m != 0u && w16_wnd_visible(s) && w16_IsWindowEnabled(s) && state_menu_save(m, 0) == 1) {
            return 1;
        }
    }
    return 0;
}

/* the game's own Ctrl+S, as the keyboard gives it (repeat 1, the scan code, the release bits) */
static void state_post_save_keys(void)
{
    (void)w16_queue_post_input(0u, W16_WM_KEYDOWN, 0x11u, 1u | (0x1Du << 16), 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYDOWN, 0x53u, 1u | (0x1Fu << 16), 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, 0x53u, 1u | (0x1Fu << 16) | 0xC0000000u, 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, 0x11u, 1u | (0x1Du << 16) | 0xC0000000u, 0, 0);
}

/* the save in progress (STATE0.SAV), complete and a saved game: it becomes the slot's file.  1 done, 0 not yet (the
 * game still writes it, or has not begun), -1 it is there and not a saved game.  Without Windows' exclusive open, a
 * file is taken as complete when it reads as a saved game and the game has closed it (hm_state_writing) */
static int state_adopt(int slot)
{
    char from[1100];
    char to[1100];
    char line[8];
    uint32_t n = 0u;
    uint8_t *b;
    int ok;
    if (hm_state_writing()) {
        return 0;                              /* the game still writes */
    }
    b = state_read(0, &n);
    if (b == NULL) {
        return 0;
    }
    ok = mac_state_describe(b, n, 0, 0, 0, 0, 0, line, sizeof line);
    free(b);
    if (!ok || state_path(0, from) != 0 || state_path(slot, to) != 0) {
        return -1;
    }
    if (rename(from, to) != 0) {
        return -1;
    }
    g_st_slot[slot].known = 0;
    return 1;
}

static void state_save_step(uint64_t now)
{
    char tmp[1100];
    switch (g_st_save.stage) {
    case MAC_STATE_ASKED:
        if (!state_can_save()) {
            mac_state_mark("save refused");
            g_st_save.stage = MAC_STATE_IDLE;
            state_say("Save State %d: the game cannot be saved at this moment. Save States work where the game's own "
                      "Save Game does: during your turn, at the map.", g_st_save.slot);
            return;
        }
        if (state_path(0, tmp) != 0 || (mkdir(g_st_dir, 0755) != 0 && errno != EEXIST) ||
            (unlink(tmp) != 0 && errno != ENOENT)) {
            g_st_save.stage = MAC_STATE_IDLE;
            state_say("Save State %d could not be saved: the folder States cannot be written.", g_st_save.slot);
            return;
        }
        state_post_save_keys();
        g_st_save.stage = MAC_STATE_SENT;
        g_st_save.at = now;
        return;
    case MAC_STATE_WRITING: {
        int r = state_adopt(g_st_save.slot);
        if (r > 0) {
            g_st_save.stage = MAC_STATE_IDLE;
            hm_update_menu();
            return;
        }
        if (r < 0) {
            g_st_save.at = now - MAC_STATE_WRITE_MS;   /* there and not a saved game: no need to wait */
        }
        break;
    }
    default:
        break;
    }
    switch (mac_state_save_tick(&g_st_save, now)) {
    case 1:
        state_say("Save State %d: the game did not take Save Game at this moment; nothing was saved.", g_st_save.slot);
        break;
    case 2:
        if (state_path(0, tmp) == 0) {
            (void)unlink(tmp);
        }
        state_say("Save State %d could not be saved: the game wrote no complete file. The slot is as it was.",
                  g_st_save.slot);
        break;
    default:
        break;
    }
}

/* A line of the Save States' timing in the file the environment names (CIV64_STATE_LOG; nothing without it) */
void mac_state_mark(const char *what)
{
    static int on = -1;
    static uint64_t began;
    const char *path = getenv("CIV64_STATE_LOG");
    FILE *f;
    if (on < 0) {
        on = path != NULL && path[0] != '\0';
        began = now_ms();
    }
    if (!on || path == NULL || (f = fopen(path, "a")) == NULL) {
        return;
    }
    (void)fprintf(f, "%ld %7.1f %s\n", (long)getpid(), (double)(now_ms() - began), what);
    (void)fclose(f);
}

/* ---- Load State: this process starts the new one and waits for it ---------------------------------------------- */

static volatile sig_atomic_t g_st_ready;

static void state_ready_signal(int sig)
{
    (void)sig;
    g_st_ready = 1;
}

static void state_load_step(void)
{
    char *args[256];
    char num[2][24];
    char line[96];
    const char *exe = hm_executable_path();
    int slot = g_st_load;
    uint32_t n = 0u;
    uint8_t *b;
    int ok;
    int empty;
    pid_t pid = 0;
    struct sigaction sa;
    struct sigaction old;
    uint64_t until;
    g_st_load = 0;
    b = state_read(slot, &n);
    empty = b == NULL;
    ok = !empty && mac_state_describe(b, n, 0, 0, 0, 0, 0, line, sizeof line);
    free(b);
    if (!ok) {
        state_say(empty ? "Load State %d: the slot is empty." : "Load State %d: the slot's file is not a saved game.",
                  slot);
        return;
    }
    if (exe == NULL || mac_state_argv(g_st_env.argc, g_st_env.argv, exe, g_st_env.drop != NULL ? g_st_env.drop() : 0u,
                                      slot, (long)getpid(), args, (int)(sizeof args / sizeof args[0]), num) < 0) {
        state_say("Load State %d: the program's own file name cannot be read.", slot);
        return;
    }
    if (g_st_env.save_settings != NULL) {
        g_st_env.save_settings();              /* the window's place, the graphics, the zoom: as they are now */
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = state_ready_signal;
    sigemptyset(&sa.sa_mask);
    g_st_ready = 0;
    (void)sigaction(SIGUSR1, &sa, &old);
    if (g_st_env.instance != NULL) {
        g_st_env.instance(0);                  /* the new process takes the single-instance lock */
    }
    (void)unsetenv("CIV64_EVENTS");            /* a test's schedule of events is this process's alone */
    if (posix_spawn(&pid, exe, NULL, NULL, args, environ) != 0) {
        (void)sigaction(SIGUSR1, &old, NULL);
        if (g_st_env.instance != NULL) {
            g_st_env.instance(1);
        }
        state_say("Load State %d could not be started: the program cannot be run again.", slot);
        return;
    }
    mac_state_mark("load: new process made");
    host_play_sound(NULL, 0);                  /* this game's sound ends here */
    hm_state_quiet(1);
    until = now_ms() + 60000u;
    for (;;) {
        int status = 0;
        if (g_st_ready) {
            hm_activate_process((long)pid);    /* the restored game shows: in front, and this process is done */
            hm_state_leave(0);
        }
        if (waitpid(pid, &status, WNOHANG) == pid) {
            break;                             /* the new process ended without the game (it said why) */
        }
        if (now_ms() >= until) {
            hm_activate_process((long)pid);
            hm_state_leave(0);                 /* it runs and never said ready: one civ64 at most */
        }
        hm_state_wait(50u);                    /* this window stays as it is; the player's input is dropped */
    }
    hm_state_quiet(0);
    (void)sigaction(SIGUSR1, &old, NULL);
    if (g_st_env.instance != NULL) {
        g_st_env.instance(1);
    }
    state_say("Load State %d could not be restored; this game goes on.", slot);
}

/* ---- Load State: the new process drives the game to the saved game --------------------------------------------- */

enum { STATE_R_NONE = 0, STATE_R_TITLE, STATE_R_LOADING, STATE_R_SHOW, STATE_R_DONE };
#define STATE_R_KEY_MS 150u                    /* a key for the intro (the title menu's own letter) this often */
#define STATE_R_TITLE_MS 1500u                 /* the title menu's choice again after this */
#define STATE_R_LIMIT_MS 45000u                /* the whole restore; then the window shows what there is */
#define STATE_R_STILL_MS 120u                  /* the map's picture has stopped changing this long */
#define STATE_R_SETTLE_MS 700u                 /* or the game has taken Save Game this long (a picture that moves) */
static struct {
    int stage;
    int slot;
    long from;
    void (*show)(int failed);
    uint64_t began;
    uint64_t key_at;
    uint64_t choice_at;
    uint64_t stage_at;
    uint64_t frame_at;
    uint64_t ready_at;
    uint32_t frames;
    int polls;
} g_st_r;

/* 1 when the game's active window is its title menu: a dialog of the game's whose second row (child 501) is "Load a
 * Saved Game".  Only then Return is sent: on any other dialog it would choose something */
static int state_title_menu(uint16_t a)
{
#if CIV_OBSERVER
    uint16_t h;
    int n = 0;
    if (a == 0u || !w16_wnd_class_is(a, "CIVDIALOG")) {
        return 0;
    }
    for (h = w16q_wnd_first(a); h != 0u && n < 64; h = w16q_wnd_next(h), n++) {
        W16qWnd w;
        if (w16q_wnd(h, &w) && w.id == 501u) {
            return strncmp(w.text, "Load", 4u) == 0;
        }
    }
    return 0;
#else
    return a != 0u && w16_wnd_class_is(a, "CIVDIALOG");
#endif
}

int mac_state_restoring(void)
{
    return g_st_r.stage != STATE_R_NONE && g_st_r.stage != STATE_R_DONE;
}

static void state_r_key(uint16_t vk, uint8_t scan, uint8_t ch)
{
    (void)w16_queue_post_key(0u, W16_WM_KEYDOWN, vk, 1u | ((uint32_t)scan << 16), ch);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, vk, 1u | ((uint32_t)scan << 16) | 0xC0000000u, 0, 0);
}

/* the restore's end: the sound, the window; the waiting civ64 told */
static void state_r_end(int failed)
{
    g_st_r.stage = STATE_R_DONE;
    hm_state_quiet(0);
    hm_state_reveal();
    mac_state_mark(failed ? "shown (failed)" : "shown");
    if (g_st_r.from > 0) {
        (void)kill((pid_t)g_st_r.from, SIGUSR1);
    }
    if (failed) {
        state_say("Save State %d could not be restored: the game did not load it.", g_st_r.slot);
    }
}

static void state_restore_step(void)
{
    uint64_t now = now_ms();
    uint16_t a;
    if (now - g_st_r.began >= STATE_R_LIMIT_MS && g_st_r.stage != STATE_R_SHOW) {
        if (g_st_r.show != NULL) {
            g_st_r.show(-1);
        }
        state_r_end(1);
        return;
    }
    switch (g_st_r.stage) {
    case STATE_R_TITLE:
        /* the Windows graphics show (unseen): the intro ends at a key; the title menu takes the letter of "Load a
         * Saved Game" and Return.  The letter is also the intro's key: at the title it only selects that row */
        a = w16_wnd_active();
        if (hm_exit_state() != HM_IN_SETUP || w16_queue_input_count() != 0u) {
            break;                             /* one key at a time: nothing of this is left for the game */
        }
        if (state_title_menu(a)) {
            if (g_st_r.choice_at == 0u || now - g_st_r.choice_at >= STATE_R_TITLE_MS) {
                mac_state_mark("title menu: load chosen");
                state_r_key(0x4Cu, 0x26u, (uint8_t)'l');
                state_r_key(0x0Du, 0x1Cu, 0x0Du);
                g_st_r.choice_at = now;
            }
        } else if (g_st_r.choice_at == 0u && now - g_st_r.key_at >= STATE_R_KEY_MS) {
            state_r_key(0x4Cu, 0x26u, (uint8_t)'l');
            g_st_r.key_at = now;
        }
        break;
    case STATE_R_LOADING:
        if (hm_exit_state() == HM_IN_GAME) {
            uint32_t frames = hm_frames();
            if (g_st_r.polls++ == 0) {
                mac_state_mark("in game");
                g_st_r.stage_at = now;
                g_st_r.frames = frames;
                g_st_r.frame_at = now;
                g_st_r.ready_at = 0u;
            }
            if (frames != g_st_r.frames) {
                g_st_r.frames = frames;
                g_st_r.frame_at = now;
            }
            if (g_st_r.ready_at == 0u && state_can_save()) {
                g_st_r.ready_at = now;
                mac_state_mark("game takes Save Game");
            }
            if ((g_st_r.ready_at != 0u && (now - g_st_r.frame_at >= STATE_R_STILL_MS ||
                                           now - g_st_r.ready_at >= STATE_R_SETTLE_MS)) ||
                now - g_st_r.stage_at >= 5000u) {
                mac_state_mark("game waits");
                if (g_st_r.show != NULL) {
                    g_st_r.show(0);
                }
                g_st_r.stage = STATE_R_SHOW;
                g_st_r.stage_at = now;
                g_st_r.polls = 0;
            }
        } else if (now - g_st_r.stage_at >= 15000u) {
            if (g_st_r.show != NULL) {
                g_st_r.show(-1);               /* the game refused the file (its own message shows) */
            }
            state_r_end(1);
        }
        break;
    case STATE_R_SHOW:
        g_st_r.polls++;
        if ((present_profile_pending() < 0 && g_st_r.polls >= 3 && now - g_st_r.stage_at >= 60u) ||
            now - g_st_r.stage_at >= 3000u) {
            state_r_end(0);
        }
        break;
    default:
        break;
    }
}

void mac_state_restore(int slot, long from, void (*show)(int failed))
{
    memset(&g_st_r, 0, sizeof g_st_r);
    g_st_r.stage = STATE_R_TITLE;
    g_st_r.slot = slot;
    g_st_r.from = from;
    g_st_r.show = show;
    g_st_r.began = now_ms();
    hm_state_quiet(1);
    mac_state_mark("game starts");
}

/* ---- the host's hooks ------------------------------------------------------------------------------------------ */

static void state_command(int load, int slot)
{
    if (slot < 1 || slot > MAC_STATE_SLOTS || mac_state_restoring() || g_st_load != 0) {
        return;
    }
    if (load) {
        mac_state_mark("load asked");
        g_st_load = slot;
    } else if (!mac_state_save_ask(&g_st_save, slot, now_ms())) {
        host_beep();                           /* a save is on its way */
    }
}

static int state_chooser(int save, char name[13])
{
    if (!save) {
        if (g_st_r.stage == STATE_R_TITLE) {
            (void)mac_state_file(g_st_r.slot, name);
            mac_state_mark("chooser answered");
            g_st_r.stage = STATE_R_LOADING;
            g_st_r.stage_at = now_ms();
            g_st_r.polls = 0;
            return 1;
        }
        return -1;
    }
    {
        int r = mac_state_save_chooser(&g_st_save, now_ms());
        if (r > 0) {
            (void)mac_state_file(0, name);
        }
        return r;
    }
}

static void state_poll(void)
{
    static int inside;
    if (inside) {
        return;                                /* a message box of this step pumps */
    }
    inside = 1;
    if (mac_state_restoring()) {
        state_restore_step();
    } else {
        if (g_st_save.stage != MAC_STATE_IDLE) {
            state_save_step(now_ms());
        }
        if (g_st_load != 0 && g_st_save.stage != MAC_STATE_ASKED && g_st_save.stage != MAC_STATE_SENT &&
            g_st_save.stage != MAC_STATE_WRITING) {
            state_load_step();
        }
    }
    inside = 0;
}

void mac_state_start(const MacStateEnv *env)
{
    static const HmStateHooks hooks = {state_command, state_label, state_chooser, state_poll};
    g_st_env = *env;
    g_st_dir[0] = '\0';
    if (env->save_dir != NULL && strlen(env->save_dir) + 1u + strlen(MAC_STATE_DIR) < sizeof g_st_dir - 16u) {
        (void)snprintf(g_st_dir, sizeof g_st_dir, "%s/%s", env->save_dir, MAC_STATE_DIR);
    }
    (void)hm_set_statedir(g_st_dir);
    hm_set_state_hooks(g_st_dir[0] != '\0' ? &hooks : NULL);
}

#endif /* MAC_STATE_PURE_ONLY */
