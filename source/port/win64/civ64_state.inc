/*
 * civ64_state.inc - FORUM-63 (state63): Save States (civ64_state.h; docs/forum-63-record.md "state63").  A part of
 * civ64_start.c (its includes: <windows.h>, host.h, w16_int.h, host_win32.h, profile.h, pdos_scn_slots.h).
 * Nothing here reaches the core except through the emulated input queue (the game's own Ctrl+S, the title menu's
 * own keys) and the host's file chooser answer, as a player's hands would.
 */
#include <shellapi.h>

#include "../platform/w16/queue.h"
#include "civ64_state.h"

/* w16's own functions read here (w16_api.h is not included beside <windows.h>: its message numbers) */
uint16_t w16_GetMenu(uint16_t hwnd);
int16_t w16_IsWindowEnabled(uint16_t hwnd);
uint16_t w16_GetDesktopWindow(void);

/* ---- the pure parts ---------------------------------------------------------------------------------------- */

int civ64_state_file(int slot, char name[13])
{
    if (slot < 0 || slot > CIV64_STATE_SLOTS) {
        name[0] = '\0';
        return -1;
    }
    (void)snprintf(name, 13u, "STATE%d.SAV", slot);
    return 0;
}

int civ64_state_describe(const uint8_t *file, size_t n, int year, int month, int day, int hour, int minute,
                         wchar_t *out, size_t max)
{
    static uint8_t scratch[PDOS_SLOTS_IMAGE];
    PdosSlotHeader h;
    wchar_t leader[PDOS_SLOTS_LEADER + 1];
    wchar_t civ[PDOS_SLOTS_CIV + 1];
    char a[PDOS_SLOTS_LEADER + 1];
    char b[PDOS_SLOTS_CIV + 1];
    int y;
    if (max == 0u) {
        return 0;
    }
    out[0] = L'\0';
    if (file == NULL || n == 0u || !pdos_slots_header(file, n, scratch, &h)) {
        return 0;
    }
    memcpy(a, h.leader, PDOS_SLOTS_LEADER);
    a[PDOS_SLOTS_LEADER] = '\0';
    memcpy(b, h.civ, PDOS_SLOTS_CIV);
    b[PDOS_SLOTS_CIV] = '\0';
    if (MultiByteToWideChar(1252, 0, a, -1, leader, PDOS_SLOTS_LEADER + 1) == 0) {
        leader[0] = L'\0';
    }
    if (MultiByteToWideChar(1252, 0, b, -1, civ, PDOS_SLOTS_CIV + 1) == 0) {
        civ[0] = L'\0';
    }
    y = h.year;
    (void)swprintf(out, max, L"%ls, %ls, %d %ls, saved %04d-%02d-%02d %02d:%02d", civ, leader, y < 0 ? -y : y,
                   y < 0 ? L"BC" : L"AD", year, month, day, hour, minute);
    out[max - 1u] = L'\0';
    return 1;
}

/* one argument appended to out (at *k) as CommandLineToArgvW reads it back: quoted when it is empty or has a blank
 * or a quote; backslashes before a quote (and before the closing quote) doubled, a quote escaped.  0, or -1 (full) */
static int state_arg(const wchar_t *a, wchar_t *out, size_t n, size_t *k)
{
    int quote = a[0] == L'\0' || wcspbrk(a, L" \t\"") != NULL;
    size_t i;
    size_t slashes = 0u;
#define STATE_PUT(c) do { if (*k + 1u >= n) return -1; out[(*k)++] = (c); } while (0)
    if (*k != 0u) {
        STATE_PUT(L' ');
    }
    if (quote) {
        STATE_PUT(L'"');
    }
    for (i = 0u; a[i] != L'\0'; i++) {
        if (a[i] == L'\\') {
            slashes++;
        } else if (a[i] == L'"') {
            size_t j;
            for (j = 0u; j < slashes + 1u; j++) {
                STATE_PUT(L'\\');              /* the backslashes before it once more, and its own */
            }
            slashes = 0u;
        } else {
            slashes = 0u;
        }
        STATE_PUT(a[i]);
    }
    if (quote) {
        size_t j;
        for (j = 0u; j < slashes; j++) {
            STATE_PUT(L'\\');
        }
        STATE_PUT(L'"');
    }
#undef STATE_PUT
    out[*k] = L'\0';
    return 0;
}

int civ64_state_cmdline(int argc, wchar_t **argv, const wchar_t *exe, unsigned drop, int slot, unsigned long pid,
                        wchar_t *out, size_t n)
{
    static const struct { const wchar_t *name; unsigned drop; int value; } gone[] = {
        {L"--graphics", CIV64_STATE_DROP_GRAPHICS, 1}, {L"--zoom", CIV64_STATE_DROP_ZOOM, 1},
        {L"--windowless", CIV64_STATE_DROP_WINDOWLESS, 1}, {L"--crt", CIV64_STATE_DROP_CRT, 1},
        {L"--aspect", CIV64_STATE_DROP_ASPECT, 1}, {L"--fullscreen", 0u, 0}, {L"--scale-mode", 0u, 1},
        {L"--filter", 0u, 1}, {L"--state-load", 0u, 1}, {L"--state-from", 0u, 1}};
    wchar_t num[32];
    size_t k = 0u;
    int i;
    if (n == 0u || argc < 1 || slot < 1 || slot > CIV64_STATE_SLOTS) {
        return -1;
    }
    out[0] = L'\0';
    if (state_arg(exe != NULL ? exe : argv[0], out, n, &k) != 0) {
        return -1;
    }
    for (i = 1; i < argc; i++) {
        size_t g;
        int skip = 0;
        for (g = 0u; g < sizeof gone / sizeof gone[0]; g++) {
            if (wcscmp(argv[i], gone[g].name) == 0 && (gone[g].drop == 0u || (drop & gone[g].drop) != 0u)) {
                skip = 1 + gone[g].value;
                break;
            }
        }
        if (skip != 0) {
            i += skip - 1;
            continue;
        }
        if (state_arg(argv[i], out, n, &k) != 0) {
            return -1;
        }
    }
    (void)swprintf(num, sizeof num / sizeof num[0], L"%d", slot);
    if (state_arg(L"--state-load", out, n, &k) != 0 || state_arg(num, out, n, &k) != 0) {
        return -1;
    }
    (void)swprintf(num, sizeof num / sizeof num[0], L"%lu", pid);
    if (state_arg(L"--state-from", out, n, &k) != 0 || state_arg(num, out, n, &k) != 0) {
        return -1;
    }
    return 0;
}

int civ64_state_save_ask(Civ64StateSave *s, int slot, uint64_t now)
{
    if (slot < 1 || slot > CIV64_STATE_SLOTS || (s->stage != CIV64_STATE_IDLE && s->stage != CIV64_STATE_LATE)) {
        return 0;
    }
    s->stage = CIV64_STATE_ASKED;
    s->slot = slot;
    s->at = now;
    return 1;
}

int civ64_state_save_chooser(Civ64StateSave *s, uint64_t now)
{
    if (s->stage == CIV64_STATE_SENT) {
        s->stage = CIV64_STATE_WRITING;
        s->at = now;
        return 1;
    }
    if (s->stage == CIV64_STATE_LATE) {
        s->stage = CIV64_STATE_IDLE;           /* the keys of a request already refused reached the game after all */
        return 0;
    }
    return -1;
}

int civ64_state_save_tick(Civ64StateSave *s, uint64_t now)
{
    if (s->stage == CIV64_STATE_SENT && now - s->at >= CIV64_STATE_SENT_MS) {
        s->stage = CIV64_STATE_LATE;
        s->at = now;
        return 1;
    }
    if (s->stage == CIV64_STATE_WRITING && now - s->at >= CIV64_STATE_WRITE_MS) {
        s->stage = CIV64_STATE_IDLE;
        return 2;
    }
    if (s->stage == CIV64_STATE_LATE && now - s->at >= CIV64_STATE_LATE_MS) {
        s->stage = CIV64_STATE_IDLE;
    }
    return 0;
}

/* ---- the slots' files -------------------------------------------------------------------------------------- */

static Civ64StateEnv g_st_env;
static wchar_t g_st_dir[CIV64_PATH];           /* Save\States */
static Civ64StateSave g_st_save;               /* the save request */
static int g_st_load;                          /* the restore asked for (1..5), 0: none */
static struct {
    int known;                                 /* the label below is of the file with this size and time */
    int used;
    uint64_t size;
    FILETIME time;
    wchar_t label[96];
} g_st_slot[CIV64_STATE_SLOTS + 1];

static int state_path(int slot, wchar_t out[CIV64_PATH])
{
    char name[13];
    if (g_st_dir[0] == L'\0' || civ64_state_file(slot, name) != 0) {
        return -1;
    }
    return swprintf(out, CIV64_PATH, L"%ls\\%hs", g_st_dir, name) > 0 ? 0 : -1;
}

/* slot's file whole when nothing else has it open for writing (malloc; NULL: none, in use, empty or too large) */
static uint8_t *state_read(int slot, uint32_t *n, FILETIME *time, int exclusive)
{
    wchar_t p[CIV64_PATH];
    HANDLE h;
    LARGE_INTEGER size;
    uint8_t *b = NULL;
    DWORD got = 0u;
    if (state_path(slot, p) != 0) {
        return NULL;
    }
    h = CreateFileW(p, GENERIC_READ, exclusive ? 0u : FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= (LONGLONG)PDOS_SLOTS_FILE_CAP &&
        (b = (uint8_t *)malloc((size_t)size.QuadPart)) != NULL) {
        if (!ReadFile(h, b, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart) {
            free(b);
            b = NULL;
        }
    }
    if (b != NULL && time != NULL) {
        WIN32_FIND_DATAW fd;
        HANDLE f = FindFirstFileW(p, &fd);     /* the file's time as the folder has it (Windows 7's imports) */
        memset(time, 0, sizeof *time);
        if (f != INVALID_HANDLE_VALUE) {
            *time = fd.ftLastWriteTime;
            (void)FindClose(f);
        }
    }
    (void)CloseHandle(h);
    *n = (uint32_t)got;
    return b;
}

/* the host's label hook: what slot holds (cached by the file's size and time) */
static int state_label(int slot, wchar_t *out, int max)
{
    wchar_t p[CIV64_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    if (max > 0) {
        out[0] = L'\0';
    }
    if (slot < 1 || slot > CIV64_STATE_SLOTS || max <= 0 || state_path(slot, p) != 0) {
        return 0;
    }
    f = FindFirstFileW(p, &fd);
    if (f == INVALID_HANDLE_VALUE) {
        g_st_slot[slot].known = 0;
        return 0;
    }
    (void)FindClose(f);
    {
        uint64_t size = ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        if (!g_st_slot[slot].known || g_st_slot[slot].size != size ||
            g_st_slot[slot].time.dwLowDateTime != fd.ftLastWriteTime.dwLowDateTime ||
            g_st_slot[slot].time.dwHighDateTime != fd.ftLastWriteTime.dwHighDateTime) {
            uint32_t n = 0u;
            FILETIME t;
            uint8_t *b = state_read(slot, &n, &t, 0);
            SYSTEMTIME utc;
            SYSTEMTIME lt;
            memset(&lt, 0, sizeof lt);
            if (FileTimeToSystemTime(&fd.ftLastWriteTime, &utc)) {
                if (!SystemTimeToTzSpecificLocalTime(NULL, &utc, &lt)) {
                    lt = utc;
                }
            }
            g_st_slot[slot].used = b != NULL && civ64_state_describe(b, n, lt.wYear, lt.wMonth, lt.wDay, lt.wHour,
                                                                     lt.wMinute, g_st_slot[slot].label,
                                                                     sizeof g_st_slot[slot].label /
                                                                         sizeof g_st_slot[slot].label[0]);
            if (!g_st_slot[slot].used) {
                (void)wcscpy_s(g_st_slot[slot].label, sizeof g_st_slot[slot].label / sizeof g_st_slot[slot].label[0],
                               L"not a saved game");
            }
            free(b);
            g_st_slot[slot].known = 1;
            g_st_slot[slot].size = size;
            g_st_slot[slot].time = fd.ftLastWriteTime;
        }
    }
    (void)wcsncpy_s(out, (size_t)max, g_st_slot[slot].label, _TRUNCATE);
    return g_st_slot[slot].used;
}

static void state_say(const char *text, int slot)
{
    char line[200];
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

/* 1 where the game takes its own Save Game from the keyboard: in play, the active window enabled and no dialog of
 * the game's (the title menu, the advisors' and the popups' boxes are its dialog class), no capture (a menu, a drag),
 * and an enabled window that shows the menu with Save Game not grayed.  The game's accelerator decides once more
 * when it reads the keys (w16's TranslateAccelerator: a grayed item or a disabled window takes the key silently). */
static int state_can_save(void)
{
    uint16_t a = w16_wnd_active();
    uint16_t s;
    if (hw_exit_state() != HW_IN_GAME || a == 0u || !w16_IsWindowEnabled(a) || w16_wnd_class_is(a, "CIVDIALOG") ||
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

/* the timing log: why a save was refused */
static void state_why(void)
{
    char line[200];
    uint16_t a = w16_wnd_active();
    uint16_t s;
    int k = snprintf(line, sizeof line, "refused: state %d active %u enabled %d dialog %d capture %u menus:",
                     hw_exit_state(), (unsigned)a, a != 0u ? (int)w16_IsWindowEnabled(a) : -1,
                     a != 0u ? w16_wnd_class_is(a, "CIVDIALOG") : -1, (unsigned)w16_wnd_capture());
    for (s = w16_wnd_first_child(w16_GetDesktopWindow()); s != 0u && k > 0 && k < 170; s = w16_wnd_next(s)) {
        uint16_t m = w16_GetMenu(s);
        if (m != 0u) {
            k += snprintf(line + k, sizeof line - (size_t)k, " %u(vis %d en %d save %d)", (unsigned)s,
                          w16_wnd_visible(s), (int)w16_IsWindowEnabled(s), state_menu_save(m, 0));
        }
    }
    civ64_state_mark(line);
}

/* the game's own Ctrl+S, as the keyboard gives it (host_sync.c's layouts: repeat 1, the scan code, the release bits) */
static void state_post_save_keys(void)
{
    (void)w16_queue_post_input(0u, W16_WM_KEYDOWN, 0x11u, 1u | (0x1Du << 16), 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYDOWN, 0x53u, 1u | (0x1Fu << 16), 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, 0x53u, 1u | (0x1Fu << 16) | 0xC0000000u, 0, 0);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, 0x11u, 1u | (0x1Du << 16) | 0xC0000000u, 0, 0);
}

/* the save in progress (STATE0.SAV), complete and a saved game: it becomes the slot's file.  1 done, 0 not yet (the
 * game still writes it, or has not begun), -1 it is there, closed, and not a saved game */
static int state_adopt(int slot)
{
    wchar_t from[CIV64_PATH];
    wchar_t to[CIV64_PATH];
    wchar_t line[8];
    uint32_t n = 0u;
    uint8_t *b = state_read(0, &n, NULL, 1);
    int ok;
    if (b == NULL) {
        return 0;
    }
    ok = civ64_state_describe(b, n, 0, 0, 0, 0, 0, line, sizeof line / sizeof line[0]);
    free(b);
    if (!ok || state_path(0, from) != 0 || state_path(slot, to) != 0) {
        return -1;
    }
    if (!MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING)) {
        return -1;
    }
    g_st_slot[slot].known = 0;
    return 1;
}

static void state_save_step(uint64_t now)
{
    wchar_t tmp[CIV64_PATH];
    switch (g_st_save.stage) {
    case CIV64_STATE_ASKED:
        if (!state_can_save()) {
            state_why();
            g_st_save.stage = CIV64_STATE_IDLE;
            state_say("Save State %d: the game cannot be saved at this moment. Save States work where the game's own "
                      "Save Game does: during your turn, at the map.", g_st_save.slot);
            return;
        }
        if (state_path(0, tmp) != 0 ||
            (!CreateDirectoryW(g_st_dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) ||
            (!DeleteFileW(tmp) && GetLastError() != ERROR_FILE_NOT_FOUND)) {
            g_st_save.stage = CIV64_STATE_IDLE;
            state_say("Save State %d could not be saved: the folder Save\\States cannot be written.", g_st_save.slot);
            return;
        }
        state_post_save_keys();
        g_st_save.stage = CIV64_STATE_SENT;
        g_st_save.at = now;
        return;
    case CIV64_STATE_WRITING: {
        int r = state_adopt(g_st_save.slot);
        if (r > 0) {
            g_st_save.stage = CIV64_STATE_IDLE;
            hw_update_menu();
            return;
        }
        if (r < 0) {
            g_st_save.at = now - CIV64_STATE_WRITE_MS;   /* closed and not a saved game: no need to wait */
        }
        break;
    }
    default:
        break;
    }
    switch (civ64_state_save_tick(&g_st_save, now)) {
    case 1:
        state_say("Save State %d: the game did not take Save Game at this moment; nothing was saved.", g_st_save.slot);
        break;
    case 2:
        if (state_path(0, tmp) == 0) {
            (void)DeleteFileW(tmp);
        }
        state_say("Save State %d could not be saved: the game wrote no complete file. The slot is as it was.",
                  g_st_save.slot);
        break;
    default:
        break;
    }
}

/* A line of the Save States' timing in the file the environment names (CIV64_STATE_LOG; the probes' measure, nothing
 * without it): the milliseconds since this process was made, the step. */
void civ64_state_mark(const char *what)
{
    static int on = -1;
    static wchar_t path[CIV64_PATH];
    FILETIME made, gone, kernel, user, now;
    FILE *f;
    if (on < 0) {
        DWORD n = GetEnvironmentVariableW(L"CIV64_STATE_LOG", path, CIV64_PATH);
        on = n > 0u && n < CIV64_PATH;
    }
    if (!on || !GetProcessTimes(GetCurrentProcess(), &made, &gone, &kernel, &user)) {
        return;
    }
    GetSystemTimeAsFileTime(&now);
    f = _wfopen(path, L"a");
    if (f != NULL) {
        uint64_t a = ((uint64_t)made.dwHighDateTime << 32) | made.dwLowDateTime;
        uint64_t b = ((uint64_t)now.dwHighDateTime << 32) | now.dwLowDateTime;
        (void)fprintf(f, "%lu %7.1f %s\n",(unsigned long)GetCurrentProcessId(), (double)(b - a) / 10000.0, what);
        (void)fclose(f);
    }
}

/* ---- Load State: this process starts the new one and waits for it ---------------------------------------------- */

static void state_event_name(unsigned long pid, wchar_t out[64])
{
    (void)swprintf(out, 64u, L"Local\\civ64-state-%lu", pid);
}

static void state_load_step(void)
{
    static wchar_t cmd[32768];
    wchar_t exe[CIV64_PATH];
    wchar_t ev[64];
    wchar_t line[96];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE ready;
    HANDLE both[2];
    wchar_t **argv;
    int argc = 0;
    int slot = g_st_load;
    uint32_t n = 0u;
    uint8_t *b;
    int ok;
    int empty;
    ULONGLONG until;
    DWORD len;
    g_st_load = 0;
    b = state_read(slot, &n, NULL, 0);
    empty = b == NULL;
    ok = !empty && civ64_state_describe(b, n, 0, 0, 0, 0, 0, line, sizeof line / sizeof line[0]);
    free(b);
    if (!ok) {
        state_say(empty ? "Load State %d: the slot is empty." : "Load State %d: the slot's file is not a saved game.",
                  slot);
        return;
    }
    len = GetModuleFileNameW(NULL, exe, CIV64_PATH);
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (len == 0u || len >= CIV64_PATH || argv == NULL) {
        if (argv != NULL) {
            (void)LocalFree(argv);
        }
        state_say("Load State %d: the program's own file name cannot be read.", slot);
        return;
    }
    if (g_st_env.save_settings != NULL) {
        g_st_env.save_settings();              /* the window's place, the graphics, the zoom: as they are now */
    }
    ok = civ64_state_cmdline(argc, argv, exe, g_st_env.drop != NULL ? g_st_env.drop() : 0u, slot,
                             GetCurrentProcessId(), cmd, sizeof cmd / sizeof cmd[0]) == 0;
    (void)LocalFree(argv);
    state_event_name(GetCurrentProcessId(), ev);
    ready = ok ? CreateEventW(NULL, TRUE, FALSE, ev) : NULL;
    if (ready == NULL) {
        state_say("Load State %d could not be started.", slot);
        return;
    }
    if (g_st_env.instance != NULL) {
        g_st_env.instance(0);                  /* the new process takes the single-instance lock */
    }
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0u, NULL, NULL, &si, &pi)) {
        (void)CloseHandle(ready);
        if (g_st_env.instance != NULL) {
            g_st_env.instance(1);
        }
        state_say("Load State %d could not be started: the program cannot be run again.", slot);
        return;
    }
    (void)CloseHandle(pi.hThread);
    civ64_state_mark("load: new process made");
    (void)AllowSetForegroundWindow(pi.dwProcessId);
    host_play_sound(NULL, 0);                  /* this game's sound ends here */
    both[0] = ready;
    both[1] = pi.hProcess;
    until = GetTickCount64() + 60000u;
    for (;;) {
        /* this window stays as it is (its picture repainted) until the new one is ready or has ended */
        MSG m;
        DWORD w = MsgWaitForMultipleObjects(2u, both, FALSE, 100u, QS_PAINT);
        if (w == WAIT_OBJECT_0) {
            hw_state_leave(0);                 /* the restored game shows: this process is done */
        }
        if (w == WAIT_OBJECT_0 + 1u) {
            break;                             /* the new process ended without the game (it said why) */
        }
        while (PeekMessageW(&m, NULL, WM_PAINT, WM_PAINT, PM_REMOVE)) {
            (void)DispatchMessageW(&m);
        }
        if (GetTickCount64() >= until) {
            hw_state_leave(0);                 /* it runs and never said ready: one civ64 at most */
        }
    }
    (void)CloseHandle(pi.hProcess);
    (void)CloseHandle(ready);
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
    unsigned long from;
    void (*show)(int failed);
    ULONGLONG began;
    ULONGLONG key_at;
    ULONGLONG choice_at;
    ULONGLONG stage_at;
    ULONGLONG frame_at;
    ULONGLONG ready_at;
    uint32_t frames;
    int polls;
} g_st_r;

/* 1 when the game's active window is its title menu: a dialog of the game's whose second row (the rows are child
 * windows 500..) is "Load a Saved Game".  Only then Return is sent: on any other dialog it would choose something */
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
    {
        static uint16_t seen;                  /* the timing log: a dialog that is not the title menu, once */
        if (seen != a) {
            char line[200];
            int k = snprintf(line, sizeof line, "dialog %u, not the title menu:", (unsigned)a);
            seen = a;
            for (h = w16q_wnd_first(a), n = 0; h != 0u && n < 8 && k > 0 && k < 150; h = w16q_wnd_next(h), n++) {
                W16qWnd w;
                if (w16q_wnd(h, &w)) {
                    k += snprintf(line + k, sizeof line - (size_t)k, " %u '%.12s'", (unsigned)w.id, w.text);
                }
            }
            civ64_state_mark(line);
        }
    }
    return 0;
#else
    return a != 0u && w16_wnd_class_is(a, "CIVDIALOG");
#endif
}

int civ64_state_restoring(void)
{
    return g_st_r.stage != STATE_R_NONE && g_st_r.stage != STATE_R_DONE;
}

static void state_r_key(uint16_t vk, uint8_t scan, uint8_t ch)
{
    (void)w16_queue_post_key(0u, W16_WM_KEYDOWN, vk, 1u | ((uint32_t)scan << 16), ch);
    (void)w16_queue_post_input(0u, W16_WM_KEYUP, vk, 1u | ((uint32_t)scan << 16) | 0xC0000000u, 0, 0);
}

/* the restore's end: the run's graphics, the window, the sound; the waiting civ64 told */
static void state_r_end(int failed)
{
    wchar_t ev[64];
    HANDLE h;
    g_st_r.stage = STATE_R_DONE;
    hw_state_quiet(0);
    hw_state_reveal();
    civ64_state_mark(failed ? "shown (failed)" : "shown");
    if (g_st_r.from != 0u) {
        state_event_name(g_st_r.from, ev);
        h = OpenEventW(EVENT_MODIFY_STATE, FALSE, ev);
        if (h != NULL) {
            (void)SetEvent(h);
            (void)CloseHandle(h);
        }
    }
    if (failed) {
        state_say("Save State %d could not be restored: the game did not load it.", g_st_r.slot);
    }
}

static void state_restore_step(void)
{
    ULONGLONG now = GetTickCount64();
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
        /* the Windows graphics show (unseen): the intro ends at a key; the title menu (the game's dialog class, the
         * active window, before the game window exists) takes the letter of "Load a Saved Game" and Return.  The
         * letter is also the intro's key: at the title it only selects that row, however often it comes */
        a = w16_wnd_active();
        if (hw_exit_state() != HW_IN_SETUP || w16_queue_input_count() != 0u) {
            break;                             /* one key at a time: nothing of this is left for the game */
        }
        if (state_title_menu(a)) {
            if (g_st_r.choice_at == 0u || now - g_st_r.choice_at >= STATE_R_TITLE_MS) {
                civ64_state_mark("title menu: load chosen");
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
        if (hw_exit_state() == HW_IN_GAME) {
            /* the game window is open.  The game is there when it takes Save Game (it waits for the player) and its
             * picture has stopped changing for a moment, or has had its time */
            uint32_t frames = hw_frames();
            if (g_st_r.polls++ == 0) {
                civ64_state_mark("in game");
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
                civ64_state_mark("game takes Save Game");
            }
            if ((g_st_r.ready_at != 0u && (now - g_st_r.frame_at >= STATE_R_STILL_MS ||
                                           now - g_st_r.ready_at >= STATE_R_SETTLE_MS)) ||
                now - g_st_r.stage_at >= 5000u) {
                civ64_state_mark("game waits");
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
        /* the style's switch is in at the presentation's next ticks */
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

void civ64_state_restore(int slot, unsigned long from, void (*show)(int failed))
{
    memset(&g_st_r, 0, sizeof g_st_r);
    g_st_r.stage = STATE_R_TITLE;
    g_st_r.slot = slot;
    g_st_r.from = from;
    g_st_r.show = show;
    g_st_r.began = GetTickCount64();
    hw_state_quiet(1);
    civ64_state_mark("game starts");
}

/* ---- the host's hooks ------------------------------------------------------------------------------------------ */

static void state_command(int load, int slot)
{
    if (slot < 1 || slot > CIV64_STATE_SLOTS || civ64_state_restoring() || g_st_load != 0) {
        return;
    }
    if (load) {
        civ64_state_mark("load asked");
        g_st_load = slot;
    } else if (!civ64_state_save_ask(&g_st_save, slot, GetTickCount64())) {
        host_beep();                           /* a save is on its way */
    }
}

static int state_chooser(int save, char name[13])
{
    if (!save) {
        if (g_st_r.stage == STATE_R_TITLE) {
            (void)civ64_state_file(g_st_r.slot, name);
            civ64_state_mark("chooser answered");
            g_st_r.stage = STATE_R_LOADING;
            g_st_r.stage_at = GetTickCount64();
            g_st_r.polls = 0;
            return 1;
        }
        return -1;
    }
    {
        int r = civ64_state_save_chooser(&g_st_save, GetTickCount64());
        if (r > 0) {
            (void)civ64_state_file(0, name);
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
    if (civ64_state_restoring()) {
        state_restore_step();
    } else {
        if (g_st_save.stage != CIV64_STATE_IDLE) {
            state_save_step(GetTickCount64());
        }
        if (g_st_load != 0 && g_st_save.stage != CIV64_STATE_ASKED && g_st_save.stage != CIV64_STATE_SENT &&
            g_st_save.stage != CIV64_STATE_WRITING) {
            state_load_step();
        }
    }
    inside = 0;
}

void civ64_state_start(const Civ64StateEnv *env)
{
    static const HwStateHooks hooks = {state_command, state_label, state_chooser, state_poll};
    g_st_env = *env;
    g_st_dir[0] = L'\0';
    if (env->save_dir != NULL && wcslen(env->save_dir) + 1u + wcslen(CIV64_STATE_DIR) < CIV64_PATH - 16u) {
        (void)swprintf(g_st_dir, CIV64_PATH, L"%ls\\%ls", env->save_dir, CIV64_STATE_DIR);
    }
    (void)hw_set_statedir(g_st_dir);
    hw_set_state_hooks(g_st_dir[0] != L'\0' ? &hooks : NULL);
}
