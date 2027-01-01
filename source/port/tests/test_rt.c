/*
 * test_rt.c - unit tests of the run-time layer (phase 2): hand-written vectors for the string
 * and memory functions of segment 1000, including the cases that distinguish the Borland code
 * from a generic C library (stricmp's unfolded terminator difference, word-wise overlapping
 * memcpy, movmem's backward copy, strrchr's low-byte compare, strncmp's scanned count) and the
 * call-model invariants (SP restored by the caller's drop, SI/DI/BP/DS preserved, DX:AX result).
 *
 * Usage: test_rt <gamedata> <outdir>   (the arguments are not used)
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/vm.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u   /* a return address outside every code segment */
#define RA_1000(off) (0x10000000u | (uint32_t)(off))   /* a call site in segment 1000 */

static int g_checks;
static int g_fail;
static uint16_t g_sel;        /* 0x100-byte test block */
static uint16_t g_sel2;       /* second block (movedata) */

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

static void setup(void)
{
    uint16_t h;
    vm_init();
    if (vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) != 0) {
        printf("FAIL: DGROUP\n");
        g_fail++;
    }
    g_sel = vm_block_alloc(0x100u, 0x40u, &h);
    g_sel2 = vm_block_alloc(0x100u, 0x40u, &h);
    cpu.si = 0x5111u;
    cpu.di = 0xD111u;
    cpu.bp = 0xC000u;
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

static void put_raw(uint16_t off, const char *s, uint32_t n)
{
    mem_write_bytes(P(off), s, n);
}

static int same(uint16_t off, const char *expect, uint32_t n)
{
    char buf[64];
    mem_read_bytes(P(off), buf, n);
    return memcmp(buf, expect, n) == 0;
}

/* register state around one call (the call model: the callee restores SI, DI, BP and DS; the
 * caller's stk_drop restores SP) */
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

static uint32_t dxax(void)
{
    return ((uint32_t)cpu.dx << 16) | cpu.ax;
}

/* ---- call helpers: push the arguments as a cdecl caller does, call, drop ------------------ */
static vptr_t c_strcpy(vptr_t d, vptr_t s)
{
    Regs r = save();
    vptr_t v;
    stk_push32(s);
    stk_push32(d);
    v = rt_strcpy(RA_TEST, d, s);
    stk_drop(8u);
    same_regs(r, "strcpy");
    CHECK(dxax() == v, "strcpy DX:AX");
    return v;
}

static vptr_t c_strcat(vptr_t d, vptr_t s)
{
    Regs r = save();
    vptr_t v;
    stk_push32(s);
    stk_push32(d);
    v = rt_strcat(RA_TEST, d, s);
    stk_drop(8u);
    same_regs(r, "strcat");
    CHECK(dxax() == v, "strcat DX:AX");
    return v;
}

static uint16_t c_strlen(vptr_t s)
{
    Regs r = save();
    uint16_t v;
    stk_push32(s);
    v = rt_strlen(RA_TEST, s);
    stk_drop(4u);
    same_regs(r, "strlen");
    CHECK(cpu.ax == v, "strlen AX");
    return v;
}

static int16_t c_strcmp(vptr_t a, vptr_t b)
{
    Regs r = save();
    int16_t v;
    stk_push32(b);
    stk_push32(a);
    v = rt_strcmp(RA_TEST, a, b);
    stk_drop(8u);
    same_regs(r, "strcmp");
    CHECK(cpu.ax == (uint16_t)v, "strcmp AX");
    return v;
}

static int16_t c_stricmp(vptr_t a, vptr_t b)
{
    Regs r = save();
    int16_t v;
    stk_push32(b);
    stk_push32(a);
    v = rt_stricmp(RA_TEST, a, b);
    stk_drop(8u);
    same_regs(r, "stricmp");
    CHECK(cpu.ax == (uint16_t)v, "stricmp AX");
    return v;
}

static int16_t c_strncmp(vptr_t a, vptr_t b, uint16_t n)
{
    Regs r = save();
    int16_t v;
    stk_push16(n);
    stk_push32(b);
    stk_push32(a);
    v = rt_strncmp(RA_TEST, a, b, n);
    stk_drop(10u);
    same_regs(r, "strncmp");
    CHECK(cpu.ax == (uint16_t)v, "strncmp AX");
    return v;
}

static vptr_t c_strncpy(vptr_t d, vptr_t s, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push32(s);
    stk_push32(d);
    v = rt_strncpy(RA_TEST, d, s, n);
    stk_drop(10u);
    same_regs(r, "strncpy");
    CHECK(dxax() == v, "strncpy DX:AX");
    return v;
}

static vptr_t c_strrchr(vptr_t s, int16_t c)
{
    Regs r = save();
    vptr_t v;
    stk_push16((uint16_t)c);
    stk_push32(s);
    v = rt_strrchr(RA_TEST, s, c);
    stk_drop(6u);
    same_regs(r, "strrchr");
    CHECK(dxax() == v, "strrchr DX:AX");
    return v;
}

static vptr_t c_strstr(vptr_t a, vptr_t b)
{
    Regs r = save();
    vptr_t v;
    stk_push32(b);
    stk_push32(a);
    v = rt_strstr(RA_TEST, a, b);
    stk_drop(8u);
    same_regs(r, "strstr");
    CHECK(dxax() == v, "strstr DX:AX");
    return v;
}

static vptr_t c_stpcpy(vptr_t d, vptr_t s)
{
    Regs r = save();
    vptr_t v;
    stk_push32(s);
    stk_push32(d);
    v = rt_stpcpy(RA_TEST, d, s);
    stk_drop(8u);
    same_regs(r, "stpcpy");
    CHECK(dxax() == v, "stpcpy DX:AX");
    return v;
}

static vptr_t c_memcpy(vptr_t d, vptr_t s, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push32(s);
    stk_push32(d);
    v = rt_memcpy(RA_TEST, d, s, n);
    stk_drop(10u);
    same_regs(r, "memcpy");
    CHECK(dxax() == v, "memcpy DX:AX");
    return v;
}

static vptr_t c_fmemcpy(vptr_t d, vptr_t s, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push32(s);
    stk_push32(d);
    v = rt__fmemcpy(RA_TEST, d, s, n);
    stk_drop(10u);
    same_regs(r, "_fmemcpy");
    CHECK(dxax() == v, "_fmemcpy DX:AX");
    return v;
}

static void c_setmem(vptr_t d, uint16_t n, uint8_t value, uint8_t stale_ah)
{
    Regs r = save();
    stk_push16((uint16_t)(((uint16_t)stale_ah << 8) | value));   /* mov al,value; push ax */
    stk_push16(n);
    stk_push32(d);
    rt_setmem(RA_TEST, d, n, (int8_t)value);
    stk_drop(8u);
    same_regs(r, "setmem");
}

static vptr_t c_memset(vptr_t s, int16_t c, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push16((uint16_t)c);
    stk_push32(s);
    v = rt_memset(RA_TEST, s, c, n);
    stk_drop(8u);
    same_regs(r, "memset");
    CHECK(dxax() == v, "memset DX:AX");
    return v;
}

static vptr_t c_fmemset(vptr_t s, int16_t c, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push16((uint16_t)c);
    stk_push32(s);
    v = rt__fmemset(RA_TEST, s, c, n);
    stk_drop(8u);
    same_regs(r, "_fmemset");
    CHECK(dxax() == v, "_fmemset DX:AX");
    return v;
}

static void c_movedata(uint16_t ss, uint16_t so, uint16_t ds, uint16_t dof, uint16_t n)
{
    Regs r = save();
    stk_push16(n);
    stk_push16(dof);
    stk_push16(ds);
    stk_push16(so);
    stk_push16(ss);
    rt_movedata(RA_TEST, ss, so, ds, dof, n);
    stk_drop(10u);
    same_regs(r, "movedata");
}

static void c_movmem(vptr_t s, vptr_t d, uint16_t n)
{
    Regs r = save();
    stk_push16(n);
    stk_push32(d);
    stk_push32(s);
    rt_movmem(RA_TEST, s, d, n);
    stk_drop(10u);
    same_regs(r, "movmem");
}

static vptr_t c_memmove(vptr_t d, vptr_t s, uint16_t n)
{
    Regs r = save();
    vptr_t v;
    stk_push16(n);
    stk_push32(s);
    stk_push32(d);
    v = rt_memmove(RA_TEST, d, s, n);
    stk_drop(10u);
    same_regs(r, "memmove");
    CHECK(dxax() == v, "memmove DX:AX");
    return v;
}

/* ---- tests --------------------------------------------------------------------------------- */
static void test_strings(void)
{
    vptr_t v;
    setup();

    /* strcpy: returns dest, copies the terminator, leaves the bytes after it */
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_strcpy(P(0x40u), put(0x10u, "HELLO"));
    CHECK(v == P(0x40u), "strcpy result");
    CHECK(same(0x40u, "HELLO\0zz", 8u), "strcpy bytes");

    /* strcat: odd and even source offsets, empty source */
    put(0x60u, "AB");
    v = c_strcat(P(0x60u), put(0x21u, "CDE"));
    CHECK(v == P(0x60u) && same(0x60u, "ABCDE", 6u), "strcat odd source");
    v = c_strcat(P(0x60u), put(0x30u, "FGHI"));
    CHECK(v == P(0x60u) && same(0x60u, "ABCDEFGHI", 10u), "strcat even source");
    v = c_strcat(P(0x60u), put(0x2Fu, ""));
    CHECK(v == P(0x60u) && same(0x60u, "ABCDEFGHI", 10u), "strcat empty source");

    /* strlen: NULL far pointer gives 0 */
    CHECK(c_strlen(put(0x10u, "")) == 0u, "strlen empty");
    CHECK(c_strlen(put(0x10u, "HELLO")) == 5u, "strlen 5");
    CHECK(c_strlen(0u) == 0u, "strlen NULL");

    /* strcmp: unsigned byte difference of the first difference / terminator */
    CHECK(c_strcmp(put(0x10u, "ABC"), put(0x20u, "ABC")) == 0, "strcmp equal");
    CHECK(c_strcmp(put(0x10u, "ABC"), put(0x20u, "ABD")) == -1, "strcmp C-D");
    CHECK(c_strcmp(put(0x10u, "AB"), put(0x20u, "ABC")) == -67, "strcmp 0-C");
    CHECK(c_strcmp(put(0x10u, "ABC"), put(0x20u, "AB")) == 67, "strcmp C-0");
    CHECK(c_strcmp(put(0x10u, "\x80"), put(0x20u, "A")) == 63, "strcmp unsigned bytes");

    /* stricmp: folds a..z only; at the end of s1 the s2 byte is not folded */
    CHECK(c_stricmp(put(0x10u, "abc"), put(0x20u, "ABC")) == 0, "stricmp equal");
    CHECK(c_stricmp(put(0x10u, "abc"), put(0x20u, "ABD")) == -1, "stricmp C-D");
    CHECK(c_stricmp(put(0x10u, ""), put(0x20u, "a")) == -97, "stricmp 0-'a' unfolded");
    CHECK(c_stricmp(put(0x10u, "a"), put(0x20u, "")) == 65, "stricmp 'A'-0 folded");
    CHECK(c_stricmp(put(0x10u, "["), put(0x20u, "{")) == -32, "stricmp outside a..z");
    CHECK(c_stricmp(put(0x10u, "_"), put(0x20u, "a")) == 30, "stricmp '_'-'A'");

    /* strncmp: compares min(maxlen, strlen(s2)+1) bytes */
    CHECK(c_strncmp(put(0x10u, "ABC"), put(0x20u, "XYZ"), 0u) == 0, "strncmp 0");
    CHECK(c_strncmp(put(0x10u, "ABC"), put(0x20u, "ABD"), 2u) == 0, "strncmp 2");
    CHECK(c_strncmp(put(0x10u, "ABC"), put(0x20u, "ABD"), 3u) == -1, "strncmp 3");
    CHECK(c_strncmp(put(0x10u, "AB"), put(0x20u, "ABC"), 5u) == -67, "strncmp past s1");
    CHECK(c_strncmp(put(0x10u, "ABC"), put(0x20u, "AB"), 9u) == 67, "strncmp past s2");

    /* strncpy: pads with NULs; no terminator when src is longer */
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_strncpy(P(0x40u), put(0x10u, "AB"), 5u);
    CHECK(v == P(0x40u) && same(0x40u, "AB\0\0\0zzz", 8u), "strncpy pad");
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_strncpy(P(0x40u), put(0x10u, "ABCDEF"), 3u);
    CHECK(v == P(0x40u) && same(0x40u, "ABCzzzzz", 8u), "strncpy truncate");
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_strncpy(P(0x40u), put(0x10u, "ABCDEF"), 0u);
    CHECK(v == P(0x40u) && same(0x40u, "zzzzzzzz", 8u), "strncpy 0");

    /* strrchr: last match; the terminator matches 0; only the low byte of c counts */
    put(0x10u, "ABCABC");
    CHECK(c_strrchr(P(0x10u), 'B') == P(0x14u), "strrchr last B");
    CHECK(c_strrchr(P(0x10u), 'Z') == 0u, "strrchr none");
    CHECK(c_strrchr(P(0x10u), 0) == P(0x16u), "strrchr terminator");
    CHECK(c_strrchr(P(0x10u), 0x142) == P(0x14u), "strrchr low byte");
    CHECK(c_strrchr(put(0x10u, ""), 'A') == 0u, "strrchr empty");

    /* strstr */
    put(0x10u, "HELLO WORLD");
    CHECK(c_strstr(P(0x10u), put(0x80u, "WORLD")) == P(0x16u), "strstr WORLD");
    CHECK(c_strstr(P(0x10u), put(0x80u, "")) == P(0x10u), "strstr empty needle");
    CHECK(c_strstr(put(0x10u, ""), put(0x80u, "")) == P(0x10u), "strstr both empty");
    CHECK(c_strstr(put(0x10u, "ABC"), put(0x80u, "ABCD")) == 0u, "strstr longer needle");
    CHECK(c_strstr(put(0x10u, "AAB"), put(0x80u, "AB")) == P(0x11u), "strstr retry");
    CHECK(c_strstr(put(0x10u, "ABC"), put(0x80u, "C")) == P(0x12u), "strstr last char");
    CHECK(c_strstr(put(0x10u, "ABC"), put(0x80u, "CD")) == 0u, "strstr past end");
    CHECK(c_strstr(put(0x10u, "ABC"), put(0x80u, "D")) == 0u, "strstr absent");

    /* stpcpy: returns dest + strlen(src) */
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_stpcpy(P(0x40u), put(0x10u, "ABC"));
    CHECK(v == P(0x43u) && same(0x40u, "ABC\0zzzz", 8u), "stpcpy");
}

static void test_memory(void)
{
    vptr_t v;
    setup();

    /* memcpy: word-wise forward copy; an overlapping copy repeats words, not bytes */
    put_raw(0x10u, "ABCDEF", 6u);
    v = c_memcpy(P(0x11u), P(0x10u), 4u);
    CHECK(v == P(0x11u) && same(0x10u, "AABBDF", 6u), "memcpy overlapping word-wise");
    put_raw(0x10u, "ABCDEFG", 7u);
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_memcpy(P(0x40u), P(0x10u), 5u);
    CHECK(v == P(0x40u) && same(0x40u, "ABCDEzzz", 8u), "memcpy odd count");
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_fmemcpy(P(0x41u), P(0x10u), 3u);
    CHECK(v == P(0x41u) && same(0x40u, "zABCzzzz", 8u), "_fmemcpy");

    /* setmem / _fsetmem through memset / _fmemset: odd destinations, zero length, char 0x80 */
    put_raw(0x40u, "zzzzzzzz", 8u);
    c_setmem(P(0x41u), 0u, 'A', 0x12u);
    CHECK(same(0x40u, "zzzzzzzz", 8u), "setmem 0 at odd");
    c_setmem(P(0x41u), 3u, 0x80u, 0x34u);
    CHECK(same(0x40u, "z\x80\x80\x80zzzz", 8u), "setmem odd");
    CHECK(cpu.ax == 0x8080u, "setmem AX");
    put_raw(0x40u, "zzzzzzzz", 8u);
    cpu.ax = 0xAB00u;
    v = c_memset(P(0x40u), 0x141, 4u);
    CHECK(v == P(0x40u) && same(0x40u, "AAAAzzzz", 8u), "memset low byte of c");
    put_raw(0x40u, "zzzzzzzz", 8u);
    v = c_fmemset(P(0x43u), 'B', 5u);
    CHECK(v == P(0x43u) && same(0x40u, "zzzBBBBB", 8u), "_fmemset odd");

    /* movedata between two blocks */
    put_raw(0x10u, "ABCDE", 5u);
    mem_write_bytes(VM_PTR(g_sel2, 0x20u), "zzzzzz", 6u);
    c_movedata(g_sel, 0x10u, g_sel2, 0x21u, 3u);
    {
        char b[6];
        mem_read_bytes(VM_PTR(g_sel2, 0x20u), b, 6u);
        CHECK(memcmp(b, "zABCzz", 6) == 0, "movedata");
    }

    /* movmem / memmove: backwards when src is below dest, both alignments */
    put_raw(0x10u, "ABCDEF", 6u);
    c_movmem(P(0x10u), P(0x11u), 4u);
    CHECK(same(0x10u, "AABCDF", 6u), "movmem backward even");
    put_raw(0x11u, "ABCDEF", 6u);
    c_movmem(P(0x11u), P(0x12u), 4u);
    CHECK(same(0x11u, "AABCDF", 6u), "movmem backward odd");
    put_raw(0x11u, "ABCDEF", 6u);
    c_movmem(P(0x11u), P(0x12u), 3u);
    CHECK(same(0x11u, "AABCEF", 6u), "movmem backward odd count");
    put_raw(0x10u, "ABCDEF", 6u);
    c_movmem(P(0x11u), P(0x10u), 4u);
    CHECK(same(0x10u, "BCDEEF", 6u), "movmem forward");
    put_raw(0x10u, "ABCDEF", 6u);
    c_movmem(P(0x10u), P(0x11u), 0u);
    CHECK(same(0x10u, "ABCDEF", 6u), "movmem 0");
    put_raw(0x10u, "ABCDEF", 6u);
    v = c_memmove(P(0x11u), P(0x10u), 5u);
    CHECK(v == P(0x11u) && same(0x10u, "AABCDE", 6u), "memmove");
}

/* ---- stack residue: the lowest byte below SP0 that a call wrote ------------------------- */
static void sentinel(uint16_t sp0, uint8_t v)
{
    uint16_t d;
    for (d = 1u; d <= 0x100u; d++) {
        mem_wr8(SS_PTR((uint16_t)(sp0 - d)), v);
    }
}

static uint16_t depth(uint16_t sp0, uint8_t v)
{
    uint16_t d;
    for (d = 0x100u; d > 0u; d--) {
        if (mem_rd8(SS_PTR((uint16_t)(sp0 - d))) != v) {
            return d;
        }
    }
    return 0u;
}

/* run `call` twice with two sentinels; the deepest write must be `expect` bytes below SP0 (the
 * caller's SP after its argument pushes, computed from the listing by hand) */
#define DEPTH(expect, pushes, call, what)                                                     \
    do {                                                                                      \
        uint16_t sp0_;                                                                        \
        uint16_t d1_ = 0u;                                                                    \
        uint16_t d2_ = 0u;                                                                    \
        int k_;                                                                               \
        for (k_ = 0; k_ < 2; k_++) {                                                          \
            uint16_t base_ = cpu.sp;                                                          \
            pushes;                                                                           \
            sp0_ = cpu.sp;                                                                    \
            sentinel(sp0_, k_ ? 0x5Au : 0xA5u);                                               \
            call;                                                                             \
            if (k_ == 0) {                                                                    \
                d1_ = depth(sp0_, 0xA5u);                                                     \
            } else {                                                                          \
                d2_ = depth(sp0_, 0x5Au);                                                     \
            }                                                                                 \
            cpu.sp = base_;                                                                   \
        }                                                                                     \
        CHECK((d1_ > d2_ ? d1_ : d2_) == (expect), "%s: stack depth %u, expected %u", what,   \
              (unsigned)(d1_ > d2_ ? d1_ : d2_), (unsigned)(expect));                         \
    } while (0)

static void test_numbers(void)
{
    static const int16_t seq1[8] = {346, 130, 10982, 1090, 11656, 7117, 17595, 6415};
    int i;
    Regs r;
    vptr_t v;
    setup();

    /* srand / rand: the formula of the listing (seed * 0x015A4E35 + 1, high word & 0x7FFF) */
    r = save();
    stk_push16(1u);
    rt_srand(RA_TEST, 1u);
    stk_drop(2u);
    same_regs(r, "srand");
    CHECK(mem_rd32(VA_g_randSeed) == 1u, "srand seed");
    for (i = 0; i < 8; i++) {
        int16_t x;
        r = save();
        x = rt_rand(RA_TEST);
        same_regs(r, "rand");
        CHECK(x == seq1[i] && cpu.ax == (uint16_t)x &&
                  cpu.dx == ((mem_rd16(VA_g_randSeed + 2u) & 0x8000u) ? 0xFFFFu : 0u),
              "rand %d: %d", i, x);
    }
    CHECK(mem_rd32(VA_g_randSeed) == 0x190F3A19u, "rand seed after 8");
    mem_wr32(VA_g_randSeed, 0xFFFF0000u);
    stk_push16(0x1234u);
    rt_srand(RA_TEST, 0x1234u);
    stk_drop(2u);
    CHECK(mem_rd32(VA_g_randSeed) == 0x1234u, "srand clears the high word");
    {
        int16_t x1 = rt_rand(RA_TEST);
        int16_t x2 = rt_rand(RA_TEST);
        int16_t x3 = rt_rand(RA_TEST);
        CHECK(x1 == 8151 && x2 == 11177 && x3 == 8835, "rand after srand(0x1234): %d %d %d", x1, x2,
              x3);
    }
    mem_wr32(VA_g_randSeed, 0x7FFEFFFFu);
    (void)rt_rand(RA_TEST);
    CHECK(cpu.dx == ((mem_rd16(VA_g_randSeed + 2u) & 0x8000u) ? 0xFFFFu : 0u), "rand cwd");
    DEPTH(8u, (void)0, (void)rt_rand(RA_TEST), "rand");

    /* N_LXMUL / __LongMul */
    r = save();
    CHECK((uint32_t)rt_N_LXMUL(RA_TEST, 0x12345678, (int32_t)0x9ABCDEF0u) == 0x242D2080u &&
              dxax() == 0x242D2080u,
          "N_LXMUL");
    same_regs(r, "N_LXMUL");
    CHECK(rt___LongMul(RA_TEST, -5, 7) == -35 && dxax() == 0xFFFFFFDDu, "__LongMul");
    CHECK(rt___LongMul(RA_TEST, 0x10000, 0x10000) == 0, "__LongMul overflow");
    DEPTH(4u, (void)0, (void)rt_N_LXMUL(RA_TEST, 3, 5), "N_LXMUL");
    DEPTH(6u, (void)0, (void)rt___LongMul(RA_TEST, 3, 5), "__LongMul");

    /* F_LXLSH: counts >= 16 go through the 386's five-bit count masking */
    {
        static const uint8_t counts[9] = {0, 1, 15, 16, 17, 31, 32, 40, 255};
        static const uint32_t expect[9] = {0x12345679u, 0x2468ACF2u, 0x2B3C8000u, 0x56790000u,
                                           0xACF20000u, 0x80000000u, 0u,          0u,
                                           0x80000000u};
        for (i = 0; i < 9; i++) {
            uint32_t x = (uint32_t)rt_F_LXLSH(RA_TEST, 0x12345679, counts[i]);
            CHECK(x == expect[i] && dxax() == expect[i], "F_LXLSH %u: %08X", counts[i],
                  (unsigned)x);
        }
    }

    /* tolower / toupper against a hand-made _ctype table (_IS_UPP 4, _IS_LOW 8) */
    for (i = 'A'; i <= 'Z'; i++) {
        mem_wr8(VA__ctype + 1u + (uint32_t)i, 4u);
        mem_wr8(VA__ctype + 1u + (uint32_t)(i + 0x20), 8u);
    }
    {
        static const int16_t in[6] = {'A', 'a', -1, 0x141, -2, '['};
        static const int16_t lo[6] = {'a', 'a', -1, 'a', 0xFE, '['};
        static const int16_t up[6] = {'A', 'A', -1, 'A', 0xFE, '['};
        for (i = 0; i < 6; i++) {
            int16_t x;
            r = save();
            stk_push16((uint16_t)in[i]);
            x = rt_tolower(RA_TEST, in[i]);
            stk_drop(2u);
            same_regs(r, "tolower");
            CHECK(x == lo[i] && cpu.ax == (uint16_t)x, "tolower %04X: %04X",
                  (unsigned)(uint16_t)in[i], (unsigned)(uint16_t)x);
            stk_push16((uint16_t)in[i]);
            x = rt_toupper(RA_TEST, in[i]);
            stk_drop(2u);
            CHECK(x == up[i], "toupper %04X: %04X", (unsigned)(uint16_t)in[i],
                  (unsigned)(uint16_t)x);
        }
    }

    /* itoa: radix 10 signed, other radixes unsigned, invalid radixes give "" */
    {
        static const int16_t val[9] = {-123, -123, 0, 32767, -32768, 255, 35, 5, 5};
        static const int16_t rad[9] = {10, 16, 10, 10, 10, 2, 36, 1, 37};
        static const char *const txt[9] = {"-123", "ff85",     "0", "32767", "-32768",
                                           "11111111", "z", "",  ""};
        for (i = 0; i < 9; i++) {
            char b[40];
            put_raw(0x40u, "zzzzzzzzzzzzzzzzzzzz", 20u);
            r = save();
            stk_push16((uint16_t)rad[i]);
            stk_push32(P(0x40u));
            stk_push16((uint16_t)val[i]);
            v = rt_itoa(RA_TEST, val[i], P(0x40u), rad[i]);
            stk_drop(8u);
            same_regs(r, "itoa");
            mem_read_bytes(P(0x40u), b, 20u);
            CHECK(v == P(0x40u) && dxax() == v && strcmp(b, txt[i]) == 0,
                  "itoa %d radix %d: \"%s\"", val[i], rad[i], b);
        }
        DEPTH(64u, (stk_push16(10u), stk_push32(P(0x40u)), stk_push16(0xFF85u)),
              (void)rt_itoa(RA_TEST, -123, P(0x40u), 10), "itoa");
    }

    /* __longtoa directly (near pascal: value, buf, radix, maybeSigned, hexStyle pushed in order) */
    {
        static const uint32_t val[4] = {0x80000000u, 0x80000000u, 0xDEADBEEFu, 0xDEADBEEFu};
        static const int8_t sgn[4] = {1, 0, 0, 0};
        static const int8_t hex[4] = {'a', 'A', 'A', 'a'};
        static const int16_t rad[4] = {10, 16, 16, 16};
        static const char *const txt[4] = {"-2147483648", "80000000", "DEADBEEF", "deadbeef"};
        for (i = 0; i < 4; i++) {
            char b[40];
            r = save();
            stk_push32(val[i]);
            stk_push32(P(0x40u));
            stk_push16((uint16_t)rad[i]);
            stk_push16((uint16_t)(uint8_t)sgn[i]);
            stk_push16((uint16_t)(uint8_t)hex[i]);
            v = rt___longtoa(RA_TEST, (int32_t)val[i], P(0x40u), rad[i], sgn[i], hex[i]);
            same_regs(r, "__longtoa (pascal: the callee pops)");
            mem_read_bytes(P(0x40u), b, 20u);
            CHECK(v == P(0x40u) && strcmp(b, txt[i]) == 0, "__longtoa %08X: \"%s\"",
                  (unsigned)val[i], b);
        }
        {
            char b[40];
            r = save();
            stk_push16(65535u);
            stk_push32(P(0x40u));
            v = rt___utoa(RA_TEST, 65535u, P(0x40u));
            same_regs(r, "__utoa");
            mem_read_bytes(P(0x40u), b, 20u);
            CHECK(v == P(0x40u) && strcmp(b, "65535") == 0, "__utoa: \"%s\"", b);
        }
    }
}

static void test_helpers(void)
{
    Regs r;
    uint16_t sp0;
    setup();

    /* __StructCopy (pascal: dst, src pushed in order; CX = size; the callee pops 8 bytes) */
    put_raw(0x10u, "ABCDEFG", 7u);
    put_raw(0x40u, "zzzzzzzz", 8u);
    r = save();
    stk_push32(P(0x40u));
    stk_push32(P(0x10u));
    rt___StructCopy(RA_TEST, P(0x40u), P(0x10u), 7u);
    same_regs(r, "__StructCopy");
    CHECK(same(0x40u, "ABCDEFGz", 8u), "__StructCopy bytes");
    DEPTH(12u, (stk_push32(P(0x40u)), stk_push32(P(0x10u))),
          rt___StructCopy(RA_TEST, P(0x40u), P(0x10u), 7u), "__StructCopy");

    /* F_SPUSH: SP drops by size; the copy is the new stack top; residue below it */
    put_raw(0x10u, "RECTRECT", 8u);
    sp0 = cpu.sp;
    cpu.di = 0xD222u;
    rt_F_SPUSH(0x12345678u, P(0x10u), 8u);
    CHECK(cpu.sp == (uint16_t)(sp0 - 8u), "F_SPUSH SP");
    {
        char b[8];
        mem_read_bytes(SS_PTR(cpu.sp), b, 8u);
        CHECK(memcmp(b, "RECTRECT", 8) == 0, "F_SPUSH copy");
    }
    CHECK(mem_rd32(SS_PTR((uint16_t)(sp0 - 12u))) == 0x12345678u &&
              mem_rd16(SS_PTR((uint16_t)(sp0 - 14u))) == 0xD222u &&
              mem_rd16(SS_PTR((uint16_t)(sp0 - 16u))) == VM_SEL_DGROUP,
          "F_SPUSH residue (return address, DI, DS)");
    CHECK(cpu.di == 0xD222u && cpu.ds == VM_SEL_DGROUP && cpu.ax == 0x18u && cpu.cx == 0u,
          "F_SPUSH registers");
    stk_drop(8u);
}

static void test_residue(void)
{
    setup();
    put(0x10u, "HELLO");
    put(0x80u, "LO");
    DEPTH(12u, (stk_push32(P(0x10u)), stk_push32(P(0x40u))),
          (void)rt_strcpy(RA_TEST, P(0x40u), P(0x10u)), "strcpy");
    DEPTH(16u, (stk_push32(P(0x10u)), stk_push32(P(0x40u))),
          (void)rt_strcat(RA_TEST, P(0x40u), P(0x10u)), "strcat");
    DEPTH(8u, stk_push32(P(0x10u)), (void)rt_strlen(RA_TEST, P(0x10u)), "strlen");
    DEPTH(22u, (stk_push16('L'), stk_push32(P(0x10u))), (void)rt_strrchr(RA_TEST, P(0x10u), 'L'),
          "strrchr");
    DEPTH(16u, (stk_push32(P(0x80u)), stk_push32(P(0x10u))),
          (void)rt_strstr(RA_TEST, P(0x10u), P(0x80u)), "strstr");
    DEPTH(28u, (stk_push32(P(0x10u)), stk_push32(P(0x40u))),
          (void)rt_stpcpy(RA_TEST, P(0x40u), P(0x10u)), "stpcpy");
    DEPTH(22u, (stk_push16(4u), stk_push16('A'), stk_push32(P(0x40u))),
          (void)rt_memset(RA_TEST, P(0x40u), 'A', 4u), "memset");
    DEPTH(28u, (stk_push16(4u), stk_push32(P(0x10u)), stk_push32(P(0x40u))),
          (void)rt_memmove(RA_TEST, P(0x40u), P(0x10u), 4u), "memmove");
    DEPTH(12u, (stk_push16(4u), stk_push32(P(0x40u)), stk_push32(P(0x10u))),
          rt_movmem(RA_TEST, P(0x10u), P(0x40u), 4u), "movmem");
    DEPTH(10u, (stk_push16(4u), stk_push32(P(0x10u)), stk_push32(P(0x40u))),
          (void)rt_memcpy(RA_TEST, P(0x40u), P(0x10u), 4u), "memcpy");
}

/* ---- qsort ------------------------------------------------------------------------------- */
#define TEST_CMP_CODE 0xFF000001u   /* synthetic code value (DISP_TEST_SEL_FIRST..LAST) */

static int g_ncmp;
static int g_cmp_bad_args;

/* comparator registered under TEST_CMP_CODE: compares the signed 16-bit keys at the start of
 * the elements; checks that the caller pushed (a, b) as the two far pointers on the stack */
static int16_t test_cmp(uint32_t ra, vptr_t a, vptr_t b)
{
    int16_t ka = (int16_t)mem_rd16(a);
    int16_t kb = (int16_t)mem_rd16(b);
    (void)ra;
    if (mem_rd32(SS_PTR(cpu.sp)) != a || mem_rd32(SS_PTR((uint16_t)(cpu.sp + 4u))) != b) {
        g_cmp_bad_args++;
    }
    g_ncmp++;
    cpu.ax = (uint16_t)(int16_t)((ka > kb) - (ka < kb));
    return (int16_t)cpu.ax;
}

/* sort n (key, id) elements of 4 bytes at P(0x10); expected ids and compare count come from
 * the high-level model of the listing (see the session record) */
static void run_qsort(const char *what, const int16_t *keys, const int16_t *ids, int n, int ncmp)
{
    int i;
    int ok = 1;
    Regs r;
    for (i = 0; i < n; i++) {
        mem_wr16(P((uint16_t)(0x10u + 4u * (uint16_t)i)), (uint16_t)keys[i]);
        mem_wr16(P((uint16_t)(0x12u + 4u * (uint16_t)i)), (uint16_t)i);
    }
    g_ncmp = 0;
    g_cmp_bad_args = 0;
    r = save();
    stk_push32(TEST_CMP_CODE);
    stk_push16(4u);
    stk_push16((uint16_t)n);
    stk_push32(P(0x10u));
    rt_qsort(RA_TEST, P(0x10u), (uint16_t)n, 4u, TEST_CMP_CODE);
    stk_drop(12u);
    same_regs(r, what);
    for (i = 0; i < n; i++) {
        if ((int16_t)mem_rd16(P((uint16_t)(0x12u + 4u * (uint16_t)i))) != ids[i]) {
            ok = 0;
        }
    }
    CHECK(ok, "%s: order differs from the model", what);
    CHECK(g_ncmp == ncmp, "%s: %d comparisons, model %d", what, g_ncmp, ncmp);
    CHECK(g_cmp_bad_args == 0, "%s: comparator arguments not on the stack", what);
}

static void test_qsort(void)
{
    static const int16_t k_mixed[10] = {5, 3, 5, 1, 5, 3, 2, 5, 0, 5};
    static const int16_t i_mixed[10] = {8, 3, 6, 5, 1, 9, 7, 4, 2, 0};
    static const int16_t k_equal[12] = {7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};
    static const int16_t i_equal[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    static const int16_t k_lcg[40] = {2, 4, 3, 1, 1, 5, 0, 3, 0, 0, 1, 5, 0, 0, 5, 5, 3, 3, 3, 0,
                                      2, 4, 5, 3, 3, 0, 3, 5, 4, 2, 2, 5, 2, 4, 5, 5, 4, 1, 3, 0};
    static const int16_t i_lcg[40] = {19, 39, 25, 13, 12, 9,  6,  8,  3,  37, 10, 4,  29, 30,
                                      32, 20, 0,  7,  16, 17, 18, 26, 38, 23, 24, 2,  33, 36,
                                      21, 1,  28, 31, 5,  11, 34, 35, 27, 14, 22, 15};
    static const int16_t k_sorted[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    static const int16_t i_sorted[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    static const int16_t k_rev[9] = {9, 8, 7, 6, 5, 4, 3, 2, 1};
    static const int16_t i_rev[9] = {8, 7, 6, 5, 4, 3, 2, 1, 0};
    static const int16_t k_three[3] = {2, 1, 2};
    static const int16_t i_three[3] = {1, 0, 2};
    static const int16_t k_two[2] = {2, 1};
    static const int16_t i_two[2] = {1, 0};
    static const int16_t i_one[1] = {0};
    setup();
    disp_clear_test();
    CHECK(disp_register_test(TEST_CMP_CODE, DC_QSORTCMP, 8u, "test_cmp", (DispFnGeneric)test_cmp) == 0,
          "register the test comparator");
    CHECK(disp_register_test(0x10C00A71u, DC_QSORTCMP, 8u, "real", (DispFnGeneric)test_cmp) != 0,
          "a real code value cannot be registered");
    run_qsort("qsort mixed", k_mixed, i_mixed, 10, 23);
    run_qsort("qsort equal", k_equal, i_equal, 12, 15);
    run_qsort("qsort lcg40", k_lcg, i_lcg, 40, 132);
    run_qsort("qsort sorted", k_sorted, i_sorted, 9, 25);
    run_qsort("qsort reverse", k_rev, i_rev, 9, 25);
    run_qsort("qsort three", k_three, i_three, 3, 3);
    run_qsort("qsort two", k_two, i_two, 2, 1);
    run_qsort("qsort one", k_two, i_one, 1, 0);
    CHECK(mem_rd16(VA_g_qsortWidth) == 4u && mem_rd32(VA_g_qsortCompare) == TEST_CMP_CODE,
          "qsort globals");
    /* width 0: only g_qsortWidth is written */
    mem_wr32(VA_g_qsortCompare, 0u);
    stk_push32(TEST_CMP_CODE);
    stk_push16(0u);
    stk_push16(5u);
    stk_push32(P(0x10u));
    rt_qsort(RA_TEST, P(0x10u), 5u, 0u, TEST_CMP_CODE);
    stk_drop(12u);
    CHECK(mem_rd16(VA_g_qsortWidth) == 0u && mem_rd32(VA_g_qsortCompare) == 0u, "qsort width 0");
    disp_clear_test();
}

/* ---- __NearLongDiv ------------------------------------------------------------------------ */
static int32_t c_ldiv(int32_t a, int32_t b)
{
    Regs r = save();
    int32_t q;
    stk_push32((uint32_t)b);
    stk_push32((uint32_t)a);
    q = rt___NearLongDiv(RA_1000(0x333Fu), a, b);
    same_regs(r, "__NearLongDiv (the core pops 8)");
    CHECK(dxax() == (uint32_t)q, "__NearLongDiv DX:AX");
    return q;
}

static void test_ldiv(void)
{
    jmp_buf jb;
    setup();
    CHECK(c_ldiv(100, 7) == 14, "100/7");
    CHECK(c_ldiv(-100, 7) == -14, "-100/7");
    CHECK(c_ldiv(100, -7) == -14, "100/-7");
    CHECK(c_ldiv(-100, -7) == 14, "-100/-7");
    CHECK(c_ldiv(0x12345678, 0x1234) == 0x10004, "long path");
    CHECK(c_ldiv(65535, 3) == 21845, "fast path");
    CHECK((uint32_t)c_ldiv((int32_t)0x80000000u, -1) == 0x80000000u, "INT32_MIN / -1 (no fault)");
    CHECK(c_ldiv(7, 0x10000) == 0, "divisor above 16 bits");
    hh_fault_count = 0;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        stk_push32(0u);
        stk_push32(5u);
        (void)rt___NearLongDiv(RA_1000(0x333Fu), 5, 0);
        CHECK(0, "division by zero did not fault");
    } else {
        CHECK(hh_fault_count == 1 && hh_fault_kind == VM_FAULT_DIVIDE, "division by zero fault");
    }
    hh_fault_jmp = NULL;
}

static void test_faults(void)
{
    jmp_buf jb;
    uint16_t i;
    setup();
    /* a string without a terminator up to the selector limit: strlen faults at the limit */
    for (i = 0; i < 0x100u; i++) {
        mem_wr8(P(i), 'x');
    }
    hh_fault_count = 0;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        stk_push32(P(0x80u));
        (void)rt_strlen(RA_TEST, P(0x80u));
        CHECK(0, "strlen past the limit did not fault");
    } else {
        CHECK(hh_fault_count == 1 && hh_fault_kind == VM_FAULT_LIMIT &&
                  hh_fault_address == P(0x100u),
              "strlen fault kind %d at %08X", hh_fault_kind, (unsigned)hh_fault_address);
    }
    hh_fault_jmp = NULL;
    /* a word store across the limit faults before writing the last byte (setmem) */
    setup();
    hh_fault_count = 0;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        stk_push16(0x0041u);
        stk_push16(4u);
        stk_push32(P(0xFEu));
        rt_setmem(RA_TEST, P(0xFEu), 4u, 'A');
        CHECK(0, "setmem past the limit did not fault");
    } else {
        CHECK(hh_fault_count == 1 && hh_fault_kind == VM_FAULT_LIMIT && mem_rd16(P(0xFEu)) == 0x4141u,
              "setmem fault kind %d at %08X", hh_fault_kind, (unsigned)hh_fault_address);
    }
    hh_fault_jmp = NULL;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_strings();
    test_memory();
    test_numbers();
    test_helpers();
    test_residue();
    test_qsort();
    test_ldiv();
    test_faults();
    vm_shutdown();
    printf("test_rt: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
