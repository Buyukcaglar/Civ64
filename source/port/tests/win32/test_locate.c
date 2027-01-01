/*
 * test_locate.c - Win32-headless test of where civ64.exe finds the game's files (extension phase R;
 * win64/civ64_locate.h) and of the settings file (win64/civ64_cfg.h), with the system menu's "Locate
 * DOS files..." choice of extension D3 (its file choices and messages injected through
 * civ64_locate_set_ui).  Every case runs quiet (no dialog) with an injected program folder and
 * per-user folder under <outdir>\locate; the archives
 * are written here (stored entries) around the pinned civ.exe of <gamedata> and, when present, the
 * DOS files of build\dosdata.  Nothing is written outside <outdir>.
 * Extension DV (docs/ext-DV-record.md): a DOS source is valid only with every file the DOS asset store
 * verifies (tests/dos-files.txt "req"): the DOS copies here are build\dosdata's req files, and the
 * player's case, a copy whose CIV.EXE is right and another file is not (changed or missing), is refused
 * at the start (folder and ZIP), by "Locate DOS files..." (asked again) and as a remembered location.
 *
 * Usage: w32_test_locate <gamedata> <outdir>
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/win32/host_win32.h"
#include "../../present/dos/pdos_registry.h"
#include "../../res/zip.h"
#include "../../win64/civ64_cfg.h"
#include "../../win64/civ64_locate.h"
#include "../../win64/civ64_state.h"           /* FORUM-63 (state63) */
#include <shellapi.h>                          /* FORUM-63 (state63): CommandLineToArgvW */

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static wchar_t g_root[CIV64_PATH];
static Civ64Where g_w;
static uint8_t *g_exe;      /* the pinned civ.exe */
static uint32_t g_exe_n;
static uint8_t *g_dos;      /* the DOS CIV.EXE, or NULL */
static uint32_t g_dos_n;
static uint8_t *g_dosf[PDOS_F_COUNT];   /* extension DV: build\dosdata's req files (all, or g_dos NULL) */
static uint32_t g_dosf_n[PDOS_F_COUNT];
static Civ64Cfg g_cfg;

static void wide(const char *s, wchar_t *out, size_t n)
{
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)n) == 0) {
        out[0] = L'\0';
    }
}

static void path(wchar_t out[CIV64_PATH], const wchar_t *dir, const char *rel)
{
    wchar_t r[CIV64_PATH];
    wide(rel, r, CIV64_PATH);
    swprintf(out, CIV64_PATH, L"%ls\\%ls", dir, r);
}

static uint8_t *slurp(const wchar_t *p, uint32_t *n)
{
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER s;
    DWORD got = 0;
    uint8_t *d;
    *n = 0u;
    if (h == INVALID_HANDLE_VALUE) {
        return NULL;
    }
    GetFileSizeEx(h, &s);
    d = (uint8_t *)malloc((size_t)s.QuadPart + 1u);
    if (d != NULL && s.QuadPart > 0) {
        ReadFile(h, d, (DWORD)s.QuadPart, &got, NULL);
    }
    CloseHandle(h);
    *n = got;
    if (d != NULL) {
        d[got] = 0u;
    }
    return d;
}

static void put(const wchar_t *p, const void *d, uint32_t n)
{
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    DWORD w = 0;
    if (h != INVALID_HANDLE_VALUE) {
        if (n > 0u) {
            WriteFile(h, d, n, &w, NULL);
        }
        CloseHandle(h);
    }
}

static void put_text(const wchar_t *dir, const char *rel, const char *text)
{
    wchar_t p[CIV64_PATH];
    path(p, dir, rel);
    put(p, text, (uint32_t)strlen(text));
}

static int file_is(const wchar_t *dir, const char *rel, const char *text)
{
    wchar_t p[CIV64_PATH];
    uint32_t n;
    uint8_t *d;
    int ok;
    path(p, dir, rel);
    d = slurp(p, &n);
    ok = d != NULL && n == strlen(text) && memcmp(d, text, n) == 0;
    free(d);
    return ok;
}

static void rmtree(const wchar_t *dir)
{
    wchar_t pat[CIV64_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    swprintf(pat, CIV64_PATH, L"%ls\\*", dir);
    h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            wchar_t p[CIV64_PATH];
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
                continue;
            }
            swprintf(p, CIV64_PATH, L"%ls\\%ls", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                rmtree(p);
            } else {
                SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(p);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}

/* ---- archives (stored entries) ----------------------------------------------------------------- */
typedef struct Ent {
    const char *name;
    const uint8_t *data;
    uint32_t n;
} Ent;

static void p16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void p32(uint8_t *p, uint32_t v)
{
    p16(p, v & 0xFFFFu);
    p16(p + 2, v >> 16);
}

static void write_zip(const wchar_t *p, const Ent *e, int count)
{
    uint32_t total = 22u;
    uint32_t off = 0u;
    uint32_t cd;
    uint32_t q;
    uint32_t *loc = (uint32_t *)calloc((size_t)count + 1u, sizeof(uint32_t));
    uint8_t *b;
    int i;
    for (i = 0; i < count; i++) {
        total += 30u + 46u + 2u * (uint32_t)strlen(e[i].name) + e[i].n;
    }
    b = (uint8_t *)calloc(total, 1u);
    for (i = 0; i < count; i++) {
        uint32_t nl = (uint32_t)strlen(e[i].name);
        loc[i] = off;
        p32(b + off, 0x04034B50u);
        p16(b + off + 4, 20u);
        p32(b + off + 14, zip_crc32(0u, e[i].data, e[i].n));
        p32(b + off + 18, e[i].n);
        p32(b + off + 22, e[i].n);
        p16(b + off + 26, nl);
        memcpy(b + off + 30, e[i].name, nl);
        if (e[i].n > 0u) {
            memcpy(b + off + 30 + nl, e[i].data, e[i].n);
        }
        off += 30u + nl + e[i].n;
    }
    cd = off;
    for (i = 0; i < count; i++) {
        uint32_t nl = (uint32_t)strlen(e[i].name);
        p32(b + off, 0x02014B50u);
        p16(b + off + 4, 20u);
        p16(b + off + 6, 20u);
        p32(b + off + 16, zip_crc32(0u, e[i].data, e[i].n));
        p32(b + off + 20, e[i].n);
        p32(b + off + 24, e[i].n);
        p16(b + off + 28, nl);
        p32(b + off + 42, loc[i]);
        memcpy(b + off + 46, e[i].name, nl);
        off += 46u + nl;
    }
    q = off;
    p32(b + q, 0x06054B50u);
    p16(b + q + 8, (uint32_t)count);
    p16(b + q + 10, (uint32_t)count);
    p32(b + q + 12, q - cd);
    p32(b + q + 16, cd);
    put(p, b, q + 22u);
    free(b);
    free(loc);
}

#define TXT(s) (const uint8_t *)(s), (uint32_t)(sizeof(s) - 1u)

/* extension DV: a DOS copy of build\dosdata's req files in the folder dir (created), CIV.EXE written "Civ.Exe" and
 * the others in lower case (names compared ignoring case); the file `changed` (a PdosFileId, or -1) with its last
 * byte changed, the file `omitted` (or -1) left out */
static void dos_copy(const wchar_t *dir, int changed, int omitted)
{
    int i;
    CreateDirectoryW(dir, NULL);
    for (i = 0; i < PDOS_F_COUNT; i++) {
        char name[16];
        size_t k;
        wchar_t p[CIV64_PATH];
        if (g_dosf[i] == NULL || i == omitted) {
            continue;
        }
        for (k = 0u; pdos_pins[i].name[k] != '\0' && k + 1u < sizeof name; k++) {
            char c = pdos_pins[i].name[k];
            name[k] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
        }
        name[k] = '\0';
        path(p, dir, i == PDOS_F_CIV_EXE ? "Civ.Exe" : name);
        g_dosf[i][g_dosf_n[i] - 1u] ^= (uint8_t)(i == changed);
        put(p, g_dosf[i], g_dosf_n[i]);
        g_dosf[i][g_dosf_n[i] - 1u] ^= (uint8_t)(i == changed);
    }
}

/* extension DV: a ZIP p of the same files in its folder "civdos/" (changed and omitted as dos_copy; CIV.EXE one
 * byte short when short_exe) */
static void dos_zip_of(const wchar_t *p, int changed, int omitted, int short_exe)
{
    static Ent e[PDOS_F_COUNT];
    static char names[PDOS_F_COUNT][24];
    int i;
    int count = 0;
    for (i = 0; i < PDOS_F_COUNT; i++) {
        if (g_dosf[i] == NULL || i == omitted) {
            continue;
        }
        snprintf(names[i], sizeof names[i], "civdos/%s", pdos_pins[i].name);
        e[count].name = names[i];
        e[count].data = g_dosf[i];
        e[count].n = g_dosf_n[i] - (uint32_t)(short_exe && i == PDOS_F_CIV_EXE);
        count++;
    }
    if (changed >= 0) {
        g_dosf[changed][g_dosf_n[changed] - 1u] ^= 1u;
    }
    write_zip(p, e, count);
    if (changed >= 0) {
        g_dosf[changed][g_dosf_n[changed] - 1u] ^= 1u;
    }
}

/* a fresh program folder and per-user folder */
static void fresh(void)
{
    rmtree(g_root);
    CreateDirectoryW(g_root, NULL);
    CreateDirectoryW(g_w.exe_dir, NULL);
    memset(&g_cfg, 0, sizeof g_cfg);
    civ64_cfg_load(&g_cfg, g_w.user_root);
}

static int locate(const wchar_t *data, const wchar_t *dos, Civ64Found *f, char *err)
{
    return civ64_locate(data, dos, &g_w, &g_cfg, f, err, 1024u);
}

static void test_cfg(void)
{
    static Civ64Cfg c;
    static Civ64Cfg d;
    wchar_t p[CIV64_PATH];
    fresh();
    civ64_cfg_load(&c, g_w.user_root);
    CHECK(c.count == 0 && civ64_cfg_get(&c, "scale_mode") == NULL, "cfg: first start is empty");
    CreateDirectoryW(g_w.user_root, NULL);
    path(p, g_w.user_root, "civ64.cfg");
    {
        static const char text[] = "\xEF\xBB\xBF# a comment\r\nunknown_key=kept\r\nscale_mode=fit\n"
                                   "scale_mode=integer\nbad line\n";
        put(p, text, (uint32_t)(sizeof text - 1u));
    }
    civ64_cfg_load(&c, g_w.user_root);
    CHECK(civ64_cfg_get(&c, "scale_mode") != NULL && wcscmp(civ64_cfg_get(&c, "scale_mode"), L"integer") == 0,
          "cfg: a later line wins");
    CHECK(civ64_cfg_set(&c, "windows_data", L"C:\\Oyun\\Civ \x00C7\x0131\x011F") == 0, "cfg: set a path");
    CHECK(civ64_cfg_set(&c, "bad key", L"x") == -1 && civ64_cfg_set(&c, "k", L"a\nb") == -1,
          "cfg: bad key or value refused");
    CHECK(civ64_cfg_save(&c) == 0, "cfg: saved");
    civ64_cfg_load(&d, g_w.user_root);
    CHECK(civ64_cfg_get(&d, "unknown_key") != NULL && wcscmp(civ64_cfg_get(&d, "unknown_key"), L"kept") == 0,
          "cfg: unknown keys kept");
    CHECK(civ64_cfg_get(&d, "windows_data") != NULL &&
              wcscmp(civ64_cfg_get(&d, "windows_data"), L"C:\\Oyun\\Civ \x00C7\x0131\x011F") == 0,
          "cfg: a non-ASCII path round-trips (UTF-8)");
    CHECK(d.count == c.count, "cfg: line count %d %d", d.count, c.count);
    civ64_cfg_load(&d, NULL);
    CHECK(d.count == 0 && civ64_cfg_save(&d) == -1, "cfg: no per-user folder: nothing saved");
    {
        /* OPT-STATE-003: a change staged on a copy and committed; a failed write leaves the saved set as it was, so a
         * later change (a source location) carries its own key only */
        static Civ64Cfg saved;
        static Civ64Cfg next;
        wchar_t dir[CIV64_PATH];
        wchar_t cfg[CIV64_PATH];
        wchar_t tmp[CIV64_PATH];
        const wchar_t *v;
        path(dir, g_root, "commit");
        CreateDirectoryW(dir, NULL);
        path(cfg, g_root, "commit\\civ64.cfg");
        path(tmp, g_root, "commit\\civ64.cfg.tmp");
        put(cfg, "kept=1\r\n", 8u);
        civ64_cfg_load(&saved, dir);
        next = saved;
        CHECK(civ64_cfg_set(&next, "scale_mode", L"fit") == 0 && civ64_cfg_commit(&saved, &next) == 0 &&
                  (v = civ64_cfg_get(&saved, "scale_mode")) != NULL && wcscmp(v, L"fit") == 0,
              "cfg commit: written, then the saved set");
        civ64_cfg_load(&d, dir);
        CHECK((v = civ64_cfg_get(&d, "scale_mode")) != NULL && wcscmp(v, L"fit") == 0 && civ64_cfg_get(&d, "kept") != NULL,
              "cfg commit: civ64.cfg holds the change and the other keys");
        SetFileAttributesW(cfg, FILE_ATTRIBUTE_READONLY);   /* the user's check: civ64.cfg read-only */
        next = saved;
        CHECK(civ64_cfg_set(&next, "filter", L"sharp") == 0 && civ64_cfg_commit(&saved, &next) == -1 &&
                  civ64_cfg_get(&saved, "filter") == NULL && GetFileAttributesW(tmp) == INVALID_FILE_ATTRIBUTES,
              "cfg commit: civ64.cfg read-only: not written, the saved set unchanged, no civ64.cfg.tmp left");
        SetFileAttributesW(cfg, FILE_ATTRIBUTE_NORMAL);
        next = saved;
        CHECK(civ64_cfg_set(&next, "dos_data", L"C:\\Dos") == 0 && civ64_cfg_commit(&saved, &next) == 0,
              "cfg commit: writable again: a source location's change written");
        civ64_cfg_load(&d, dir);
        CHECK(civ64_cfg_get(&d, "dos_data") != NULL && civ64_cfg_get(&d, "filter") == NULL &&
                  (v = civ64_cfg_get(&d, "scale_mode")) != NULL && wcscmp(v, L"fit") == 0,
              "cfg commit: it carries its own key, not the failed change; earlier saved keys kept");
        DeleteFileW(cfg);
        CreateDirectoryW(cfg, NULL);           /* civ64.cfg a folder: the replacement fails */
        next = saved;
        CHECK(civ64_cfg_set(&next, "filter", L"sharp") == 0 && civ64_cfg_commit(&saved, &next) == -1 &&
                  civ64_cfg_get(&saved, "filter") == NULL && GetFileAttributesW(tmp) == INVALID_FILE_ATTRIBUTES,
              "cfg commit: civ64.cfg a folder: not written, the saved set unchanged, no civ64.cfg.tmp left");
        RemoveDirectoryW(cfg);
        civ64_cfg_load(&saved, NULL);
        next = saved;
        CHECK(civ64_cfg_set(&next, "filter", L"sharp") == 0 && civ64_cfg_commit(&saved, &next) == 1 &&
                  (v = civ64_cfg_get(&saved, "filter")) != NULL && wcscmp(v, L"sharp") == 0,
              "cfg commit: no per-user folder: the run's set only, never written (1)");
    }
}

static void test_windows(void)
{
    Civ64Found f;
    char err[1024];
    wchar_t p[CIV64_PATH];
    int r;
    Ent v1[3] = {{"CivWin/CIV.EXE", NULL, 0u}, {"CivWin/DATA.TXT", TXT("one")}, {"README.TXT", TXT("outside")}};
    v1[0].data = g_exe;
    v1[0].n = g_exe_n;

    fresh();
    r = locate(NULL, L"none", &f, err);
    CHECK(r == -1 && strstr(err, "was not found") != NULL && strstr(err, "Civ-Windows.zip") != NULL, "nothing: %d %s",
          r, err);

    /* 2: GameData\Civ-Windows.zip (the names in another case), read in memory: nothing extracted or written */
    path(p, g_w.exe_dir, "GAMEDATA");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "GAMEDATA\\CIV-WINDOWS.ZIP");
    write_zip(p, v1, 3);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_ZIP && f.win_zip != NULL && f.win_zip_size > g_exe_n &&
              f.win_dir[0] == L'\0' && wcscmp(f.win_from, p) == 0,
          "zip: %d %s", r, err);
    CHECK(GetFileAttributesW(g_w.user_root) == INVALID_FILE_ATTRIBUTES, "zip: nothing written in the per-user folder");
    civ64_found_free(&f);
    CHECK(f.win_zip == NULL && f.win_zip_size == 0u, "zip: civ64_found_free frees the ZIP's bytes");

    /* a damaged or different candidate stops with its name */
    put(p, "PK damaged", 10u);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == -1 && strstr(err, "CIV-WINDOWS.ZIP") != NULL, "damaged Civ-Windows.zip: %d %s", r, err);
    v1[0].n = g_exe_n - 1u;
    write_zip(p, v1, 3);
    v1[0].n = g_exe_n;
    r = locate(NULL, L"none", &f, err);
    CHECK(r == -1 && strstr(err, "pinned") != NULL, "zip, wrong civ.exe: %d %s", r, err);

    /* the names of earlier builds beside civ64.exe are not looked for: CivWin.zip, a CivWin folder */
    fresh();
    path(p, g_w.exe_dir, "CivWin.zip");
    write_zip(p, v1, 3);
    path(p, g_w.exe_dir, "civwin");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "civwin\\civ.exe");
    put(p, g_exe, g_exe_n);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == -1 && strstr(err, "was not found") != NULL, "CivWin.zip, a CivWin folder: not looked for: %d %s", r, err);

    /* 3: the program's folder; the GameData ZIP before it */
    fresh();
    path(p, g_w.exe_dir, "CIV.EXE");
    put(p, g_exe, g_exe_n);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_EXEDIR && wcscmp(f.win_dir, g_w.exe_dir) == 0 && f.win_zip == NULL,
          "program folder: %d %s", r, err);
    path(p, g_w.exe_dir, "GameData");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "GameData\\Civ-Windows.zip");
    write_zip(p, v1, 3);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_ZIP && f.win_zip != NULL, "order: the GameData ZIP first: %d %s", r, err);
    civ64_found_free(&f);

    /* 4: remembered (a folder); a remembered location that went away is skipped.  GAMEDATA-61: a remembered location
     * (an earlier build's) is copied into GameData once and used from there, the key removed; gone, with GameData's
     * archive there: that archive is used and the key removed */
    fresh();
    path(p, g_root, "elsewhere");
    CreateDirectoryW(p, NULL);
    path(p, g_root, "elsewhere\\civ.exe");
    put(p, g_exe, g_exe_n);
    path(p, g_root, "elsewhere");
    civ64_cfg_set(&g_cfg, "windows_data", p);
    r = locate(NULL, L"none", &f, err);
    {
        wchar_t z[CIV64_PATH];
        path(z, g_w.exe_dir, "GameData\\Civ-Windows.zip");
        CHECK(r == 0 && f.win_src == CIV64_SRC_ZIP && f.win_zip != NULL && wcscmp(f.win_from, z) == 0 &&
                  civ64_cfg_get(&g_cfg, "windows_data") == NULL,
              "remembered: copied into GameData and used from there, the key removed: %d %s", r, err);
    }
    civ64_found_free(&f);
    path(p, g_root, "gone");
    civ64_cfg_set(&g_cfg, "windows_data", p);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_ZIP && civ64_cfg_get(&g_cfg, "windows_data") == NULL,
          "remembered, gone: GameData's archive, the key removed: %d %s", r, err);
    civ64_found_free(&f);
    path(p, g_w.exe_dir, "GameData\\Civ-Windows.zip");
    DeleteFileW(p);
    path(p, g_root, "gone");
    civ64_cfg_set(&g_cfg, "windows_data", p);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == -1 && strstr(err, "was not found") != NULL, "remembered, gone, no archive: %d %s", r, err);

    /* 1: --data wins over everything: a folder name (civ64_open_data checks it), a ZIP read at once */
    path(p, g_w.exe_dir, "CIV.EXE");
    put(p, g_exe, g_exe_n);
    r = locate(L"D:\\somewhere", L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_ARG && wcscmp(f.win_dir, L"D:\\somewhere") == 0,
          "--data: %d %s", r, err);
    path(p, g_root, "other.zip");
    write_zip(p, v1, 3);
    r = locate(p, L"none", &f, err);
    CHECK(r == 0 && f.win_src == CIV64_SRC_ARG && f.win_zip != NULL && wcscmp(f.win_from, p) == 0,
          "--data a ZIP: %d %s", r, err);
    civ64_found_free(&f);
}

/* the save folder (civ64_save_dir) and GameData (civ64_gamedata) */
static void test_saves(void)
{
    wchar_t out[CIV64_PATH];
    wchar_t p[CIV64_PATH];
    wchar_t q[CIV64_PATH];
    wchar_t keep[CIV64_PATH];
    char err[1024];
    DWORD a;
    fresh();
    path(p, g_w.exe_dir, "Save");
    a = GetFileAttributesW(p);
    CHECK(a == INVALID_FILE_ATTRIBUTES && civ64_save_dir(&g_w, out, err, sizeof err) == 0 && wcscmp(out, p) == 0 &&
              (a = GetFileAttributesW(p)) != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0u,
          "saves: Save beside civ64.exe, made when missing");
    path(q, p, "civ64-write-check.tmp");
    CHECK(GetFileAttributesW(q) == INVALID_FILE_ATTRIBUTES && civ64_save_dir(&g_w, out, err, sizeof err) == 0 &&
              wcscmp(out, p) == 0,
          "saves: the check leaves no file; an existing Save is used");
    fresh();
    put(p, "x", 1u);                           /* a file named Save: no folder can be made there */
    path(q, g_w.user_root, "Save");
    CHECK(civ64_save_dir(&g_w, out, err, sizeof err) == 0 && wcscmp(out, q) == 0 &&
              (a = GetFileAttributesW(q)) != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0u,
          "saves: the program's folder not writable: Save in the per-user folder");
    wcscpy(keep, g_w.user_root);
    g_w.user_root[0] = L'\0';
    CHECK(civ64_save_dir(&g_w, out, err, sizeof err) == -1 && strstr(err, "saved games") != NULL,
          "saves: neither folder: refused: %s", err);
    wcscpy(g_w.user_root, keep);
    fresh();
    path(p, g_w.exe_dir, "gamedata");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "gamedata\\CUSTOMMUSICSFX.zip");
    put(p, "x", 1u);
    CHECK(civ64_gamedata(&g_w, "custommusicsfx.zip", out) && wcscmp(out, p) == 0 &&
              !civ64_gamedata(&g_w, "civ-dos.zip", out),
          "gamedata: a file of GameData, names ignoring ASCII case");
}

static void test_dos(void)
{
    Civ64Found f;
    char err[1024];
    wchar_t p[CIV64_PATH];
    wchar_t q[CIV64_PATH];
    int r;
    fresh();
    path(p, g_w.exe_dir, "civ.exe");
    put(p, g_exe, g_exe_n);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_NONE && f.dos_zip == NULL, "dos: none, quiet: %d %s", r,
          err);
    if (g_dos == NULL) {
        printf("SKIP: build\\dosdata's DOS files absent: DOS archive cases not run\n");
        return;
    }
    path(p, g_w.exe_dir, "Civ_Dos.ZIP");             /* the name of earlier builds: not looked for */
    dos_zip_of(p, -1, -1, 0);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_NONE, "dos: Civ_Dos.zip beside civ64.exe not looked for: %d %s", r, err);
    DeleteFileW(p);
    path(p, g_w.exe_dir, "GameData");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "GameData\\Civ-dos.ZIP");
    dos_zip_of(p, -1, -1, 0);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_ZIP && f.dos_zip != NULL && f.dos_zip_size > g_dos_n,
          "dos zip: %d %s", r, err);
    civ64_found_free(&f);
    r = locate(NULL, L"none", &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_NONE, "--dos-data none: %d", r);
    dos_zip_of(p, -1, -1, 1);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == -1 && strstr(err, "Civ-dos.ZIP") != NULL && strstr(err, "Version 475.05 is required.") != NULL,
          "dos zip, wrong CIV.EXE: %d %s", r, err);
    /* extension DV: CIV.EXE right, another file changed or missing (the player's report) */
    dos_zip_of(p, PDOS_F_KING00_PIC, -1, 0);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == -1 && f.dos_zip == NULL && strstr(err, "Civ-dos.ZIP") != NULL && strstr(err, "KING00.PIC") != NULL &&
              strstr(err, "differs") != NULL,
          "dos zip, CIV.EXE right and KING00.PIC changed: refused naming it: %d %s", r, err);
    dos_zip_of(p, -1, PDOS_F_FONTS_CV, 0);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == -1 && strstr(err, "Civ-dos.ZIP") != NULL && strstr(err, "holds no FONTS.CV") != NULL,
          "dos zip, FONTS.CV missing: refused naming it: %d %s", r, err);
    DeleteFileW(p);
    path(p, g_w.exe_dir, "CivDos");
    dos_copy(p, -1, -1);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_NONE, "dos: a CivDos folder beside civ64.exe not looked for: %d %s", r, err);
    r = locate(NULL, p, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_ARG && f.dos_zip == NULL, "--dos-data folder: %d %s", r, err);
    civ64_found_free(&f);
    /* extension DV: the player's CivDos folder, CIV.EXE right and KING00.PIC changed, stops civ64 naming the file
     * (before: accepted, the DOS graphics refused at the switch, the same folder accepted by Locate every time) */
    dos_copy(p, PDOS_F_KING00_PIC, -1);
    r = locate(NULL, p, &f, err);
    CHECK(r == -1 && strstr(err, "CivDos") != NULL && strstr(err, "king00.pic") == NULL &&
              strstr(err, "KING00.PIC") != NULL && strstr(err, "475.05") != NULL && strstr(err, "475.01") == NULL,
          "dos folder, CIV.EXE right and KING00.PIC changed: refused naming it: %d %s", r, err);
    rmtree(p);
    dos_copy(p, -1, -1);                       /* extension DV: a wrong CIV.EXE names 475.05 */
    path(q, p, "Civ.Exe");
    put(q, g_dos, g_dos_n - 1u);
    r = locate(NULL, p, &f, err);
    CHECK(r == -1 && strstr(err, "Civ.Exe") != NULL && strstr(err, "Version 475.05 is required.") != NULL,
          "dos folder, wrong CIV.EXE: refused naming the version: %d %s", r, err);
    rmtree(p);
    dos_copy(p, -1, PDOS_F_FONTS_CV);
    r = locate(NULL, p, &f, err);
    CHECK(r == -1 && strstr(err, "holds no FONTS.CV") != NULL,
          "dos folder, FONTS.CV missing: refused naming it: %d %s", r, err);
    rmtree(p);
}

/* ---- extension AMS: the alternative music and sound effects (civ64_locate.h) ------------------------------- */
static const uint8_t g_wav[48] = {'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                                  1, 0, 1, 0, 0x11, 0x2B, 0, 0, 0x11, 0x2B, 0, 0, 1, 0, 8, 0, 'd', 'a', 't', 'a', 4, 0,
                                  0, 0, 128, 128, 128, 128};

static void test_ams(void)
{
    Civ64Found f;
    char err[1024];
    wchar_t p[CIV64_PATH];
    wchar_t q[CIV64_PATH];
    uint8_t bad[48];
    int r;
    Ent z[4] = {{"music/OPENING.WAV", g_wav, 48u}, {"S_Beep.wav", g_wav, 48u}, {"music/mao.wav", NULL, 48u},
                {"readme.txt", TXT("text")}};
    memcpy(bad, g_wav, sizeof bad);
    bad[8] = 'X';                              /* not WAVE */
    z[2].data = bad;
    /* the WAV rule */
    CHECK(civ64_wav_ok(g_wav, 48u) && !civ64_wav_ok(bad, 48u) && !civ64_wav_ok(g_wav, 40u) &&
              !civ64_wav_ok(g_wav, 12u) && !civ64_wav_ok(NULL, 0u),
          "ams: a RIFF WAVE with fmt and data is valid; not WAVE, cut in its data chunk's header, no chunks: not");
    bad[8] = 'W';
    bad[20] = 0;                               /* format tag 0 */
    CHECK(!civ64_wav_ok(bad, 48u), "ams: format tag 0: not valid");
    /* OPT-AUDIO-CUSTOM-02: a data chunk with no sample byte after its header is no sound; a short last one plays */
    CHECK(!civ64_wav_ok(g_wav, 44u) && civ64_wav_ok(g_wav, 45u),
          "ams: the data chunk's header at the end: not valid; one of its 4 sample bytes: valid");
    bad[20] = 'X';
    bad[8] = 'X';
    fresh();
    path(p, g_w.exe_dir, "civ.exe");
    put(p, g_exe, g_exe_n);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_NONE && f.ams_count == 0, "ams: none, quiet: nothing asked (%d)", r);
    /* a MusicSfx folder beside civ64.exe is not looked for; given (--music-sfx): the valid names only, any case */
    path(p, g_w.exe_dir, "musicSFX");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "musicSFX\\ALEX.WAV");
    put(p, g_wav, 48u);
    path(p, g_w.exe_dir, "musicSFX\\Cannon.wav");
    put(p, bad, 48u);
    path(p, g_w.exe_dir, "musicSFX\\other.wav");
    put(p, g_wav, 48u);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_NONE, "ams: a MusicSfx folder beside civ64.exe: not looked for (%d)", r);
    path(q, g_w.exe_dir, "musicSFX");
    g_w.music_arg = q;
    r = locate(NULL, NULL, &f, err);
    g_w.music_arg = NULL;
    CHECK(r == 0 && f.ams_src == CIV64_SRC_ARG && f.ams_count == 1 && f.ams_wav[1] != NULL &&
              f.ams_size[1] == 48u && f.ams_wav[2] == NULL,
          "ams: the folder: alex.wav used, the invalid cannon.wav and other names not (%d %d)", r,
          f.ams_count);
    CHECK(f.ams_reason[1] == HW_ALT_LOADED && f.ams_reason[2] == HW_ALT_NOT_WAV && f.ams_reason[0] == HW_ALT_MISSING &&
              f.ams_reason[14] == HW_ALT_MISSING,
          "ams: the folder's reasons: alex.wav loaded, cannon.wav not a WAV, the others missing (%d %d %d)",
          f.ams_reason[1], f.ams_reason[2], f.ams_reason[0]);
    civ64_found_free(&f);
    /* GameData\CustomMusicSfx.zip (the user's name of 2026-10-29): any folder inside, the invalid entry left out;
       MusicSfx.zip, the name of that morning, is not looked for */
    path(p, g_w.exe_dir, "GameData");
    CreateDirectoryW(p, NULL);
    path(p, g_w.exe_dir, "GameData\\MUSICSFX.ZIP");
    write_zip(p, z, 4);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_NONE, "ams: GameData\\MusicSfx.zip not looked for (%d)", r);
    civ64_found_free(&f);
    DeleteFileW(p);
    path(p, g_w.exe_dir, "GameData\\CUSTOMMUSICSFX.ZIP");
    write_zip(p, z, 4);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_ZIP && f.ams_count == 2 && f.ams_wav[14] != NULL && f.ams_wav[18] != NULL &&
              f.ams_wav[11] == NULL && f.ams_wav[1] == NULL,
          "ams: GameData\\CustomMusicSfx.zip: opening.wav and s_beep.wav, mao.wav invalid (%d %d)", r, f.ams_count);
    CHECK(f.ams_reason[14] == HW_ALT_LOADED && f.ams_reason[18] == HW_ALT_LOADED && f.ams_reason[11] == HW_ALT_NOT_WAV &&
              f.ams_reason[1] == HW_ALT_MISSING,
          "ams: the ZIP's reasons: opening.wav and s_beep.wav loaded, mao.wav not a WAV, alex.wav missing");
    civ64_found_free(&f);
    CHECK(f.ams_reason[14] == HW_ALT_MISSING && f.ams_reason[11] == HW_ALT_MISSING,
          "ams: civ64_found_free clears the reasons");
    CHECK(f.ams_count == 0 && f.ams_wav[14] == NULL, "ams: civ64_found_free frees the sounds");
    /* --music-sfx: none; a folder; a WAV file's folder; a source without a valid file stops the start */
    g_w.music_arg = L"none";
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_NONE, "ams: --music-sfx none");
    path(q, g_w.exe_dir, "musicSFX\\ALEX.WAV");
    g_w.music_arg = q;
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_ARG && f.ams_count == 1, "ams: --music-sfx a WAV file: its folder (%d)", r);
    civ64_found_free(&f);
    path(q, g_w.exe_dir, "musicSFX\\Cannon.wav");
    DeleteFileW(p);                            /* the ZIP */
    path(p, g_w.exe_dir, "musicSFX\\ALEX.WAV");
    DeleteFileW(p);
    path(q, g_w.exe_dir, "musicSFX");
    g_w.music_arg = q;
    r = locate(NULL, NULL, &f, err);
    CHECK(r == -1 && strstr(err, "24") != NULL, "ams: --music-sfx without a valid file: refused: %d %s", r, err);
    g_w.music_arg = NULL;
    /* the remembered location (an invalid one skipped) */
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_NONE, "ams: no source (%d)", r);
    path(p, g_root, "elsewhere.zip");
    write_zip(p, z, 2);
    (void)civ64_cfg_set(&g_cfg, "music_data", p);
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.ams_src == CIV64_SRC_ZIP && f.ams_count == 2 && civ64_cfg_get(&g_cfg, "music_data") == NULL,
          "ams: the remembered ZIP: copied into GameData as CustomMusicSfx.zip, the key removed (GAMEDATA-61) (%d)", r);
    civ64_found_free(&f);
}

/* ---- "Locate DOS files..." (extension D3; ext-d1-draft-A.md 10.2, RV1-6) ------------------------ */
static const wchar_t *g_picks[4];   /* the file choices in turn; NULL: cancelled */
static int g_npicks;
static int g_ipick;
static int g_said;
static char g_said_first[1024];
static char g_said_last[1024];

static int test_pick(const wchar_t *title, int dos, wchar_t out[CIV64_PATH])
{
    (void)title;
    if (!dos || g_ipick >= g_npicks || g_picks[g_ipick] == NULL) {
        g_ipick++;
        return 0;
    }
    wcscpy(out, g_picks[g_ipick++]);
    return 1;
}

static void test_say(const char *text)
{
    if (g_said++ == 0) {
        snprintf(g_said_first, sizeof g_said_first, "%s", text);
    }
    snprintf(g_said_last, sizeof g_said_last, "%s", text);
}

static void picks(const wchar_t *a, const wchar_t *b)
{
    g_picks[0] = a;
    g_picks[1] = b;
    g_npicks = 2;
    g_ipick = 0;
    g_said = 0;
    g_said_first[0] = '\0';
    g_said_last[0] = '\0';
}

static void test_locate_dos(void)
{
    static Civ64Cfg c;
    Civ64Found f;
    char err[1024];
    wchar_t win[CIV64_PATH];
    wchar_t dos[CIV64_PATH];
    wchar_t p[CIV64_PATH];
    const wchar_t *v;
    int r;
    fresh();
    civ64_locate_set_ui(test_pick, test_say);
    picks(NULL, NULL);
    r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
    CHECK(r == 0 && g_ipick == 1 && g_said == 0 && civ64_cfg_get(&g_cfg, "dos_data") == NULL,
          "locate dos: cancelled, nothing recorded or said (%d)", r);
    if (g_dos == NULL) {
        printf("SKIP: build\\dosdata\\CIV.EXE absent: Locate DOS files... choice cases not run\n");
        civ64_locate_set_ui(NULL, NULL);
        return;
    }
    path(win, g_w.exe_dir, "civ.exe");          /* the Windows civ.exe (the data of this start) */
    put(win, g_exe, g_exe_n);
    path(p, g_root, "dosfiles");
    dos_copy(p, -1, -1);                       /* extension DV: all the files, not CIV.EXE alone */
    path(dos, g_root, "dosfiles\\Civ.Exe");
    (void)civ64_cfg_set(&g_cfg, "dos_ask", L"never");
    (void)civ64_cfg_set(&g_cfg, "scale_mode", L"fit");
    (void)civ64_cfg_save(&g_cfg);
    picks(win, dos);
    r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
    CHECK(r == 0 && g_ipick == 1 && g_said == 1 && g_said_first[0] != '\0' &&
              strstr(g_said_first, "copied") == NULL,
          "locate dos: a Windows civ.exe refused with one message (%s); the pick ends, no new dialog (GAMEDATA-61 "
          "fix) (%d)",
          g_said_first, r);
    picks(dos, NULL);
    r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
    CHECK(r == 1 && g_ipick == 1 && g_said == 1 &&
              strcmp(g_said_last, "The DOS files were copied into the GameData folder as Civ-DOS.zip. The DOS "
                                  "graphics become available the next time civ64 starts.") == 0,
          "locate dos: CIV.EXE copied into GameData (%d)", r);
    civ64_cfg_load(&c, g_w.user_root);
    CHECK(civ64_cfg_get(&c, "dos_data") == NULL && civ64_cfg_get(&c, "dos_ask") == NULL &&
              civ64_cfg_get(&c, "scale_mode") != NULL && wcscmp(civ64_cfg_get(&c, "scale_mode"), L"fit") == 0,
          "locate dos: civ64.cfg saved without a DOS location (GAMEDATA-61), dos_ask=never removed, other keys kept");
    r = locate(NULL, NULL, &f, err);
    CHECK(r == 0 && f.dos_src == CIV64_SRC_ZIP && f.dos_zip != NULL,
          "locate dos: the next start finds GameData\\Civ-DOS.zip: %d %s", r, err);
    civ64_found_free(&f);
    /* a later "not now" (dos_ask other than never) is kept */
    (void)civ64_cfg_set(&g_cfg, "dos_ask", L"later");
    picks(dos, NULL);
    r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
    CHECK(r == 1 && g_said == 1 && civ64_cfg_get(&g_cfg, "dos_ask") != NULL &&
              wcscmp(civ64_cfg_get(&g_cfg, "dos_ask"), L"later") == 0,
          "locate dos: only dos_ask=never is removed (%d)", r);
    {
        /* extension DV: Locate refuses a copy whose CIV.EXE is right and another file is not, naming the file, and
         * asks again (before: recorded, then refused again at the next start); a remembered copy that changed
         * since is skipped at the start */
        wchar_t bad[CIV64_PATH];
        path(p, g_root, "dosbad");
        dos_copy(p, PDOS_F_KING00_PIC, -1);
        path(bad, g_root, "dosbad\\Civ.Exe");
        (void)civ64_cfg_unset(&g_cfg, "dos_data");
        picks(bad, NULL);
        r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
        CHECK(r == 0 && g_ipick == 1 && g_said == 1 && strstr(g_said_first, "KING00.PIC") != NULL &&
                  strstr(g_said_first, "dosbad") != NULL && civ64_cfg_get(&g_cfg, "dos_data") == NULL,
              "locate dos: CIV.EXE right and KING00.PIC changed: refused naming it once, the pick ends, nothing "
              "recorded (%d, %s)",
              r, g_said_first);
        picks(dos, NULL);
        r = civ64_locate_dos_choose(&g_w, &g_cfg, NULL);
        v = civ64_cfg_get(&g_cfg, "dos_data");
        CHECK(r == 1 && g_said == 1 && v == NULL && strstr(g_said_last, "already holds") != NULL,
              "locate dos: the right copy again: GameData's archive used again (%d)", r);
        /* Options' DOS card (civ64_locate_options_choose): Cancel ends at once; a refused file is said once and the
         * pick ends (GAMEDATA-61 fix; the user's report "Can not exit with cancel ..., asks over and over") */
        picks(NULL, dos);
        r = civ64_locate_options_choose(1, &g_w, &g_cfg, NULL);
        CHECK(r == 0 && g_ipick == 1 && g_said == 0, "options dos: Cancel ends the pick at once, nothing said (%d)", r);
        picks(bad, dos);
        r = civ64_locate_options_choose(1, &g_w, &g_cfg, NULL);
        CHECK(r == 0 && g_ipick == 1 && g_said == 1 && strstr(g_said_first, "KING00.PIC") != NULL,
              "options dos: a refused copy said once, the pick ends (%d, %s)", r, g_said_first);
        picks(dos, NULL);
        r = civ64_locate_options_choose(1, &g_w, &g_cfg, NULL);
        CHECK(r == 1 && g_ipick == 1 && g_said == 1 && strstr(g_said_last, "Civ-DOS.zip") != NULL,
              "options dos: the right copy accepted on the first pick (%d, %s)", r, g_said_last);
        path(p, g_w.exe_dir, "GameData\\Civ-DOS.zip");
        DeleteFileW(p);                        /* the remembered changed copy alone */
        (void)civ64_cfg_set(&g_cfg, "dos_data", bad);
        (void)civ64_cfg_set(&g_cfg, "dos_ask", L"never");
        r = locate(NULL, NULL, &f, err);
        CHECK(r == 0 && f.dos_src == CIV64_SRC_NONE, "locate dos: a remembered changed copy is skipped: %d %s", r,
              err);
        civ64_found_free(&f);
        /* the start asks only for the Windows files (the user, 2026-11-14): without DOS files and Custom audio, and
         * with no dos_ask/music_ask, a start that may ask (not quiet) asks nothing */
        (void)civ64_cfg_unset(&g_cfg, "dos_data");
        (void)civ64_cfg_unset(&g_cfg, "dos_ask");
        (void)civ64_cfg_unset(&g_cfg, "music_ask");
        g_w.quiet = 0;
        g_w.music_arg = NULL;
        picks(dos, dos);
        r = locate(NULL, NULL, &f, err);
        g_w.quiet = 1;
        CHECK(r == 0 && f.win_src != CIV64_SRC_NONE && f.dos_src == CIV64_SRC_NONE && f.ams_src == CIV64_SRC_NONE &&
                  g_ipick == 0 && g_said == 0,
              "start: no DOS or audio question (GAMEDATA-61 fix): %d %d %d %d; %s", r, f.dos_src, g_ipick, g_said, err);
        civ64_found_free(&f);
    }
    civ64_locate_set_ui(NULL, NULL);
}

/* FORUM-63 (state63): civ64's Save States, the parts that need no game (win64/civ64_state.h): the slots' file names,
 * a slot's line for the menus, the new process's command line, the save request's steps. */
static void test_state(void)
{
    static wchar_t cmd[4096];
    wchar_t *a0[] = {L"C:\\Games\\Civ 64\\civ64.exe", L"--graphics", L"dos", L"--window", L"1280x800", L"--fullscreen",
                     L"--zoom", L"2", L"--state-load", L"3", L"--state-from", L"77", L"--multi-instance",
                     L"--scale-mode", L"integer", L"--filter", L"nearest", L"--windowless", L"1", L"--crt", L"1",
                     L"--aspect", L"4:3", L"--data", L"D:\\my \"quoted\" dir\\", L""};
    wchar_t **v;
    wchar_t line[128];
    char name[13];
    uint8_t junk[600];
    Civ64StateSave s;
    int n = 0;
    int i;
    CHECK(civ64_state_file(0, name) == 0 && strcmp(name, "STATE0.SAV") == 0 && civ64_state_file(5, name) == 0 &&
              strcmp(name, "STATE5.SAV") == 0 && civ64_state_file(6, name) == -1 && civ64_state_file(-1, name) == -1,
          "state: the slots' files STATE1..5.SAV, the save in progress STATE0.SAV");
    for (i = 0; i <= CIV64_STATE_SLOTS; i++) {
        (void)civ64_state_file(i, name);
        CHECK(hw_state_slot(name) == i, "state: the back end keeps %s in the state folder", name);
    }
    /* the command line: read back as Windows reads it */
    CHECK(civ64_state_cmdline((int)(sizeof a0 / sizeof a0[0]), a0, NULL, 0u, 2, 4242ul, cmd, 4096u) == 0,
          "state: a command line");
    v = CommandLineToArgvW(cmd, &n);
    CHECK(v != NULL && n == 21 && wcscmp(v[0], a0[0]) == 0 && wcscmp(v[1], L"--graphics") == 0 &&
              wcscmp(v[2], L"dos") == 0 && wcscmp(v[3], L"--window") == 0 && wcscmp(v[4], L"1280x800") == 0 &&
              wcscmp(v[5], L"--zoom") == 0 && wcscmp(v[7], L"--multi-instance") == 0 &&
              wcscmp(v[8], L"--windowless") == 0 && wcscmp(v[10], L"--crt") == 0 && wcscmp(v[12], L"--aspect") == 0 &&
              wcscmp(v[14], L"--data") == 0 && wcscmp(v[15], a0[24]) == 0 && v[16][0] == L'\0' &&
              wcscmp(v[17], L"--state-load") == 0 && wcscmp(v[18], L"2") == 0 && wcscmp(v[19], L"--state-from") == 0 &&
              wcscmp(v[20], L"4242") == 0,
          "state: the run's own arguments kept (blanks, quotes and a final backslash survive), --fullscreen, "
          "--scale-mode, --filter and an earlier restore's two gone, the new slot and this process last (%d): %ls",
          n, cmd);
    if (v != NULL) {
        (void)LocalFree(v);
    }
    CHECK(civ64_state_cmdline((int)(sizeof a0 / sizeof a0[0]), a0, L"X:\\other.exe",
                              CIV64_STATE_DROP_GRAPHICS | CIV64_STATE_DROP_ZOOM | CIV64_STATE_DROP_WINDOWLESS |
                                  CIV64_STATE_DROP_CRT | CIV64_STATE_DROP_ASPECT, 5, 1ul, cmd, 4096u) == 0,
          "state: a command line, the player's choices dropped");
    v = CommandLineToArgvW(cmd, &n);
    CHECK(v != NULL && n == 11 && wcscmp(v[0], L"X:\\other.exe") == 0 && wcscmp(v[1], L"--window") == 0 &&
              wcscmp(v[3], L"--multi-instance") == 0 && wcscmp(v[4], L"--data") == 0 && wcscmp(v[5], a0[24]) == 0 &&
              v[6][0] == L'\0' && wcscmp(v[7], L"--state-load") == 0 && wcscmp(v[8], L"5") == 0 &&
              wcscmp(v[10], L"1") == 0,
          "state: what the player changed in the run comes from the settings, not from the command line (%d): %ls",
          n, cmd);
    if (v != NULL) {
        (void)LocalFree(v);
    }
    CHECK(civ64_state_cmdline(2, a0, NULL, 0u, 1, 1ul, cmd, 20u) == -1 &&
              civ64_state_cmdline(2, a0, NULL, 0u, 0, 1ul, cmd, 4096u) == -1 &&
              civ64_state_cmdline(2, a0, NULL, 0u, 6, 1ul, cmd, 4096u) == -1,
          "state: a line too long, a slot out of range: refused");
    /* a slot's line */
    memset(junk, 'x', sizeof junk);
    wcscpy(line, L"?");
    CHECK(civ64_state_describe(junk, sizeof junk, 2026, 11, 16, 21, 5, line, 128u) == 0 && line[0] == L'\0' &&
              civ64_state_describe(NULL, 0u, 2026, 11, 16, 21, 5, line, 128u) == 0,
          "state: bytes that are no saved game have no line");
    {
        /* a saved game of the project's references, when the tree has it (not a part of the port) */
        wchar_t p[CIV64_PATH];
        wchar_t up[64] = L"";
        uint8_t *b = NULL;
        uint32_t bn = 0u;
        for (i = 0; i < 8 && b == NULL; i++) {
            (void)swprintf(p, CIV64_PATH, L"%ls\\%ls_references\\_saves\\VICTORY.SAV", g_w.exe_dir, up);
            b = slurp(p, &bn);
            wcscat(up, L"..\\");
        }
        if (b == NULL) {
            for (i = 0, up[0] = L'\0'; i < 8 && b == NULL; i++) {
                (void)swprintf(p, CIV64_PATH, L"%ls_references\\_saves\\VICTORY.SAV", up);
                b = slurp(p, &bn);
                wcscat(up, L"..\\");
            }
        }
        if (b != NULL) {
            int ok = civ64_state_describe(b, bn, 2026, 11, 16, 21, 5, line, 128u);
            CHECK(ok == 1 && wcsstr(line, L", saved 2026-11-16 21:05") != NULL && wcsstr(line, L" AD, ") != NULL &&
                      wcschr(line, L',') > line,
                  "state: a saved game's line: %ls", line);
            printf("note: state: VICTORY.SAV's line: %ls\n", line);
            CHECK(civ64_state_describe(b, bn / 2u, 2026, 11, 16, 21, 5, line, 128u) == 0 || line[0] != L'\0',
                  "state: half a saved game: no line, or a whole one");
            free(b);
        } else {
            printf("note: state: no _references\\_saves\\VICTORY.SAV found: a saved game's line not exercised\n");
        }
    }
    /* the save request */
    memset(&s, 0, sizeof s);
    CHECK(civ64_state_save_chooser(&s, 5u) == -1 && s.stage == CIV64_STATE_IDLE,
          "state: no request: the game's Save Game chooser is the player's own");
    CHECK(civ64_state_save_ask(&s, 0, 10u) == 0 && civ64_state_save_ask(&s, 6, 10u) == 0 &&
              civ64_state_save_ask(&s, 3, 10u) == 1 && s.stage == CIV64_STATE_ASKED && s.slot == 3 &&
              civ64_state_save_ask(&s, 4, 11u) == 0 && s.slot == 3,
          "state: a request taken, a second one meanwhile refused");
    CHECK(civ64_state_save_chooser(&s, 12u) == -1, "state: before the keys are sent a chooser is the player's own");
    s.stage = CIV64_STATE_SENT;
    s.at = 100u;
    CHECK(civ64_state_save_tick(&s, 100u + CIV64_STATE_SENT_MS - 1u) == 0 && civ64_state_save_chooser(&s, 200u) == 1 &&
              s.stage == CIV64_STATE_WRITING && s.at == 200u,
          "state: the chooser in time is the request's");
    CHECK(civ64_state_save_tick(&s, 200u + CIV64_STATE_WRITE_MS - 1u) == 0 &&
              civ64_state_save_tick(&s, 200u + CIV64_STATE_WRITE_MS) == 2 && s.stage == CIV64_STATE_IDLE,
          "state: no complete file in time: reported once, the request over");
    (void)civ64_state_save_ask(&s, 1, 1000u);
    s.stage = CIV64_STATE_SENT;
    CHECK(civ64_state_save_tick(&s, 1000u + CIV64_STATE_SENT_MS) == 1 && s.stage == CIV64_STATE_LATE &&
              civ64_state_save_tick(&s, 1000u + CIV64_STATE_SENT_MS + 10u) == 0,
          "state: no chooser in time: reported once");
    CHECK(civ64_state_save_chooser(&s, 5000u) == 0 && s.stage == CIV64_STATE_IDLE &&
              civ64_state_save_chooser(&s, 5001u) == -1,
          "state: that request's chooser coming late is cancelled, once; the next one is the player's own");
    (void)civ64_state_save_ask(&s, 1, 10000u);
    s.stage = CIV64_STATE_SENT;
    (void)civ64_state_save_tick(&s, 10000u + CIV64_STATE_SENT_MS);
    CHECK(s.stage == CIV64_STATE_LATE && civ64_state_save_ask(&s, 2, 14000u) == 1 && s.slot == 2,
          "state: a new request is taken after a refused one");
    s.stage = CIV64_STATE_LATE;
    s.at = 0u;
    CHECK(civ64_state_save_tick(&s, CIV64_STATE_LATE_MS) == 0 && s.stage == CIV64_STATE_IDLE,
          "state: a refused request is forgotten after a minute");
}

int main(int argc, char **argv)
{
    wchar_t gd[CIV64_PATH];
    wchar_t p[CIV64_PATH];
    wchar_t *slash;
    if (argc < 3) {
        printf("usage: w32_test_locate <gamedata> <outdir>\n");
        return 2;
    }
    wide(argv[1], gd, CIV64_PATH);
    wide(argv[2], p, CIV64_PATH);
    swprintf(g_root, CIV64_PATH, L"%ls\\locate", p);
    swprintf(g_w.exe_dir, CIV64_PATH, L"%ls\\exe", g_root);
    swprintf(g_w.user_root, CIV64_PATH, L"%ls\\user", g_root);
    g_w.quiet = 1;
    path(p, gd, "civ.exe");
    g_exe = slurp(p, &g_exe_n);
    if (g_exe == NULL || g_exe_n != 832512u) {
        printf("FAIL: %s\\civ.exe missing\n", argv[1]);
        return 1;
    }
    slash = wcsrchr(gd, L'\\');
    if (wcsrchr(gd, L'/') > slash) {
        slash = wcsrchr(gd, L'/');             /* a path given with '/' separators */
    }
    if (slash != NULL) {
        int i;
        *slash = L'\0';
        for (i = 0; i < PDOS_F_COUNT; i++) {   /* extension DV: every req file, else no DOS cases */
            char rel[32];
            if (pdos_pins[i].use != PDOS_USE_REQ) {
                continue;
            }
            snprintf(rel, sizeof rel, "dosdata\\%s", pdos_pins[i].name);
            path(p, gd, rel);
            g_dosf[i] = slurp(p, &g_dosf_n[i]);
            if (g_dosf[i] == NULL || g_dosf_n[i] != pdos_pins[i].size) {
                g_dos = NULL;
                break;
            }
            if (i == PDOS_F_CIV_EXE) {
                g_dos = g_dosf[i];
                g_dos_n = g_dosf_n[i];
            }
        }
    }
    test_cfg();
    test_windows();
    test_saves();                              /* the user's direction of 2026-10-29: Save, GameData */
    test_dos();
    test_locate_dos();
    test_ams();                                /* extension AMS */
    test_state();                              /* FORUM-63 (state63): the Save States */
    rmtree(g_root);
    free(g_exe);
    {
        int i;
        for (i = 0; i < PDOS_F_COUNT; i++) {
            free(g_dosf[i]);                   /* g_dos among them */
        }
    }
    printf("%s test_locate: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
