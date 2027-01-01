/*
 * pmap_snap.c - the state snapshot of the map layer's ring and its triggers (pmap.h; extension M,
 * claude/port/docs/verify/ext-d1-draft-D.md 7.1).  Portable C (prompt 1).
 *
 * The ring is drawn from game state "after each completed core redraw, each unit move and each
 * turn" (prompt 5.8), never from the live state at an arbitrary poll, which can be the middle of a
 * move.  At each trigger (the probes of 7.1, dispatched by pmap_on_probe in pmap_inview.c) the state
 * the Windows rules read is copied with w16q_read into one presentation-owned PmapSnap and its gen
 * increments; the ring (pmap_world.c) is a pure function of the latest snapshot.  The copy is made
 * at every trigger in every run, whatever the level (7.1 "Choice"), so a zoom at time t never sees a
 * snapshot from another time.
 *
 *   DrawTilesToPort 1208:1866 X (port &g_mapOffscreenPort, g_cityScreenMapMode 0)  snapshot and view
 *   RedrawMapRect 1208:1534 X (window &g_mapWindowPort)                            snapshot and view
 *   UpdateUnitSightAndContacts 11C0:0395 X, DeleteUnit 11C0:16A4 X                 snapshot
 *   ProcessGameTurn 1088:0000 E, BlinkActiveUnitUntilInput 11C0:0EC2 E             snapshot
 *
 * The rule tables (g_terrainByMapColor, g_dirDX/DY, g_unitTypes, g_terrainTypes) are copied with the
 * state (a load changes the unit types).  g_randomSeed 13C0:0000 is the map's special-resource and
 * hut seed, not the generator's state g_randSeed (1420:4EE0), which is never read.
 *
 * Open D4 (7.1 "Cost"): the triggers per turn (UpdateUnitSightAndContacts calls between two
 * ProcessGameTurn entries) and the host time of the copies are counted for pmap_diag.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "host.h"
#include "pmap_int.h"
#include "w16_obs.h"

#if CIV_OBSERVER

#define VA_SCREEN_BUFFER 0x1420B394u       /* g_lpScreenBuffer (far pointer) */
#define VA_VISIBILITY 0x13E80009u          /* g_tileVisibility 13E8:000A, one byte before */
#define VA_UNITS 0x142062FCu               /* g_units */
#define VA_CITIES 0x142054FCu              /* g_cities */
#define VA_CITY_NAMES 0x12D804DAu          /* g_cityNames */
#define VA_HUMAN 0x12D84300u               /* g_humanPlayer */
#define VA_REVEAL 0x12D84302u              /* g_revealAll */
#define VA_DRAW_MODE 0x1330400Cu           /* g_mapDrawMode */
#define VA_VIEWER_MASK 0x140800CCu         /* g_mapViewerCivMask */
#define VA_MAP_SEED 0x13C00000u            /* g_randomSeed (the map seed) */
#define VA_TERRAIN_BY_COLOR 0x12D80000u    /* g_terrainByMapColor */
#define VA_DIR_DX 0x12C80000u              /* g_dirDX */
#define VA_DIR_DY 0x12D00000u              /* g_dirDY */
#define VA_UNIT_TYPES 0x14201A38u          /* g_unitTypes */
#define VA_TERRAIN_TYPES 0x142017D4u       /* g_terrainTypes */

static PmapSnap g_snap;

/* the host's wall clock in microseconds for the cost record only (Open D4; the headless host's
 * host_now_us is virtual time, which a copy does not advance) */
uint64_t pmap_wall_us(void)
{
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) {
        return 0u;
    }
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

/* n bytes at p into dst, 1 when all were read (the rest zero) */
static int rd(vptr_t p, void *dst, uint32_t n)
{
    uint32_t k = w16q_read(p, dst, n);
    if (k < n) {
        memset((uint8_t *)dst + k, 0, (size_t)(n - k));
        return 0;
    }
    return 1;
}

static int16_t rd16(vptr_t p, int *ok)
{
    int k = 1;
    uint16_t v = w16q_rd16(p, &k);
    *ok = *ok && k;
    return (int16_t)v;
}

/* 16-bit words at p, little-endian, into n int16 */
static int rd_words(vptr_t p, int16_t *dst, int n)
{
    uint8_t b[512];
    int ok = rd(p, b, (uint32_t)(2 * n));
    int i;
    for (i = 0; i < n; i++) {
        dst[i] = (int16_t)(uint16_t)(b[2 * i] | (b[2 * i + 1] << 8));
    }
    return ok;
}

void pmap_snap_take(int why)
{
    PmapState *g = &pmap_g;
    PmapSnap *s = &g_snap;
    uint64_t t0 = pmap_wall_us();
    uint64_t dt;
    int ok = 1;
    uint32_t far_ptr = w16q_rd32(VA_SCREEN_BUFFER, &ok);
    if (!ok || far_ptr == 0u || !rd((vptr_t)far_ptr, s->scr, sizeof s->scr)) {
        g->n_bad_read++;                        /* that part zero (D 18) */
        if (!ok || far_ptr == 0u) {
            memset(s->scr, 0, sizeof s->scr);
        }
        ok = 1;
    }
    if (!rd(VA_VISIBILITY, s->vis, sizeof s->vis) || !rd(VA_UNITS, s->units, sizeof s->units) ||
        !rd(VA_CITIES, s->cities, sizeof s->cities) ||
        !rd(VA_CITY_NAMES, s->names, sizeof s->names) ||
        !rd_words(VA_TERRAIN_BY_COLOR, s->tbm, 256) || !rd_words(VA_DIR_DX, s->dir_dx, 9) ||
        !rd_words(VA_DIR_DY, s->dir_dy, 9) || !rd(VA_UNIT_TYPES, s->unit_types, sizeof s->unit_types) ||
        !rd(VA_TERRAIN_TYPES, s->terrain_types, sizeof s->terrain_types)) {
        g->n_bad_read++;
    }
    s->human = rd16(VA_HUMAN, &ok);
    s->reveal = rd16(VA_REVEAL, &ok);
    s->draw_mode = rd16(VA_DRAW_MODE, &ok);
    s->viewer_mask = rd16(VA_VIEWER_MASK, &ok);
    s->seed = rd16(VA_MAP_SEED, &ok);
    if (!ok) {
        g->n_bad_read++;
    }
    s->gen++;
    if (s->gen == 0u) {
        s->gen = 1u;                            /* 0 means "none yet" */
    }
    g->n_snaps++;
    dt = pmap_wall_us() - t0;
    g->snap_us += dt;
    /* Open D4: the copies of one turn, from one ProcessGameTurn entry to the next */
    if (why == PMAP_TRIG_TURN) {
        if (g->sight_turn > g->sight_turn_max) {
            g->sight_turn_max = g->sight_turn;
        }
        if (g->snap_turn > g->snap_turn_max) {
            g->snap_turn_max = g->snap_turn;
        }
        if (g->snap_turn_us > g->snap_turn_max_us) {
            g->snap_turn_max_us = g->snap_turn_us;
        }
        g->sight_turn = 0u;
        g->snap_turn = 0u;
        g->snap_turn_us = 0u;
        g->n_turns++;
    } else if (why == PMAP_TRIG_SIGHT) {
        g->sight_turn++;
    }
    g->snap_turn++;
    g->snap_turn_us += dt;
}

void pmap_snap_reset(void)
{
    memset(&g_snap, 0, sizeof g_snap);
}

const PmapSnap *pmap_snap_latest(void)
{
    return &g_snap;
}

const PmapSrc *pmap_src_current(void)
{
    static PmapSrc src;
    pmap_src_snap(&src, &g_snap);
    return &src;
}

#else
typedef int pmap_snap_unused_t;                /* CIV_OBSERVER 0: no snapshot (pmap_zoom.c) */
#endif /* CIV_OBSERVER */
