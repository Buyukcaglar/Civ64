/*
 * pmap_state.c - PmapSrc, the read interface of the Windows rules over a state snapshot or over live
 * memory (pmap.h; extension M, claude/port/docs/verify/ext-d1-draft-D.md 7.2, RV2-6).  Portable C
 * (prompt 1).
 *
 * pmap_src_snap reads a PmapSnap (pmap_snap.c); pmap_src_live reads the emulation through w16q_*
 * and is used only inside the observer's guard, at a probe, where the core reads the same bytes (the
 * mirror checks of D 10, Mb2).  Out-of-range reads give 0 or a zero record and count map_bad_read
 * (O3 style), never a fault; px outside 320 x 200 gives 0 without a count, as GetScreenBufferPixel
 * 11E8:0DCF returns it (the key's neighbour scans read there at the poles and the map edges).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pmap_int.h"
#include "w16_obs.h"

#if CIV_OBSERVER

static const uint8_t g_zero[32] = {0};

/* ---- over a snapshot -------------------------------------------------------------------------- */
static const PmapSnap *snap_of(const PmapSrc *s)
{
    return (const PmapSnap *)s->ctx;
}

static uint8_t snap_px(const PmapSrc *s, int32_t x, int32_t y)
{
    if (x < 0 || x >= 320 || y < 0 || y >= 200) {
        return 0u;
    }
    return snap_of(s)->scr[y * 320 + x];
}

static uint8_t snap_vis(const PmapSrc *s, int32_t index)
{
    if (index < -1 || index > 4000) {
        pmap_g.n_bad_read++;
        return 0u;
    }
    return snap_of(s)->vis[index + 1];
}

static const uint8_t *snap_unit(const PmapSrc *s, int civ, int u)
{
    if (civ < 0 || civ > 7 || u < 0 || u > 127) {
        pmap_g.n_bad_read++;
        return g_zero;
    }
    return snap_of(s)->units + 12 * (128 * civ + u);
}

static const uint8_t *snap_city(const PmapSrc *s, int i)
{
    if (i < 0 || i > 127) {
        pmap_g.n_bad_read++;
        return g_zero;
    }
    return snap_of(s)->cities + 28 * i;
}

static const char *snap_name(const PmapSrc *s, int i)
{
    static char buf[33];
    if (i < 0 || i > 255) {
        pmap_g.n_bad_read++;
        return "";
    }
    memcpy(buf, snap_of(s)->names + 32 * i, 32);   /* a 32-byte name stays terminated */
    buf[32] = '\0';
    return buf;
}

void pmap_src_snap(PmapSrc *out, const PmapSnap *snap)
{
    memset(out, 0, sizeof *out);
    out->px = snap_px;
    out->vis = snap_vis;
    out->unit = snap_unit;
    out->city = snap_city;
    out->name = snap_name;
    out->human = snap->human;
    out->reveal = snap->reveal;
    out->draw_mode = snap->draw_mode;
    out->viewer_mask = snap->viewer_mask;
    out->seed = snap->seed;
    out->tbm = snap->tbm;
    out->dir_dx = snap->dir_dx;
    out->dir_dy = snap->dir_dy;
    out->unit_types = snap->unit_types;
    out->terrain_types = snap->terrain_types;
    out->gen = snap->gen;
    out->ctx = snap;
}

/* ---- over live memory (inside the guard) -------------------------------------------------------- */
#define VA_SCREEN_BUFFER 0x1420B394u       /* g_lpScreenBuffer (far pointer) */
#define VA_VISIBILITY 0x13E8000Au          /* g_tileVisibility */
#define VA_UNITS 0x142062FCu
#define VA_CITIES 0x142054FCu
#define VA_CITY_NAMES 0x12D804DAu
#define VA_HUMAN 0x12D84300u
#define VA_REVEAL 0x12D84302u
#define VA_DRAW_MODE 0x1330400Cu
#define VA_VIEWER_MASK 0x140800CCu
#define VA_MAP_SEED 0x13C00000u
#define VA_CITY_MAP_MODE 0x13300000u       /* g_cityScreenMapMode (the mirror checks' live reads) */
#define VA_TERRAIN_BY_COLOR 0x12D80000u
#define VA_DIR_DX 0x12C80000u
#define VA_DIR_DY 0x12D00000u
#define VA_UNIT_TYPES 0x14201A38u
#define VA_TERRAIN_TYPES 0x142017D4u

static struct {
    uint32_t screen;                        /* the far pointer read at pmap_src_live */
    int16_t tbm[256];
    int16_t dir_dx[9], dir_dy[9];
    uint8_t unit_types[28 * 22];
    uint8_t terrain_types[24 * 8];
    uint8_t rec[4][28];                     /* the last records read (a caller holds at most two) */
    int next;
} g_live;

static uint8_t live_rd8(vptr_t p)
{
    int ok = 1;
    uint8_t v = w16q_rd8(p, &ok);
    if (!ok) {
        pmap_g.n_bad_read++;
    }
    return v;
}

static uint8_t live_px(const PmapSrc *s, int32_t x, int32_t y)
{
    (void)s;
    if (x < 0 || x >= 320 || y < 0 || y >= 200 || g_live.screen == 0u) {
        return 0u;
    }
    /* the offset y*320+x is added to the pointer's offset word without a segment carry (11E8:0DF3) */
    return live_rd8((g_live.screen & 0xFFFF0000u) |
                    ((g_live.screen + (uint32_t)(y * 320 + x)) & 0xFFFFu));
}

static uint8_t live_vis(const PmapSrc *s, int32_t index)
{
    (void)s;
    if (index < -1 || index > 4000) {
        pmap_g.n_bad_read++;
        return 0u;
    }
    return live_rd8((vptr_t)(VA_VISIBILITY + (uint32_t)index));
}

static const uint8_t *live_rec(vptr_t p, uint32_t n)
{
    uint8_t *r = g_live.rec[g_live.next];
    g_live.next = (g_live.next + 1) % 4;
    if (w16q_read(p, r, n) < n) {
        pmap_g.n_bad_read++;
        memset(r, 0, n);
    }
    return r;
}

static const uint8_t *live_unit(const PmapSrc *s, int civ, int u)
{
    (void)s;
    if (civ < 0 || civ > 7 || u < 0 || u > 127) {
        pmap_g.n_bad_read++;
        return g_zero;
    }
    return live_rec(VA_UNITS + (vptr_t)(12 * (128 * civ + u)), 12u);
}

static const uint8_t *live_city(const PmapSrc *s, int i)
{
    (void)s;
    if (i < 0 || i > 127) {
        pmap_g.n_bad_read++;
        return g_zero;
    }
    return live_rec(VA_CITIES + (vptr_t)(28 * i), 28u);
}

static const char *live_name(const PmapSrc *s, int i)
{
    static char buf[33];
    (void)s;
    if (i < 0 || i > 255) {
        pmap_g.n_bad_read++;
        return "";
    }
    (void)w16q_strn(VA_CITY_NAMES + (vptr_t)(32 * i), buf, sizeof buf);
    return buf;
}

static void live_words(vptr_t p, int16_t *dst, int n)
{
    /* MODERN-40: the words in one look where every one of them reads without a note (w16q_span: one readable
     * selector, so p + 2i keeps p's selector, and no byte meets g_randSeed): the values w16q_rd16 gives, ok each,
     * n_bad_read unchanged.  pmap_src_live runs for every map square's drawing (the DOS shadow's and Modern's
     * provenance), about 4 % of a full-client 1:1 redraw in these 274 reads */
    const uint8_t *b = n > 0 ? w16q_span(p, (uint32_t)(2 * n)) : NULL;
    int i;
    if (b != NULL) {
        for (i = 0; i < n; i++) {
            dst[i] = (int16_t)(uint16_t)((uint16_t)b[2 * i] | ((uint16_t)b[2 * i + 1] << 8));
        }
        return;
    }
    for (i = 0; i < n; i++) {
        int ok = 1;
        dst[i] = (int16_t)w16q_rd16(p + (vptr_t)(2 * i), &ok);
        if (!ok) {
            pmap_g.n_bad_read++;
        }
    }
}

static int16_t lrd16(vptr_t p, int *ok)
{
    int k = 1;
    uint16_t v = w16q_rd16(p, &k);
    *ok = *ok && k;
    return (int16_t)v;
}

const PmapSrc *pmap_src_live(void)
{
    static PmapSrc src;
    int ok = 1;
    memset(&src, 0, sizeof src);
    g_live.screen = w16q_rd32(VA_SCREEN_BUFFER, &ok);
    if (!ok) {
        g_live.screen = 0u;
    }
    live_words(VA_TERRAIN_BY_COLOR, g_live.tbm, 256);
    live_words(VA_DIR_DX, g_live.dir_dx, 9);
    live_words(VA_DIR_DY, g_live.dir_dy, 9);
    if (w16q_read(VA_UNIT_TYPES, g_live.unit_types, sizeof g_live.unit_types) <
            sizeof g_live.unit_types ||
        w16q_read(VA_TERRAIN_TYPES, g_live.terrain_types, sizeof g_live.terrain_types) <
            sizeof g_live.terrain_types) {
        ok = 0;
    }
    src.px = live_px;
    src.vis = live_vis;
    src.unit = live_unit;
    src.city = live_city;
    src.name = live_name;
    src.human = lrd16(VA_HUMAN, &ok);
    src.reveal = lrd16(VA_REVEAL, &ok);
    src.draw_mode = lrd16(VA_DRAW_MODE, &ok);
    src.viewer_mask = lrd16(VA_VIEWER_MASK, &ok);
    src.seed = lrd16(VA_MAP_SEED, &ok);
    src.city_mode = lrd16(VA_CITY_MAP_MODE, &ok);
    src.tbm = g_live.tbm;
    src.dir_dx = g_live.dir_dx;
    src.dir_dy = g_live.dir_dy;
    src.unit_types = g_live.unit_types;
    src.terrain_types = g_live.terrain_types;
    src.ctx = &g_live;
    if (!ok) {
        pmap_g.n_bad_read++;
    }
    return &src;
}

/* MODERN-21: the terrain colour bytes of the live map, out[x * 50 + y] (pmap_src_live read the screen pointer before):
 * row y's 80 bytes at offset y*320 as live_px adds it (no segment carry); 1, or 0 when a row was unreadable (zero) */
int pmap_live_map(uint8_t out[4000])
{
    uint8_t row[80];
    int ok = g_live.screen != 0u;
    int x;
    int y;
    for (y = 0; y < 50; y++) {
        uint32_t off = (g_live.screen + (uint32_t)(y * 320)) & 0xFFFFu;
        if (!ok) {
            memset(row, 0, sizeof row);
        } else if (off + 80u <= 0x10000u) {
            if (w16q_read((g_live.screen & 0xFFFF0000u) | off, row, 80u) < 80u) {
                pmap_g.n_bad_read++;
                memset(row, 0, sizeof row);
                ok = 0;
            }
        } else {
            for (x = 0; x < 80; x++) {
                row[x] = live_rd8((g_live.screen & 0xFFFF0000u) | ((off + (uint32_t)x) & 0xFFFFu));
            }
        }
        for (x = 0; x < 80; x++) {
            out[x * 50 + y] = row[x];
        }
    }
    return ok;
}

#else
typedef int pmap_state_unused_t;               /* CIV_OBSERVER 0: no snapshot (pmap_zoom.c) */
#endif /* CIV_OBSERVER */
