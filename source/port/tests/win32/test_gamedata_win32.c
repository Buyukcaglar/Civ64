/*
 * test_gamedata_win32.c - Win32-headless test of GAMEDATA-61 (the user's direction of 2026-11-14: "All the gamedata
 * (dos, amiga etc.) including mods shall be copied over to GameData folder and used from there within the App";
 * win64/civ64_locate.h civ64_data_import; docs/gamedata-record.md section GAMEDATA-61).
 *
 * Under <outdir>\gamedata61 (a program folder exe with its GameData; nothing is written elsewhere, the sources are only
 * read), for each edition: a folder -> its one archive in GameData (the loader's names at the root, stored); the same
 * files again (a file of the folder, a ZIP elsewhere) -> the archive used again, unchanged; the archive itself -> used
 * in place; other files -> the archive replaced after its check; a source the checks refuse -> nothing changed; a
 * missing path refused; never a partial file left.  The sources: the Windows files of <gamedata> (build\gamedata),
 * the DOS files of build\dosdata, synthetic WAV files (Custom audio), and, opt-in (skipped when absent), the Amiga and
 * Atari ST folders of _references, build\pc98data\Civ-PC98.zip and the SNES cartridge image of _references.
 *
 * Usage: w32_test_gamedata_win32 <gamedata> <outdir>
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "../../platform/w16/sha256.h"
#include "../../platform/win32/host_win32.h"
#include "../../res/zip.h"
#include "../../win64/civ64_cfg.h"
#include "../../win64/civ64_locate.h"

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

static Civ64Where g_w;
static wchar_t g_root[CIV64_PATH];
static wchar_t g_gd[CIV64_PATH];               /* exe\GameData */
static wchar_t g_refs[CIV64_PATH];             /* ...\Civ1RE\_references */
static wchar_t g_build[CIV64_PATH];            /* ...\port\build */
static wchar_t g_win[CIV64_PATH];              /* <gamedata>: the Windows files (civ64_locate's --data here) */

static void dir(const wchar_t *a, const wchar_t *b, wchar_t out[CIV64_PATH])
{
    swprintf(out, CIV64_PATH, L"%ls\\%ls", a, b);
    (void)CreateDirectoryW(out, NULL);
}

static void join(wchar_t out[CIV64_PATH], const wchar_t *a, const wchar_t *b)
{
    swprintf(out, CIV64_PATH, L"%ls\\%ls", a, b);
}

static uint8_t *slurp(const wchar_t *p, uint32_t *n)
{
    HANDLE h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER s;
    DWORD got = 0;
    uint8_t *d;
    *n = 0u;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    if (!GetFileSizeEx(h, &s) || s.QuadPart > 0x7FFFFFFF) {
        CloseHandle(h);
        return NULL;
    }
    d = (uint8_t *)malloc((size_t)s.QuadPart + 1u);
    if (d != NULL && s.QuadPart > 0) (void)ReadFile(h, d, (DWORD)s.QuadPart, &got, NULL);
    CloseHandle(h);
    *n = got;
    return d;
}

static void put(const wchar_t *p, const void *b, uint32_t n)
{
    HANDLE h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0;
    if (h != INVALID_HANDLE_VALUE) {
        if (n > 0u) (void)WriteFile(h, b, n, &w, NULL);
        CloseHandle(h);
    }
}

/* the files of dir deleted (not its folders) */
static void empty_dir(const wchar_t *d)
{
    wchar_t p[CIV64_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    join(p, d, L"*");
    h = FindFirstFileW(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            join(p, d, fd.cFileName);
            (void)DeleteFileW(p);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static int exists(const wchar_t *p)
{
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

/* the SHA-256 of a file (hex), "" when it cannot be read */
static void file_sha(const wchar_t *p, char hex[65])
{
    uint32_t n;
    uint8_t *d = slurp(p, &n);
    hex[0] = '\0';
    if (d != NULL) sha256_hex(d, n, hex);
    free(d);
}

static int no_partial(void)
{
    wchar_t p[CIV64_PATH];
    join(p, g_gd, L"civ64-import-partial.zip");
    return !exists(p);
}

/* the archive's entries: their count, each at the root (no '/' unless allowed), stored; name present (or NULL) */
static int archive_has(const wchar_t *zipp, const char *name, uint32_t *count, int *stored_root)
{
    uint32_t n, i;
    uint8_t *d = slurp(zipp, &n);
    ZipArchive z;
    char zerr[600];
    int found = 0;
    *count = 0u;
    *stored_root = 0;
    if (d == NULL || zip_open(&z, d, n, zerr, sizeof zerr) != 0) {
        free(d);
        return 0;
    }
    *count = z.count;
    *stored_root = 1;
    for (i = 0u; i < z.count; i++) {
        if (z.entries[i].method != 0u || z.entries[i].is_dir) *stored_root = 0;
        if (name != NULL && _stricmp(z.entries[i].name, name) == 0) found = 1;
    }
    zip_close(&z);
    free(d);
    return name == NULL || found;
}

/* the entries of the ZIP zipp written as files under the folder out (made), '/' folders made too */
static int unzip_to(const wchar_t *zipp, const wchar_t *out)
{
    uint32_t n, i;
    uint8_t *d = slurp(zipp, &n);
    ZipArchive z;
    char zerr[600];
    int ok = 1;
    if (d == NULL || zip_open(&z, d, n, zerr, sizeof zerr) != 0) {
        free(d);
        return 0;
    }
    (void)CreateDirectoryW(out, NULL);
    for (i = 0u; i < z.count && ok; i++) {
        wchar_t p[CIV64_PATH], wn[300];
        uint8_t *b;
        size_t k;
        if (z.entries[i].is_dir) continue;
        MultiByteToWideChar(CP_UTF8, 0, z.entries[i].name, -1, wn, 300);
        for (k = 0u; wn[k]; k++) {
            if (wn[k] == L'/') {
                wn[k] = 0;
                join(p, out, wn);
                (void)CreateDirectoryW(p, NULL);
                wn[k] = L'\\';
            }
        }
        join(p, out, wn);
        b = (uint8_t *)malloc(z.entries[i].usize + 1u);
        ok = b != NULL && zip_extract(&z, i, b, zerr, sizeof zerr) == 0;
        if (ok) put(p, b, z.entries[i].usize);
        free(b);
    }
    zip_close(&z);
    free(d);
    return ok;
}

static int imp(int ed, const wchar_t *path, wchar_t out[CIV64_PATH], int *copied, char *err)
{
    err[0] = '\0';
    *copied = -1;
    return civ64_data_import(&g_w, ed, path, out, copied, err, 1024u);
}

/* the common cases of one edition: src (a folder, a file or a ZIP) -> the archive; again -> used again; the archive
 * copied out -> used again; the archive itself -> in place.  want: an entry the archive must hold. */
static void common(int ed, const wchar_t *src, const char *want, uint32_t min_count)
{
    const char *zip = civ64_edition_zip(ed);
    wchar_t out[CIV64_PATH], first[CIV64_PATH], expect[CIV64_PATH], wz[64], copy[CIV64_PATH];
    char err[1024], sha[65], sha2[65];
    uint32_t count = 0u;
    int copied, stored_root, r;
    MultiByteToWideChar(CP_ACP, 0, zip, -1, wz, 64);
    join(expect, g_gd, wz);
    empty_dir(g_gd);
    r = imp(ed, src, out, &copied, err);
    CHECK(r == 0 && copied == 1 && _wcsicmp(out, expect) == 0, "%s: the source -> GameData\\%s (%d %d %ls; %s)", zip,
          zip, r, copied, out, err);
    CHECK(archive_has(expect, want, &count, &stored_root) && count >= min_count && stored_root,
          "%s: %u stored entries at the root, %s among them", zip, count, want);
    CHECK(no_partial(), "%s: no partial file left", zip);
    wcscpy(first, out);
    file_sha(first, sha);
    /* the same files again: the archive used again, unchanged */
    r = imp(ed, src, out, &copied, err);
    file_sha(first, sha2);
    CHECK(r == 0 && copied == 0 && wcscmp(out, first) == 0 && strcmp(sha, sha2) == 0,
          "%s: the same source again: the archive used again (%d %d; %s)", zip, r, copied, err);
    /* a ZIP of the same files elsewhere (the archive copied out): used again */
    join(copy, g_root, L"copy.zip");
    (void)CopyFileW(first, copy, FALSE);
    r = imp(ed, copy, out, &copied, err);
    CHECK(r == 0 && copied == 0 && wcscmp(out, first) == 0, "%s: a ZIP of the same files: used again (%d %d; %s)", zip,
          r, copied, err);
    /* the archive itself: used in place */
    r = imp(ed, first, out, &copied, err);
    CHECK(r == 0 && copied == 0 && wcscmp(out, first) == 0, "%s: the archive itself: in place (%d %d; %s)", zip, r,
          copied, err);
    CHECK(no_partial(), "%s: still no partial file", zip);
    (void)DeleteFileW(copy);
}

static void test_windows(const wchar_t *gamedata)
{
    wchar_t p[CIV64_PATH], out[CIV64_PATH], few[CIV64_PATH], bad[CIV64_PATH], archive[CIV64_PATH];
    char err[1024], sha[65], sha2[65];
    uint32_t count, n;
    int copied, stored_root, r;
    uint8_t *b;
    common(CIV64_ED_WINDOWS, gamedata, "civ.exe", 30u);
    join(archive, g_gd, L"Civ-Windows.zip");
    CHECK(archive_has(archive, "civfonts.fon", &count, &stored_root) && count == 30u &&
              !archive_has(archive, "s_nuke.wav", &count, &stored_root) &&
              !archive_has(archive, "civ.prf", &count, &stored_root) &&
              !archive_has(archive, "setup.exe", &count, &stored_root),
          "Windows: the 30 files of gen/gamedata.py (no s_nuke.wav, civ.prf, setup.exe)");
    /* the folder's civ.exe: its folder, the same files */
    join(p, gamedata, L"civ.exe");
    r = imp(CIV64_ED_WINDOWS, p, out, &copied, err);
    CHECK(r == 0 && copied == 0, "Windows: civ.exe of the folder: the archive used again (%d %d; %s)", r, copied, err);
    /* the loader finds it: civ64_locate step 2 */
    {
        Civ64Cfg cfg;
        Civ64Found f;
        memset(&cfg, 0, sizeof cfg);
        memset(&f, 0, sizeof f);
        r = civ64_locate(NULL, L"none", &g_w, &cfg, &f, err, sizeof err);
        CHECK(r == 0 && f.win_src == CIV64_SRC_ZIP && f.win_zip != NULL && wcscmp(f.win_from, archive) == 0,
              "Windows: civ64_locate reads GameData\\Civ-Windows.zip (%d; %s)", r, err);
        civ64_found_free(&f);
    }
    /* other files (civ.exe alone): the archive replaced after its check */
    dir(g_root, L"few", few);
    b = slurp(p, &n);
    join(p, few, L"CIV.EXE");
    put(p, b, n);
    r = imp(CIV64_ED_WINDOWS, few, out, &copied, err);
    CHECK(r == 0 && copied == 1 && archive_has(archive, NULL, &count, &stored_root) && count == 1u,
          "Windows: other files: the archive replaced (%d %d %u; %s)", r, copied, count, err);
    /* a refused source (civ.exe one byte changed): nothing changed */
    file_sha(archive, sha);
    dir(g_root, L"bad", bad);
    b[n - 1u] ^= 1u;
    join(p, bad, L"civ.exe");
    put(p, b, n);
    free(b);
    r = imp(CIV64_ED_WINDOWS, bad, out, &copied, err);
    file_sha(archive, sha2);
    CHECK(r == -1 && strstr(err, "pinned") != NULL && strcmp(sha, sha2) == 0 && no_partial(),
          "Windows: a different civ.exe refused, the archive unchanged (%d; %s)", r, err);
    /* back to the whole folder: replaced again */
    r = imp(CIV64_ED_WINDOWS, gamedata, out, &copied, err);
    CHECK(r == 0 && copied == 1 && archive_has(archive, NULL, &count, &stored_root) && count == 30u,
          "Windows: the whole folder again: replaced (%d %d %u; %s)", r, copied, count, err);
    /* missing */
    join(p, g_root, L"missing");
    r = imp(CIV64_ED_WINDOWS, p, out, &copied, err);
    CHECK(r == -1 && strstr(err, "cannot be found") != NULL && copied == 0 && no_partial(),
          "Windows: a missing source refused (%d; %s)", r, err);
}

static void test_dos(void)
{
    wchar_t src[CIV64_PATH], p[CIV64_PATH], out[CIV64_PATH], archive[CIV64_PATH];
    char err[1024];
    int copied, r;
    join(src, g_build, L"dosdata");
    join(p, src, L"CIV.EXE");
    if (!exists(p)) {
        printf("SKIP: build\\dosdata absent: the DOS cases not run\n");
        return;
    }
    common(CIV64_ED_DOS, src, "CIV.EXE", 150u);
    join(archive, g_gd, L"Civ-DOS.zip");
    r = imp(CIV64_ED_DOS, p, out, &copied, err);
    CHECK(r == 0 && copied == 0, "DOS: CIV.EXE of the folder: the archive used again (%d %d; %s)", r, copied, err);
    {
        Civ64Cfg cfg;
        Civ64Found f;
        memset(&cfg, 0, sizeof cfg);
        memset(&f, 0, sizeof f);
        r = civ64_locate(g_win, NULL, &g_w, &cfg, &f, err, sizeof err);
        CHECK(r == 0 && f.dos_src == CIV64_SRC_ZIP && f.dos_zip != NULL && wcscmp(f.dos_from, archive) == 0,
              "DOS: civ64_locate reads GameData\\Civ-DOS.zip, every pin checked (%d; %s)", r, err);
        civ64_found_free(&f);
    }
    /* the Windows files are not the DOS version */
    r = imp(CIV64_ED_DOS, g_w.exe_dir, out, &copied, err);
    CHECK(r == -1 && no_partial(), "DOS: a folder without CIV.EXE refused (%d; %s)", r, err);
}

/* a RIFF WAVE file of n sample bytes (value v) */
static uint32_t wav(uint8_t *b, uint32_t n, uint8_t v)
{
    static const uint8_t head[36] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0,
                                     0,   0,   1,   0,   1, 0, 0x11, 0x2B, 0, 0, 0x11, 0x2B, 0, 0, 1, 0, 8, 0};
    uint32_t t = 36u + 8u + n - 8u;
    memcpy(b, head, 36);
    b[4] = (uint8_t)t; b[5] = (uint8_t)(t >> 8); b[6] = 0; b[7] = 0;
    memcpy(b + 36, "data", 4);
    b[40] = (uint8_t)n; b[41] = (uint8_t)(n >> 8); b[42] = 0; b[43] = 0;
    memset(b + 44, v, n);
    return 44u + n;
}

static void test_music(void)
{
    wchar_t src[CIV64_PATH], p[CIV64_PATH], out[CIV64_PATH], archive[CIV64_PATH];
    uint8_t b[200];
    uint32_t n, count;
    char err[1024];
    int copied, stored_root, r;
    dir(g_root, L"sounds", src);
    empty_dir(src);                            /* a run before left its sounds */
    n = wav(b, 100u, 1u);
    join(p, src, L"ALEX.WAV");
    put(p, b, n);
    n = wav(b, 120u, 2u);
    join(p, src, L"cannon.wav");
    put(p, b, n);
    join(p, src, L"mao.wav");
    put(p, "not a wave", 10u);                 /* not a WAV: left out */
    join(p, src, L"other.wav");
    put(p, b, n);                              /* not a sound name: left out */
    common(CIV64_ED_MUSIC, src, "alex.wav", 2u);
    join(archive, g_gd, L"CustomMusicSfx.zip");
    CHECK(archive_has(archive, NULL, &count, &stored_root) && count == 2u &&
              !archive_has(archive, "mao.wav", &count, &stored_root),
          "Custom audio: the two valid sound files only");
    /* a WAV file of the folder: the folder, the same files */
    join(p, src, L"ALEX.WAV");
    r = imp(CIV64_ED_MUSIC, p, out, &copied, err);
    CHECK(r == 0 && copied == 0, "Custom audio: a WAV of the folder: used again (%d %d; %s)", r, copied, err);
    /* one more sound: replaced */
    n = wav(b, 80u, 3u);
    join(p, src, L"opening.wav");
    put(p, b, n);
    r = imp(CIV64_ED_MUSIC, src, out, &copied, err);
    CHECK(r == 0 && copied == 1 && archive_has(archive, "opening.wav", &count, &stored_root) && count == 3u,
          "Custom audio: another sound: the archive replaced (%d %d %u; %s)", r, copied, count, err);
    /* the loader: GameData's archive, three sounds */
    {
        Civ64Cfg cfg;
        Civ64Found f;
        memset(&cfg, 0, sizeof cfg);
        memset(&f, 0, sizeof f);
        g_w.music_arg = NULL;
        r = civ64_locate(g_win, L"none", &g_w, &cfg, &f, err, sizeof err);
        g_w.music_arg = L"none";
        CHECK(r == 0 && f.ams_src == CIV64_SRC_ZIP && f.ams_count == 3, "Custom audio: civ64_locate reads it (%d %d; %s)",
              r, f.ams_count, err);
        civ64_found_free(&f);
    }
    /* a folder without a valid sound: refused, the archive unchanged */
    {
        wchar_t none[CIV64_PATH];
        char sha[65], sha2[65];
        file_sha(archive, sha);
        dir(g_root, L"nosounds", none);
        join(p, none, L"mao.wav");
        put(p, "RIFF", 4u);
        r = imp(CIV64_ED_MUSIC, none, out, &copied, err);
        file_sha(archive, sha2);
        CHECK(r == -1 && strcmp(sha, sha2) == 0 && no_partial(), "Custom audio: no valid sound refused (%d; %s)", r,
              err);
    }
}

static void test_amiga_atari(void)
{
    wchar_t src[CIV64_PATH], p[CIV64_PATH], out[CIV64_PATH];
    char err[1024];
    int copied, r;
    join(src, g_refs, L"amiga\\data");
    join(p, src, L"game");
    if (exists(p)) {
        common(CIV64_ED_AMIGA, src, "fonts/civ/1", 150u);
        r = imp(CIV64_ED_AMIGA, p, out, &copied, err);
        CHECK(r == 0 && copied == 0, "Amiga: the game file: its folder, used again (%d %d; %s)", r, copied, err);
    } else {
        printf("SKIP: _references\\amiga\\data absent: the Amiga cases not run\n");
    }
    join(src, g_refs, L"atarist\\data");
    join(p, src, L"GAME.PRG");
    if (exists(p)) {
        common(CIV64_ED_ATARI, src, "game.prg", 100u);
        r = imp(CIV64_ED_ATARI, p, out, &copied, err);
        CHECK(r == 0 && copied == 0, "Atari ST: GAME.PRG: its folder, used again (%d %d; %s)", r, copied, err);
        /* the Amiga files are not the Atari ST edition's */
        join(p, g_refs, L"amiga\\data");
        r = imp(CIV64_ED_ATARI, p, out, &copied, err);
        CHECK(r == -1 && no_partial(), "Atari ST: the Amiga folder refused (%d; %s)", r, err);
    } else {
        printf("SKIP: _references\\atarist\\data absent: the Atari ST cases not run\n");
    }
}

static void test_pc98_snes(void)
{
    wchar_t src[CIV64_PATH], p[CIV64_PATH], out[CIV64_PATH], folder[CIV64_PATH];
    char err[1024];
    int copied, r;
    join(src, g_build, L"pc98data\\Civ-PC98.zip");
    if (exists(src)) {
        common(CIV64_ED_PC98, src, "YSOUND.CVL", 2u);
        /* the same files as a folder: used again */
        join(folder, g_root, L"pc98files");
        CHECK(unzip_to(src, folder), "PC-98: the ZIP's files written to a folder");
        r = imp(CIV64_ED_PC98, folder, out, &copied, err);
        CHECK(r == 0 && copied == 0, "PC-98: the same files as a folder: used again (%d %d; %s)", r, copied, err);
        join(p, folder, L"YSOUND.CVL");
        (void)DeleteFileW(p);
        r = imp(CIV64_ED_PC98, folder, out, &copied, err);
        CHECK(r == -1 && strstr(err, "YSOUND.CVL") != NULL && no_partial(),
              "PC-98: without YSOUND.CVL refused (%d; %s)", r, err);
    } else {
        printf("SKIP: build\\pc98data\\Civ-PC98.zip absent: the PC-98 cases not run\n");
    }
    join(src, g_refs, L"snes\\Sid Meier's Civilization (USA).sfc");
    if (exists(src)) {
        common(CIV64_ED_SNES, src, "civilization.sfc", 1u);
        join(p, g_refs, L"snes");
        r = imp(CIV64_ED_SNES, p, out, &copied, err);
        CHECK(r == 0 && copied == 0, "SNES: the image's folder: used again (%d %d; %s)", r, copied, err);
        join(p, g_build, L"snesdata\\Civ-SNES.zip");
        if (exists(p)) {
            r = imp(CIV64_ED_SNES, p, out, &copied, err);
            CHECK(r == 0 && copied == 0, "SNES: build\\snesdata\\Civ-SNES.zip: the same image, used again (%d %d; %s)",
                  r, copied, err);
        }
        r = imp(CIV64_ED_SNES, g_win, out, &copied, err);
        CHECK(r == -1 && strstr(err, "SNES") != NULL && no_partial(),
              "SNES: a folder without the image refused (%d; %s)", r, err);
    } else {
        printf("SKIP: _references\\snes absent: the SNES cases not run\n");
    }
}

/* GAMEDATA-61 fix round (the user's report of 2026-11-14: "latest build does not accept my previously used
 * Civ-Amiga.zip"): each archive gen/gamedata.py packaged (deflated, the user's own; build\gamedata-packaged) as the
 * player's pick: accepted at once, used again, and, put in GameData under its name, used in place unchanged */
static void test_packaged(void)
{
    static const struct { int ed; const char *want; uint32_t min; } eds[] = {
        {CIV64_ED_WINDOWS, "civ.exe", 30u}, {CIV64_ED_DOS, "CIV.EXE", 150u}, {CIV64_ED_AMIGA, "game", 150u},
        {CIV64_ED_ATARI, "game.prg", 100u}, {CIV64_ED_PC98, "YSOUND.CVL", 2u}, {CIV64_ED_SNES, "civilization.sfc", 1u},
        {CIV64_ED_MUSIC, "opening.wav", 1u}};
    wchar_t pk[CIV64_PATH], src[CIV64_PATH], out[CIV64_PATH], wz[64], archive[CIV64_PATH];
    char err[1024], sha[65], sha2[65];
    uint32_t count = 0u;
    int i, copied, stored_root, r;
    join(pk, g_build, L"gamedata-packaged");
    for (i = 0; i < (int)(sizeof eds / sizeof eds[0]); i++) {
        const char *zip = civ64_edition_zip(eds[i].ed);
        MultiByteToWideChar(CP_ACP, 0, zip, -1, wz, 64);
        join(src, pk, wz);
        if (!exists(src)) {
            printf("SKIP: build\\gamedata-packaged\\%s absent\n", zip);
            continue;
        }
        join(archive, g_gd, wz);
        empty_dir(g_gd);
        r = imp(eds[i].ed, src, out, &copied, err);
        CHECK(r == 0 && copied == 1 && _wcsicmp(out, archive) == 0 &&
                  archive_has(archive, eds[i].want, &count, &stored_root) && count >= eds[i].min,
              "packaged %s as the pick: accepted and copied (%d %d %u; %s)", zip, r, copied, count, err);
        r = imp(eds[i].ed, src, out, &copied, err);
        CHECK(r == 0 && copied == 0, "packaged %s picked again: used again (%d %d; %s)", zip, r, copied, err);
        /* the packaged archive itself in GameData (as the user's builds ship it): used in place, unchanged */
        empty_dir(g_gd);
        (void)CopyFileW(src, archive, FALSE);
        file_sha(archive, sha);
        r = imp(eds[i].ed, archive, out, &copied, err);
        file_sha(archive, sha2);
        CHECK(r == 0 && copied == 0 && strcmp(sha, sha2) == 0 && no_partial(),
              "packaged %s in GameData: used in place, unchanged (%d %d; %s)", zip, r, copied, err);
    }
}

int main(int argc, char **argv)
{
    wchar_t out[CIV64_PATH], gamedata[CIV64_PATH], full[CIV64_PATH], *slash;
    if (argc < 3) {
        printf("usage: w32_test_gamedata_win32 <gamedata> <outdir>\n");
        return 2;
    }
    hw_set_quiet(1);
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, gamedata, CIV64_PATH);
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, out, CIV64_PATH);
    (void)GetFullPathNameW(gamedata, CIV64_PATH, full, NULL);
    wcscpy(gamedata, full);
    wcscpy(g_win, gamedata);
    wcscpy(g_build, gamedata);                 /* <gamedata> is build\gamedata */
    slash = wcsrchr(g_build, L'\\');
    if (slash != NULL) *slash = 0;
    swprintf(g_refs, CIV64_PATH, L"%ls\\..\\..\\..\\_references", g_build);
    (void)GetFullPathNameW(g_refs, CIV64_PATH, full, NULL);
    wcscpy(g_refs, full);
    dir(out, L"gamedata61", g_root);
    memset(&g_w, 0, sizeof g_w);
    dir(g_root, L"exe", g_w.exe_dir);
    g_w.quiet = 1;
    g_w.music_arg = L"none";
    join(g_gd, g_w.exe_dir, L"GameData");
    test_windows(gamedata);
    test_dos();
    test_music();
    test_amiga_atari();
    test_pc98_snes();
    test_packaged();
    printf("%s test_gamedata_win32: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
