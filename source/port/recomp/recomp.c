/*
 * recomp.c - the far call through a pointer of the recompiled game core (recomp.h).  The program makes
 * such calls to a movie's frame callback, a list dialog's selection callback, the callbacks over a stack of
 * units, qsort's comparison and void() functions; all are far cdecl.
 */
#include "recomp.h"

#define A16(k) mem_rd16(SS_PTR(cpu.sp + (k)))
#define A32(k) mem_rd32(SS_PTR(cpu.sp + (k)))

void rc_call_far(uint32_t to, uint32_t ra)
{
    const DispEntry *e = disp_find(to);
    switch (e != NULL ? e->cls : (uint16_t)DC_VOIDFN) {
    case DC_MOVIECALLBACK:
        disp_call_MOVIECALLBACK(to, ra, A32(0u), vm_s32(A32(4u)), A32(8u));
        break;
    case DC_LISTSELECT:
        disp_call_LISTSELECT(to, ra, A32(0u), vm_s16(A16(4u)), A32(6u));
        break;
    case DC_UNITCALLBACK:
        disp_call_UNITCALLBACK(to, ra, vm_s16(A16(0u)), vm_s16(A16(2u)));
        break;
    case DC_QSORTCMP:
        cpu.ax = (uint16_t)disp_call_QSORTCMP(to, ra, A32(0u), A32(4u));
        break;
    default:
        disp_call_VOIDFN(to, ra);   /* faults unless `to` is a void() function */
        break;
    }
}
