/*
 * test_stdio.c - the run-time stdio streams of rt_stdio.c over the virtual DOS (phase 2), in a
 * fresh run directory <outdir>/stdio.  The DGROUP image (_streams, _nfile, _openfd, _fmode, the
 * "TMP" and ".$$$" strings, the far heap state) is loaded at run time from the data directory's
 * civ.exe; expectations that depend on the image (_fmode's default text/binary bits, the
 * standard streams' flags) are computed from it, not written here.  Hand-written vectors follow
 * the listings: _setupio's slot initialisation and standard-stream buffering, __getOpenMode's
 * mode strings, fopen's slot choice (with a full table, whose scan reads past the table), the
 * buffered read path with text-mode position arithmetic, fseek/ftell/fgetpos/fsetpos, the
 * output path of fflush (pending output built from the listing's level arithmetic, count =
 * bsize + level + 1), setvbuf's validation (signed type, size bound), buffers and first-call
 * flags, unbuffered fgetc (CR skipping, and the unchecked read error that returns the byte left
 * in g_fgetcUnbufChar), fclose (double close, temporary-file deletion), flushall, fcloseall
 * (-9999 rule), __flushTermOutputs, _xfflush, _xfclose and __mkname; and the call-model
 * invariants (SP after the caller's drop or the callee's pop; SI, DI, BP and DS preserved).
 *
 * Usage: test_stdio <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_layout.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

/* Borland FILE flags and field offsets (hand-written; they match the listing's tests) */
#define F_READ 0x0001u
#define F_WRIT 0x0002u
#define F_BUF 0x0004u
#define F_LBUF 0x0008u
#define F_ERR 0x0010u
#define F_EOF 0x0020u
#define F_BIN 0x0040u
#define F_IN 0x0080u
#define F_OUT 0x0100u
#define F_TERM 0x0200u

#define LEVEL 0x0u
#define FLAGS 0x2u
#define FD 0x4u
#define BSIZE 0x6u
#define BUFFER 0x8u
#define CURP 0xCu
#define ISTEMP 0x10u
#define TOKEN 0x12u

static int g_checks;
static int g_fail;
static uint16_t g_sel;          /* 0x400-byte block for strings and user buffers */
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

static int same_str(vptr_t p, const char *s)
{
    char buf[64];
    uint32_t n = (uint32_t)strlen(s) + 1u;
    mem_read_bytes(p, buf, n);
    return memcmp(buf, s, n) == 0;
}

static vptr_t c_fopen(const char *name, const char *mode)
{
    Regs r = save();
    vptr_t fn = put(0x300u, name);
    vptr_t md = put(0x340u, mode);
    vptr_t v;
    stk_push32(md);
    stk_push32(fn);
    v = rt_fopen(RA_TEST, fn, md);
    stk_drop(8u);
    same_regs(r, "fopen");
    CHECK(v == VM_PTR(cpu.dx, cpu.ax), "fopen DX:AX");
    return v;
}

static int16_t c_fp(int16_t (*f)(uint32_t, vptr_t), vptr_t fp, const char *what)
{
    Regs r = save();
    int16_t v;
    stk_push32(fp);
    v = f(RA_TEST, fp);
    stk_drop(4u);
    same_regs(r, what);
    CHECK((uint16_t)v == cpu.ax, "%s AX", what);
    return v;
}

#define c_fclose(fp) c_fp(rt_fclose, (fp), "fclose")
#define c_fflush(fp) c_fp(rt_fflush, (fp), "fflush")
#define c_fgetc(fp) c_fp(rt_fgetc, (fp), "fgetc")

static int32_t c_ftell(vptr_t fp)
{
    Regs r = save();
    int32_t v;
    stk_push32(fp);
    v = rt_ftell(RA_TEST, fp);
    stk_drop(4u);
    same_regs(r, "ftell");
    CHECK((uint32_t)v == (((uint32_t)cpu.dx << 16) | cpu.ax), "ftell DX:AX");
    return v;
}

static int16_t c_fseek(vptr_t fp, int32_t off, int16_t whence)
{
    Regs r = save();
    int16_t v;
    stk_push16((uint16_t)whence);
    stk_push32((uint32_t)off);
    stk_push32(fp);
    v = rt_fseek(RA_TEST, fp, off, whence);
    stk_drop(10u);
    same_regs(r, "fseek");
    CHECK((uint16_t)v == cpu.ax, "fseek AX");
    return v;
}

static int16_t c_setvbuf(vptr_t fp, vptr_t buf, int16_t type, uint16_t size)
{
    Regs r = save();
    int16_t v;
    stk_push16(size);
    stk_push16((uint16_t)type);
    stk_push32(buf);
    stk_push32(fp);
    v = rt_setvbuf(RA_TEST, fp, buf, type, size);
    stk_drop(12u);
    same_regs(r, "setvbuf");
    CHECK((uint16_t)v == cpu.ax, "setvbuf AX");
    return v;
}

static int16_t c_pos(int16_t (*f)(uint32_t, vptr_t, vptr_t), vptr_t fp, vptr_t pos,
                     const char *what)
{
    Regs r = save();
    int16_t v;
    stk_push32(pos);
    stk_push32(fp);
    v = f(RA_TEST, fp, pos);
    stk_drop(8u);
    same_regs(r, what);
    CHECK((uint16_t)v == cpu.ax, "%s AX", what);
    return v;
}

static int16_t c_noarg(int16_t (*f)(uint32_t), const char *what)
{
    Regs r = save();
    int16_t v = f(RA_TEST);
    same_regs(r, what);
    CHECK((uint16_t)v == cpu.ax, "%s AX", what);
    return v;
}

static void c_void(void (*f)(uint32_t), const char *what)
{
    Regs r = save();
    f(RA_TEST);
    same_regs(r, what);
}

/* near pascal callees pop their own arguments */
static uint16_t c_gom(const char *bytes, uint32_t n, uint16_t *oflag, uint16_t *pmode)
{
    Regs r = save();
    static const char zero[16] = {0};
    vptr_t m = P(0x340u);
    vptr_t o = P(0x380u);
    vptr_t pm = P(0x382u);
    uint16_t v;
    mem_write_bytes(m, zero, sizeof zero);
    mem_write_bytes(m, bytes, n);
    mem_wr16(o, 0xAAAAu);
    mem_wr16(pm, 0xBBBBu);
    stk_push32(m);
    stk_push32(o);
    stk_push32(pm);
    v = rt___getOpenMode(RA_TEST, m, o, pm);
    same_regs(r, "__getOpenMode");
    CHECK(v == cpu.ax, "__getOpenMode AX");
    *oflag = mem_rd16(o);
    *pmode = mem_rd16(pm);
    return v;
}

static vptr_t c_mkname(vptr_t s, vptr_t prefix, uint16_t num)
{
    Regs r = save();
    vptr_t v;
    stk_push32(s);
    stk_push32(prefix);
    stk_push16(num);
    v = rt___mkname(RA_TEST, s, prefix, num);
    same_regs(r, "__mkname");
    CHECK(v == VM_PTR(cpu.dx, cpu.ax), "__mkname DX:AX");
    return v;
}

static vptr_t c_getfp(void)
{
    Regs r = save();
    vptr_t v = rt___getfp(RA_TEST);
    same_regs(r, "__getfp");
    CHECK(v == VM_PTR(cpu.dx, cpu.ax), "__getfp DX:AX");
    return v;
}

static int16_t c_bbc(vptr_t fp)
{
    Regs r = save();
    int16_t v;
    stk_push32(fp);
    v = rt___bufferedByteCount(RA_TEST, fp);
    same_regs(r, "__bufferedByteCount");
    CHECK((uint16_t)v == cpu.ax, "__bufferedByteCount AX");
    return v;
}

/* ---- state helpers ----------------------------------------------------------------------------- */
static vptr_t S(int i)
{
    return VM_PTR(VM_SEL_DGROUP, (uint16_t)(VM_OFF(VA__streams) + 0x14u * (unsigned)i));
}

static uint16_t f16(vptr_t fp, uint16_t off)
{
    return mem_rd16(fp_add(fp, off));
}

static uint32_t f32(vptr_t fp, uint16_t off)
{
    return mem_rd32(fp_add(fp, off));
}

static void w16f(vptr_t fp, uint16_t off, uint16_t v)
{
    mem_wr16(fp_add(fp, off), v);
}

static void w32f(vptr_t fp, uint16_t off, uint32_t v)
{
    mem_wr32(fp_add(fp, off), v);
}

static int fd_of(vptr_t fp)
{
    return vm_s8(mem_rd8(fp_add(fp, FD)));
}

static void set_fd(vptr_t fp, uint8_t fd)
{
    mem_wr8(fp_add(fp, FD), fd);
}

static int16_t lvl(vptr_t fp)
{
    return vm_s16(f16(fp, LEVEL));
}

static uint16_t openfd(int fd)
{
    return mem_rd16(VM_PTR(VM_SEL_DGROUP, VM_OFF(VA__openfd) + 2u * (unsigned)fd));
}

/* pending output as the listing's arithmetic describes it: count = bsize + level + 1 */
static void pend(vptr_t fp, const char *s)
{
    uint32_t n = (uint32_t)strlen(s);
    vptr_t buf = f32(fp, BUFFER);
    mem_write_bytes(buf, s, n);
    w32f(fp, CURP, fp_add(buf, n));
    w16f(fp, LEVEL, (uint16_t)(n - f16(fp, BSIZE) - 1u));
    w16f(fp, FLAGS, (uint16_t)(f16(fp, FLAGS) | F_OUT));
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

static void host_write(const char *name, const char *bytes, size_t n)
{
    char p[1200];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", g_dir, name);
    f = fopen(p, "wb");
    if (f != NULL) {
        (void)fwrite(bytes, 1, n, f);
        fclose(f);
    }
}

static void host_remove(const char *name)
{
    char p[1200];
    snprintf(p, sizeof p, "%s/%s", g_dir, name);
    (void)remove(p);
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
    snprintf(g_dir, sizeof g_dir, "%s/stdio", outdir);
    (void)_mkdir(g_dir);
    host_remove("A.TXT");
    host_remove("B.TXT");
    host_remove("C.TXT");
    host_remove("CR.TXT");
    host_remove("TMP3.$$$");
    hh_set_datadir(g_dir);
    dos_init();
    return 0;
}

static void read_all(vptr_t fp, const char *expect, uint32_t n, const char *what)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        int16_t c = c_fgetc(fp);
        CHECK(c == (int16_t)(uint8_t)expect[i], "%s: byte %u is %d, expected %d", what, i, c,
              (uint8_t)expect[i]);
    }
    CHECK(c_fgetc(fp) == -1, "%s: EOF after %u bytes", what, n);
    CHECK((f16(fp, FLAGS) & (F_EOF | F_IN | F_ERR)) == F_EOF, "%s: flags %04X at EOF", what,
          f16(fp, FLAGS));
}

int main(int argc, char **argv)
{
    vptr_t fp;
    vptr_t fp2;
    vptr_t buf;
    vptr_t v;
    char hb[64];
    long n;
    int i;
    int expected;
    uint16_t fm;
    uint16_t bin40;
    uint16_t fl0;
    uint16_t fl1;
    uint16_t oflag;
    uint16_t pmode;
    uint16_t r;
    if (argc < 3) {
        fprintf(stderr, "usage: test_stdio <gamedata> <outdir>\n");
        return 2;
    }
    if (setup(argv[1], argv[2]) != 0) {
        return 1;
    }
    fm = (uint16_t)(mem_rd16(VA__fmode) & 0xC000u);
    bin40 = (fm & 0x8000u) ? F_BIN : 0u;
    CHECK(mem_rd16(VA__nfile) == 20u, "_nfile %u", mem_rd16(VA__nfile));
    printf("image: _fmode %04X\n", mem_rd16(VA__fmode));
    for (i = 0; i < 6; i++) {
        printf("image: _streams[%d] level %04X flags %04X fd %d bsize %u buffer %08X curp %08X "
               "istemp %u token %04X\n", i, f16(S(i), LEVEL), f16(S(i), FLAGS), fd_of(S(i)),
               f16(S(i), BSIZE), f32(S(i), BUFFER), f32(S(i), CURP), f16(S(i), ISTEMP),
               f16(S(i), TOKEN));
    }
    for (i = 0; i < 5; i++) {
        CHECK(f16(S(i), TOKEN) == VM_OFF(S(i)) && fd_of(S(i)) == i,
              "image: standard stream %d has its token and handle", i);
    }

    /* ---- _setupio ----------------------------------------------------------------------------- */
    fl0 = f16(S(0), FLAGS);
    fl1 = f16(S(1), FLAGS);
    c_void(rt__setupio, "_setupio");
    for (i = 5; i < 20; i++) {
        CHECK(fd_of(S(i)) == -1 && f16(S(i), TOKEN) == VM_OFF(S(i)) && openfd(i) == 0u,
              "_setupio frees slot %d", i);
    }
    /* the virtual DOS handles 0..4 are devices: _F_TERM stays; stdin _IOLBF, stdout _IONBF */
    CHECK(f16(S(0), FLAGS) == (uint16_t)((fl0 & 0xFFF3u) | F_BUF | ((fl0 & F_TERM) ? F_LBUF : 0u)),
          "stdin flags %04X (image %04X)", f16(S(0), FLAGS), fl0);
    CHECK(f16(S(0), BSIZE) == 512u && f32(S(0), BUFFER) == f32(S(0), CURP) &&
          VM_SEL(f32(S(0), BUFFER)) != VM_SEL_DGROUP && lvl(S(0)) == 0,
          "stdin has a malloc'ed 512-byte buffer");
    if (fl1 & F_TERM) {
        CHECK(f16(S(1), BSIZE) == 0u && f32(S(1), BUFFER) == fp_add(S(1), 5u) &&
              f32(S(1), CURP) == fp_add(S(1), 5u) && (f16(S(1), FLAGS) & (F_BUF | F_LBUF)) == 0u,
              "stdout unbuffered on &hold");
    } else {
        CHECK(f16(S(1), BSIZE) == 512u && (f16(S(1), FLAGS) & F_BUF), "stdout fully buffered");
    }
    CHECK(mem_rd16(VA_g_stdinBuffered) == 1u && mem_rd16(VA_g_stdoutBuffered) == 1u,
          "first setvbuf of stdin and stdout recorded");
    CHECK(mem_rd32(VA__exitbuf) == 0x10004070u, "_exitbuf = 1000:4070 (%08X)",
          mem_rd32(VA__exitbuf));
    /* stdin reads from the virtual console: at end of file at once */
    CHECK(c_fgetc(S(0)) == -1 && (f16(S(0), FLAGS) & (F_EOF | F_IN)) == F_EOF,
          "fgetc(stdin) EOF, flags %04X", f16(S(0), FLAGS));

    /* ---- __getOpenMode ------------------------------------------------------------------------ */
    mem_wr32(VA__exitfopen, 0u);
    CHECK(c_gom("x", 2u, &oflag, &pmode) == 0u && oflag == 0xAAAAu && pmode == 0xBBBBu &&
          mem_rd32(VA__exitfopen) == 0u, "unknown first character: 0, nothing stored");
    CHECK(c_gom("", 1u, &oflag, &pmode) == 0u && oflag == 0xAAAAu, "empty mode: 0");
    r = c_gom("r", 2u, &oflag, &pmode);
    CHECK(r == (F_READ | bin40) && oflag == (0x0001u | fm) && pmode == 0u,
          "\"r\": %04X %04X %04X", r, oflag, pmode);
    CHECK(mem_rd32(VA__exitfopen) == 0x10004030u, "_exitfopen = 1000:4030 (%08X)",
          mem_rd32(VA__exitfopen));
    r = c_gom("w", 2u, &oflag, &pmode);
    CHECK(r == (F_WRIT | bin40) && oflag == (0x0302u | fm) && pmode == 0x80u,
          "\"w\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("a", 2u, &oflag, &pmode);
    CHECK(r == (F_WRIT | bin40) && oflag == (0x0902u | fm) && pmode == 0x80u,
          "\"a\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("r+", 3u, &oflag, &pmode);
    CHECK(r == (3u | bin40) && oflag == (0x0004u | fm) && pmode == 0x180u,
          "\"r+\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("w+", 3u, &oflag, &pmode);
    CHECK(r == (3u | bin40) && oflag == (0x0304u | fm) && pmode == 0x180u,
          "\"w+\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("a+", 3u, &oflag, &pmode);
    CHECK(r == (3u | bin40) && oflag == (0x0904u | fm) && pmode == 0x180u,
          "\"a+\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("rb", 3u, &oflag, &pmode);
    CHECK(r == 0x41u && oflag == 0x8001u && pmode == 0u, "\"rb\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("rt", 3u, &oflag, &pmode);
    CHECK(r == 0x01u && oflag == 0x4001u && pmode == 0u, "\"rt\": %04X %04X %04X", r, oflag, pmode);
    r = c_gom("wb+", 4u, &oflag, &pmode);
    CHECK(r == 0x43u && oflag == 0x8304u && pmode == 0x180u, "\"wb+\": %04X %04X %04X", r, oflag,
          pmode);
    r = c_gom("w+b", 4u, &oflag, &pmode);
    CHECK(r == 0x43u && oflag == 0x8304u && pmode == 0x180u, "\"w+b\": %04X %04X %04X", r, oflag,
          pmode);
    r = c_gom("at+", 4u, &oflag, &pmode);
    CHECK(r == 0x03u && oflag == 0x4904u && pmode == 0x180u, "\"at+\": %04X %04X %04X", r, oflag,
          pmode);
    r = c_gom("r+x", 4u, &oflag, &pmode);
    CHECK(r == (3u | bin40) && oflag == (0x0004u | fm) && pmode == 0x180u,
          "\"r+x\": %04X %04X %04X", r, oflag, pmode);
    /* a '+' after a character other than 't'/'b' is not an update mode */
    r = c_gom("rx+", 4u, &oflag, &pmode);
    CHECK(r == (1u | bin40) && oflag == (0x0001u | fm) && pmode == 0u,
          "\"rx+\": %04X %04X %04X", r, oflag, pmode);
    /* the byte after a one-character mode's terminator is read; a '+' there does not count */
    r = c_gom("r\0+", 3u, &oflag, &pmode);
    CHECK(r == (1u | bin40) && oflag == (0x0001u | fm) && pmode == 0u,
          "\"r\\0+\": %04X %04X %04X", r, oflag, pmode);

    /* ---- fopen "wt" and the output path ------------------------------------------------------- */
    fp = c_fopen("a.txt", "wt");
    CHECK(fp == S(5) && fd_of(fp) == 5, "fopen uses slot 5 and handle 5 (%08X, %d)", fp,
          fd_of(fp));
    CHECK(f16(fp, FLAGS) == (F_WRIT | F_BUF) && lvl(fp) == 0 && f16(fp, BSIZE) == 512u &&
          f32(fp, BUFFER) == f32(fp, CURP) && VM_SEL(f32(fp, BUFFER)) != VM_SEL_DGROUP &&
          f16(fp, ISTEMP) == 0u, "fopen state: flags %04X bsize %u", f16(fp, FLAGS),
          f16(fp, BSIZE));
    CHECK(host_file("A.TXT", hb, sizeof hb) == 0, "the file is created empty");
    buf = f32(fp, BUFFER);
    pend(fp, "AB\nC");
    CHECK(c_bbc(fp) == 5, "pending text output: 4 bytes and one newline");
    CHECK(c_ftell(fp) == 5, "ftell adds the pending output");
    CHECK(c_fflush(fp) == 0, "fflush writes");
    CHECK(lvl(fp) == -513 && f32(fp, CURP) == buf, "level -= count; curp = buffer (%d)", lvl(fp));
    n = host_file("A.TXT", hb, sizeof hb);
    CHECK(n == 5 && memcmp(hb, "AB\r\nC", 5) == 0, "text output translated (%ld bytes)", n);
    CHECK(c_ftell(fp) == 5, "nothing pending");
    CHECK(c_fclose(fp) == 0, "fclose");
    CHECK(fd_of(fp) == -1 && f16(fp, FLAGS) == 0u && lvl(fp) == 0 && f16(fp, BSIZE) == 0u &&
          f16(fp, TOKEN) == VM_OFF(fp) && openfd(5) == 0u, "fclose frees the slot and the handle");
    CHECK(c_fclose(fp) == -1, "fclose of a free slot: no handle closed, EOF");
    CHECK(c_fclose(0u) == -1, "fclose(NULL)");
    w16f(fp, TOKEN, 0u);
    CHECK(c_fclose(fp) == -1 && c_fflush(fp) == -1 && c_setvbuf(fp, 0u, 0, 16u) == -1,
          "a bad token: EOF");
    w16f(fp, TOKEN, VM_OFF(fp));
    CHECK(c_fopen("nope.txt", "rb") == 0u && fd_of(S(5)) == -1 && f16(S(5), FLAGS) == 0u,
          "fopen of a missing file: NULL, slot free");
    CHECK(c_fopen("a.txt", "q") == 0u && f16(S(5), FLAGS) == 0u, "fopen with a bad mode: NULL");

    /* ---- buffered text input ------------------------------------------------------------------ */
    fp = c_fopen("A.TXT", "rt");
    CHECK(fp == S(5) && f16(fp, FLAGS) == (F_READ | F_BUF), "\"rt\" flags %04X", f16(fp, FLAGS));
    CHECK(c_fgetc(fp) == 'A' && lvl(fp) == 3 && (f16(fp, FLAGS) & F_IN), "first fgetc fills");
    CHECK(c_ftell(fp) == 1, "ftell 1");
    CHECK(c_fgetc(fp) == 'B' && c_ftell(fp) == 2, "B, ftell 2");
    CHECK(c_fgetc(fp) == '\n' && c_ftell(fp) == 4, "newline, ftell 4 (CR LF on disk)");
    CHECK(c_fgetc(fp) == 'C' && c_ftell(fp) == 5, "C, ftell 5");
    CHECK(c_fgetc(fp) == -1 && f16(fp, FLAGS) == (F_READ | F_BUF | F_EOF) && lvl(fp) == 0,
          "EOF clears _F_IN, flags %04X", f16(fp, FLAGS));
    CHECK(c_fgetc(fp) == -1, "EOF again");
    CHECK(c_fseek(fp, 0, 0) == 0 && f16(fp, FLAGS) == (F_READ | F_BUF) && lvl(fp) == 0 &&
          f32(fp, CURP) == f32(fp, BUFFER), "fseek(0, SEEK_SET) clears EOF and empties the buffer");
    CHECK(c_fgetc(fp) == 'A', "A again");
    /* SEEK_CUR with unread input: 1 - (3 bytes + 1 newline) from the handle position 5 */
    CHECK(c_fseek(fp, 1, 1) == 0 && c_ftell(fp) == 2, "fseek(1, SEEK_CUR) lands at 2");
    CHECK(c_fgetc(fp) == '\n' && c_ftell(fp) == 4, "raw CR LF C read as newline");
    CHECK(c_pos(rt_fgetpos, fp, P(0x380u), "fgetpos") == 0 && mem_rd32(P(0x380u)) == 4u,
          "fgetpos 4");
    CHECK(c_fseek(fp, 0, 2) == 0 && c_ftell(fp) == 5, "fseek(0, SEEK_END)");
    CHECK(c_pos(rt_fsetpos, fp, P(0x380u), "fsetpos") == 0 && c_fgetc(fp) == 'C', "fsetpos");
    CHECK(c_fclose(fp) == 0, "fclose");

    /* ---- buffered binary input ---------------------------------------------------------------- */
    fp = c_fopen("A.TXT", "rb");
    CHECK(f16(fp, FLAGS) == (F_READ | F_BUF | F_BIN), "\"rb\" flags %04X", f16(fp, FLAGS));
    CHECK(c_fgetc(fp) == 'A' && c_bbc(fp) == 4, "binary: no newline adjustment");
    read_all(fp, "B\r\nC", 4u, "binary rest");
    CHECK(c_fclose(fp) == 0, "fclose");

    /* ---- unbuffered input --------------------------------------------------------------------- */
    fp = c_fopen("A.TXT", "rb");
    CHECK(c_setvbuf(fp, 0u, 2, 0u) == 0, "setvbuf _IONBF");
    CHECK(f16(fp, BSIZE) == 0u && f32(fp, BUFFER) == fp_add(fp, 5u) &&
          f32(fp, CURP) == fp_add(fp, 5u) && (f16(fp, FLAGS) & (F_BUF | F_LBUF)) == 0u,
          "unbuffered on &hold, flags %04X", f16(fp, FLAGS));
    CHECK(c_fgetc(fp) == 'A' && mem_rd8(VA_g_fgetcUnbufChar) == 'A', "one byte via g_fgetcUnbufChar");
    CHECK(c_fgetc(fp) == 'B' && c_ftell(fp) == 2, "ftell of an unbuffered stream");
    read_all(fp, "\r\nC", 3u, "unbuffered binary keeps CR");
    CHECK(c_fclose(fp) == 0, "fclose");
    fp = c_fopen("A.TXT", "rt");
    CHECK(c_setvbuf(fp, 0u, 2, 0u) == 0, "setvbuf _IONBF");
    read_all(fp, "AB\nC", 4u, "unbuffered text: read pairs CR with the next byte");
    CHECK(c_fclose(fp) == 0, "fclose");
    host_write("CR.TXT", "X\r\rY", 4u);
    fp = c_fopen("CR.TXT", "rt");
    CHECK(c_setvbuf(fp, 0u, 2, 0u) == 0, "setvbuf _IONBF");
    read_all(fp, "XY", 2u, "unbuffered text: a CR returned by read is skipped");
    CHECK(c_fclose(fp) == 0, "fclose");
    /* a failed read (-1) is not tested by the unbuffered path: the old byte is returned */
    fp = S(6);
    w16f(fp, FLAGS, F_READ);
    set_fd(fp, 9u);
    mem_wr8(VA_g_fgetcUnbufChar, 'Q');
    CHECK(c_fgetc(fp) == 'Q' && f16(fp, FLAGS) == (F_READ | F_IN),
          "read error returns g_fgetcUnbufChar, flags %04X", f16(fp, FLAGS));
    w16f(fp, FLAGS, 0u);
    set_fd(fp, 0xFFu);

    /* ---- setvbuf ------------------------------------------------------------------------------
     * The 7FFFh-byte buffer below takes a second sub-heap segment, so freeing an emptied head
     * segment later runs the recovered defect K1 (logged by rt_heap.c), as the listing does. */
    fp = c_fopen("A.TXT", "rb");
    CHECK(c_setvbuf(fp, 0u, 3, 16u) == -1 && f16(fp, BSIZE) == 512u, "type 3 rejected");
    CHECK(c_setvbuf(fp, 0u, 0, 0x8000u) == -1 && f16(fp, BSIZE) == 512u, "size 8000h rejected");
    CHECK(c_setvbuf(fp, 0u, -1, 16u) == 0 && f16(fp, BSIZE) == 16u &&
          (f16(fp, FLAGS) & (F_BUF | F_LBUF)) == F_BUF, "type -1 passes the signed test");
    CHECK(c_setvbuf(fp, P(0x200u), 1, 64u) == 0 && f32(fp, BUFFER) == P(0x200u) &&
          f32(fp, CURP) == P(0x200u) && f16(fp, BSIZE) == 64u &&
          (f16(fp, FLAGS) & (F_BUF | F_LBUF)) == F_LBUF, "a user buffer, line buffered");
    CHECK(c_setvbuf(fp, P(0x200u), 0, 0u) == 0 && f32(fp, BUFFER) == fp_add(fp, 5u) &&
          f16(fp, BSIZE) == 0u && (f16(fp, FLAGS) & (F_BUF | F_LBUF)) == 0u, "size 0: &hold");
    CHECK(c_setvbuf(fp, 0u, 0, 0x7FFFu) == 0 && f16(fp, BSIZE) == 0x7FFFu &&
          (f16(fp, FLAGS) & F_BUF), "size 7FFFh");
    CHECK(c_fgetc(fp) == 'A' && lvl(fp) == 4, "A, 4 unread");
    CHECK(c_setvbuf(fp, 0u, 0, 32u) == 0 && lvl(fp) == 0 && f16(fp, BSIZE) == 32u,
          "pending input synchronised by fseek");
    CHECK(c_fgetc(fp) == 'B', "B follows");
    CHECK(c_fclose(fp) == 0, "fclose");
    mem_wr16(VA_g_stdoutBuffered, 0u);
    mem_wr16(VA_g_stdinBuffered, 0u);
    CHECK(c_setvbuf(S(5), 0u, 2, 0u) == 0 && mem_rd16(VA_g_stdoutBuffered) == 0u &&
          mem_rd16(VA_g_stdinBuffered) == 0u, "another stream: no first-call flag");
    CHECK(c_setvbuf(S(1), 0u, 2, 0u) == 0 && mem_rd16(VA_g_stdoutBuffered) == 1u &&
          mem_rd16(VA_g_stdinBuffered) == 0u, "stdout recorded");
    CHECK(c_setvbuf(S(0), 0u, 2, 0u) == 0 && mem_rd16(VA_g_stdinBuffered) == 1u, "stdin recorded");

    /* ---- __mkname and temporary files --------------------------------------------------------- */
    v = c_mkname(0u, 0u, 7u);
    CHECK(v == VA_g_tmpNameBuffer && same_str(v, "TMP7.$$$"), "__mkname(NULL, NULL, 7)");
    v = c_mkname(P(0x200u), put(0x240u, "AB"), 65535u);
    CHECK(v == P(0x200u) && same_str(v, "AB65535.$$$"), "__mkname(s, \"AB\", 65535)");
    fp = c_fopen("TMP3.$$$", "wb");
    CHECK(fp == S(5) && host_file("TMP3.$$$", hb, sizeof hb) == 0, "temporary file created");
    w16f(fp, ISTEMP, 3u);
    CHECK(c_fclose(fp) == 0 && f16(fp, ISTEMP) == 0u && host_file("TMP3.$$$", hb, sizeof hb) < 0,
          "fclose deletes the temporary file");

    /* ---- flushall, fcloseall ------------------------------------------------------------------ */
    fp = c_fopen("A.TXT", "rb");
    expected = 0;
    for (i = 0; i < 20; i++) {
        expected += (f16(S(i), FLAGS) & 3u) ? 1 : 0;
    }
    CHECK(c_noarg(rt_flushall, "flushall") == expected, "flushall counts %d streams", expected);
    CHECK(c_fflush(0u) == 0, "fflush(NULL)");
    fp2 = c_fopen("B.TXT", "wb");
    CHECK(fp == S(5) && fp2 == S(6), "two streams");
    CHECK(c_noarg(rt_fcloseall, "fcloseall") == 2 && fd_of(fp) == -1 && fd_of(fp2) == -1 &&
          fd_of(S(0)) == 0, "fcloseall closes streams 5.. only");
    fp = c_fopen("A.TXT", "rb");
    set_fd(S(7), 12u);          /* a slot with a handle that is not open: close fails */
    CHECK(c_noarg(rt_fcloseall, "fcloseall") == -1 && fd_of(fp) == -1 && fd_of(S(7)) == -1,
          "a failed close makes fcloseall -1");

    /* ---- __getfp and a full table ------------------------------------------------------------- */
    for (i = 5; i < 20; i++) {
        set_fd(S(i), 0u);
    }
    CHECK(c_getfp() == 0u, "no free slot: NULL");
    CHECK(c_fopen("A.TXT", "rb") == 0u, "fopen without a free slot: NULL");
    /* with every slot in use the scan ends past the table: _openfd[11]'s low byte is tested */
    mem_wr16(VM_PTR(VM_SEL_DGROUP, VM_OFF(VA__openfd) + 22u), 0x0080u);
    CHECK(c_getfp() == VM_PTR(VM_SEL_DGROUP, 0x4E60u), "the scan returns DGROUP:4E60");
    mem_wr16(VM_PTR(VM_SEL_DGROUP, VM_OFF(VA__openfd) + 22u), 0u);
    set_fd(S(2), 0xFFu);
    CHECK(c_getfp() == S(2), "a free standard slot is found first");
    set_fd(S(2), 2u);
    for (i = 5; i < 20; i++) {
        set_fd(S(i), 0xFFu);
    }

    /* ---- __flushTermOutputs, _xfflush, _xfclose ----------------------------------------------- */
    fp = c_fopen("C.TXT", "wb");
    pend(fp, "XYZ");
    w16f(fp, FLAGS, (uint16_t)(f16(fp, FLAGS) | F_TERM));
    c_void(rt___flushTermOutputs, "__flushTermOutputs");
    n = host_file("C.TXT", hb, sizeof hb);
    CHECK(n == 3 && memcmp(hb, "XYZ", 3) == 0 && lvl(fp) == -513,
          "__flushTermOutputs flushes an output terminal stream (%ld bytes)", n);
    w16f(fp, FLAGS, (uint16_t)(f16(fp, FLAGS) & ~F_TERM));
    CHECK(c_setvbuf(S(1), P(0x200u), 0, 64u) == 0, "stdout buffered");
    pend(S(1), "HI");
    c_void(rt__xfflush, "_xfflush");
    CHECK(lvl(S(1)) == -65 && f32(S(1), CURP) == P(0x200u), "_xfflush flushes stdout (%d)",
          lvl(S(1)));
    c_void(rt__xfclose, "_xfclose");
    for (i = 0; i < 20; i++) {
        CHECK((f16(S(i), FLAGS) & 3u) == 0u && fd_of(S(i)) == -1, "_xfclose closed stream %d", i);
    }
    CHECK(openfd(5) == 0u, "handle 5 closed");

    vm_shutdown();
    printf("test_stdio: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
