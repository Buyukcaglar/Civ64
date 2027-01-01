/*
 * host_headless.c - headless back end: host services for tests and the harness.
 * Back-end code: may use the C library (stdio/stdlib) and the MSVC low-level I/O functions; the
 * portable layers may not.
 */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../../platform/w16/clock.h"           /* extension TLD: chooser_line */
#include "../../platform/w16/host.h"
#include "../../platform/w16/sha256.h"
#include "../../platform/w16/w16_int.h"         /* extension TLD: chooser_line */
#include "../../present/gmod.h"                 /* MOD-02 */
#include "../../present/input.h"
#include "../../present/map/pmap.h"             /* extension TLD: chooser_line */
#include "../../present/present.h"
#include "../../present/slots.h"
#include "../../res/zip.h"
#include "host_headless.h"

/* MODERN-24: the Win32 pool's calls (the end of this file) and the allocations' count (atomic: the pool's threads
 * allocate) */
static void hh_count(long d);
int hp_win_threads(void);
void hp_win_run(int n, void (*fn)(void *arg, int i), void *arg);
void hp_win_lock(int k);
void hp_win_unlock(int k);
void hp_win_set(int threads);
int hp_win_start(int n, void (*fn)(void *arg, int i), void *arg);
int hp_win_busy(void);
void hp_win_wait(void);
int hp_win_stop(void);

#define HH_MAX_FILES 64

static char g_datadir[1024];
static int g_fds[HH_MAX_FILES];
static int g_fds_init;
static uint64_t g_now_us;
static HostEvent g_events[1024];
static int g_ev_head, g_ev_tail;
static HostDateTime g_datetime = {1992, 1, 1, 3, 12, 0, 0, 0};   /* Wednesday, 1 Jan 1992 */
int hh_fault_count;
int hh_fault_kind;
uint32_t hh_fault_address;
uint32_t hh_fault_site;
jmp_buf *hh_fault_jmp;
char hh_fault_what[256];
int hh_exit_count;
int hh_exit_code;
jmp_buf *hh_exit_jmp;
long hh_live_allocs;
uint32_t hh_frame_count;
char hh_last_frame_sha[65];
void (*hh_frame_fn)(uint32_t index, const char *sha256hex);
void (*hh_trace_fn)(const char *kind, uint32_t a, uint32_t b, const char *text);

void hh_set_datadir(const char *dir)
{
    strncpy(g_datadir, dir, sizeof g_datadir - 1);
    g_datadir[sizeof g_datadir - 1] = '\0';
}

void hh_set_datetime(const HostDateTime *t)
{
    g_datetime = *t;
}

void *host_alloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (p == NULL) {
        fprintf(stderr, "host_alloc(%zu) failed\n", n);
        exit(4);
    }
    hh_count(1);
    return p;
}

void host_free(void *p)
{
    if (p != NULL) {
        hh_count(-1);
    }
    free(p);
}

/* MODERN-18 (host.h): no worker thread; the presentation decodes on the core's thread, as always */
int host_worker_start(void (*fn)(void *arg), void *arg)
{
    (void)fn;
    (void)arg;
    return -1;
}

void host_worker_join(void)
{
}

void host_worker_lock(void)
{
}

void host_worker_unlock(void)
{
}

void host_worker_nap(void)
{
}

void host_worker_urge(int on)
{
    (void)on;
}

/* MODERN-24 (host.h): one thread, the caller's: the calls in order; with host_headless_par (test_pmod) the Win32
 * pool of civ64.exe (platform/win32/host_par.inc, included at the end of this file) */
static int g_hh_par;

void host_headless_par(int threads)
{
    if (threads > 1) {
        hp_win_set(threads);
    }
    g_hh_par = threads > 1 ? threads : 0;
}

int host_par_threads(void)
{
    return g_hh_par > 1 ? hp_win_threads() : 1;
}

void host_par_run(int n, void (*fn)(void *arg, int i), void *arg)
{
    int i;
    if (g_hh_par > 1) {
        hp_win_run(n, fn, arg);
        return;
    }
    for (i = 0; i < n && fn != NULL; i++) {
        fn(arg, i);
    }
}

/* MODERN-26 (host.h): no start headless, the caller runs host_par_run (the same calls, the outputs unchanged); with
 * host_headless_par_async (test_pmod) the Win32 pool's */
static int g_hh_async;

void host_headless_par_async(int on)
{
    g_hh_async = on != 0;
}

int host_par_start(int n, void (*fn)(void *arg, int i), void *arg)
{
    if (g_hh_par > 1 && g_hh_async) {
        return hp_win_start(n, fn, arg);
    }
    return -1;
}

int host_par_busy(void)
{
    return hp_win_busy();
}

int host_par_stop(void)
{
    return hp_win_stop();
}

void host_par_wait(void)
{
    hp_win_wait();
}

void host_par_lock(int k)
{
    if (g_hh_par > 1) {
        hp_win_lock(k);
    }
}

void host_par_unlock(int k)
{
    if (g_hh_par > 1) {
        hp_win_unlock(k);
    }
}

void host_fault(int kind, uint32_t address, uint32_t site, const char *what)
{
    hh_fault_count++;
    hh_fault_kind = kind;
    hh_fault_address = address;
    hh_fault_site = site;
    snprintf(hh_fault_what, sizeof hh_fault_what, "%s", what ? what : "");
    if (hh_fault_jmp != NULL) {
        longjmp(*hh_fault_jmp, 1);
    }
    fprintf(stderr, "FAULT kind=%d address=%04X:%04X site=%04X:%04X: %s\n", kind,
            (unsigned)(address >> 16), (unsigned)(address & 0xFFFFu), (unsigned)(site >> 16),
            (unsigned)(site & 0xFFFFu), what ? what : "");
    exit(3);
}

void host_exit(int code)
{
    hh_exit_count++;
    hh_exit_code = code;
    if (hh_exit_jmp != NULL) {
        longjmp(*hh_exit_jmp, 1);
    }
    fprintf(stderr, "[exit] code %d\n", code);
    exit(code);
}

void host_log(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
}

/* Function coverage (checked build): appended to coverage-<program>.txt beside the program
 * (claude/port/build/x64/<variant>/), one "SSSS:OOOO name" line per report; test.cmd deletes
 * the files before a test run and merges them after it (tests/coverage.py). */
void host_coverage(uint32_t addr, const char *name)
{
    static FILE *f;
    static int opened;
    if (!opened) {
        char *prog = NULL;
        char path[1100];
        const char *slash;
        const char *dot;
        opened = 1;
        if (_get_pgmptr(&prog) != 0 || prog == NULL) {
            return;
        }
        slash = strrchr(prog, '\\');
        dot = strrchr(prog, '.');
        if (slash == NULL) {
            return;
        }
        if (dot == NULL || dot < slash) {      /* unit MAC0: a macOS program has no extension */
            dot = prog + strlen(prog);
        }
        snprintf(path, sizeof path, "%.*scoverage-%.*s.txt", (int)(slash + 1 - prog), prog,
                 (int)(dot - slash - 1), slash + 1);
        f = fopen(path, "a");
    }
    if (f != NULL) {
        fprintf(f, "%04X:%04X %s\n", (unsigned)(addr >> 16), (unsigned)(addr & 0xFFFFu),
                name != NULL ? name : "?");
    }
}

/* ---- files: the data directory only (names arrive validated as 8.3 by the virtual DOS) ------- */
static void path_of(const char *rel, char *out, size_t n)
{
    size_t i;
    snprintf(out, n, "%s\\%s", g_datadir, rel);
    for (i = 0; out[i]; i++) {
        if (out[i] == '/') {
            out[i] = '\\';
        }
    }
}

static int slot_of(int fid)
{
    if (fid < 0 || fid >= HH_MAX_FILES || !g_fds_init || g_fds[fid] < 0) {
        return -1;
    }
    return g_fds[fid];
}

/* ---- extension SL (begin): host_data_list's times (host.h) -------------------------------------------------- */
/* a file's time: hh_data_set_time's, else the order of the run's opens of it for writing, else 0 (the files of
   the run directory's copy then sort by name); never the file system's, so that a run does not depend on it */
#define HH_SL_NAMES 64
static struct {
    char name[13];
    uint64_t t;
} g_sl_set[16], g_sl_wr[HH_SL_NAMES];
static int g_sl_nset, g_sl_nwr;
static uint64_t g_sl_seq;

static const char *sl_base(const char *rel)
{
    const char *b = rel;
    const char *s;
    for (s = rel; *s != '\0'; s++) {
        if (*s == '\\' || *s == '/' || *s == ':') {
            b = s + 1;
        }
    }
    return b;
}

static void sl_stamp(const char *rel)
{
    const char *b = sl_base(rel);
    int i;
    if (strlen(b) > 12u) {
        return;
    }
    for (i = 0; i < g_sl_nwr; i++) {
        if (_stricmp(g_sl_wr[i].name, b) == 0) {
            g_sl_wr[i].t = ++g_sl_seq;
            return;
        }
    }
    if (g_sl_nwr < HH_SL_NAMES) {
        strcpy(g_sl_wr[g_sl_nwr].name, b);
        g_sl_wr[g_sl_nwr++].t = ++g_sl_seq;
    }
}

void hh_data_set_time(const char *name, uint64_t t)
{
    int i;
    if (name == NULL) {
        g_sl_nset = 0;
        return;
    }
    for (i = 0; i < g_sl_nset; i++) {
        if (_stricmp(g_sl_set[i].name, name) == 0) {
            if (t == 0u) {
                g_sl_set[i] = g_sl_set[--g_sl_nset];
            } else {
                g_sl_set[i].t = t;
            }
            return;
        }
    }
    if (t != 0u && g_sl_nset < 16 && strlen(name) <= 12u) {
        strcpy(g_sl_set[g_sl_nset].name, name);
        g_sl_set[g_sl_nset++].t = t;
    }
}

static uint64_t sl_time(const char *name)
{
    int i;
    for (i = 0; i < g_sl_nset; i++) {
        if (_stricmp(g_sl_set[i].name, name) == 0) {
            return g_sl_set[i].t;
        }
    }
    for (i = 0; i < g_sl_nwr; i++) {
        if (_stricmp(g_sl_wr[i].name, name) == 0) {
            return g_sl_wr[i].t;
        }
    }
    return 0u;
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

/* ---- MOD-02 (begin): the merged CivData files of the active graphics mod (present/gmod.h), files in memory ---- */
#define HH_MEM_FD (-2)                         /* g_fds[i] of a file in memory */
static uint8_t *g_mem[HH_MAX_FILES];           /* malloc */
static uint32_t g_mem_size[HH_MAX_FILES];
static uint32_t g_mem_pos[HH_MAX_FILES];

static int data_read_plain(const char *name, uint8_t *buf, uint32_t cap, uint32_t *size);

static int mem_of(int fid)
{
    return fid >= 0 && fid < HH_MAX_FILES && g_fds_init && g_fds[fid] == HH_MEM_FD ? fid : -1;
}

/* civdataN.rsc of the active mod opened read only: its id, -1 for none (the plain path then) */
static int mem_open(const char *relpath)
{
    uint8_t *img = NULL;
    uint32_t n = 0u;
    int i, k = gmod_rsc_index(relpath);
    if (k < 0 || !gmod_rsc_read(k, relpath, data_read_plain, &img, &n)) {
        return -1;
    }
    for (i = 0; i < HH_MAX_FILES && g_fds[i] != -1; i++) {
    }
    if (i == HH_MAX_FILES || (g_mem[i] = (uint8_t *)malloc(n)) == NULL) {
        host_free(img);
        return -2;
    }
    memcpy(g_mem[i], img, n);
    host_free(img);
    g_mem_size[i] = n;
    g_mem_pos[i] = 0u;
    g_fds[i] = HH_MEM_FD;
    return i;
}
/* ---- MOD-02 (end) ---- */

int host_file_open(const char *relpath, int mode, int create, int truncate)
{
    char p[1400];
    int i;
    int fd;
    int flags = _O_BINARY;
    if (!g_fds_init) {
        for (i = 0; i < HH_MAX_FILES; i++) {
            g_fds[i] = -1;
        }
        g_fds_init = 1;
    }
    if (mode == HOST_OPEN_READ && !create && !truncate && (i = mem_open(relpath)) != -1) {
        return i >= 0 ? i : -1;                /* MOD-02 */
    }
    path_of(relpath, p, sizeof p);
    flags |= (mode == HOST_OPEN_READ) ? _O_RDONLY : (mode == HOST_OPEN_WRITE) ? _O_WRONLY : _O_RDWR;
    if (create) {
        flags |= _O_CREAT;
    }
    if (truncate) {
        flags |= _O_TRUNC;
    }
    fd = _open(p, flags, _S_IREAD | _S_IWRITE);
    if (fd < 0) {
        return -1;
    }
    if (mode != HOST_OPEN_READ) {
        sl_stamp(relpath);                     /* extension SL: host_data_list's time */
    }
    for (i = 0; i < HH_MAX_FILES; i++) {
        if (g_fds[i] == -1) {
            g_fds[i] = fd;
            return i;
        }
    }
    _close(fd);
    return -1;
}

int32_t host_file_read(int fid, void *buf, uint32_t n)
{
    int fd = slot_of(fid);
    int m = mem_of(fid);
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
    return (int32_t)_read(fd, buf, n);
}

int32_t host_file_write(int fid, const void *buf, uint32_t n)
{
    int fd = slot_of(fid);
    if (fd < 0) {
        return -1;                             /* MOD-02: a file in memory is read only */
    }
    return (int32_t)_write(fd, buf, n);
}

int32_t host_file_seek(int fid, int32_t off, int whence)
{
    int fd = slot_of(fid);
    int m = mem_of(fid);
    long r;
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
    r = _lseek(fd, off, whence == 1 ? SEEK_CUR : whence == 2 ? SEEK_END : SEEK_SET);
    return (int32_t)r;
}

int32_t host_file_size(int fid)
{
    int fd = slot_of(fid);
    int m = mem_of(fid);
    if (m >= 0) {
        return (int32_t)g_mem_size[m];
    }
    if (fd < 0) {
        return -1;
    }
    return (int32_t)_filelength(fd);
}

int host_file_truncate(int fid)
{
    int fd = slot_of(fid);
    long pos;
    if (fd < 0) {
        return -1;
    }
    pos = _lseek(fd, 0, SEEK_CUR);
    return (pos >= 0 && _chsize_s(fd, pos) == 0) ? 0 : -1;
}

int host_file_close(int fid)
{
    int fd = slot_of(fid);
    int m = mem_of(fid);
    if (m >= 0) {
        free(g_mem[m]);                        /* MOD-02 */
        g_mem[m] = NULL;
        g_fds[m] = -1;
        return 0;
    }
    if (fd < 0) {
        return -1;
    }
    _close(fd);
    g_fds[fid] = -1;
    return 0;
}

int host_file_exists(const char *relpath)
{
    char p[1400];
    struct _stat st;
    path_of(relpath, p, sizeof p);
    return _stat(p, &st) == 0 && (st.st_mode & _S_IFREG) ? 1 : 0;
}

int host_file_delete(const char *relpath)
{
    char p[1400];
    path_of(relpath, p, sizeof p);
    return remove(p) == 0 ? 0 : -1;
}

int host_dir_list(const char *reldir, const char *pattern, char (*names)[13], int max)
{
    (void)reldir;
    (void)pattern;
    (void)names;
    (void)max;
    return 0;
}

/* ---- the DOS version's files (extension D2; ext-d1-draft-E.md E.3.2): read only ---------------- */
static char g_dos_dir[1024];             /* a folder source, or "" */
static uint8_t *g_dos_zip_owned;         /* the bytes of a ZIP read by hh_set_dos_source (malloc) */
static ZipArchive g_dos_zip;
static int g_dos_has_zip;
static char g_dos_prefix[ZIP_MAX_NAME + 1u];   /* the folder of CIV.EXE in the ZIP, with its '/' */
static char g_dos_where[1024];
static struct {
    char name[13];
    int kind;
} g_dos_inject[16];
static int g_dos_ninject;

static void dos_clear(void)
{
    if (g_dos_has_zip) {
        zip_close(&g_dos_zip);
    }
    free(g_dos_zip_owned);
    g_dos_zip_owned = NULL;
    g_dos_has_zip = 0;
    g_dos_dir[0] = '\0';
    g_dos_prefix[0] = '\0';
    g_dos_where[0] = '\0';
}

int hh_set_dos_zip(const uint8_t *data, uint32_t size, const char *where)
{
    char err[400];
    size_t prefix = 0u;
    int i;
    dos_clear();
    if (data == NULL || where == NULL || strlen(where) >= sizeof g_dos_where) {
        return -1;
    }
    if (zip_open(&g_dos_zip, data, size, err, sizeof err) != 0) {
        return -1;
    }
    i = zip_find_base(&g_dos_zip, "civ.exe", &prefix);
    if (i == -1) {
        i = zip_find_base(&g_dos_zip, "civ_unp.exe", &prefix);  /* E.5.3, headless only */
    }
    if (i < 0 || prefix > ZIP_MAX_NAME) {
        zip_close(&g_dos_zip);
        return -1;
    }
    memcpy(g_dos_prefix, g_dos_zip.entries[i].name, prefix);
    g_dos_prefix[prefix] = '\0';
    g_dos_has_zip = 1;
    strcpy(g_dos_where, where);
    return 0;
}

int hh_set_dos_source(const char *path)
{
    size_t n;
    struct _stat st;
    dos_clear();
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    n = strlen(path);
    if (n >= sizeof g_dos_where) {
        return -1;
    }
    if (n > 4u && _stricmp(path + n - 4u, ".zip") == 0) {
        uint8_t *d = NULL;
        uint32_t size = 0u;
        if (hh_read_file(path, &d, &size) != 0) {
            free(d);
            return -1;
        }
        if (hh_set_dos_zip(d, size, path) != 0) {
            free(d);
            return -1;
        }
        g_dos_zip_owned = d;
        return 0;
    }
    if (_stat(path, &st) != 0 || (st.st_mode & _S_IFDIR) == 0) {
        return -1;
    }
    strcpy(g_dos_dir, path);
    strcpy(g_dos_where, path);
    return 0;
}

void hh_dos_inject(const char *name, int kind)
{
    int i;
    if (name == NULL) {
        g_dos_ninject = 0;
        return;
    }
    for (i = 0; i < g_dos_ninject; i++) {
        if (_stricmp(g_dos_inject[i].name, name) == 0) {
            g_dos_inject[i].kind = kind;
            return;
        }
    }
    if (g_dos_ninject < (int)(sizeof g_dos_inject / sizeof g_dos_inject[0]) && strlen(name) < 13u) {
        strcpy(g_dos_inject[g_dos_ninject].name, name);
        g_dos_inject[g_dos_ninject].kind = kind;
        g_dos_ninject++;
    }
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
    int kind = 0, i;
    if (!g_dos_has_zip && g_dos_dir[0] == '\0') {
        return HOST_DOS_NONE;
    }
    if (name == NULL || !dos_plain_name(name)) {
        return HOST_DOS_MISSING;
    }
    for (i = 0; i < g_dos_ninject; i++) {
        if (_stricmp(g_dos_inject[i].name, name) == 0) {
            kind = g_dos_inject[i].kind;
        }
    }
    if (kind == HH_DOS_MISSING || kind == HH_DOS_SIZE || kind == HH_DOS_ERROR) {
        return kind == HH_DOS_MISSING ? HOST_DOS_MISSING : kind == HH_DOS_SIZE ? HOST_DOS_SIZE
                                                                                 : HOST_DOS_ERROR;
    }
    if (g_dos_has_zip) {
        char full[ZIP_MAX_NAME + 16u];
        char err[400];
        int e;
        snprintf(full, sizeof full, "%s%s", g_dos_prefix, name);
        e = zip_find(&g_dos_zip, full);
        if (e < 0 || g_dos_zip.entries[e].is_dir) {
            return HOST_DOS_MISSING;
        }
        if (g_dos_zip.entries[e].usize != size) {
            return HOST_DOS_SIZE;
        }
        if (zip_extract(&g_dos_zip, (uint32_t)e, buf, err, sizeof err) != 0) {
            return HOST_DOS_ERROR;
        }
    } else {
        char path[1100];
        struct _stat st;
        uint32_t got = 0u;
        int fd;
        snprintf(path, sizeof path, "%s\\%s", g_dos_dir, name);
        if (_stat(path, &st) != 0 || (st.st_mode & _S_IFDIR) != 0) {
            return HOST_DOS_MISSING;
        }
        if ((uint64_t)st.st_size != size) {
            return HOST_DOS_SIZE;
        }
        fd = _open(path, _O_RDONLY | _O_BINARY);
        if (fd < 0) {
            return HOST_DOS_ERROR;
        }
        if (_filelength(fd) != (long)size) {
            _close(fd);
            return HOST_DOS_SIZE;
        }
        while (got < size) {
            unsigned want = size - got > 0x10000u ? 0x10000u : (unsigned)(size - got);
            int r = _read(fd, buf + got, want);
            if (r <= 0) {
                _close(fd);
                return HOST_DOS_ERROR;
            }
            got += (uint32_t)r;
        }
        _close(fd);
    }
    if (kind == HH_DOS_FLIP && size > 0u) {
        buf[size / 2u] ^= 0x01u;
    }
    return HOST_DOS_OK;
}

const char *host_dos_where(void)
{
    return g_dos_where;
}

/* ---- extension BS1 (begin): the data directory's files for the presentation (host.h) ---------- */
/* host_data_read: a plain 8.3 name in g_datadir (the run directory; Windows compares names ignoring
 * case), read only (_O_RDONLY), whole when it fits; hh_data_inject's faults for the tests */
static struct {
    char name[13];
    int kind;
} g_data_inject[8];
static int g_data_ninject;

void hh_data_inject(const char *name, int kind)
{
    int i;
    if (name == NULL) {
        g_data_ninject = 0;
        return;
    }
    for (i = 0; i < g_data_ninject; i++) {
        if (_stricmp(g_data_inject[i].name, name) == 0) {
            g_data_inject[i].kind = kind;
            return;
        }
    }
    if (g_data_ninject < (int)(sizeof g_data_inject / sizeof g_data_inject[0]) && strlen(name) < 13u) {
        strcpy(g_data_inject[g_data_ninject].name, name);
        g_data_inject[g_data_ninject].kind = kind;
        g_data_ninject++;
    }
}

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
    char path[1100];
    struct _stat st;
    uint32_t n, got = 0u;
    int kind = 0, i, fd;
    if (size != NULL) {
        *size = 0u;
    }
    if (g_datadir[0] == '\0' || name == NULL || !dos_plain_name(name)) {
        return HOST_DATA_MISSING;
    }
    for (i = 0; i < g_data_ninject; i++) {
        if (_stricmp(g_data_inject[i].name, name) == 0) {
            kind = g_data_inject[i].kind;
        }
    }
    if (kind == HH_DOS_MISSING) {
        return HOST_DATA_MISSING;
    }
    if (kind == HH_DOS_ERROR) {
        return HOST_DATA_ERROR;
    }
    snprintf(path, sizeof path, "%s\\%s", g_datadir, name);
    if (_stat(path, &st) != 0 || (st.st_mode & _S_IFDIR) != 0) {
        return HOST_DATA_MISSING;
    }
    if (st.st_size < 0 || (uint64_t)st.st_size > 0x7FFFFFFFu) {
        return HOST_DATA_ERROR;
    }
    n = (uint32_t)st.st_size;
    if (size != NULL) {
        *size = n;
    }
    if (n > cap) {
        return HOST_DATA_SIZE;
    }
    if (n == 0u) {
        return HOST_DATA_OK;
    }
    if (buf == NULL) {
        return HOST_DATA_ERROR;
    }
    fd = _open(path, _O_RDONLY | _O_BINARY);
    if (fd < 0) {
        return HOST_DATA_ERROR;
    }
    while (got < n) {
        unsigned want = n - got > 0x10000u ? 0x10000u : (unsigned)(n - got);
        int r = _read(fd, buf + got, want);
        if (r <= 0) {
            _close(fd);
            return HOST_DATA_ERROR;
        }
        got += (uint32_t)r;
    }
    _close(fd);
    if (kind == HH_DOS_FLIP) {
        buf[n / 2u] ^= 0x01u;
    }
    return HOST_DATA_OK;
}
/* ---- extension BS1 (end) ---------------------------------------------------------------------- */

/* ---- extension SL (begin): host_data_list (host.h) ----------------------------------------------------------- */
int host_data_list(const char *ext, HostDataFile *out, int max)
{
    char pat[1100];
    struct _finddata_t fd;
    intptr_t h;
    int n = 0;
    size_t el = ext != NULL ? strlen(ext) : 0u;
    if (g_datadir[0] == '\0' || out == NULL || max <= 0 || el == 0u || el > 3u) {
        return 0;
    }
    snprintf(pat, sizeof pat, "%s\\*", g_datadir);
    h = _findfirst(pat, &fd);
    if (h == -1) {
        return 0;
    }
    do {
        const char *dot = strrchr(fd.name, '.');
        if ((fd.attrib & _A_SUBDIR) == 0u && dos_plain_name(fd.name) && dot != NULL &&
            _stricmp(dot + 1, ext) == 0 && n < max) {
            strcpy(out[n].name, fd.name);
            out[n].mtime = sl_time(fd.name);
            n++;
        }
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
    return n;
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

/* ---- time ------------------------------------------------------------------------------------- */
uint64_t host_now_us(void)
{
    return g_now_us;
}

void host_sleep_until_us(uint64_t t)
{
    if (t > g_now_us) {
        g_now_us = t;
    }
}

void host_local_datetime(HostDateTime *t)
{
    *t = g_datetime;
}

/* ---- presentation, input, sound, messages ------------------------------------------------------ */
/* frame hashes (DESIGN.md 9): every present hashes the virtual screen (palette indices: 640x480,
 * or the game screen's W x H, FIDELITY F105) together with the 256-entry palette (768 bytes) */
void host_present(const uint8_t *screen, int w, int h, const uint8_t *rgb256x3, int x0, int y0,
                  int x1, int y1)
{
    Sha256 c;
    uint8_t d[32];
    int i;
    static const char hex[] = "0123456789abcdef";
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    sha256_init(&c);
    sha256_update(&c, screen, (size_t)w * (size_t)h);
    sha256_update(&c, rgb256x3, 768u);
    sha256_final(&c, d);
    for (i = 0; i < 32; i++) {
        hh_last_frame_sha[2 * i] = hex[d[i] >> 4];
        hh_last_frame_sha[2 * i + 1] = hex[d[i] & 15u];
    }
    hh_last_frame_sha[64] = '\0';
    hh_frame_count++;
    if (hh_frame_fn != NULL) {
        hh_frame_fn(hh_frame_count, hh_last_frame_sha);
    }
    if (hh_dump_dir != NULL && hh_dump_step != 0u && hh_frame_count >= hh_dump_from &&
        hh_frame_count % hh_dump_step == 0u) {
        char path[700];
        snprintf(path, sizeof path, "%s\\frame-%05u.bmp", hh_dump_dir, (unsigned)hh_frame_count);
        (void)hh_write_bmp(path, screen, w, h, rgb256x3);
    }
    /* --dump-presented (draft A 7.3): the Windows frame, 24-bit, while the visible profile shows
     * the core frame (present_core_frame built it just before), numbered by core frames */
    if (hh_presented_dir != NULL && present_visible_shows_core()) {
        const PresentFrame *f = present_shown_frame();
        char path[700];
        snprintf(path, sizeof path, "%s\\presented-%05u.bmp", hh_presented_dir,
                 (unsigned)hh_frame_count);
        (void)hh_write_bmp24(path, f->px, f->w, f->h);
    }
}

/* the game screen (host.h, FIDELITY F105): `--game-screen WxH` gives that size, `--game-screen view`
 * the view's size at the current scale as civ64 computes it; otherwise the screen stays 640x480 */
int32_t hh_game_w;
int32_t hh_game_h;
int hh_game_view;

int host_game_screen(int32_t *w, int32_t *h)
{
    if (hh_game_view) {
        return present_game_screen(2726, 1600, w, h);
    }
    if (hh_game_w > 0 && hh_game_h > 0) {
        *w = hh_game_w;
        *h = hh_game_h;
        return 1;
    }
    return 0;
}

/* F110: the same answers while the game runs (the view's at the game's scale); the unit tests
 * change hh_game_w x hh_game_h as a player would size the window */
int host_game_screen_follow(int32_t *w, int32_t *h)
{
    if (hh_game_view) {
        return present_game_screen_follow(2726, 1600, w, h);
    }
    return host_game_screen(w, h);
}

/* MODERN-26 (host.h): the headless runs have no layout hold (present/ holds under the host clock only) */
int host_layout_pending(int32_t fw, int32_t fh)
{
    (void)fw;
    (void)fh;
    return 0;
}

/* the presented picture (extension S1): the view buffer and the presented frame hash */
uint32_t hh_show_count;
char hh_last_show_sha[65];
void (*hh_show_fn)(uint32_t index, const char *sha256hex, int32_t w, int32_t h);
static uint32_t *g_view;
static int32_t g_view_w, g_view_h;

int hh_set_view(int32_t cw, int32_t ch)
{
    free(g_view);
    g_view = NULL;
    g_view_w = 0;
    g_view_h = 0;
    if (cw > 0 && ch > 0) {
        g_view = (uint32_t *)calloc((size_t)cw * (size_t)ch, sizeof(uint32_t));
        if (g_view == NULL) {
            present_set_view(NULL, 0, 0);
            return -1;
        }
        g_view_w = cw;
        g_view_h = ch;
    }
    present_set_view(g_view, g_view_w, g_view_h);
    return 0;
}

const uint32_t *hh_view(int32_t *cw, int32_t *ch)
{
    *cw = g_view_w;
    *ch = g_view_h;
    return g_view;
}

void host_show(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint32_t *logical, int32_t w,
               int32_t h)
{
    static const char hex[] = "0123456789abcdef";
    static uint8_t row[4u * 4096u];
    Sha256 c;
    uint8_t d[32];
    uint8_t wh[8];
    int32_t x;
    int32_t y;
    int i;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    hh_show_count++;
    /* --dump-presented (draft A 7.3): each TICK or VIEW show while the visible profile does not
     * show the core frame, numbered by those shows: 8-bit when the visible frame has indices */
    if (hh_presented_dir != NULL && logical != NULL && w > 0 && h > 0 &&
        (present_show_reason() == PRESENT_SHOW_TICK || present_show_reason() == PRESENT_SHOW_VIEW) &&
        !present_visible_shows_core()) {
        static uint8_t rgb[768];
        const uint8_t *px = NULL;
        int32_t iw = 0;
        int32_t ih = 0;
        char path[700];
        hh_tick_dumps++;
        snprintf(path, sizeof path, "%s\\tick-%05u.bmp", hh_presented_dir, (unsigned)hh_tick_dumps);
        if (present_shown_indexed(&px, &iw, &ih, rgb) && px != NULL && iw > 0 && ih > 0) {
            (void)hh_write_bmp(path, px, (int)iw, (int)ih, rgb);
        } else {
            (void)hh_write_bmp24(path, logical, w, h);
        }
    }
    if (hh_show_fn == NULL || logical == NULL || w <= 0 || h <= 0 || w > 4096) {
        return;
    }
    for (i = 0; i < 4; i++) {
        wh[i] = (uint8_t)((uint32_t)w >> (8 * i));
        wh[4 + i] = (uint8_t)((uint32_t)h >> (8 * i));
    }
    sha256_init(&c);
    sha256_update(&c, wh, 8u);
    for (y = 0; y < h; y++) {
        const uint32_t *s = logical + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            row[4 * x] = (uint8_t)(s[x] & 0xFFu);
            row[4 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[4 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
            row[4 * x + 3] = (uint8_t)(s[x] >> 24);
        }
        sha256_update(&c, row, 4u * (size_t)w);
    }
    sha256_final(&c, d);
    for (i = 0; i < 32; i++) {
        hh_last_show_sha[2 * i] = hex[d[i] >> 4];
        hh_last_show_sha[2 * i + 1] = hex[d[i] & 15u];
    }
    hh_last_show_sha[64] = '\0';
    hh_show_fn(hh_show_count, hh_last_show_sha, w, h);
}

const char *hh_dump_dir;
uint32_t hh_dump_step = 1u;
uint32_t hh_dump_from;
const char *hh_presented_dir;
uint32_t hh_tick_dumps;

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xFFFFu);
    put16(p + 2, v >> 16);
}

int hh_write_bmp(const char *path, const uint8_t *screen, int w, int h, const uint8_t *rgb256x3)
{
    static const uint8_t pad[4] = {0, 0, 0, 0};
    uint8_t head[14 + 40];
    uint8_t pal[1024];
    FILE *f;
    int y;
    int i;
    uint32_t off = 14u + 40u + 1024u;
    uint32_t stride = ((uint32_t)w + 3u) & ~3u;   /* BMP rows are 4-byte aligned */
    memset(head, 0, sizeof head);
    head[0] = 'B';
    head[1] = 'M';
    put32(head + 2, off + stride * (uint32_t)h);
    put32(head + 10, off);
    put32(head + 14, 40u);
    put32(head + 18, (uint32_t)w);
    put32(head + 22, (uint32_t)h);
    put16(head + 26, 1u);
    put16(head + 28, 8u);
    put32(head + 34, stride * (uint32_t)h);
    put32(head + 38, 2835u);
    put32(head + 42, 2835u);
    put32(head + 46, 256u);
    for (i = 0; i < 256; i++) {
        pal[4 * i] = rgb256x3[3 * i + 2];
        pal[4 * i + 1] = rgb256x3[3 * i + 1];
        pal[4 * i + 2] = rgb256x3[3 * i];
        pal[4 * i + 3] = 0u;
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        return -1;
    }
    fwrite(head, 1, sizeof head, f);
    fwrite(pal, 1, sizeof pal, f);
    for (y = h - 1; y >= 0; y--) {
        fwrite(screen + (size_t)y * (size_t)w, 1, (size_t)w, f);
        fwrite(pad, 1, stride - (uint32_t)w, f);
    }
    fclose(f);
    return 0;
}

int hh_write_bmp24(const char *path, const uint32_t *px, int32_t w, int32_t h)
{
    uint8_t head[14 + 40];
    uint8_t *row;
    FILE *f;
    int32_t x;
    int32_t y;
    uint32_t stride = ((uint32_t)w * 3u + 3u) & ~3u;
    if (px == NULL || w <= 0 || h <= 0) {
        return -1;
    }
    row = (uint8_t *)calloc(stride, 1u);
    if (row == NULL) {
        return -1;
    }
    memset(head, 0, sizeof head);
    head[0] = 'B';
    head[1] = 'M';
    put32(head + 2, 54u + stride * (uint32_t)h);
    put32(head + 10, 54u);
    put32(head + 14, 40u);
    put32(head + 18, (uint32_t)w);
    put32(head + 22, (uint32_t)h);
    put16(head + 26, 1u);
    put16(head + 28, 24u);
    put32(head + 34, stride * (uint32_t)h);
    put32(head + 38, 2835u);
    put32(head + 42, 2835u);
    f = fopen(path, "wb");
    if (f == NULL) {
        free(row);
        return -1;
    }
    fwrite(head, 1, sizeof head, f);
    for (y = h - 1; y >= 0; y--) {
        const uint32_t *s = px + (size_t)y * (size_t)w;
        for (x = 0; x < w; x++) {
            row[3 * x] = (uint8_t)(s[x] & 0xFFu);
            row[3 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[3 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
        }
        fwrite(row, 1, stride, f);
    }
    fclose(f);
    free(row);
    return 0;
}

void hh_push_event(const HostEvent *ev)
{
    int next = (g_ev_tail + 1) % 1024;
    if (next == g_ev_head) {
        return;
    }
    g_events[g_ev_tail] = *ev;
    g_ev_tail = next;
}

int host_poll_event(HostEvent *ev)
{
    if (g_ev_head == g_ev_tail) {
        return 0;
    }
    *ev = g_events[g_ev_head];
    g_ev_head = (g_ev_head + 1) % 1024;
    return 1;
}

void host_play_sound(const char *relpath, int async)
{
    fprintf(stderr, "[sound] %s async=%d\n", relpath ? relpath : "(stop)", async);
    if (hh_trace_fn != NULL) {
        hh_trace_fn("sound", (uint32_t)async, 0u, relpath);
    }
}

/* the cursor trace (extension D3; draft A 7.3, 8.5): each cursor the presentation issues, described
 * as presented.log's `cursor` line has it */
void (*hh_cursor_fn)(const char *desc);
uint32_t hh_cursor_count;

static void sha_hex(const uint8_t d[32], char out[65])
{
    static const char hex[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        out[2 * i] = hex[d[i] >> 4];
        out[2 * i + 1] = hex[d[i] & 15u];
    }
    out[64] = '\0';
}

void host_set_cursor(const uint8_t *res, uint32_t len, uint16_t idc)
{
    char desc[160];
    hh_cursor_count++;
    if (hh_cursor_fn == NULL) {
        return;
    }
    if (res != NULL) {
        Sha256 c;
        uint8_t d[32];
        char sha[65];
        sha256_init(&c);
        sha256_update(&c, res, len);
        sha256_final(&c, d);
        sha_hex(d, sha);
        snprintf(desc, sizeof desc, "game %u sha256 %s", (unsigned)len, sha);
    } else if (idc != 0u) {
        snprintf(desc, sizeof desc, "idc %u", (unsigned)idc);
    } else {
        snprintf(desc, sizeof desc, "none");
    }
    hh_cursor_fn(desc);
}

/* the presentation's own pointer: hashed as each pixel's 4 bytes B, G, R, A */
void host_set_cursor_pixels(const uint32_t *argb, int32_t w, int32_t h, int32_t hot_x, int32_t hot_y)
{
    char desc[160];
    hh_cursor_count++;
    if (hh_cursor_fn == NULL) {
        return;
    }
    if (argb == NULL || w < 1 || h < 1) {
        snprintf(desc, sizeof desc, "none");
    } else {
        Sha256 c;
        uint8_t d[32];
        char sha[65];
        int32_t i;
        sha256_init(&c);
        for (i = 0; i < w * h; i++) {
            uint8_t b[4];
            b[0] = (uint8_t)(argb[i] & 0xFFu);
            b[1] = (uint8_t)((argb[i] >> 8) & 0xFFu);
            b[2] = (uint8_t)((argb[i] >> 16) & 0xFFu);
            b[3] = (uint8_t)(argb[i] >> 24);
            sha256_update(&c, b, 4u);
        }
        sha256_final(&c, d);
        sha_hex(d, sha);
        snprintf(desc, sizeof desc, "pixels %dx%d hot %d,%d sha256 %s", (int)w, (int)h, (int)hot_x,
                 (int)hot_y, sha);
    }
    hh_cursor_fn(desc);
}

uint32_t hh_beep_count;
uint32_t hh_message_count;
char hh_last_message[640];

void host_beep(void)
{
    hh_beep_count++;
    fprintf(stderr, "[sound] beep\n");
}

void host_message(const char *title, const char *text)
{
    hh_message_count++;
    snprintf(hh_last_message, sizeof hh_last_message, "%s", text != NULL ? text : "");
    fprintf(stderr, "[message] %s: %s\n", title, text);
}

/* the common file dialogs: answers in order from hh_push_file_answer ("" = cancel); with the
 * queue empty the dialog is cancelled.  The overwrite prompt is answered "replace". */
static char g_file_answers[16][13];
static int g_file_answer_count;
static int g_file_answer_next;

int hh_push_file_answer(const char *name)
{
    if (g_file_answer_count >= 16 || strlen(name) > 12) {
        return -1;
    }
    strcpy(g_file_answers[g_file_answer_count++], name);
    return 0;
}

/* ---- extension SL (begin): the DOS slot screen's input (hh_push_slot_input; present/slots.h) ------------------ */
#define HH_SL_TOKENS 256
enum { SLT_UP = 1, SLT_DOWN, SLT_RETURN, SLT_SPACE, SLT_ESCAPE, SLT_ALTH, SLT_ALTV, SLT_CHAR, SLT_PRESS, SLT_RELEASE,
       SLT_MOVE, SLT_RPRESS, SLT_RRELEASE, SLT_SWITCH,
       SLT_PAD8, SLT_PAD2 };             /* KEYPAD-NAV: the keypad's 8 and 2 as a Mac gives them */
static struct {
    uint8_t kind;
    uint8_t ch;
    int16_t x, y;
} g_sl_tok[HH_SL_TOKENS];
static int g_sl_ntok, g_sl_next;
static uint16_t g_sl_buttons;            /* the slot screen's buttons held (MK_ flags) */

static int sl_token(const char *t, size_t n)
{
    static const struct {
        const char *word;
        uint8_t kind;
    } words[] = {{"up", SLT_UP}, {"down", SLT_DOWN}, {"return", SLT_RETURN}, {"space", SLT_SPACE},
                 {"escape", SLT_ESCAPE}, {"alth", SLT_ALTH}, {"altv", SLT_ALTV}, {"switch", SLT_SWITCH},
                 {"press", SLT_PRESS}, {"release", SLT_RELEASE}, {"move", SLT_MOVE}, {"rpress", SLT_RPRESS},
                 {"rrelease", SLT_RRELEASE}, {"pad8", SLT_PAD8}, {"pad2", SLT_PAD2}};
    char w[32];
    size_t i;
    int x = 0, y = 0;
    if (n == 0u || n >= sizeof w || g_sl_ntok >= HH_SL_TOKENS) {
        return -1;
    }
    memcpy(w, t, n);
    w[n] = '\0';
    memset(&g_sl_tok[g_sl_ntok], 0, sizeof g_sl_tok[0]);
    if (strncmp(w, "char:", 5u) == 0) {
        if (strlen(w) != 6u || (unsigned char)w[5] < 0x21u || (unsigned char)w[5] > 0x7Eu) {
            return -1;
        }
        g_sl_tok[g_sl_ntok].kind = SLT_CHAR;
        g_sl_tok[g_sl_ntok++].ch = (uint8_t)w[5];
        return 0;
    }
    for (i = 0; i < sizeof words / sizeof words[0]; i++) {
        size_t k = strlen(words[i].word);
        if (strncmp(w, words[i].word, k) != 0) {
            continue;
        }
        if (words[i].kind >= SLT_PRESS && words[i].kind <= SLT_RRELEASE) {
            char extra;
            if (w[k] != ':' || sscanf(w + k + 1, "%d:%d%c", &x, &y, &extra) != 2 || x < -1 || x > 319 ||
                y < -1 || y > 199) {
                continue;
            }
        } else if (w[k] != '\0') {
            continue;
        }
        g_sl_tok[g_sl_ntok].kind = words[i].kind;
        g_sl_tok[g_sl_ntok].x = (int16_t)x;
        g_sl_tok[g_sl_ntok++].y = (int16_t)y;
        return 0;
    }
    return -1;
}

int hh_push_slot_input(const char *spec)
{
    const char *s = spec;
    if (spec == NULL || spec[0] == '\0') {
        return -1;
    }
    for (;;) {
        const char *c = strchr(s, ',');
        size_t n = c != NULL ? (size_t)(c - s) : strlen(s);
        if (sl_token(s, n) != 0) {
            return -1;
        }
        if (c == NULL) {
            return 0;
        }
        s = c + 1;
    }
}

static void sl_key(HostEvent *ev, int *n, uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch)
{
    memset(&ev[*n], 0, sizeof ev[0]);
    ev[*n].type = type;
    ev[*n].vk = vk;
    ev[*n].scan = scan;
    ev[*n].ch = ch;
    (*n)++;
}

static void sl_mouse(HostEvent *ev, int *n, uint16_t type, int16_t x, int16_t y)
{
    memset(&ev[*n], 0, sizeof ev[0]);
    ev[*n].type = type;
    ev[*n].x = x;
    ev[*n].y = y;
    ev[*n].buttons = g_sl_buttons;
    ev[*n].frame = (uint8_t)PI_FRAME_N;
    (*n)++;
}

/* a token's host events, as the arrival stage would deliver them (8 at most) */
static int sl_events(int i, HostEvent ev[8])
{
    int n = 0;
    const uint8_t c = g_sl_tok[i].ch;
    const int16_t x = g_sl_tok[i].x, y = g_sl_tok[i].y;
    switch (g_sl_tok[i].kind) {
    case SLT_UP:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x26u, 0x148u, 0u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x26u, 0x148u, 0u);
        break;
    case SLT_DOWN:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x28u, 0x150u, 0u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x28u, 0x150u, 0u);
        break;
    case SLT_PAD8:                         /* KEYPAD-NAV: VK_NUMPAD8 / VK_NUMPAD2, the keypad's scan code, the digit */
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x68u, 0x48u, 0x8038u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x68u, 0x48u, 0u);
        break;
    case SLT_PAD2:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x62u, 0x50u, 0x8032u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x62u, 0x50u, 0u);
        break;
    case SLT_RETURN:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x0Du, 0x1Cu, 0x800Du);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x0Du, 0x1Cu, 0u);
        break;
    case SLT_SPACE:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x20u, 0x39u, 0x8020u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x20u, 0x39u, 0u);
        break;
    case SLT_ESCAPE:
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x1Bu, 0x01u, 0x801Bu);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x1Bu, 0x01u, 0u);
        break;
    case SLT_ALTH:
    case SLT_ALTV: {
        uint16_t vk = g_sl_tok[i].kind == SLT_ALTH ? 0x48u : 0x56u;
        uint16_t sc = g_sl_tok[i].kind == SLT_ALTH ? 0x23u : 0x2Fu;
        sl_key(ev, &n, HOST_EV_KEYDOWN, 0x12u, 0x38u, 0u);
        sl_key(ev, &n, HOST_EV_KEYDOWN, vk, sc, (uint16_t)(0x8000u | (vk + 0x20u)));
        sl_key(ev, &n, HOST_EV_KEYUP, vk, sc, 0u);
        sl_key(ev, &n, HOST_EV_KEYUP, 0x12u, 0x38u, 0u);
        break;
    }
    case SLT_CHAR: {
        uint16_t vk = (uint16_t)((c >= 'a' && c <= 'z') ? c - 0x20u : c);
        sl_key(ev, &n, HOST_EV_KEYDOWN, vk, 0u, (uint16_t)(0x8000u | c));
        sl_key(ev, &n, HOST_EV_KEYUP, vk, 0u, 0u);
        break;
    }
    case SLT_PRESS:
    case SLT_RPRESS:
        g_sl_buttons |= g_sl_tok[i].kind == SLT_PRESS ? 1u : 2u;
        sl_mouse(ev, &n, g_sl_tok[i].kind == SLT_PRESS ? HOST_EV_LBUTTONDOWN : HOST_EV_RBUTTONDOWN, x, y);
        break;
    case SLT_RELEASE:
    case SLT_RRELEASE:
        g_sl_buttons &= (uint16_t)~(g_sl_tok[i].kind == SLT_RELEASE ? 1u : 2u);
        sl_mouse(ev, &n, g_sl_tok[i].kind == SLT_RELEASE ? HOST_EV_LBUTTONUP : HOST_EV_RBUTTONUP, x, y);
        break;
    case SLT_MOVE:
        sl_mouse(ev, &n, HOST_EV_MOUSEMOVE, x, y);
        break;
    default:
        break;
    }
    return n;
}

/* the slot screen of this chooser call: 1 chosen (name), 0 cancelled, -1 the file answers instead (no token
   queued, no slot screen, or a switch to the Windows graphics) */
static int slot_screen(int save, char name[13])
{
    const char *what = save ? "save" : "open";
    int r = 0;
    if (g_sl_next >= g_sl_ntok || !present_slots_begin(save)) {
        return -1;
    }
    g_sl_buttons = 0u;
    fprintf(stderr, "[slot screen] %s: shown\n", what);
    if (present_slots_tick() == PRESENT_SLOTS_SWITCHED) {
        r = -1;
    }
    while (r == 0) {
        HostEvent ev[8];
        int n;
        int i;
        int st = PRESENT_SLOTS_GOING;
        if (g_sl_next >= g_sl_ntok) {
            fprintf(stderr, "[slot screen] %s: no input left, cancelled\n", what);
            break;
        }
        if (g_sl_tok[g_sl_next].kind == SLT_SWITCH) {
            g_sl_next++;
            (void)present_player_profile(PRESENT_PROFILE_TOGGLE);
            if (present_slots_tick() == PRESENT_SLOTS_SWITCHED) {
                fprintf(stderr, "[slot screen] %s: switched to the Windows graphics\n", what);
                r = -1;
            }
            continue;
        }
        n = sl_events(g_sl_next++, ev);
        for (i = 0; i < n && st == PRESENT_SLOTS_GOING; i++) {
            st = present_slots_event(&ev[i], name);
        }
        if (st == PRESENT_SLOTS_CHOSEN) {
            name[12] = '\0';
            fprintf(stderr, "[slot screen] %s: chosen %s\n", what, name);
            r = 1;
        } else if (st == PRESENT_SLOTS_CANCELLED) {
            fprintf(stderr, "[slot screen] %s: cancelled\n", what);
            break;
        }
        (void)present_slots_tick();
    }
    present_slots_end();
    return r;
}
/* ---- extension SL (end) ------------------------------------------------------------------------------------- */

/* ---- extension TLD (begin): the picture behind the chooser's dialog ----------------------------------------------
 * Where civ64 shows its file dialog (here: before the answer is taken, also after a slot screen's switch), one
 * console line `[chooser] open|save virtual_us US profile P shown N SHA windows_frame current|STALE|none`: P the
 * visible profile; N and SHA the last show (presented.log's `presented N`; 0 and - before any); and whether the
 * Windows frame is the RGB conversion of the virtual screen through the system palette (harness.c shown()'s
 * relation; at map zoom -1 and +1 the World Map's patch excepted, MZW), none before any picture.  Since TLD w16
 * shows the game's pending output first (commdlg.c, w16_present_view): current; before it the frame of the last
 * present, STALE when the game drew since (the title's Load: the half-erased menu box).  Read by ext_tld.py. */
static void chooser_line(int save)
{
    const PresentFrame *f = present_core_xrgb();
    const uint8_t *scr = w16_screen();
    const uint8_t *rgb = w16_system_rgb();
    int ok = f != NULL && f->px != NULL && f->w == W16_SCREEN_W && f->h == W16_SCREEN_H;
    uint32_t i;
    for (i = 0u; ok && i < (uint32_t)f->w * (uint32_t)f->h; i++) {
        const uint8_t *c = rgb + 3u * scr[i];
        if (f->px[i] != (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]) &&
            !pmap_smrect_owns((int32_t)(i % (uint32_t)f->w), (int32_t)(i / (uint32_t)f->w))) {
            ok = 0;
        }
    }
    fprintf(stderr, "[chooser] %s virtual_us %llu profile %s shown %u %s windows_frame %s\n", save ? "save" : "open",
            (unsigned long long)w16_clock_us(), present_profile_name(present_profile_visible()),
            (unsigned)hh_show_count, hh_last_show_sha[0] != '\0' ? hh_last_show_sha : "-",
            (f == NULL || f->w <= 0 || f->px == NULL) ? "none" : (ok ? "current" : "STALE"));
}
/* ---- extension TLD (end) ------------------------------------------------------------------------------------ */

int host_choose_file(int save, const char *title, const char *defext, char name[13])
{
    const char *a;
    int s = slot_screen(save, name);              /* extension SL */
    if (s >= 0) {
        return s;
    }
    chooser_line(save);                           /* extension TLD */
    if (g_file_answer_next >= g_file_answer_count) {
        fprintf(stderr, "[file dialog] %s \"%s\" (.%s): no answer queued, cancelled\n",
                save ? "save" : "open", title, defext);
        return 0;
    }
    a = g_file_answers[g_file_answer_next++];
    fprintf(stderr, "[file dialog] %s \"%s\" (.%s): %s\n", save ? "save" : "open", title, defext,
            a[0] ? a : "(cancel)");
    if (a[0] == '\0') {
        return 0;
    }
    strcpy(name, a);
    return 1;
}

int host_confirm_overwrite(const char *name)
{
    fprintf(stderr, "[file dialog] overwrite %s: replace\n", name);
    return 1;
}

const uint8_t *host_system_font(uint32_t *size)
{
    static uint8_t *data;
    static uint32_t len;
    static int tried;
    if (!tried) {
        const char *win = getenv("WINDIR");
        char path[600];
        tried = 1;
        if (win == NULL) {
            win = getenv("SystemRoot");
        }
        if (win != NULL && strlen(win) < 500u) {
            char hex[65];
            char msg[700];
            snprintf(path, sizeof path, "%s\\Fonts\\vgasys.fon", win);
            if (hh_read_file(path, &data, &len) == 0) {
                sha256_hex(data, len, hex);
                snprintf(msg, sizeof msg, "system font %s: %u bytes, SHA-256 %s", path,
                         (unsigned)len, hex);
                host_log(msg);
            } else {
                data = NULL;
                len = 0;
            }
        }
    }
    *size = len;
    return data;
}

int hh_read_file(const char *path, uint8_t **data, uint32_t *size)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (f == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    *data = (uint8_t *)malloc((size_t)n);
    if (*data == NULL || fread(*data, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return -2;
    }
    fclose(f);
    *size = (uint32_t)n;
    return 0;
}

/* ---- MODERN-24: civ64.exe's pool for test_pmod's real threads (host_headless_par) ------------------------------ */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define host_par_threads hp_win_threads
#define host_par_run hp_win_run
#define host_par_lock hp_win_lock
#define host_par_unlock hp_win_unlock
#define host_par_start hp_win_start
#define host_par_busy hp_win_busy
#define host_par_wait hp_win_wait
#define host_par_stop hp_win_stop
#include "../../platform/win32/host_par.inc"
#undef host_par_threads
#undef host_par_run
#undef host_par_lock
#undef host_par_unlock
#undef host_par_start
#undef host_par_busy
#undef host_par_wait
#undef host_par_stop

void hp_win_set(int threads)
{
    if (!g_hp.started) {
        g_hp.n = threads < 1 ? 1 : (threads > HP_MAX ? HP_MAX : threads);
    }
}

static void hh_count(long d)
{
    InterlockedExchangeAdd((volatile LONG *)&hh_live_allocs, (LONG)d);
}
#else
/* macOS 1.3: the POSIX twin of the pool (platform/macos/host_par_posix.inc), renamed as host_par.inc above */
#define host_par_threads hp_win_threads
#define host_par_run hp_win_run
#define host_par_lock hp_win_lock
#define host_par_unlock hp_win_unlock
#define host_par_start hp_win_start
#define host_par_busy hp_win_busy
#define host_par_wait hp_win_wait
#define host_par_stop hp_win_stop
#include "../../platform/macos/host_par_posix.inc"
#undef host_par_threads
#undef host_par_run
#undef host_par_lock
#undef host_par_unlock
#undef host_par_start
#undef host_par_busy
#undef host_par_wait
#undef host_par_stop

void hp_win_set(int threads)
{
    if (!g_hp.started) {
        g_hp.n = threads < 1 ? 1 : (threads > HP_MAX ? HP_MAX : threads);
    }
}

static void hh_count(long d)
{
    __atomic_add_fetch(&hh_live_allocs, d, __ATOMIC_SEQ_CST);   /* the pool's threads allocate */
}
#endif
