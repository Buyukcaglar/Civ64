/*
 * observe.c - the observer's dispatch (see observe.h; extension prompt 5.2 O1, O2, O6;
 * claude/port/docs/verify/ext-d1-draft-A.md 3.1, 4).  Portable C.
 *
 * obs_event and obs_probe are called by w16 (w16_obs.c) inside the guard; they give each event and
 * probe hit to the registered listeners in registration order and count them for the harness's
 * observer-probes.log.  The tables OBS_PROBES[] and OBS_CALLSITES[] are generated (obs_tables.c,
 * gen/obs_tables.py).  Nothing here reaches w16 except through w16q_* (O3).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "present.h"
#include "pspeed.h"                           /* MODERN-44: obs_verify_flush */
#include "w16_obs.h"

#if CIV_OBSERVER

static ObsListener g_listen[OBS_LISTENERS_MAX];
static int g_nlisten;
static uint64_t g_hits[OBS_NPROBES][2];
static uint64_t g_events[OBS_EVENT_TYPES];

int obs_init(void)
{
    static uint32_t addr[OBS_NPROBES];
    static uint8_t phases[OBS_NPROBES];
    uint32_t i;
    memset(g_listen, 0, sizeof g_listen);
    g_nlisten = 0;
    memset(g_hits, 0, sizeof g_hits);
    memset(g_events, 0, sizeof g_events);
    for (i = 0u; i < (uint32_t)OBS_NPROBES; i++) {
        addr[i] = OBS_PROBES[i].addr;
        phases[i] = OBS_PROBES[i].phases;
    }
    if (present_profiles_init() != 0) {      /* the run's profiles listen from now on (8.2) */
        return -1;
    }
    return w16q_obs_start(addr, phases, (uint32_t)OBS_NPROBES);
}

int obs_listen(const ObsListener *l)
{
    if (g_nlisten >= OBS_LISTENERS_MAX) {
        return -1;
    }
    g_listen[g_nlisten++] = *l;
    return 0;
}

void obs_event(const ObsEvent *e)
{
    int i;
    if (e->type < OBS_EVENT_TYPES) {
        g_events[e->type]++;
    }
    for (i = 0; i < g_nlisten; i++) {
        if (g_listen[i].on_event != NULL) {
            g_listen[i].on_event(g_listen[i].ctx, e);
        }
    }
}

void obs_probe(ObsProbe *p)
{
    int i;
    p->site = (int16_t)obs_callsite(p->addr, p->ra);
    if (p->id < (uint16_t)OBS_NPROBES) {
        g_hits[p->id][p->phase == OBS_EXIT ? 1 : 0]++;
    }
    for (i = 0; i < g_nlisten; i++) {
        if (g_listen[i].on_probe != NULL) {
            g_listen[i].on_probe(g_listen[i].ctx, p);
        }
    }
}

void obs_tick(void)
{
    static uint32_t ticks;
    present_tick();                           /* the presentation tick (draft A 7.2) */
    if (present_verify_on && (++ticks >= OBS_VFY_TICKS || obs_verify_due())) {
        ticks = 0u;                           /* MODERN-44: the verify comparisons, about once a second */
        obs_verify_flush();
    }
}

void obs_probe_hits(uint16_t id, uint64_t *enter, uint64_t *exit)
{
    *enter = id < (uint16_t)OBS_NPROBES ? g_hits[id][0] : 0u;
    *exit = id < (uint16_t)OBS_NPROBES ? g_hits[id][1] : 0u;
}

uint64_t obs_event_count(uint16_t type)
{
    return type < OBS_EVENT_TYPES ? g_events[type] : 0u;
}

int obs_callsite_in(const ObsCallsiteRow *rows, int n, uint32_t callee, uint32_t ra)
{
    int lo = 0;
    int hi = n;
    int i;
    while (lo < hi) {                         /* the first row of the callee */
        int mid = (lo + hi) / 2;
        if (rows[mid].callee < callee) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (i = lo; i < n && rows[i].callee == callee; i++) {
        const ObsCallsiteRow *r = &rows[i];
        if (r->far_ret ? ra == r->ra : (ra & 0xFFFFu) == (r->ra & 0xFFFFu)) {
            return i;
        }
    }
    return -1;
}

int obs_callsite(uint32_t callee, uint32_t ra)
{
    return obs_callsite_in(OBS_CALLSITES, OBS_NCALLSITES, callee, ra);
}

uint8_t obs_probe_phases(uint32_t addr)
{
    int lo = 0;
    int hi = OBS_NPROBES;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (OBS_PROBES[mid].addr < addr) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return (lo < OBS_NPROBES && OBS_PROBES[lo].addr == addr) ? OBS_PROBES[lo].phases : 0u;
}

#else
typedef int obs_unused_t; /* CIV_OBSERVER 0: nothing (ext-d1-draft-A.md 9) */
#endif

/* ---- MODERN-44: the verify comparisons (observe.h; with the observer compiled in or out) ---------------------- */
static uint64_t g_vfy_n[OBS_VFY_KINDS][2];        /* since obs_verify_reset: comparisons, disagreements */
static uint64_t g_vfy_line[OBS_VFY_KINDS][2];     /* the same at the last X line */
static int g_vfy_due;                              /* a disagreement since the last line: the next tick writes */

void obs_verify_note(int kind, int differs)
{
    if (kind <= 0 || kind >= OBS_VFY_KINDS) {
        return;
    }
    g_vfy_n[kind][0]++;
    if (differs) {
        g_vfy_n[kind][1]++;
        g_vfy_due = 1;
    }
}

int obs_verify_due(void)
{
    return g_vfy_due;
}

void obs_verify_counts(int kind, uint64_t *compared, uint64_t *differed)
{
    int ok = kind > 0 && kind < OBS_VFY_KINDS;
    *compared = ok ? g_vfy_n[kind][0] : 0u;
    *differed = ok ? g_vfy_n[kind][1] : 0u;
}

static int32_t vfy_i32(uint64_t v)
{
    return v > 0x7FFFFFFFu ? 0x7FFFFFFF : (int32_t)v;
}

void obs_verify_flush(void)
{
    uint64_t n[OBS_VFY_KINDS][2];
    uint64_t cmp = 0u, dif = 0u;
    int k, first = 0;
    g_vfy_due = 0;
    for (k = 1; k < OBS_VFY_KINDS; k++) {
        n[k][0] = g_vfy_n[k][0] - g_vfy_line[k][0];
        n[k][1] = g_vfy_n[k][1] - g_vfy_line[k][1];
        cmp += n[k][0];
        dif += n[k][1];
        if (first == 0 && n[k][1] != 0u) {
            first = k;
        }
        g_vfy_line[k][0] = g_vfy_n[k][0];
        g_vfy_line[k][1] = g_vfy_n[k][1];
    }
    if (cmp != 0u) {
        pspeed_verify(dif, cmp, vfy_i32(n[1][0]), vfy_i32(n[2][0]), vfy_i32(n[3][0]), 0, first,
                      first != 0 ? vfy_i32(n[first][1]) : 0, 11);
    }
}

void obs_verify_reset(void)
{
    memset(g_vfy_n, 0, sizeof g_vfy_n);
    memset(g_vfy_line, 0, sizeof g_vfy_line);
    g_vfy_due = 0;
}
