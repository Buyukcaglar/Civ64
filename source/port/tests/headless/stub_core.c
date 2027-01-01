/*
 * stub_core.c - the phase-2 stub core (prompt 9, phase-2 gate: "the harness runs a stub core
 * under the checked build").  Not game code: StubWinMain, which the real start-up (rt_start.c)
 * calls in place of the game's WinMain when the harness runs with `--core stub` (rt_winmain),
 * exercising rt, the w16 skeleton and the harness with the core call model (argument pushes, API
 * glue with return addresses, frames, statement markers).  Its statement markers and return
 * addresses use the made-up offsets 1008:F000.. (WinMain's segment; no original statement lies
 * there).
 *
 * Modes (hh_stub_mode):
 * - normal: a GlobalAlloc'd counter block; a 5 ms callback timer whose procedure (registered
 *   through dispatch as a TIMERPROC) counts to 10 while WinMain pumps PeekMessage/
 *   DispatchMessage; KillTimer; a pure GetTickCount spin loop of 500 ms that ends through the poll
 *   costs; the checkpoint marker 1008:F070; srand(1)/rand() into the block; malloc(16) (a far
 *   heap segment, whose header the comparison mask covers), its pointer into the block;
 *   PostQuitMessage(0) and a pump until WM_QUIT, whose wParam WinMain returns (exit code 0);
 * - hang: a marker loop without end (the step watchdog stops it);
 * - input: pumps PeekMessage, counts the input messages it removes, and returns the count when a
 *   WM_KEYDOWN of 'Q' (0x51) arrives (scripted input); without one it pumps until the virtual
 *   time watchdog stops it;
 * - oob: the checked build's out-of-range check of a one-byte access just past a 4-byte object
 *   at the marker 1008:F0E0 (a record for the harness's --oob-allowlist), then as normal.
 */
#include "civ_api.h"
#include "civ_core.h"
#include "civ_dispatch.h"
#include "civ_frames.h"
#include "civ_layout.h"
#include "rt_api.h"
#include "../../platform/w16/queue.h"
#include "harness.h"

#define STUB(n) (0x1008F000u | (uint32_t)(n))
#define STUB_SITE(n) VM_SITE(STUB(n))
#define STUB_TIMERPROC 0xFF000100u          /* dispatch test value of the timer procedure */

static vptr_t g_block;

static int16_t stub_timer_proc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t id,
                               uint32_t dwTime)
{
    (void)hwnd;
    (void)msg;
    (void)id;
    (void)dwTime;
    stk_push32(ra);                           /* far call */
    STUB_SITE(0xA0);
    mem_wr16(g_block, (uint16_t)(mem_rd16(g_block) + 1u));
    stk_drop(4u + 10u);                       /* retf 0Ah */
    return 0;
}

static int16_t peek(uint16_t ret, uint16_t remove)
{
    stk_push32(VA_g_msg);                     /* pascal: lpmsg, hwnd, first, last, remove */
    stk_push16(0u);
    stk_push16(0u);
    stk_push16(0u);
    stk_push16(remove);
    return API_PeekMessage(STUB(ret), VA_g_msg, 0u, 0u, 0u, remove);
}

static uint16_t msg_message(void)
{
    return mem_rd16(fp_add(VA_g_msg, 2u));
}

int16_t StubWinMain(uint32_t ra, uint16_t hInstance, uint16_t hPrevInstance, vptr_t lpCmdLine,
                int16_t nCmdShow)
{
    uint16_t bp = fr_enter(&FR_WinMain, ra);
    int16_t result = 0;
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;
    STUB_SITE(0x00);
    if (hh_stub_mode == HH_STUB_HANG) {
        for (;;) {
            STUB_SITE(0xF0);
        }
    }
    if (hh_stub_mode == HH_STUB_INPUT) {
        uint16_t count = 0u;
        for (;;) {
            STUB_SITE(0xC0);
            if (peek(0xC4u, W16_PM_REMOVE)) {
                uint16_t m = msg_message();
                if (m == W16_WM_KEYDOWN && mem_rd16(fp_add(VA_g_msg, 4u)) == 0x51u) {
                    result = (int16_t)count;
                    break;
                }
                if ((m >= W16_WM_KEYFIRST && m <= W16_WM_KEYLAST) ||
                    (m >= W16_WM_MOUSEFIRST && m <= W16_WM_MOUSELAST)) {
                    count++;
                }
            }
        }
        fr_leave(&FR_WinMain, bp);
        return result;
    }
    if (hh_stub_mode == HH_STUB_OOB) {
        STUB_SITE(0xE0);
        (void)acc_chk(VM_PTR(VM_SEL_DGROUP, 0x0104u), VM_PTR(VM_SEL_DGROUP, 0x0100u), 4u, 1u);
    }
    {
        uint16_t h;
        uint16_t id;
        uint32_t t0;
        STUB_SITE(0x08);
        stk_push16(0x0042u);                  /* GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, 16) */
        stk_push32(16u);
        h = API_GlobalAlloc(STUB(0x10), 0x0042u, 16u);
        stk_push16(h);
        g_block = API_GlobalLock(STUB(0x14), h);
        (void)disp_register_test(STUB_TIMERPROC, DC_TIMERPROC, 10u, "StubTimerProc",
                                 (DispFnGeneric)stub_timer_proc);
        STUB_SITE(0x18);
        stk_push16(0u);                       /* SetTimer(NULL, 0, 5, StubTimerProc) */
        stk_push16(0u);
        stk_push16(5u);
        stk_push32(STUB_TIMERPROC);
        id = API_SetTimer(STUB(0x20), 0u, 0u, 5u, STUB_TIMERPROC);
        while (mem_rd16(g_block) < 10u) {
            STUB_SITE(0x30);
            if (peek(0x40u, W16_PM_REMOVE)) {
                stk_push32(VA_g_msg);
                (void)API_DispatchMessage(STUB(0x48), VA_g_msg);
            }
        }
        stk_push16(0u);                       /* KillTimer(NULL, id) */
        stk_push16(id);
        (void)API_KillTimer(STUB(0x50), 0u, id);
        STUB_SITE(0x60);
        t0 = API_GetTickCount(STUB(0x64));
        while ((uint32_t)(API_GetTickCount(STUB(0x68)) - t0) < 500u) {
            STUB_SITE(0x6C);
        }
        STUB_SITE(0x70);                      /* the checkpoint marker */
        stk_push16(1u);
        rt_srand(STUB(0x80), 1u);
        stk_drop(2u);
        mem_wr16(fp_add(g_block, 2u), (uint16_t)rt_rand(STUB(0x84)));
        stk_push16(16u);                      /* malloc(16): a far-heap segment for the mask test */
        mem_wr32(fp_add(g_block, 4u), rt_malloc(STUB(0x88), 16u));
        stk_drop(2u);
        stk_push16(0u);
        API_PostQuitMessage(STUB(0x90), 0);
        for (;;) {
            STUB_SITE(0x98);
            if (peek(0x9Cu, W16_PM_REMOVE) && msg_message() == W16_WM_QUIT) {
                result = (int16_t)mem_rd16(fp_add(VA_g_msg, 4u));
                break;
            }
        }
        disp_clear_test();
    }
    fr_leave(&FR_WinMain, bp);
    return result;
}
