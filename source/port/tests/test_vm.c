/*
 * test_vm.c - unit tests of the emulated memory and frames (phase 2): the selector policy of
 * review finding B2 (never-used selectors first, then the run released longest ago; host memory
 * released at once; stale pointers fault until reuse), 10,000 allocate/free cycles, exhaustion,
 * multi-tile runs, handle checks, and the frame epilogue details of finding B1 / note N1 (`pop cx`
 * teardowns leave the last local word in CX; tail-jump stubs are never entered).
 *
 * Usage: test_vm <gamedata> <outdir>   (the arguments are not used)
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "../core/gen/civ_frames.h"
#include "../platform/w16/handles.h"
#include "../platform/w16/vm.h"
#include "headless/host_headless.h"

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

#define NDYN ((VM_SEL_DYN_END - VM_SEL_DYN_FIRST) / 8u)   /* 3,450 dynamic selectors */

static void setup(void)
{
    vm_init();
    if (vm_define_segment((uint16_t)VM_SEL_DGROUP, VM_SEG_DATA, NULL, 0u, VM_DGROUP_SIZE) != 0) {
        printf("FAIL: DGROUP\n");
        g_fail++;
    }
}

/* the fault kind of one access, or 0 */
static int fault_of_read(vptr_t p)
{
    jmp_buf jb;
    int before = hh_fault_count;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        (void)mem_rd8(p);
    }
    hh_fault_jmp = NULL;
    return hh_fault_count != before ? hh_fault_kind : 0;
}

static void test_cycles(void)
{
    uint32_t i;
    uint16_t h;
    uint16_t sel;
    uint16_t seq1[64];
    long live0;
    int ok = 1;
    setup();
    live0 = hh_live_allocs;
    /* 10,000 allocate/free cycles of one small block (DrawTileImpl's NewPtr/DisposPtr pattern):
     * every cycle succeeds; while never-used selectors last, each one is new; host memory does
     * not grow */
    for (i = 0; i < 10000u; i++) {
        sel = vm_block_alloc(0x40u, 0x42u, &h);
        if (sel == 0u || h != (uint16_t)(sel + 2u)) {
            ok = 0;
            printf("FAIL: cycle %u: sel %04X handle %04X\n", (unsigned)i, sel, h);
            break;
        }
        if (i < NDYN && sel != (uint16_t)(VM_SEL_DYN_FIRST + 8u * i)) {
            ok = 0;
            printf("FAIL: cycle %u: sel %04X is not the next never-used selector\n", (unsigned)i, sel);
            break;
        }
        if (i < 64u) {
            seq1[i] = sel;
        }
        mem_wr8(VM_PTR(sel, 0x3Fu), (uint8_t)i);
        if (vm_block_free(sel) != 0) {
            ok = 0;
            printf("FAIL: cycle %u: free\n", (unsigned)i);
            break;
        }
        if (hh_live_allocs != live0) {
            ok = 0;
            printf("FAIL: cycle %u: %ld live host allocations\n", (unsigned)i, hh_live_allocs - live0);
            break;
        }
    }
    CHECK(ok, "10,000 allocate/free cycles");
    CHECK(vm_block_frees() == 10000u, "free count %u", (unsigned)vm_block_frees());
    /* after the never-used selectors: the oldest released one first.  Cycle i >= NDYN reuses
     * the selector released NDYN cycles earlier, so the sequence repeats with period NDYN. */
    sel = vm_block_alloc(0x40u, 0x42u, &h);
    CHECK(sel == (uint16_t)(VM_SEL_DYN_FIRST + 8u * (10000u % NDYN)), "reuse order: %04X", sel);
    CHECK(fault_of_read(VM_PTR(sel, 0x40u)) == VM_FAULT_LIMIT, "new block limit 0x3F");
    CHECK(mem_rd8(VM_PTR(sel, 0x3Fu)) == 0u, "reused block starts zeroed (GHND)");
    vm_block_free(sel);
    /* determinism: the same sequence after vm_init */
    setup();
    for (i = 0; i < 64u; i++) {
        sel = vm_block_alloc(0x40u, 0x42u, &h);
        if (sel != seq1[i]) {
            ok = 0;
        }
        vm_block_free(sel);
    }
    CHECK(ok, "deterministic selector sequence");
}

static void test_stale_and_handles(void)
{
    uint16_t h1;
    uint16_t h2;
    uint16_t a;
    uint16_t b;
    setup();
    a = vm_block_alloc(0x100u, 0x42u, &h1);
    b = vm_block_alloc(0x100u, 0x42u, &h2);
    CHECK(a == VM_SEL_DYN_FIRST && b == VM_SEL_DYN_FIRST + 8u, "first selectors %04X %04X", a, b);
    CHECK(vm_handle_to_sel(h1) == a && vm_sel_to_handle(b) == h2, "handle <-> selector");
    CHECK(vm_block_free(a) == 0, "free a");
    CHECK(fault_of_read(VM_PTR(a, 0u)) == VM_FAULT_BADSEL, "stale pointer faults");
    CHECK(vm_handle_to_sel(h1) == 0u, "stale handle");
    CHECK(vm_block_free(a) == -1, "double free refused");
    CHECK(fault_of_read(VM_PTR(0u, 0u)) == VM_FAULT_NULLSEL, "selector 0");
    CHECK(fault_of_read(VM_PTR(0x7000u, 0u)) == VM_FAULT_BADSEL, "never-allocated selector");
    CHECK(fault_of_read(VM_PTR(b, 0xFFu)) == 0, "last byte of b");
    CHECK(fault_of_read(VM_PTR(b, 0x100u)) == VM_FAULT_LIMIT, "b limit");
}

static void test_exhaustion_and_runs(void)
{
    uint32_t i;
    uint16_t h;
    uint16_t sel;
    uint16_t big;
    long live0;
    vm_shutdown();
    live0 = hh_live_allocs;
    setup();
    /* the 1,500,000-byte .rsc block: 23 ascending tiles; the last tile's limit is rounded */
    big = vm_block_alloc(1500000u, 0x42u, &h);
    CHECK(big == VM_SEL_DYN_FIRST, "big block %04X", big);
    CHECK(vm_handle_to_sel((uint16_t)(big + 8u + 2u)) == 0u, "a non-first tile is not a handle");
    CHECK(fault_of_read(VM_PTR(big + 8u * 22u, (1500000u - 22u * 65536u) - 1u)) == 0, "last byte");
    CHECK(fault_of_read(VM_PTR(big + 8u * 22u, (1500000u - 22u * 65536u + 31u) & ~31u)) ==
              VM_FAULT_LIMIT, "beyond the rounded last tile");
    CHECK(vm_block_free(big) == 0, "free big");
    /* fill every remaining never-used selector with one-tile blocks */
    for (i = 0; i < NDYN - 23u; i++) {
        sel = vm_block_alloc(16u, 0x42u, &h);
        if (sel == 0u) {
            break;
        }
    }
    CHECK(i == NDYN - 23u, "never-used selectors: %u", (unsigned)i);
    CHECK(sel == VM_SEL_DYN_END - 8u, "last never-used selector %04X (below the scratch selector)", sel);
    /* the next request reuses the oldest released run: the big block's selectors */
    sel = vm_block_alloc(16u, 0x42u, &h);
    CHECK(sel == VM_SEL_DYN_FIRST, "oldest released selector first: %04X", sel);
    /* a 22-tile request fits the rest of that run; a further 2-tile request has no run */
    big = vm_block_alloc(22u * 65536u, 0x42u, &h);
    CHECK(big == VM_SEL_DYN_FIRST + 8u, "22-tile run %04X", big);
    CHECK(vm_block_alloc(0x1A2BAu, 0x42u, &h) == 0u, "no 2-tile run left: allocation fails");
    /* release two adjacent one-tile blocks: now a 2-tile run exists */
    vm_block_free((uint16_t)(VM_SEL_DYN_FIRST + 8u * 100u));
    vm_block_free((uint16_t)(VM_SEL_DYN_FIRST + 8u * 101u));
    sel = vm_block_alloc(0x1A2BAu, 0x42u, &h);
    CHECK(sel == VM_SEL_DYN_FIRST + 8u * 100u, "2-tile run from adjacent releases: %04X", sel);
    CHECK(fault_of_read(VM_PTR(sel + 8u, 0xA2B9u)) == 0, "second tile last byte");
    vm_shutdown();
    CHECK(hh_live_allocs == live0, "host memory released at shutdown: %ld", hh_live_allocs - live0);
}

/* MODERN-37: the rule for one tile once the never-used selectors are gone (vm.c's released-tile queue against the
 * scan it replaces): the released selector of the oldest release, the lowest of that release; 0 if none */
static uint16_t oldest_released_tile(void)
{
    uint32_t sel;
    uint16_t best = 0u;
    uint32_t at = 0u;
    for (sel = VM_SEL_DYN_FIRST; sel + 8u <= VM_SEL_DYN_END; sel += 8u) {
        const VmSeg *s = vm_seg((uint16_t)sel);
        if (s->kind == VM_SEG_FREED && (best == 0u || s->freed_at < at)) {
            best = (uint16_t)sel;
            at = s->freed_at;
        }
    }
    return best;
}

static void test_released_queue(void)
{
    static uint16_t live[NDYN];
    uint32_t nlive = 0u;
    uint32_t i;
    uint32_t r = 12345u;
    uint32_t singles = 0u;
    uint32_t multis = 0u;
    int ok = 1;
    uint16_t h;
    uint16_t sel;
    long live0;
    vm_shutdown();
    live0 = hh_live_allocs;
    setup();
    for (i = 0; i < NDYN; i++) {                 /* every never-used selector taken */
        live[nlive++] = vm_block_alloc(16u, 0x42u, &h);
    }
    /* phase 1: frees and one- and multi-tile allocations mixed; phase 2: two-tile blocks taken and released over
     * the same released selectors (their queue entries go stale) until the queue is full and drops them; then
     * phase 1 again */
    for (i = 0; i < 60000u && ok; i++) {
        uint32_t phase = i < 20000u ? 1u : i < 40000u ? 2u : 1u;
        r = r * 1103515245u + 12345u;
        if (nlive > 0u && ((r >> 16) % 2u == 0u || nlive > NDYN - 8u)) {
            uint32_t k = (r >> 8) % nlive;
            ok = vm_block_free(live[k]) == 0;
            live[k] = live[--nlive];
        } else if (phase == 2u || (r >> 20) % 8u == 0u) {
            sel = vm_block_alloc(0x18000u, 0x42u, &h);   /* two tiles: the scan */
            multis++;
            if (sel != 0u) {
                live[nlive++] = sel;
            }
        } else {
            uint16_t want = oldest_released_tile();
            sel = vm_block_alloc(1u + (r >> 4) % 0xFFFFu, 0x42u, &h);
            singles++;
            if (sel != want) {
                printf("  step %u: one tile %04X, the rule %04X\n", (unsigned)i, sel, want);
                ok = 0;
            }
            if (sel != 0u) {
                live[nlive++] = sel;
            }
        }
    }
    CHECK(ok, "released-tile queue: %u one-tile and %u two-tile allocations as the rule", (unsigned)singles,
          (unsigned)multis);
    for (i = 0; i < nlive; i++) {
        (void)vm_block_free(live[i]);
    }
    {
        uint16_t want = oldest_released_tile();
        sel = vm_block_alloc(16u, 0x42u, &h);
        CHECK(sel == want && sel != 0u, "after every block released: %04X, the rule %04X", sel, want);
    }
    vm_shutdown();
    CHECK(hh_live_allocs == live0, "host memory released at shutdown: %ld", hh_live_allocs - live0);
}

/* ---- frames: pop cx teardown (note N1) and tail-jump stubs (finding m3) ------------------- */
static const FrameDesc FR_TEST_POPCX = {0x7FF00100u, "test_popcx", 0u, 0u, FR_WIN_FAR, 1u, 1u, 1u,
                                        {FRR_SI, 0, 0, 0}, 4u, 1u};

static void test_frames(void)
{
    uint16_t bp;
    uint16_t sp0;
    jmp_buf jb;
    int before;
    setup();
    cpu.bp = 0xC000u;
    cpu.si = 0x1234u;
    cpu.cx = 0u;
    sp0 = cpu.sp;
    bp = fr_enter(&FR_TEST_POPCX, 0x7FF00010u);
    mem_wr16(FR_PTR(bp, -4), 0xBEEFu);          /* the local word just below the saved DS */
    mem_wr16(FR_PTR(bp, -6), 0x1111u);
    cpu.si = 0x5555u;
    fr_leave(&FR_TEST_POPCX, bp);
    CHECK(cpu.cx == 0xBEEFu, "pop cx teardown leaves [bp-4] in CX: %04X", cpu.cx);
    CHECK(cpu.si == 0x1234u && cpu.bp == 0xC000u && cpu.sp == sp0, "registers restored");
    /* write and _readEntry are tail-jump stubs: entering their frame is an internal fault */
    CHECK(FR_write.kind == FR_JUMP && FR__readEntry.kind == FR_JUMP, "jump stub kinds");
    before = hh_fault_count;
    hh_fault_jmp = &jb;
    if (setjmp(jb) == 0) {
        (void)fr_enter(&FR_write, 0x7FF00010u);
    }
    hh_fault_jmp = NULL;
    CHECK(hh_fault_count == before + 1 && hh_fault_kind == VM_FAULT_INTERNAL, "fr_enter(FR_write)");
    /* FIDELITY F33: an overwritten return address, saved BP word or saved DS makes fr_leave
     * stop with VM_FAULT_RETURN naming the function */
    {
        static const int disp[3] = {2, 0, -2};
        uint32_t k;
        for (k = 0; k < 3u; k++) {
            cpu.bp = 0xC000u;
            sp0 = cpu.sp;
            bp = fr_enter(&FR_TEST_POPCX, 0x7FF00010u);
            mem_wr16(FR_PTR(bp, disp[k]), (uint16_t)(mem_rd16(FR_PTR(bp, disp[k])) ^ 0x0101u));
            before = hh_fault_count;
            hh_fault_jmp = &jb;
            if (setjmp(jb) == 0) {
                fr_leave(&FR_TEST_POPCX, bp);
            }
            hh_fault_jmp = NULL;
            CHECK(hh_fault_count == before + 1 && hh_fault_kind == VM_FAULT_RETURN &&
                      hh_fault_address == 0x7FF00100u,
                  "overwritten control word at [bp%+d] faults", disp[k]);
            cpu.sp = sp0;
        }
    }
    /* descriptors of finding B1: argument pushes and mid-body saves are not frame saves */
    CHECK(FR__chmod.push_ds == 0u && FR_chdir.push_ds == 0u && FR___DOScreate.push_ds == 0u,
          "no DS save in _chmod/chdir/__DOScreate");
    CHECK(FR_NewPtr.nregs == 0u && FR_ApplyGlobalWarming.nregs == 2u &&
              FR_ApplyGlobalWarming.regs[1] == FRR_DI, "NewPtr / ApplyGlobalWarming saves");
    CHECK(FR_movmem.nregs == 3u && FR_movmem.regs[2] == FRR_DS, "movmem saves DS");
    CHECK(FR___vprinter.nregs == 2u && FR___vprinter.popbytes == 12u, "__vprinter frame");
    CHECK(FR_MapDistance.popcx == 1u && FR_NewPtr.popcx == 0u, "pop cx teardown flags");
}

/* ---- handle pools (B2): never-used values first, then the oldest released ---------------- */
static W16HandlePool g_pool;

static void test_pools(void)
{
    uint32_t i;
    int ok = 1;
    hpool_init(&g_pool, 0x2000u, 4u);
    CHECK(hpool_alloc(&g_pool) == 0x2000u && hpool_alloc(&g_pool) == 0x2002u &&
              hpool_alloc(&g_pool) == 0x2004u && hpool_alloc(&g_pool) == 0x2006u, "ascending");
    CHECK(hpool_alloc(&g_pool) == 0u, "exhausted pool returns 0");
    CHECK(hpool_free(&g_pool, 0x2004u) == 0 && hpool_free(&g_pool, 0x2000u) == 0, "free");
    CHECK(!hpool_live(&g_pool, 0x2004u) && hpool_live(&g_pool, 0x2002u), "live");
    CHECK(hpool_free(&g_pool, 0x2004u) == -1, "double free");
    CHECK(hpool_free(&g_pool, 0x2001u) == -1 && hpool_free(&g_pool, 0x1FFEu) == -1 &&
              hpool_free(&g_pool, 0x2008u) == -1, "foreign values");
    CHECK(hpool_alloc(&g_pool) == 0x2004u, "oldest released first");
    CHECK(hpool_alloc(&g_pool) == 0x2000u, "then the next");
    /* 10,000 create/delete cycles of an HDC-sized pool (DrawTileImpl's CreateCompatibleDC /
     * DeleteDC per sprite) */
    hpool_init(&g_pool, W16_HDC_FIRST, W16_HDC_COUNT);
    for (i = 0; i < 10000u; i++) {
        uint16_t h = hpool_alloc(&g_pool);
        uint16_t expect = (uint16_t)(W16_HDC_FIRST + 2u * (i % W16_HDC_COUNT));
        if (h != expect || hpool_free(&g_pool, h) != 0) {
            ok = 0;
            printf("FAIL: cycle %u: %04X, expected %04X\n", (unsigned)i, h, expect);
            break;
        }
    }
    CHECK(ok, "10,000 HDC cycles in FIFO order");
    CHECK((W16_GDI_FIRST + 2u * (W16_GDI_COUNT - 1u)) < 0x8000u &&
              (W16_HWND_FIRST + 2u * W16_HWND_COUNT) <= W16_HDC_FIRST &&
              (W16_HDC_FIRST + 2u * W16_HDC_COUNT) <= W16_GDI_FIRST, "pool ranges disjoint, < 0x8000");
}

/* ---- last writers of DGROUP bytes (checked build; vm.h VmWriteInfo, harness --probe) ---------- */
static void test_last_writer(void)
{
#if CIV_CHECKED
    VmWriteInfo w;
    uint16_t bp;
    uint64_t entry;
    setup();
    cpu.bp = 0xC000u;
    cpu.sp = 0xD100u;
    vm_last_write(0xD000u, &w);
    CHECK(w.kind == VM_WR_NONE && w.steps == 0u && w.api_after == 0u, "never written");
    VM_SITE(0x10000100u);
    mem_wr16(SS_PTR(0xD000u), 1u);
    mem_wr16(SS_PTR(0xD0F0u), 1u);
    vm_last_write(0xD001u, &w);
    CHECK(w.kind == VM_WR_CODE && w.site == 0x10000100u && w.api_after == 0u, "statement write");
    /* an API call as the generated adapter makes it: step, return address, enter, leave */
    VM_API_STEP();
    stk_push32(0x10000105u);
    VM_API_ENTER();
    mem_wr16(SS_PTR(0xD010u), 2u);               /* platform code inside the call */
    VM_API_LEAVE();
    cpu.sp = 0xD100u;
    mem_wr16(SS_PTR(0xD012u), 3u);               /* the caller after the call returned */
    vm_last_write(0xD010u, &w);
    CHECK(w.kind == VM_WR_PLATFORM && w.api_after == 0u, "write inside the API call");
    vm_last_write(0xD012u, &w);
    CHECK(w.kind == VM_WR_CODE && w.api_after == 0u, "write after the API call");
    vm_last_write(0xD000u, &w);
    CHECK(w.api_after == 1u && w.api_dist == 0xFCu && w.api_site == 0x10000100u &&
              w.api_calls == 1u && w.api_exact == 1u,
          "API call above an older write: dist %X site %08X calls %u", (unsigned)w.api_dist,
          (unsigned)w.api_site, (unsigned)w.api_calls);
    vm_last_write(0xD0FCu, &w);
    CHECK(w.api_after == 0u, "the return address word itself is not below the API's SP");
    vm_last_write(0xD0F0u, &w);
    CHECK(w.api_after == 1u && w.api_dist == 0xCu, "closest API above: 12 bytes");
    /* a deeper API call later: the closest one above a byte is reported */
    VM_SITE(0x10000200u);
    cpu.sp = 0xD008u;
    VM_API_STEP();
    stk_push32(0x10000205u);
    VM_API_ENTER();
    VM_API_LEAVE();
    cpu.sp = 0xD100u;
    vm_last_write(0xD000u, &w);
    CHECK(w.api_after == 1u && w.api_dist == 4u && w.api_site == 0x10000200u && w.api_calls == 2u,
          "two API calls above: closest dist %X site %08X calls %u", (unsigned)w.api_dist,
          (unsigned)w.api_site, (unsigned)w.api_calls);
    vm_last_write(0xD0F0u, &w);
    CHECK(w.api_after == 1u && w.api_dist == 0xCu && w.api_calls == 1u, "deeper call not above");
    /* frames: prolog words, the frame's entry step, a callback inside an API call */
    VM_SITE(0x10000300u);
    bp = fr_enter(&FR_TEST_POPCX, 0x7FF00010u);
    entry = vm_frame_steps();
    vm_last_write((uint16_t)(bp + 2u), &w);
    CHECK(w.kind == VM_WR_PROLOG && w.site == FR_TEST_POPCX.addr && w.steps == entry,
          "return address written by the prolog");
    vm_last_write(0xD000u, &w);
    CHECK(w.steps < entry, "an older word is stale in the new frame");
    VM_SITE(0x7FF00104u);
    mem_wr16(FR_PTR(bp, -6), 4u);
    vm_last_write((uint16_t)(bp - 6u), &w);
    CHECK(w.kind == VM_WR_CODE && w.steps >= entry, "a local written in the frame is not stale");
    fr_leave(&FR_TEST_POPCX, bp);
    VM_API_STEP();
    stk_push32(0x10000305u);
    VM_API_ENTER();
    bp = fr_enter(&FR_TEST_POPCX, 0x7FF00010u);  /* a ported procedure called back */
    mem_wr16(FR_PTR(bp, -6), 5u);
    vm_last_write((uint16_t)(bp - 6u), &w);
    CHECK(w.kind == VM_WR_CODE, "a callback's statement is ported code");
    fr_leave(&FR_TEST_POPCX, bp);
    mem_wr16(SS_PTR(0xD020u), 6u);
    vm_last_write(0xD020u, &w);
    CHECK(w.kind == VM_WR_PLATFORM, "back in the API after the callback");
    VM_API_LEAVE();
    vm_init();
    vm_last_write(0xD012u, &w);
    CHECK(w.kind == VM_WR_NONE && vm_frame_steps() == 0u, "vm_init forgets the writers");
#endif
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_cycles();
    test_stale_and_handles();
    test_exhaustion_and_runs();
    test_released_queue();
    test_frames();
    test_pools();
    test_last_writer();
    vm_shutdown();
    printf("test_vm: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
