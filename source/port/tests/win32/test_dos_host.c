/*
 * test_dos_host.c - Win32-headless test of the DOS read service of extension phase D2 (host.h
 * host_dos_read / host_dos_where over platform/win32: hw_set_dos_source; design
 * docs/verify/ext-d1-draft-E.md E.3.2, E.3.5, E.13.3) and of the data-directory rule
 * civ64_dos_dir_ok (win64/civ64_locate.h, E.3.3, decision E.18-1).  Since 2026-10-29 also the
 * data drive over a read-only source and a save folder (hw_set_datadir / hw_set_datazip /
 * hw_set_savedir; docs/gamedata-record.md): test_data_source.
 *
 * The folder source is the DOS copy build\dosdata (only read; its CIV.EXE is compared with a
 * direct read, and its size and last-write time are checked unchanged); the ZIP sources are built
 * here in memory from hand-written bytes; the folders of the directory and data-directory cases are
 * made under <outdir>\doshost.  Nothing is written outside <outdir>.
 *
 * Usage: w32_test_dos_host <gamedata> <outdir>
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/w16/host.h"
#include "../../platform/win32/host_win32.h"
#include "../../res/zip.h"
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

static void wide(const char *s, wchar_t *out, size_t n)
{
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)n) == 0) {
        out[0] = L'\0';
    }
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xFFFFu);
    put16(p + 2, v >> 16);
}

/* ---- a stored ZIP in memory ------------------------------------------------------------------ */
typedef struct ZipB {
    uint8_t buf[8192];
    uint32_t n;
    uint8_t cd[4096];
    uint32_t cdn, count;
} ZipB;

static void zb_entry(ZipB *z, const char *name, const void *data, uint32_t size)
{
    uint32_t nl = (uint32_t)strlen(name), crc = zip_crc32(0u, (const uint8_t *)data, size), off = z->n;
    uint8_t *p = z->buf + z->n;
    memset(p, 0, 30u);
    put32(p, 0x04034B50u);
    put16(p + 4, 20u);
    put16(p + 12, 0x21u);
    put32(p + 14, crc);
    put32(p + 18, size);
    put32(p + 22, size);
    put16(p + 26, nl);
    memcpy(p + 30, name, nl);
    if (size > 0u) {
        memcpy(p + 30 + nl, data, size);
    }
    z->n += 30u + nl + size;
    p = z->cd + z->cdn;
    memset(p, 0, 46u);
    put32(p, 0x02014B50u);
    put16(p + 4, 20u);
    put16(p + 6, 20u);
    put16(p + 14, 0x21u);
    put32(p + 16, crc);
    put32(p + 20, size);
    put32(p + 24, size);
    put16(p + 28, nl);
    put32(p + 42, off);
    memcpy(p + 46, name, nl);
    z->cdn += 46u + nl;
    z->count++;
}

static void zb_finish(ZipB *z)
{
    uint32_t off = z->n;
    uint8_t *p;
    memcpy(z->buf + z->n, z->cd, z->cdn);
    z->n += z->cdn;
    p = z->buf + z->n;
    memset(p, 0, 22u);
    put32(p, 0x06054B50u);
    put16(p + 8, z->count);
    put16(p + 10, z->count);
    put32(p + 12, z->cdn);
    put32(p + 16, off);
    z->n += 22u;
}

/* ---- cases ----------------------------------------------------------------------------------- */
static void test_folder(const wchar_t *dos)
{
    static uint8_t a[400000], b[400000];
    char where[MAX_PATH * 2];
    wchar_t p[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA before, after;
    HANDLE h;
    DWORD got = 0u;
    uint32_t size;
    int r;
    swprintf(p, MAX_PATH, L"%ls\\CIV.EXE", dos);
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &before)) {
        CHECK(0, "build\\dosdata\\CIV.EXE is missing");
        return;
    }
    size = before.nFileSizeLow;
    h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(h != INVALID_HANDLE_VALUE && size <= sizeof a && ReadFile(h, a, size, &got, NULL) &&
              got == size,
          "direct read of CIV.EXE");
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
    }
    CHECK(hw_set_dos_source(dos, NULL, 0u) == 0, "a folder source");
    WideCharToMultiByte(1252, 0, dos, -1, where, (int)sizeof where, NULL, NULL);
    CHECK(strcmp(host_dos_where(), where) == 0, "host_dos_where: %s", host_dos_where());
    r = host_dos_read("CIV.EXE", b, size);
    CHECK(r == HOST_DOS_OK && memcmp(a, b, size) == 0, "CIV.EXE read: %d", r);
    memset(b, 0, size);
    r = host_dos_read("civ.exe", b, size);
    CHECK(r == HOST_DOS_OK && memcmp(a, b, size) == 0, "civ.exe (ASCII case ignored): %d", r);
    r = host_dos_read("Civ.Exe", b, size);
    CHECK(r == HOST_DOS_OK, "Civ.Exe: %d", r);
    CHECK(host_dos_read("CIV.EXE", b, size - 1u) == HOST_DOS_SIZE, "a size one short: HOST_DOS_SIZE");
    CHECK(host_dos_read("CIV.EXE", b, size + 1u) == HOST_DOS_SIZE, "a size one long: HOST_DOS_SIZE");
    CHECK(host_dos_read("NOSUCH.PIC", b, 4u) == HOST_DOS_MISSING, "an absent file: HOST_DOS_MISSING");
    {
        static const char *const bad[] = {"",          "..\\CIV.EXE", "../CIV.EXE", "dosdata\\CIV.EXE",
                                          "x/CIV.EXE", "C:CIV.EXE",   "CIV",        ".EXE",
                                          "CIV.",      "CIV.EXEX",    "CIVILIZAT.EXE",
                                          "CIV..EXE",  "CIV.E.E",     "CIV EXE",    "*.EXE",
                                          "CIV?.EXE",  "CON"};
        size_t i;
        for (i = 0u; i < sizeof bad / sizeof bad[0]; i++) {
            r = host_dos_read(bad[i], b, size);
            if (strcmp(bad[i], "CON") == 0) {
                CHECK(r == HOST_DOS_MISSING, "the device name CON: %d", r);
            } else {
                CHECK(r == HOST_DOS_MISSING, "the name \"%s\" refused: %d", bad[i], r);
            }
        }
        CHECK(host_dos_read(NULL, b, size) == HOST_DOS_MISSING, "a NULL name refused");
    }
    CHECK(GetFileAttributesExW(p, GetFileExInfoStandard, &after) &&
              after.nFileSizeLow == before.nFileSizeLow &&
              CompareFileTime(&after.ftLastWriteTime, &before.ftLastWriteTime) == 0 &&
              after.dwFileAttributes == before.dwFileAttributes,
          "CIV.EXE unchanged (size, last write, attributes)");
    printf("folder source: reads, ASCII case, sizes, refused names; the file unchanged\n");
}

static void test_directory_named_like_a_file(const wchar_t *out)
{
    wchar_t d[MAX_PATH], sub[MAX_PATH], f[MAX_PATH];
    uint8_t b[8];
    HANDLE h;
    DWORD put = 0u;
    swprintf(d, MAX_PATH, L"%ls\\doshost\\folder", out);
    swprintf(sub, MAX_PATH, L"%ls\\CIV.EXE", d);
    swprintf(f, MAX_PATH, L"%ls\\fonts.cv", d);
    CreateDirectoryW(d, NULL);
    CreateDirectoryW(sub, NULL);
    h = CreateFileW(f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, "abc", 3u, &put, NULL);
        CloseHandle(h);
    }
    CHECK(hw_set_dos_source(d, NULL, 0u) == 0, "the test folder as a source");
    CHECK(host_dos_read("CIV.EXE", b, 3u) == HOST_DOS_MISSING, "a folder named CIV.EXE counts as missing");
    CHECK(host_dos_read("FONTS.CV", b, 3u) == HOST_DOS_OK && memcmp(b, "abc", 3u) == 0,
          "fonts.cv read as FONTS.CV");
    CHECK(host_dos_read("FONTS.CV", b, 0u) == HOST_DOS_SIZE, "size 0 against 3: HOST_DOS_SIZE");
    (void)hw_set_dos_source(NULL, NULL, 0u);
    DeleteFileW(f);
    RemoveDirectoryW(sub);
    RemoveDirectoryW(d);
    printf("directory named like a file: missing\n");
}

static void test_zip(void)
{
    static ZipB z;
    static const char exe[] = "MZ synthetic", font[] = "font bytes", other[] = "other";
    uint8_t b[64];
    int r;
    memset(&z, 0, sizeof z);
    zb_entry(&z, "Other/", NULL, 0u);
    zb_entry(&z, "Other/note.txt", other, 5u);
    zb_entry(&z, "Civ Dos/", NULL, 0u);
    zb_entry(&z, "Civ Dos/civ.exe", exe, (uint32_t)sizeof exe - 1u);
    zb_entry(&z, "Civ Dos/FONTS.CV", font, (uint32_t)sizeof font - 1u);
    zb_entry(&z, "Civ Dos/KING.TXT/", NULL, 0u);
    zb_finish(&z);
    CHECK(hw_set_dos_source(L"C:\\test\\CivDos.zip", z.buf, z.n) == 0, "a ZIP source");
    CHECK(strcmp(host_dos_where(), "C:\\test\\CivDos.zip") == 0, "host_dos_where: %s", host_dos_where());
    r = host_dos_read("CIV.EXE", b, (uint32_t)sizeof exe - 1u);
    CHECK(r == HOST_DOS_OK && memcmp(b, exe, sizeof exe - 1u) == 0, "civ.exe from the ZIP: %d", r);
    r = host_dos_read("fonts.cv", b, (uint32_t)sizeof font - 1u);
    CHECK(r == HOST_DOS_OK && memcmp(b, font, sizeof font - 1u) == 0, "fonts.cv from the ZIP: %d", r);
    CHECK(host_dos_read("FONTS.CV", b, 3u) == HOST_DOS_SIZE, "a ZIP size mismatch: HOST_DOS_SIZE");
    CHECK(host_dos_read("NOTE.TXT", b, 5u) == HOST_DOS_MISSING, "a file of another folder: missing");
    CHECK(host_dos_read("KING.TXT", b, 0u) == HOST_DOS_MISSING, "a ZIP folder entry: missing");
    CHECK(host_dos_read("MGRAPHIC.EXE", b, 4u) == HOST_DOS_MISSING, "an absent entry: missing");
    CHECK(host_dos_read("..\\CIV.EXE", b, 4u) == HOST_DOS_MISSING, "a path refused");
    memset(&z, 0, sizeof z);
    zb_entry(&z, "CivDos/CIV_UNP.EXE", exe, (uint32_t)sizeof exe - 1u);
    zb_entry(&z, "CivDos/FONTS.CV", font, (uint32_t)sizeof font - 1u);
    zb_finish(&z);
    CHECK(hw_set_dos_source(L"C:\\test\\CivDos.zip", z.buf, z.n) == 0, "a ZIP with CIV_UNP.EXE only");
    CHECK(host_dos_read("CIV_UNP.EXE", b, (uint32_t)sizeof exe - 1u) == HOST_DOS_OK &&
              host_dos_read("CIV.EXE", b, (uint32_t)sizeof exe - 1u) == HOST_DOS_MISSING,
          "CIV_UNP.EXE's folder is the source");
    memset(&z, 0, sizeof z);
    zb_entry(&z, "CivDos/FONTS.CV", font, (uint32_t)sizeof font - 1u);
    zb_finish(&z);
    CHECK(hw_set_dos_source(L"C:\\test\\CivDos.zip", z.buf, z.n) == -1 &&
              host_dos_read("FONTS.CV", b, (uint32_t)sizeof font - 1u) == HOST_DOS_NONE &&
              host_dos_where()[0] == '\0',
          "a ZIP without civ.exe: no source");
    memset(&z, 0, sizeof z);
    zb_entry(&z, "A/civ.exe", exe, (uint32_t)sizeof exe - 1u);
    zb_entry(&z, "B/CIV.EXE", exe, (uint32_t)sizeof exe - 1u);
    zb_finish(&z);
    CHECK(hw_set_dos_source(L"C:\\test\\CivDos.zip", z.buf, z.n) == -1, "a ZIP with two civ.exe: no source");
    memcpy(b, "PK not a zip", 12u);
    CHECK(hw_set_dos_source(L"C:\\test\\CivDos.zip", b, 12u) == -1, "bytes that are no ZIP: no source");
    CHECK(hw_set_dos_source(NULL, NULL, 0u) == 0, "no source: 0");
    CHECK(host_dos_read("CIV.EXE", b, 4u) == HOST_DOS_NONE && host_dos_where()[0] == '\0',
          "without a source: HOST_DOS_NONE and an empty where");
    CHECK(hw_set_dos_source(L"", NULL, 0u) == 0 && host_dos_read("CIV.EXE", b, 4u) == HOST_DOS_NONE,
          "an empty source: none");
    printf("ZIP source: the folder of civ.exe (or CIV_UNP.EXE), ASCII case, sizes, folders, refusals\n");
}

static void test_data_dir_rule(const wchar_t *out)
{
    wchar_t data[MAX_PATH], inside[MAX_PATH], slash[MAX_PATH], upper[MAX_PATH], gone[MAX_PATH];
    char err[600];
    size_t i;
    swprintf(data, MAX_PATH, L"%ls\\doshost\\Data", out);
    swprintf(inside, MAX_PATH, L"%ls\\CivDos", data);
    swprintf(slash, MAX_PATH, L"%ls\\", data);
    swprintf(gone, MAX_PATH, L"%ls\\doshost\\NoSuchFolder", out);
    wcscpy(upper, data);
    for (i = 0u; upper[i] != L'\0'; i++) {
        if (upper[i] >= L'a' && upper[i] <= L'z') {
            upper[i] = (wchar_t)(upper[i] - 32);
        }
    }
    CreateDirectoryW(data, NULL);
    CreateDirectoryW(inside, NULL);
    err[0] = '\0';
    CHECK(civ64_dos_dir_ok(data, data, err, sizeof err) == -1 && strstr(err, "data directory") != NULL,
          "the data directory itself refused: %s", err);
    err[0] = '\0';
    CHECK(civ64_dos_dir_ok(slash, data, err, sizeof err) == -1, "with a trailing separator refused");
    CHECK(civ64_dos_dir_ok(upper, data, err, sizeof err) == -1, "in other case refused");
    err[0] = '\0';
    CHECK(civ64_dos_dir_ok(inside, data, err, sizeof err) == 0 && err[0] == '\0',
          "a DOS folder inside the data directory accepted (E.18-1)");
    CHECK(civ64_dos_dir_ok(data, inside, err, sizeof err) == 0, "the data directory inside the DOS folder");
    CHECK(civ64_dos_dir_ok(gone, data, err, sizeof err) == 0, "a folder that cannot be opened: no match");
    RemoveDirectoryW(inside);
    RemoveDirectoryW(data);
    printf("data-directory rule: equal refused (separator, case), inside accepted\n");
}

/* ---- the game's files: a ZIP or folder source below the save folder (the user's direction of 2026-10-29;
 * host_win32.h hw_set_datazip, hw_set_savedir) ------------------------------------------------------------- */
/* name of dir, a file: its text (at most cap - 1 bytes, NUL-terminated) and 1, or 0 */
static int disk_text(const wchar_t *dir, const char *name, char *buf, uint32_t cap)
{
    wchar_t p[MAX_PATH];
    wchar_t w[64];
    HANDLE h;
    DWORD got = 0u;
    wide(name, w, 64);
    swprintf(p, MAX_PATH, L"%ls\\%ls", dir, w);
    h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    (void)ReadFile(h, buf, cap - 1u, &got, NULL);
    CloseHandle(h);
    buf[got] = '\0';
    return 1;
}

static void disk_put(const wchar_t *dir, const char *name, const char *text)
{
    wchar_t p[MAX_PATH];
    wchar_t w[64];
    HANDLE h;
    DWORD put = 0u;
    wide(name, w, 64);
    swprintf(p, MAX_PATH, L"%ls\\%ls", dir, w);
    h = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        (void)WriteFile(h, text, (DWORD)strlen(text), &put, NULL);
        CloseHandle(h);
    }
}

/* the game's file name read whole through host_file_open: its text and its length, or -1 */
static int game_text(const char *name, char *buf, uint32_t cap)
{
    int fid = host_file_open(name, HOST_OPEN_READ, 0, 0);
    int32_t n;
    if (fid < 0) {
        return -1;
    }
    n = host_file_read(fid, buf, cap - 1u);
    (void)host_file_close(fid);
    buf[n > 0 ? n : 0] = '\0';
    return n;
}

/* name among the first n names */
static int listed_has(char (*names)[13], int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (strcmp(names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static void test_data_source(const wchar_t *host)
{
    static ZipB z;
    wchar_t save[MAX_PATH];
    wchar_t src[MAX_PATH];
    wchar_t p[MAX_PATH];
    char names[16][13];
    HostDataFile l[8];
    char buf[64];
    uint8_t b[64];
    uint32_t size = 0u;
    int fid;
    int n;
    swprintf(save, MAX_PATH, L"%ls\\save", host);
    swprintf(src, MAX_PATH, L"%ls\\source", host);
    CreateDirectoryW(save, NULL);
    CreateDirectoryW(src, NULL);
    memset(&z, 0, sizeof z);
    zb_entry(&z, "README.TXT", "outside", 7u);
    zb_entry(&z, "CivWin/civ.exe", "MZ", 2u);
    zb_entry(&z, "CivWin/CIVDATA0.RSC", "resource", 8u);
    zb_entry(&z, "CivWin/OLD.SAV", "old save", 8u);
    zb_entry(&z, "CivWin/Sub/X.DAT", "x", 1u);
    zb_entry(&z, "CivWin/Long name.txt", "long", 4u);
    zb_finish(&z);
    CHECK(hw_set_datazip(z.buf, 12u) == -1 && hw_set_datazip(z.buf, z.n) == 0 && hw_set_savedir(save) == 0,
          "source: bytes that are no ZIP refused; a ZIP source and a save folder");

    /* reads: the ZIP's files in civ.exe's folder, read only, nothing written */
    CHECK(host_file_exists("civdata0.rsc") && host_file_exists("SUB\\x.dat") && host_file_exists("CIV.EXE") &&
              !host_file_exists("README.TXT") && !host_file_exists("NONE.DAT"),
          "source: the ZIP's files exist (ASCII case ignored); entries outside civ.exe's folder do not");
    fid = host_file_open("CIVDATA0.RSC", HOST_OPEN_READ, 0, 0);
    CHECK(fid >= 0 && host_file_size(fid) == 8 && host_file_read(fid, buf, 64u) == 8 && memcmp(buf, "resource", 8u) == 0,
          "source: a ZIP entry read through a file id");
    CHECK(host_file_seek(fid, 2, 0) == 2 && host_file_read(fid, buf, 3u) == 3 && memcmp(buf, "sou", 3u) == 0 &&
              host_file_seek(fid, -2, 2) == 6 && host_file_seek(fid, 1, 1) == 7 && host_file_seek(fid, -9, 1) == -1 &&
              host_file_read(fid, buf, 64u) == 1 && host_file_read(fid, buf, 64u) == 0,
          "source: seek and read in a ZIP entry");
    CHECK(host_file_write(fid, "X", 1u) == -1 && host_file_truncate(fid) == -1 && host_file_close(fid) == 0 &&
              host_file_close(fid) == -1,
          "source: a ZIP entry takes no writes; closed once");
    swprintf(p, MAX_PATH, L"%ls\\CIVDATA0.RSC", save);
    CHECK(GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES, "source: reading copies nothing into the save folder");
    CHECK(host_data_read("civdata0.rsc", b, 64u, &size) == HOST_DATA_OK && size == 8u && memcmp(b, "resource", 8u) == 0 &&
              host_data_read("CIVDATA0.RSC", NULL, 0u, &size) == HOST_DATA_SIZE && size == 8u &&
              host_data_read("README.TXT", b, 64u, &size) == HOST_DATA_MISSING,
          "source: host_data_read from the ZIP");
    n = host_data_list("SAV", l, 8);
    CHECK(n == 1 && strcmp(l[0].name, "OLD.SAV") == 0 && l[0].mtime != 0u, "source: host_data_list of the ZIP: %d", n);

    /* writes: the save folder; a file only the source holds is copied there first */
    fid = host_file_open("OLD.SAV", HOST_OPEN_RW, 0, 0);
    CHECK(fid >= 0 && host_file_seek(fid, 0, 2) == 8 && host_file_write(fid, "+", 1u) == 1 && host_file_close(fid) == 0,
          "save: a ZIP file opened for writing");
    CHECK(disk_text(save, "OLD.SAV", buf, 64u) && strcmp(buf, "old save+") == 0 && game_text("OLD.SAV", buf, 64u) == 9,
          "save: copied into the save folder before the write; read back from there");
    fid = host_file_open("NEW.SAV", HOST_OPEN_WRITE, 1, 1);
    CHECK(fid >= 0 && host_file_write(fid, "new", 3u) == 3 && host_file_close(fid) == 0 &&
              disk_text(save, "NEW.SAV", buf, 64u) && strcmp(buf, "new") == 0,
          "save: a new file is made in the save folder");
    fid = host_file_open("Sub\\X.DAT", HOST_OPEN_WRITE, 0, 1);
    CHECK(fid >= 0 && host_file_size(fid) == 0 && host_file_close(fid) == 0 && disk_text(save, "Sub\\X.DAT", buf, 64u) &&
              buf[0] == '\0',
          "save: a ZIP file in a folder emptied: an empty file in the same folder of the save folder");
    fid = host_file_open("Sub\\Y.DAT", HOST_OPEN_WRITE, 1, 1);
    CHECK(fid >= 0 && host_file_close(fid) == 0, "save: a new file in a folder the source has");
    CHECK(host_file_open("NODIR\\Y.DAT", HOST_OPEN_WRITE, 1, 1) == -1, "save: a new file in a folder none has: -1");
    n = host_dir_list("", "*.SAV", names, 16);
    CHECK(n == 2 && listed_has(names, n, "OLD.SAV") && listed_has(names, n, "NEW.SAV"),
          "list: *.SAV, each name once (%d)", n);
    n = host_dir_list("", "*.*", names, 16);
    CHECK(n == 4 && listed_has(names, n, "CIV.EXE") && listed_has(names, n, "CIVDATA0.RSC") &&
              !listed_has(names, n, "LONG NAME.TXT") && !listed_has(names, n, "README.TXT"),
          "list: *.*, the union; a ZIP name that is not 8.3 left out (%d)", n);
    n = host_dir_list("SUB", "?.DAT", names, 16);
    CHECK(n == 2 && listed_has(names, n, "X.DAT") && listed_has(names, n, "Y.DAT"), "list: a folder, ? (%d)", n);
    n = host_data_list("SAV", l, 8);
    CHECK(n == 2, "list: host_data_list, each name once (%d)", n);
    CHECK(host_file_delete("CIVDATA0.RSC") == -1 && host_file_exists("CIVDATA0.RSC"),
          "delete: a file only the source holds stays (-1)");
    CHECK(host_file_delete("OLD.SAV") == 0 && host_file_exists("OLD.SAV") && game_text("OLD.SAV", buf, 64u) == 8,
          "delete: the save folder's copy; the source's file shows again");

    /* without a save folder a ZIP source takes no writes */
    CHECK(hw_set_savedir(NULL) == 0 && host_file_open("W.SAV", HOST_OPEN_WRITE, 1, 1) == -1 &&
              host_file_open("OLD.SAV", HOST_OPEN_RW, 0, 0) == -1 && game_text("OLD.SAV", buf, 64u) == 8,
          "no save folder: a ZIP source is read only");

    /* a folder source below the save folder: never written */
    disk_put(src, "GAME.TXT", "game");
    CHECK(hw_set_datadir(src) == 0 && hw_set_savedir(save) == 0, "a folder source and the save folder");
    CHECK(!host_file_exists("CIVDATA0.RSC") && host_file_exists("game.txt") && host_file_exists("NEW.SAV"),
          "folder source: the ZIP replaced; the folder's and the save folder's files");
    fid = host_file_open("GAME.TXT", HOST_OPEN_RW, 0, 0);
    CHECK(fid >= 0 && host_file_write(fid, "G", 1u) == 1 && host_file_close(fid) == 0 &&
              disk_text(save, "GAME.TXT", buf, 64u) && strcmp(buf, "Game") == 0 && disk_text(src, "GAME.TXT", buf, 64u) &&
              strcmp(buf, "game") == 0,
          "folder source: copied into the save folder, the source unchanged");
    n = host_dir_list("", "*.TXT", names, 16);
    CHECK(n == 1 && strcmp(names[0], "GAME.TXT") == 0, "folder source: listed once (%d)", n);
    (void)host_file_delete("GAME.TXT");
    (void)host_file_delete("NEW.SAV");
    (void)host_file_delete("Sub\\X.DAT");
    (void)host_file_delete("Sub\\Y.DAT");
    swprintf(p, MAX_PATH, L"%ls\\Sub", save);
    RemoveDirectoryW(p);
    swprintf(p, MAX_PATH, L"%ls\\GAME.TXT", src);
    DeleteFileW(p);
    RemoveDirectoryW(save);
    RemoveDirectoryW(src);
    CHECK(hw_set_savedir(NULL) == 0 && hw_set_datadir(NULL) == 0 && !host_file_exists("GAME.TXT"), "source: none again");
}

int main(int argc, char **argv)
{
    wchar_t gamedata[MAX_PATH], dos[MAX_PATH], out[MAX_PATH], host[MAX_PATH], tmp[MAX_PATH];
    if (argc < 3) {
        printf("usage: w32_test_dos_host <gamedata> <outdir>\n");
        return 2;
    }
    wide(argv[1], gamedata, MAX_PATH);
    wide(argv[2], tmp, MAX_PATH);
    if (GetFullPathNameW(tmp, MAX_PATH, out, NULL) == 0u) {
        wcscpy(out, tmp);
    }
    swprintf(tmp, MAX_PATH, L"%ls\\..\\dosdata", gamedata);
    if (GetFullPathNameW(tmp, MAX_PATH, dos, NULL) == 0u) {
        wcscpy(dos, tmp);
    }
    swprintf(host, MAX_PATH, L"%ls\\doshost", out);
    CreateDirectoryW(out, NULL);
    CreateDirectoryW(host, NULL);
    CHECK(host_dos_read("CIV.EXE", NULL, 0u) == HOST_DOS_NONE && host_dos_where()[0] == '\0',
          "no source before hw_set_dos_source");
    test_folder(dos);
    test_directory_named_like_a_file(out);
    test_zip();
    test_data_dir_rule(out);
    test_data_source(host);
    (void)hw_set_dos_source(NULL, NULL, 0u);
    RemoveDirectoryW(host);
    printf("%s test_dos_host: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
