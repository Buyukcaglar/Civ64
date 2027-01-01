/*
 * test_start.c - the run-time start-up (rt_start.c), the exit path and the #pragma tables
 * (rt_exit.c) and the emulated task state (platform/w16/kernel_task.c), phase 2.  The DGROUP
 * image is loaded at run time from the data directory's civ.exe; values that depend on the
 * image (the startup table's six entries, g_winFlagsHighBit2, g_winAllocFlag) are read from it,
 * not written here.  Hand-written vectors follow the listings:
 * - the task entry up to WinMain: InitTask's results in _psp/_pszCmdline/_hPrev/_hInstance/
 *   _cmdShow, the BSS 1420:5146..B4BD zeroed, the INT 1Ah tick count of the injected clock, the
 *   DOS version, the GetWinFlags flags, all six startup entries run and marked, the PSP, the
 *   environment and its DOS 3 trailer, the instance header, _argv0, environ/_envSize/_envLng/
 *   _envseg, _WinAllocFlag restored, g_fpMathEntry, the streams set up, tzset from an injected
 *   TZ, and the five WinMain argument words on the emulated stack when the entry of the
 *   translated WinMain faults (vm_stop_entry, before its frame is written);
 * - __GetSS, _Win87emInit (with and without the LoadLibrary flag: stack words of the replaced
 *   calls), _Win87emTerminate, __CallRealCvtVector with a foreign vector value;
 * - RunPragmaStartupTable / RunPragmaExitTable order with synthetic far entries (lowest priority
 *   first and first among ties / highest first and last among ties, rescans, 0xFF marks);
 * - exit(status), _exit(status) and __exit(dontexit) through INT 21h 4Ch (host_exit).
 *
 * Usage: test_start <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_layout.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/kernel_task.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_int.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u
#define BSS_FIRST 0x5146u
#define BSS_END 0xB4BEu

static int g_checks;
static int g_fail;
static char g_dir[1024];
static uint8_t *g_image;
static uint32_t g_image_size;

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

static int same_str(vptr_t p, const char *s)
{
    char buf[128];
    uint32_t n = (uint32_t)strlen(s) + 1u;
    mem_read_bytes(p, buf, n);
    return memcmp(buf, s, n) == 0;
}

/* a fresh VM with the image loaded; nothing allocated (InitTask's blocks come first) */
static int fresh(void)
{
    static NeFile ne;
    vm_init();
    if (ne_parse(&ne, g_image, g_image_size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        return -1;
    }
    hh_set_datadir(g_dir);
    dos_init();
    disp_clear_test();
    return 0;
}

/* runs the task entry until it enters WinMain (vm_stop_entry: the fault comes before WinMain's
 * frame, with its argument words still on the stack); returns 1 when it did */
static int run_to_winmain(void)
{
    jmp_buf jb;
    int faults = hh_fault_count;
    hh_fault_jmp = &jb;
    vm_stop_entry = 0x10080000u;
    if (setjmp(jb) == 0) {
        rt_WinStartupEntry(0u);
        hh_fault_jmp = NULL;
        vm_stop_entry = 0u;
        return 0;
    }
    hh_fault_jmp = NULL;
    vm_stop_entry = 0u;
    return hh_fault_count == faults + 1 && hh_fault_kind == VM_FAULT_INTERNAL &&
           hh_fault_address == 0x10080000u;
}

/* ---- synthetic far #pragma entries ------------------------------------------------------------ */
static char g_order[16];
static int g_norder;

static void entry_mark(char c)
{
    if (g_norder < (int)sizeof g_order - 1) {
        g_order[g_norder++] = c;
        g_order[g_norder] = '\0';
    }
}

static void fa(uint32_t ra) { (void)ra; entry_mark('A'); }
static void fb(uint32_t ra) { (void)ra; entry_mark('B'); }
static void fc(uint32_t ra) { (void)ra; entry_mark('C'); }
static void fd(uint32_t ra) { (void)ra; entry_mark('D'); }

static void put_entry(uint16_t sel, uint16_t off, uint8_t type, uint8_t prio, uint32_t code)
{
    mem_wr8(VM_PTR(sel, off), type);
    mem_wr8(VM_PTR(sel, (uint16_t)(off + 1u)), prio);
    mem_wr32(VM_PTR(sel, (uint16_t)(off + 2u)), code);
}

static void pragma_tables(void)
{
    uint16_t h;
    uint16_t sel;
    Regs r;
    if (fresh() != 0) {
        return;
    }
    sel = vm_block_alloc(0x40u, 0x40u, &h);
    CHECK(disp_register_test(0xFF000001u, DC_VOIDFN, 0u, "A", (DispFnGeneric)fa) == 0 &&
          disp_register_test(0xFF000002u, DC_VOIDFN, 0u, "B", (DispFnGeneric)fb) == 0 &&
          disp_register_test(0xFF000003u, DC_VOIDFN, 0u, "C", (DispFnGeneric)fc) == 0 &&
          disp_register_test(0xFF000004u, DC_VOIDFN, 0u, "D", (DispFnGeneric)fd) == 0,
          "register the synthetic entries");
    /* A 5, B 3, C 5, D 0xFF (already run), then B 3 again under another call type value */
    put_entry(sel, 0x00u, 1u, 5u, 0xFF000001u);
    put_entry(sel, 0x06u, 1u, 3u, 0xFF000002u);
    put_entry(sel, 0x0Cu, 1u, 5u, 0xFF000003u);
    put_entry(sel, 0x12u, 0xFFu, 1u, 0xFF000004u);
    put_entry(sel, 0x18u, 2u, 3u, 0xFF000004u);
    g_norder = 0;
    g_order[0] = '\0';
    cpu.si = 0x0000u;
    cpu.di = 0x001Eu;
    cpu.es = sel;
    r = save();
    rt_RunPragmaStartupTable(RA_TEST, VM_PTR(sel, 0x0000u), VM_PTR(sel, 0x001Eu));
    CHECK(strcmp(g_order, "BDAC") == 0, "startup order %s, expected BDAC (lowest priority first, "
          "first among ties, 0xFF skipped)", g_order);
    same_regs(r, "RunPragmaStartupTable");
    CHECK(cpu.es == sel, "RunPragmaStartupTable keeps ES (push es / pop es around each call)");
    CHECK(mem_rd8(VM_PTR(sel, 0x00u)) == 0xFFu && mem_rd8(VM_PTR(sel, 0x06u)) == 0xFFu &&
          mem_rd8(VM_PTR(sel, 0x0Cu)) == 0xFFu && mem_rd8(VM_PTR(sel, 0x18u)) == 0xFFu,
          "every run entry is marked 0xFF");
    CHECK(mem_rd8(VM_PTR(sel, 0x01u)) == 5u && mem_rd8(VM_PTR(sel, 0x07u)) == 3u,
          "priorities are kept");
    /* exit table: highest priority first, last among ties */
    put_entry(sel, 0x00u, 1u, 5u, 0xFF000001u);
    put_entry(sel, 0x06u, 1u, 3u, 0xFF000002u);
    put_entry(sel, 0x0Cu, 1u, 5u, 0xFF000003u);
    put_entry(sel, 0x12u, 0xFFu, 9u, 0xFF000004u);
    put_entry(sel, 0x18u, 1u, 0u, 0xFF000004u);
    g_norder = 0;
    g_order[0] = '\0';
    cpu.si = 0x0000u;
    cpu.di = 0x001Eu;
    cpu.es = sel;
    r = save();
    rt_RunPragmaExitTable(RA_TEST, VM_PTR(sel, 0x0000u), VM_PTR(sel, 0x001Eu));
    CHECK(strcmp(g_order, "CABD") == 0, "exit order %s, expected CABD (highest priority first, "
          "last among ties, 0xFF skipped)", g_order);
    same_regs(r, "RunPragmaExitTable");
    /* a near entry outside rt's segment-1000 table faults */
    put_entry(sel, 0x00u, 0u, 1u, 0x00001234u);
    {
        jmp_buf jb;
        int faults = hh_fault_count;
        hh_fault_jmp = &jb;
        cpu.si = 0x0000u;
        cpu.di = 0x0006u;
        cpu.es = sel;
        if (setjmp(jb) == 0) {
            rt_RunPragmaStartupTable(RA_TEST, VM_PTR(sel, 0x0000u), VM_PTR(sel, 0x0006u));
        }
        hh_fault_jmp = NULL;
        CHECK(hh_fault_count == faults + 1 && hh_fault_kind == VM_FAULT_CALL &&
              hh_fault_address == 0x10001234u, "unknown near #pragma entry faults (kind %d at %08X)",
              hh_fault_kind, (unsigned)hh_fault_address);
    }
    disp_clear_test();
}

/* ---- exit paths --------------------------------------------------------------------------------- */
static int run_exit(int which, int16_t status)
{
    jmp_buf jb;
    int exits = hh_exit_count;
    hh_exit_jmp = &jb;
    if (setjmp(jb) == 0) {
        stk_push16((uint16_t)status);
        if (which == 0) {
            rt_exit(RA_TEST, status);
        } else {
            rt__exit(RA_TEST, status);
        }
        hh_exit_jmp = NULL;
        return -1000;
    }
    hh_exit_jmp = NULL;
    return hh_exit_count == exits + 1 ? hh_exit_code : -2000;
}

static void exit_paths(void)
{
    Regs r;
    if (fresh() != 0) {
        return;
    }
    CHECK(mem_rd16(VA__atexitcnt) == 0u, "image: no atexit functions");
    CHECK(mem_rd32(VA__exitbuf) == 0x1000127Eu && mem_rd32(VA__exitfopen) == 0x1000127Eu &&
          mem_rd32(VA__exitopen) == 0x1000127Eu, "image: exit hooks are NullExitHook");
    CHECK(run_exit(0, 7) == 7, "exit(7) ends the run with code 7");
    CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x5140u)) == 0xFFu, "exit ran the #pragma exit entry");
    if (fresh() != 0) {
        return;
    }
    CHECK(run_exit(1, 0x1234) == 0x34, "_exit(0x1234) ends the run with the low byte 0x34");
    CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x5140u)) != 0xFFu, "_exit skips the #pragma exit table");
    if (fresh() != 0) {
        return;
    }
    /* __exit(quick 0, dontexit 1, errcode 0): cleanup, then return (near pascal, ret 6) */
    stk_push16(0u);
    stk_push16(1u);
    stk_push16(0u);
    r = save();
    rt___exit(RA_TEST, 0, 1, 0);
    CHECK(cpu.sp == (uint16_t)(r.sp + 6u), "__exit with dontexit returns and pops its arguments");
    CHECK(cpu.bp == r.bp && cpu.si == r.si && cpu.di == r.di && cpu.ds == r.ds,
          "__exit preserves BP, SI, DI, DS");
    CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x5140u)) == 0xFFu, "__exit ran the #pragma exit entry");
}

/* ---- WIN87EM routines, __GetSS, __CallRealCvtVector ---------------------------------------------- */
static void small_routines(void)
{
    Regs r;
    uint16_t sp0;
    if (fresh() != 0) {
        return;
    }
    r = save();
    CHECK(rt___GetSS(RA_TEST) == 0x1420u && cpu.ax == 0x1420u, "__GetSS returns DGROUP in AX");
    same_regs(r, "__GetSS");

    /* _Win87emInit with the image's load flag (1): LoadLibrary's two argument words and return
     * address, then the two __fpMath return addresses over the argument words */
    CHECK(mem_rd16(VA_g_win87emLoadFlag) == 1u, "image: g_win87emLoadFlag = 1");
    sp0 = cpu.sp;
    r = save();
    rt__Win87emInit(RA_TEST);
    same_regs(r, "_Win87emInit");
    CHECK(mem_rd32(VA_g_fpMathEntry) == 0xFFF80001u, "g_fpMathEntry = synthetic 0xFFF8:0001");
    CHECK(mem_rd16(SS_PTR((uint16_t)(sp0 - 2u))) == 0x0010u, "near return address word");
    CHECK(mem_rd32(SS_PTR((uint16_t)(sp0 - 6u))) == 0x100041E2u,
          "last __fpMath return address 1000:41E2 below the near return address");
    CHECK(mem_rd32(SS_PTR((uint16_t)(sp0 - 10u))) == 0x100041C1u,
          "LoadLibrary return address 1000:41C1 below its two argument words");
    CHECK(cpu.ax == 0x4198u && cpu.dx == 0x1000u && cpu.bx == 3u,
          "registers of the last __fpMath call (BX 3, DX:AX 1000:4198)");

    /* without the flag no LoadLibrary: the words below stay as they were */
    mem_wr16(VA_g_win87emLoadFlag, 0u);
    mem_wr32(SS_PTR((uint16_t)(sp0 - 10u)), 0x5A5A5A5Au);
    rt__Win87emInit(RA_TEST);
    CHECK(mem_rd32(SS_PTR((uint16_t)(sp0 - 10u))) == 0x5A5A5A5Au, "flag 0: LoadLibrary not called");

    r = save();
    rt__Win87emTerminate(RA_TEST);
    same_regs(r, "_Win87emTerminate");
    CHECK(cpu.bx == 2u && mem_rd32(SS_PTR((uint16_t)(sp0 - 6u))) == 0x100041AFu,
          "_Win87emTerminate: __fpMath(2) with return address 1000:41AF");

    /* __CallRealCvtVector with a vector value outside rt's table */
    mem_wr16(VA_g_realcvtVector, 0x1234u);
    {
        jmp_buf jb;
        int faults = hh_fault_count;
        hh_fault_jmp = &jb;
        if (setjmp(jb) == 0) {
            rt___CallRealCvtVector(RA_TEST);
        }
        hh_fault_jmp = NULL;
        CHECK(hh_fault_count == faults + 1 && hh_fault_kind == VM_FAULT_CALL &&
              hh_fault_address == 0x10001234u, "__CallRealCvtVector: unknown vector faults");
    }
}

/* ---- the task entry --------------------------------------------------------------------------- */
static void start_default(void)
{
    uint32_t i;
    uint32_t pattern_left = 0u;
    uint16_t psp;
    uint16_t env;
    vptr_t argv0;
    vptr_t environ_p;
    HostDateTime t = {1992, 1, 1, 3, 12, 0, 0, 0};
    static const char *const expect[3] = {"COMSPEC=C:\\COMMAND.COM", "PATH=C:\\WINDOWS",
                                          "windir=C:\\WINDOWS"};
    uint16_t img_highbit2;
    uint16_t img_allocflag;
    if (fresh() != 0) {
        return;
    }
    img_highbit2 = mem_rd16(VA_g_winFlagsHighBit2);     /* image values, before the start-up */
    img_allocflag = mem_rd16(VA_g_winAllocFlag);
    hh_set_datetime(&t);
    CHECK(w16_task_set_environment(NULL, 0u) == 0, "default environment");
    for (i = BSS_FIRST; i < BSS_END; i++) {
        mem_wr8(VM_PTR(VM_SEL_DGROUP, i), 0xA5u);
    }
    CHECK(run_to_winmain(), "start-up reaches WinMain's entry (fault kind %d at %08X)",
          hh_fault_kind, (unsigned)hh_fault_address);
    /* WinMain's five argument words, pascal order, below SP 0xD8BE */
    CHECK(cpu.sp == 0xD8B4u, "SP at WinMain %04X, expected D8B4 (balanced start-up)", cpu.sp);
    CHECK(mem_rd16(SS_PTR(0xD8BCu)) == 0x1422u && mem_rd16(SS_PTR(0xD8BAu)) == 0u &&
          mem_rd16(SS_PTR(0xD8B8u)) == 0x1428u && mem_rd16(SS_PTR(0xD8B6u)) == 0x0081u &&
          mem_rd16(SS_PTR(0xD8B4u)) == 1u,
          "WinMain(hInstance 1422, hPrev 0, lpCmdLine 1428:0081, nCmdShow 1)");
    CHECK(cpu.ds == 0x1420u && cpu.bp == 0u, "DS and BP at WinMain");
    /* InitTask results */
    psp = mem_rd16(VA__psp);
    CHECK(psp == 0x1428u && mem_rd16(VA__pszCmdline) == 0x81u && mem_rd16(VA__hPrev) == 0u &&
          mem_rd16(VA__hInstance) == 0x1422u && mem_rd16(VA__cmdShow) == 1u,
          "_psp %04X _pszCmdline %04X _hPrev %04X _hInstance %04X _cmdShow %04X", psp,
          mem_rd16(VA__pszCmdline), mem_rd16(VA__hPrev), mem_rd16(VA__hInstance),
          mem_rd16(VA__cmdShow));
    /* BSS: the 0xA5 fill is gone (the start-up zeroed it before the startup routines ran) */
    for (i = BSS_FIRST; i < BSS_END; i++) {
        if (mem_rd8(VM_PTR(VM_SEL_DGROUP, i)) == 0xA5u) {
            pattern_left++;
        }
    }
    CHECK(pattern_left == 0u, "BSS zeroed: %u bytes still hold the fill", pattern_left);
    /* INT 1Ah at 12:00:00.00: 0x1800B0 / 2 ticks */
    CHECK(mem_rd32(VA_g_startupBiosTicks) == 0x000C0058u, "g_startupBiosTicks %08X",
          (unsigned)mem_rd32(VA_g_startupBiosTicks));
    CHECK(mem_rd16(VA_g_dosVersion) == 0x0005u, "g_dosVersion %04X (DOS 5.0)",
          mem_rd16(VA_g_dosVersion));
    CHECK(mem_rd16(VA_g_protectedModeFlag) == 8u, "WF_PMODE: g_protectedModeFlag = 8");
    CHECK(mem_rd16(VA_g_winFlagsHighBit2) == img_highbit2,
          "high flag word bit 2 clear: g_winFlagsHighBit2 keeps its image value");
    /* the startup table: all six entries run */
    for (i = 0u; i < 6u; i++) {
        CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x511Cu + 6u * i)) == 0xFFu,
              "startup entry %u marked as run", i);
    }
    CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x5140u)) != 0xFFu, "exit entry not run yet");
    /* PSP, environment, trailer, instance header */
    env = mem_rd16(VM_PTR(psp, 0x2Cu));
    CHECK(mem_rd16(VM_PTR(psp, 0u)) == 0x20CDu && env == 0x1430u &&
          mem_rd8(VM_PTR(psp, 0x80u)) == 0u && mem_rd8(VM_PTR(psp, 0x81u)) == 0x0Du,
          "PSP: INT 20h, environment %04X, empty command tail", env);
    CHECK(same_str(VM_PTR(env, 0u), expect[0]) && mem_rd16(VM_PTR(env, 58u)) == 1u &&
          same_str(VM_PTR(env, 60u), "C:\\CIV\\CIV.EXE"),
          "environment block: strings, word 1 and the module path");
    CHECK(mem_rd16(VM_PTR(VM_SEL_DGROUP, 0x0Au)) == 0xB4BEu &&
          mem_rd16(VM_PTR(VM_SEL_DGROUP, 0x0Cu)) == 0xD8BEu &&
          mem_rd16(VM_PTR(VM_SEL_DGROUP, 0x0Eu)) == 0xD8BEu &&
          mem_rd16(VM_PTR(VM_SEL_DGROUP, 0x00u)) == 0u,
          "instance header: pStackTop B4BE, pStackMin/pStackBottom D8BE");
    /* _setargv0 */
    argv0 = mem_rd32(VA__argv0);
    CHECK(argv0 != 0u && same_str(argv0, "C:\\CIV\\CIV.EXE"), "_argv0 = the module path");
    /* _ScanDosEnvironment / _setenvp */
    CHECK(mem_rd16(VA__envseg) == env, "_envseg = the environment selector");
    CHECK(mem_rd16(VA__envLng) == 58u, "_envLng %u, expected 58", mem_rd16(VA__envLng));
    CHECK(mem_rd16(VA__envSize) == 3u * 4u + 16u, "_envSize %u, expected 28",
          mem_rd16(VA__envSize));
    environ_p = mem_rd32(VA_environ);
    CHECK(environ_p != 0u, "environ allocated");
    if (environ_p != 0u) {
        for (i = 0u; i < 3u; i++) {
            vptr_t s = mem_rd32(fp_add(environ_p, 4u * i));
            CHECK(s != 0u && same_str(s, expect[i]), "environ[%u] = %s", i, expect[i]);
            CHECK(VM_SEL(s) != env, "environ[%u] points into the copy, not the block", i);
        }
        for (i = 3u; i < 7u; i++) {
            CHECK(mem_rd32(fp_add(environ_p, 4u * i)) == 0u, "environ[%u] = NULL (calloc)", i);
        }
    }
    CHECK(mem_rd16(VA_g_winAllocFlag) == img_allocflag,
          "_WinAllocFlag restored to its image value %04X", img_allocflag);
    CHECK(mem_rd32(VA_g_fpMathEntry) == 0xFFF80001u, "g_fpMathEntry written by _Win87emInit");
    /* _setupio: slot 5 is free (fd -1) with its token; tzset without TZ: EST5EDT */
    CHECK(mem_rd8(VM_PTR(VM_SEL_DGROUP, 0x4D20u + 4u)) == 0xFFu &&
          mem_rd16(VM_PTR(VM_SEL_DGROUP, 0x4D20u + 0x12u)) == 0x4D20u,
          "_setupio initialised stream slot 5");
    CHECK(mem_rd32(VA_timezone) == 18000u && mem_rd16(VA_daylight) == 1u,
          "tzset without TZ: timezone %u daylight %u", (unsigned)mem_rd32(VA_timezone),
          mem_rd16(VA_daylight));
    printf("start: env %04X _argv0 %08X environ %08X _envLng %u _envSize %u ticks %08X\n", env,
           (unsigned)argv0, (unsigned)environ_p, mem_rd16(VA__envLng), mem_rd16(VA__envSize),
           (unsigned)mem_rd32(VA_g_startupBiosTicks));
}

static void start_injected(void)
{
    static const char block[] = "TZ=PST8PDT\0A=1\0";   /* + the implicit final NUL */
    vptr_t environ_p;
    vptr_t tz0;
    if (fresh() != 0) {
        return;
    }
    CHECK(w16_task_set_environment("\0", 1u) == -1, "an empty environment is refused");
    CHECK(w16_task_set_environment("A=1", 4u) == -1, "a block without the final NUL is refused");
    CHECK(w16_task_set_environment(block, (uint32_t)sizeof block) == 0, "inject TZ");
    CHECK(run_to_winmain(), "start-up with TZ reaches WinMain's entry");
    CHECK(mem_rd16(VA__envLng) == 16u && mem_rd16(VA__envSize) == 2u * 4u + 16u,
          "_envLng %u (16) _envSize %u (24)", mem_rd16(VA__envLng), mem_rd16(VA__envSize));
    environ_p = mem_rd32(VA_environ);
    CHECK(environ_p != 0u && same_str(mem_rd32(environ_p), "TZ=PST8PDT") &&
          same_str(mem_rd32(fp_add(environ_p, 4u)), "A=1") &&
          mem_rd32(fp_add(environ_p, 8u)) == 0u, "environ = {TZ=PST8PDT, A=1, NULL}");
    CHECK(mem_rd32(VA_timezone) == 28800u && mem_rd16(VA_daylight) == 1u,
          "tzset from the injected TZ: timezone %u daylight %u", (unsigned)mem_rd32(VA_timezone),
          mem_rd16(VA_daylight));
    tz0 = mem_rd32(VA_tzname);
    CHECK(tz0 != 0u && same_str(tz0, "PST") && same_str(mem_rd32(VA_tzname + 4u), "PDT"),
          "tzname = PST, PDT");
    CHECK(w16_task_set_environment(NULL, 0u) == 0, "back to the default environment");
}

/* ---- error exits and signals, up to USER.MessageBox ---------------------------------------------
 * Every error exit ends in _ErrorMessage, which calls GetDesktopWindow (1000:415C, implemented)
 * and then MessageBox (1000:4172), where this test's MessageBox hook (w16_msgbox_set_hook, P4-6)
 * stops it with an internal fault before a box opens: a path is followed to that call, recognised by the API glue's return address 1000:4177 on top of the
 * emulated stack, and _ErrorMessage's frame is inspected there.
 * Messages are checked by their DGROUP offsets (rt_exit.c), not by their text. */
static int g_sig;
static int g_fpe;

static int16_t stop_at_msgbox(uint16_t hwndParent, vptr_t lpszText, vptr_t lpszTitle, uint16_t fuStyle)
{
    (void)hwndParent;
    (void)lpszText;
    (void)lpszTitle;
    (void)fuStyle;
    vm_fault(VM_FAULT_INTERNAL, 0u, "MessageBox reached (test_start's hook)");
    return 0;
}

static void call_abort(void)
{
    rt_abort(RA_TEST);
}

static void call_raise(void)
{
    stk_push16((uint16_t)g_sig);
    (void)rt_raise(RA_TEST, (int16_t)g_sig);
}

static void call_fpe(void)
{
    stk_push16((uint16_t)g_fpe);
    rt__FpeSignalDispatch(RA_TEST, (int16_t)g_fpe);
}

static void call_win87em_callback(void)
{
    rt__Win87emExceptionCallback(RA_TEST);
}

/* start-up state (for _argv0), then fn; returns _ErrorMessage's msg argument, or 0 when the path
 * did not stop at MessageBox */
static uint32_t to_error_message(void (*fn)(void), const char *what)
{
    jmp_buf jb;
    int faults;
    if (fresh() != 0 || !run_to_winmain()) {
        CHECK(0, "%s: start-up state", what);
        return 0u;
    }
    faults = hh_fault_count;
    hh_fault_jmp = &jb;
    w16_msgbox_set_hook(stop_at_msgbox);
    if (setjmp(jb) == 0) {
        fn();
        hh_fault_jmp = NULL;
        w16_msgbox_set_hook(NULL);
        CHECK(0, "%s returned instead of reaching MessageBox", what);
        return 0u;
    }
    hh_fault_jmp = NULL;
    w16_msgbox_set_hook(NULL);
    if (hh_fault_count != faults + 1 || hh_fault_kind != VM_FAULT_INTERNAL ||
        mem_rd32(SS_PTR(cpu.sp)) != 0x10004177u) {
        CHECK(0, "%s: stopped at fault kind %d address %08X, not at MessageBox", what,
              hh_fault_kind, (unsigned)hh_fault_address);
        return 0u;
    }
    {
        /* the caption: _argv0 after its last backslash ([bp-4], far) */
        uint32_t argv0 = mem_rd32(VA__argv0);
        uint32_t caption = mem_rd32(SS_PTR((uint16_t)(cpu.bp - 4u)));
        uint16_t i;
        uint16_t last = 0xFFFFu;
        for (i = 0u; i < 0x80u && mem_rd8(fp_add(argv0, i)) != 0u; i++) {
            if (mem_rd8(fp_add(argv0, i)) == 0x5Cu) {
                last = i;
            }
        }
        CHECK(last != 0xFFFFu && caption == fp_add(argv0, (uint16_t)(last + 1u)),
              "%s: caption = _argv0 after its last backslash", what);
    }
    return mem_rd32(SS_PTR((uint16_t)(cpu.bp + 6u)));
}

/* two NUL-terminated strings of the image are equal */
static int same_image_string(uint32_t a, uint32_t b)
{
    uint16_t i;
    for (i = 0u; i < 0x100u; i++) {
        uint8_t x = mem_rd8(fp_add(a, i));
        if (x != mem_rd8(fp_add(b, i))) {
            return 0;
        }
        if (x == 0u) {
            return 1;
        }
    }
    return 0;
}

static void error_paths(void)
{
    static const int16_t sigs[6] = {2, 4, 8, 11, 15, 22};
    uint32_t msg;
    uint8_t before[0x40];
    uint8_t after[0x40];
    int i;

    msg = to_error_message(call_abort, "abort");
    CHECK(msg == VM_PTR(VM_SEL_DGROUP, 0x5095u), "abort: _ErrorExit's SIGABRT text 1420:5095 (%08X)",
          (unsigned)msg);

    g_sig = 4;                                /* SIGILL */
    msg = to_error_message(call_raise, "raise(SIGILL)");
    CHECK(msg == VM_PTR(VM_SEL_DGROUP, 0x50A5u), "raise(SIGILL): text 1420:50A5 (%08X)", (unsigned)msg);

    g_sig = 8;                                /* SIGFPE: _FloatingPointErrorExit(8Ch) */
    msg = to_error_message(call_raise, "raise(SIGFPE)");
    CHECK(msg == VA_g_fpErrorMessage && same_image_string(fp_add(VA_g_fpErrorMessage, 0x10u),
                                                          VM_PTR(VM_SEL_DGROUP, 0x5084u)),
          "raise(SIGFPE): g_fpErrorMessage with the 8Ch reason (1420:5084) copied to 1420:5000");

    g_fpe = 0x83;                             /* _FpeSignalDispatch, SIG_DFL: reason 1420:5030 */
    msg = to_error_message(call_fpe, "_FpeSignalDispatch(83h)");
    CHECK(msg == VA_g_fpErrorMessage && same_image_string(fp_add(VA_g_fpErrorMessage, 0x10u),
                                                          VM_PTR(VM_SEL_DGROUP, 0x5030u)),
          "_FpeSignalDispatch(83h): the 83h reason (1420:5030) copied to 1420:5000");

    /* _Win87emExceptionCallback: the pushed DS (1420h) is the fpeCode (recovered defect K2), a
     * code outside 81h..8Ch: the message stays the image's */
    if (fresh() == 0) {
        mem_read_bytes(VA_g_fpErrorMessage, before, sizeof before);
    }
    msg = to_error_message(call_win87em_callback, "_Win87emExceptionCallback");
    mem_read_bytes(VA_g_fpErrorMessage, after, sizeof after);
    CHECK(msg == VA_g_fpErrorMessage && memcmp(before, after, sizeof before) == 0,
          "_Win87emExceptionCallback: fpeCode DS (K2) keeps the image's g_fpErrorMessage");

    /* SIGINT's default action is INT 23h, unreachable in the game (only abort raises) */
    if (fresh() == 0 && run_to_winmain()) {
        jmp_buf jb;
        int faults = hh_fault_count;
        hh_fault_jmp = &jb;
        if (setjmp(jb) == 0) {
            g_sig = 2;
            call_raise();
        }
        hh_fault_jmp = NULL;
        CHECK(hh_fault_count == faults + 1 && hh_fault_kind == VM_FAULT_INTERNAL &&
              hh_fault_address == 0x10004559u, "raise(SIGINT) faults at the INT 23h 1000:4559");
    }

    /* paths that return */
    if (fresh() != 0) {
        return;
    }
    for (i = 0; i < 6; i++) {
        Regs r;
        stk_push16((uint16_t)sigs[i]);
        r = save();
        CHECK(rt__SignalIndex(RA_TEST, sigs[i]) == i && cpu.ax == (uint16_t)i,
              "_SignalIndex(%d) = %d", sigs[i], i);
        same_regs(r, "_SignalIndex");
        stk_drop(2u);
    }
    stk_push16(3u);
    CHECK(rt__SignalIndex(RA_TEST, 3) == -1, "_SignalIndex(3) = -1");
    stk_drop(2u);
    {
        Regs r;
        uint16_t sp0 = cpu.sp;
        stk_push16(99u);
        r = save();
        CHECK(rt_raise(RA_TEST, 99) == 1, "raise(99): unsupported signal returns 1");
        same_regs(r, "raise");
        stk_drop(2u);
        CHECK(cpu.sp == sp0, "raise: cdecl, the caller drops its argument");
        mem_wr32(fp_add(VA_g_sigHandlers, 5u * 4u), 0x00000001u);   /* SIGABRT slot: SIG_IGN */
        stk_push16(22u);
        CHECK(rt_raise(RA_TEST, 22) == 0, "raise(SIGABRT) with SIG_IGN returns 0");
        stk_drop(2u);
        mem_wr32(fp_add(VA_g_sigHandlers, 2u * 4u), 0x00000001u);   /* SIGFPE slot: SIG_IGN */
        stk_push16(0x83u);
        r = save();
        rt__FpeSignalDispatch(RA_TEST, 0x83);
        same_regs(r, "_FpeSignalDispatch with SIG_IGN");
        stk_drop(2u);
        CHECK(cpu.sp == sp0, "_FpeSignalDispatch with SIG_IGN returns (cdecl)");
    }
}

int main(int argc, char **argv)
{
    char path[1024];
    if (argc < 3) {
        fprintf(stderr, "usage: test_start <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &g_image, &g_image_size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    snprintf(g_dir, sizeof g_dir, "%s/start", argv[2]);
    (void)_mkdir(g_dir);
    start_default();
    start_injected();
    small_routines();
    pragma_tables();
    exit_paths();
    error_paths();
    vm_shutdown();
    free(g_image);
    printf("test_start: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
