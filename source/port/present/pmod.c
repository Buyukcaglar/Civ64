/*
 * pmod.c - Modern's host API (pmod.h "host API"): the switch, the pack's lifetime and the animation's tick.  The
 * pack is pmod_pack.c's, the compositor pmod_comp.c's, the probes pmod_probe.c's.  Portable C.
 *
 * Nothing here runs per frame while Modern is off: present.c's layer() and present_tick_at test
 * present_modern_active() (one branch) before calling the compositor.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pmod.h"
#include "pmod_int.h"
#include "prov.h"

static int g_prepared;
static int g_on;
static const char *g_reason = "no pack";

int present_modern_prepare(void)
{
#if CIV_OBSERVER
    if (!g_prepared) {
        w16q_prov_enable(1);                  /* design 3 "Enabling": before the core draws */
        g_prepared = 1;
    }
    return 0;
#else
    return -1;                                /* no observer: no probes, no planes */
#endif
}

int pmod_prepared(void)
{
    return g_prepared && w16q_prov_on();
}

int present_modern_set_pack(const char *path)
{
    pmod_pack_close();
    if (path == NULL) {
        g_reason = "no pack";
        return 0;
    }
    if (pmod_pack_open(path, &g_reason) != 0) {
        return -1;
    }
    g_reason = g_prepared ? "" : "the provenance was off when the game started (restart with the pack)";
    return 0;
}

const char *present_modern_reason(void)
{
    if (pmod_pack_loaded() && !pmod_prepared()) {
        return "the provenance was off when the game started (restart with the pack)";
    }
    return g_reason;
}

void present_modern_enable(int on)
{
    if ((on != 0) != g_on) {
        g_on = on != 0;
        pmod_comp_invalidate();               /* the next present draws the whole view again */
    }
}

int present_modern_enabled(void)
{
    return g_on;
}

int present_modern_active(void)
{
    return g_on && pmod_pack_loaded() && pmod_prepared();
}

int present_modern_ready(void)
{
    return pmod_pack_loaded() && pmod_prepared();
}

void present_modern_tick(uint64_t host_us)
{
    if (present_modern_active()) {
        pmod_set_time(host_us);
    }
}

void present_modern_set_cache_budget(uint64_t bytes)
{
    pmod_cache_budget(bytes);
}
