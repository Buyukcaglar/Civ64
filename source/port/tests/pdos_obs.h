/*
 * pdos_obs.h - synthetic observer events and probes for the area-B tests of extension D4a
 * (test_pdos_shadow.c, _profile.c, _compose.c, _cursor.c).  The tests compile under CIV_OBSERVER 1
 * and 0: the probe table OBS_PROBES[] exists only with the observer, so the call-site row of a
 * synthetic probe is resolved there and is -1 without (the scene and shadow engines then compare the
 * full return address, which every probe carries).
 */
#ifndef PDOS_OBS_H
#define PDOS_OBS_H

#include <string.h>

#include "../present/observe.h"

static inline ObsProbe pdos_mkprobe(uint16_t id, int phase, uint32_t ra, uint64_t t_us)
{
    ObsProbe p;
    memset(&p, 0, sizeof p);
    p.id = id;
    p.phase = (uint8_t)phase;
    p.far_ret = 1u;
    p.ra = ra;
    p.site = -1;
    p.t_us = t_us;
#if CIV_OBSERVER
    p.addr = OBS_PROBES[id].addr;
    p.site = (int16_t)obs_callsite(p.addr, ra);
#endif
    return p;
}

static inline ObsEvent pdos_mkevent(uint16_t type, uint16_t hwnd, uint64_t t_us)
{
    ObsEvent e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.hwnd = hwnd;
    e.t_us = t_us;
    return e;
}

#endif /* PDOS_OBS_H */
