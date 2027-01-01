/*
 * test_heap.c - KERNEL global memory (platform/w16/kernel_mem.c) and the run-time far heap
 * (rt/rt_heap.c) (phase 2).  The DGROUP image (_WinAllocFlag, g_subHeap) is loaded at run time
 * from the data directory's civ.exe.  Hand-written vectors follow the listing's layout:
 * 4 KB segments with a 16-byte header, blocks with a 4-byte header split from the tail of the
 * first fitting free block, lazy coalescing, address-ordered free lists, segments of the need
 * rounded to 256 bytes above FF0h bytes, direct global blocks for 64 KB, the release of an empty
 * non-head segment, and the recovered defect K1 (an empty head segment decrements DGROUP:(ES+4)
 * and leaves the segment count).  Also GlobalSize's 32-byte granularity, the 0xFF0000 limit,
 * GlobalLock(0), the Q16 lock-count rule and the call-model invariants.
 *
 * Usage: test_heap <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_api.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

static int g_checks;
static int g_fail;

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

static vptr_t c_malloc(uint16_t size)
{
    Regs r = save();
    vptr_t p;
    stk_push16(size);
    p = rt_malloc(RA_TEST, size);
    stk_drop(2u);
    same_regs(r, "malloc");
    CHECK(p == (((uint32_t)cpu.dx << 16) | cpu.ax), "malloc DX:AX");
    CHECK(mem_rd16(VA_g_winAllocFlag) == 0u, "malloc restores _WinAllocFlag");
    return p;
}

static vptr_t c_calloc(uint16_t n, uint16_t size)
{
    Regs r = save();
    vptr_t p;
    stk_push16(size);
    stk_push16(n);
    p = rt_calloc(RA_TEST, n, size);
    stk_drop(4u);
    same_regs(r, "calloc");
    CHECK(p == (((uint32_t)cpu.dx << 16) | cpu.ax), "calloc DX:AX");
    CHECK(mem_rd16(VA_g_winAllocFlag) == 0u, "calloc restores _WinAllocFlag");
    return p;
}

static void c_free(vptr_t p)
{
    Regs r = save();
    stk_push32(p);
    rt_free(RA_TEST, p);
    stk_drop(4u);
    same_regs(r, "free");
    CHECK(mem_rd16(VA_g_winAllocFlag) == 0u, "free restores _WinAllocFlag");
}

static uint16_t W(uint16_t sel, uint16_t off)
{
    return mem_rd16(VM_PTR(sel, off));
}

static vptr_t first_seg(void)
{
    return mem_rd32(VA_g_subHeap);
}

static uint16_t seg_count(void)
{
    return mem_rd16(VA_g_subHeap + 4u);
}

static int is_block(uint16_t sel)
{
    VmSeg *s = vm_seg(sel);
    return s != NULL && s->kind == VM_SEG_BLOCK;
}

static int setup(const char *gamedata)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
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
    cpu.si = 0x5111u;
    cpu.di = 0xD111u;
    cpu.bp = 0xC000u;
    return 0;
}

static void test_kernel(void)
{
    uint16_t h;
    uint16_t sel;
    vptr_t p;
    uint32_t hs;
    /* GlobalSize: the rounded size (32-byte units), whole tiles for huge blocks */
    h = w16_GlobalAlloc(0x42u, 100u);
    CHECK(h != 0u && (h & 7u) == 2u, "GlobalAlloc handle %04X = selector + 2", h);
    CHECK(w16_GlobalSize(h) == 128u, "GlobalSize(100 bytes) = %lu", (unsigned long)w16_GlobalSize(h));
    p = w16_GlobalLock(h);
    sel = (uint16_t)(h - 2u);
    CHECK(p == VM_PTR(sel, 0u), "GlobalLock returns sel:0");
    hs = w16_GlobalHandle(sel);
    CHECK(hs == (((uint32_t)sel << 16) | h), "GlobalHandle: AX handle, DX selector (%08lX)",
          (unsigned long)hs);
    CHECK(w16_GlobalLock(h) == p && vm_seg(sel)->lock_count == 2u, "a second lock counts");
    CHECK(w16_GlobalUnlock(h) == 1 && w16_GlobalUnlock(h) == 0, "unlock to zero returns 0");
    CHECK(w16_GlobalUnlock(h) == 0 && vm_seg(sel)->lock_count == 0u, "unlock of an unlocked block");
    (void)w16_GlobalLock(h);
    CHECK(w16_GlobalFree(h) == 0 && vm_seg(sel)->kind == VM_SEG_FREED, "Q16: a locked block is freed");
    CHECK(w16_GlobalFree(h) == h, "GlobalFree of a freed handle fails");
    CHECK(w16_GlobalLock(h) == 0u && w16_GlobalLock(0u) == 0u, "GlobalLock of freed and 0: NULL");
    CHECK(w16_GlobalSize(h) == 0u && w16_GlobalHandle(sel) == 0u, "freed: size 0, no handle");
    h = w16_GlobalAlloc(0x42u, 0x20001u);
    CHECK(h != 0u && w16_GlobalSize(h) == 0x20020u, "3 tiles: %lu", (unsigned long)w16_GlobalSize(h));
    CHECK(w16_GlobalHandle((uint16_t)(h - 2u + 16u)) == ((((uint32_t)h - 2u) << 16) | h),
          "GlobalHandle of the last tile names the block");
    CHECK(w16_GlobalFree(h) == 0, "free 3 tiles");
    CHECK(w16_GlobalAlloc(0x42u, 0xFF0001u) == 0u, "above 0xFF0000 bytes fails");
    h = w16_GlobalAlloc(0x42u, 1500000u);
    CHECK(h != 0u, "OpenResFile's 1,500,000-byte request succeeds");
    CHECK(w16_GlobalFree(h) == 0, "free it");
    /* the API glue: callee pops its arguments, AX/DX hold the result */
    {
        Regs r = save();
        stk_push16(0x42u);
        stk_push32(64u);
        h = API_GlobalAlloc(RA_TEST, 0x42u, 64u);
        CHECK(cpu.ax == h && h != 0u, "API_GlobalAlloc AX");
        same_regs(r, "API_GlobalAlloc");
        stk_push16(h);
        p = API_GlobalLock(RA_TEST, h);
        CHECK(p == (((uint32_t)cpu.dx << 16) | cpu.ax) && VM_OFF(p) == 0u, "API_GlobalLock DX:AX");
        same_regs(r, "API_GlobalLock");
        stk_push16(h);
        (void)API_GlobalUnlock(RA_TEST, h);
        stk_push16(h);
        CHECK(API_GlobalFree(RA_TEST, h) == 0u, "API_GlobalFree");
        same_regs(r, "API_GlobalUnlock/GlobalFree");
    }
}

int main(int argc, char **argv)
{
    vptr_t p1;
    vptr_t p2;
    vptr_t big;
    vptr_t q;
    vptr_t q2;
    uint16_t s;
    uint16_t s2;
    uint16_t s3;
    if (argc < 3) {
        fprintf(stderr, "usage: test_heap <gamedata> <outdir>\n");
        return 2;
    }
    if (setup(argv[1]) != 0) {
        return 1;
    }
    CHECK(mem_rd16(VA_g_winAllocFlag) == 0u && first_seg() == 0u && seg_count() == 0u,
          "image: _WinAllocFlag 0, empty sub-heap");
    test_kernel();

    /* ---- one segment: split from the tail, free lists, coalescing ------------------------------- */
    CHECK(c_malloc(0u) == 0u, "malloc(0) is NULL");
    p1 = c_malloc(100u);
    s = VM_SEL(p1);
    CHECK(VM_OFF(p1) == 0x0F9Au && is_block(s), "malloc(100) at the tail: %08X", p1);
    CHECK(first_seg() == VM_PTR(s, 0u) && seg_count() == 1u, "one segment at the head");
    CHECK(W(s, 0) == 0u && W(s, 2) == 0u && W(s, 4) == 0u && W(s, 6) == 0u && W(s, 8) == 0x1000u,
          "segment header: next/prev NULL, size 4 KB");
    CHECK(W(s, 0xA) == 0x0Eu && W(s, 0xC) == 0xF88u && W(s, 0xE) == 0xF89u && W(s, 0xFFE) == 0u,
          "free list 0Eh (F88h + free bit), free bytes F88h, end word");
    CHECK(W(s, 0xF96) == 0x68u && W(s, 0xF98) == 0u, "used block: size 68h, owner offset 0");
    p2 = c_malloc(200u);
    CHECK(p2 == VM_PTR(s, 0x0ECEu) && W(s, 0xE) == 0xEBDu, "malloc(200): %08X", p2);
    c_free(p1);
    CHECK(W(s, 0xF96) == 0x69u && W(s, 0x10) == 0xF96u && W(s, 0xF98) == 0u && W(s, 0xC) == 0xF24u,
          "free(p1): linked after 0Eh");
    c_free(p2);
    CHECK(W(s, 0x10) == 0xECAu && W(s, 0xECC) == 0xF96u && W(s, 0xC) == 0xFF0u && seg_count() == 1u,
          "free(p2): address order, the only segment is kept");
    big = c_malloc(4000u);
    CHECK(big == VM_PTR(s, 0x5Eu) && W(s, 0xE) == 0x4Du && W(s, 0x5A) == 0xFA4u && W(s, 0xC) == 0x4Cu,
          "malloc(4000) coalesces three free blocks: %08X", big);
    CHECK(W(s, 0x10) == 0u, "coalescing took the successors' links");

    /* ---- calloc clears reused memory -------------------------------------------------------------- */
    {
        vptr_t c;
        uint32_t i;
        int zero = 1;
        c_free(big);
        mem_fill(VM_PTR(s, 0x0F9Au), 0xAAu, 100u);   /* inside the free block at 5Ah */
        c = c_calloc(25u, 4u);
        CHECK(c == VM_PTR(s, 0x0F9Au), "calloc(25, 4) at %08X (after coalescing 0Eh and 5Ah)", c);
        for (i = 0; i < 100u; i++) {
            zero = zero && mem_rd8(fp_add(c, i)) == 0u;
        }
        CHECK(zero, "calloc clears the reused bytes");
        c_free(c);
        big = c_malloc(4000u);
        CHECK(big == VM_PTR(s, 0x5Eu), "malloc(4000) again");
    }

    /* ---- a second segment, released when empty and not the head ------------------------------- */
    q = c_malloc(100u);
    s2 = VM_SEL(q);
    CHECK(s2 != s && VM_OFF(q) == 0x0F9Au && first_seg() == VM_PTR(s2, 0u) && seg_count() == 2u,
          "a new segment goes to the head");
    CHECK(W(s2, 0) == 0u && W(s2, 2) == s && W(s, 4) == 0u && W(s, 6) == s2, "list links");
    c_free(big);
    CHECK(!is_block(s) && seg_count() == 1u && first_seg() == VM_PTR(s2, 0u) && W(s2, 0) == 0u &&
              W(s2, 2) == 0u,
          "an empty non-head segment is released and unlinked");

    /* ---- K1: an empty head segment ------------------------------------------------------------- */
    q2 = c_malloc(4000u);
    s3 = VM_SEL(q2);
    CHECK(first_seg() == VM_PTR(s3, 0u) && seg_count() == 2u && W(s3, 2) == s2, "third segment at the head");
    {
        uint16_t before = mem_rd16(VM_PTR(VM_SEL_DGROUP, (uint16_t)(s3 + 4u)));
        c_free(q2);
        CHECK(!is_block(s3) && first_seg() == VM_PTR(s2, 0u) && W(s2, 4) == 0u && W(s2, 6) == 0u,
              "K1: the head segment is released and unlinked");
        CHECK(seg_count() == 2u, "K1: the segment count is not decremented (%u)", seg_count());
        CHECK(mem_rd16(VM_PTR(VM_SEL_DGROUP, (uint16_t)(s3 + 4u))) == (uint16_t)(before - 1u),
              "K1: DGROUP:(ES+4) = %04X is decremented", (unsigned)(s3 + 4u));
    }
    c_free(q);

    /* ---- larger needs ---------------------------------------------------------------------------- */
    {
        vptr_t b = c_malloc(0x8000u);
        uint16_t sb = VM_SEL(b);
        CHECK(VM_OFF(b) != 0u && W(sb, 8) == 0x8100u, "malloc(8000h): a segment of 8100h bytes (%04X)",
              W(sb, 8));
        c_free(b);
        b = c_malloc(65530u);
        CHECK(b != 0u && VM_OFF(b) == 0u && w16_GlobalSize((uint16_t)(VM_SEL(b) + 2u)) == 65536u,
              "malloc(65530): a direct global block");
        sb = VM_SEL(b);
        c_free(b);
        CHECK(!is_block(sb), "free of a direct block releases it");
        c_free(0u);
        CHECK(1, "free(NULL)");
    }

    vm_shutdown();
    printf("test_heap: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
