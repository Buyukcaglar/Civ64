/*
 * pamiga_med_none.c - present/pamiga_med.c of a build made without a copy of the Amiga edition: the functions of
 * pamiga_med.h with no player behind them.  No module passes the check, so the Amiga sound source does not open and the
 * Options dialog shows its files as not loaded.  To have it, give your copy to the build (BUILDING.md;
 * recomp/editions68k.py --amiga).  Portable C.
 */
#include "pamiga_med.h"

#include <string.h>

int pamiga_med_check(const uint8_t *mod, uint32_t size)
{
    (void)mod;
    (void)size;
    return -1;
}

void pamiga_med_init(PamigaMed *m)
{
    memset(m, 0, sizeof *m);
    pamiga_paula_reset(&m->paula, NULL, 0u);
}

void pamiga_med_play(PamigaMed *m, const uint8_t *mod, uint32_t size)
{
    (void)m;
    (void)mod;
    (void)size;
}

void pamiga_med_stop(PamigaMed *m)
{
    (void)m;
}

void pamiga_med_interrupt(PamigaMed *m)
{
    (void)m;
}

uint32_t pamiga_med_period(const PamigaMed *m)
{
    (void)m;
    return 0u;
}
