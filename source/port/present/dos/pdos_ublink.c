/*
 * pdos_ublink.c - the DOS blink's own clock (extension DBL; pdos_ublink.h, docs/ext-DBL-record.md).  Portable C.
 */
#include <stdint.h>
#include <string.h>

#include "pdos_ublink.h"

#define CYCLE (2u * PDOS_UB_PHASE_FRAMES)

static PdosUb g_ub;

int pdos_ub_phase_at(const PdosGrid *g, uint64_t t_us)
{
    return pdos_frames_done(g, t_us) % CYCLE < PDOS_UB_PHASE_FRAMES ? PDOS_UB_A : PDOS_UB_B;
}

uint64_t pdos_ub_next(const PdosGrid *g, uint64_t t_us)
{
    uint32_t f;
    uint32_t p;
    if (t_us < g->t0_us) {
        return g->t0_us;
    }
    f = pdos_frames_done(g, t_us);
    p = f % CYCLE;
    return pdos_frame_us(g, f + (p < PDOS_UB_PHASE_FRAMES ? PDOS_UB_PHASE_FRAMES - p : CYCLE - p));
}

void pdos_ub_reset(void)
{
    uint32_t gen = g_ub.gen;
    memset(&g_ub, 0, sizeof g_ub);
    g_ub.gen = gen + 1u;
}

void pdos_ub_start(int civ, int unit, int x, int y, uint64_t t_us)
{
    g_ub.active = 1u;
    g_ub.held = 0u;
    g_ub.civ = (int16_t)civ;
    g_ub.unit = (int16_t)unit;
    g_ub.x = (int16_t)x;
    g_ub.y = (int16_t)y;
    g_ub.grid.t0_us = t_us;
    g_ub.phase = PDOS_UB_A;            /* R:0866:0B75: the loop starts with phase A */
    g_ub.gen++;
}

void pdos_ub_stop(void)
{
    if (g_ub.active) {
        g_ub.active = 0u;
        g_ub.held = 0u;
        g_ub.phase = PDOS_UB_NONE;
        g_ub.gen++;
    }
}

int pdos_ub_update(uint64_t t_us, int held)
{
    int ph;
    if (!g_ub.active) {
        return 0;
    }
    if (held) {
        g_ub.held = 1u;
        ph = PDOS_UB_B;                /* the DOS loop ended with phase B before any menu */
    } else {
        if (g_ub.held) {
            g_ub.held = 0u;
            g_ub.grid.t0_us = t_us;    /* the DOS main loop's next call: phase A again */
        }
        ph = pdos_ub_phase_at(&g_ub.grid, t_us);
    }
    if (ph == g_ub.phase) {
        return 0;
    }
    g_ub.phase = (uint8_t)ph;
    g_ub.gen++;
    return 1;
}

const PdosUb *pdos_ub(void)
{
    return &g_ub;
}
