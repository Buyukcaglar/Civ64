/*
 * pdos_own.h - for a glue file whose recompiled routines have a machine of their own (recomp/dosc.h): its hooks call
 * drawing functions that run recompiled routines on the shared one (pdos_rc.h).  The memory is made at the first use;
 * nothing of it is kept between two calls of the glue.  civ64's own code.
 */
#ifndef CIV_PDOS_OWN_H
#define CIV_PDOS_OWN_H
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "pdos_rc.h"

#define OWN_BP 0xF000u                  /* the frame of a routine that is entered behind its beginning */
#define OWN_LOW 0x0200u                 /* the room for its locals */
#define OWN_OVL 0x2374u                 /* editions16.py: the segment of a DOS overlay, and of a PC-98 one */
#define OWN_OVL98 0x1E00u

/* a cpu on the memory *mem with the data segment ds (cleared with the frame when `clear` is set) */
static inline void own_cpu(DosCpu *c, uint8_t **mem, uint16_t ds, int clear, DosHook hook, void *ctx)
{
    if (*mem == NULL) {
        *mem = (uint8_t *)calloc(1u, DOSC_MEM);     /* to the program's end: not one of the host's allocations, which */
        if (*mem == NULL) {                         /* are all given back */
            *mem = (uint8_t *)host_alloc(DOSC_MEM); /* (ends the program) */
        }
    }
    memset(c, 0, sizeof *c);
    c->mem = *mem;
    c->hook = hook;
    c->ctx = ctx;
    c->ds = c->es = ds;
    c->ss = PDOS_RC_SS;
    c->bp = OWN_BP;
    c->sp = OWN_BP - OWN_LOW;
    if (clear) {
        memset(c->mem + (size_t)ds * 16u, 0, 0x10000u);
        memset(c->mem + (size_t)PDOS_RC_SS * 16u + OWN_BP - OWN_LOW, 0, OWN_LOW + 0x40u);
    }
}

/* a run from seg:off: inside a frame at OWN_BP, or (with dosc_enter done by the caller) from a routine's beginning */
static inline int own_at(DosCpu *c, int (*prog)(DosCpu *), uint16_t seg, uint16_t off)
{
    c->cs = seg;
    c->ip = off;
    return prog(c);
}

/* in a hook of a far call: the routine called is run by prog, on the same stack; the hook then returns 0 */
static inline int own_sub(DosCpu *c, int (*prog)(DosCpu *), uint32_t v)
{
    uint16_t cs = c->cs;
    uint16_t ip = c->ip;
    int k;
    dosc_w16(c, c->ss, c->sp, DOSC_END_IP);
    dosc_w16(c, c->ss, (uint16_t)(c->sp + 2u), DOSC_END_CS);
    k = own_at(c, prog, (uint16_t)(v >> 16), (uint16_t)v);
    c->cs = cs;
    c->ip = ip;
    return k == DOSC_DONE ? 0 : DOSC_WAIT;
}

static inline void own_put(DosCpu *c, unsigned off, const void *src, size_t n)
{
    memcpy(c->mem + (size_t)c->ds * 16u + (off & 0xFFFFu), src, n);
}
static inline uint8_t *own_ds(const DosCpu *c, unsigned off)
{
    return c->mem + (size_t)c->ds * 16u + (off & 0xFFFFu);
}
/* words of the data segment and of the frame */
static inline void own_w(DosCpu *c, unsigned off, int v)
{
    dosc_w16(c, c->ds, (uint16_t)off, (uint16_t)((unsigned)v & 0xFFFFu));
}
static inline int own_r(const DosCpu *c, unsigned off)
{
    return (int16_t)dosc_r16(c, c->ds, (uint16_t)off);
}
static inline void own_fw(DosCpu *c, int off, int v)
{
    dosc_w16(c, c->ss, (uint16_t)((int)OWN_BP + off), (uint16_t)((unsigned)v & 0xFFFFu));
}
static inline int own_fr(const DosCpu *c, int off)
{
    return (int16_t)dosc_r16(c, c->ss, (uint16_t)((int)OWN_BP + off));
}
/* argument i of a far call in its hook, signed */
static inline int16_t own_arg(const DosCpu *c, unsigned i)
{
    return (int16_t)dosc_arg(c, DOSC_FAR, i);
}
#endif
