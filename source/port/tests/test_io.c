/*
 * test_io.c - the run-time file functions of rt_io.c over the virtual DOS (phase 2), in a fresh
 * run directory <outdir>/io.  The DGROUP image (with the run-time state _nfile, _openfd, _fmode,
 * _notUmask and _dosErrorToSV) is loaded at run time from the data directory's civ.exe; the
 * expected errno values are read from that image, not written here.  Hand-written vectors:
 * Borland's open flags, text-mode CR/LF translation, Ctrl-Z handling, the CR at a block end,
 * O_APPEND, O_TRUNC, O_EXCL, error codes, ioctl's ignored DOS error, the protected-mode verr
 * check, path containment, the call-model invariants (SP after the caller's drop; SI, DI,
 * BP and DS preserved), and Q17: the sound name "LOSE2.wav " with its trailing space.
 *
 * Usage: test_io <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_layout.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

/* Borland <fcntl.h>/<sys/stat.h> values (hand-written; they match the listing's tests) */
#define O_RDONLY 0x0001u
#define O_WRONLY 0x0002u
#define O_RDWR 0x0004u
#define O_CREAT 0x0100u
#define O_TRUNC 0x0200u
#define O_EXCL 0x0400u
#define O_APPEND 0x0800u
#define O_TEXT 0x4000u
#define O_BINARY 0x8000u
#define S_IREAD 0x0100u
#define S_IWRITE 0x0080u

static int g_checks;
static int g_fail;
static uint16_t g_sel;          /* 0x400-byte buffer block */
static char g_dir[1024];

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

/* ---- call model ------------------------------------------------------------------------------ */
typedef struct Regs {
    uint16_t sp, bp, si, di, ds;
} Regs;

static Regs save(void)
{
    Regs r;
    r.sp = cpu.sp;
    r.bp = cpu.bp;
    r.si = cpu.si;
    r.di = cpu.di;
    r.ds = cpu.ds;
    return r;
}

static void same_regs(Regs r, const char *what)
{
    CHECK(cpu.sp == r.sp && cpu.bp == r.bp && cpu.si == r.si && cpu.di == r.di && cpu.ds == r.ds,
          "%s: registers not preserved (sp %04X/%04X bp %04X/%04X si %04X/%04X di %04X/%04X)", what,
          cpu.sp, r.sp, cpu.bp, r.bp, cpu.si, r.si, cpu.di, r.di);
}

static vptr_t P(uint16_t off)
{
    return VM_PTR(g_sel, off);
}

static vptr_t put(uint16_t off, const char *s)
{
    mem_write_bytes(P(off), s, (uint32_t)strlen(s) + 1u);
    return P(off);
}

static int16_t c_open(const char *name, uint16_t oflag, uint16_t pmode)
{
    Regs r = save();
    vptr_t path = put(0x300u, name);
    int16_t v;
    stk_push16(pmode);
    stk_push16(oflag);
    stk_push32(path);
    v = rt_open(RA_TEST, path, (int16_t)oflag);
    stk_drop(8u);
    same_regs(r, "open");
    CHECK((uint16_t)v == cpu.ax, "open AX");
    return v;
}

static int16_t c_rw(int write, int16_t fd, uint16_t off, uint16_t len)
{
    Regs r = save();
    int16_t v;
    stk_push16(len);
    stk_push32(P(off));
    stk_push16((uint16_t)fd);
    v = write ? rt_write(RA_TEST, fd, P(off), len) : rt__readEntry(RA_TEST, fd, P(off), len);
    stk_drop(8u);
    same_regs(r, write ? "write" : "read");
    return v;
}

static int32_t c_lseek(int16_t fd, int32_t off, int16_t whence)
{
    Regs r = save();
    int32_t v;
    stk_push16((uint16_t)whence);
    stk_push32((uint32_t)off);
    stk_push16((uint16_t)fd);
    v = rt_lseek(RA_TEST, fd, off, whence);
    stk_drop(8u);
    same_regs(r, "lseek");
    CHECK((uint32_t)v == (((uint32_t)cpu.dx << 16) | cpu.ax), "lseek DX:AX");
    return v;
}

static int16_t c_fd1(int16_t (*f)(uint32_t, int16_t), int16_t fd, const char *what)
{
    Regs r = save();
    int16_t v;
    stk_push16((uint16_t)fd);
    v = f(RA_TEST, fd);
    stk_drop(2u);
    same_regs(r, what);
    return v;
}

static int16_t c_unlink(const char *name)
{
    Regs r = save();
    vptr_t path = put(0x300u, name);
    int16_t v;
    stk_push32(path);
    v = rt_unlink(RA_TEST, path);
    stk_drop(4u);
    same_regs(r, "unlink");
    return v;
}

static int16_t c_chmod0(const char *name)
{
    Regs r = save();
    vptr_t path = put(0x300u, name);
    int16_t v;
    stk_push16(0u);
    stk_push32(path);
    v = rt__chmod(RA_TEST, path, 0, vm_s16(mem_rd16(VM_PTR(VM_SEL_DGROUP, (uint32_t)cpu.sp + 6u))));
    stk_drop(6u);
    same_regs(r, "_chmod");
    return v;
}

static int16_t c_ioctl(int16_t fd, int16_t func, vptr_t argdx, int16_t argcx)
{
    Regs r = save();
    int16_t v;
    stk_push16((uint16_t)argcx);
    stk_push32(argdx);
    stk_push16((uint16_t)func);
    stk_push16((uint16_t)fd);
    v = rt_ioctl(RA_TEST, fd, func, argdx, argcx);
    stk_drop(10u);
    same_regs(r, "ioctl");
    return v;
}

/* ---- state helpers ----------------------------------------------------------------------------- */
static uint16_t openfd(int16_t fd)
{
    return mem_rd16(VM_PTR(VM_SEL_DGROUP, VM_OFF(VA__openfd) + 2u * (uint16_t)fd));
}

static int16_t err_no(void)
{
    return vm_s16(mem_rd16(VA_errno));
}

static int16_t dos_err(void)
{
    return vm_s16(mem_rd16(VA__doserrno));
}

/* errno that __IOerror derives from DOS error `code` (the image's table) */
static int16_t errno_of(uint16_t code)
{
    return (int16_t)vm_s8(mem_rd8(VM_PTR(VM_SEL_DGROUP, VM_OFF(VA__dosErrorToSV) + code)));
}

static long host_file(const char *name, char *buf, long max)
{
    char p[1200];
    FILE *f;
    long n;
    snprintf(p, sizeof p, "%s/%s", g_dir, name);
    f = fopen(p, "rb");
    if (f == NULL) {
        return -1;
    }
    n = (long)fread(buf, 1, (size_t)max, f);
    fclose(f);
    return n;
}

static void host_remove(const char *name)
{
    char p[1200];
    snprintf(p, sizeof p, "%s/%s", g_dir, name);
    (void)remove(p);
}

static int same(uint16_t off, const char *expect, uint32_t n)
{
    char buf[512];
    mem_read_bytes(P(off), buf, n);
    return memcmp(buf, expect, n) == 0;
}

static int setup(const char *gamedata, const char *outdir)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    snprintf(path, sizeof path, "%s/civ.exe", gamedata);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return -1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return -1;
    }
    free(data);
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    cpu.si = 0x5111u;
    cpu.di = 0xD111u;
    cpu.bp = 0xC000u;
    snprintf(g_dir, sizeof g_dir, "%s/io", outdir);
    (void)_mkdir(g_dir);
    host_remove("TEST.TXT");
    host_remove("RAW.BIN");
    host_remove("CR.TXT");
    host_remove("BIG.TXT");
    host_remove("APP.TXT");
    hh_set_datadir(g_dir);
    dos_init();
    return 0;
}

int main(int argc, char **argv)
{
    int16_t fd;
    int16_t v;
    char buf[1024];
    long n;
    uint16_t fmode;
    uint16_t notumask;
    if (argc < 3) {
        fprintf(stderr, "usage: test_io <gamedata> <outdir>\n");
        return 2;
    }
    if (setup(argv[1], argv[2]) != 0) {
        return 1;
    }
    fmode = mem_rd16(VA__fmode);
    notumask = mem_rd16(VA__notUmask);
    CHECK(mem_rd16(VA__nfile) == 20u, "_nfile %u", mem_rd16(VA__nfile));
    printf("image: _fmode %04X, _notUmask %04X, _openfd[0..4] %04X %04X %04X %04X %04X\n", fmode,
           notumask, openfd(0), openfd(1), openfd(2), openfd(3), openfd(4));

    /* ---- create a text file: open(O_CREAT|O_RDWR|O_TEXT, S_IREAD|S_IWRITE) ------------------ */
    fd = c_open("test.txt", O_CREAT | O_RDWR | O_TEXT, S_IREAD | S_IWRITE);
    CHECK(fd == 5, "first free handle is 5: %d", fd);
    CHECK(openfd(fd) == (uint16_t)(((O_CREAT | O_RDWR | O_TEXT) & 0xF8FFu) | 0x1000u | 0x100u),
          "_openfd flags %04X", openfd(fd));
    put(0x000u, "AB\nC");
    v = c_rw(1, fd, 0x000u, 4u);
    CHECK(v == 4, "text write returns len: %d", v);
    CHECK(c_lseek(fd, 0, 0) == 0, "lseek to 0");
    mem_write_bytes(P(0x100u), "########", 8u);
    v = c_rw(0, fd, 0x100u, 64u);
    CHECK(v == 4 && same(0x100u, "AB\nC", 4u), "text read drops CR: %d", v);
    CHECK(c_fd1(rt_eof, fd, "eof") == 1, "eof at the end");
    CHECK(c_lseek(fd, 0, 2) == 5, "file holds 5 bytes");
    CHECK(c_fd1(rt_close, fd, "close") == 0 && openfd(fd) == 0u, "close");
    n = host_file("TEST.TXT", buf, sizeof buf);
    CHECK(n == 5 && memcmp(buf, "AB\r\nC", 5) == 0, "host file AB CR LF C (%ld bytes)", n);

    /* ---- reopen read-only binary --------------------------------------------------------------- */
    fd = c_open("TEST.TXT", O_RDONLY | O_BINARY, 0u);
    CHECK(fd == 5 && openfd(fd) == (uint16_t)((O_RDONLY | O_BINARY) | 0x100u), "binary open %d %04X",
          fd, openfd(fd));
    v = c_rw(0, fd, 0x100u, 64u);
    CHECK(v == 5 && same(0x100u, "AB\r\nC", 5u), "binary read %d", v);
    v = c_rw(1, fd, 0x000u, 4u);
    CHECK(v == -1 && dos_err() == 5 && err_no() == errno_of(5u), "write to a read-only handle");
    CHECK(c_fd1(rt_isatty, fd, "isatty") == 0, "a file is not a device");
    CHECK(c_fd1(rt_isatty, 1, "isatty") == 0x80, "stdout is a device");
    v = c_ioctl(fd, 0, 0u, 0);
    CHECK(v == (int16_t)(DOS_DRIVE | 0x40u), "ioctl(0) device word %04X", (uint16_t)v);
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");

    /* ---- Ctrl-Z and the CR at a block end ------------------------------------------------------ */
    fd = c_open("raw.bin", O_CREAT | O_WRONLY | O_BINARY, S_IREAD | S_IWRITE);
    mem_write_bytes(P(0x000u), "XY\x1AZZ", 5u);
    CHECK(c_rw(1, fd, 0x000u, 5u) == 5, "binary write");
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");
    fd = c_open("RAW.BIN", O_RDONLY | O_TEXT, 0u);
    v = c_rw(0, fd, 0x100u, 64u);
    CHECK(v == 2 && same(0x100u, "XY", 2u), "Ctrl-Z ends the data: %d", v);
    CHECK(openfd(fd) & 0x200u, "O_EOF set");
    CHECK(c_rw(0, fd, 0x100u, 64u) == 0, "later reads return 0");
    CHECK(c_fd1(rt_eof, fd, "eof") == 1, "eof after Ctrl-Z");
    CHECK(c_lseek(fd, 0, 1) == 2, "position at the Ctrl-Z");
    CHECK((openfd(fd) & 0x200u) == 0u, "lseek clears O_EOF");
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");

    fd = c_open("cr.txt", O_CREAT | O_RDWR | O_BINARY, S_IREAD | S_IWRITE);
    mem_write_bytes(P(0x000u), "A\r\nB", 4u);
    CHECK(c_rw(1, fd, 0x000u, 4u) == 4, "write A CR LF B");
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");
    fd = c_open("CR.TXT", O_RDONLY | O_TEXT, 0u);
    mem_write_bytes(P(0x100u), "####", 4u);
    v = c_rw(0, fd, 0x100u, 2u);
    CHECK(v == 2 && same(0x100u, "A\n", 2u), "a CR at the block end reads one more byte: %d", v);
    v = c_rw(0, fd, 0x100u, 10u);
    CHECK(v == 1 && same(0x100u, "B", 1u), "then B: %d", v);
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");

    /* ---- a text write longer than the 128-byte chunk ----------------------------------------- */
    {
        char text[301];
        char expect[600];
        long k = 0;
        int i;
        for (i = 0; i < 300; i++) {
            text[i] = (i % 10 == 9) ? '\n' : (char)('a' + i % 26);
            if (text[i] == '\n') {
                expect[k++] = '\r';
            }
            expect[k++] = text[i];
        }
        text[300] = '\0';
        mem_write_bytes(P(0x000u), text, 300u);
        fd = c_open("big.txt", O_CREAT | O_WRONLY | O_TEXT | O_TRUNC, S_IREAD | S_IWRITE);
        v = c_rw(1, fd, 0x000u, 300u);
        CHECK(v == 300, "long text write returns len: %d", v);
        CHECK(c_fd1(rt_close, fd, "close") == 0, "close");
        n = host_file("BIG.TXT", buf, sizeof buf);
        CHECK(n == k && memcmp(buf, expect, (size_t)k) == 0, "CR LF expansion over chunks (%ld/%ld)", n,
              k);
    }

    /* ---- O_TRUNC, O_APPEND, O_EXCL --------------------------------------------------------------- */
    fd = c_open("TEST.TXT", O_WRONLY | O_TRUNC | O_BINARY, 0u);
    CHECK(fd == 5 && (openfd(fd) & 0x1000u), "O_TRUNC marks O_CHANGED: %04X", openfd(fd));
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");
    CHECK(host_file("TEST.TXT", buf, sizeof buf) == 0, "O_TRUNC truncates");

    fd = c_open("app.txt", O_CREAT | O_WRONLY | O_APPEND | O_BINARY, S_IREAD | S_IWRITE);
    put(0x000u, "one");
    CHECK(c_rw(1, fd, 0x000u, 3u) == 3, "append 1");
    CHECK(c_lseek(fd, 0, 0) == 0, "seek to 0");
    put(0x000u, "two");
    CHECK(c_rw(1, fd, 0x000u, 3u) == 3, "append 2 after a seek to 0");
    CHECK(c_fd1(rt_close, fd, "close") == 0, "close");
    n = host_file("APP.TXT", buf, sizeof buf);
    CHECK(n == 6 && memcmp(buf, "onetwo", 6) == 0, "O_APPEND writes at the end");

    v = c_open("APP.TXT", O_CREAT | O_EXCL | O_WRONLY, S_IREAD | S_IWRITE);
    CHECK(v == -1 && dos_err() == 0x50 && err_no() == errno_of(0x50u), "O_EXCL on an existing file");

    /* ---- errors ----------------------------------------------------------------------------------- */
    v = c_open("MISSING.DAT", O_RDONLY | O_BINARY, 0u);
    CHECK(v == -1 && dos_err() == 2 && err_no() == errno_of(2u), "missing file: %d %d", v, dos_err());
    CHECK(c_fd1(rt_close, 99, "close") == -1 && dos_err() == 6 && err_no() == errno_of(6u),
          "close(99)");
    CHECK(c_fd1(rt__close, 7, "_close") == -1 && dos_err() == 6, "_close of a closed handle");
    CHECK(c_fd1(rt_eof, 25, "eof") == -1 && dos_err() == 6, "eof(25)");
    CHECK(c_unlink("APP.TXT") == 0 && host_file("APP.TXT", buf, 1) < 0, "unlink");
    CHECK(c_unlink("APP.TXT") == -1 && dos_err() == 2, "unlink of a missing file");
    CHECK(c_chmod0("BIG.TXT") == 0x20, "_chmod(path, 0): archive");

    /* ioctl never reports a DOS error: `or si,si` clears CF before the jb (1000:4298) */
    cpu.dx = 0x1234u;
    v = c_ioctl(17, 0, 0u, 0);
    CHECK(v == 0x1234, "ioctl(17, 0) returns the untouched DX: %04X", (uint16_t)v);
    /* the protected-mode check: a buffer function with selector 0 fails with DOS error 13h */
    mem_wr16(VA_g_protectedModeFlag, 1u);
    v = c_ioctl(1, 2, VM_PTR(0u, 0x10u), 4);
    CHECK(v == -1 && dos_err() == 0x13, "ioctl verr check: %d %d", v, dos_err());
    mem_wr16(VA_g_protectedModeFlag, 0u);

    /* ---- path containment: nothing outside the run directory ---------------------------------- */
    CHECK(c_open("..\\outside.txt", O_CREAT | O_WRONLY, S_IREAD | S_IWRITE) == -1, "..\\outside");
    CHECK(c_open("C:\\OTHER\\X.TXT", O_CREAT | O_WRONLY, S_IREAD | S_IWRITE) == -1, "C:\\OTHER");
    CHECK(c_open("D:X.TXT", O_CREAT | O_WRONLY, S_IREAD | S_IWRITE) == -1, "drive D:");
    CHECK(c_open("\\CIV\\SUB\\X.TXT", O_CREAT | O_WRONLY, S_IREAD | S_IWRITE) == -1, "subdirectory");
    fd = c_open("C:\\CIV\\LONGFILENAME.TEXT", O_CREAT | O_WRONLY | O_BINARY, S_IREAD | S_IWRITE);
    CHECK(fd >= 5 && host_file("LONGFILE.TEX", buf, 1) == 0, "8.3 truncation of %s", "LONGFILENAME.TEXT");
    if (fd >= 5) {
        (void)c_fd1(rt_close, fd, "close");
    }
    host_remove("LONGFILE.TEX");

    /* ---- Q17: "LOSE2.wav " (1150:0221, a trailing space) names LOSE2.WAV: DOS keeps three
     * extension characters; sndPlaySound plays it ------------------------------------------------ */
    {
        char name[16];
        FILE *f;
        name[0] = '\0';
        snprintf(buf, sizeof buf, "%s/LOSE2.WAV", g_dir);
        f = fopen(buf, "wb");
        if (f != NULL) {
            fputs("RIFF", f);
            fclose(f);
        }
        mem_write_bytes(VM_PTR(g_sel, 0x200u), "LOSE2.wav ", 11u);
        CHECK(dos_canonical(VM_PTR(g_sel, 0x200u), name, sizeof name) == 0 && strcmp(name, "LOSE2.WAV") == 0,
              "Q17: \"LOSE2.wav \" names LOSE2.WAV (%s)", name);
        CHECK(w16_sndPlaySound(VM_PTR(g_sel, 0x200u), 0x0003u) == 1, "Q17: sndPlaySound plays it");
        mem_write_bytes(VM_PTR(g_sel, 0x200u), "NOPE.wav ", 10u);
        CHECK(w16_sndPlaySound(VM_PTR(g_sel, 0x200u), 0x0003u) == 0,
              "a missing sound with SND_NODEFAULT returns 0");
        host_remove("LOSE2.WAV");
    }

    dos_shutdown();
    vm_shutdown();
    printf("test_io: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
