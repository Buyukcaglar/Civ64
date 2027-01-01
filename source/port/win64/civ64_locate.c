/*
 * civ64_locate.c - where civ64.exe finds the game's files (extension phase R; civ64_locate.h).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../platform/win32/host_win32.h"
#include "../present/dos/pdos_registry.h"
#include "../present/gmod.h"
#include "../present/gmodlist.h"
#include "../present/pmod.h"                  /* MODERN-03c: pmod_manifest_files */
#include "../present/dos/pdos_audio.h"        /* GAMEDATA-61: the PC-98 YSOUND.CVL pin */
#include "../present/dos/pdos_p98st.h"        /* GAMEDATA-61: the PC-98 files' pins */
#include "../present/pamiga_assets.h"         /* GAMEDATA-61: the Amiga files' check */
#include "../present/pamiga_registry.h"
#include "../present/pamiga_tunes.h"
#include "../present/patari.h"                /* GAMEDATA-61: the Atari ST files' check */
#include "../present/patari_registry.h"
#include "../present/psnes_audio.h"           /* GAMEDATA-61: the SNES cartridge pin */
#include "../res/zip.h"
#include "../res/zipf.h"                    /* MODERN-03c: a Modern pack's ZIP of any size */
#include "civ64_locate.h"

#define MAX_ZIP_FILE (768u * 1024u * 1024u)
#define MAX_EXE_FILE (4u * 1024u * 1024u)

#define MAX_WAV_FILE (64u * 1024u * 1024u)   /* extension AMS: one alternative sound */
static Civ64PickFn g_pick_fn;          /* tests (civ64_locate_set_ui); NULL: the file dialog */
static Civ64SayFn g_say_fn;            /* tests; NULL: a message box */
static HWND g_owner;                   /* the dialogs' owner (Locate during a run), else NULL */

/* ---- messages ---------------------------------------------------------------------------------- */
static void narrow(const wchar_t *w, char *out, size_t n)
{
    if (n == 0u) {
        return;
    }
    if (WideCharToMultiByte(1252, 0, w, -1, out, (int)n, NULL, NULL) == 0) {
        out[0] = '\0';
    }
    out[n - 1u] = '\0';
}

/* fmt has one %s (the path) and, when detail is given, a second %s */
static int failp(char *err, size_t n, const char *fmt, const wchar_t *path, const char *detail)
{
    char p[CIV64_PATH * 2];
    narrow(path != NULL ? path : L"", p, sizeof p);
    if (detail != NULL) {
        snprintf(err, n, fmt, p, detail);
    } else {
        snprintf(err, n, fmt, p);
    }
    return -1;
}

static void say(const char *text, UINT icon)
{
    wchar_t w[1200];
    if (g_say_fn != NULL) {
        g_say_fn(text);
        return;
    }
    if (MultiByteToWideChar(1252, 0, text, -1, w, (int)(sizeof w / sizeof w[0])) == 0) {
        w[0] = L'\0';
    }
    (void)hw_message_box(g_owner, w, HOST_CAPTIONW, MB_OK | icon);   /* extension UX4: dark mode too */
}

/* ---- paths ------------------------------------------------------------------------------------- */
int civ64_exe_dir(wchar_t out[CIV64_PATH])
{
    DWORD n = GetModuleFileNameW(NULL, out, CIV64_PATH);
    wchar_t *slash;
    if (n == 0u || n >= CIV64_PATH || (slash = wcsrchr(out, L'\\')) == NULL) {
        return -1;
    }
    *slash = L'\0';
    return 0;
}

/* a\b into out (a without its trailing separators): 0, or -1 when too long */
static int join(wchar_t out[CIV64_PATH], const wchar_t *a, const wchar_t *b)
{
    size_t la = wcslen(a);
    size_t lb = wcslen(b);
    while (la > 0u && (a[la - 1u] == L'\\' || a[la - 1u] == L'/')) {
        la--;
    }
    if (la + 1u + lb + 1u > CIV64_PATH) {
        return -1;
    }
    memmove(out, a, la * sizeof(wchar_t));
    out[la] = L'\\';
    memcpy(out + la + 1u, b, (lb + 1u) * sizeof(wchar_t));
    return 0;
}

static int is_dir(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0u;
}

static int is_file(const wchar_t *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}

/* equal ignoring ASCII case (other characters exactly) */
static int ascii_ieq(const wchar_t *a, const char *b)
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

/* the entry of dir named `name` ignoring ASCII case, a folder (want_dir) or a file: 1 and its path in
 * out; of several (a case-sensitive folder) the ordinal smallest name; 0 when there is none
 * (host_win32.c hw_find_name, shared with the DOS read service since extension D2) */
static int find_name(const wchar_t *dir, const char *name, int want_dir, wchar_t out[CIV64_PATH])
{
    return hw_find_name(dir, name, want_dir, out, CIV64_PATH);
}

static int read_file(const wchar_t *p, uint32_t max, uint8_t **data, uint32_t *size)
{
    HANDLE h;
    LARGE_INTEGER s;
    DWORD got = 0u;
    uint8_t *buf;
    *data = NULL;
    *size = 0u;
    h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    if (!GetFileSizeEx(h, &s) || s.QuadPart < 0 || s.QuadPart > (LONGLONG)max) {
        CloseHandle(h);
        return -2;
    }
    buf = (uint8_t *)malloc((size_t)s.QuadPart + 1u);
    if (buf == NULL || (s.QuadPart > 0 && (!ReadFile(h, buf, (DWORD)s.QuadPart, &got, NULL) ||
                                           got != (DWORD)s.QuadPart))) {
        free(buf);
        CloseHandle(h);
        return -1;
    }
    CloseHandle(h);
    *data = buf;
    *size = (uint32_t)s.QuadPart;
    return 0;
}

/* ---- the save folder and GameData (the user's direction of 2026-10-29; civ64_locate.h) ------------------- */
/* dir, created when missing, when a file can be created in it: 1, else 0 */
static int writable_dir(const wchar_t *dir)
{
    wchar_t probe[CIV64_PATH];
    HANDLE h;
    if ((!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) || !is_dir(dir) ||
        join(probe, dir, L"civ64-write-check.tmp") != 0) {
        return 0;
    }
    h = CreateFileW(probe, GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    CloseHandle(h);
    return 1;
}

int civ64_save_dir(const Civ64Where *w, wchar_t out[CIV64_PATH], char *err, size_t n)
{
    wchar_t p[CIV64_PATH];
    /* never inside the original installation (prompt 2.1: original\CIVWIN is never modified) */
    if (!hw_refused_dir(w->exe_dir) && join(p, w->exe_dir, CIV64_SAVE) == 0 && writable_dir(p)) {
        wcscpy(out, p);
        return 0;
    }
    if (w->user_root[0] != L'\0' && (CreateDirectoryW(w->user_root, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) &&
        join(p, w->user_root, CIV64_SAVE) == 0 && writable_dir(p)) {
        wcscpy(out, p);
        return 0;
    }
    return failp(err, n,
                 "No folder for the saved games can be written: neither Save in %s nor Save in "
                 "%%LOCALAPPDATA%%\\civ64.",
                 w->exe_dir, NULL);
}

int civ64_gamedata(const Civ64Where *w, const char *name, wchar_t out[CIV64_PATH])
{
    wchar_t dir[CIV64_PATH];
    return find_name(w->exe_dir, "gamedata", 1, dir) && find_name(dir, name, 0, out);
}

int civ64_modern_pack(const Civ64Where *w, wchar_t out[CIV64_PATH])
{
    wchar_t dir[CIV64_PATH];
    return find_name(w->exe_dir, "gamedata", 1, dir) &&
           (find_name(dir, "civ-modern.zip", 0, out) || find_name(dir, "civ-modern", 1, out));
}

/* ---- the pinned executables -------------------------------------------------------------------- */
static int exe_ok(const uint8_t *d, uint32_t n, int dos)
{
    char sha[65];
    if (n != (dos ? CIV64_DOS_EXE_SIZE : CIV_EXE_SIZE)) {
        return 0;
    }
    sha256_hex(d, n, sha);
    return strcmp(sha, dos ? CIV64_DOS_EXE_SHA256 : CIV_EXE_SHA256) == 0;
}

/* Extension DV (a player's report of 2026-10-23; docs/ext-DV-record.md): the DOS version is valid only with every
 * file the DOS asset store verifies (pdos_pins: the "req" files of tests/dos-files.txt), each of its pinned size and
 * SHA-256, the rule of pdos_assets_open (E.4.2 step 2), so that a source accepted here (--dos-data, found next to
 * civ64.exe, remembered, chosen at the start or by "Locate DOS files...") opens the store.  Before, only CIV.EXE was
 * checked: a copy with another file changed or missing (a mod's, another release's) was accepted, the switch to the
 * DOS graphics was refused naming that file, and Locate accepted the same copy again, at every start.  CIV.EXE itself
 * is checked before (exe_ok).  The files of the folder dir (z NULL; hw_find_name), else of the ZIP z in the folder
 * of its CIV.EXE (the first plen characters of base); where names the folder or the ZIP.  0, or -1 with the sentence
 * naming the file in err. */
static int dos_files_ok(const wchar_t *dir, const ZipArchive *z, const char *base, size_t plen,
                        const wchar_t *where, char *err, size_t n)
{
    int i;
    for (i = 0; i < PDOS_F_COUNT; i++) {
        const PdosPin *pin = &pdos_pins[i];
        uint8_t *d = NULL;
        uint32_t s = 0u;
        char sha[65] = "";
        int r;                                 /* 0 read, 1 missing, 2 not readable, 3 different */
        if (pin->use != PDOS_USE_REQ || i == PDOS_F_CIV_EXE) {
            continue;
        }
        if (z == NULL) {
            wchar_t f[CIV64_PATH];
            r = !find_name(dir, pin->name, 0, f) ? 1 : read_file(f, MAX_EXE_FILE, &d, &s);
            r = r == -2 ? 3 : r == -1 ? 2 : r;
        } else {
            char full[ZIP_MAX_NAME + 16u];
            char zerr[600];
            int e;
            snprintf(full, sizeof full, "%.*s%s", (int)plen, base, pin->name);
            e = zip_find(z, full);
            if (e < 0 || z->entries[e].is_dir) {
                r = 1;
            } else if (z->entries[e].usize != pin->size) {
                r = 3;
            } else {
                s = z->entries[e].usize;
                d = (uint8_t *)malloc(s != 0u ? s : 1u);
                r = d != NULL && zip_extract(z, (uint32_t)e, d, zerr, sizeof zerr) == 0 ? 0 : 2;
            }
        }
        if (r == 0) {
            if (s == pin->size) {
                sha256_hex(d, s, sha);
            }
            r = s == pin->size && strcmp(sha, pin->sha256) == 0 ? 0 : 3;
        }
        free(d);
        if (r == 1) {
            return failp(err, n,
                         z == NULL ? "The folder %s holds no %s. civ64 needs every file of Civilization for DOS "
                                     "475.05 for the DOS graphics."
                                   : "The ZIP file %s holds no %s next to CIV.EXE. civ64 needs every file of "
                                     "Civilization for DOS 475.05 for the DOS graphics.",
                         where, pin->name);
        }
        if (r == 2) {
            return failp(err, n,
                         z == NULL ? "In the folder %s, %s cannot be read." : "In the ZIP file %s, %s cannot be read.",
                         where, pin->name);
        }
        if (r == 3) {
            return failp(err, n,
                         z == NULL ? "In the folder %s, %s is not the file of Civilization for DOS civ64 knows (its "
                                     "size or SHA-256 differs). The DOS graphics need the unchanged files of "
                                     "version 475.05."
                                   : "In the ZIP file %s, %s is not the file of Civilization for DOS civ64 knows (its "
                                     "size or SHA-256 differs). The DOS graphics need the unchanged files of "
                                     "version 475.05.",
                         where, pin->name);
        }
    }
    return 0;
}

/* a folder holding the pinned civ.exe (Windows) or CIV.EXE (DOS): 0, or -1 with the reason */
static int check_dir(const wchar_t *dir, int dos, char *err, size_t n)
{
    wchar_t full[CIV64_PATH];
    wchar_t exe[CIV64_PATH];
    uint8_t *d;
    uint32_t s;
    int ok;
    DWORD len = GetFullPathNameW(dir, CIV64_PATH, full, NULL);
    if (len == 0u || len >= CIV64_PATH || !is_dir(full)) {
        return failp(err, n, "The folder %s does not exist.", dir, NULL);
    }
    if (!dos && hw_refused_dir(full)) {
        return failp(err, n,
                     "The folder %s is refused: civ64 never runs in the original game directory "
                     "(original\\CIVWIN).",
                     full, NULL);
    }
    if (!find_name(full, "civ.exe", 0, exe)) {
        return failp(err, n, dos ? "The folder %s holds no CIV.EXE of Civilization for DOS."
                                 : "The folder %s holds no civ.exe of Civilization for Windows.",
                     full, NULL);
    }
    if (read_file(exe, MAX_EXE_FILE, &d, &s) != 0) {
        return failp(err, n, "%s cannot be read.", exe, NULL);
    }
    ok = exe_ok(d, s, dos);
    free(d);
    if (!ok) {
        return failp(err, n,
                     dos ? "%s is not the DOS version civ64 knows (its size or SHA-256 differs). Version 475.05 is "
                           "required."
                         : "%s is not the pinned version (its size or SHA-256 differs).",
                     exe, NULL);
    }
    return dos ? dos_files_ok(full, NULL, NULL, 0u, full, err, n) : 0;   /* extension DV */
}

/* the one entry named civ.exe (ignoring case) in any folder: its index and its folder's length in
 * *prefix; -1 none, -2 more than one (res/zip.c zip_find_base since extension D2) */
static int find_exe(const ZipArchive *z, size_t *prefix)
{
    return zip_find_base(z, "civ.exe", prefix);
}

/* a ZIP's bytes and directory (zip_open), with its executable found and checked: 0, or -1 */
static int open_zip(const wchar_t *zip, int dos, uint8_t **zd, uint32_t *zs, ZipArchive *z,
                    int *exe, size_t *prefix, char *err, size_t n)
{
    char zerr[600];
    uint8_t *d;
    int r;
    r = read_file(zip, MAX_ZIP_FILE, zd, zs);
    if (r == -2) {
        return failp(err, n, "The ZIP file %s is too large.", zip, NULL);
    }
    if (r != 0) {
        return failp(err, n, "The ZIP file %s cannot be read.", zip, NULL);
    }
    if (zip_open(z, *zd, *zs, zerr, sizeof zerr) != 0) {
        free(*zd);
        *zd = NULL;
        return failp(err, n, "The ZIP file %s cannot be used. %s", zip, zerr);
    }
    *exe = find_exe(z, prefix);
    if (*exe < 0) {
        zip_close(z);
        free(*zd);
        *zd = NULL;
        return failp(err, n,
                     *exe == -1 ? (dos ? "The ZIP file %s holds no CIV.EXE of Civilization for DOS."
                                       : "The ZIP file %s holds no civ.exe of Civilization for Windows.")
                                : "The ZIP file %s holds more than one civ.exe.",
                     zip, NULL);
    }
    if (z->entries[*exe].usize != (dos ? CIV64_DOS_EXE_SIZE : CIV_EXE_SIZE)) {
        r = -1;
    } else {
        d = (uint8_t *)malloc(z->entries[*exe].usize);
        r = d != NULL && zip_extract(z, (uint32_t)*exe, d, zerr, sizeof zerr) == 0 &&
                    exe_ok(d, z->entries[*exe].usize, dos)
                ? 0
                : -1;
        free(d);
    }
    if (r != 0) {
        zip_close(z);
        free(*zd);
        *zd = NULL;
        return failp(err, n,
                     dos ? "The ZIP file %s does not hold the DOS version civ64 knows (CIV.EXE differs). Version "
                           "475.05 is required."
                         : "The ZIP file %s does not hold the pinned civ.exe (its size or SHA-256 "
                           "differs).",
                     zip, NULL);
    }
    if (dos && dos_files_ok(NULL, z, z->entries[*exe].name, *prefix, zip, err, n) != 0) {   /* extension DV */
        zip_close(z);
        free(*zd);
        *zd = NULL;
        return -1;
    }
    return 0;
}

/* ---- the Windows ZIP: read in memory, never extracted (the user's direction of 2026-10-29) ------------- */
static int win_zip(const wchar_t *zip, Civ64Found *f, char *err, size_t n)
{
    uint8_t *zd = NULL;
    uint32_t zs = 0u;
    ZipArchive z;
    int exe;
    size_t prefix;
    if (open_zip(zip, 0, &zd, &zs, &z, &exe, &prefix, err, n) != 0) {
        return -1;
    }
    zip_close(&z);                             /* the data source opens it again (hw_set_datazip) */
    free(f->win_zip);
    f->win_zip = zd;
    f->win_zip_size = zs;
    f->win_dir[0] = L'\0';
    wcscpy(f->win_from, zip);
    return 0;
}

/* ---- the DOS version ----------------------------------------------------------------------------- */
static int dos_zip(const wchar_t *zip, Civ64Found *f, char *err, size_t n)
{
    uint8_t *zd = NULL;
    uint32_t zs = 0u;
    ZipArchive z;
    int exe;
    size_t prefix;
    if (open_zip(zip, 1, &zd, &zs, &z, &exe, &prefix, err, n) != 0) {
        return -1;
    }
    zip_close(&z);                             /* the later phases open it again */
    free(f->dos_zip);
    f->dos_zip = zd;
    f->dos_zip_size = zs;
    wcscpy(f->dos_from, zip);
    return 0;
}

/* a path the player gave or chose: a folder, a civ.exe / CIV.EXE (its folder) or a ZIP; '/' separates as '\\'
 * does (GetFullPathNameW gives the folder with '\\', and a drive's root keeps its own: C:\) */
static int use_path(const wchar_t *p, int dos, Civ64Found *f, char *err, size_t n)
{
    wchar_t dir[CIV64_PATH];
    const wchar_t *base = p;
    const wchar_t *q;
    size_t len = wcslen(p);
    DWORD full;
    for (q = p; *q != L'\0'; q++) {
        if (*q == L'\\' || *q == L'/') {
            base = q + 1;
        }
    }
    if (is_dir(p)) {
        full = GetFullPathNameW(p, CIV64_PATH, dir, NULL);
        if (full == 0u || full >= CIV64_PATH) {
            return failp(err, n, "The folder %s cannot be used.", p, NULL);
        }
        if (check_dir(dir, dos, err, n) != 0) {
            return -1;
        }
    } else if (is_file(p) && ascii_ieq(base, "civ.exe")) {
        wchar_t *parent;
        full = GetFullPathNameW(p, CIV64_PATH, dir, NULL);
        if (full == 0u || full >= CIV64_PATH || (parent = wcsrchr(dir, L'\\')) == NULL) {
            return failp(err, n, "%s cannot be used.", p, NULL);
        }
        if (parent == dir + 2 && dir[1] == L':') {
            parent[1] = L'\0';
        } else {
            *parent = L'\0';
        }
        if (check_dir(dir, dos, err, n) != 0) {
            return -1;
        }
    } else if (is_file(p) && len > 4u && ascii_ieq(p + len - 4u, ".zip")) {
        return dos ? dos_zip(p, f, err, n) : win_zip(p, f, err, n);
    } else {
        return failp(err, n, dos ? "%s is not a folder, CIV.EXE or a ZIP file of Civilization for DOS."
                                 : "%s is not a folder, civ.exe or a ZIP file of Civilization for Windows.",
                     p, NULL);
    }
    if (dos) {
        free(f->dos_zip);
        f->dos_zip = NULL;
        f->dos_zip_size = 0u;
        wcscpy(f->dos_from, dir);
    } else {
        free(f->win_zip);
        f->win_zip = NULL;
        f->win_zip_size = 0u;
        wcscpy(f->win_dir, dir);
        wcscpy(f->win_from, dir);
    }
    return 0;
}

/* civ64_cfg_save failed for settings that have a file (an empty path: no per-user folder, nothing is ever saved) */
static int save_failed(const Civ64Cfg *cfg)
{
    return cfg->path[0] != L'\0' && civ64_cfg_save(cfg) != 0;
}

/* OPT-STATE-003 (docs/options-save-record.md): a start-up answer's key staged on a copy of the settings (the keys of
 * remove, a NULL-ended list when given, removed there too) and committed.  0, or -1 with the settings unchanged
 * (refused or not written): the run still uses the answer, and the caller says that it is not remembered. */
static int stage_answer(Civ64Cfg *cfg, const char *key, const wchar_t *value, const char *const *remove)
{
    Civ64Cfg next = *cfg;
    while (remove != NULL && *remove != NULL) {
        (void)civ64_cfg_unset(&next, *remove++);
    }
    if (civ64_cfg_set(&next, key, value) != 0) {
        return -1;
    }
    return civ64_cfg_commit(cfg, &next) < 0 ? -1 : 0;
}

/* GAMEDATA-61: the keys (a NULL-ended list) removed from the settings and committed when one was there: 0, or -1 (not
 * written; the settings unchanged) */
static int stage_remove(Civ64Cfg *cfg, const char *const *keys)
{
    Civ64Cfg next = *cfg;
    int removed = 0;
    while (*keys != NULL) {
        removed += civ64_cfg_unset(&next, *keys++);
    }
    return removed == 0 || civ64_cfg_commit(cfg, &next) >= 0 ? 0 : -1;
}

/* GAMEDATA-61: the location keys of the Windows, DOS and Custom audio files (the archive in GameData replaces them) */
static const char *const g_win_keys[] = {"windows_data", "windows_preferred", NULL};
static const char *const g_dos_keys[] = {"dos_data", "dos_preferred", NULL};
static const char *const g_music_keys[] = {"music_data", "music_preferred", NULL};

/* GAMEDATA-61: civ64_data_import with the wait cursor */
static int adopt(const Civ64Where *w, int ed, const wchar_t *p, wchar_t out[CIV64_PATH], int *copied, char *err,
                 size_t n)
{
    HCURSOR was = SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    int r = civ64_data_import(w, ed, p, out, copied, err, n);
    (void)SetCursor(was);
    return r;
}

/* GAMEDATA-61: a location remembered by an earlier build (its files there and valid) copied into GameData once, silently;
 * the keys then removed: 0 with the archive in out, or -1 (not copied, e.g. GameData not writable: the location is
 * still read where it is, and the copy is tried again at the next start) */
static int migrate(const Civ64Where *w, Civ64Cfg *cfg, int ed, const wchar_t *rem, const char *const *keys,
                   wchar_t out[CIV64_PATH])
{
    char ignored[1024];
    int copied = 0;
    if (civ64_data_import(w, ed, rem, out, &copied, ignored, sizeof ignored) != 0) {
        return -1;
    }
    (void)stage_remove(cfg, keys);
    return 0;
}

/* ---- asking (the Windows file dialog; its own most-recently-used records, FIDELITY) --------------- */
static int pick(const wchar_t *title, int dos, wchar_t out[CIV64_PATH])
{
    IFileOpenDialog *d = NULL;
    IShellItem *it = NULL;
    PWSTR name = NULL;
    COMDLG_FILTERSPEC types[2];
    HRESULT co;
    int r = 0;
    if (g_pick_fn != NULL) {
        return g_pick_fn(title, dos, out);
    }
    co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    types[0].pszName = dos == 2 ? L"A WAV file or a ZIP file" : dos ? L"CIV.EXE or a ZIP file" : L"civ.exe or a ZIP file";
    types[0].pszSpec = dos == 2 ? L"*.wav;*.zip" : L"civ.exe;*.zip";   /* extension AMS: dos 2 */
    types[1].pszName = L"All files";
    types[1].pszSpec = L"*.*";
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IFileOpenDialog, (void **)&d)) &&
        d != NULL) {
        FILEOPENDIALOGOPTIONS o = 0;
        (void)d->lpVtbl->SetTitle(d, title);
        (void)d->lpVtbl->SetFileTypes(d, 2u, types);
        if (SUCCEEDED(d->lpVtbl->GetOptions(d, &o))) {
            (void)d->lpVtbl->SetOptions(d, o | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST |
                                               FOS_PATHMUSTEXIST);
        }
        if (SUCCEEDED(d->lpVtbl->Show(d, g_owner)) && SUCCEEDED(d->lpVtbl->GetResult(d, &it)) &&
            it != NULL && SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &name)) &&
            name != NULL && wcslen(name) < CIV64_PATH) {
            wcscpy(out, name);
            r = 1;
        }
        CoTaskMemFree(name);
        if (it != NULL) {
            it->lpVtbl->Release(it);
        }
        d->lpVtbl->Release(d);
    }
    if (SUCCEEDED(co)) {
        CoUninitialize();
    }
    return r;
}

static int ask_windows(const Civ64Where *w, Civ64Cfg *cfg, Civ64Found *f, char *err, size_t n)
{
    for (;;) {
        wchar_t p[CIV64_PATH], zip[CIV64_PATH];
        int copied = 0;
        int r = hw_message_box(NULL,             /* extension UX4: the colour preference's mode */
                               L"Civilization for Windows was not found.\n\n"
                               L"civ64 looks for Civ-Windows.zip in the GameData folder beside "
                               L"civ64.exe.\n\n"
                               L"Choose the game's civ.exe, or a ZIP file of the game. civ64 copies the files it "
                               L"needs into the GameData folder as Civ-Windows.zip and uses them from there.",
                               HOST_CAPTIONW, MB_OKCANCEL | MB_ICONINFORMATION);
        if (r != IDOK) {
            snprintf(err, n, "Civilization for Windows was not found, and no location was chosen.");
            return -1;
        }
        if (!pick(L"Civilization for Windows: choose civ.exe or a ZIP file", 0, p)) {
            /* Cancel: ends at once, as the question's Cancel (GAMEDATA-61 fix) */
            snprintf(err, n, "Civilization for Windows was not found, and no location was chosen.");
            return -1;
        }
        /* GAMEDATA-61: checked, copied into GameData, then used from there */
        if (use_path(p, 0, f, err, n) != 0 || adopt(w, CIV64_ED_WINDOWS, p, zip, &copied, err, n) != 0 ||
            win_zip(zip, f, err, n) != 0) {
            say(err, MB_ICONWARNING);
            continue;
        }
        f->win_src = CIV64_SRC_CHOSEN;
        if (stage_remove(cfg, g_win_keys) != 0) {
            say("The old Windows location could not be removed from the settings.", MB_ICONWARNING);
        }
        return 0;
    }
}

int civ64_locate_dos_choose(const Civ64Where *w, Civ64Cfg *cfg, void *owner)
{
    int r = -1;
    g_owner = (HWND)owner;                     /* owned: the game window waits, disabled */
    while (r < 0) {
        wchar_t p[CIV64_PATH], zip[CIV64_PATH];
        char err[1024];
        Civ64Found f;
        int copied = 0;
        memset(&f, 0, sizeof f);
        if (!pick(L"Civilization for DOS: choose CIV.EXE or a ZIP file", 1, p)) {
            r = 0;                             /* cancelled: nothing recorded */
            break;
        }
        if (use_path(p, 1, &f, err, sizeof err) != 0) {
            civ64_found_free(&f);
            say(err, MB_ICONWARNING);          /* refused: said once, the pick ends (GAMEDATA-61 fix) */
            r = 0;
            break;
        }
        civ64_found_free(&f);                  /* only checked; the store is not reopened */
        /* GAMEDATA-61: copied into GameData as Civ-DOS.zip, which the next start reads; the location is not kept */
        if (adopt(w, CIV64_ED_DOS, p, zip, &copied, err, sizeof err) != 0) {
            say(err, MB_ICONWARNING);
            r = 0;
            break;
        }
        {
            Civ64Cfg next = *cfg;              /* the settings change only when saved */
            int removed = civ64_cfg_unset(&next, "dos_data") + civ64_cfg_unset(&next, "dos_preferred");
            const wchar_t *ask = civ64_cfg_get(&next, "dos_ask");
            if (ask != NULL && wcscmp(ask, L"never") == 0) {
                removed += civ64_cfg_unset(&next, "dos_ask");
            }
            if (removed > 0 && save_failed(&next)) {
                say("The DOS files are in the GameData folder, but the settings could not be saved.", MB_ICONWARNING);
            } else {
                *cfg = next;
            }
        }
        say(copied ? "The DOS files were copied into the GameData folder as Civ-DOS.zip. The DOS graphics become "
                     "available the next time civ64 starts."
                   : "The GameData folder already holds these DOS files as Civ-DOS.zip. The DOS graphics become "
                     "available the next time civ64 starts.",
            MB_ICONINFORMATION);
        r = 1;
    }
    g_owner = NULL;                            /* the start-up questions have no window */
    return r;
}

/* ---- extension AMS (begin; civ64_locate.h): the alternative music and sound effects ---------------- */
static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int civ64_wav_ok(const uint8_t *d, uint32_t n)
{
    uint32_t o = 12u;
    int fmt = 0;
    if (d == NULL || n < 12u || memcmp(d, "RIFF", 4u) != 0 || memcmp(d + 8, "WAVE", 4u) != 0) {
        return 0;
    }
    while (o + 8u <= n) {
        uint32_t len = le32(d + o + 4);
        if (memcmp(d + o, "fmt ", 4u) == 0) {
            if (len < 16u || len > n - o - 8u || (d[o + 8] | d[o + 9] << 8) == 0 || (d[o + 10] | d[o + 11] << 8) == 0 ||
                le32(d + o + 12) == 0u) {
                return 0;                      /* no format tag, no channels or no rate */
            }
            fmt = 1;
        } else if (memcmp(d + o, "data", 4u) == 0) {
            /* the samples after the format; a short last chunk is played as is, an empty one is not a sound */
            return fmt && len > 0u && n - o - 8u > 0u;
        }
        if (len > n - o - 8u) {
            return 0;
        }
        o += 8u + len + (len & 1u);
    }
    return 0;
}

static void ams_clear(Civ64Found *f)
{
    int i;
    for (i = 0; i < CIV64_AMS_SOUNDS; i++) {
        free(f->ams_wav[i]);
        f->ams_wav[i] = NULL;
        f->ams_size[i] = 0u;
        f->ams_reason[i] = HW_ALT_MISSING;
    }
    f->ams_count = 0;
    f->ams_src = CIV64_SRC_NONE;
    f->ams_from[0] = L'\0';
}

static void ams_take(Civ64Found *f, int i, uint8_t *d, uint32_t n)
{
    if (civ64_wav_ok(d, n)) {
        f->ams_wav[i] = d;
        f->ams_size[i] = n;
        f->ams_reason[i] = HW_ALT_LOADED;
        f->ams_count++;
    } else {
        free(d);                               /* not a WAV civ64 plays: the original sound stays */
        f->ams_reason[i] = HW_ALT_NOT_WAV;
    }
}

/* a folder or a ZIP of alternative sounds: 0 with at least one valid file (f filled, src set by the caller), else -1
 * with the sentence in err (f's sounds cleared) */
static int ams_load(const wchar_t *p, Civ64Found *f, char *err, size_t n)
{
    size_t len = wcslen(p);
    int i;
    ams_clear(f);
    if (is_dir(p)) {
        for (i = 0; i < CIV64_AMS_SOUNDS; i++) {
            wchar_t q[CIV64_PATH];
            uint8_t *d = NULL;
            uint32_t sz = 0u;
            if (find_name(p, hw_alt_sound_name(i), 0, q)) {
                int r = read_file(q, MAX_WAV_FILE, &d, &sz);
                if (r == 0) {
                    ams_take(f, i, d, sz);
                } else {
                    f->ams_reason[i] = r == -2 ? HW_ALT_TOO_LARGE : HW_ALT_UNREADABLE;
                }
            }
        }
    } else if (is_file(p) && len > 4u && ascii_ieq(p + len - 4u, ".zip")) {
        uint8_t *zd = NULL;
        uint32_t zs = 0u;
        ZipArchive z;
        char zerr[600];
        int r = read_file(p, MAX_ZIP_FILE, &zd, &zs);
        if (r != 0) {
            return failp(err, n, r == -2 ? "The ZIP file %s is too large." : "The ZIP file %s cannot be read.", p,
                         NULL);
        }
        if (zip_open(&z, zd, zs, zerr, sizeof zerr) != 0) {
            free(zd);
            return failp(err, n, "The ZIP file %s cannot be used. %s", p, zerr);
        }
        for (i = 0; i < CIV64_AMS_SOUNDS; i++) {
            int e = zip_find_base(&z, hw_alt_sound_name(i), NULL);   /* -2: twice, in two folders: not used */
            if (e == -2) {
                f->ams_reason[i] = HW_ALT_TWICE;
            } else if (e >= 0 && z.entries[e].usize > MAX_WAV_FILE) {
                f->ams_reason[i] = HW_ALT_TOO_LARGE;
            } else if (e >= 0) {
                uint8_t *d = (uint8_t *)malloc((size_t)z.entries[e].usize + 1u);
                if (d != NULL && zip_extract(&z, (uint32_t)e, d, zerr, sizeof zerr) == 0) {
                    ams_take(f, i, d, z.entries[e].usize);
                } else {
                    free(d);
                    f->ams_reason[i] = HW_ALT_UNREADABLE;
                }
            }
        }
        zip_close(&z);
        free(zd);
    } else {
        return failp(err, n, "%s is not a folder, a WAV file or a ZIP file of music and sound effects.", p, NULL);
    }
    if (f->ams_count == 0) {
        return failp(err, n, "%s has none of the game's 24 sound files (such as opening.wav) as a valid WAV file.",
                     p, NULL);
    }
    (void)GetFullPathNameW(p, CIV64_PATH, f->ams_from, NULL);
    return 0;
}

/* a chosen or remembered path: a folder, a ZIP, or a WAV file (its folder) */
static int ams_path(const wchar_t *p, Civ64Found *f, char *err, size_t n)
{
    size_t len = wcslen(p);
    if (is_file(p) && len > 4u && ascii_ieq(p + len - 4u, ".wav")) {
        wchar_t dir[CIV64_PATH];
        wchar_t *parent;
        DWORD full = GetFullPathNameW(p, CIV64_PATH, dir, NULL);
        if (full == 0u || full >= CIV64_PATH || (parent = wcsrchr(dir, L'\\')) == NULL) {
            return failp(err, n, "%s cannot be used.", p, NULL);
        }
        if (parent == dir + 2 && dir[1] == L':') {
            parent[1] = L'\0';                 /* a drive's root keeps its separator: C:\, never C: */
        } else {
            *parent = L'\0';
        }
        return ams_load(dir, f, err, n);
    }
    return ams_load(p, f, err, n);
}

/* Options never changes the running game's source: a Windows ZIP or folder is only checked here and read at the
 * next start. */
static int options_windows_check(wchar_t path[CIV64_PATH], char *err, size_t n)
{
    size_t len = wcslen(path);
    if (is_file(path) && len > 4u && ascii_ieq(path + len - 4u, ".zip")) {
        uint8_t *bytes = NULL;
        uint32_t size = 0;
        ZipArchive z;
        int exe;
        size_t prefix;
        int r = open_zip(path, 0, &bytes, &size, &z, &exe, &prefix, err, n);
        if (r == 0) zip_close(&z);
        free(bytes);
        return r;
    } else {
        wchar_t dir[CIV64_PATH];
        DWORD len2 = GetFullPathNameW(path, CIV64_PATH, dir, NULL);
        if (len2 == 0 || len2 >= CIV64_PATH) return failp(err, n, "%s cannot be used.", path, NULL);
        if (!is_dir(dir)) {
            wchar_t *slash = wcsrchr(dir, L'\\');
            if (slash == NULL) return failp(err, n, "%s cannot be used.", path, NULL);
            slash[1] = L'\0';
        }
        if (check_dir(dir, 0, err, n) != 0) return -1;
        wcscpy(path, dir);                    /* startup receives exactly the validated folder */
        return 0;
    }
}

int civ64_locate_options_choose(int source, const Civ64Where *w, Civ64Cfg *cfg, void *owner)
{
    const char *const *keys = source == 0 ? g_win_keys : source == 1 ? g_dos_keys : g_music_keys;
    int ed = source == 0 ? CIV64_ED_WINDOWS : source == 1 ? CIV64_ED_DOS : CIV64_ED_MUSIC;
    const wchar_t *title = source == 0 ? L"Windows graphics: select civ.exe or a ZIP" :
                            source == 1 ? L"DOS graphics: select CIV.EXE or a ZIP" :
                                          L"Alternate audio: select a WAV in the folder or a ZIP";
    HWND previous = g_owner;
    int result = 0;
    if (source != 0 && source != 1 && source != 3) return 0;
    g_owner = (HWND)owner;
    for (;;) {
        wchar_t path[CIV64_PATH], zip[CIV64_PATH];
        char err[1024], text[1024];
        Civ64Found candidate;
        Civ64Cfg next = *cfg;
        int valid, copied = 0, removed = 0;
        memset(&candidate, 0, sizeof candidate);
        if (!pick(title, source == 3 ? 2 : source, path)) break;
        valid = source == 0 ? options_windows_check(path, err, sizeof err) :
                source == 1 ? use_path(path, 1, &candidate, err, sizeof err) :
                              ams_path(path, &candidate, err, sizeof err);
        civ64_found_free(&candidate);
        /* GAMEDATA-61: copied into GameData as the edition's archive, which the next start reads; the location is not
         * kept (an earlier one is removed) */
        if (valid != 0 || adopt(w, ed, path, zip, &copied, err, sizeof err) != 0) {
            say(err, MB_ICONWARNING);          /* refused: said once, the pick ends (GAMEDATA-61 fix) */
            break;
        }
        while (*keys != NULL) removed += civ64_cfg_unset(&next, *keys++);
        if (source == 1) removed += civ64_cfg_unset(&next, "dos_ask");
        if (source == 3) removed += civ64_cfg_unset(&next, "music_ask");
        if (removed > 0 && civ64_cfg_save(&next) != 0) {
            say("The files are in the GameData folder, but the settings could not be saved.", MB_ICONWARNING);
        } else {
            *cfg = next;
        }
        snprintf(text, sizeof text,
                 copied ? "The files were copied into the GameData folder as %s. Restart Civilization to use them. The "
                          "current game is unchanged."
                        : "The GameData folder already holds these files as %s. Restart Civilization to use them. The "
                          "current game is unchanged.",
                 civ64_edition_zip(ed));
        say(text, MB_ICONINFORMATION);
        result = 1;
        break;
    }
    g_owner = previous;
    return result;
}

static int locate_ams(const Civ64Where *w, Civ64Cfg *cfg, Civ64Found *f, char *err, size_t n)
{
    wchar_t p[CIV64_PATH];
    char ignored[1024];
    const wchar_t *rem;
    const wchar_t *arg = w->music_arg;
    if (arg != NULL && arg[0] != L'\0') {      /* 1: --music-sfx */
        if (wcscmp(arg, L"none") == 0) {
            return 0;
        }
        if (ams_path(arg, f, err, n) != 0) {
            return -1;
        }
        f->ams_src = CIV64_SRC_ARG;
        return 0;
    }
    rem = civ64_cfg_get(cfg, "music_preferred");
    if (rem != NULL && wcscmp(rem, L"1") == 0) {
        rem = civ64_cfg_get(cfg, "music_data");
        if (rem != NULL && rem[0] != L'\0') {
            if (ams_path(rem, f, err, n) == 0) {
                /* GAMEDATA-61: copied into GameData once, then used from there */
                if (migrate(w, cfg, CIV64_ED_MUSIC, rem, g_music_keys, p) == 0 &&
                    ams_load(p, f, ignored, sizeof ignored) == 0) {
                    f->ams_src = CIV64_SRC_ZIP;
                    return 0;
                }
                rem = civ64_cfg_get(cfg, "music_data");
                if (rem != NULL && ams_path(rem, f, err, n) == 0) {
                    f->ams_src = CIV64_SRC_REMEMBERED;
                    return 0;
                }
            }
            /* Removable media may be absent; retain the preference but allow
             * ordinary discovery and the chooser to recover. */
        }
    }
    if (civ64_gamedata(w, "custommusicsfx.zip", p) && ams_load(p, f, ignored, sizeof ignored) == 0) {
        f->ams_src = CIV64_SRC_ZIP;            /* 2 */
        (void)stage_remove(cfg, g_music_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    rem = civ64_cfg_get(cfg, "music_data");
    if (rem != NULL && rem[0] != L'\0' && ams_path(rem, f, ignored, sizeof ignored) == 0) {
        if (migrate(w, cfg, CIV64_ED_MUSIC, rem, g_music_keys, p) == 0 &&   /* GAMEDATA-61 */
            ams_load(p, f, ignored, sizeof ignored) == 0) {
            f->ams_src = CIV64_SRC_ZIP;
            return 0;
        }
        rem = civ64_cfg_get(cfg, "music_data");
        if (rem != NULL && ams_path(rem, f, ignored, sizeof ignored) == 0) {
            f->ams_src = CIV64_SRC_REMEMBERED; /* 3 */
            return 0;
        }
    }
    /* 4 (until the GAMEDATA-61 fix of 2026-11-14): a question; now none: "on startup application shall not ask anything
     * other than Windows version of Civilization files or archive, rest shall be configured from Options" (the user) */
    return 0;
}
/* ---- extension AMS (end) ---- */

void civ64_locate_set_ui(Civ64PickFn pick_fn, Civ64SayFn say_fn)
{
    g_pick_fn = pick_fn;
    g_say_fn = say_fn;
}

/* ---- the lookup ---------------------------------------------------------------------------------- */
static int locate_windows(const wchar_t *arg, const Civ64Where *w, Civ64Cfg *cfg, Civ64Found *f,
                          char *err, size_t n)
{
    wchar_t p[CIV64_PATH];
    const wchar_t *rem;
    if (arg != NULL && arg[0] != L'\0') {      /* 1: --data, a ZIP, else a folder checked by civ64_open_data */
        size_t len = wcslen(arg);
        if (is_file(arg) && len > 4u && ascii_ieq(arg + len - 4u, ".zip")) {
            f->win_src = CIV64_SRC_ARG;
            return win_zip(arg, f, err, n);
        }
        wcscpy(f->win_dir, arg);
        wcscpy(f->win_from, arg);
        f->win_src = CIV64_SRC_ARG;
        return 0;
    }
    /* An explicit Options selection wins over automatic discovery; CLI still wins. */
    rem = civ64_cfg_get(cfg, "windows_preferred");
    if (rem != NULL && wcscmp(rem, L"1") == 0) {
        rem = civ64_cfg_get(cfg, "windows_data");
        if (rem != NULL && rem[0] != L'\0') {
            if (use_path(rem, 0, f, err, n) == 0) {
                char ignored[1024];
                /* GAMEDATA-61: copied into GameData once, then used from there (else read where it is) */
                f->win_src = migrate(w, cfg, CIV64_ED_WINDOWS, rem, g_win_keys, p) == 0 &&
                                     win_zip(p, f, ignored, sizeof ignored) == 0
                                 ? CIV64_SRC_ZIP
                                 : CIV64_SRC_REMEMBERED;
                return 0;
            }
        }
    }
    if (civ64_gamedata(w, "civ-windows.zip", p)) {   /* 2 */
        f->win_src = CIV64_SRC_ZIP;
        if (win_zip(p, f, err, n) != 0) {
            return -1;
        }
        (void)stage_remove(cfg, g_win_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    if (find_name(w->exe_dir, "civ.exe", 0, p)) {
        if (check_dir(w->exe_dir, 0, err, n) != 0) {
            return -1;
        }
        wcscpy(f->win_dir, w->exe_dir);
        wcscpy(f->win_from, w->exe_dir);
        f->win_src = CIV64_SRC_EXEDIR;
        return 0;
    }
    rem = civ64_cfg_get(cfg, "windows_data");
    if (rem != NULL && rem[0] != L'\0') {
        char ignored[1024];
        if (use_path(rem, 0, f, ignored, sizeof ignored) == 0) {
            f->win_src = migrate(w, cfg, CIV64_ED_WINDOWS, rem, g_win_keys, p) == 0 &&   /* GAMEDATA-61 */
                                 win_zip(p, f, ignored, sizeof ignored) == 0
                             ? CIV64_SRC_ZIP
                             : CIV64_SRC_REMEMBERED;
            return 0;
        }
    }
    if (w->quiet) {
        snprintf(err, n,
                 "Civilization for Windows was not found: put Civ-Windows.zip in the GameData folder beside "
                 "civ64.exe, or pass --data.");
        return -1;
    }
    return ask_windows(w, cfg, f, err, n);
}

static int locate_dos(const wchar_t *arg, const Civ64Where *w, Civ64Cfg *cfg, Civ64Found *f,
                      char *err, size_t n)
{
    wchar_t p[CIV64_PATH];
    const wchar_t *rem;
    if (arg != NULL && arg[0] != L'\0') {      /* 1: --dos-data */
        if (wcscmp(arg, L"none") == 0) {
            return 0;
        }
        if (use_path(arg, 1, f, err, n) != 0) {
            return -1;
        }
        f->dos_src = CIV64_SRC_ARG;
        return 0;
    }
    /* An explicit Options selection wins over automatic discovery; CLI still wins. */
    rem = civ64_cfg_get(cfg, "dos_preferred");
    if (rem != NULL && wcscmp(rem, L"1") == 0) {
        rem = civ64_cfg_get(cfg, "dos_data");
        if (rem != NULL && rem[0] != L'\0') {
            if (use_path(rem, 1, f, err, n) == 0) {
                char ignored[1024];
                /* GAMEDATA-61: copied into GameData once, then used from there (else read where it is) */
                f->dos_src = migrate(w, cfg, CIV64_ED_DOS, rem, g_dos_keys, p) == 0 &&
                                     dos_zip(p, f, ignored, sizeof ignored) == 0
                                 ? CIV64_SRC_ZIP
                                 : CIV64_SRC_REMEMBERED;
                return 0;
            }
        }
    }
    if (civ64_gamedata(w, "civ-dos.zip", p)) {   /* 2 */
        if (dos_zip(p, f, err, n) != 0) {
            return -1;
        }
        f->dos_src = CIV64_SRC_ZIP;
        (void)stage_remove(cfg, g_dos_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    rem = civ64_cfg_get(cfg, "dos_data");
    if (rem != NULL && rem[0] != L'\0') {
        char ignored[1024];
        if (use_path(rem, 1, f, ignored, sizeof ignored) == 0) {
            f->dos_src = migrate(w, cfg, CIV64_ED_DOS, rem, g_dos_keys, p) == 0 &&   /* GAMEDATA-61 */
                                 dos_zip(p, f, ignored, sizeof ignored) == 0
                             ? CIV64_SRC_ZIP
                             : CIV64_SRC_REMEMBERED;
            return 0;
        }
    }
    /* GAMEDATA-61 fix: no question at the start (the user, 2026-11-14); the DOS files are chosen in Options or with
     * Locate DOS files... */
    return 0;
}

int civ64_locate(const wchar_t *data_arg, const wchar_t *dos_arg, const Civ64Where *w, Civ64Cfg *cfg,
                 Civ64Found *f, char *err, size_t n)
{
    memset(f, 0, sizeof *f);
    if (locate_windows(data_arg, w, cfg, f, err, n) != 0) {
        return -1;
    }
    if (locate_dos(dos_arg, w, cfg, f, err, n) != 0) {
        civ64_found_free(f);
        return -1;
    }
    if (locate_ams(w, cfg, f, err, n) != 0) {   /* extension AMS: after the DOS question */
        civ64_found_free(f);
        return -1;
    }
    return 0;
}

/* the final path of an existing folder (junctions, links and substituted drives resolved): 0 or -1 */
static int final_path(const wchar_t *dir, wchar_t out[CIV64_PATH])
{
    DWORD fl = 0u;
    HANDLE d = CreateFileW(dir, 0u, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (d != INVALID_HANDLE_VALUE) {
        fl = GetFinalPathNameByHandleW(d, out, CIV64_PATH, FILE_NAME_NORMALIZED);
        CloseHandle(d);
    }
    return fl == 0u || fl >= CIV64_PATH ? -1 : 0;
}

int civ64_dos_dir_ok(const wchar_t *dos_dir, const wchar_t *data_dir, char *err, size_t n)
{
    wchar_t a[CIV64_PATH], b[CIV64_PATH];
    if (dos_dir == NULL || data_dir == NULL || final_path(dos_dir, a) != 0 ||
        final_path(data_dir, b) != 0) {
        return 0;                              /* nothing to compare: not the same folder */
    }
    if (CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL) {
        return failp(err, n,
                     "The DOS folder %s is the game's data directory; keep Civilization for DOS in "
                     "its own folder.",
                     dos_dir, NULL);
    }
    return 0;                                  /* inside the data directory: accepted (E.18-1) */
}

void civ64_found_free(Civ64Found *f)
{
    ams_clear(f);                              /* extension AMS */
    free(f->win_zip);
    f->win_zip = NULL;
    f->win_zip_size = 0u;
    free(f->dos_zip);
    f->dos_zip = NULL;
    f->dos_zip_size = 0u;
}

/* ---- MOD-01 (docs/graphics-mods-record.md): a graphics mod's folder or ZIP ------------------------------------- */
#define MOD_ZIP_MAX (512u * 1024u * 1024u)
#define MOD_DEPTH 8                            /* folders below the chosen one */
#define MOD_ENTRIES 20000                      /* names looked at, folders included */

/* the files of dir and its folders (not through links), each relevant one read whole into m: 0, or -1 with err */
static int mod_walk(const wchar_t *dir, int depth, int *seen, Gmod *m, char *err, size_t n)
{
    wchar_t pat[CIV64_PATH];
    wchar_t path[CIV64_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int r = 0;
    if (join(pat, dir, L"*") != 0) {
        return failp(err, n, "The folder %s has too long a name.", dir, NULL);
    }
    h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        char name[16];
        size_t k, len = wcslen(fd.cFileName);
        int index, ascii = len <= 12u;
        uint8_t *b = NULL;
        uint32_t size = 0u;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        if (++*seen > MOD_ENTRIES) {
            r = failp(err, n, "The folder %s holds too many files to be a graphics mod.", dir, NULL);
            break;
        }
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0u && depth < MOD_DEPTH &&
                join(path, dir, fd.cFileName) == 0) {
                r = mod_walk(path, depth + 1, seen, m, err, n);
            }
            continue;
        }
        for (k = 0u; ascii && k < len; k++) {
            ascii = fd.cFileName[k] > 0x20 && fd.cFileName[k] < 0x7F;
            name[k] = (char)fd.cFileName[k];
        }
        if (!ascii) {
            m->ignored++;
            continue;
        }
        name[len] = '\0';
        if (gmod_kind(name, &index) == GMOD_NONE) {
            m->ignored++;                      /* never read */
            continue;
        }
        if (join(path, dir, fd.cFileName) != 0 || read_file(path, GMOD_FILE_MAX, &b, &size) != 0) {
            r = failp(err, n, "%s cannot be read.", path, NULL);
            break;
        }
        r = gmod_add(m, name, b, size, err, n);
        free(b);
    } while (r == 0 && FindNextFileW(h, &fd));
    FindClose(h);
    return r;
}

int civ64_mod_open(const wchar_t *path, Gmod *m, char *err, size_t n)
{
    wchar_t dir[CIV64_PATH];
    wchar_t *slash;
    size_t len = path != NULL ? wcslen(path) : 0u;
    int seen = 0;
    int r;
    gmod_init(m);
    if (len == 0u || len >= CIV64_PATH) {
        return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    }
    if (is_dir(path)) {
        r = mod_walk(path, 0, &seen, m, err, n);
    } else if (!is_file(path)) {
        return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
    } else if (len > 4u && _wcsicmp(path + len - 4u, L".zip") == 0) {
        uint8_t *zd = NULL;
        uint32_t zs = 0u;
        if (read_file(path, MOD_ZIP_MAX, &zd, &zs) != 0) {
            return failp(err, n, "The graphics mod %s cannot be read.", path, NULL);
        }
        r = gmod_add_zip(m, zd, zs, err, n);
        free(zd);
    } else {
        /* a file of the mod's folder (the file dialog picks files): its folder */
        wcscpy(dir, path);
        slash = wcsrchr(dir, L'\\');
        if (slash == NULL) {
            return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
        }
        *slash = L'\0';
        r = mod_walk(dir, 0, &seen, m, err, n);
    }
    if (r == 0) {
        r = gmod_finish(m, err, n);
    }
    if (r != 0) {
        gmod_free(m);
    }
    return r;
}

/* ---- CUSTOM-01, CUSTOM-02 (docs/graphics-mods-record.md): the list's file and a mod's identity ------------------- */
#define MODS_FILE_MAX (64u * 1024u * 1024u)      /* the list's file */
#define PACK_MARKER "civ64-modern-pack"          /* manifest.json's format (docs/modern-pack-format.md) */
#define PACK_MANIFEST_MAX (64u * 1024u * 1024u)
#define PACK_ENTRIES 1000000                     /* names looked at in a Modern pack's folder: a guard against a drive */
#define PACK_CHUNK (1024u * 1024u)

int civ64_mods_utf8(const wchar_t *path, char *out, size_t n)
{
    if (n == 0u || n > 0x7FFFFFFFu) {
        return -1;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, path, -1, out, (int)n, NULL, NULL) == 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

int civ64_mods_wide(const char *path, wchar_t out[CIV64_PATH])
{
    if (path == NULL || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, CIV64_PATH) == 0) {
        out[0] = L'\0';
        return -1;
    }
    if (out[0] != L'\0' && out[0] != L'\\' && out[0] != L'/' && !(out[1] == L':')) {
        /* MODERN-57: a relative entry (modern_migrate's "GameData\Civ-Modern") is beside civ64.exe */
        wchar_t dir[CIV64_PATH], rel[CIV64_PATH];
        wcscpy_s(rel, CIV64_PATH, out);
        if (civ64_exe_dir(dir) != 0 || join(out, dir, rel) != 0) {
            out[0] = L'\0';
            return -1;
        }
    }
    return 0;
}

/* <root>\graphics-mods.cfg into out: 0, or -1 (no per-user folder, too long) */
static int mods_file(const wchar_t *root, wchar_t out[CIV64_PATH])
{
    return root == NULL || root[0] == L'\0' ? -1 : join(out, root, L"graphics-mods.cfg");
}

int civ64_mods_load(const wchar_t *root, GmodList *l)
{
    wchar_t p[CIV64_PATH];
    uint8_t *b = NULL;
    uint32_t size = 0u;
    gmodlist_free(l);
    if (mods_file(root, p) != 0 || !is_file(p)) {
        return 0;                              /* the first start, or no per-user folder */
    }
    if (read_file(p, MODS_FILE_MAX, &b, &size) != 0) {
        return -1;
    }
    gmodlist_parse(l, (const char *)b, size);
    free(b);
    return 1;
}

int civ64_mods_save(const wchar_t *root, const GmodList *l)
{
    wchar_t p[CIV64_PATH], tmp[CIV64_PATH + 8];
    char *text;
    uint32_t len = 0u;
    HANDLE h;
    DWORD put = 0u;
    BOOL ok;
    if (mods_file(root, p) != 0) {
        return -1;
    }
    if (!CreateDirectoryW(root, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return -1;
    }
    text = gmodlist_format(l, &len);
    swprintf(tmp, sizeof tmp / sizeof tmp[0], L"%ls.tmp", p);
    h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        host_free(text);
        return -1;
    }
    ok = WriteFile(h, text, (DWORD)len, &put, NULL) && put == (DWORD)len && FlushFileBuffers(h);
    CloseHandle(h);
    host_free(text);
    if (!ok || !MoveFileExW(tmp, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        (void)DeleteFileW(tmp);
        return -1;
    }
    return 0;
}

int civ64_mods_start(const wchar_t *root, Civ64Cfg *cfg, GmodList *l)
{
    const wchar_t *old = civ64_cfg_get(cfg, "graphics_mod");
    char path[CIV64_PATH * 3];
    int present = civ64_mods_load(root, l) != 0;   /* an unreadable file counts as present: never overwritten here */
    if (present || old == NULL || old[0] == L'\0' || civ64_mods_utf8(old, path, sizeof path) != 0) {
        return 0;
    }
    if (!gmodlist_migrate(l, 0, path, NULL)) {
        return 0;
    }
    if (civ64_mods_save(root, l) == 0) {
        (void)civ64_cfg_unset(cfg, "graphics_mod");   /* civ64.cfg drops it at its next save */
    }
    return 1;
}

/* a Modern pack's folder walk: fn per file (its path and name); fn returns 0 to go on, 1 to stop, -1 failing */
typedef int (*PackFn)(void *ctx, const wchar_t *path, const wchar_t *name, char *err, size_t n);

static int pack_walk(const wchar_t *dir, int depth, int *seen, PackFn fn, void *ctx, char *err, size_t n)
{
    wchar_t pat[CIV64_PATH];
    wchar_t path[CIV64_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int r = 0;
    if (join(pat, dir, L"*") != 0) {
        return failp(err, n, "The folder %s has too long a name.", dir, NULL);
    }
    h = FindFirstFileExW(pat, FindExInfoBasic, &fd, FindExSearchNameMatch, NULL, 0);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        if (++*seen > PACK_ENTRIES) {
            r = failp(err, n, "The folder %s holds too many files to be a graphics mod.", dir, NULL);
            break;
        }
        if (join(path, dir, fd.cFileName) != 0) {
            r = failp(err, n, "A file in %s has too long a name.", dir, NULL);
            break;
        }
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0u && depth < MOD_DEPTH) {
                r = pack_walk(path, depth + 1, seen, fn, ctx, err, n);
            }
            continue;
        }
        r = fn(ctx, path, fd.cFileName, err, n);
    } while (r == 0 && FindNextFileW(h, &fd));
    FindClose(h);
    return r;
}

static int has_marker(const uint8_t *b, uint32_t n)
{
    uint32_t k = (uint32_t)(sizeof PACK_MARKER - 1u), i;
    for (i = 0u; n >= k && i <= n - k; i++) {
        if (memcmp(b + i, PACK_MARKER, k) == 0) {
            return 1;
        }
    }
    return 0;
}

/* a folder's manifest.json holding the marker: its path into ctx (the shallowest found first by depth), stop */
typedef struct PackFind {
    wchar_t path[CIV64_PATH];
    size_t depth;                               /* backslashes in path; SIZE_MAX none yet */
} PackFind;

static int manifest_cb(void *ctx, const wchar_t *path, const wchar_t *name, char *err, size_t n)
{
    PackFind *f = (PackFind *)ctx;
    uint8_t *b = NULL;
    uint32_t size = 0u;
    size_t depth = 0u;
    const wchar_t *q;
    (void)err;
    (void)n;
    if (!ascii_ieq(name, "manifest.json") || read_file(path, PACK_MANIFEST_MAX, &b, &size) != 0) {
        return 0;
    }
    for (q = path; *q != 0; q++) {
        depth += *q == L'\\';
    }
    if (has_marker(b, size) && depth < f->depth) {
        wcscpy(f->path, path);
        f->depth = depth;
    }
    free(b);
    return 0;
}

/* MODERN-03c: a name the C library's stdio opens (zipf.h): the ANSI name, else the short name when it has none */
static int narrow_path(const wchar_t *w, char *out, int n)
{
    wchar_t shortp[CIV64_PATH];
    BOOL lossy = FALSE;
    DWORD k;
    if (WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w, -1, out, n, NULL, &lossy) != 0 && !lossy) {
        return 0;
    }
    k = GetShortPathNameW(w, shortp, CIV64_PATH);
    lossy = FALSE;
    return k != 0u && k < CIV64_PATH &&
                   WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, shortp, -1, out, n, NULL, &lossy) != 0 && !lossy
               ? 0
               : -1;
}

/* a file's SHA-256, read in chunks: 0, or -1 */
static int hash_file(const wchar_t *path, uint8_t sha[32])
{
    Sha256 c;
    DWORD got = 0u;
    HANDLE h;
    uint8_t *buf;
    int ok;
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    buf = (uint8_t *)malloc(PACK_CHUNK);
    if (buf == NULL) {
        CloseHandle(h);
        return -1;
    }
    sha256_init(&c);
    do {
        ok = ReadFile(h, buf, PACK_CHUNK, &got, NULL) != 0;
        if (ok && got > 0u) {
            sha256_update(&c, buf, got);
        }
    } while (ok && got > 0u);
    CloseHandle(h);
    free(buf);
    if (!ok) {
        return -1;
    }
    sha256_final(&c, sha);
    return 0;
}

/* MODERN-03c: the files a Modern pack's manifest references (pmod_manifest_files), hashed into the identity */
typedef struct PackRefs {
    GmodId *id;
    ZipfArchive *za;                            /* NULL: a folder */
    char prefix[CIV64_PATH * 3];                /* in a ZIP: the manifest's folder, "" or "dir/" */
    wchar_t dir[CIV64_PATH];                    /* a folder: the manifest's folder */
    char err[600];                              /* the first failure, "" none */
} PackRefs;

static int sha_sink(void *ctx, const uint8_t *p, size_t k)
{
    sha256_update((Sha256 *)ctx, p, k);
    return 0;
}

static void ref_cb(void *ctx, const char *name)
{
    PackRefs *r = (PackRefs *)ctx;
    uint8_t sha[32];
    if (r->err[0] != '\0') {
        return;
    }
    if (r->za != NULL) {
        char full[CIV64_PATH * 6];
        int64_t i;
        Sha256 c;
        snprintf(full, sizeof full, "%s%s", r->prefix, name);
        if ((i = zipf_find(r->za, full)) < 0) {
            return;                             /* missing: left out (the loader skips it with a note) */
        }
        sha256_init(&c);
        if (zipf_read_to(r->za, (uint64_t)i, sha_sink, &c, r->err, sizeof r->err) != 0) {
            return;
        }
        sha256_final(&c, sha);
    } else {
        wchar_t wn[CIV64_PATH];
        wchar_t path[CIV64_PATH];
        wchar_t *q;
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, wn, CIV64_PATH) == 0) {
            return;
        }
        for (q = wn; *q != 0; q++) {
            *q = *q == L'/' ? L'\\' : *q;
        }
        if (join(path, r->dir, wn) != 0 || !is_file(path)) {
            return;
        }
        if (hash_file(path, sha) != 0) {
            snprintf(r->err, sizeof r->err, "A file of the Modern pack cannot be read: %s", name);
            return;
        }
    }
    gmodid_add_path(r->id, name, sha);
}

/* the manifest's bytes and the referenced files into id: 0, or -1 with err */
static int pack_refs(PackRefs *r, const uint8_t *json, size_t len, char *err, size_t n)
{
    gmodid_add_data(r->id, "manifest.json", json, len);
    r->err[0] = '\0';
    if (pmod_manifest_files(json, len, ref_cb, r) < 0) {
        snprintf(err, n, "The Modern pack's manifest.json is not valid JSON.");
        return -1;
    }
    if (r->err[0] != '\0') {
        snprintf(err, n, "%s", r->err);
        return -1;
    }
    return 0;
}

/* a ZIP's Modern identity (zipf.h: any size, no caps): 1 with manifest.json and its referenced files in id (a
 * Modern pack), 0 (not one: no manifest.json holding the marker), -1 with err */
static int pack_zip(const wchar_t *path, GmodId *id, char *err, size_t n)
{
    static ZipfArchive z;                       /* one at a time (the Options dialog's thread) */
    static PackRefs r;
    char np[CIV64_PATH * 3];
    char zerr[600];
    uint64_t e;
    int64_t best = -1;
    size_t best_depth = (size_t)-1;
    uint8_t *json = NULL;
    size_t len = 0u;
    int ret;
    if (narrow_path(path, np, (int)sizeof np) != 0) {
        return failp(err, n, "The graphics mod %s has a name this program cannot open.", path, NULL);
    }
    if (zipf_open(&z, np, zerr, sizeof zerr) != 0) {
        snprintf(err, n, "%s", zerr);
        return -1;
    }
    for (e = 0u; e < z.count; e++) {          /* the shallowest manifest.json holding the marker (pmod_pack's) */
        const char *nm = z.e[e].name;
        size_t nl = strlen(nm), depth = 0u, j;
        uint8_t *d = NULL;
        size_t dl = 0u;
        if (z.e[e].is_dir || nl < 13u || _stricmp(nm + nl - 13u, "manifest.json") != 0 || (nl > 13u && nm[nl - 14u] != '/')) {
            continue;
        }
        for (j = 0u; j < nl; j++) {
            depth += nm[j] == '/';
        }
        if (depth >= best_depth || zipf_read(&z, e, &d, &dl, zerr, sizeof zerr) != 0) {
            continue;
        }
        if (dl <= 0xFFFFFFFFu && has_marker(d, (uint32_t)dl)) {
            best = (int64_t)e;
            best_depth = depth;
            host_free(json);
            json = d;
            len = dl;
        } else {
            host_free(d);
        }
    }
    if (best < 0) {
        zipf_close(&z);
        return 0;
    }
    memset(&r, 0, sizeof r);
    r.id = id;
    r.za = &z;
    {
        size_t pl = strlen(z.e[best].name) - 13u;
        memcpy(r.prefix, z.e[best].name, pl < sizeof r.prefix ? pl : sizeof r.prefix - 1u);
        r.prefix[pl < sizeof r.prefix ? pl : sizeof r.prefix - 1u] = '\0';
    }
    ret = pack_refs(&r, json, len, err, n) == 0 ? 1 : -1;
    host_free(json);
    zipf_close(&z);
    return ret;
}

int civ64_mod_identity(const wchar_t *path, GmodId *id, char *err, size_t n)
{
    wchar_t dir[CIV64_PATH];
    wchar_t *slash;
    size_t len = path != NULL ? wcslen(path) : 0u;
    int modern = 0, seen = 0, r;
    gmodid_free(id);
    if (len == 0u || len >= CIV64_PATH) {
        return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    }
    if (is_file(path) && len > 4u && _wcsicmp(path + len - 4u, L".zip") == 0) {
        modern = pack_zip(path, id, err, n);
        if (modern < 0) {
            gmodid_free(id);
            return -1;
        }
    } else if (is_dir(path) || is_file(path)) {
        static PackFind f;
        wcscpy(dir, path);
        if (!is_dir(path)) {                    /* a file of the mod's folder: its folder (civ64_mod_open) */
            slash = wcsrchr(dir, L'\\');
            if (slash == NULL) {
                return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
            }
            *slash = L'\0';
        }
        f.path[0] = 0;
        f.depth = (size_t)-1;
        if (pack_walk(dir, 0, &seen, manifest_cb, &f, err, n) < 0) {
            return -1;
        }
        if (f.path[0] != 0) {
            static PackRefs refs;
            uint8_t *json = NULL;
            uint32_t jl = 0u;
            modern = 1;
            memset(&refs, 0, sizeof refs);
            refs.id = id;
            wcscpy(refs.dir, f.path);
            slash = wcsrchr(refs.dir, L'\\');
            if (slash != NULL) {
                *slash = L'\0';
            }
            if (read_file(f.path, PACK_MANIFEST_MAX, &json, &jl) != 0) {
                return failp(err, n, "%s cannot be read.", f.path, NULL);
            }
            r = pack_refs(&refs, json, jl, err, n);
            free(json);
            if (r != 0) {
                gmodid_free(id);
                return -1;
            }
        }
    } else {
        return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
    }
    if (!modern) {
        /* a CivWin or CivDOS mod: the files civ64_mod_open reads (the run's gmod notes kept as they were) */
        Gmod *m = (Gmod *)host_alloc(sizeof *m);
        char *notes = (char *)host_alloc(GMOD_NOTES);
        memcpy(notes, gmod_notes(), strlen(gmod_notes()) + 1u);
        r = civ64_mod_open(path, m, err, n);
        if (r == 0) {
            gmodid_of_gmod(id, m);
        }
        gmod_free(m);
        host_free(m);
        gmod_notes_set(notes);
        host_free(notes);
        return r;
    }
    gmodid_sort(id);
    return 0;
}

/* CUSTOM-03 (civ64_locate.h) */
int civ64_mod_pack_root(const wchar_t *path, wchar_t out[CIV64_PATH])
{
    static PackFind f;
    wchar_t dir[CIV64_PATH];
    wchar_t *slash;
    char err[256];
    int seen = 0;
    size_t len = path != NULL ? wcslen(path) : 0u;
    out[0] = L'\0';
    if (len == 0u || len >= CIV64_PATH) {
        return -1;
    }
    if (is_file(path) && len > 4u && _wcsicmp(path + len - 4u, L".zip") == 0) {
        wcscpy(out, path);                      /* pmod_pack_open finds the ZIP's shallowest manifest.json itself */
        return 0;
    }
    if (!is_dir(path) && !is_file(path)) {
        return -1;
    }
    wcscpy(dir, path);
    if (!is_dir(path)) {
        slash = wcsrchr(dir, L'\\');
        if (slash == NULL) {
            return -1;
        }
        *slash = L'\0';
    }
    f.path[0] = 0;
    f.depth = (size_t)-1;
    if (pack_walk(dir, 0, &seen, manifest_cb, &f, err, sizeof err) < 0 || f.path[0] == 0) {
        return -1;
    }
    wcscpy(out, f.path);
    slash = wcsrchr(out, L'\\');
    if (slash != NULL) {
        *slash = L'\0';
    }
    return 0;
}

int civ64_narrow_path(const wchar_t *path, char *out, size_t n)
{
    if (path == NULL || n == 0u || n > 0x7FFFFFFFu) {
        return -1;
    }
    out[0] = '\0';
    if (narrow_path(path, out, (int)n) != 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

/* ---- MODERN-59 (the user's direction of 2026-11-14; civ64_locate.h civ64_mod_import): a mod copied into GameData as
 * one archive ------------------------------------------------------------------------------------------------- */
#define IMPORT_CHUNK (1024u * 1024u)
#define IMPORT_MAX_ENTRIES 65535u                /* a ZIP without ZIP64 */

typedef struct ZipW {
    HANDLE h;
    uint64_t at;                                 /* bytes written */
    uint8_t *cd;                                 /* the central directory (malloc) */
    size_t cd_len, cd_cap;
    uint32_t count;
    uint8_t *buf;                                /* IMPORT_CHUNK */
    int bad;                                     /* a write failed or a limit was passed */
    int too_big;
} ZipW;

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void zw_write(ZipW *z, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    while (!z->bad && n > 0u) {
        DWORD k = n > 0x40000000u ? 0x40000000u : (DWORD)n;
        DWORD done = 0u;
        if (!WriteFile(z->h, b, k, &done, NULL) || done != k) {
            z->bad = 1;
            return;
        }
        b += k;
        n -= k;
        z->at += k;
    }
    if (z->at > 0xFFFFFFFEull) {
        z->bad = 1;                             /* past what a ZIP without ZIP64 can say */
        z->too_big = 1;
    }
}

/* one stored member: name (UTF-8, '/' separated), its bytes from data[0..size) or, data NULL, from the file src */
static void zw_add(ZipW *z, const char *name, const uint8_t *data, uint32_t size, const wchar_t *src)
{
    uint8_t lh[30];
    uint8_t *c;
    size_t nl = strlen(name);
    uint32_t off = (uint32_t)z->at;
    uint32_t crc = 0u;
    uint64_t total = 0u;
    LARGE_INTEGER pos;
    if (z->bad) return;
    if (nl == 0u || nl > 0xFFFFu || z->count >= IMPORT_MAX_ENTRIES) {
        z->bad = 1;
        z->too_big = nl > 0u && nl <= 0xFFFFu;
        return;
    }
    memset(lh, 0, sizeof lh);
    put32(lh, 0x04034B50u);
    put16(lh + 4, 20u);
    put16(lh + 6, 0x0800u);                     /* the names in UTF-8 */
    put16(lh + 26, (uint32_t)nl);
    zw_write(z, lh, sizeof lh);
    zw_write(z, name, nl);
    if (data != NULL) {
        crc = zip_crc32(0u, data, size);
        zw_write(z, data, size);
        total = size;
    } else {
        HANDLE f = CreateFileW(src, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
        if (f == INVALID_HANDLE_VALUE) {
            z->bad = 1;
            return;
        }
        for (;;) {
            DWORD got = 0u;
            if (!ReadFile(f, z->buf, IMPORT_CHUNK, &got, NULL)) {
                z->bad = 1;
                break;
            }
            if (got == 0u) break;
            crc = zip_crc32(crc, z->buf, got);
            zw_write(z, z->buf, got);
            total += got;
            if (z->bad || total > 0xFFFFFFFEull) {
                z->bad = 1;
                z->too_big = total > 0xFFFFFFFEull;
                break;
            }
        }
        CloseHandle(f);
    }
    if (z->bad) return;
    /* the local header's CRC and sizes, now known */
    put32(lh + 14, crc);
    put32(lh + 18, (uint32_t)total);
    put32(lh + 22, (uint32_t)total);
    pos.QuadPart = (LONGLONG)off + 14;
    if (!SetFilePointerEx(z->h, pos, NULL, FILE_BEGIN)) { z->bad = 1; return; }
    {
        DWORD done = 0u;
        if (!WriteFile(z->h, lh + 14, 12u, &done, NULL) || done != 12u) { z->bad = 1; return; }
    }
    pos.QuadPart = (LONGLONG)z->at;
    if (!SetFilePointerEx(z->h, pos, NULL, FILE_BEGIN)) { z->bad = 1; return; }
    if (z->cd_len + 46u + nl > z->cd_cap) {
        size_t cap = z->cd_cap ? z->cd_cap * 2u : 65536u;
        uint8_t *g;
        while (cap < z->cd_len + 46u + nl) cap *= 2u;
        g = (uint8_t *)realloc(z->cd, cap);
        if (g == NULL) { z->bad = 1; return; }
        z->cd = g;
        z->cd_cap = cap;
    }
    c = z->cd + z->cd_len;
    memset(c, 0, 46u);
    put32(c, 0x02014B50u);
    put16(c + 4, 20u);
    put16(c + 6, 20u);
    put16(c + 8, 0x0800u);
    put32(c + 16, crc);
    put32(c + 20, (uint32_t)total);
    put32(c + 24, (uint32_t)total);
    put16(c + 28, (uint32_t)nl);
    put32(c + 42, off);
    memcpy(c + 46, name, nl);
    z->cd_len += 46u + nl;
    z->count++;
}

static void zw_end(ZipW *z)
{
    uint8_t e[22];
    uint32_t cd_at = (uint32_t)z->at;
    if (z->bad) return;
    zw_write(z, z->cd, z->cd_len);
    memset(e, 0, sizeof e);
    put32(e, 0x06054B50u);
    put16(e + 8, z->count);
    put16(e + 10, z->count);
    put32(e + 12, (uint32_t)z->cd_len);
    put32(e + 16, cd_at);
    zw_write(z, e, sizeof e);
}

/* a Modern pack folder's files into the ZIP, named by their paths below the pack's root */
typedef struct ZipDir {
    ZipW *z;
    size_t root_len;                             /* the root's length with its separator */
} ZipDir;

static int zipdir_cb(void *ctx, const wchar_t *path, const wchar_t *name, char *err, size_t n)
{
    ZipDir *d = (ZipDir *)ctx;
    char rel[CIV64_PATH * 3];
    size_t i;
    (void)name;
    if (WideCharToMultiByte(CP_UTF8, 0, path + d->root_len, -1, rel, (int)sizeof rel, NULL, NULL) == 0) {
        return failp(err, n, "%s has a name that cannot be stored.", path, NULL);
    }
    for (i = 0u; rel[i]; i++) {
        if (rel[i] == '\\') rel[i] = '/';
    }
    zw_add(d->z, rel, NULL, 0u, path);
    return d->z->bad ? -1 : 0;
}

/* stem of path's last component (".zip" dropped), with characters a file name cannot hold replaced */
static void import_stem(const wchar_t *path, wchar_t out[CIV64_PATH])
{
    const wchar_t *s = path;
    const wchar_t *p;
    size_t k = 0u, len;
    for (p = path; *p; p++) {
        if ((*p == L'\\' || *p == L'/') && p[1] != L'\0') s = p + 1;
    }
    len = wcslen(s);
    while (len > 0u && (s[len - 1u] == L'\\' || s[len - 1u] == L'/')) len--;
    if (len > 4u && _wcsnicmp(s + len - 4u, L".zip", 4) == 0) len -= 4u;
    if (len > 80u) len = 80u;
    for (k = 0u; k < len; k++) {
        wchar_t c = s[k];
        out[k] = c < 0x20 || wcschr(L"<>:\"/\\|?*", c) != NULL ? L'_' : c;
    }
    out[k] = L'\0';
    if (k == 0u) wcscpy(out, L"mod");
}

/* 1 when the identities hold the same members */
static int same_id(const GmodId *a, const GmodId *b)
{
    return a->count > 0u && gmodid_subset(a, b) && gmodid_subset(b, a);
}

int civ64_mod_import(const Civ64Where *w, const wchar_t *path, const GmodId *id, wchar_t out[CIV64_PATH],
                     wchar_t rel[CIV64_PATH], int *copied, char *err, size_t n)
{
    wchar_t gd[CIV64_PATH], gdf[CIV64_PATH], src[CIV64_PATH], stem[CIV64_PATH], name[CIV64_PATH], tmp[CIV64_PATH];
    int modern = (gmodid_kind(id) & GMODID_MODERN) != 0;
    size_t len = path != NULL ? wcslen(path) : 0u;
    int zip = len > 4u && _wcsicmp(path + len - 4u, L".zip") == 0 && is_file(path);
    int k, r = -1;
    out[0] = rel[0] = L'\0';
    *copied = 0;
    if (len == 0u || len >= CIV64_PATH) return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    /* GameData beside civ64.exe, made when missing */
    if (!find_name(w->exe_dir, "gamedata", 1, gd)) {
        if (join(gd, w->exe_dir, CIV64_GAMEDATA) != 0) return failp(err, n, "The folder %s has too long a name.", w->exe_dir, NULL);
    }
    if (hw_refused_dir(w->exe_dir) || !writable_dir(gd)) {
        return failp(err, n,
                     "The mod could not be copied: the GameData folder in %s cannot be written. Move civ64 to a folder "
                     "you can write to, or copy the mod there yourself.",
                     w->exe_dir, NULL);
    }
    /* already a file in GameData: used where it is */
    if (zip && final_path(path, src) == 0 && final_path(gd, gdf) == 0) {
        size_t g = wcslen(gdf);
        if (_wcsnicmp(src, gdf, g) == 0 && src[g] == L'\\' && wcschr(src + g + 1, L'\\') == NULL) {
            wcscpy(out, path);
            swprintf(rel, CIV64_PATH, L"%s\\%s", CIV64_GAMEDATA, src + g + 1);
            return 0;
        }
    }
    /* the archive's name: Civ-Modern.zip for a Modern pack, else Mod-<name>.zip; one already there holding the same
     * mod is used again, another one gets " (2)", " (3)"... */
    if (modern) {
        wcscpy(stem, L"Civ-Modern");
    } else {
        wchar_t base[CIV64_PATH];
        wcscpy(src, path);
        if (!zip && is_file(src)) {             /* a file of the mod's folder: the folder's name */
            wchar_t *slash = wcsrchr(src, L'\\');
            if (slash != NULL) *slash = L'\0';
        }
        import_stem(src, base);
        swprintf(stem, CIV64_PATH, L"Mod-%s", base);
    }
    for (k = 1; k < 100; k++) {
        GmodId there;
        char e2[256];
        if (k == 1) swprintf(name, CIV64_PATH, L"%s.zip", stem);
        else swprintf(name, CIV64_PATH, L"%s (%d).zip", stem, k);
        if (join(out, gd, name) != 0) return failp(err, n, "The folder %s has too long a name.", gd, NULL);
        if (!is_file(out) && !is_dir(out)) break;
        gmodid_init(&there);
        if (is_file(out) && civ64_mod_identity(out, &there, e2, sizeof e2) == 0 && same_id(&there, id)) {
            gmodid_free(&there);
            swprintf(rel, CIV64_PATH, L"%s\\%s", CIV64_GAMEDATA, name);
            return 0;                           /* the same mod is there already */
        }
        gmodid_free(&there);
    }
    if (k >= 100) return failp(err, n, "GameData in %s holds too many copies of this mod's name.", w->exe_dir, NULL);
    if (join(tmp, gd, L"civ64-import-partial.zip") != 0) return failp(err, n, "The folder %s has too long a name.", gd, NULL);
    (void)DeleteFileW(tmp);
    if (zip) {
        /* a ZIP: copied as it is */
        if (!CopyFileExW(path, tmp, NULL, NULL, NULL, 0u)) {
            (void)DeleteFileW(tmp);
            return failp(err, n, "The mod could not be copied into GameData in %s (the disk may be full).", w->exe_dir, NULL);
        }
    } else {
        ZipW z;
        memset(&z, 0, sizeof z);
        z.h = CreateFileW(tmp, GENERIC_READ | GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (z.h == INVALID_HANDLE_VALUE) {
            return failp(err, n, "A file cannot be made in GameData in %s.", w->exe_dir, NULL);
        }
        z.buf = (uint8_t *)malloc(IMPORT_CHUNK);
        if (z.buf == NULL) z.bad = 1;
        if (modern) {
            /* the pack's root folder (its shallowest manifest.json) and everything below it */
            ZipDir d;
            int seen = 0;
            char e2[512];
            wchar_t root[CIV64_PATH];
            if (!z.bad && civ64_mod_pack_root(path, root) == 0) {
                d.z = &z;
                d.root_len = wcslen(root) + 1u;
                if (pack_walk(root, 0, &seen, zipdir_cb, &d, e2, sizeof e2) != 0) z.bad = 1;
            } else {
                z.bad = 1;
            }
        } else {
            /* a CivWin or CivDOS mod's folder (or a file of it): the files civ64 reads from it */
            Gmod *m = (Gmod *)host_alloc(sizeof *m);
            char e2[600];
            gmod_init(m);
            if (!z.bad && civ64_mod_open(path, m, e2, sizeof e2) == 0) {
                int i;
                for (i = 0; i < m->count; i++) zw_add(&z, m->files[i].name, m->files[i].data, m->files[i].size, NULL);
                gmod_free(m);
            } else {
                z.bad = 1;
            }
            host_free(m);
        }
        zw_end(&z);
        if (!z.bad && !FlushFileBuffers(z.h)) z.bad = 1;
        CloseHandle(z.h);
        free(z.buf);
        free(z.cd);
        if (z.bad) {
            (void)DeleteFileW(tmp);
            return failp(err, n,
                         z.too_big ? "The mod is too large to be put into one archive by civ64 (more than 4 GB or "
                                     "65,535 files). Make a ZIP of it yourself and add that ZIP."
                                   : "The mod could not be copied into GameData in %s (the disk may be full).",
                         w->exe_dir, NULL);
        }
    }
    /* the copy checked: the same mod */
    {
        GmodId got;
        char e2[600];
        gmodid_init(&got);
        if (civ64_mod_identity(tmp, &got, e2, sizeof e2) != 0 || !same_id(&got, id)) {
            gmodid_free(&got);
            (void)DeleteFileW(tmp);
            return failp(err, n, "The copy of the mod in GameData in %s does not match the mod; nothing was added.",
                         w->exe_dir, NULL);
        }
        gmodid_free(&got);
    }
    if (!MoveFileExW(tmp, out, MOVEFILE_WRITE_THROUGH)) {
        (void)DeleteFileW(tmp);
        return failp(err, n, "The copy of the mod could not be named in GameData in %s.", w->exe_dir, NULL);
    }
    swprintf(rel, CIV64_PATH, L"%s\\%s", CIV64_GAMEDATA, name);
    *copied = 1;
    r = 0;
    return r;
}

/* ---- GAMEDATA-61 (the user's direction of 2026-11-14; civ64_locate.h civ64_data_import): an edition's files copied
 * into GameData as its one archive ------------------------------------------------------------------------------- */
#define DATA_FILES 512                           /* files of one edition (DOS: 160, Amiga: 196, PC-98: 134) */
#define DATA_NAME 64

typedef struct DataFile {
    char name[DATA_NAME];                        /* as the loader names it, '/' separated */
    uint8_t *data;                               /* malloc */
    uint32_t size;
} DataFile;

typedef struct DataSet {
    DataFile *f;                                 /* DATA_FILES (malloc) */
    int count;
} DataSet;

static const char *const g_ed_zip[CIV64_EDITIONS] = {"Civ-Windows.zip", "Civ-DOS.zip",  "Civ-Amiga.zip",
                                                     "Civ-AtariST.zip", "Civ-PC98.zip", "Civ-SNES.zip",
                                                     "CustomMusicSfx.zip"};
static const char *const g_ed_name[CIV64_EDITIONS] = {"Windows",  "DOS",  "Amiga", "Atari ST",
                                                      "PC-98",    "SNES", "Custom music and sound"};

const char *civ64_edition_zip(int ed)
{
    return ed >= 0 && ed < CIV64_EDITIONS ? g_ed_zip[ed] : NULL;
}

const char *civ64_edition_name(int ed)
{
    return ed >= 0 && ed < CIV64_EDITIONS ? g_ed_name[ed] : NULL;
}

static void dset_free(DataSet *s)
{
    int i;
    for (i = 0; s->f != NULL && i < s->count; i++) {
        free(s->f[i].data);
    }
    free(s->f);
    s->f = NULL;
    s->count = 0;
}

/* name and its bytes (taken over, freed on failure) into s: 0, or -1 */
static int dset_add(DataSet *s, const char *name, uint8_t *data, uint32_t size)
{
    if (s->f == NULL) {
        s->f = (DataFile *)calloc(DATA_FILES, sizeof *s->f);
    }
    if (s->f == NULL || s->count >= DATA_FILES || strlen(name) >= DATA_NAME) {
        free(data);
        return -1;
    }
    strcpy(s->f[s->count].name, name);
    s->f[s->count].data = data;
    s->f[s->count].size = size;
    s->count++;
    return 0;
}

static int dset_cmp(const void *a, const void *b)
{
    const DataFile *x = (const DataFile *)a;
    const DataFile *y = (const DataFile *)b;
    int c = _stricmp(x->name, y->name);
    return c != 0 ? c : strcmp(x->name, y->name);
}

/* 1 when both hold the same files (names and bytes; both sorted) */
static int dset_equal(const DataSet *a, const DataSet *b)
{
    int i;
    if (a->count != b->count || a->count == 0) {
        return 0;
    }
    for (i = 0; i < a->count; i++) {
        if (strcmp(a->f[i].name, b->f[i].name) != 0 || a->f[i].size != b->f[i].size ||
            (a->f[i].size > 0u && memcmp(a->f[i].data, b->f[i].data, a->f[i].size) != 0)) {
            return 0;
        }
    }
    return 1;
}

/* a source: a folder, or a ZIP whose files are those in the folder of its anchor (its root without an anchor) */
typedef struct DataSrc {
    wchar_t dir[CIV64_PATH];
    uint8_t *zd;                                 /* a ZIP's bytes (malloc) */
    uint32_t zs;
    ZipArchive z;
    int zip;                                     /* z is open */
    char prefix[ZIP_MAX_NAME + 1u];
} DataSrc;

static void dsrc_close(DataSrc *s)
{
    if (s->zip) {
        zip_close(&s->z);
    }
    free(s->zd);
    memset(s, 0, sizeof *s);
}

/* the ZIP bytes zd (taken over) with anchor's folder as the source's: 0, or -1 with err (zd freed) */
static int dsrc_zip(DataSrc *s, uint8_t *zd, uint32_t zs, const wchar_t *where, const char *anchor, char *err, size_t n)
{
    char zerr[600];
    size_t prefix = 0u;
    int e;
    s->zd = zd;
    s->zs = zs;
    if (zip_open(&s->z, zd, zs, zerr, sizeof zerr) != 0) {
        dsrc_close(s);
        return failp(err, n, "The ZIP file %s cannot be used. %s", where, zerr);
    }
    s->zip = 1;
    if (anchor != NULL) {
        e = zip_find_base(&s->z, anchor, &prefix);
        if (e < 0 || prefix > ZIP_MAX_NAME) {
            dsrc_close(s);
            return failp(err, n, e == -2 ? "The ZIP file %s holds more than one %s." : "The ZIP file %s holds no %s.",
                         where, anchor);
        }
        memcpy(s->prefix, s->z.entries[e].name, prefix);
        s->prefix[prefix] = '\0';
    }
    return 0;
}

/* path: a folder, a ZIP, or a file (its folder): 0, or -1 with err */
static int dsrc_open(DataSrc *s, const wchar_t *path, const char *anchor, char *err, size_t n)
{
    size_t len = wcslen(path);
    memset(s, 0, sizeof *s);
    if (is_file(path) && len > 4u && ascii_ieq(path + len - 4u, ".zip")) {
        uint8_t *zd = NULL;
        uint32_t zs = 0u;
        int r = read_file(path, MAX_ZIP_FILE, &zd, &zs);
        if (r != 0) {
            return failp(err, n, r == -2 ? "The ZIP file %s is too large." : "The ZIP file %s cannot be read.", path,
                         NULL);
        }
        return dsrc_zip(s, zd, zs, path, anchor, err, n);
    }
    if (is_dir(path)) {
        DWORD full = GetFullPathNameW(path, CIV64_PATH, s->dir, NULL);
        if (full == 0u || full >= CIV64_PATH) {
            return failp(err, n, "The folder %s cannot be used.", path, NULL);
        }
        while (full > 3u && (s->dir[full - 1u] == L'\\' || s->dir[full - 1u] == L'/')) {
            s->dir[--full] = L'\0';            /* the trailing separator (a chosen file's folder); C:\ kept */
        }
        return 0;
    }
    if (is_file(path)) {
        wchar_t *slash;
        DWORD full = GetFullPathNameW(path, CIV64_PATH, s->dir, NULL);
        if (full == 0u || full >= CIV64_PATH || (slash = wcsrchr(s->dir, L'\\')) == NULL) {
            return failp(err, n, "%s cannot be used.", path, NULL);
        }
        if (slash == s->dir + 2 && s->dir[1] == L':') {
            slash[1] = L'\0';                  /* a drive's root keeps its separator */
        } else {
            *slash = L'\0';
        }
        return 0;
    }
    return failp(err, n, "%s cannot be found.", path, NULL);
}

/* the source's file name ('/' separated, ASCII case ignored), at most max bytes: 0 with its bytes (malloc), 1 when it
 * is not there, -1 when it cannot be read or is larger */
static int dsrc_read(const DataSrc *s, const char *name, uint32_t max, uint8_t **d, uint32_t *size)
{
    *d = NULL;
    *size = 0u;
    if (s->zip) {
        char full[ZIP_MAX_NAME + DATA_NAME + 2u];
        char zerr[600];
        int e;
        snprintf(full, sizeof full, "%s%s", s->prefix, name);
        e = zip_find(&s->z, full);
        if (e < 0 || s->z.entries[e].is_dir) {
            return 1;
        }
        if (s->z.entries[e].usize > max) {
            return -1;
        }
        *d = (uint8_t *)malloc((size_t)s->z.entries[e].usize + 1u);
        if (*d == NULL || zip_extract(&s->z, (uint32_t)e, *d, zerr, sizeof zerr) != 0) {
            free(*d);
            *d = NULL;
            return -1;
        }
        *size = s->z.entries[e].usize;
        return 0;
    } else {
        wchar_t p[CIV64_PATH];
        int r;
        if (strchr(name, '/') == NULL) {
            if (!find_name(s->dir, name, 0, p)) {
                return 1;
            }
        } else {
            wchar_t wn[DATA_NAME];
            size_t i;
            for (i = 0u; name[i] != '\0' && i + 1u < DATA_NAME; i++) {
                wn[i] = name[i] == '/' ? L'\\' : (wchar_t)(unsigned char)name[i];
            }
            wn[i] = L'\0';
            if (join(p, s->dir, wn) != 0 || !is_file(p)) {
                return 1;
            }
        }
        r = read_file(p, max, d, size);
        return r == 0 ? 0 : -1;
    }
}

/* the Amiga and Atari ST stores' read callback (civ64_main.c amiga_read's contract) over a DataSrc */
static int dsrc_cb(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    uint8_t *d = NULL;
    uint32_t size = 0u;
    int r;
    if (dsrc_read((const DataSrc *)ctx, name, AMIGA_RESOURCE_MAX, &d, &size) != 0 || size == 0u) {
        free(d);
        return -1;
    }
    r = (int)size;
    if (buf != NULL) {
        if (size <= capacity) {
            memcpy(buf, d, size);
        } else {
            r = -1;
        }
    }
    free(d);
    return r;
}

/* the file name of the source into the set (required: missing is a failure): 0, or -1 with err */
static int take(const DataSrc *s, DataSet *set, const char *name, uint32_t max, int required, const wchar_t *where,
                char *err, size_t n)
{
    uint8_t *d = NULL;
    uint32_t size = 0u;
    int r = dsrc_read(s, name, max, &d, &size);
    if (r == 1) {
        return required ? failp(err, n, "%s holds no %s.", where, name) : 0;
    }
    if (r != 0) {
        return failp(err, n, "In %s, %s cannot be read.", where, name);
    }
    if (dset_add(set, name, d, size) != 0) {
        return failp(err, n, "%s holds too many files.", where, NULL);
    }
    return 0;
}

/* 1 when the n bytes are the pin's (size and SHA-256 hex) */
static int pinned(const uint8_t *d, uint32_t size, uint32_t pin_size, const char *sha)
{
    char hex[65];
    if (size != pin_size) {
        return 0;
    }
    sha256_hex(d, size, hex);
    return memcmp(hex, sha, 64u) == 0;
}

static const char *const g_atari_texts[] = {"blurb0.txt", "blurb1.txt", "blurb2.txt", "blurb3.txt",
                                            "blurb4.txt", "credits.txt", "error.txt",  "help.txt",
                                            "king.txt",   "produce.txt", "story.txt"};   /* patari_assets.c text_names */

/* the pinned SNES image of the folder (its first pinned *.sfc, else *.smc), the ZIP (its first pinned .sfc or .smc
 * entry) or the file (civ64_main.c snes_image's rule): 0 with its bytes, -1 with err */
static int snes_take(const wchar_t *path, DataSet *set, char *err, size_t n)
{
    uint8_t *b = NULL;
    uint32_t size = 0u;
    size_t len = wcslen(path);
    const uint32_t max = PSNES_AUDIO_ROM_SIZE + 512u;
    if (is_dir(path)) {
        static const wchar_t *const patterns[] = {L"*.sfc", L"*.smc"};
        int k;
        for (k = 0; k < 2 && b == NULL; k++) {
            wchar_t find[CIV64_PATH];
            WIN32_FIND_DATAW fd;
            HANDLE h;
            if (join(find, path, patterns[k]) != 0) {
                break;
            }
            h = FindFirstFileW(find, &fd);
            if (h == INVALID_HANDLE_VALUE) {
                continue;
            }
            do {
                wchar_t file[CIV64_PATH];
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u || join(file, path, fd.cFileName) != 0 ||
                    read_file(file, max, &b, &size) != 0) {
                    continue;
                }
                if (!psnes_audio_pinned(b, size)) {
                    free(b);
                    b = NULL;
                }
            } while (b == NULL && FindNextFileW(h, &fd));
            FindClose(h);
        }
    } else if (is_file(path) && len > 4u && ascii_ieq(path + len - 4u, ".zip")) {
        DataSrc s;
        uint32_t e;
        if (dsrc_open(&s, path, NULL, err, n) != 0) {
            return -1;
        }
        for (e = 0u; e < s.z.count && b == NULL; e++) {
            const ZipEntry *z = &s.z.entries[e];
            size_t nl = strlen(z->name);
            char zerr[600];
            if (z->is_dir || nl < 5u || (_stricmp(z->name + nl - 4u, ".sfc") != 0 && _stricmp(z->name + nl - 4u, ".smc") != 0) ||
                z->usize == 0u || z->usize > max) {
                continue;
            }
            b = (uint8_t *)malloc(z->usize);
            if (b != NULL && (zip_extract(&s.z, e, b, zerr, sizeof zerr) != 0 || !psnes_audio_pinned(b, z->usize))) {
                free(b);
                b = NULL;
            }
            size = z->usize;
        }
        dsrc_close(&s);
    } else if (is_file(path)) {
        if (read_file(path, max, &b, &size) != 0 || !psnes_audio_pinned(b, size)) {
            free(b);
            b = NULL;
        }
    } else {
        return failp(err, n, "%s cannot be found.", path, NULL);
    }
    if (b == NULL) {
        return failp(err, n,
                     "%s does not hold the cartridge image of the SNES edition (Sid Meier's Civilization, USA).",
                     path, NULL);
    }
    if (size == PSNES_AUDIO_ROM_SIZE + 512u) {
        memmove(b, b + 512, PSNES_AUDIO_ROM_SIZE);   /* the copier header dropped (gen/gamedata.py) */
        size = PSNES_AUDIO_ROM_SIZE;
    }
    return dset_add(set, "civilization.sfc", b, size) == 0 ? 0 : failp(err, n, "%s cannot be used.", path, NULL);
}

/* the edition's files at path, checked as its loader checks them, into set (sorted): 0, or -1 with err (set empty) */
static int gather(int ed, const wchar_t *path, DataSet *set, char *err, size_t n)
{
    static const char *const win_files[] = {"civ.exe",      "civdata0.rsc", "civdata1.rsc", "civdata2.rsc",
                                            "civdata3.rsc", "civdata4.rsc", "civfonts.fon"};
    DataSrc s;
    Civ64Found f;
    char e2[600];
    int i, r = 0;
    memset(set, 0, sizeof *set);
    memset(&s, 0, sizeof s);
    memset(&f, 0, sizeof f);
    if (ed == CIV64_ED_WINDOWS || ed == CIV64_ED_DOS) {
        int dos = ed == CIV64_ED_DOS;
        uint8_t *zd;
        if (use_path(path, dos, &f, err, n) != 0) {   /* the pins (civ.exe; DOS: CIV.EXE and every "req" file) */
            civ64_found_free(&f);
            return -1;
        }
        zd = dos ? f.dos_zip : f.win_zip;
        if (zd != NULL) {
            if (dos) {
                f.dos_zip = NULL;
            } else {
                f.win_zip = NULL;
            }
            r = dsrc_zip(&s, zd, dos ? f.dos_zip_size : f.win_zip_size, path, "civ.exe", err, n);
        } else {
            wcscpy(s.dir, dos ? f.dos_from : f.win_dir);
        }
        civ64_found_free(&f);
        for (i = 0; r == 0 && !dos && i < (int)(sizeof win_files / sizeof win_files[0]); i++) {
            r = take(&s, set, win_files[i], ZIP_MAX_ENTRY_SIZE, i == 0, path, err, n);
        }
        for (i = 0; r == 0 && !dos && i < CIV64_AMS_SOUNDS; i++) {
            const char *wav = hw_alt_sound_name(i);
            if (wav != NULL && _stricmp(wav, "s_nuke.wav") != 0) {   /* never played (gen/gamedata.py) */
                r = take(&s, set, wav, ZIP_MAX_ENTRY_SIZE, 0, path, err, n);
            }
        }
        for (i = 0; r == 0 && dos && i < PDOS_F_COUNT; i++) {
            const PdosPin *pin = &pdos_pins[i];
            uint8_t *d = NULL;
            uint32_t size = 0u;
            if (pin->use == PDOS_USE_REQ) {
                r = take(&s, set, pin->name, ZIP_MAX_ENTRY_SIZE, 1, path, err, n);
            } else if (pin->use == PDOS_USE_SND && dsrc_read(&s, pin->name, ZIP_MAX_ENTRY_SIZE, &d, &size) == 0) {
                if (pinned(d, size, pin->size, pin->sha256)) {   /* a sound driver: only the pinned one */
                    r = dset_add(set, pin->name, d, size) == 0 ? 0 : failp(err, n, "%s holds too many files.", path, NULL);
                } else {
                    free(d);
                }
            }
        }
    } else if (ed == CIV64_ED_MUSIC) {
        if (ams_path(path, &f, err, n) != 0) {
            civ64_found_free(&f);
            return -1;
        }
        for (i = 0; r == 0 && i < CIV64_AMS_SOUNDS; i++) {
            if (f.ams_wav[i] != NULL) {
                r = dset_add(set, hw_alt_sound_name(i), f.ams_wav[i], f.ams_size[i]);
                f.ams_wav[i] = NULL;
                if (r != 0) {
                    failp(err, n, "%s holds too many files.", path, NULL);
                }
            }
        }
        civ64_found_free(&f);
    } else if (ed == CIV64_ED_AMIGA || ed == CIV64_ED_ATARI) {
        int amiga = ed == CIV64_ED_AMIGA;
        if (dsrc_open(&s, path, amiga ? "game" : "game.prg", err, n) != 0) {
            return -1;
        }
        e2[0] = '\0';
        if (amiga) {
            PamigaAssets *a = pamiga_assets_open(dsrc_cb, &s, e2, (uint32_t)sizeof e2);
            r = a != NULL ? 0 : -1;
            pamiga_assets_close(a);
        } else {
            PatariAssets *a = patari_assets_open(dsrc_cb, &s, e2, (uint32_t)sizeof e2);
            r = a != NULL ? 0 : -1;
            patari_assets_close(a);
        }
        if (r != 0) {
            failp(err, n, amiga ? "The Amiga files at %s cannot be used: %s." : "The Atari ST files at %s cannot be used: %s.",
                  path, e2[0] ? e2 : "a file is missing or not the supported edition's");
        }
        for (i = 0; r == 0 && amiga && i < (int)(sizeof pamiga_registry / sizeof pamiga_registry[0]); i++) {
            r = take(&s, set, pamiga_registry[i].name, AMIGA_RESOURCE_MAX, 1, path, err, n);
        }
        for (i = 0; r == 0 && amiga && i < (int)(sizeof pamiga_tune_files / sizeof pamiga_tune_files[0]); i++) {
            r = take(&s, set, pamiga_tune_files[i].name, AMIGA_RESOURCE_MAX, 0, path, err, n);   /* the sounds */
        }
        if (r == 0 && !amiga) {
            r = take(&s, set, "game.prg", AMIGA_RESOURCE_MAX, 1, path, err, n);
        }
        for (i = 0; r == 0 && !amiga && i < (int)(sizeof atari_images / sizeof atari_images[0]); i++) {
            r = take(&s, set, atari_images[i].name, AMIGA_RESOURCE_MAX, 1, path, err, n);
        }
        for (i = 0; r == 0 && !amiga && i < (int)(sizeof g_atari_texts / sizeof g_atari_texts[0]); i++) {
            r = take(&s, set, g_atari_texts[i], AMIGA_RESOURCE_MAX, 1, path, err, n);
        }
    } else if (ed == CIV64_ED_PC98) {
        uint8_t *d = NULL;
        uint32_t size = 0u;
        if (dsrc_open(&s, path, "ysound.cvl", err, n) != 0) {
            return -1;
        }
        if (dsrc_read(&s, PDOS_AUDIO_PC98_FILE, 1u << 20, &d, &size) != 0 || !pdos_audio_pc98_pinned(d, size)) {
            free(d);
            r = failp(err, n, "%s does not hold the PC-98 edition's YSOUND.CVL.", path, NULL);
        } else {
            r = dset_add(set, PDOS_AUDIO_PC98_FILE, d, size);
        }
        for (i = 0; r == 0 && i < (int)PDOS_P98_PINS; i++) {
            const PdosP98Pin *pin = &pdos_p98_pins[i];
            d = NULL;
            if (dsrc_read(&s, pin->name, ZIP_MAX_ENTRY_SIZE, &d, &size) == 0 && pinned(d, size, pin->size, pin->sha256)) {
                r = dset_add(set, pin->name, d, size);   /* the pictures present and pinned (all or none are used) */
            } else {
                free(d);
            }
        }
    } else if (ed == CIV64_ED_SNES) {
        r = snes_take(path, set, err, n);
    } else {
        return failp(err, n, "civ64 cannot copy these files.", NULL, NULL);
    }
    dsrc_close(&s);
    if (r == 0 && set->count == 0) {
        r = failp(err, n, "%s holds none of the files civ64 reads.", path, NULL);
    }
    if (r != 0) {
        if (err[0] == '\0') {
            failp(err, n, "The files at %s cannot be copied.", path, NULL);
        }
        dset_free(set);
        return -1;
    }
    qsort(set->f, (size_t)set->count, sizeof set->f[0], dset_cmp);
    return 0;
}

/* a sentence naming the edition and civ64's folder */
static int fail_ed(char *err, size_t n, const char *fmt, int ed, const wchar_t *dir)
{
    char p[CIV64_PATH * 2];
    narrow(dir, p, sizeof p);
    snprintf(err, n, fmt, civ64_edition_name(ed), p);
    return -1;
}

int civ64_data_import(const Civ64Where *w, int ed, const wchar_t *path, wchar_t out[CIV64_PATH], int *copied, char *err,
                      size_t n)
{
    wchar_t gd[CIV64_PATH], have[CIV64_PATH], tmp[CIV64_PATH], a[CIV64_PATH], b[CIV64_PATH];
    const char *zip = civ64_edition_zip(ed);
    DataSet src, got;
    int there, i;
    out[0] = L'\0';
    *copied = 0;
    if (zip == NULL || path == NULL || path[0] == L'\0' || wcslen(path) >= CIV64_PATH) {
        return failp(err, n, "The location of the files is empty or too long.", NULL, NULL);
    }
    if (!is_dir(path) && !is_file(path)) {
        return failp(err, n, "%s cannot be found.", path, NULL);
    }
    if (gather(ed, path, &src, err, n) != 0) {
        return -1;
    }
    /* the archive already in GameData: path itself (used in place), or the same files (used again) */
    there = civ64_gamedata(w, zip, have);
    if (there) {
        int same = final_path(path, a) == 0 && final_path(have, b) == 0 &&
                   CompareStringOrdinal(a, -1, b, -1, TRUE) == CSTR_EQUAL;
        if (!same) {
            char e2[1024];
            same = gather(ed, have, &got, e2, sizeof e2) == 0 && dset_equal(&src, &got);
            dset_free(&got);
        }
        if (same) {
            dset_free(&src);
            wcscpy(out, have);
            return 0;
        }
    }
    /* GameData beside civ64.exe, made when missing */
    if (!find_name(w->exe_dir, "gamedata", 1, gd) && join(gd, w->exe_dir, CIV64_GAMEDATA) != 0) {
        dset_free(&src);
        return failp(err, n, "The folder %s has too long a name.", w->exe_dir, NULL);
    }
    if (hw_refused_dir(w->exe_dir) || !writable_dir(gd)) {
        dset_free(&src);
        return fail_ed(err, n,
                       "The %s files could not be copied: the GameData folder in %s cannot be written. Move civ64 to "
                       "a folder you can write to.",
                       ed, w->exe_dir);
    }
    if (!there) {
        wchar_t wz[64];
        MultiByteToWideChar(CP_ACP, 0, zip, -1, wz, 64);
        if (join(have, gd, wz) != 0) {
            dset_free(&src);
            return failp(err, n, "The folder %s has too long a name.", gd, NULL);
        }
    }
    if (join(tmp, gd, L"civ64-import-partial.zip") != 0) {
        dset_free(&src);
        return failp(err, n, "The folder %s has too long a name.", gd, NULL);
    }
    (void)DeleteFileW(tmp);
    {
        ZipW z;
        memset(&z, 0, sizeof z);
        z.h = CreateFileW(tmp, GENERIC_READ | GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (z.h == INVALID_HANDLE_VALUE) {
            dset_free(&src);
            return fail_ed(err, n, "The %s files could not be copied: no file can be made in GameData in %s.", ed,
                           w->exe_dir);
        }
        for (i = 0; i < src.count; i++) {
            zw_add(&z, src.f[i].name, src.f[i].data, src.f[i].size, NULL);
        }
        zw_end(&z);
        if (!z.bad && !FlushFileBuffers(z.h)) {
            z.bad = 1;
        }
        CloseHandle(z.h);
        free(z.cd);
        if (z.bad) {
            (void)DeleteFileW(tmp);
            dset_free(&src);
            return fail_ed(err, n, "The %s files could not be copied into GameData in %s (the disk may be full).", ed,
                           w->exe_dir);
        }
    }
    /* the copy read back through the same checks: the same files */
    {
        char e2[1024];
        int ok = gather(ed, tmp, &got, e2, sizeof e2) == 0 && dset_equal(&src, &got);
        dset_free(&got);
        dset_free(&src);
        if (!ok) {
            (void)DeleteFileW(tmp);
            return fail_ed(err, n,
                           "The copy of the %s files in GameData in %s does not match the files chosen; nothing was "
                           "changed.",
                           ed, w->exe_dir);
        }
    }
    if (!MoveFileExW(tmp, have, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        (void)DeleteFileW(tmp);
        return fail_ed(err, n, "The copy of the %s files could not be put in place in GameData in %s.", ed, w->exe_dir);
    }
    wcscpy(out, have);
    *copied = 1;
    return 0;
}
