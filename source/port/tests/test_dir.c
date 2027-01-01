/*
 * test_dir.c - the run-time drive, directory and environment functions of rt_dir.c over the
 * virtual DOS (phase 2), in a fresh run directory <outdir>/dir.  The DGROUP image (errno,
 * _doserrno, _dosErrorToSV, environ) is loaded at run time from the data directory's civ.exe.
 * Hand-written vectors: the virtual drive C: (1-based 3) and its 5 logical drives, the free
 * space reply, the current directory \CIV and the root, getcwd's ERANGE bound, getenv's
 * first-character test, '=' check, case sensitivity and its two terminators, and the
 * call-model invariants (SP after the caller's drop; SI, DI, BP and DS preserved).
 *
 * Usage: test_dir <gamedata> <outdir>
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

static int str_at(vptr_t p, const char *expect)
{
    char buf[300];
    uint32_t i;
    for (i = 0; i + 1u < sizeof buf; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, i));
        if (buf[i] == '\0') {
            break;
        }
    }
    buf[i] = '\0';
    return strcmp(buf, expect) == 0;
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

/* ---- callers ----------------------------------------------------------------------------------- */
static int16_t c_void(int16_t (*f)(uint32_t), const char *what)
{
    Regs r = save();
    int16_t v = f(RA_TEST);
    same_regs(r, what);
    CHECK((uint16_t)v == cpu.ax, "%s AX", what);
    return v;
}

static int16_t c_int(int16_t (*f)(uint32_t, int16_t), int16_t a, const char *what)
{
    Regs r = save();
    int16_t v;
    stk_push16((uint16_t)a);
    v = f(RA_TEST, a);
    stk_drop(2u);
    same_regs(r, what);
    CHECK((uint16_t)v == cpu.ax, "%s AX", what);
    return v;
}

static int16_t c_chdir(const char *path)
{
    Regs r = save();
    vptr_t p = put(0x300u, path);
    int16_t v;
    stk_push32(p);
    v = rt_chdir(RA_TEST, p);
    stk_drop(4u);
    same_regs(r, "chdir");
    CHECK((uint16_t)v == cpu.ax, "chdir AX");
    return v;
}

static void c_dos_getdrive(vptr_t out)
{
    Regs r = save();
    stk_push32(out);
    rt__dos_getdrive(RA_TEST, out);
    stk_drop(4u);
    same_regs(r, "_dos_getdrive");
}

static void c_dos_setdrive(uint16_t drive, vptr_t out)
{
    Regs r = save();
    stk_push32(out);
    stk_push16(drive);
    rt__dos_setdrive(RA_TEST, drive, out);
    stk_drop(6u);
    same_regs(r, "_dos_setdrive");
}

static uint16_t c_getdiskfree(uint16_t drive, vptr_t out)
{
    Regs r = save();
    uint16_t v;
    stk_push32(out);
    stk_push16(drive);
    v = rt__dos_getdiskfree(RA_TEST, drive, out);
    stk_drop(6u);
    same_regs(r, "_dos_getdiskfree");
    CHECK(v == cpu.ax, "_dos_getdiskfree AX");
    return v;
}

static int16_t c_getcurdir(int16_t drive, vptr_t out)
{
    Regs r = save();
    int16_t v;
    stk_push32(out);
    stk_push16((uint16_t)drive);
    v = rt_getcurdir(RA_TEST, drive, out);
    stk_drop(6u);
    same_regs(r, "getcurdir");
    CHECK((uint16_t)v == cpu.ax, "getcurdir AX");
    return v;
}

static vptr_t c_getcwd(vptr_t buf, int16_t len)
{
    Regs r = save();
    vptr_t v;
    stk_push16((uint16_t)len);
    stk_push32(buf);
    v = rt_getcwd(RA_TEST, buf, len);
    stk_drop(6u);
    same_regs(r, "getcwd");
    CHECK(v == (((uint32_t)cpu.dx << 16) | cpu.ax), "getcwd DX:AX");
    return v;
}

static vptr_t c_getenv(vptr_t name)
{
    Regs r = save();
    vptr_t v;
    stk_push32(name);
    v = rt_getenv(RA_TEST, name);
    stk_drop(4u);
    same_regs(r, "getenv");
    CHECK(v == (((uint32_t)cpu.dx << 16) | cpu.ax), "getenv DX:AX");
    return v;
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
    snprintf(g_dir, sizeof g_dir, "%s/dir", outdir);
    (void)_mkdir(g_dir);
    hh_set_datadir(g_dir);
    dos_init();
    return 0;
}

int main(int argc, char **argv)
{
    int16_t v;
    vptr_t p;
    if (argc < 3) {
        fprintf(stderr, "usage: test_dir <gamedata> <outdir>\n");
        return 2;
    }
    if (setup(argv[1], argv[2]) != 0) {
        return 1;
    }

    /* ---- drives ------------------------------------------------------------------------------- */
    CHECK(c_void(rt__getdrive, "_getdrive") == (int16_t)(DOS_DRIVE + 1u), "_getdrive is C: (3)");
    CHECK(c_void(rt_getdisk, "getdisk") == (int16_t)DOS_DRIVE, "getdisk is C: (2)");
    mem_wr16(P(0x000u), 0xAAAAu);
    c_dos_getdrive(P(0x000u));
    CHECK(mem_rd16(P(0x000u)) == DOS_DRIVE + 1u, "_dos_getdrive stores 3 with AH cleared: %04X",
          mem_rd16(P(0x000u)));
    mem_wr16(P(0x000u), 0xAAAAu);
    c_dos_setdrive(3u, P(0x000u));
    CHECK(mem_rd16(P(0x000u)) == DOS_NDRIVES, "_dos_setdrive stores the drive count: %04X",
          mem_rd16(P(0x000u)));
    CHECK(c_int(rt__chdrive, 3, "_chdrive") == 0, "_chdrive(3) succeeds");
    mem_wr16(VA_errno, 0x7777u);
    CHECK(c_int(rt__chdrive, 4, "_chdrive") == -1, "_chdrive(4) fails: D: is not selectable");
    CHECK((uint16_t)err_no() == 0x7777u, "_chdrive leaves errno alone");
    CHECK(c_void(rt__getdrive, "_getdrive") == 3, "still on C:");

    /* ---- free space ----------------------------------------------------------------------------- */
    mem_write_bytes(P(0x010u), "\xAA\xAA\xAA\xAA\xAA\xAA\xAA\xAA\xAA\xAA", 10u);
    CHECK(c_getdiskfree(0u, P(0x010u)) == 0u, "_dos_getdiskfree(0) succeeds");
    CHECK(mem_rd16(P(0x010u)) == 0xFFF0u && mem_rd16(P(0x012u)) == 0x7FFFu &&
              mem_rd16(P(0x014u)) == 8u && mem_rd16(P(0x016u)) == 512u &&
              mem_rd16(P(0x018u)) == 0xAAAAu,
          "diskfree_t total/avail/sectors/bytes: %04X %04X %04X %04X", mem_rd16(P(0x010u)),
          mem_rd16(P(0x012u)), mem_rd16(P(0x014u)), mem_rd16(P(0x016u)));
    CHECK(c_getdiskfree(3u, P(0x010u)) == 0u, "_dos_getdiskfree(3) succeeds");
    mem_write_bytes(P(0x010u), "\xAA\xAA\xAA\xAA\xAA\xAA\xAA\xAA", 8u);
    CHECK(c_getdiskfree(4u, P(0x010u)) == 0x13u && err_no() == 0x13, "_dos_getdiskfree(4): 13h");
    CHECK(mem_rd16(P(0x010u)) == 0xAAAAu && mem_rd16(P(0x016u)) == 0xAAAAu,
          "the table is untouched on failure");

    /* ---- current directory ---------------------------------------------------------------------- */
    CHECK(c_getcurdir(0, P(0x020u)) == 0 && str_at(P(0x020u), "CIV"), "getcurdir(0): CIV");
    CHECK(c_getcurdir(3, P(0x020u)) == 0 && str_at(P(0x020u), "CIV"), "getcurdir(3): CIV");
    v = c_getcurdir(4, P(0x020u));
    CHECK(v == -1 && dos_err() == 15 && err_no() == errno_of(15u), "getcurdir(4): %d %d", v, dos_err());
    p = c_getcwd(P(0x040u), 0x100);
    CHECK(p == P(0x040u) && str_at(p, "C:\\CIV"), "getcwd: C:\\CIV");
    mem_wr16(VA_errno, 0u);
    CHECK(c_getcwd(P(0x040u), 6) == 0u && err_no() == 0x22, "getcwd: strlen 6 >= buflen 6 is ERANGE");
    CHECK(c_getcwd(P(0x080u), 7) == P(0x080u) && str_at(P(0x080u), "C:\\CIV"), "buflen 7 fits");
    CHECK(c_getcwd(P(0x080u), -1) == P(0x080u), "buflen is compared unsigned (0xFFFF)");

    CHECK(c_chdir("\\") == 0, "chdir to the root");
    CHECK(c_getcurdir(0, P(0x020u)) == 0 && str_at(P(0x020u), ""), "getcurdir at the root: empty");
    CHECK(c_getcwd(P(0x040u), 0x100) == P(0x040u) && str_at(P(0x040u), "C:\\"), "getcwd at the root");
    CHECK(c_chdir("C:\\CIV") == 0, "chdir C:\\CIV");
    CHECK(c_getcwd(P(0x040u), 0x100) == P(0x040u) && str_at(P(0x040u), "C:\\CIV"), "back in \\CIV");
    v = c_chdir("NOPE");
    CHECK(v == -1 && dos_err() == 3 && err_no() == errno_of(3u), "chdir NOPE: %d %d", v, dos_err());
    v = c_chdir("D:\\");
    CHECK(v == -1 && dos_err() == 3, "chdir D:\\ is not reachable: %d %d", v, dos_err());
    CHECK(c_getcwd(P(0x040u), 0x100) == P(0x040u) && str_at(P(0x040u), "C:\\CIV"), "unchanged");

    /* ---- environment ------------------------------------------------------------------------------ */
    {
        static const char *const entries[] = {"PATH=C:\\DOS", "TZ=EST5EDT", "T=x", "", "LATE=1"};
        uint16_t off = 0x100u;
        uint32_t i;
        vptr_t name;
        for (i = 0; i < 5u; i++) {
            mem_wr32(P((uint16_t)(0x200u + 4u * i)), put(off, entries[i]));
            off = (uint16_t)(off + strlen(entries[i]) + 1u);
        }
        mem_wr32(P(0x214u), 0u);
        mem_wr32(VA_environ, P(0x200u));
        name = put(0x380u, "TZ");
        p = c_getenv(name);
        CHECK(p != 0u && str_at(p, "EST5EDT"), "getenv TZ");
        name = put(0x380u, "T");
        p = c_getenv(name);
        CHECK(p != 0u && str_at(p, "x"), "getenv T needs the '=' (skips TZ=)");
        name = put(0x380u, "PATH");
        p = c_getenv(name);
        CHECK(p != 0u && str_at(p, "C:\\DOS"), "getenv PATH");
        name = put(0x380u, "tz");
        CHECK(c_getenv(name) == 0u, "getenv is case-sensitive");
        name = put(0x380u, "LATE");
        CHECK(c_getenv(name) == 0u, "an empty entry ends the scan");
        name = put(0x380u, "");
        CHECK(c_getenv(name) == 0u, "an empty name");
        CHECK(c_getenv(0u) == 0u, "a NULL name");
        mem_wr32(P(0x20Cu), 0u);
        name = put(0x380u, "MISSING");
        CHECK(c_getenv(name) == 0u, "a NULL entry ends the scan");
        mem_wr32(VA_environ, 0u);
        name = put(0x380u, "TZ");
        CHECK(c_getenv(name) == 0u, "a NULL environ");
    }

    dos_shutdown();
    vm_shutdown();
    printf("test_dir: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
