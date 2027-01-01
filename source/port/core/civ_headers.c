/*
 * civ_headers.c - compiles every generated core-facing header and the accessor macros under the
 * three language checks of build.cmd (x64-port-prompt.md phase-1 gate), and checks, with the C99
 * negative-array idiom, layout facts that the prompt and claude/docs state independently of the
 * generators.  It holds no game code.
 */
#include "acc.h"
#include "civ_adapters.h"
#include "civ_api.h"
#include "civ_core.h"
#include "civ_dispatch.h"
#include "civ_frames.h"
#include "civ_layout.h"
#include "rt_api.h"

/* DGROUP, stack and selector scheme (prompt 5.1, 5.2 items 5 and 7) */
typedef char chk_dgroup_sel[(VM_SEL_DGROUP == 0x1420u) ? 1 : -1];
typedef char chk_dgroup_size[(VM_DGROUP_SIZE == 0xE4BEu) ? 1 : -1];
typedef char chk_stack_top[(VM_STACK_TOP == 0xD8BEu) ? 1 : -1];
typedef char chk_stack_bottom[(VM_STACK_BOTTOM == 0xB4BEu) ? 1 : -1];

/* run-time state at its original addresses (prompt 5.4) */
typedef char chk_rand_seed[(VA_g_randSeed == 0x14204EE0u) ? 1 : -1];
typedef char chk_qsort_width[(VA_g_qsortWidth == 0x1420B4AAu) ? 1 : -1];
typedef char chk_qsort_compare[(VA_g_qsortCompare == 0x1420B4ACu) ? 1 : -1];
typedef char chk_screen_buffer[(VA_g_lpScreenBuffer == 0x1420B394u) ? 1 : -1];

/* findings U1: g_cities[-1] (1420:54E0..54FB) overlays g_msg (18 bytes at 1420:54E6) */
typedef char chk_city_size[(SZ_City == 0x1Cu) ? 1 : -1];
typedef char chk_cities_minus_one[((VA_g_cities & 0xFFFFu) - SZ_City == 0x54E0u) ? 1 : -1];
typedef char chk_msg[(VA_g_msg == 0x142054E6u && SZ_MSG == 0x12u) ? 1 : -1];
typedef char chk_hinstance[(VA_g_hInstance == 0x142054FAu) ? 1 : -1];

/* findings C1/Q2: g_messageTimerId 12D8:460E, the 16 ms timer id */
typedef char chk_timer_id[(VA_g_messageTimerId == 0x12D8460Eu) ? 1 : -1];
/* the 5 ms TimerProc counter 12D8:24F0 (prompt 5.5, Timers) */
typedef char chk_delay_ticks[(VA_g_delayTicks == 0x12D824F0u) ? 1 : -1];

/* findings C1/C2 with the 32-byte granularity (DESIGN 3.1, review finding M1): segment 12D8 is
 * 0x4610 bytes, so its limit is 0x461F; C1's writes 12D8:4610..4615 lie inside it; C2's word
 * read g_treasury[mask] (12D8:4444 + 2*mask, 1030:299A) lies inside for odd masks up to 0xED
 * and beyond the limit for 0xEF..0xFF */
#define CHK_LIMIT_12D8 (((0x4610u + VM_GRANULE - 1u) & ~(VM_GRANULE - 1u)) - 1u)
typedef char chk_limit_12d8[(CHK_LIMIT_12D8 == 0x461Fu) ? 1 : -1];
typedef char chk_c1_inside[(0x4615u <= CHK_LIMIT_12D8) ? 1 : -1];
typedef char chk_treasury[(VA_g_treasury == 0x12D84444u) ? 1 : -1];
typedef char chk_c2_ed_inside[((VA_g_treasury & 0xFFFFu) + 2u * 0xEDu + 1u <= CHK_LIMIT_12D8) ? 1 : -1];
typedef char chk_c2_ef_beyond[((VA_g_treasury & 0xFFFFu) + 2u * 0xEFu + 1u > CHK_LIMIT_12D8) ? 1 : -1];

/* Accessor expansion probe: each macro form expands once with a real global and member.  Never
 * called by the game; it exists so that the three language checks see every accessor form. */
int16_t civ_headers_probe(int16_t i, int16_t j, vptr_t p);
int16_t civ_headers_probe(int16_t i, int16_t j, vptr_t p)
{
    int16_t r = 0;
    G_WR(g_messageTimerId, G_RD(g_messageTimerId));
    G_WRX(g_treasury, i, G_RDX(g_treasury, i));
    G_WRX(g_civFonts, i, 0);
    G_WRX2(g_activeUnits, i, j, G_RDX2(g_activeUnits, i, j));
    GF_WR(g_cities, i, City, owner, GF_RD(g_cities, i, City, owner));
    GF_WR2(g_units, i, j, Unit, status, GF_RD2(g_units, i, j, Unit, status));
    GF_WRX(g_cities, i, City, tradeRoutes, j, GF_RDX(g_cities, i, City, tradeRoutes, j));
    F_WR(City, owner, p, F_RD(City, owner, p));
    F_WRX(City, tradeRoutes, p, i, F_RDX(City, tradeRoutes, p, i));
    F_WRO(City, owner, p, g_cities, F_RDO(City, owner, p, g_cities));
    r = (int16_t)(r + (int16_t)RD_ACC_T_I8(G_IX(g_cities, -1)));
    r = (int16_t)(r + (int16_t)RD_ACC_T_U8(F_AX(City, tradeRoutes, p, j)));
    /* floating-point forms (review finding m7): F32 read, F64 and F80 read/write */
    G_WR(g_hugeVal, G_RD(g_hugeVal) * G_RD(g_flt256));
    G_WR(g_ld1e32, G_RD(g_ld1e32));
    return r;
}
