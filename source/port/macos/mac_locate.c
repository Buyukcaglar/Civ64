/*
 * mac_locate.c - where the macOS civ64 finds the game's files (mac_locate.h; the twin of win64/civ64_locate.c, whose
 * GAMEDATA-61 logic of 1.3 is ported here with UTF-8 POSIX paths).
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../platform/macos/host_macos.h"
#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/w16_int.h"
#include "../present/dos/pdos_audio.h"        /* GAMEDATA-61: the PC-98 YSOUND.CVL pin */
#include "../present/dos/pdos_p98st.h"        /* GAMEDATA-61: the PC-98 files' pins */
#include "../present/dos/pdos_registry.h"
#include "../present/gmod.h"
#include "../present/gmodlist.h"
#include "../present/pamiga_assets.h"         /* GAMEDATA-61: the Amiga files' check */
#include "../present/pamiga_registry.h"
#include "../present/pamiga_tunes.h"
#include "../present/patari.h"                /* GAMEDATA-61: the Atari ST files' check */
#include "../present/patari_registry.h"
#include "../present/pmod.h"
#include "../present/psnes_audio.h"           /* GAMEDATA-61: the SNES cartridge pin */
#include "../res/zip.h"
#include "../res/zipf.h"
#include "mac_locate.h"

#define MAX_ZIP_FILE (768u * 1024u * 1024u)
#define MAX_EXE_FILE (4u * 1024u * 1024u)
#define MAX_WAV_FILE (64u * 1024u * 1024u)

/* the Mac 1.2.5 names next to the application, looked for only to copy them into GameData once (GAMEDATA-61) */
static const char *const g_win_zips[] = {"civwin.zip", "civ-win.zip", "civ_win.zip"};
static const char *const g_dos_zips[] = {"civdos.zip", "civ-dos.zip", "civ_dos.zip"};

static MacPickFn g_pick_fn;            /* tests (mac_locate_set_ui); NULL: NSOpenPanel */
static MacSayFn g_say_fn;              /* tests; NULL: NSAlert */

/* ---- messages ------------------------------------------------------------------------------------------------- */
static int failp(char *err, size_t n, const char *fmt, const char *path, const char *detail)
{
    if (detail != NULL) {
        snprintf(err, n, fmt, path != NULL ? path : "", detail);
    } else {
        snprintf(err, n, fmt, path != NULL ? path : "");
    }
    return -1;
}

static void say(const char *text, unsigned icon)
{
    if (g_say_fn != NULL) {
        g_say_fn(text);
        return;
    }
    (void)hm_message_box(text, HOST_CAPTION, HM_MB_OK | icon);
}

static int pick(const char *title, int kind, char out[MAC_PATH])
{
    if (g_pick_fn != NULL) {
        return g_pick_fn(title, kind, out);
    }
    return hm_pick(title, kind, out, MAC_PATH);
}

void mac_locate_set_ui(MacPickFn pick_fn, MacSayFn say_fn)
{
    g_pick_fn = pick_fn;
    g_say_fn = say_fn;
}

/* ---- paths ---------------------------------------------------------------------------------------------------- */
int mac_exe_dir(char out[MAC_PATH])
{
    char exe[PATH_MAX];
    char real[PATH_MAX];
    uint32_t sz = (uint32_t)sizeof exe;
    char *p;
    if (_NSGetExecutablePath(exe, &sz) != 0 || realpath(exe, real) == NULL) {
        return -1;
    }
    /* .../Civ64.app/Contents/MacOS/civ64: the folder holding Civ64.app */
    p = strstr(real, ".app/Contents/MacOS/");
    if (p != NULL) {
        p += 4;                                 /* after ".app" */
        *p = '\0';
    }
    p = strrchr(real, '/');
    if (p == NULL || (size_t)(p - real) >= MAC_PATH) {
        return -1;
    }
    if (p == real) {
        p++;                                    /* "/" */
    }
    *p = '\0';
    strcpy(out, real);
    return 0;
}

static int join(char out[MAC_PATH], const char *a, const char *b)
{
    size_t la = strlen(a);
    size_t lb = strlen(b);
    while (la > 1u && a[la - 1u] == '/') {
        la--;
    }
    if (la + 1u + lb + 1u > MAC_PATH) {
        return -1;
    }
    memmove(out, a, la);
    out[la] = '/';
    memmove(out + la + 1u, b, lb + 1u);
    return 0;
}

static int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int is_file(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static int ends_ci(const char *s, const char *tail)
{
    size_t a = strlen(s);
    size_t b = strlen(tail);
    return a >= b && strcasecmp(s + a - b, tail) == 0;
}

static const char *base_of(const char *p)
{
    const char *s = strrchr(p, '/');
    return s != NULL ? s + 1 : p;
}

/* the entry of dir named `name` ignoring ASCII case, a folder (want_dir) or a file: 1 and its path in out; of
 * several (a case-sensitive volume), the byte-wise smallest name; 0 when there is none (hm_find_name's rule, kept
 * here so that the lookup has no window-system dependency) */
static int find_name(const char *dir, const char *name, int want_dir, char out[MAC_PATH])
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char best[NAME_MAX + 1];
    int found = 0;
    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        char p[MAC_PATH];
        struct stat st;
        if (strcasecmp(e->d_name, name) != 0 || join(p, dir, e->d_name) != 0 || stat(p, &st) != 0 ||
            (want_dir ? !S_ISDIR(st.st_mode) : !S_ISREG(st.st_mode))) {
            continue;
        }
        if (!found || strcmp(e->d_name, best) < 0) {
            snprintf(best, sizeof best, "%s", e->d_name);
            found = 1;
        }
    }
    closedir(d);
    return found && join(out, dir, best) == 0;
}

/* a relative name ('/' separated) below dir, each part found ignoring ASCII case: 1 with the file's path */
static int find_rel(const char *dir, const char *rel, char out[MAC_PATH])
{
    char at[MAC_PATH];
    char part[MAC_PATH];
    const char *p = rel;
    if (strlen(dir) >= MAC_PATH) {
        return 0;
    }
    strcpy(at, dir);
    for (;;) {
        const char *s = strchr(p, '/');
        size_t k = s != NULL ? (size_t)(s - p) : strlen(p);
        if (k == 0u || k >= sizeof part) {
            return 0;
        }
        memcpy(part, p, k);
        part[k] = '\0';
        if (strcmp(part, "..") == 0 || strcmp(part, ".") == 0 || !find_name(at, part, s != NULL, out)) {
            return 0;
        }
        if (s == NULL) {
            return 1;
        }
        strcpy(at, out);
        p = s + 1;
    }
}

static int full_path(const char *p, char out[MAC_PATH])
{
    char r[PATH_MAX];
    if (realpath(p, r) == NULL || strlen(r) >= MAC_PATH) {
        return -1;
    }
    strcpy(out, r);
    return 0;
}

/* 1 when a and b are the same existing file or folder (their real paths, ASCII case ignored as on Windows) */
static int same_path(const char *a, const char *b)
{
    char x[MAC_PATH], y[MAC_PATH];
    return full_path(a, x) == 0 && full_path(b, y) == 0 && strcasecmp(x, y) == 0;
}

/* the folder of a file's path into out (the root stays "/"): 0, or -1 */
static int parent_of(const char *p, char out[MAC_PATH])
{
    char *s;
    if (full_path(p, out) != 0 || (s = strrchr(out, '/')) == NULL) {
        return -1;
    }
    *(s == out ? s + 1 : s) = '\0';
    return 0;
}

/* civ64_locate.c hw_refused_dir: the original installation (a path ending in /original/CIVWIN) */
static int refused_dir(const char *dir)
{
    static const char tail[] = "/original/civwin";
    char buf[MAC_PATH];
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

static int read_file(const char *p, uint32_t max, uint8_t **data, uint32_t *size)
{
    FILE *f;
    long s;
    uint8_t *buf;
    *data = NULL;
    *size = 0u;
    f = fopen(p, "rb");
    if (f == NULL) {
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (s = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    if ((unsigned long)s > max) {
        fclose(f);
        return -2;
    }
    buf = (uint8_t *)malloc((size_t)s + 1u);
    if (buf == NULL || (s > 0 && fread(buf, 1u, (size_t)s, f) != (size_t)s)) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    *data = buf;
    *size = (uint32_t)s;
    return 0;
}

static int write_file(const char *p, const uint8_t *d, uint32_t n)
{
    FILE *f = fopen(p, "wb");
    int ok;
    if (f == NULL) {
        return -1;
    }
    ok = n == 0u || fwrite(d, 1u, n, f) == n;
    ok = fclose(f) == 0 && ok;
    return ok ? 0 : -1;
}

static int make_dirs(const char *root, const char *rel)
{
    char p[MAC_PATH];
    size_t i;
    for (i = 0u; rel[i] != '\0'; i++) {
        if (rel[i] == '/') {
            char part[MAC_PATH];
            memcpy(part, rel, i);
            part[i] = '\0';
            if (join(p, root, part) != 0 || (mkdir(p, 0755) != 0 && errno != EEXIST)) {
                return -1;
            }
        }
    }
    return 0;
}

/* removes dir and what it holds; a symbolic link is removed itself, never followed */
static void remove_tree(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (d != NULL) {
        while ((e = readdir(d)) != NULL) {
            char p[MAC_PATH];
            struct stat st;
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0 || join(p, dir, e->d_name) != 0 ||
                lstat(p, &st) != 0) {
                continue;
            }
            if (S_ISDIR(st.st_mode)) {
                remove_tree(p);
            } else {
                (void)unlink(p);
            }
        }
        closedir(d);
    }
    (void)rmdir(dir);
}

/* dir, created when missing, when a file can be created in it: 1, else 0 (civ64_locate.c writable_dir) */
static int writable_dir(const char *dir)
{
    char probe[MAC_PATH];
    int fd;
    if ((mkdir(dir, 0755) != 0 && errno != EEXIST) || !is_dir(dir) || join(probe, dir, "civ64-write-check.tmp") != 0) {
        return 0;
    }
    fd = open(probe, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return 0;
    }
    (void)close(fd);
    (void)unlink(probe);
    return 1;
}

/* ---- GameData (the user's direction of 2026-10-29; ~/Library/Application Support/civ64/GameData on the Mac) ------ */
int mac_gamedata_dir(const MacWhere *w, char out[MAC_PATH])
{
    return w->user_root[0] == '\0' ? -1 : join(out, w->user_root, MAC_GAMEDATA);
}

int mac_gamedata(const MacWhere *w, const char *name, char out[MAC_PATH])
{
    char dir[MAC_PATH];
    return w->user_root[0] != '\0' && find_name(w->user_root, "gamedata", 1, dir) && find_name(dir, name, 0, out);
}

/* ---- the pinned executables ------------------------------------------------------------------------------------ */
static int exe_ok(const uint8_t *d, uint32_t n, int dos)
{
    char sha[65];
    if (n != (dos ? MAC_DOS_EXE_SIZE : CIV_EXE_SIZE)) {
        return 0;
    }
    sha256_hex(d, n, sha);
    return strcmp(sha, dos ? MAC_DOS_EXE_SHA256 : CIV_EXE_SHA256) == 0;
}

/* Unit DV (a player's report of 2026-10-23; docs/ext-DV-record.md; the Windows lookup's dos_files_ok, ported): the DOS
 * version is valid only with every file the DOS asset store verifies (pdos_pins: the "req" files of
 * tests/dos-files.txt), each of its pinned size and SHA-256, the rule of pdos_assets_open.  CIV.EXE itself is checked
 * before (exe_ok).  The files of the folder dir (z NULL; names ignoring case), else of the ZIP z in the folder of its
 * CIV.EXE (the first plen characters of base); where names the folder or the ZIP.  0, or -1 with the sentence. */
static int dos_files_ok(const char *dir, const ZipArchive *z, const char *base, size_t plen, const char *where,
                        char *err, size_t n)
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
            char f[MAC_PATH];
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

static int check_dir(const char *dir, int dos, char *err, size_t n)
{
    char full[MAC_PATH];
    char exe[MAC_PATH];
    uint8_t *d;
    uint32_t s;
    int ok;
    if (full_path(dir, full) != 0 || !is_dir(full)) {
        return failp(err, n, "The folder %s does not exist.", dir, NULL);
    }
    if (!dos && refused_dir(full)) {
        return failp(err, n,
                     "The folder %s is refused: civ64 never runs in the original game directory (original/CIVWIN).",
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
                     dos ? "%s is not the DOS version civ64 knows (its size or SHA-256 differs). Version 475.05 "
                           "is required."
                         : "%s is not the pinned version (its size or SHA-256 differs).",
                     exe, NULL);
    }
    return dos ? dos_files_ok(full, NULL, NULL, 0u, full, err, n) : 0;   /* unit DV */
}

static int open_zip(const char *zip, int dos, uint8_t **zd, uint32_t *zs, ZipArchive *z, int *exe, size_t *prefix,
                    char *err, size_t n)
{
    char zerr[600];
    uint8_t *d;
    int r = read_file(zip, MAX_ZIP_FILE, zd, zs);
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
    *exe = zip_find_base(z, "civ.exe", prefix);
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
    if (z->entries[*exe].usize != (dos ? MAC_DOS_EXE_SIZE : CIV_EXE_SIZE)) {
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
                         : "The ZIP file %s does not hold the pinned civ.exe (its size or SHA-256 differs).",
                     zip, NULL);
    }
    if (dos && dos_files_ok(NULL, z, z->entries[*exe].name, *prefix, zip, err, n) != 0) {   /* unit DV */
        zip_close(z);
        free(*zd);
        *zd = NULL;
        return -1;
    }
    return 0;
}

/* GAMEDATA-61: a Windows or DOS location checked as use_path checks it (the pins), nothing extracted: a ZIP's bytes
 * into *zd (when zd is given, else freed), or the folder (a folder itself, the folder of a civ.exe) into dir (may be
 * NULL).  0, or -1 with the sentence. */
static int src_check(const char *p, int dos, uint8_t **zd, uint32_t *zs, char *dir, char *err, size_t n)
{
    char d[MAC_PATH];
    if (zd != NULL) {
        *zd = NULL;
        *zs = 0u;
    }
    if (is_dir(p)) {
        if (check_dir(p, dos, err, n) != 0) {
            return -1;
        }
        if (full_path(p, d) != 0) {
            return failp(err, n, "The folder %s cannot be used.", p, NULL);
        }
    } else if (is_file(p) && strcasecmp(base_of(p), "civ.exe") == 0) {
        if (parent_of(p, d) != 0) {
            return failp(err, n, "%s cannot be used.", p, NULL);
        }
        if (check_dir(d, dos, err, n) != 0) {
            return -1;
        }
    } else if (is_file(p) && ends_ci(p, ".zip")) {
        uint8_t *b = NULL;
        uint32_t s = 0u;
        ZipArchive z;
        int exe;
        size_t prefix;
        if (open_zip(p, dos, &b, &s, &z, &exe, &prefix, err, n) != 0) {
            return -1;
        }
        zip_close(&z);
        if (zd != NULL) {
            *zd = b;
            *zs = s;
        } else {
            free(b);
        }
        if (dir != NULL) {
            dir[0] = '\0';
        }
        return 0;
    } else {
        return failp(err, n, dos ? "%s is not a folder, CIV.EXE or a ZIP file of Civilization for DOS."
                                 : "%s is not a folder, civ.exe or a ZIP file of Civilization for Windows.",
                     p, NULL);
    }
    if (dir != NULL) {
        strcpy(dir, d);
    }
    return 0;
}

/* ---- the Windows data directory: GameData/Civ-Windows.zip extracted into <user_root>/CivWin --------------------- */
typedef struct Item {
    char rel[ZIP_MAX_NAME + 1u];        /* '/' separators */
    uint8_t *data;
    uint32_t size;
    char sha[65];
} Item;

typedef struct Manifest {
    char zip[65];
    int count;
    char (*sha)[65];
    char (*rel)[ZIP_MAX_NAME + 1u];
} Manifest;

static void manifest_free(Manifest *m)
{
    free(m->sha);
    free(m->rel);
    memset(m, 0, sizeof *m);
}

/* "zip <sha>" then "file <sha> <rel>" lines (the Windows manifest's format, with '/' separators) */
static void manifest_read(const char *p, Manifest *m)
{
    uint8_t *d;
    uint32_t s;
    uint32_t i;
    uint32_t start = 0u;
    int lines = 0;
    memset(m, 0, sizeof *m);
    if (read_file(p, 4u * 1024u * 1024u, &d, &s) != 0) {
        return;
    }
    for (i = 0u; i < s; i++) {
        lines += d[i] == '\n';
    }
    m->sha = (char(*)[65])calloc((size_t)lines + 1u, 65u);
    m->rel = (char(*)[ZIP_MAX_NAME + 1u])calloc((size_t)lines + 1u, sizeof *m->rel);
    if (m->sha == NULL || m->rel == NULL) {
        free(d);
        manifest_free(m);
        return;
    }
    d[s] = '\0';
    for (i = 0u; i <= s; i++) {
        if (i == s || d[i] == '\n') {
            char *l = (char *)d + start;
            size_t len = i - start;
            if (len > 0u && l[len - 1u] == '\r') {
                len--;
            }
            l[len] = '\0';
            if (len == 68u && memcmp(l, "zip ", 4u) == 0) {
                memcpy(m->zip, l + 4, 64u);
                m->zip[64] = '\0';
            } else if (len > 70u && memcmp(l, "file ", 5u) == 0 && l[69] == ' ' && m->count < lines + 1 &&
                       strlen(l + 70) <= ZIP_MAX_NAME) {
                strcpy(m->rel[m->count], l + 70);
                memcpy(m->sha[m->count], l + 5, 64u);
                m->sha[m->count][64] = '\0';
                m->count++;
            }
            start = i + 1u;
        }
    }
    free(d);
}

static const char *manifest_sha(const Manifest *m, const char *rel)
{
    int i;
    for (i = 0; i < m->count; i++) {
        if (strcasecmp(m->rel[i], rel) == 0) {
            return m->sha[i];
        }
    }
    return NULL;
}

static int manifest_write(const char *p, const char *zsha, const Item *items, int count)
{
    char tmp[MAC_PATH + 8];
    size_t cap = 128u + (size_t)count * (80u + ZIP_MAX_NAME + 4u);
    char *buf = (char *)malloc(cap);
    size_t used;
    int i;
    int r;
    if (buf == NULL) {
        return -1;
    }
    used = (size_t)snprintf(buf, cap, "zip %s\n", zsha);
    for (i = 0; i < count; i++) {
        used += (size_t)snprintf(buf + used, cap - used, "file %s %s\n", items[i].sha, items[i].rel);
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", p);
    r = write_file(tmp, (const uint8_t *)buf, (uint32_t)used);
    free(buf);
    if (r != 0 || rename(tmp, p) != 0) {
        (void)unlink(tmp);
        return -1;
    }
    return 0;
}

static int file_sha(const char *p, char sha[65])
{
    uint8_t *d;
    uint32_t s;
    if (read_file(p, ZIP_MAX_ENTRY_SIZE, &d, &s) != 0) {
        return -1;
    }
    sha256_hex(d, s, sha);
    free(d);
    return 0;
}

/* a ZIP entry's name as a relative path: '/' separators, no "..", no leading separator; 0 when it is not one */
static int safe_rel(const char *name, char out[ZIP_MAX_NAME + 1u])
{
    size_t i;
    size_t n = strlen(name);
    if (n == 0u || n > ZIP_MAX_NAME || name[0] == '/' || name[0] == '\\') {
        return 0;
    }
    for (i = 0u; i <= n; i++) {
        out[i] = name[i] == '\\' ? '/' : name[i];
    }
    return strstr(out, "..") == NULL;
}

/* the ZIP's files (those in the folder of its civ.exe) extracted into <user_root>/CivWin, the data directory: a
 * changed ZIP refreshes the files unchanged since the last extraction and keeps the others (saves, civ.prf) */
static int win_zip(const char *zip, const MacWhere *w, MacFound *f, char *err, size_t n)
{
    uint8_t *zd = NULL;
    uint32_t zs = 0u;
    ZipArchive z;
    int exe = -1;
    size_t prefix = 0u;
    char zsha[65];
    char zerr[600];
    Item *items = NULL;
    int count = 0;
    int i;
    int r = -1;
    char target[MAC_PATH];
    char mpath[MAC_PATH];
    Manifest m;
    memset(&m, 0, sizeof m);
    zerr[0] = '\0';
    f->win_extracted = 0;
    f->win_kept = 0;
    if (w->user_root[0] == '\0' || join(target, w->user_root, "CivWin") != 0 ||
        join(mpath, w->user_root, "CivWin.manifest") != 0) {
        return failp(err, n, "The per-user folder for the files of %s cannot be found.", zip, NULL);
    }
    if (open_zip(zip, 0, &zd, &zs, &z, &exe, &prefix, err, n) != 0) {
        return -1;
    }
    sha256_hex(zd, zs, zsha);
    items = (Item *)calloc((size_t)z.count + 1u, sizeof *items);
    if (items == NULL) {
        failp(err, n, "Out of memory reading %s.", zip, NULL);
        goto done;
    }
    for (i = 0; i < (int)z.count; i++) {
        const ZipEntry *e = &z.entries[i];
        Item *it = &items[count];
        char p[MAC_PATH];
        if (e->is_dir || strlen(e->name) <= prefix || (prefix > 0u && memcmp(e->name, z.entries[exe].name, prefix) != 0)) {
            continue;
        }
        if (!safe_rel(e->name + prefix, it->rel)) {
            failp(err, n, "The ZIP file %s holds a name that cannot be extracted (%s).", zip, e->name);
            goto done;
        }
        if (join(p, target, it->rel) != 0) {
            failp(err, n, "The ZIP file %s holds a name too long to extract (%s).", zip, e->name);
            goto done;
        }
        it->size = e->usize;
        it->data = (uint8_t *)malloc(e->usize + 1u);
        if (it->data == NULL || zip_extract(&z, (uint32_t)i, it->data, zerr, sizeof zerr) != 0) {
            failp(err, n, "The ZIP file %s cannot be used. %s", zip, zerr);
            free(it->data);
            it->data = NULL;
            goto done;
        }
        sha256_hex(it->data, it->size, it->sha);
        count++;
    }
    if (mkdir(w->user_root, 0755) != 0 && errno != EEXIST) {
        failp(err, n, "The folder %s cannot be created.", w->user_root, NULL);
        goto done;
    }
    manifest_read(mpath, &m);
    if (is_dir(target)) {
        if (strcmp(m.zip, zsha) != 0) {
            for (i = 0; i < count; i++) {
                char p[MAC_PATH];
                char tmp[MAC_PATH + 12];
                char cur[65];
                const char *old;
                (void)join(p, target, items[i].rel);
                if (!is_file(p)) {
                    if (make_dirs(target, items[i].rel) != 0 || write_file(p, items[i].data, items[i].size) != 0) {
                        failp(err, n, "%s cannot be written.", p, NULL);
                        goto done;
                    }
                    f->win_extracted++;
                    continue;
                }
                if (file_sha(p, cur) != 0) {
                    failp(err, n, "%s cannot be read.", p, NULL);
                    goto done;
                }
                if (strcmp(cur, items[i].sha) == 0) {
                    continue;
                }
                old = manifest_sha(&m, items[i].rel);
                if (old == NULL || strcmp(old, cur) != 0) {
                    f->win_kept++;             /* changed by the player (a save, civ.prf) */
                    continue;
                }
                snprintf(tmp, sizeof tmp, "%s.civ64-new", p);
                if (write_file(tmp, items[i].data, items[i].size) != 0 || rename(tmp, p) != 0) {
                    (void)unlink(tmp);
                    failp(err, n, "%s cannot be replaced.", p, NULL);
                    goto done;
                }
                f->win_extracted++;
            }
            if (manifest_write(mpath, zsha, items, count) != 0) {
                failp(err, n, "%s cannot be written.", mpath, NULL);
                goto done;
            }
        }
    } else {
        char tmpdir[MAC_PATH];
        char name[40];
        snprintf(name, sizeof name, "CivWin.tmp-%ld", (long)getpid());
        if (join(tmpdir, w->user_root, name) != 0) {
            failp(err, n, "The folder %s cannot be created.", w->user_root, NULL);
            goto done;
        }
        remove_tree(tmpdir);
        if (mkdir(tmpdir, 0755) != 0) {
            failp(err, n, "The folder %s cannot be created.", tmpdir, NULL);
            goto done;
        }
        for (i = 0; i < count; i++) {
            char p[MAC_PATH];
            if (join(p, tmpdir, items[i].rel) != 0 || make_dirs(tmpdir, items[i].rel) != 0 ||
                write_file(p, items[i].data, items[i].size) != 0) {
                remove_tree(tmpdir);
                failp(err, n, "The files of %s cannot be written.", zip, NULL);
                goto done;
            }
        }
        if (rename(tmpdir, target) != 0) {
            remove_tree(tmpdir);
            failp(err, n, "The folder %s cannot be created.", target, NULL);
            goto done;
        }
        f->win_extracted = count;
        if (manifest_write(mpath, zsha, items, count) != 0) {
            failp(err, n, "%s cannot be written.", mpath, NULL);
            goto done;
        }
    }
    strcpy(f->win_dir, target);
    snprintf(f->win_from, sizeof f->win_from, "%s", zip);
    r = 0;
done:
    if (items != NULL) {
        for (i = 0; i < count; i++) {
            free(items[i].data);
        }
        free(items);
    }
    manifest_free(&m);
    zip_close(&z);
    free(zd);
    return r;
}

/* GAMEDATA-61 (macOS migration): the saved games of an earlier Windows folder (the 1.2.5 data directory when the
 * player chose a folder) copied into the data directory `to` when absent there; nothing is moved or overwritten */
static void copy_saves(const char *from, const char *to)
{
    char dir[MAC_PATH];
    DIR *d;
    struct dirent *e;
    if (is_dir(from)) {
        if (full_path(from, dir) != 0) {
            return;
        }
    } else if (!is_file(from) || ends_ci(from, ".zip") || parent_of(from, dir) != 0) {
        return;                                /* a ZIP held no saves */
    }
    if (same_path(dir, to) || (d = opendir(dir)) == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char src[MAC_PATH], dst[MAC_PATH], there[MAC_PATH];
        uint8_t *b = NULL;
        uint32_t s = 0u;
        if (!(ends_ci(e->d_name, ".sav") || ends_ci(e->d_name, ".map") || strcasecmp(e->d_name, "civ.prf") == 0 ||
              strcasecmp(e->d_name, "famehall.civ") == 0) ||
            join(src, dir, e->d_name) != 0 || !is_file(src) || find_name(to, e->d_name, 0, there) ||
            join(dst, to, e->d_name) != 0) {
            continue;
        }
        if (read_file(src, MAX_ZIP_FILE, &b, &s) == 0) {
            (void)write_file(dst, b, s);
        }
        free(b);
    }
    closedir(d);
}

/* ---- the DOS version ------------------------------------------------------------------------------------------ */
static int dos_zip(const char *zip, MacFound *f, char *err, size_t n)
{
    uint8_t *zd = NULL;
    uint32_t zs = 0u;
    ZipArchive z;
    int exe;
    size_t prefix;
    if (open_zip(zip, 1, &zd, &zs, &z, &exe, &prefix, err, n) != 0) {
        return -1;
    }
    zip_close(&z);
    free(f->dos_zip);
    f->dos_zip = zd;
    f->dos_zip_size = zs;
    snprintf(f->dos_from, sizeof f->dos_from, "%s", zip);
    return 0;
}

/* a location read where it is (the --data / --dos-data rule; a Windows ZIP extracted into CivWin, as 1.2.5) */
static int use_path(const char *p, int dos, const MacWhere *w, MacFound *f, char *err, size_t n)
{
    char dir[MAC_PATH];
    if (is_file(p) && ends_ci(p, ".zip")) {
        return dos ? dos_zip(p, f, err, n) : win_zip(p, w, f, err, n);
    }
    if (src_check(p, dos, NULL, NULL, dir, err, n) != 0) {
        return -1;
    }
    if (dos) {
        free(f->dos_zip);
        f->dos_zip = NULL;
        f->dos_zip_size = 0u;
        strcpy(f->dos_from, dir);
    } else {
        strcpy(f->win_dir, dir);
        strcpy(f->win_from, dir);
    }
    return 0;
}

/* ---- the settings (OPT-STATE-003's rule: staged on a copy, committed only when written) ------------------------- */
static int cfg_commit(MacCfg *cfg, const MacCfg *next)
{
    if (next->path[0] != '\0' && mac_cfg_save(next) != 0) {
        return -1;
    }
    if (cfg != next) {
        *cfg = *next;
    }
    return 0;
}

/* GAMEDATA-61: the keys (a NULL-ended list) removed and committed when one was there: 0, or -1 (unchanged) */
static int stage_remove(MacCfg *cfg, const char *const *keys)
{
    static MacCfg next;                        /* 68 KB: not on the stack */
    int removed = 0;
    next = *cfg;
    while (*keys != NULL) {
        removed += mac_cfg_unset(&next, *keys++);
    }
    return removed == 0 || cfg_commit(cfg, &next) == 0 ? 0 : -1;
}

/* GAMEDATA-61: the location keys of the Windows, DOS and Custom audio files (the archive in GameData replaces them) */
static const char *const g_win_keys[] = {"windows_data", "windows_preferred", NULL};
static const char *const g_dos_keys[] = {"dos_data", "dos_preferred", NULL};
static const char *const g_music_keys[] = {"music_data", "music_preferred", NULL};

/* GAMEDATA-61: a location remembered by an earlier build (its files there and valid) copied into GameData once,
 * silently; the keys (may be NULL) then removed: 0 with the archive in out, or -1 (not copied: the location is still
 * read where it is, and the copy is tried again at the next start) */
static int migrate(const MacWhere *w, MacCfg *cfg, int ed, const char *rem, const char *const *keys,
                   char out[MAC_PATH])
{
    char ignored[1024];
    char from[MAC_PATH];
    int copied = 0;
    snprintf(from, sizeof from, "%s", rem);    /* rem may be a value of cfg, which the removal changes */
    if (mac_data_import(w, ed, from, out, &copied, ignored, sizeof ignored) != 0) {
        return -1;
    }
    if (keys != NULL) {
        (void)stage_remove(cfg, keys);
    }
    return 0;
}

/* ---- asking (only the Windows question at the start since the GAMEDATA-61 fix) --------------------------------- */
static int ask_windows(const MacWhere *w, MacCfg *cfg, MacFound *f, char *err, size_t n)
{
    for (;;) {
        char p[MAC_PATH], zip[MAC_PATH];
        int copied = 0;
        int r = hm_message_box("Civilization for Windows was not found.\n\n"
                               "civ64 looks for Civ-Windows.zip in the GameData folder in "
                               "~/Library/Application Support/civ64.\n\n"
                               "Choose the game's folder, its civ.exe, or a ZIP file of the game. civ64 copies the "
                               "files it needs into the GameData folder as Civ-Windows.zip and uses them from there.",
                               HOST_CAPTION, HM_MB_OKCANCEL | HM_MB_ICONASTERISK);
        if (r != HM_IDOK) {
            snprintf(err, n, "Civilization for Windows was not found, and no location was chosen.");
            return -1;
        }
        if (!pick("Civilization for Windows: choose its folder, civ.exe or a ZIP file", 0, p)) {
            /* Cancel: ends at once, as the question's Cancel (GAMEDATA-61 fix) */
            snprintf(err, n, "Civilization for Windows was not found, and no location was chosen.");
            return -1;
        }
        /* GAMEDATA-61: checked, copied into GameData, then used from there */
        if (src_check(p, 0, NULL, NULL, NULL, err, n) != 0 ||
            mac_data_import(w, MAC_ED_WINDOWS, p, zip, &copied, err, n) != 0 || win_zip(zip, w, f, err, n) != 0) {
            say(err, HM_MB_ICONEXCLAMATION);
            continue;
        }
        copy_saves(p, f->win_dir);
        f->win_src = MAC_SRC_CHOSEN;
        if (stage_remove(cfg, g_win_keys) != 0) {
            say("The old Windows location could not be removed from the settings.", HM_MB_ICONEXCLAMATION);
        }
        return 0;
    }
}

int mac_locate_dos_choose(const MacWhere *w, MacCfg *cfg)
{
    static MacCfg next;
    char p[MAC_PATH], zip[MAC_PATH];
    char err[1024];
    int copied = 0;
    int removed;
    const char *ask;
    if (!pick("Civilization for DOS: choose its folder, CIV.EXE or a ZIP file", 1, p)) {
        return 0;                              /* cancelled: nothing recorded */
    }
    /* refused: said once, the pick ends (GAMEDATA-61 fix) */
    if (src_check(p, 1, NULL, NULL, NULL, err, sizeof err) != 0 ||
        mac_data_import(w, MAC_ED_DOS, p, zip, &copied, err, sizeof err) != 0) {
        say(err, HM_MB_ICONEXCLAMATION);
        return 0;
    }
    /* GAMEDATA-61: copied into GameData as Civ-DOS.zip, which the next start reads; the location is not kept */
    next = *cfg;
    removed = mac_cfg_unset(&next, "dos_data") + mac_cfg_unset(&next, "dos_preferred");
    ask = mac_cfg_get(&next, "dos_ask");
    if (ask != NULL && strcmp(ask, "never") == 0) {
        removed += mac_cfg_unset(&next, "dos_ask");
    }
    if (removed > 0 && cfg_commit(cfg, &next) != 0) {
        say("The DOS files are in the GameData folder, but the settings could not be saved.", HM_MB_ICONEXCLAMATION);
    }
    say(copied ? "The DOS files were copied into the GameData folder as Civ-DOS.zip. The DOS graphics become "
                 "available the next time civ64 starts."
               : "The GameData folder already holds these DOS files as Civ-DOS.zip. The DOS graphics become "
                 "available the next time civ64 starts.",
        HM_MB_ICONASTERISK);
    return 1;
}

/* ---- extension AMS: the alternative music and sound effects --------------------------------------------------- */
static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int mac_wav_ok(const uint8_t *d, uint32_t n)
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
                return 0;
            }
            fmt = 1;
        } else if (memcmp(d + o, "data", 4u) == 0) {
            return fmt && len > 0u && n - o - 8u > 0u;
        }
        if (len > n - o - 8u) {
            return 0;
        }
        o += 8u + len + (len & 1u);
    }
    return 0;
}

static void ams_clear(MacFound *f)
{
    int i;
    for (i = 0; i < MAC_AMS_SOUNDS; i++) {
        free(f->ams_wav[i]);
        f->ams_wav[i] = NULL;
        f->ams_size[i] = 0u;
    }
    f->ams_count = 0;
    f->ams_src = MAC_SRC_NONE;
    f->ams_from[0] = '\0';
}

static void ams_take(MacFound *f, int i, uint8_t *d, uint32_t n)
{
    if (mac_wav_ok(d, n)) {
        f->ams_wav[i] = d;
        f->ams_size[i] = n;
        f->ams_count++;
    } else {
        free(d);
    }
}

static int ams_load(const char *p, MacFound *f, char *err, size_t n)
{
    int i;
    ams_clear(f);
    if (is_dir(p)) {
        for (i = 0; i < MAC_AMS_SOUNDS; i++) {
            char q[MAC_PATH];
            uint8_t *d = NULL;
            uint32_t sz = 0u;
            if (find_name(p, hm_alt_sound_name(i), 0, q) && read_file(q, MAX_WAV_FILE, &d, &sz) == 0) {
                ams_take(f, i, d, sz);
            }
        }
    } else if (is_file(p) && ends_ci(p, ".zip")) {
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
        for (i = 0; i < MAC_AMS_SOUNDS; i++) {
            int e = zip_find_base(&z, hm_alt_sound_name(i), NULL);   /* -2: twice, in two folders: not used */
            if (e >= 0 && z.entries[e].usize <= MAX_WAV_FILE) {
                uint8_t *d = (uint8_t *)malloc((size_t)z.entries[e].usize + 1u);
                if (d != NULL && zip_extract(&z, (uint32_t)e, d, zerr, sizeof zerr) == 0) {
                    ams_take(f, i, d, z.entries[e].usize);
                } else {
                    free(d);
                }
            }
        }
        zip_close(&z);
        free(zd);
    } else {
        return failp(err, n, "%s is not a folder, a WAV file or a ZIP file of music and sound effects.", p, NULL);
    }
    if (f->ams_count == 0) {
        return failp(err, n, "%s has none of the game's 24 sound files (such as opening.wav) as a valid WAV file.", p,
                     NULL);
    }
    if (full_path(p, f->ams_from) != 0) {
        snprintf(f->ams_from, sizeof f->ams_from, "%s", p);
    }
    return 0;
}

static int ams_path(const char *p, MacFound *f, char *err, size_t n)
{
    if (is_file(p) && ends_ci(p, ".wav")) {
        char dir[MAC_PATH];
        if (parent_of(p, dir) != 0) {
            return failp(err, n, "%s cannot be used.", p, NULL);
        }
        return ams_load(dir, f, err, n);
    }
    return ams_load(p, f, err, n);
}

/* an earlier music location (rem, valid): copied into GameData once and read from there, else read where it is: 0 */
static int ams_legacy(const MacWhere *w, MacCfg *cfg, const char *rem, const char *const *keys, int src, MacFound *f)
{
    char p[MAC_PATH], ignored[1024];
    char from[MAC_PATH];
    snprintf(from, sizeof from, "%s", rem);
    if (ams_path(from, f, ignored, sizeof ignored) != 0) {
        return -1;
    }
    if (migrate(w, cfg, MAC_ED_MUSIC, from, keys, p) == 0 && ams_load(p, f, ignored, sizeof ignored) == 0) {
        f->ams_src = MAC_SRC_ZIP;
        return 0;
    }
    if (ams_path(from, f, ignored, sizeof ignored) != 0) {
        return -1;
    }
    f->ams_src = src;
    return 0;
}

static int locate_ams(const MacWhere *w, MacCfg *cfg, MacFound *f, char *err, size_t n)
{
    char p[MAC_PATH];
    char ignored[1024];
    const char *rem;
    const char *arg = w->music_arg;
    if (arg != NULL && arg[0] != '\0') {       /* 1: --music-sfx */
        if (strcmp(arg, "none") == 0) {
            return 0;
        }
        if (ams_path(arg, f, err, n) != 0) {
            return -1;
        }
        f->ams_src = MAC_SRC_ARG;
        return 0;
    }
    rem = mac_cfg_get(cfg, "music_preferred");
    if (rem != NULL && strcmp(rem, "1") == 0) {
        rem = mac_cfg_get(cfg, "music_data");
        if (rem != NULL && rem[0] != '\0' && ams_legacy(w, cfg, rem, g_music_keys, MAC_SRC_REMEMBERED, f) == 0) {
            return 0;
        }
    }
    if (mac_gamedata(w, "custommusicsfx.zip", p) && ams_load(p, f, ignored, sizeof ignored) == 0) {
        f->ams_src = MAC_SRC_ZIP;              /* 2 */
        (void)stage_remove(cfg, g_music_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    /* GAMEDATA-61 (macOS): 1.2.5's MusicSfx.zip / MusicSfx folder next to the application, then music_data */
    if (find_name(w->exe_dir, "musicsfx.zip", 0, p) && ams_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
        return 0;
    }
    if (find_name(w->exe_dir, "musicsfx", 1, p) && ams_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
        return 0;
    }
    rem = mac_cfg_get(cfg, "music_data");
    if (rem != NULL && rem[0] != '\0' && ams_legacy(w, cfg, rem, g_music_keys, MAC_SRC_REMEMBERED, f) == 0) {
        return 0;
    }
    /* no question since the GAMEDATA-61 fix: "on startup application shall not ask anything other than Windows
     * version of Civilization files or archive, rest shall be configured from Options" (the user, 2026-11-14) */
    return 0;
}

/* ---- the lookup ------------------------------------------------------------------------------------------------ */
/* an earlier Windows location (valid): copied into GameData once (keys then removed) and extracted from there, its
 * saves copied along; else read as 1.2.5 read it (src).  0, or -1 when it is not valid. */
static int win_legacy(const MacWhere *w, MacCfg *cfg, const char *rem, const char *const *keys, int src, MacFound *f)
{
    char p[MAC_PATH], ignored[1024];
    char from[MAC_PATH];
    snprintf(from, sizeof from, "%s", rem);
    if (src_check(from, 0, NULL, NULL, NULL, ignored, sizeof ignored) != 0) {
        return -1;
    }
    if (migrate(w, cfg, MAC_ED_WINDOWS, from, keys, p) == 0 && win_zip(p, w, f, ignored, sizeof ignored) == 0) {
        copy_saves(from, f->win_dir);
        f->win_src = MAC_SRC_ZIP;
        return 0;
    }
    if (use_path(from, 0, w, f, ignored, sizeof ignored) != 0) {
        return -1;
    }
    f->win_src = src;
    return 0;
}

static int locate_windows(const char *arg, const MacWhere *w, MacCfg *cfg, MacFound *f, char *err, size_t n)
{
    char p[MAC_PATH];
    const char *rem;
    size_t i;
    if (arg != NULL && arg[0] != '\0') {      /* 1: --data, a ZIP (extracted), else a folder checked by open_data */
        f->win_src = MAC_SRC_ARG;
        if (is_file(arg) && ends_ci(arg, ".zip")) {
            return win_zip(arg, w, f, err, n);
        }
        snprintf(f->win_dir, sizeof f->win_dir, "%s", arg);
        snprintf(f->win_from, sizeof f->win_from, "%s", arg);
        return 0;
    }
    /* an explicit Options selection wins over automatic discovery; the command line still wins */
    rem = mac_cfg_get(cfg, "windows_preferred");
    if (rem != NULL && strcmp(rem, "1") == 0) {
        rem = mac_cfg_get(cfg, "windows_data");
        if (rem != NULL && rem[0] != '\0' && win_legacy(w, cfg, rem, g_win_keys, MAC_SRC_REMEMBERED, f) == 0) {
            return 0;
        }
    }
    if (mac_gamedata(w, "civ-windows.zip", p)) {   /* 2 */
        f->win_src = MAC_SRC_ZIP;
        if (win_zip(p, w, f, err, n) != 0) {
            return -1;
        }
        (void)stage_remove(cfg, g_win_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    /* GAMEDATA-61 (macOS): the Mac 1.2.5 state, in its order, copied into GameData silently */
    for (i = 0u; i < sizeof g_win_zips / sizeof g_win_zips[0]; i++) {
        if (find_name(w->exe_dir, g_win_zips[i], 0, p) && win_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
            return 0;
        }
    }
    if (find_name(w->exe_dir, "civwin", 1, p) && win_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
        return 0;
    }
    if (find_name(w->exe_dir, "civ.exe", 0, p)) {   /* 3: an installation holding the program, read where it is */
        if (check_dir(w->exe_dir, 0, err, n) != 0) {
            return -1;
        }
        strcpy(f->win_dir, w->exe_dir);
        strcpy(f->win_from, w->exe_dir);
        f->win_src = MAC_SRC_EXEDIR;
        return 0;
    }
    rem = mac_cfg_get(cfg, "windows_data");
    if (rem != NULL && rem[0] != '\0' && win_legacy(w, cfg, rem, g_win_keys, MAC_SRC_REMEMBERED, f) == 0) {
        return 0;
    }
    if (w->user_root[0] != '\0' && join(p, w->user_root, "CivWin") == 0 && is_dir(p) &&
        win_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
        return 0;                              /* 1.2.5's extracted copy, its saves kept in place */
    }
    if (w->quiet) {
        snprintf(err, n,
                 "Civilization for Windows was not found: put Civ-Windows.zip in the GameData folder in "
                 "~/Library/Application Support/civ64, or pass --data.");
        return -1;
    }
    return ask_windows(w, cfg, f, err, n);
}

/* an earlier DOS location (valid): copied into GameData once (keys then removed), read from there, else in place */
static int dos_legacy(const MacWhere *w, MacCfg *cfg, const char *rem, const char *const *keys, int src, MacFound *f)
{
    char p[MAC_PATH], ignored[1024];
    char from[MAC_PATH];
    snprintf(from, sizeof from, "%s", rem);
    if (src_check(from, 1, NULL, NULL, NULL, ignored, sizeof ignored) != 0) {
        return -1;
    }
    if (migrate(w, cfg, MAC_ED_DOS, from, keys, p) == 0 && dos_zip(p, f, ignored, sizeof ignored) == 0) {
        f->dos_src = MAC_SRC_ZIP;
        return 0;
    }
    if (use_path(from, 1, w, f, ignored, sizeof ignored) != 0) {
        return -1;
    }
    f->dos_src = src;
    return 0;
}

static int locate_dos(const char *arg, const MacWhere *w, MacCfg *cfg, MacFound *f, char *err, size_t n)
{
    char p[MAC_PATH];
    const char *rem;
    size_t i;
    if (arg != NULL && arg[0] != '\0') {      /* 1: --dos-data */
        if (strcmp(arg, "none") == 0) {
            return 0;
        }
        if (use_path(arg, 1, w, f, err, n) != 0) {
            return -1;
        }
        f->dos_src = MAC_SRC_ARG;
        return 0;
    }
    rem = mac_cfg_get(cfg, "dos_preferred");
    if (rem != NULL && strcmp(rem, "1") == 0) {
        rem = mac_cfg_get(cfg, "dos_data");
        if (rem != NULL && rem[0] != '\0' && dos_legacy(w, cfg, rem, g_dos_keys, MAC_SRC_REMEMBERED, f) == 0) {
            return 0;
        }
    }
    if (mac_gamedata(w, "civ-dos.zip", p)) {   /* 2 */
        if (dos_zip(p, f, err, n) != 0) {
            return -1;
        }
        f->dos_src = MAC_SRC_ZIP;
        (void)stage_remove(cfg, g_dos_keys);   /* GAMEDATA-61: the GameData archive is used; no location is kept */
        return 0;
    }
    /* GAMEDATA-61 (macOS): 1.2.5's ZIPs and CivDos folder next to the application, then dos_data */
    for (i = 0u; i < sizeof g_dos_zips / sizeof g_dos_zips[0]; i++) {
        if (find_name(w->exe_dir, g_dos_zips[i], 0, p) && dos_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
            return 0;
        }
    }
    if (find_name(w->exe_dir, "civdos", 1, p) && dos_legacy(w, cfg, p, NULL, MAC_SRC_FOLDER, f) == 0) {
        return 0;
    }
    rem = mac_cfg_get(cfg, "dos_data");
    if (rem != NULL && rem[0] != '\0' && dos_legacy(w, cfg, rem, g_dos_keys, MAC_SRC_REMEMBERED, f) == 0) {
        return 0;
    }
    /* GAMEDATA-61 fix: no question at the start; the DOS files are chosen in Options or with Locate DOS files... */
    return 0;
}

int mac_locate(const char *data_arg, const char *dos_arg, const MacWhere *w, MacCfg *cfg, MacFound *f, char *err,
               size_t n)
{
    memset(f, 0, sizeof *f);
    if (locate_windows(data_arg, w, cfg, f, err, n) != 0) {
        return -1;
    }
    if (locate_dos(dos_arg, w, cfg, f, err, n) != 0) {
        mac_found_free(f);
        return -1;
    }
    if (locate_ams(w, cfg, f, err, n) != 0) {
        mac_found_free(f);
        return -1;
    }
    return 0;
}

int mac_dos_dir_ok(const char *dos_dir, const char *data_dir, char *err, size_t n)
{
    char a[MAC_PATH], b[MAC_PATH];
    if (dos_dir == NULL || data_dir == NULL || full_path(dos_dir, a) != 0 || full_path(data_dir, b) != 0) {
        return 0;
    }
    if (strcasecmp(a, b) == 0) {
        return failp(err, n, "The DOS folder %s is the game's data directory; keep Civilization for DOS in its own folder.",
                     dos_dir, NULL);
    }
    return 0;
}

void mac_found_free(MacFound *f)
{
    ams_clear(f);
    free(f->dos_zip);
    f->dos_zip = NULL;
    f->dos_zip_size = 0u;
}

/* ---- the ports' sources (civ64_main.c AssetSource) ------------------------------------------------------------- */
void mac_asset_close(MacAsset *s)
{
    if (s->zip_data != NULL) {
        zip_close(&s->zip);
        free(s->zip_data);
    }
    memset(s, 0, sizeof *s);
}

int mac_asset_open(MacAsset *s, const char *path, const char *anchor)
{
    char zerr[600];
    size_t prefix = 0u;
    int e;
    mac_asset_close(s);
    if (path == NULL || strlen(path) >= MAC_PATH) {
        return -1;
    }
    if (path[0] == '\0') {
        return 0;                              /* none: every read fails */
    }
    if (!(is_file(path) && ends_ci(path, ".zip"))) {
        if (is_dir(path)) {
            if (full_path(path, s->where) != 0) {
                strcpy(s->where, path);
            }
        } else if (is_file(path) && parent_of(path, s->where) == 0) {
            /* a file of the folder (the panel's choice): its folder */
        } else {
            strcpy(s->where, path);
            return -1;
        }
        return 0;
    }
    strcpy(s->where, path);
    if (read_file(path, MAX_ZIP_FILE, &s->zip_data, &s->zip_size) != 0 ||
        zip_open(&s->zip, s->zip_data, s->zip_size, zerr, sizeof zerr) != 0) {
        free(s->zip_data);
        s->zip_data = NULL;
        return -1;
    }
    e = zip_find_base(&s->zip, anchor, &prefix);
    if (e < 0 || prefix > ZIP_MAX_NAME) {
        zip_close(&s->zip);
        free(s->zip_data);
        s->zip_data = NULL;
        return -1;
    }
    memcpy(s->prefix, s->zip.entries[e].name, prefix);
    s->prefix[prefix] = '\0';
    return 0;
}

int mac_asset_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    const MacAsset *s = (const MacAsset *)ctx;
    char path[MAC_PATH];
    FILE *file;
    long size;
    int result = -1;
    if (s->zip_data != NULL) {
        char full[ZIP_MAX_NAME + 1u];
        char zerr[600];
        size_t a = strlen(s->prefix), len = strlen(name);
        uint32_t u;
        int e;
        if (a + len > ZIP_MAX_NAME) return -1;
        memcpy(full, s->prefix, a);
        memcpy(full + a, name, len + 1u);
        e = zip_find(&s->zip, full);
        if (e < 0 || s->zip.entries[e].is_dir) return -1;
        u = s->zip.entries[e].usize;
        if (u == 0u || u > AMIGA_RESOURCE_MAX) return -1;
        if (buf == NULL) return (int)u;
        return u <= capacity && zip_extract(&s->zip, (uint32_t)e, buf, zerr, sizeof zerr) == 0 ? (int)u : -1;
    }
    if (s->where[0] == '\0' || !find_rel(s->where, name, path)) return -1;
    file = fopen(path, "rb");
    if (file == NULL) return -1;
    if (fseek(file, 0, SEEK_END) == 0 && (size = ftell(file)) > 0 && (unsigned long)size <= AMIGA_RESOURCE_MAX) {
        if (buf == NULL) result = (int)size;
        else if ((unsigned long)size <= capacity && fseek(file, 0, SEEK_SET) == 0 &&
                 fread(buf, 1, (size_t)size, file) == (size_t)size) result = (int)size;
    }
    fclose(file);
    return result;
}

/* asset_adopt: a remembered location (rem) copied into GameData once, silently, and the key removed: GameData's
 * archive into buf.  Gone: GameData's archive when there is one, else none, the key removed either way.  The location
 * itself when it cannot be copied (read where it is, tried again next time). */
static const char *asset_adopt(const MacWhere *w, MacCfg *cfg, int ed, const char *key, const char *rem,
                               char buf[MAC_PATH])
{
    static MacCfg next;
    char err[1024];
    int copied = 0;
    if (is_dir(rem) || is_file(rem)) {
        if (mac_data_import(w, ed, rem, buf, &copied, err, sizeof err) != 0) return rem;
    } else if (!mac_gamedata(w, mac_edition_zip(ed), buf)) {
        buf[0] = '\0';
    }
    if (key != NULL) {
        next = *cfg;
        if (mac_cfg_unset(&next, key) > 0) (void)cfg_commit(cfg, &next);
    }
    return buf;
}

int mac_asset_start(const MacWhere *w, MacCfg *cfg, MacAsset *s, const char *arg, const char *key, int ed,
                    const char *anchor, const char *legacy)
{
    const char *dir = arg != NULL && arg[0] != '\0' ? arg : mac_cfg_get(cfg, key);
    char packed[MAC_PATH], kept[MAC_PATH], old[MAC_PATH];
    if (dir != NULL && strcmp(dir, "none") == 0) return -1;
    if ((arg == NULL || arg[0] == '\0') && dir != NULL && dir[0] != '\0' && strlen(dir) < MAC_PATH) {
        strcpy(kept, dir);
        dir = asset_adopt(w, cfg, ed, key, kept, packed);
    }
    if (dir == NULL || dir[0] == '\0') {
        dir = mac_gamedata(w, mac_edition_zip(ed), packed) ? packed : "";
    }
    /* GAMEDATA-61 (macOS): 1.2.5's folder next to the application (amiga, atarist), copied in once */
    if (dir[0] == '\0' && legacy != NULL && find_name(w->exe_dir, legacy, 1, old)) {
        dir = asset_adopt(w, cfg, ed, NULL, old, packed);
    }
    (void)mac_asset_open(s, dir, anchor);
    return 0;
}

int mac_pc98_start(const MacWhere *w, MacCfg *cfg, MacAsset *s)
{
    return mac_asset_start(w, cfg, s, NULL, "pc98_data", MAC_ED_PC98, "ysound.cvl", NULL);
}

#define SNES_IMAGE_MAX (PSNES_AUDIO_ROM_SIZE + 512u)

static uint8_t *snes_file(const char *path, uint32_t *n)
{
    uint8_t *b = NULL;
    if (read_file(path, SNES_IMAGE_MAX, &b, n) != 0) {
        return NULL;
    }
    if (!psnes_audio_pinned(b, *n)) {
        free(b);
        b = NULL;
    }
    return b;
}

uint8_t *mac_snes_image(const char *path, uint32_t *n)
{
    uint8_t *b = NULL, *zip_data = NULL;
    uint32_t zip_size = 0u, e;
    ZipArchive zip;
    char zerr[600];
    *n = 0u;
    if (is_dir(path)) {
        static const char *const ext[] = {".sfc", ".smc"};
        int k;
        for (k = 0; k < 2 && b == NULL; k++) {
            DIR *d = opendir(path);
            struct dirent *de;
            if (d == NULL) return NULL;
            while (b == NULL && (de = readdir(d)) != NULL) {
                char file[MAC_PATH];
                if (!ends_ci(de->d_name, ext[k]) || strlen(de->d_name) <= 4u || join(file, path, de->d_name) != 0 ||
                    !is_file(file)) {
                    continue;
                }
                b = snes_file(file, n);
            }
            closedir(d);
        }
        return b;
    }
    if (!(is_file(path) && ends_ci(path, ".zip"))) return snes_file(path, n);
    if (read_file(path, MAX_ZIP_FILE, &zip_data, &zip_size) != 0 ||
        zip_open(&zip, zip_data, zip_size, zerr, sizeof zerr) != 0) {
        free(zip_data);
        return NULL;
    }
    for (e = 0u; e < zip.count && b == NULL; e++) {
        const ZipEntry *z = &zip.entries[e];
        if (z->is_dir || strlen(z->name) <= 4u || !(ends_ci(z->name, ".sfc") || ends_ci(z->name, ".smc")) ||
            z->usize == 0u || z->usize > SNES_IMAGE_MAX) {
            continue;
        }
        b = (uint8_t *)malloc(z->usize);
        if (b != NULL && (zip_extract(&zip, e, b, zerr, sizeof zerr) != 0 || !psnes_audio_pinned(b, z->usize))) {
            free(b);
            b = NULL;
        }
        if (b != NULL) *n = z->usize;
    }
    zip_close(&zip);
    free(zip_data);
    return b;
}

uint8_t *mac_snes_start(const MacWhere *w, MacCfg *cfg, uint32_t *n, char *where)
{
    const char *p = mac_cfg_get(cfg, "snes_data");
    char packed[MAC_PATH], kept[MAC_PATH];
    uint8_t *rom;
    *n = 0u;
    if (where != NULL) where[0] = '\0';
    if (p != NULL && strcmp(p, "none") == 0) return NULL;
    if (p != NULL && p[0] != '\0' && strlen(p) < MAC_PATH) {   /* GAMEDATA-61: copied into GameData first */
        strcpy(kept, p);
        p = asset_adopt(w, cfg, MAC_ED_SNES, "snes_data", kept, packed);
    }
    if (p == NULL || p[0] == '\0') p = mac_gamedata(w, "civ-snes.zip", packed) ? packed : "";
    if (p[0] == '\0') return NULL;
    rom = mac_snes_image(p, n);
    if (rom != NULL && where != NULL) snprintf(where, MAC_PATH, "%s", p);
    return rom;
}

/* ---- the ZIP writer (MODERN-59, GAMEDATA-61): stored members, no ZIP64 ------------------------------------------ */
#define IMPORT_CHUNK (1024u * 1024u)
#define IMPORT_MAX_ENTRIES 65535u

typedef struct ZipW {
    FILE *h;
    uint64_t at;                                 /* bytes written */
    uint8_t *cd;                                 /* the central directory (malloc) */
    size_t cd_len, cd_cap;
    uint32_t count;
    uint8_t *buf;                                /* IMPORT_CHUNK, for members read from a file */
    int bad;                                     /* a write failed or a limit was passed */
    int too_big;
} ZipW;

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void zw_write(ZipW *z, const void *p, size_t n)
{
    if (z->bad || n == 0u) return;
    if (fwrite(p, 1u, n, z->h) != n) {
        z->bad = 1;
        return;
    }
    z->at += n;
    if (z->at > 0xFFFFFFFEull) {
        z->bad = 1;                              /* past what a ZIP without ZIP64 can say */
        z->too_big = 1;
    }
}

/* one stored member: name (UTF-8, '/' separated), its bytes from data[0..size) or, data NULL, from the file src */
static void zw_add(ZipW *z, const char *name, const uint8_t *data, uint32_t size, const char *src)
{
    uint8_t lh[30];
    uint8_t *c;
    size_t nl = strlen(name);
    uint32_t off = (uint32_t)z->at;
    uint32_t crc = 0u;
    uint64_t total = 0u;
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
        FILE *f = fopen(src, "rb");
        if (f == NULL || z->buf == NULL) {
            if (f != NULL) fclose(f);
            z->bad = 1;
            return;
        }
        for (;;) {
            size_t got = fread(z->buf, 1u, IMPORT_CHUNK, f);
            if (got == 0u) {
                if (ferror(f)) z->bad = 1;
                break;
            }
            crc = zip_crc32(crc, z->buf, got);
            zw_write(z, z->buf, got);
            total += got;
            if (z->bad || total > 0xFFFFFFFEull) {
                z->bad = 1;
                z->too_big = total > 0xFFFFFFFEull;
                break;
            }
        }
        fclose(f);
    }
    if (z->bad) return;
    /* the local header's CRC and sizes, now known */
    put32(lh + 14, crc);
    put32(lh + 18, (uint32_t)total);
    put32(lh + 22, (uint32_t)total);
    if (fseeko(z->h, (off_t)off + 14, SEEK_SET) != 0 || fwrite(lh + 14, 1u, 12u, z->h) != 12u ||
        fseeko(z->h, (off_t)z->at, SEEK_SET) != 0) {
        z->bad = 1;
        return;
    }
    if (z->cd_len + 46u + nl > z->cd_cap) {
        size_t cap = z->cd_cap ? z->cd_cap * 2u : 65536u;
        uint8_t *g;
        while (cap < z->cd_len + 46u + nl) cap *= 2u;
        g = (uint8_t *)realloc(z->cd, cap);
        if (g == NULL) {
            z->bad = 1;
            return;
        }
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

/* the file flushed to the disk and closed: z->bad set when that failed */
static void zw_close(ZipW *z)
{
    if (z->h == NULL) return;
    if (!z->bad && (fflush(z->h) != 0 || fsync(fileno(z->h)) != 0)) z->bad = 1;
    if (fclose(z->h) != 0) z->bad = 1;
    z->h = NULL;
}

/* ---- GAMEDATA-61 (civ64_locate.c civ64_data_import): an edition's files copied into GameData as its one archive -- */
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

static const char *const g_ed_zip[MAC_EDITIONS] = {"Civ-Windows.zip", "Civ-DOS.zip",  "Civ-Amiga.zip",
                                                   "Civ-AtariST.zip", "Civ-PC98.zip", "Civ-SNES.zip",
                                                   "CustomMusicSfx.zip"};
static const char *const g_ed_name[MAC_EDITIONS] = {"Windows", "DOS",  "Amiga", "Atari ST",
                                                    "PC-98",   "SNES", "Custom music and sound"};

const char *mac_edition_zip(int ed)
{
    return ed >= 0 && ed < MAC_EDITIONS ? g_ed_zip[ed] : NULL;
}

const char *mac_edition_name(int ed)
{
    return ed >= 0 && ed < MAC_EDITIONS ? g_ed_name[ed] : NULL;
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
    int c = strcasecmp(x->name, y->name);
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
    char dir[MAC_PATH];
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
static int dsrc_zip(DataSrc *s, uint8_t *zd, uint32_t zs, const char *where, const char *anchor, char *err, size_t n)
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
static int dsrc_open(DataSrc *s, const char *path, const char *anchor, char *err, size_t n)
{
    memset(s, 0, sizeof *s);
    if (is_file(path) && ends_ci(path, ".zip")) {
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
        if (full_path(path, s->dir) != 0) {
            return failp(err, n, "The folder %s cannot be used.", path, NULL);
        }
        return 0;
    }
    if (is_file(path)) {
        if (parent_of(path, s->dir) != 0) {
            return failp(err, n, "%s cannot be used.", path, NULL);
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
        char p[MAC_PATH];
        if (!find_rel(s->dir, name, p)) {
            return 1;
        }
        return read_file(p, max, d, size) == 0 ? 0 : -1;
    }
}

/* the Amiga and Atari ST stores' read callback (mac_asset_read's contract) over a DataSrc */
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
static int take(const DataSrc *s, DataSet *set, const char *name, uint32_t max, int required, const char *where,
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

/* FORUM-63 (civ64_main.c snes_header): the cartridge header of b (a copier header of 512 bytes dropped; HiROM at
 * FFC0h, else LoROM at 7FC0h, taken when its checksum and complement fit): 1 with its region and version bytes, 0 when
 * b is no SNES cartridge image */
static int snes_header(const uint8_t *b, uint32_t n, uint8_t *region, uint8_t *version)
{
    static const uint32_t at[] = {0xFFC0u, 0x7FC0u};
    size_t k;
    if (n % 1024u == 512u) {
        b += 512;
        n -= 512u;
    }
    for (k = 0u; k < 2u; k++) {
        const uint8_t *h = b + at[k];
        if (n < at[k] + 0x40u) continue;
        if ((uint8_t)(h[0x1C] ^ h[0x1E]) == 0xFFu && (uint8_t)(h[0x1D] ^ h[0x1F]) == 0xFFu) {
            *region = h[0x19];
            *version = h[0x1B];
            return 1;
        }
    }
    return 0;
}

/* the first cartridge image at path that is not the pinned one (a .sfc or .smc file, such a file of a folder, or such
 * an entry of a ZIP): 1 with its header's region and version, else 0 */
static int snes_other_edition(const char *path, uint8_t *region, uint8_t *version)
{
    enum { OTHER_MAX = 8u * 1024u * 1024u + 512u };
    uint32_t sz = 0u, zip_size = 0u, e;
    uint8_t *b = NULL, *zip_data = NULL;
    ZipArchive zip;
    char zerr[600];
    int found = 0;
    if (is_dir(path)) {
        DIR *d = opendir(path);
        struct dirent *de;
        if (d == NULL) return 0;
        while (!found && (de = readdir(d)) != NULL) {
            char file[MAC_PATH];
            if (!(ends_ci(de->d_name, ".sfc") || ends_ci(de->d_name, ".smc")) || strlen(de->d_name) <= 4u ||
                join(file, path, de->d_name) != 0 || !is_file(file)) {
                continue;
            }
            b = NULL;
            found = read_file(file, OTHER_MAX, &b, &sz) == 0 && snes_header(b, sz, region, version);
            free(b);
        }
        closedir(d);
        return found;
    }
    if (!(is_file(path) && ends_ci(path, ".zip"))) {
        found = read_file(path, OTHER_MAX, &b, &sz) == 0 && snes_header(b, sz, region, version);
        free(b);
        return found;
    }
    if (read_file(path, MAX_ZIP_FILE, &zip_data, &zip_size) != 0 ||
        zip_open(&zip, zip_data, zip_size, zerr, sizeof zerr) != 0) {
        free(zip_data);
        return 0;
    }
    for (e = 0u; e < zip.count && !found; e++) {
        const ZipEntry *z = &zip.entries[e];
        if (z->is_dir || strlen(z->name) <= 4u || !(ends_ci(z->name, ".sfc") || ends_ci(z->name, ".smc")) ||
            z->usize == 0u || z->usize > OTHER_MAX) {
            continue;
        }
        b = (uint8_t *)malloc(z->usize);
        found = b != NULL && zip_extract(&zip, e, b, zerr, sizeof zerr) == 0 &&
                snes_header(b, z->usize, region, version);
        free(b);
    }
    zip_close(&zip);
    free(zip_data);
    return found;
}

/* FORUM-63 (civ64_main.c snes_refusal): the refusal's text, naming the edition found when the pick is a cartridge
 * image of another one */
static int snes_refusal(const char *path, char *err, size_t n)
{
    static const char need[] = "civ64 reads the USA edition only (Sid Meier's Civilization, USA): its graphics and "
                               "sounds are read at that image's own addresses.";
    uint8_t region = 0u, version = 0u;
    const char *where;
    if (!snes_other_edition(path, &region, &version)) {
        return failp(err, n,
                     "%s does not hold the cartridge image of the SNES edition (Sid Meier's Civilization, USA).",
                     path, NULL);
    }
    where = region == 0x00u ? "the Japanese edition" : region == 0x01u ? NULL :
            region == 0x02u ? "the European (PAL) edition" : region == 0x06u ? "the French edition" :
            region == 0x09u ? "the German edition" : "an edition of another region";
    if (where != NULL) {
        snprintf(err, n, "%s is a SNES cartridge image, but of %s.\n\n%s", path, where, need);
    } else {
        snprintf(err, n, "%s is a SNES cartridge image of the USA region, but not the expected one (another game, "
                         "another revision, or a changed copy; header version 1.%u).\n\n%s",
                 path, (unsigned)version, need);
    }
    return -1;
}

/* the pinned SNES image of path (mac_snes_image) as civilization.sfc, its copier header dropped: 0, -1 with err */
static int snes_take(const char *path, DataSet *set, char *err, size_t n)
{
    uint32_t size = 0u;
    uint8_t *b;
    if (!is_dir(path) && !is_file(path)) {
        return failp(err, n, "%s cannot be found.", path, NULL);
    }
    b = mac_snes_image(path, &size);
    if (b == NULL) {
        return snes_refusal(path, err, n);    /* FORUM-63: names the edition found */
    }
    if (size == PSNES_AUDIO_ROM_SIZE + 512u) {
        memmove(b, b + 512, PSNES_AUDIO_ROM_SIZE);   /* the copier header dropped (gen/gamedata.py) */
        size = PSNES_AUDIO_ROM_SIZE;
    }
    return dset_add(set, "civilization.sfc", b, size) == 0 ? 0 : failp(err, n, "%s cannot be used.", path, NULL);
}

/* the edition's files at path, checked as its loader checks them, into set (sorted): 0, or -1 with err (set empty) */
static int gather(int ed, const char *path, DataSet *set, char *err, size_t n)
{
    static const char *const win_files[] = {"civ.exe",      "civdata0.rsc", "civdata1.rsc", "civdata2.rsc",
                                            "civdata3.rsc", "civdata4.rsc", "civfonts.fon"};
    DataSrc s;
    MacFound f;
    char e2[600];
    int i, r = 0;
    memset(set, 0, sizeof *set);
    memset(&s, 0, sizeof s);
    memset(&f, 0, sizeof f);
    err[0] = '\0';
    if (ed == MAC_ED_WINDOWS || ed == MAC_ED_DOS) {
        int dos = ed == MAC_ED_DOS;
        uint8_t *zd = NULL;
        uint32_t zs = 0u;
        if (src_check(path, dos, &zd, &zs, s.dir, err, n) != 0) {   /* the pins (civ.exe; DOS: every "req" file) */
            return -1;
        }
        if (zd != NULL) {
            r = dsrc_zip(&s, zd, zs, path, "civ.exe", err, n);
        }
        for (i = 0; r == 0 && !dos && i < (int)(sizeof win_files / sizeof win_files[0]); i++) {
            r = take(&s, set, win_files[i], ZIP_MAX_ENTRY_SIZE, i == 0, path, err, n);
        }
        for (i = 0; r == 0 && !dos && i < MAC_AMS_SOUNDS; i++) {
            const char *wav = hm_alt_sound_name(i);
            if (wav != NULL && strcasecmp(wav, "s_nuke.wav") != 0) {   /* never played (gen/gamedata.py) */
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
    } else if (ed == MAC_ED_MUSIC) {
        if (ams_path(path, &f, err, n) != 0) {
            mac_found_free(&f);
            return -1;
        }
        for (i = 0; r == 0 && i < MAC_AMS_SOUNDS; i++) {
            if (f.ams_wav[i] != NULL) {
                r = dset_add(set, hm_alt_sound_name(i), f.ams_wav[i], f.ams_size[i]);
                f.ams_wav[i] = NULL;
                if (r != 0) {
                    failp(err, n, "%s holds too many files.", path, NULL);
                }
            }
        }
        mac_found_free(&f);
    } else if (ed == MAC_ED_AMIGA || ed == MAC_ED_ATARI) {
        int amiga = ed == MAC_ED_AMIGA;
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
    } else if (ed == MAC_ED_PC98) {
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
    } else if (ed == MAC_ED_SNES) {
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

/* a sentence naming the edition and civ64's per-user folder */
static int fail_ed(char *err, size_t n, const char *fmt, int ed, const char *dir)
{
    snprintf(err, n, fmt, mac_edition_name(ed), dir);
    return -1;
}

int mac_data_import(const MacWhere *w, int ed, const char *path, char out[MAC_PATH], int *copied, char *err, size_t n)
{
    char gd[MAC_PATH], have[MAC_PATH], tmp[MAC_PATH];
    const char *zip = mac_edition_zip(ed);
    DataSet src, got;
    int there, i;
    out[0] = '\0';
    *copied = 0;
    if (zip == NULL || path == NULL || path[0] == '\0' || strlen(path) >= MAC_PATH) {
        return failp(err, n, "The location of the files is empty or too long.", NULL, NULL);
    }
    if (!is_dir(path) && !is_file(path)) {
        return failp(err, n, "%s cannot be found.", path, NULL);
    }
    if (gather(ed, path, &src, err, n) != 0) {
        return -1;
    }
    /* the archive already in GameData: path itself (used in place), or the same files (used again) */
    there = mac_gamedata(w, zip, have);
    if (there) {
        int same = same_path(path, have);
        if (!same) {
            char e2[1024];
            same = gather(ed, have, &got, e2, sizeof e2) == 0 && dset_equal(&src, &got);
            dset_free(&got);
        }
        if (same) {
            dset_free(&src);
            strcpy(out, have);
            return 0;
        }
    }
    /* GameData in the per-user folder, made when missing */
    if (w->user_root[0] == '\0' ||
        (!find_name(w->user_root, "gamedata", 1, gd) && join(gd, w->user_root, MAC_GAMEDATA) != 0)) {
        dset_free(&src);
        return failp(err, n, "The per-user folder for GameData cannot be found (%s).", w->user_root, NULL);
    }
    if ((mkdir(w->user_root, 0755) != 0 && errno != EEXIST) || !writable_dir(gd)) {
        dset_free(&src);
        return fail_ed(err, n, "The %s files could not be copied: the GameData folder in %s cannot be written.", ed,
                       w->user_root);
    }
    if (!there && join(have, gd, zip) != 0) {
        dset_free(&src);
        return failp(err, n, "The folder %s has too long a name.", gd, NULL);
    }
    if (join(tmp, gd, "civ64-import-partial.zip") != 0) {
        dset_free(&src);
        return failp(err, n, "The folder %s has too long a name.", gd, NULL);
    }
    (void)unlink(tmp);
    {
        ZipW z;
        memset(&z, 0, sizeof z);
        z.h = fopen(tmp, "w+b");
        if (z.h == NULL) {
            dset_free(&src);
            return fail_ed(err, n, "The %s files could not be copied: no file can be made in GameData in %s.", ed,
                           w->user_root);
        }
        for (i = 0; i < src.count; i++) {
            zw_add(&z, src.f[i].name, src.f[i].data, src.f[i].size, NULL);
        }
        zw_end(&z);
        zw_close(&z);
        free(z.cd);
        if (z.bad) {
            (void)unlink(tmp);
            dset_free(&src);
            return fail_ed(err, n, "The %s files could not be copied into GameData in %s (the disk may be full).", ed,
                           w->user_root);
        }
    }
    /* the copy read back through the same checks: the same files */
    {
        char e2[1024];
        int ok = gather(ed, tmp, &got, e2, sizeof e2) == 0 && dset_equal(&src, &got);
        dset_free(&got);
        dset_free(&src);
        if (!ok) {
            (void)unlink(tmp);
            return fail_ed(err, n,
                           "The copy of the %s files in GameData in %s does not match the files chosen; nothing was "
                           "changed.",
                           ed, w->user_root);
        }
    }
    if (rename(tmp, have) != 0) {
        (void)unlink(tmp);
        return fail_ed(err, n, "The copy of the %s files could not be put in place in GameData in %s.", ed,
                       w->user_root);
    }
    strcpy(out, have);
    *copied = 1;
    return 0;
}

/* ---- Options: an edition's files chosen, checked and copied into GameData -------------------------------------- */
/* the check of the pick before the copy, with the edition's own message (civ64_main.c locate_*_for,
 * civ64_locate.c civ64_locate_options_choose): 0, or -1 with err */
static int choice_check(int ed, const char *path, char *err, size_t n)
{
    MacFound f;
    MacAsset a;
    char e2[256];
    int r = 0;
    memset(&f, 0, sizeof f);
    memset(&a, 0, sizeof a);
    e2[0] = '\0';
    switch (ed) {
    case MAC_ED_WINDOWS:
    case MAC_ED_DOS:
        return src_check(path, ed == MAC_ED_DOS, NULL, NULL, NULL, err, n);
    case MAC_ED_MUSIC:
        r = ams_path(path, &f, err, n);
        mac_found_free(&f);
        return r;
    case MAC_ED_AMIGA:
        if (mac_asset_open(&a, path, "game") != 0) {
            r = failp(err, n, "The selected Amiga files could not be opened.", NULL, NULL);
        } else {
            PamigaAssets *c = pamiga_assets_open(mac_asset_read, &a, e2, sizeof e2);
            r = c != NULL ? 0 : failp(err, n, "%s", e2[0] ? e2 : "The selected Amiga files could not be opened.", NULL);
            pamiga_assets_close(c);
        }
        mac_asset_close(&a);
        return r;
    case MAC_ED_ATARI:
        if (mac_asset_open(&a, path, "game.prg") != 0) {
            r = failp(err, n, "The selected Atari ST files could not be opened.", NULL, NULL);
        } else {
            PatariAssets *c = patari_assets_open(mac_asset_read, &a, e2, sizeof e2);
            r = c != NULL ? 0 : failp(err, n, "%s", e2[0] ? e2 : "The selected Atari ST files could not be opened.", NULL);
            if (c != NULL && patari_assets_warning(c)[0]) {
                say("These disks contain a truncated SLAM1.LBM. The Atari ST conquest cabinet cannot be shown "
                    "completely. Other decoded artwork can be used.",
                    HM_MB_ICONEXCLAMATION);
            }
            patari_assets_close(c);
        }
        mac_asset_close(&a);
        return r;
    case MAC_ED_PC98: {
        uint8_t cvl[PDOS_AUDIO_PC98_SIZE];
        int k = mac_asset_open(&a, path, "ysound.cvl") == 0 ? mac_asset_read(&a, PDOS_AUDIO_PC98_FILE, NULL, 0u) : -1;
        r = k == (int)PDOS_AUDIO_PC98_SIZE &&
                    mac_asset_read(&a, PDOS_AUDIO_PC98_FILE, cvl, (uint32_t)sizeof cvl) == k &&
                    pdos_audio_pc98_pinned(cvl, (size_t)k)
                ? 0
                : failp(err, n, "The selected files do not hold the PC-98 edition's YSOUND.CVL.", NULL, NULL);
        mac_asset_close(&a);
        return r;
    }
    case MAC_ED_SNES: {
        uint32_t size = 0u;
        uint8_t *rom = mac_snes_image(path, &size);
        free(rom);
        return rom != NULL ? 0
                           : failp(err, n, "The selected file does not hold the cartridge image of the SNES edition "
                                           "(Sid Meier's Civilization, USA).",
                                   NULL, NULL);
    }
    default:
        return failp(err, n, "civ64 cannot copy these files.", NULL, NULL);
    }
}

int mac_locate_edition_choose(int ed, const MacWhere *w, MacCfg *cfg)
{
    static const char *const titles[MAC_EDITIONS] = {
        "Windows graphics: select civ.exe, its folder or a ZIP",
        "DOS graphics: select CIV.EXE, its folder or a ZIP",
        "Select game in the Amiga data folder, the folder, or a ZIP file of it",
        "Select GAME.PRG in the Atari ST folder, the folder, or a ZIP file of it",
        "Select YSOUND.CVL in the PC-98 folder, the folder, or a ZIP file of it",
        "Select the SNES cartridge image (.sfc or .smc), or a ZIP file of it",
        "Alternate audio: select a WAV in the folder, the folder, or a ZIP"};
    static const int kinds[MAC_EDITIONS] = {0, 1, 3, 4, 5, 6, 2};
    static const char *const win_keys[] = {"windows_data", "windows_preferred", NULL};
    static const char *const dos_keys[] = {"dos_data", "dos_preferred", "dos_ask", NULL};
    static const char *const music_keys[] = {"music_data", "music_preferred", "music_ask", NULL};
    static const char *const amiga_keys[] = {"amiga_data", NULL};
    static const char *const atari_keys[] = {"atari_data", NULL};
    static const char *const pc98_keys[] = {"pc98_data", NULL};
    static const char *const snes_keys[] = {"snes_data", NULL};
    static const char *const *const keys_of[MAC_EDITIONS] = {win_keys,  dos_keys,  amiga_keys, atari_keys,
                                                             pc98_keys, snes_keys, music_keys};
    static MacCfg next;
    const char *const *keys;
    char path[MAC_PATH], zip[MAC_PATH];
    char err[1024], text[1024];
    int copied = 0, removed = 0;
    if (ed < 0 || ed >= MAC_EDITIONS) {
        return 0;
    }
    if (!pick(titles[ed], kinds[ed], path)) {
        return 0;                              /* Cancel: nothing changed */
    }
    err[0] = '\0';
    /* GAMEDATA-61: checked, then copied into GameData as the edition's archive, which the next start reads; the
     * location is not kept (an earlier one is removed).  A refusal is said once and the pick ends. */
    if (choice_check(ed, path, err, sizeof err) != 0 || mac_data_import(w, ed, path, zip, &copied, err, sizeof err) != 0) {
        say(err[0] ? err : "The files could not be copied into the GameData folder.", HM_MB_ICONEXCLAMATION);
        return 0;
    }
    next = *cfg;
    for (keys = keys_of[ed]; *keys != NULL; keys++) {
        if (ed == MAC_ED_DOS && strcmp(*keys, "dos_ask") == 0) {
            const char *ask = mac_cfg_get(&next, "dos_ask");
            if (ask == NULL || strcmp(ask, "never") != 0) continue;
        }
        removed += mac_cfg_unset(&next, *keys);
    }
    if (removed > 0 && cfg_commit(cfg, &next) != 0) {
        say("The files are in the GameData folder, but the settings could not be saved.", HM_MB_ICONEXCLAMATION);
    }
    if (ed == MAC_ED_WINDOWS || ed == MAC_ED_DOS || ed == MAC_ED_MUSIC) {
        snprintf(text, sizeof text,
                 copied ? "The files were copied into the GameData folder as %s. Restart Civilization to use them. "
                          "The current game is unchanged."
                        : "The GameData folder already holds these files as %s. Restart Civilization to use them. "
                          "The current game is unchanged.",
                 mac_edition_zip(ed));
    } else {
        snprintf(text, sizeof text,
                 copied ? "The %s files were copied into the GameData folder as %s. Restart Civilization to use them."
                        : "The GameData folder already holds these %s files as %s. Restart Civilization to use them.",
                 mac_edition_name(ed), mac_edition_zip(ed));
    }
    say(text, HM_MB_ICONASTERISK);
    return 1;
}

int mac_locate_options_choose(int source, const MacWhere *w, MacCfg *cfg)
{
    return source == 0 ? mac_locate_edition_choose(MAC_ED_WINDOWS, w, cfg)
         : source == 1 ? mac_locate_edition_choose(MAC_ED_DOS, w, cfg)
         : source == 3 ? mac_locate_edition_choose(MAC_ED_MUSIC, w, cfg)
                       : 0;
}

/* ---- MOD-01 (docs/graphics-mods-record.md): a graphics mod's folder or ZIP -------------------------------------- */
#define MOD_ZIP_MAX (512u * 1024u * 1024u)
#define MOD_DEPTH 8                            /* folders below the chosen one */
#define MOD_ENTRIES 20000                      /* names looked at, folders included */

/* the files of dir and its folders (not through links), each relevant one read whole into m: 0, or -1 with err */
static int mod_walk(const char *dir, int depth, int *seen, Gmod *m, char *err, size_t n)
{
    char path[MAC_PATH];
    DIR *d = opendir(dir);
    struct dirent *e;
    int r = 0;
    if (d == NULL) {
        return 0;
    }
    while (r == 0 && (e = readdir(d)) != NULL) {
        struct stat st;
        size_t k, len = strlen(e->d_name);
        int index, ascii = len <= 12u;
        uint8_t *b = NULL;
        uint32_t size = 0u;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
            continue;
        }
        if (++*seen > MOD_ENTRIES) {
            r = failp(err, n, "The folder %s holds too many files to be a graphics mod.", dir, NULL);
            break;
        }
        if (join(path, dir, e->d_name) != 0 || lstat(path, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (depth < MOD_DEPTH) {
                r = mod_walk(path, depth + 1, seen, m, err, n);
            }
            continue;
        }
        if (!S_ISREG(st.st_mode)) {
            continue;                          /* a link is not followed */
        }
        for (k = 0u; ascii && k < len; k++) {
            ascii = (unsigned char)e->d_name[k] > 0x20 && (unsigned char)e->d_name[k] < 0x7F;
        }
        if (!ascii || gmod_kind(e->d_name, &index) == GMOD_NONE) {
            m->ignored++;                      /* never read */
            continue;
        }
        if (read_file(path, GMOD_FILE_MAX, &b, &size) != 0) {
            r = failp(err, n, "%s cannot be read.", path, NULL);
            break;
        }
        r = gmod_add(m, e->d_name, b, size, err, n);
        free(b);
    }
    closedir(d);
    return r;
}

int mac_mod_open(const char *path, Gmod *m, char *err, size_t n)
{
    char dir[MAC_PATH];
    size_t len = path != NULL ? strlen(path) : 0u;
    int seen = 0;
    int r;
    gmod_init(m);
    if (len == 0u || len >= MAC_PATH) {
        return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    }
    if (is_dir(path)) {
        r = mod_walk(path, 0, &seen, m, err, n);
    } else if (!is_file(path)) {
        return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
    } else if (ends_ci(path, ".zip")) {
        uint8_t *zd = NULL;
        uint32_t zs = 0u;
        if (read_file(path, MOD_ZIP_MAX, &zd, &zs) != 0) {
            return failp(err, n, "The graphics mod %s cannot be read.", path, NULL);
        }
        r = gmod_add_zip(m, zd, zs, err, n);
        free(zd);
    } else {
        /* a file of the mod's folder (the panel picks files): its folder */
        if (parent_of(path, dir) != 0) {
            return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
        }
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

/* ---- CUSTOM-02 (docs/graphics-mods-record.md): a mod's identity ------------------------------------------------- */
#define PACK_MARKER "civ64-modern-pack"          /* manifest.json's format (docs/modern-pack-format.md) */
#define PACK_MANIFEST_MAX (64u * 1024u * 1024u)
#define PACK_ENTRIES 1000000                     /* names looked at in a Modern pack's folder */
#define PACK_CHUNK (1024u * 1024u)

typedef int (*PackFn)(void *ctx, const char *path, const char *name, char *err, size_t n);

static int pack_walk(const char *dir, int depth, int *seen, PackFn fn, void *ctx, char *err, size_t n)
{
    char path[MAC_PATH];
    DIR *d = opendir(dir);
    struct dirent *e;
    int r = 0;
    if (d == NULL) {
        return 0;
    }
    while (r == 0 && (e = readdir(d)) != NULL) {
        struct stat st;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
            continue;
        }
        if (++*seen > PACK_ENTRIES) {
            r = failp(err, n, "The folder %s holds too many files to be a graphics mod.", dir, NULL);
            break;
        }
        if (join(path, dir, e->d_name) != 0) {
            r = failp(err, n, "A file in %s has too long a name.", dir, NULL);
            break;
        }
        if (lstat(path, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (depth < MOD_DEPTH) {
                r = pack_walk(path, depth + 1, seen, fn, ctx, err, n);
            }
            continue;
        }
        if (S_ISREG(st.st_mode)) {
            r = fn(ctx, path, e->d_name, err, n);
        }
    }
    closedir(d);
    return r;
}

static int has_marker(const uint8_t *b, size_t n)
{
    size_t k = sizeof PACK_MARKER - 1u, i;
    for (i = 0u; n >= k && i <= n - k; i++) {
        if (memcmp(b + i, PACK_MARKER, k) == 0) {
            return 1;
        }
    }
    return 0;
}

/* a folder's manifest.json holding the marker: its path into ctx (the shallowest) */
typedef struct PackFind {
    char path[MAC_PATH];
    size_t depth;                               /* separators in path; SIZE_MAX none yet */
} PackFind;

static int manifest_cb(void *ctx, const char *path, const char *name, char *err, size_t n)
{
    PackFind *f = (PackFind *)ctx;
    uint8_t *b = NULL;
    uint32_t size = 0u;
    size_t depth = 0u;
    const char *q;
    (void)err;
    (void)n;
    if (strcasecmp(name, "manifest.json") != 0 || read_file(path, PACK_MANIFEST_MAX, &b, &size) != 0) {
        return 0;
    }
    for (q = path; *q != '\0'; q++) {
        depth += *q == '/';
    }
    if (has_marker(b, size) && depth < f->depth) {
        strcpy(f->path, path);
        f->depth = depth;
    }
    free(b);
    return 0;
}

/* a file's SHA-256, read in chunks: 0, or -1 */
static int hash_file(const char *path, uint8_t sha[32])
{
    Sha256 c;
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    size_t got;
    int ok = 1;
    if (f == NULL) {
        return -1;
    }
    buf = (uint8_t *)malloc(PACK_CHUNK);
    if (buf == NULL) {
        fclose(f);
        return -1;
    }
    sha256_init(&c);
    while ((got = fread(buf, 1u, PACK_CHUNK, f)) > 0u) {
        sha256_update(&c, buf, got);
    }
    ok = !ferror(f);
    fclose(f);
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
    char prefix[MAC_PATH];                      /* in a ZIP: the manifest's folder, "" or "dir/" */
    char dir[MAC_PATH];                         /* a folder: the manifest's folder */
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
        char full[MAC_PATH * 2];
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
        char path[MAC_PATH];
        if (strstr(name, "..") != NULL || join(path, r->dir, name) != 0 || !is_file(path)) {
            return;
        }
        if (hash_file(path, sha) != 0) {
            snprintf(r->err, sizeof r->err, "A file of the Modern pack cannot be read: %s", name);
            return;
        }
    }
    gmodid_add_path(r->id, name, sha);
}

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

/* a ZIP's Modern identity: 1 with manifest.json and its referenced files in id, 0 (not a Modern pack), -1 with err */
static int pack_zip(const char *path, GmodId *id, char *err, size_t n)
{
    static ZipfArchive z;                       /* one at a time */
    static PackRefs r;
    char zerr[600];
    uint64_t e;
    int64_t best = -1;
    size_t best_depth = (size_t)-1;
    uint8_t *json = NULL;
    size_t len = 0u;
    int ret;
    if (zipf_open(&z, path, zerr, sizeof zerr) != 0) {
        snprintf(err, n, "%s", zerr);
        return -1;
    }
    for (e = 0u; e < z.count; e++) {          /* the shallowest manifest.json holding the marker (pmod_pack's) */
        const char *nm = z.e[e].name;
        size_t nl = strlen(nm), depth = 0u, j;
        uint8_t *d = NULL;
        size_t dl = 0u;
        if (z.e[e].is_dir || nl < 13u || strcasecmp(nm + nl - 13u, "manifest.json") != 0 ||
            (nl > 13u && nm[nl - 14u] != '/')) {
            continue;
        }
        for (j = 0u; j < nl; j++) {
            depth += nm[j] == '/';
        }
        if (depth >= best_depth || zipf_read(&z, e, &d, &dl, zerr, sizeof zerr) != 0) {
            continue;
        }
        if (has_marker(d, dl)) {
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
        if (pl >= sizeof r.prefix) pl = sizeof r.prefix - 1u;
        memcpy(r.prefix, z.e[best].name, pl);
        r.prefix[pl] = '\0';
    }
    ret = pack_refs(&r, json, len, err, n) == 0 ? 1 : -1;
    host_free(json);
    zipf_close(&z);
    return ret;
}

int mac_mod_identity(const char *path, GmodId *id, char *err, size_t n)
{
    char dir[MAC_PATH];
    size_t len = path != NULL ? strlen(path) : 0u;
    int modern = 0, seen = 0, r;
    gmodid_free(id);
    if (len == 0u || len >= MAC_PATH) {
        return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    }
    if (is_file(path) && ends_ci(path, ".zip")) {
        modern = pack_zip(path, id, err, n);
        if (modern < 0) {
            gmodid_free(id);
            return -1;
        }
    } else if (is_dir(path) || is_file(path)) {
        static PackFind f;
        if (is_dir(path)) {
            strcpy(dir, path);
        } else if (parent_of(path, dir) != 0) {   /* a file of the mod's folder: its folder (mac_mod_open) */
            return failp(err, n, "The graphics mod %s cannot be found.", path, NULL);
        }
        f.path[0] = '\0';
        f.depth = (size_t)-1;
        if (pack_walk(dir, 0, &seen, manifest_cb, &f, err, n) < 0) {
            return -1;
        }
        if (f.path[0] != '\0') {
            static PackRefs refs;
            uint8_t *json = NULL;
            uint32_t jl = 0u;
            char *slash;
            modern = 1;
            memset(&refs, 0, sizeof refs);
            refs.id = id;
            strcpy(refs.dir, f.path);
            slash = strrchr(refs.dir, '/');
            if (slash != NULL) {
                *slash = '\0';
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
        /* a CivWin or CivDOS mod: the files mac_mod_open reads (the run's gmod notes kept as they were) */
        Gmod *m = (Gmod *)host_alloc(sizeof *m);
        char *notes = (char *)host_alloc(GMOD_NOTES);
        memcpy(notes, gmod_notes(), strlen(gmod_notes()) + 1u);
        r = mac_mod_open(path, m, err, n);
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

int mac_mod_pack_root(const char *path, char out[MAC_PATH])
{
    static PackFind f;
    char dir[MAC_PATH];
    char err[256];
    char *slash;
    int seen = 0;
    size_t len = path != NULL ? strlen(path) : 0u;
    out[0] = '\0';
    if (len == 0u || len >= MAC_PATH) {
        return -1;
    }
    if (is_file(path) && ends_ci(path, ".zip")) {
        strcpy(out, path);                      /* pmod_pack_open finds the ZIP's shallowest manifest.json itself */
        return 0;
    }
    if (is_dir(path)) {
        strcpy(dir, path);
    } else if (!is_file(path) || parent_of(path, dir) != 0) {
        return -1;
    }
    f.path[0] = '\0';
    f.depth = (size_t)-1;
    if (pack_walk(dir, 0, &seen, manifest_cb, &f, err, sizeof err) < 0 || f.path[0] == '\0') {
        return -1;
    }
    strcpy(out, f.path);
    slash = strrchr(out, '/');
    if (slash != NULL) {
        *slash = '\0';
    }
    return 0;
}

/* ---- MODERN-59 (civ64_locate.c civ64_mod_import): a mod copied into GameData as one archive -------------------- */
typedef struct ZipDir {
    ZipW *z;
    size_t root_len;                             /* the root's length with its separator */
} ZipDir;

static int zipdir_cb(void *ctx, const char *path, const char *name, char *err, size_t n)
{
    ZipDir *d = (ZipDir *)ctx;
    (void)name;
    (void)err;
    (void)n;
    zw_add(d->z, path + d->root_len, NULL, 0u, path);
    return d->z->bad ? -1 : 0;
}

/* stem of path's last component (".zip" dropped), with characters a file name should not hold replaced */
static void import_stem(const char *path, char *out, size_t cap)
{
    const char *s = path;
    const char *p;
    size_t k, len;
    for (p = path; *p; p++) {
        if (*p == '/' && p[1] != '\0') s = p + 1;
    }
    len = strlen(s);
    while (len > 0u && s[len - 1u] == '/') len--;
    if (len > 4u && strncasecmp(s + len - 4u, ".zip", 4) == 0) len -= 4u;
    if (len > 80u) len = 80u;
    if (len >= cap) len = cap - 1u;
    for (k = 0u; k < len; k++) {
        char c = s[k];
        out[k] = (unsigned char)c < 0x20 || strchr("<>:\"/\\|?*", c) != NULL ? '_' : c;
    }
    out[k] = '\0';
    if (k == 0u) snprintf(out, cap, "mod");
}

static int same_id(const GmodId *a, const GmodId *b)
{
    return a->count > 0u && gmodid_subset(a, b) && gmodid_subset(b, a);
}

/* a file copied as it is: 0, or -1 */
static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    FILE *out;
    uint8_t *buf;
    size_t got;
    int ok = 1;
    if (in == NULL) return -1;
    out = fopen(to, "wb");
    buf = (uint8_t *)malloc(IMPORT_CHUNK);
    if (out == NULL || buf == NULL) {
        if (out != NULL) fclose(out);
        fclose(in);
        free(buf);
        return -1;
    }
    while (ok && (got = fread(buf, 1u, IMPORT_CHUNK, in)) > 0u) {
        ok = fwrite(buf, 1u, got, out) == got;
    }
    ok = ok && !ferror(in) && fflush(out) == 0 && fsync(fileno(out)) == 0;
    ok = fclose(out) == 0 && ok;
    fclose(in);
    free(buf);
    return ok ? 0 : -1;
}

int mac_mod_import(const MacWhere *w, const char *path, const GmodId *id, char out[MAC_PATH], char rel[MAC_PATH],
                   int *copied, char *err, size_t n)
{
    char gd[MAC_PATH], src[MAC_PATH], stem[MAC_PATH], name[MAC_PATH], tmp[MAC_PATH];
    int modern = (gmodid_kind(id) & GMODID_MODERN) != 0;
    size_t len = path != NULL ? strlen(path) : 0u;
    int zip = len > 4u && ends_ci(path, ".zip") && is_file(path);
    int k;
    out[0] = rel[0] = '\0';
    *copied = 0;
    if (len == 0u || len >= MAC_PATH) return failp(err, n, "The graphics mod's name is empty or too long.", NULL, NULL);
    /* GameData in the per-user folder, made when missing */
    if (w->user_root[0] == '\0' ||
        (!find_name(w->user_root, "gamedata", 1, gd) && join(gd, w->user_root, MAC_GAMEDATA) != 0)) {
        return failp(err, n, "The per-user folder for GameData cannot be found (%s).", w->user_root, NULL);
    }
    if ((mkdir(w->user_root, 0755) != 0 && errno != EEXIST) || !writable_dir(gd)) {
        return failp(err, n,
                     "The mod could not be copied: the GameData folder in %s cannot be written. Copy the mod there "
                     "yourself.",
                     w->user_root, NULL);
    }
    /* already a file in GameData: used where it is */
    if (zip && parent_of(path, src) == 0 && same_path(src, gd)) {
        strcpy(out, path);
        snprintf(rel, MAC_PATH, "%s/%s", MAC_GAMEDATA, base_of(path));
        return 0;
    }
    /* the archive's name: Civ-Modern.zip for a Modern pack, else Mod-<name>.zip; one already there holding the same
     * mod is used again, another one gets " (2)", " (3)"... */
    if (modern) {
        snprintf(stem, sizeof stem, "Civ-Modern");
    } else {
        char base[MAC_PATH];
        snprintf(src, sizeof src, "%s", path);
        if (!zip && is_file(src) && parent_of(path, src) != 0) {   /* a file of the mod's folder: the folder's name */
            snprintf(src, sizeof src, "%s", path);
        }
        import_stem(src, base, 96u);
        snprintf(stem, sizeof stem, "Mod-%s", base);
    }
    for (k = 1; k < 100; k++) {
        GmodId there;
        char e2[256];
        if (k == 1) snprintf(name, sizeof name, "%s.zip", stem);
        else snprintf(name, sizeof name, "%s (%d).zip", stem, k);
        if (join(out, gd, name) != 0) return failp(err, n, "The folder %s has too long a name.", gd, NULL);
        if (!is_file(out) && !is_dir(out)) break;
        gmodid_init(&there);
        if (is_file(out) && mac_mod_identity(out, &there, e2, sizeof e2) == 0 && same_id(&there, id)) {
            gmodid_free(&there);
            snprintf(rel, MAC_PATH, "%s/%s", MAC_GAMEDATA, name);
            return 0;                           /* the same mod is there already */
        }
        gmodid_free(&there);
    }
    if (k >= 100) return failp(err, n, "GameData in %s holds too many copies of this mod's name.", w->user_root, NULL);
    if (join(tmp, gd, "civ64-import-partial.zip") != 0) return failp(err, n, "The folder %s has too long a name.", gd, NULL);
    (void)unlink(tmp);
    if (zip) {
        if (copy_file(path, tmp) != 0) {        /* a ZIP: copied as it is */
            (void)unlink(tmp);
            return failp(err, n, "The mod could not be copied into GameData in %s (the disk may be full).", w->user_root,
                         NULL);
        }
    } else {
        ZipW z;
        memset(&z, 0, sizeof z);
        z.h = fopen(tmp, "w+b");
        if (z.h == NULL) {
            return failp(err, n, "A file cannot be made in GameData in %s.", w->user_root, NULL);
        }
        z.buf = (uint8_t *)malloc(IMPORT_CHUNK);
        if (z.buf == NULL) z.bad = 1;
        if (modern) {
            /* the pack's root folder (its shallowest manifest.json) and everything below it */
            ZipDir d;
            int seen = 0;
            char e2[512];
            char root[MAC_PATH];
            if (!z.bad && mac_mod_pack_root(path, root) == 0) {
                d.z = &z;
                d.root_len = strlen(root) + 1u;
                if (pack_walk(root, 0, &seen, zipdir_cb, &d, e2, sizeof e2) != 0) z.bad = 1;
            } else {
                z.bad = 1;
            }
        } else {
            /* a CivWin or CivDOS mod's folder (or a file of it): the files civ64 reads from it */
            Gmod *m = (Gmod *)host_alloc(sizeof *m);
            char e2[600];
            gmod_init(m);
            if (!z.bad && mac_mod_open(path, m, e2, sizeof e2) == 0) {
                int i;
                for (i = 0; i < m->count; i++) zw_add(&z, m->files[i].name, m->files[i].data, m->files[i].size, NULL);
                gmod_free(m);
            } else {
                z.bad = 1;
            }
            host_free(m);
        }
        zw_end(&z);
        zw_close(&z);
        free(z.buf);
        free(z.cd);
        if (z.bad) {
            (void)unlink(tmp);
            return failp(err, n,
                         z.too_big ? "The mod is too large to be put into one archive by civ64 (more than 4 GB or "
                                     "65,535 files). Make a ZIP of it yourself and add that ZIP."
                                   : "The mod could not be copied into GameData in %s (the disk may be full).",
                         w->user_root, NULL);
        }
    }
    /* the copy checked: the same mod */
    {
        GmodId got;
        char e2[600];
        gmodid_init(&got);
        if (mac_mod_identity(tmp, &got, e2, sizeof e2) != 0 || !same_id(&got, id)) {
            gmodid_free(&got);
            (void)unlink(tmp);
            return failp(err, n, "The copy of the mod in GameData in %s does not match the mod; nothing was added.",
                         w->user_root, NULL);
        }
        gmodid_free(&got);
    }
    if (is_file(out) || is_dir(out) || rename(tmp, out) != 0) {   /* never over another file (MoveFileEx without replace) */
        (void)unlink(tmp);
        return failp(err, n, "The copy of the mod could not be named in GameData in %s.", w->user_root, NULL);
    }
    snprintf(rel, MAC_PATH, "%s/%s", MAC_GAMEDATA, name);
    *copied = 1;
    return 0;
}
