/* pdos_rc.c - the machine the recompiled DOS routines run on (pdos_rc.h).  civ64's own code. */
#include "pdos_rc.h"

#include <string.h>

static uint8_t rc_mem[0x110000];

void pdos_rc_cpu(DosCpu *c, const DosCpu *outer, DosHook hook, void *ctx)
{
    memset(c, 0, sizeof *c);
    c->mem = rc_mem;
    c->hook = hook;
    c->ctx = ctx;
    c->ds = PDOS_RC_DS;
    c->es = PDOS_RC_DS;
    c->ss = PDOS_RC_SS;
    c->sp = (uint16_t)(outer != NULL && outer->ss == PDOS_RC_SS ? outer->sp - 0x40u : PDOS_RC_SP);
}
