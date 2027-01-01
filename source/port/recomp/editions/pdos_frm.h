/*
 * pdos_frm.h - what the glue of the city view, the spaceship and its arrival share: each file that includes this has a
 * machine of its own, since the drawing its hooks call may run recompiled routines on the shared one (pdos_rc.h).  A run
 * enters a routine of the program at any address with the words of its frame and of its DGROUP filled by the glue, and
 * ends at the next address the specification names as a probe; nothing but those words is kept between two runs.
 * civ64's own code; it holds nothing of any program.
 */
#ifndef CIV_PDOS_FRM_H
#define CIV_PDOS_FRM_H
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "pdos_rc.h"

#define FRM_DS PDOS_RC_DS               /* DGROUP, the stack's segment too */
#define FRM_OVL 0x2374u                 /* editions16.py: the segment of a DOS overlay, and of a PC-98 one */
#define FRM_OVL98 0x1E00u
#define FRM_BP 0xFE00u                  /* the entered routine's bp */
#define FRM_PORTS 0xF000u               /* the drawing ports' records: the screen's, then those of pages 1..3 */
#define FRM_PORT(i) ((uint16_t)(FRM_PORTS + 0x20u * (unsigned)(i)))

static uint8_t *g_frm;                  /* the machine's megabyte, taken at the first run */

/* the address of a DGROUP byte */
static inline uint8_t *frm_at(uint32_t off)
{
    return g_frm + FRM_DS * 16u + (off & 0xFFFFu);
}
static inline void frm_w(uint32_t off, int v)
{
    frm_at(off)[0] = (uint8_t)v;
    frm_at(off + 1u)[0] = (uint8_t)((unsigned)v >> 8);
}
static inline int16_t frm_r(uint32_t off)
{
    return (int16_t)(uint16_t)(frm_at(off)[0] | (frm_at(off + 1u)[0] << 8));
}
/* the entered routine's locals and arguments: [bp + off] */
static inline uint8_t *frm_f(int off)
{
    return frm_at((uint32_t)((int)FRM_BP + off));
}
static inline void frm_fw(int off, int v)
{
    frm_w((uint32_t)((int)FRM_BP + off), v);
}
static inline int16_t frm_fr(int off)
{
    return frm_r((uint32_t)((int)FRM_BP + off));
}

/* a run is made ready: DGROUP cleared but for the ports, which draw on the pages 0..3 */
static inline void frm_begin(DosCpu *c, DosHook hook, void *ctx)
{
    int i;
    if (g_frm == NULL) {
        g_frm = (uint8_t *)calloc(1u, DOSC_MEM);    /* to the program's end: not one of the host's allocations, which */
        if (g_frm == NULL) {                        /* are all given back */
            g_frm = (uint8_t *)host_alloc(DOSC_MEM);    /* (ends the program) */
        }
    }
    memset(c, 0, sizeof *c);
    c->mem = g_frm;
    c->hook = hook;
    c->ctx = ctx;
    c->ds = c->es = c->ss = (uint16_t)FRM_DS;
    c->bp = (uint16_t)FRM_BP;
    memset(frm_at(0u), 0, 0x10000u);
    for (i = 0; i < 4; i++) {
        frm_w(FRM_PORT(i), i);
    }
    frm_fw(2, (int)DOSC_END_IP);
    frm_fw(4, (int)DOSC_END_CS);
}

/* the routine from seg:ip with its frame of `locals` bytes (and two saved registers) below bp */
static inline int frm_run(DosCpu *c, int (*prog)(DosCpu *), uint16_t seg, uint16_t ip, unsigned locals)
{
    c->sp = (uint16_t)(FRM_BP - locals - 8u);
    c->cs = seg;
    c->ip = ip;
    return prog(c);
}

/* a whole routine with n argument words */
static inline int frm_call(DosCpu *c, int (*prog)(DosCpu *), uint16_t seg, uint16_t ip, int far_, const int *arg, int n)
{
    c->sp = (uint16_t)FRM_BP;
    while (n-- > 0) {
        dosc_push(c, (uint16_t)arg[n]);
    }
    dosc_enter(c, seg, ip, far_);
    return prog(c);
}
#endif
