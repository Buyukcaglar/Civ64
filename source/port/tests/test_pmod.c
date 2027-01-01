/*
 * test_pmod.c - Modern (present/pmod*.c, res/json.c, res/zipf.c, res/png.c's RGBA reader and writer; MODERN-02b,
 * MODERN-03a/b, docs/modern-provenance-design.md, docs/modern-pack-format.md).  Hand-written vectors:
 * - the replays against the core: CompositeTileToBuffer 11A8:13C0 run by the translated core on tiles of distinct
 *   bytes and pmod_replay_composite's simulation give the same destination bytes, unscaled (the word copy, the keyed
 *   rows, the even-row pad) and scaled by the DDA at 3/4, 1/2, 6/32, 1/1, 2/3 and 5/8, keys 0xFF, a pixel's value and
 *   0 (the first pixel's);
 * - the probes end to end (observer on, planes on): after CompositeTileToBuffer, DrawTileToPortPixels 11A8:15CE
 *   (inside, clipped at every edge, negative origins, a port offset, scaled) and OverlayTile 11A8:076F (whole tile
 *   and offset), every destination byte the core wrote carries PIC(source x, y) of the source byte equal to it, and
 *   every byte it did not write keeps its word; ReplaceTileColor 11A8:022F makes its unclaimed recoloured pixels
 *   MATERIAL and leaves claimed ones alone (correction 10.14);
 * - P0: the same draws with the planes off and on give the same bytes (SHA-256) and the same virtual clock, and with
 *   the planes off the probes fill no table;
 * - JSON: values, escapes, surrogates, repeated keys, the byte order mark; refusals; the depth limit;
 * - PNG: png_encode -> png_decode_rgba, and hand-built PNGs of every colour type and depth class (palette 2-bit with
 *   tRNS, grey 1-bit, grey 16-bit with tRNS, grey+alpha, RGB 16-bit, RGBA, Adam7) through every filter type;
 * - ZIP (zipf): stored and fixed-Huffman deflate entries, '\' names, case-insensitive lookup, a ZIP64 archive of
 *   70000 entries (the ZIP64 end record, the 0x0001 extra field), a wrong CRC, an unknown method, not a ZIP;
 * - the pack: a folder and a ZIP (the manifest in a sub-folder) of the synthetic test pack: every section counted,
 *   per-entry skips noted, refusals only for a missing or invalid manifest.json, pmod_manifest_files;
 * - the compositor: a synthetic screen (MATERIAL, PIC, a civ-colour substitution with a tint mask, TILE with a road
 *   asset's overflow margin, a unit whose rectangle covers the terrain its classic shape leaves), composed under integer 1x and 2x, fit and 1:1 layouts; the RGB guard and a failed
 *   verification keep the classic pixel; the animation's frame changes on host time with the due rectangle.
 * - MODERN-06: a tint mask takes the civ colour of the whole drawn unit; the terrain sheet's reduced levels (2 x 2
 *   premultiplied boxes), packed animated cells and interpolated frames on host time.
 * - MODERN-06: a stack of units shows the terrain, not the lower unit's classic box, where both Modern units are
 *   transparent; an asset's interpolated frames; the due rectangles (pmod_take_due_n).
 * The packs are flat colours generated here; no original bytes, no pack art.
 *
 * Usage: test_pmod <gamedata> <outdir>
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0755)
#endif

#include "../core/gen/civ_core.h"
#include "../core/gen/civ_layout.h"
#include "../core/seakey.h"                        /* F360 */
#include "../platform/w16/clock.h"
#include "../platform/w16/host.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/prov.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../present/frame.h"
#include "../present/map/pmap_int.h"
#include "../present/observe.h"
#include "../present/pmod.h"
#include "../present/pmod_int.h"
#include "../present/profile.h"                 /* MODERN-23: present_interaction_rule */
#include "../present/scale.h"
#include "../present/wl.h"                      /* MODERN-36: the windowless canvas */
#include "../res/json.h"
#include "../res/png.h"
#include "../res/zip.h"
#include "../res/zipf.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;
static const char *g_out;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

/* ---- MODERN-21: the ocean bodies and the open-sea key (pmod_int.h pmod_water_*) ------------------------------------
 * A land world with three bodies: an ocean of 2000 squares (x 20..59, every row), a lake of 25 squares across the
 * east-west wrap (x 78..79 and 0..2, y 10..14), two squares touching only at a corner (10, 30) and (11, 31), and one
 * square in the top and one in the bottom row of the same column (5, 0) and (5, 49): no north-south wrap.  Then a
 * lake of exactly PMOD_INLAND_MAX squares (inland) and one of a square more (open). */
static void sea_set(uint8_t *sea, int x, int y)
{
    sea[x * 50 + y] = 1u;
}

static void test_water_bodies(void)
{
    static uint8_t sea[4000];
    const uint32_t open = 0x40000000u;          /* Ocean, no coast, no mouth, quarter sets 0 */
    int x;
    int y;
    memset(sea, 0, sizeof sea);
    for (x = 20; x < 60; x++) {
        for (y = 0; y < 50; y++) {
            sea_set(sea, x, y);
        }
    }
    for (x = 78; x < 83; x++) {
        for (y = 10; y < 15; y++) {
            sea_set(sea, x % 80, y);
        }
    }
    sea_set(sea, 10, 30);
    sea_set(sea, 11, 31);
    sea_set(sea, 5, 0);
    sea_set(sea, 5, 49);
    CHECK(pmod_water_sync(sea) == 1 && pmod_water_sync(sea) == 0, "water: the bodies found, then kept for the same map");
    CHECK(pmod_water_body(30, 25) == 2000 && pmod_water_body(0, 12) == 25 && pmod_water_body(79, 12) == 25 &&
              pmod_water_body(-1, 12) == 25 && pmod_water_body(81, 10) == 25,
          "water: the ocean 2000, the lake across the wrap one body of 25 (%d %d %d %d)", (int)pmod_water_body(30, 25),
          (int)pmod_water_body(0, 12), (int)pmod_water_body(79, 12), (int)pmod_water_body(-1, 12));
    CHECK(pmod_water_body(10, 30) == 2 && pmod_water_body(11, 31) == 2,
          "water: two squares touching at a corner are one body (8-neighbour) (%d)", (int)pmod_water_body(10, 30));
    CHECK(pmod_water_body(5, 0) == 1 && pmod_water_body(5, 49) == 1 && pmod_water_body(5, -1) == 0 &&
              pmod_water_body(5, 50) == 0 && pmod_water_body(4, 4) == 0,
          "water: no north-south wrap; land and rows off the map 0");
    CHECK(pmod_water_key(open, 30, 25) == (open | PMOD_KEY_STILL) &&
              pmod_water_key(open | 4u, 30, 25) == (open | 4u | PMOD_KEY_STILL),
          "water: open sea in the ocean is still (a special resource too)");
    CHECK(pmod_water_key(open, 0, 12) == open && pmod_water_key(open, 79, 12) == open,
          "water: open water of an inland body animates");
    CHECK(pmod_water_key(open | 0x10u, 30, 25) == (open | 0x10u) &&
              pmod_water_key(open | (0x1FFu << 4), 30, 25) == (open | (0x1FFu << 4)) &&
              pmod_water_key(open | (1u << 23), 30, 25) == (open | (1u << 23)) &&
              pmod_water_key(open | (1u << 27), 30, 25) == (open | (1u << 27)) &&
              pmod_water_key(open | (1u << 21), 30, 25) == (open | (1u << 21)) && pmod_water_key(0x123u, 30, 25) == 0x123u,
          "water: shore quarters, a river mouth, a whole-square coast, a flooded square's roads and land animate as before");
    {
        /* F360 (core/seakey.h): an Ocean square with a road or railroad has the extended key; the TILE dictionary's
         * key (pmod_water_tile_key, the probe's) makes it still in the open sea like the sea around it, and leaves
         * it animated by a shore, a river mouth or in an inland body.  A railroad alone (the centre dot), a road
         * joined to a railroad at the north, and the classic keys as pmod_water_key gives them. */
        const uint32_t rail = seakey_make(open | 0x00200000u | 0x00100000u, 0u);
        const uint32_t road = seakey_make(open | 0x00200000u | (3u << 18), 0u);
        const uint32_t shore = seakey_make(open | 0x00200000u | 0x00100000u, 0x01u);
        const uint32_t mouth = seakey_make(open | 0x00200000u | 0x00100000u | (1u << 23), 0u);
        CHECK(seakey_is(rail) && seakey_is(road) && (rail & PMOD_KEY_STILL) == 0u &&
                  (road & PMOD_KEY_STILL) == 0u && pmod_water_key(rail, 30, 25) == rail,
              "water: the Ocean-road keys keep bit 31 clear and pmod_water_key refuses them (%08X %08X)",
              (unsigned)rail, (unsigned)road);
        CHECK(pmod_water_tile_key(rail, 30, 25) == (rail | PMOD_KEY_STILL) &&
                  pmod_water_tile_key(road, 30, 25) == (road | PMOD_KEY_STILL) &&
                  pmod_water_tile_key(rail | (1u << 28), 30, 25) == (rail | (1u << 28) | PMOD_KEY_STILL),
              "water: an open-sea square with a railroad or a road is still (a special resource too) (%08X)",
              (unsigned)pmod_water_tile_key(rail, 30, 25));
        CHECK(pmod_water_tile_key(rail, 0, 12) == rail && pmod_water_tile_key(shore, 30, 25) == shore &&
                  pmod_water_tile_key(mouth, 30, 25) == mouth,
              "water: an Ocean-road square of an inland body, by a shore or at a river mouth animates");
        CHECK(pmod_water_tile_key(open, 30, 25) == (open | PMOD_KEY_STILL) &&
                  pmod_water_tile_key(open | 0x10u, 30, 25) == (open | 0x10u) && pmod_water_tile_key(0x123u, 30, 25) == 0x123u,
              "water: the classic keys as pmod_water_key");
    }
    memset(sea, 0, sizeof sea);
    for (x = 30; x < 38; x++) {
        for (y = 5; y < 13; y++) {
            sea_set(sea, x, y);                 /* 8 x 8 = 64 */
        }
    }
    for (x = 50; x < 58; x++) {
        for (y = 5; y < 13; y++) {
            sea_set(sea, x, y);
        }
    }
    sea_set(sea, 58, 5);                        /* 65 */
    CHECK(pmod_water_sync(sea) == 1 && pmod_water_body(33, 8) == PMOD_INLAND_MAX &&
              pmod_water_key(open, 33, 8) == open && pmod_water_body(53, 8) == PMOD_INLAND_MAX + 1 &&
              pmod_water_key(open, 53, 8) == (open | PMOD_KEY_STILL),
          "water: a body of %d squares is inland, one of %d open (%d %d)", PMOD_INLAND_MAX, PMOD_INLAND_MAX + 1,
          (int)pmod_water_body(33, 8), (int)pmod_water_body(53, 8));
}

/* MODERN-28: present_rect_uncovered (overlays(): the part of a changed style overlay that a pass does not compose
 * later) against every pixel: random rectangles over a 48 x 40 grid, then the city screen's case (its pass's bands
 * cover it: empty) and a pass that leaves its left columns (their box) */
static void test_uncovered(void)
{
    static uint8_t grid[40][48];
    PresentRect a, u, cov[12];
    uint32_t seed = 0x2801u;
    int it, bad = 0, k, x, y;
    memset(&a, 0, sizeof a);
    for (it = 0; it < 3000; it++) {
        int32_t n = (int32_t)(it % 12);
        PresentRect want;
        for (k = -1; k < n; k++) {
            PresentRect q;
            int32_t v[4];
            int i;
            for (i = 0; i < 4; i++) {
                seed = seed * 1103515245u + 12345u;
                v[i] = (int32_t)((seed >> 16) % (i % 2 == 0 ? 49u : 41u));
            }
            q.l = v[0] < v[2] ? v[0] : v[2];
            q.r = v[0] < v[2] ? v[2] : v[0];
            q.t = v[1] < v[3] ? v[1] : v[3];
            q.b = v[1] < v[3] ? v[3] : v[1];
            if (k < 0) {
                a = q;
            } else {
                cov[k] = q;
            }
        }
        memset(grid, 0, sizeof grid);
        for (k = 0; k < n; k++) {
            for (y = cov[k].t; y < cov[k].b; y++) {
                for (x = cov[k].l; x < cov[k].r; x++) {
                    grid[y][x] = 1u;
                }
            }
        }
        memset(&want, 0, sizeof want);
        for (y = a.t; y < a.b; y++) {
            for (x = a.l; x < a.r; x++) {
                if (!grid[y][x]) {
                    PresentRect p;
                    p.l = x;
                    p.t = y;
                    p.r = x + 1;
                    p.b = y + 1;
                    present_rect_union(&want, &p);
                }
            }
        }
        if (present_rect_uncovered(&a, cov, n, &u) != 1 ||
            (present_rect_empty(&want) ? !present_rect_empty(&u)
                                       : memcmp(&u, &want, sizeof u) != 0)) {
            bad++;
        }
    }
    CHECK(bad == 0, "MODERN-28: the uncovered part's box equals every pixel's (%d of 3000 differed)", bad);
    {
        /* the city screen at 1920 x 1440: its rectangle, the pass's first band composed, the other 11 to come */
        PresentRect city = {9, 9, 1911, 1365};
        PresentRect bands[12];
        for (k = 0; k < 12; k++) {
            bands[k].l = 0;
            bands[k].r = 1920;
            bands[k].t = 120 * k;
            bands[k].b = 120 * (k + 1);
        }
        CHECK(present_rect_uncovered(&city, bands, 12, &u) == 1 && present_rect_empty(&u),
              "MODERN-28: a city screen its pass's bands cover leaves nothing (%d,%d,%d,%d)", (int)u.l, (int)u.t,
              (int)u.r, (int)u.b);
        for (k = 0; k < 12; k++) {
            bands[k].l = 180;                   /* a pass over frame columns 60 to 640 */
        }
        CHECK(present_rect_uncovered(&city, bands, 12, &u) == 1 && u.l == 9 && u.t == 9 && u.r == 180 &&
                  u.b == 1365,
              "MODERN-28: a pass from column 180 leaves the city screen's left columns (%d,%d,%d,%d)", (int)u.l,
              (int)u.t, (int)u.r, (int)u.b);
        CHECK(present_rect_uncovered(&city, bands, 0, &u) == 1 && memcmp(&u, &city, sizeof u) == 0,
              "MODERN-28: without a pass the whole rectangle is left");
    }
}

#if CIV_OBSERVER

#define RA_TEST 0x7FF00010u
#define GHND 0x0042u
#define SENT 0xFCu                                /* a destination byte no source holds */

/* ---- emulated blocks ------------------------------------------------------------------------------------------ */
typedef struct Blk {
    uint16_t h;
    vptr_t p;
} Blk;

static Blk blk(uint32_t n)
{
    Blk b;
    b.h = w16_GlobalAlloc(GHND, n);
    b.p = b.h != 0u ? w16_GlobalLock(b.h) : 0u;
    return b;
}

static void unblk(Blk b)
{
    if (b.h != 0u) {
        int k;
        for (k = 0; k < 16 && w16_GlobalUnlock(b.h) != 0; k++) {
        }                                       /* the core's draws may leave a lock (their exits) */
        (void)w16_GlobalFree(b.h);
    }
}

static uint8_t srcval(int32_t i)
{
    return (uint8_t)((uint32_t)i * 7u % 251u + 1u);   /* 1..251, distinct for 251 pixels */
}

/* a tile block {width, height, pixels}; with the planes on, PIC(1, x, y) on every pixel */
static Blk make_tile(int16_t sw, int16_t sh, uint8_t *src)
{
    int32_t n = (int32_t)sw * sh;
    Blk t = blk((uint32_t)n + 4u);
    int32_t i;
    mem_wr16(t.p, (uint16_t)sw);
    mem_wr16(t.p + 2u, (uint16_t)sh);
    for (i = 0; i < n; i++) {
        src[i] = srcval(i);
    }
    mem_write_bytes(t.p + 4u, src, (uint32_t)n);
    if (w16_prov_on) {
        for (i = 0; i < n; i++) {
            w16_prov_set(t.p + 4u + (uint32_t)i, w16_prov_pic(1u, (uint32_t)(i % sw), (uint32_t)(i / sw)),
                         W16_PROV_NONE);
        }
    }
    return t;
}

static void fill_dest(vptr_t p, uint32_t n)
{
    uint8_t *b = (uint8_t *)malloc(n);
    uint32_t i;
    memset(b, SENT, n);
    mem_write_bytes(p, b, n);
    free(b);
    if (w16_prov_on) {
        for (i = 0; i < n; i++) {
            w16_prov_set(p + i, w16_prov_material(SENT), W16_PROV_NONE);
        }
    }
}

/* the words of a destination after a draw: every written byte claims the source pixel holding that byte, every
 * other byte kept its MATERIAL(SENT); the number of mismatches */
static int32_t words_check(vptr_t p, const uint8_t *got, uint32_t n, const uint8_t *src, int16_t sw, int32_t sn)
{
    int32_t bad = 0;
    uint32_t j;
    for (j = 0; j < n; j++) {
        uint32_t w = w16_prov_get(p + j, 0);
        if (got[j] == SENT) {
            bad += w != w16_prov_material(SENT);
        } else {
            int32_t s;
            for (s = 0; s < sn && src[s] != got[j]; s++) {
            }
            bad += s == sn || w != w16_prov_pic(1u, (uint32_t)(s % sw), (uint32_t)(s / sw));
        }
    }
    return bad;
}

static void set_scale(int16_t num, int16_t den)
{
    mem_wr16(VA_g_tileScaleNum, (uint16_t)num);
    mem_wr16(VA_g_tileScaleDen, (uint16_t)den);
}

/* ---- the replay simulation ------------------------------------------------------------------------------------- */
typedef struct Sim {
    uint8_t *buf;
    const uint8_t *src;
    uint8_t key;
    int32_t n;
    int32_t emits;
    int32_t bad;
} Sim;

static void sim_emit(void *ctx, int32_t d, int32_t s, int all)
{
    Sim *m = (Sim *)ctx;
    m->emits++;
    if (d < 0 || d >= m->n) {
        m->bad++;
        return;
    }
    if (all || m->src[s] != m->key) {
        m->buf[d] = m->src[s];
    }
}

static Sha256 g_draw_hash;                         /* the bytes of every draw (P0) */

/* ---- CompositeTileToBuffer 11A8:13C0 ---------------------------------------------------------------------------- */
static void composite_case(int16_t sw, int16_t sh, uint8_t key, int scaled, int pad, int16_t num, int16_t den)
{
    int32_t sn = (int32_t)sw * sh;
    int32_t dw = scaled ? (int32_t)sw * num / den : sw;
    int32_t dh = scaled ? (int32_t)sh * num / den : sh;
    uint32_t dsz = (uint32_t)((dw + 2) * (dh + 2) + 64);
    uint8_t *src = (uint8_t *)malloc((size_t)sn);
    uint8_t *got = (uint8_t *)malloc(dsz);
    uint8_t *exp = (uint8_t *)malloc(dsz);
    Blk t = make_tile(sw, sh, src);
    Blk d = blk(dsz);
    Sim m;
    uint32_t j;
    int32_t diff = 0;
    uint16_t sp0 = cpu.sp;
    fill_dest(d.p, dsz);
    set_scale(num, den);
    stk_push16((uint16_t)pad);
    stk_push16((uint16_t)scaled);
    stk_push16(key);
    stk_push16((uint16_t)(d.p >> 16));
    stk_push16((uint16_t)(d.p & 0xFFFFu));
    stk_push16((uint16_t)(t.p >> 16));
    stk_push16((uint16_t)(t.p & 0xFFFFu));
    CompositeTileToBuffer(RA_TEST, t.p, d.p, key, (int16_t)scaled, (int16_t)pad);
    stk_drop(14u);
    CHECK(cpu.sp == sp0, "composite: SP restored");
    mem_read_bytes(d.p, got, dsz);
    sha256_update(&g_draw_hash, got, dsz);
    memset(exp, SENT, dsz);
    memset(&m, 0, sizeof m);
    m.buf = exp;
    m.src = src;
    m.key = key != 0u ? key : src[0];
    m.n = (int32_t)dsz;
    (void)pmod_replay_composite(sw, sh, m.key, scaled, pad, num, den, sim_emit, &m);
    for (j = 0; j < dsz; j++) {
        diff += got[j] != exp[j];
    }
    CHECK(diff == 0 && m.bad == 0,
          "CompositeTileToBuffer %dx%d key %02X scaled %d pad %d at %d/%d: %d bytes differ from the replay (%d out)",
          sw, sh, key, scaled, pad, num, den, diff, m.bad);
    if (w16_prov_on) {
        int32_t bad = words_check(d.p, got, dsz, src, sw, sn);
        CHECK(bad == 0, "composite probe %dx%d key %02X scaled %d pad %d at %d/%d: %d words wrong", sw, sh, key,
              scaled, pad, num, den, bad);
    }
    unblk(d);
    unblk(t);
    free(src);
    free(got);
    free(exp);
}

static void test_composite(void)
{
    static const int16_t sc[][2] = {{3, 4}, {1, 2}, {6, 32}, {1, 1}, {2, 3}, {5, 8}};
    uint8_t k36 = srcval(5);
    size_t i;
    int pad;
    /* unscaled: the word copy (0xFF, no pad), the keyed rows, the pad after each row */
    composite_case(13, 11, 0xFFu, 0, 0, 1, 1);
    composite_case(13, 11, 0xFFu, 0, 1, 1, 1);
    composite_case(13, 11, k36, 0, 1, 1, 1);
    composite_case(12, 10, 0u, 0, 1, 1, 1);
    composite_case(13, 11, 0u, 0, 0, 1, 1);
    /* the DDA */
    for (i = 0; i < sizeof sc / sizeof sc[0]; i++) {
        for (pad = 0; pad <= 1; pad++) {
            composite_case(15, 13, 0xFFu, 1, pad, sc[i][0], sc[i][1]);
            composite_case(15, 13, k36, 1, pad, sc[i][0], sc[i][1]);
            composite_case(15, 13, 0u, 1, pad, sc[i][0], sc[i][1]);
        }
    }
    composite_case(15, 16, k36, 1, 1, 3, 4);       /* an even height, an odd scaled width */
}

/* ---- DrawTileToPortPixels 11A8:15CE ----------------------------------------------------------------------------- */
static void port_case(int16_t sw, int16_t sh, int16_t pw, int16_t ph, int16_t bl, int16_t bt, int16_t x, int16_t y,
                      uint8_t key, int16_t num, int16_t den)
{
    int32_t sn = (int32_t)sw * sh;
    int16_t rb = (int16_t)(pw + bl + 3);
    uint32_t rsz = (uint32_t)rb * (uint32_t)(ph + bt + 2);
    uint8_t *src = (uint8_t *)malloc((size_t)sn);
    uint8_t *got = (uint8_t *)malloc(rsz);
    Blk t = make_tile(sw, sh, src);
    Blk raw = blk(rsz);
    Blk port = blk(SZ_GrPort);
    int32_t bad = 0;
    uint16_t sp0 = cpu.sp;
    (void)w16_GlobalUnlock(raw.h);             /* the port's bits are a handle the draw locks */
    (void)w16_GlobalUnlock(t.h);
    fill_dest(raw.p, rsz);
    mem_wr16(port.p + OF_GrPort_bounds + OF_RECT_left, (uint16_t)bl);
    mem_wr16(port.p + OF_GrPort_bounds + OF_RECT_top, (uint16_t)bt);
    mem_wr16(port.p + OF_GrPort_width, (uint16_t)pw);
    mem_wr16(port.p + OF_GrPort_height, (uint16_t)ph);
    mem_wr16(port.p + OF_GrPort_rowBytes, (uint16_t)rb);
    mem_wr16(port.p + OF_GrPort_hRawBits, raw.h);
    mem_wr16(VA_g_is16ColorDisplay, 0u);
    mem_wr16(VA_g_tileDrawNoClip, 0u);
    set_scale(num, den);
    stk_push16(key);
    stk_push16((uint16_t)y);
    stk_push16((uint16_t)x);
    stk_push16((uint16_t)(port.p >> 16));
    stk_push16((uint16_t)(port.p & 0xFFFFu));
    stk_push16(t.h);
    DrawTileToPortPixels(RA_TEST, t.h, port.p, x, y, key);
    stk_drop(12u);
    CHECK(cpu.sp == sp0, "port draw: SP restored");
    mem_read_bytes(raw.p, got, rsz);
    sha256_update(&g_draw_hash, got, rsz);
    if (num == den) {
        /* unscaled: the expectation by hand (the clip at the port's edges, the origin's) */
        uint8_t ek = key != 0u ? key : src[0];
        int32_t yy;
        int32_t xx;
        for (yy = 0; yy < ph + bt + 2; yy++) {
            for (xx = 0; xx < rb; xx++) {
                int32_t u = xx - bl - x;
                int32_t v = yy - bt - y;
                uint8_t e = SENT;
                if (xx - bl >= 0 && xx - bl < pw && yy - bt >= 0 && yy - bt < ph && u >= 0 && u < sw && v >= 0 &&
                    v < sh && (ek == 0xFFu || src[v * sw + u] != ek)) {
                    e = src[v * sw + u];
                }
                bad += got[yy * rb + xx] != e;
            }
        }
        CHECK(bad == 0, "DrawTileToPortPixels %dx%d into %dx%d+%d+%d at (%d,%d) key %02X: %d bytes unexpected", sw,
              sh, pw, ph, bl, bt, x, y, key, bad);
    }
    if (w16_prov_on) {
        bad = words_check(raw.p, got, rsz, src, sw, sn);
        CHECK(bad == 0, "port draw probe %dx%d into %dx%d+%d+%d at (%d,%d) key %02X %d/%d: %d words wrong", sw, sh,
              pw, ph, bl, bt, x, y, key, num, den, bad);
    }
    (void)w16_GlobalLock(raw.h);
    (void)w16_GlobalLock(t.h);
    unblk(port);
    unblk(raw);
    unblk(t);
    free(src);
    free(got);
}

static void test_port(void)
{
    uint8_t k = srcval(7);
    port_case(15, 13, 40, 30, 0, 0, 5, 4, 0xFFu, 1, 1);      /* inside */
    port_case(15, 13, 40, 30, 0, 0, 5, 4, k, 1, 1);
    port_case(15, 13, 40, 30, 0, 0, 5, 4, 0u, 1, 1);
    port_case(15, 13, 40, 30, 0, 0, 30, 22, k, 1, 1);        /* clipped right and bottom */
    port_case(15, 13, 40, 30, 0, 0, -4, -3, k, 1, 1);        /* negative origin */
    port_case(15, 13, 40, 30, 3, 2, 2, 1, 0xFFu, 1, 1);      /* the port's bounds offset */
    port_case(16, 15, 40, 30, 0, 0, 3, 2, 0xFFu, 1, 1);
    port_case(15, 13, 40, 30, 0, 0, 5, 4, k, 1, 2);          /* scaled (the words only) */
    port_case(15, 13, 40, 30, 0, 0, 5, 4, 0xFFu, 3, 4);
    port_case(15, 13, 40, 30, 0, 0, 30, 25, k, 3, 4);
    port_case(15, 13, 40, 30, 0, 0, -3, -2, k, 6, 32);
}

/* ---- MODERN-11b: the game's palette fills ----------------------------------------------------------------------- */
/* CreateBrushForColorIndex 1098:00B5 (the brush of FillRectLogical 11E8:0504 and the panels' fills) makes an 8 x 8
 * pattern brush of one palette entry for the entries 10..245 and a solid brush for the static ones.  A FillRect with
 * either into a memory bitmap records MATERIAL(index), and a SRCCOPY blit to the screen carries it there (the city
 * screen's panel fill 32 and its border 31 were NONE before). */
static void test_brush_fill(void)
{
    static const uint8_t ix[3] = { 32u, 31u, 5u };
    uint16_t hs = w16_GetDC(0u);
    uint16_t hd = w16_CreateCompatibleDC(0u);
    uint16_t hb = w16_CreateBitmap(24, 8, 1u, 8u, 0u);
    vptr_t r = w16_scratch_alloc(8u);
    const uint32_t *top;
    const W16Bitmap *bm;
    uint32_t bad = 0u;
    uint32_t badb = 0u;
    int pattern = 0;
    int i;
    int x;
    int y;
    (void)w16_SelectObject(hd, hb);
    for (i = 0; i < 3; i++) {
        uint16_t sp0 = cpu.sp;
        uint16_t br;
        const W16Obj *o;
        stk_push16(ix[i]);
        br = CreateBrushForColorIndex(RA_TEST, ix[i]);
        stk_drop(2u);
        CHECK(cpu.sp == sp0 && br != 0u, "CreateBrushForColorIndex(%u): a brush, SP restored", (unsigned)ix[i]);
        o = w16_obj_kind(br, GO_BRUSH);
        pattern += i < 2 && o != NULL && o->u.brush.style == W16_BS_PATTERN;
        mem_wr16(r, (uint16_t)(i * 8));
        mem_wr16(r + 2u, 0u);
        mem_wr16(r + 4u, (uint16_t)(i * 8 + 8));
        mem_wr16(r + 6u, 8u);
        (void)w16_FillRect(hd, r, br);
        (void)w16_DeleteObject(br);
    }
    CHECK(pattern == 2, "the entries 32 and 31 get CreateBrushForColorIndex's pattern brush (%d of 2)", pattern);
    (void)w16_BitBlt(hs, 100, 60, 24, 8, hd, 0, 0, 0x00CC0020u);
    top = w16_prov_screen_top();
    bm = &w16_obj_kind(hb, GO_BITMAP)->u.bmp;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 24; x++) {
            uint32_t want = w16_prov_material(ix[x / 8]);
            badb += bm->bits[y * 24 + x] != ix[x / 8] || bm->prov.top == NULL || bm->prov.top[y * 24 + x] != want;
            bad += top == NULL || top[(60 + y) * W16_SCREEN_W + 100 + x] != want ||
                   w16_screen()[(60 + y) * W16_SCREEN_W + 100 + x] != ix[x / 8];
        }
    }
    CHECK(badb == 0u, "FillRect with the game's brushes: the bitmap's pixels are MATERIAL(32, 31, 5) (%u wrong)",
          (unsigned)badb);
    CHECK(bad == 0u, "the blit to the screen carries MATERIAL(32, 31, 5) (%u wrong)", (unsigned)bad);
    (void)w16_DeleteDC(hd);
    (void)w16_DeleteObject(hb);
    (void)w16_ReleaseDC(0u, hs);
}

/* ---- OverlayTile 11A8:076F ---------------------------------------------------------------------------------- */
static void overlay_case(int16_t sw, int16_t sh, int16_t dw, int16_t dh, int16_t x, int16_t y, uint8_t key)
{
    int32_t sn = (int32_t)sw * sh;
    uint32_t dn = (uint32_t)(dw * dh);
    uint8_t *src = (uint8_t *)malloc((size_t)sn);
    uint8_t *got = (uint8_t *)malloc(dn);
    Blk t = make_tile(sw, sh, src);
    Blk d = blk(dn + 4u);
    int32_t bad;
    uint16_t sp0 = cpu.sp;
    mem_wr16(d.p, (uint16_t)dw);
    mem_wr16(d.p + 2u, (uint16_t)dh);
    fill_dest(d.p + 4u, dn);
    (void)w16_GlobalUnlock(t.h);
    (void)w16_GlobalUnlock(d.h);
    stk_push16(key);
    stk_push16((uint16_t)y);
    stk_push16((uint16_t)x);
    stk_push16(d.h);
    stk_push16(t.h);
    OverlayTile(RA_TEST, t.h, d.h, x, y, key);
    stk_drop(10u);
    CHECK(cpu.sp == sp0, "overlay: SP restored");
    mem_read_bytes(d.p + 4u, got, dn);
    sha256_update(&g_draw_hash, got, dn);
    if (w16_prov_on) {
        bad = words_check(d.p + 4u, got, dn, src, sw, sn);
        CHECK(bad == 0, "overlay probe %dx%d over %dx%d at (%d,%d) key %02X: %d words wrong", sw, sh, dw, dh, x, y,
              key, bad);
    }
    {
        /* the bytes: whole tile (V4: the last pixel omitted) or the clipped rectangle */
        uint8_t ek = key != 0u ? key : src[0];
        int32_t yy;
        int32_t xx;
        int whole = sw == dw && sh == dh && x == 0 && y == 0;
        bad = 0;
        for (yy = 0; yy < dh; yy++) {
            for (xx = 0; xx < dw; xx++) {
                int32_t u = xx - x;
                int32_t v = yy - y;
                uint8_t e = SENT;
                if (u >= 0 && v >= 0 && u < sw && v < sh && src[v * sw + u] != ek &&
                    !(whole && v * sw + u == sn - 1)) {
                    e = src[v * sw + u];
                }
                bad += got[yy * dw + xx] != e;
            }
        }
        CHECK(bad == 0, "OverlayTile %dx%d over %dx%d at (%d,%d) key %02X: %d bytes unexpected", sw, sh, dw, dh, x, y,
              key, bad);
    }
    (void)w16_GlobalLock(t.h);
    (void)w16_GlobalLock(d.h);
    unblk(d);
    unblk(t);
    free(src);
    free(got);
}

static void test_overlay(void)
{
    uint8_t k = srcval(9);
    overlay_case(12, 10, 12, 10, 0, 0, k);
    overlay_case(12, 10, 12, 10, 0, 0, 0u);
    overlay_case(8, 6, 15, 12, 3, 4, k);
    overlay_case(8, 6, 15, 12, 10, 9, k);              /* clipped */
}

/* ---- ReplaceTileColor 11A8:022F (correction 10.14) ------------------------------------------------------------------
 * A 9x7 tile: bytes 0 with no words (TileNew's zeroes), bytes 0 claiming PIC(1, x, y) on the first row, bytes 5
 * elsewhere in the last column.  After 0 -> 0x35 the unclaimed recoloured pixels are MATERIAL(0x35), the claimed ones
 * keep their PIC, the others stay NONE. */
static void test_recolour(void)
{
    enum { TW = 9, TH = 7, TO = 0x35 };
    uint8_t px[TW * TH];
    Blk t = blk(TW * TH + 4u);
    int32_t i;
    int32_t bad = 0;
    uint16_t sp0 = cpu.sp;
    mem_wr16(t.p, TW);
    mem_wr16(t.p + 2u, TH);
    for (i = 0; i < TW * TH; i++) {
        px[i] = (uint8_t)(i % TW == TW - 1 ? 5 : 0);
    }
    mem_write_bytes(t.p + 4u, px, TW * TH);
    if (w16_prov_on) {
        for (i = 0; i < TW - 1; i++) {
            w16_prov_set(t.p + 4u + (uint32_t)i, w16_prov_pic(1u, (uint32_t)i, 0u), W16_PROV_NONE);
        }
    }
    (void)w16_GlobalUnlock(t.h);
    stk_push16(TO);
    stk_push16(0u);
    stk_push16(t.h);
    ReplaceTileColor(RA_TEST, t.h, 0u, TO);
    stk_drop(6u);
    CHECK(cpu.sp == sp0, "recolour: SP restored");
    mem_read_bytes(t.p + 4u, px, TW * TH);
    sha256_update(&g_draw_hash, px, TW * TH);
    for (i = 0; i < TW * TH; i++) {
        bad += px[i] != (i % TW == TW - 1 ? 5 : TO);
    }
    CHECK(bad == 0, "ReplaceTileColor: %d bytes unexpected", bad);
    if (w16_prov_on) {
        bad = 0;
        for (i = 0; i < TW * TH; i++) {
            uint32_t w = w16_prov_get(t.p + 4u + (uint32_t)i, 0);
            uint32_t e = i % TW == TW - 1 ? W16_PROV_NONE
                         : i < TW         ? w16_prov_pic(1u, (uint32_t)i, 0u)
                                          : w16_prov_material(TO);
            bad += w != e;
        }
        CHECK(bad == 0, "recolour probe: %d words wrong", bad);
    }
    (void)w16_GlobalLock(t.h);
    unblk(t);
}

/* every draw; *clock the virtual microseconds it took, out the bytes' hash */
static void draw_all(uint8_t out[32], uint64_t *clock)
{
    uint64_t t0 = w16_clock_us();
    sha256_init(&g_draw_hash);
    test_composite();
    test_port();
    test_overlay();
    test_recolour();
    sha256_final(&g_draw_hash, out);
    *clock = w16_clock_us() - t0;
}

/* ---- JSON ----------------------------------------------------------------------------------------------------- */
static int parses(const char *s)
{
    JsonDoc d;
    char err[160];
    if (json_parse(&d, (const uint8_t *)s, strlen(s), err, sizeof err) != 0) {
        return 0;
    }
    json_free(&d);
    return 1;
}

static void test_json(void)
{
    static const char doc[] = "\xEF\xBB\xBF { \"a\": [1, 2.5, -3e2, true, false, null], "
                              "\"s\": \"x\\u00e9\\ud83d\\ude00\\n\\\"\\/\", \"o\": {\"k\": \"v\", \"k\": \"w\"}, "
                              "\"lone\": \"\\ud800\", \"e\": [], \"z\": {} } ";
    JsonDoc d;
    char err[160];
    const JsonNode *r;
    const JsonNode *a;
    const JsonNode *o;
    char deep[1200];
    int i;
    CHECK(json_parse(&d, (const uint8_t *)doc, sizeof doc - 1u, err, sizeof err) == 0, "json: %s", err);
    r = json_root(&d);
    a = json_get(&d, r, "a");
    o = json_get(&d, r, "o");
    CHECK(r != NULL && r->type == JSON_OBJECT && r->n == 6u, "json: the root object of 6 members");
    CHECK(a != NULL && a->type == JSON_ARRAY && a->n == 6u && json_num(json_at(&d, a, 0u), 0.0) == 1.0 &&
              json_num(json_at(&d, a, 1u), 0.0) == 2.5 && json_num(json_at(&d, a, 2u), 0.0) == -300.0 &&
              json_bool(json_at(&d, a, 3u), 0) == 1 && json_bool(json_at(&d, a, 4u), 1) == 0 &&
              json_at(&d, a, 5u)->type == JSON_NULL && json_at(&d, a, 6u) == NULL,
          "json: the array's values");
    CHECK(strcmp(json_str(json_get(&d, r, "s"), ""), "x\xC3\xA9\xF0\x9F\x98\x80\n\"/") == 0,
          "json: escapes and a surrogate pair to UTF-8");
    CHECK(strcmp(json_str(json_get(&d, r, "lone"), ""), "\xEF\xBF\xBD") == 0, "json: a lone surrogate U+FFFD");
    CHECK(o != NULL && o->n == 2u && strcmp(json_str(json_get(&d, o, "k"), ""), "v") == 0,
          "json: a repeated key keeps both, json_get the first");
    CHECK(json_get(&d, r, "e")->n == 0u && json_first(&d, json_get(&d, r, "z")) == NULL &&
              json_get(&d, r, "missing") == NULL && json_num(json_get(&d, r, "s"), 7.0) == 7.0 &&
              json_str(a, "dflt")[0] == 'd',
          "json: empty containers, absent keys and typed defaults");
    json_free(&d);
    CHECK(!parses("[1,]") && !parses("{\"a\" 1}") && !parses("\"\x01\"") && !parses("") && !parses("[1] x") &&
              !parses("{\"a\":1,}") && !parses("[\"\\x\"]") && !parses("tru") && parses("  7 ") &&
              parses("\"\\u0000\""),
          "json: refusals and accepted scalars");
    for (i = 0; i < 512; i++) {
        deep[i] = '[';
        deep[512 + i] = ']';
    }
    deep[1024] = '\0';
    CHECK(parses(deep), "json: nesting of %d accepted", JSON_MAX_DEPTH);
    for (i = 0; i < 513; i++) {
        deep[i] = '[';
        deep[513 + i] = ']';
    }
    deep[1026] = '\0';
    CHECK(!parses(deep), "json: nesting of %d refused", JSON_MAX_DEPTH + 1);
}

/* ---- PNG ------------------------------------------------------------------------------------------------------ */
typedef struct Buf {
    uint8_t *p;
    size_t n, cap;
} Buf;

static void put(Buf *b, const void *d, size_t n)
{
    if (b->n + n > b->cap) {
        size_t cap = b->cap != 0u ? b->cap : 256u;
        while (cap < b->n + n) {
            cap *= 2u;
        }
        b->p = (uint8_t *)realloc(b->p, cap);
        b->cap = cap;
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
}

static void put8(Buf *b, uint32_t v)
{
    uint8_t c = (uint8_t)v;
    put(b, &c, 1u);
}

static void put16le(Buf *b, uint32_t v)
{
    put8(b, v);
    put8(b, v >> 8);
}

static void put32le(Buf *b, uint32_t v)
{
    put16le(b, v);
    put16le(b, v >> 16);
}

static void put32be(Buf *b, uint32_t v)
{
    put8(b, v >> 24);
    put8(b, v >> 16);
    put8(b, v >> 8);
    put8(b, v);
}

static void chunk(Buf *b, const char *type, const uint8_t *d, size_t n)
{
    uint8_t *t = (uint8_t *)malloc(n + 4u);
    memcpy(t, type, 4u);
    if (n != 0u) {
        memcpy(t + 4u, d, n);
    }
    put32be(b, (uint32_t)n);
    put(b, t, n + 4u);
    put32be(b, zip_crc32(0u, t, n + 4u));
    free(t);
}

/* a sample of channel c of pixel (x, y) at depth bits */
static uint32_t samp(int32_t x, int32_t y, int c, int depth)
{
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)(c + 1) * 83492791u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return h & ((1u << depth) - 1u);
}

typedef struct PngSpec {
    int32_t w, h;
    int depth, ctype, interlace;
    int nplte;                       /* palette entries (ctype 3) */
    int ntrns;                       /* tRNS: palette alphas, or the grey/RGB key from samp(0, 0) */
} PngSpec;

static int channels(int ctype)
{
    return ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : 4;
}

static uint32_t plte_rgb(int i)
{
    return ((uint32_t)(i * 37 + 11) & 255u) << 16 | ((uint32_t)(i * 91 + 5) & 255u) << 8 | ((uint32_t)(i * 13) & 255u);
}

static uint32_t to8(uint32_t v, int depth)
{
    return depth == 16 ? v >> 8 : depth == 8 ? v : v * 255u / ((1u << depth) - 1u);
}

/* the decoded pixel the spec's sample gives (png_decode_rgba's 0xAARRGGBB) */
static uint32_t expect_px(const PngSpec *s, int32_t x, int32_t y)
{
    int d = s->depth;
    uint32_t a = 255u;
    if (s->ctype == 3) {
        uint32_t i = samp(x, y, 0, d) % (uint32_t)s->nplte;
        if ((int)i < s->ntrns) {
            a = (i * 53u + 7u) & 255u;
        }
        return a << 24 | plte_rgb((int)i);
    }
    if (s->ctype == 0 || s->ctype == 4) {
        uint32_t g = samp(x, y, 0, d);
        uint32_t g8 = to8(g, d);
        if (s->ctype == 4) {
            a = to8(samp(x, y, 1, d), d);
        } else if (s->ntrns && g == samp(0, 0, 0, d)) {
            a = 0u;
        }
        return a << 24 | g8 << 16 | g8 << 8 | g8;
    }
    {
        uint32_t r = samp(x, y, 0, d);
        uint32_t g = samp(x, y, 1, d);
        uint32_t b = samp(x, y, 2, d);
        if (s->ctype == 6) {
            a = to8(samp(x, y, 3, d), d);
        } else if (s->ntrns && r == samp(0, 0, 0, d) && g == samp(0, 0, 1, d) && b == samp(0, 0, 2, d)) {
            a = 0u;
        }
        return a << 24 | to8(r, d) << 16 | to8(g, d) << 8 | to8(b, d);
    }
}

static uint8_t paeth(int a, int b, int c)
{
    int p = a + b - c;
    int pa = abs(p - a);
    int pb = abs(p - b);
    int pc = abs(p - c);
    return (uint8_t)(pa <= pb && pa <= pc ? a : pb <= pc ? b : c);
}

/* the filtered rows of a (sub-)image: pixel (i, j) of it is (x0 + i * dx, y0 + j * dy) */
static void rows_of(Buf *raw, const PngSpec *s, int32_t x0, int32_t y0, int32_t dx, int32_t dy, int32_t w, int32_t h,
                    int *ft)
{
    int cn = channels(s->ctype);
    int bits = cn * s->depth;
    size_t stride = ((size_t)w * (size_t)bits + 7u) / 8u;
    size_t bpp = bits >= 8 ? (size_t)bits / 8u : 1u;
    uint8_t *prev = (uint8_t *)calloc(stride + 1u, 1u);
    uint8_t *cur = (uint8_t *)calloc(stride + 1u, 1u);
    int32_t j;
    for (j = 0; j < h; j++) {
        int32_t i;
        size_t k;
        int f = (*ft)++ % 5;
        memset(cur, 0, stride);
        for (i = 0; i < w; i++) {
            int c;
            for (c = 0; c < cn; c++) {
                uint32_t v = samp(x0 + i * dx, y0 + j * dy, c, s->depth);
                if (s->ctype == 3) {
                    v %= (uint32_t)s->nplte;
                }
                if (s->depth == 16) {
                    cur[(size_t)(i * cn + c) * 2u] = (uint8_t)(v >> 8);
                    cur[(size_t)(i * cn + c) * 2u + 1u] = (uint8_t)v;
                } else if (s->depth == 8) {
                    cur[(size_t)(i * cn + c)] = (uint8_t)v;
                } else {
                    size_t bit = (size_t)(i * cn + c) * (size_t)s->depth;
                    cur[bit / 8u] |= (uint8_t)(v << (8u - (unsigned)s->depth - bit % 8u));
                }
            }
        }
        put8(raw, (uint32_t)f);
        for (k = 0; k < stride; k++) {
            int a = k >= bpp ? cur[k - bpp] : 0;
            int b = prev[k];
            int c = k >= bpp ? prev[k - bpp] : 0;
            int p = f == 0 ? 0 : f == 1 ? a : f == 2 ? b : f == 3 ? (a + b) / 2 : paeth(a, b, c);
            put8(raw, (uint32_t)(cur[k] - p) & 255u);
        }
        memcpy(prev, cur, stride);
    }
    free(prev);
    free(cur);
}

static void zlib_stored(Buf *z, const uint8_t *d, size_t n)
{
    uint32_t a = 1u;
    uint32_t b = 0u;
    size_t i;
    size_t off = 0u;
    put8(z, 0x78u);
    put8(z, 0x01u);
    do {
        size_t k = n - off > 65535u ? 65535u : n - off;
        put8(z, off + k == n ? 1u : 0u);
        put16le(z, (uint32_t)k);
        put16le(z, (uint32_t)(~k & 0xFFFFu));
        put(z, d + off, k);
        off += k;
    } while (off < n);
    for (i = 0; i < n; i++) {
        a = (a + d[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    put32be(z, b << 16 | a);
}

static void png_case(const PngSpec *s, const char *what)
{
    static const int32_t ad[7][4] = {{0, 0, 8, 8}, {4, 0, 8, 8}, {0, 4, 4, 8}, {2, 0, 4, 4},
                                     {0, 2, 2, 4}, {1, 0, 2, 2}, {0, 1, 1, 2}};
    Buf png;
    Buf raw;
    Buf z;
    uint8_t ihdr[13];
    PngImage img;
    char err[160];
    int ft = 0;
    int32_t x;
    int32_t y;
    int32_t bad = 0;
    memset(&png, 0, sizeof png);
    memset(&raw, 0, sizeof raw);
    memset(&z, 0, sizeof z);
    put(&png, "\x89PNG\r\n\x1A\n", 8u);
    ihdr[0] = (uint8_t)(s->w >> 24);
    ihdr[1] = (uint8_t)(s->w >> 16);
    ihdr[2] = (uint8_t)(s->w >> 8);
    ihdr[3] = (uint8_t)s->w;
    ihdr[4] = (uint8_t)(s->h >> 24);
    ihdr[5] = (uint8_t)(s->h >> 16);
    ihdr[6] = (uint8_t)(s->h >> 8);
    ihdr[7] = (uint8_t)s->h;
    ihdr[8] = (uint8_t)s->depth;
    ihdr[9] = (uint8_t)s->ctype;
    ihdr[10] = 0u;
    ihdr[11] = 0u;
    ihdr[12] = (uint8_t)s->interlace;
    chunk(&png, "IHDR", ihdr, 13u);
    if (s->ctype == 3) {
        uint8_t pl[768];
        uint8_t tr[256];
        int i;
        for (i = 0; i < s->nplte; i++) {
            uint32_t c = plte_rgb(i);
            pl[3 * i] = (uint8_t)(c >> 16);
            pl[3 * i + 1] = (uint8_t)(c >> 8);
            pl[3 * i + 2] = (uint8_t)c;
            tr[i] = (uint8_t)((uint32_t)i * 53u + 7u);
        }
        chunk(&png, "PLTE", pl, (size_t)(3 * s->nplte));
        if (s->ntrns > 0) {
            chunk(&png, "tRNS", tr, (size_t)s->ntrns);
        }
    } else if (s->ntrns && (s->ctype == 0 || s->ctype == 2)) {
        uint8_t tr[6];
        int c;
        for (c = 0; c < channels(s->ctype); c++) {
            uint32_t v = samp(0, 0, c, s->depth);
            tr[2 * c] = (uint8_t)(v >> 8);
            tr[2 * c + 1] = (uint8_t)v;
        }
        chunk(&png, "tRNS", tr, (size_t)(2 * channels(s->ctype)));
    }
    if (!s->interlace) {
        rows_of(&raw, s, 0, 0, 1, 1, s->w, s->h, &ft);
    } else {
        int p;
        for (p = 0; p < 7; p++) {
            int32_t pw = (s->w - ad[p][0] + ad[p][2] - 1) / ad[p][2];
            int32_t ph = (s->h - ad[p][1] + ad[p][3] - 1) / ad[p][3];
            if (pw > 0 && ph > 0) {
                rows_of(&raw, s, ad[p][0], ad[p][1], ad[p][2], ad[p][3], pw, ph, &ft);
            }
        }
    }
    zlib_stored(&z, raw.p, raw.n);
    chunk(&png, "IDAT", z.p, z.n / 2u);              /* two IDAT chunks */
    chunk(&png, "IDAT", z.p + z.n / 2u, z.n - z.n / 2u);
    chunk(&png, "IEND", NULL, 0u);
    CHECK(png_decode_rgba(png.p, png.n, &img, err, sizeof err) == 0, "png %s: %s", what, err);
    if (img.px != NULL) {
        CHECK(img.w == s->w && img.h == s->h, "png %s: the size", what);
        for (y = 0; y < s->h && img.w == s->w; y++) {
            for (x = 0; x < s->w; x++) {
                bad += img.px[(size_t)y * (size_t)s->w + (size_t)x] != expect_px(s, x, y);
            }
        }
        CHECK(bad == 0, "png %s: %d pixels differ", what, bad);
        png_free(&img);
    }
    free(png.p);
    free(raw.p);
    free(z.p);
}

static void test_png(void)
{
    static const PngSpec specs[] = {
        {9, 7, 2, 3, 0, 4, 3},   {13, 5, 1, 0, 0, 0, 0},  {6, 5, 16, 0, 0, 0, 1}, {7, 6, 8, 4, 0, 0, 0},
        {5, 4, 16, 2, 0, 0, 1},  {11, 9, 8, 6, 0, 0, 0},  {7, 5, 8, 2, 1, 0, 0},  {17, 11, 4, 3, 1, 16, 16},
        {3, 2, 16, 6, 1, 0, 0},  {1, 1, 8, 6, 1, 0, 0},   {300, 2, 8, 2, 0, 0, 0},
    };
    static const char *const names[] = {"palette 2-bit tRNS", "grey 1-bit", "grey 16-bit tRNS", "grey+alpha",
                                        "RGB 16-bit tRNS", "RGBA", "RGB Adam7", "palette 4-bit Adam7",
                                        "RGBA 16-bit Adam7", "1x1 Adam7", "RGB wide rows"};
    uint32_t px[5 * 4];
    PngImage img;
    char err[160];
    size_t n = 0u;
    uint8_t *enc;
    size_t i;
    int k;
    int ok;
    for (i = 0; i < sizeof specs / sizeof specs[0]; i++) {
        png_case(&specs[i], names[i]);
    }
    memset(&img, 0, sizeof img);
    err[0] = '\0';
    for (k = 0; k < 20; k++) {
        px[k] = (uint32_t)(k * 13) << 24 | ((uint32_t)(k * 29 + 3) & 255u) << 16 | (uint32_t)(k * 7) << 8 |
                (uint32_t)(255 - k);
    }
    enc = png_encode(px, 5, 4, 1, &n);
    CHECK(enc != NULL && png_decode_rgba(enc, n, &img, err, sizeof err) == 0, "png_encode RGBA round trip: %s", err);
    if (enc != NULL && img.px != NULL) {
        CHECK(img.w == 5 && img.h == 4 && memcmp(img.px, px, sizeof px) == 0, "png_encode RGBA: the same pixels");
        png_free(&img);
    }
    host_free(enc);
    enc = png_encode(px, 5, 4, 0, &n);
    ok = enc != NULL && png_decode_rgba(enc, n, &img, err, sizeof err) == 0;
    CHECK(ok, "png_encode RGB round trip: %s", err);
    if (ok) {
        int same = 1;
        for (k = 0; k < 20; k++) {
            same &= img.px[k] == (px[k] | 0xFF000000u);
        }
        CHECK(same, "png_encode RGB: the same colours, opaque");
        png_free(&img);
    }
    host_free(enc);
    CHECK(png_decode_rgba((const uint8_t *)"\x89PNG\r\n\x1A\nxx", 10u, &img, err, sizeof err) != 0 && img.px == NULL,
          "png: a truncated file refused");
}

/* ---- ZIP ------------------------------------------------------------------------------------------------------ */
/* the fixed-Huffman deflate of d (literals and runs of distance 1) */
typedef struct Bits {
    Buf *b;
    uint32_t acc;
    int n;
} Bits;

static void bits(Bits *w, uint32_t v, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        w->acc |= ((v >> i) & 1u) << w->n;
        if (++w->n == 8) {
            put8(w->b, w->acc);
            w->acc = 0u;
            w->n = 0;
        }
    }
}

static void huff(Bits *w, uint32_t code, int n)          /* a Huffman code: its bits from the top */
{
    int i;
    for (i = n - 1; i >= 0; i--) {
        bits(w, (code >> i) & 1u, 1);
    }
}

static void lit(Bits *w, uint32_t v)
{
    if (v < 144u) {
        huff(w, 0x30u + v, 8);
    } else if (v < 256u) {
        huff(w, 0x190u + v - 144u, 9);
    } else {
        huff(w, v - 256u, 7);                             /* 256..279 */
    }
}

static void deflate_fixed(Buf *out, const uint8_t *d, size_t n)
{
    Bits w;
    size_t i = 0u;
    w.b = out;
    w.acc = 0u;
    w.n = 0;
    bits(&w, 1u, 1);
    bits(&w, 1u, 2);
    while (i < n) {
        size_t r = 0u;
        lit(&w, d[i]);
        while (i + 1u + r < n && r < 10u && d[i + 1u + r] == d[i]) {
            r++;
        }
        if (r >= 3u) {
            lit(&w, 257u + (uint32_t)(r - 3u));           /* length 3..10: codes 257..264, no extra bits */
            huff(&w, 0u, 5);                              /* distance 1 */
            i += 1u + r;
        } else {
            i++;
        }
    }
    lit(&w, 256u);
    if (w.n != 0) {
        put8(out, w.acc);
    }
}

typedef struct ZEnt {
    const char *name;
    const uint8_t *data;
    size_t len;
    int method;                       /* 0 stored, 8 deflate, else written as given (stored bytes) */
    int bad_crc;
} ZEnt;

/* a ZIP of the entries; z64: the ZIP64 end records, and the 0x0001 extra field on every 1000th entry */
static int write_zip(const char *path, const ZEnt *e, uint32_t n, int z64)
{
    FILE *f = fopen(path, "wb");
    Buf body;
    Buf cd;
    uint64_t *off;
    uint32_t i;
    uint64_t cdoff;
    if (f == NULL) {
        return -1;
    }
    memset(&body, 0, sizeof body);
    memset(&cd, 0, sizeof cd);
    off = (uint64_t *)malloc((size_t)n * sizeof(uint64_t));
    for (i = 0; i < n; i++) {
        Buf c;
        uint32_t crc = zip_crc32(0u, e[i].data, e[i].len) ^ (e[i].bad_crc ? 1u : 0u);
        size_t nl = strlen(e[i].name);
        int x64 = z64 && i % 1000u == 0u;
        memset(&c, 0, sizeof c);
        if (e[i].method == 8) {
            deflate_fixed(&c, e[i].data, e[i].len);
        } else {
            put(&c, e[i].data, e[i].len);
        }
        off[i] = body.n;
        put32le(&body, 0x04034B50u);
        put16le(&body, 20u);
        put16le(&body, 0u);
        put16le(&body, (uint32_t)e[i].method);
        put16le(&body, 0u);
        put16le(&body, 0x21u);
        put32le(&body, crc);
        put32le(&body, (uint32_t)c.n);
        put32le(&body, (uint32_t)e[i].len);
        put16le(&body, (uint32_t)nl);
        put16le(&body, 0u);
        put(&body, e[i].name, nl);
        put(&body, c.p, c.n);
        put32le(&cd, 0x02014B50u);
        put16le(&cd, 45u);
        put16le(&cd, x64 ? 45u : 20u);
        put16le(&cd, 0u);
        put16le(&cd, (uint32_t)e[i].method);
        put16le(&cd, 0u);
        put16le(&cd, 0x21u);
        put32le(&cd, crc);
        put32le(&cd, x64 ? 0xFFFFFFFFu : (uint32_t)c.n);
        put32le(&cd, x64 ? 0xFFFFFFFFu : (uint32_t)e[i].len);
        put16le(&cd, (uint32_t)nl);
        put16le(&cd, x64 ? 28u : 0u);
        put16le(&cd, 0u);
        put16le(&cd, 0u);
        put16le(&cd, 0u);
        put32le(&cd, 0u);
        put32le(&cd, x64 ? 0xFFFFFFFFu : (uint32_t)off[i]);
        put(&cd, e[i].name, nl);
        if (x64) {
            put16le(&cd, 1u);
            put16le(&cd, 24u);
            put32le(&cd, (uint32_t)e[i].len);
            put32le(&cd, 0u);
            put32le(&cd, (uint32_t)c.n);
            put32le(&cd, 0u);
            put32le(&cd, (uint32_t)off[i]);
            put32le(&cd, 0u);
        }
        free(c.p);
    }
    cdoff = body.n;
    if (z64) {
        uint64_t e64 = body.n + cd.n;
        put32le(&cd, 0x06064B50u);
        put32le(&cd, 44u);
        put32le(&cd, 0u);
        put16le(&cd, 45u);
        put16le(&cd, 45u);
        put32le(&cd, 0u);
        put32le(&cd, 0u);
        put32le(&cd, n);
        put32le(&cd, 0u);
        put32le(&cd, n);
        put32le(&cd, 0u);
        put32le(&cd, (uint32_t)(e64 - cdoff));
        put32le(&cd, 0u);
        put32le(&cd, (uint32_t)cdoff);
        put32le(&cd, 0u);
        put32le(&cd, 0x07064B50u);
        put32le(&cd, 0u);
        put32le(&cd, (uint32_t)e64);
        put32le(&cd, 0u);
        put32le(&cd, 1u);
        put32le(&cd, 0x06054B50u);
        put32le(&cd, 0u);
        put16le(&cd, 0xFFFFu);
        put16le(&cd, 0xFFFFu);
        put32le(&cd, 0xFFFFFFFFu);
        put32le(&cd, 0xFFFFFFFFu);
        put16le(&cd, 0u);
    } else {
        size_t cdn = cd.n;
        put32le(&cd, 0x06054B50u);
        put32le(&cd, 0u);
        put16le(&cd, n);
        put16le(&cd, n);
        put32le(&cd, (uint32_t)cdn);
        put32le(&cd, (uint32_t)cdoff);
        put16le(&cd, 0u);
    }
    (void)fwrite(body.p, 1u, body.n, f);
    (void)fwrite(cd.p, 1u, cd.n, f);
    fclose(f);
    free(body.p);
    free(cd.p);
    free(off);
    return 0;
}

static int read_eq(const ZipfArchive *z, const char *name, const uint8_t *d, size_t n)
{
    int64_t i = zipf_find(z, name);
    uint8_t *out = NULL;
    size_t len = 0u;
    char err[160];
    int eq;
    if (i < 0 || zipf_read(z, (uint64_t)i, &out, &len, err, sizeof err) != 0) {
        return 0;
    }
    eq = len == n && (n == 0u || memcmp(out, d, n) == 0);
    host_free(out);
    return eq;
}

static void test_zip(void)
{
    static const char text[] = "Modern packs are folders or ZIPs; aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa zzz.";
    uint8_t bin[3000];
    char path[1024];
    char err[160];
    ZipfArchive z;
    ZEnt e[5];
    ZEnt *many;
    char (*names)[16];
    uint32_t i;
    int64_t k;
    uint8_t *out = NULL;
    size_t len = 0u;
    for (i = 0; i < sizeof bin; i++) {
        bin[i] = (uint8_t)(i < 1000u ? i * 31u : i < 2000u ? 0xAAu : i ^ (i >> 3));
    }
    memset(e, 0, sizeof e);
    e[0].name = "stored.txt";
    e[0].data = (const uint8_t *)text;
    e[0].len = sizeof text - 1u;
    e[1].name = "Dir\\Deflated.bin";
    e[1].data = bin;
    e[1].len = sizeof bin;
    e[1].method = 8;
    e[2].name = "empty";
    e[2].data = bin;
    e[3].name = "badcrc";
    e[3].data = bin;
    e[3].len = 10u;
    e[3].bad_crc = 1;
    e[4].name = "method12";
    e[4].data = bin;
    e[4].len = 10u;
    e[4].method = 12;
    snprintf(path, sizeof path, "%s/pmod-small.zip", g_out);
    CHECK(write_zip(path, e, 5u, 0) == 0, "zip: write %s", path);
    CHECK(zipf_open(&z, path, err, sizeof err) == 0, "zipf_open small: %s", err);
    if (z.e != NULL) {
        CHECK(z.count == 5u && read_eq(&z, "stored.txt", (const uint8_t *)text, sizeof text - 1u) &&
                  read_eq(&z, "dir/DEFLATED.BIN", bin, sizeof bin) && read_eq(&z, "DIR\\deflated.bin", bin, sizeof bin) &&
                  read_eq(&z, "empty", bin, 0u) && zipf_find(&z, "nothing") < 0,
              "zipf: stored, fixed-Huffman deflate, an empty entry; '\\' and case ignored");
        k = zipf_find(&z, "badcrc");
        CHECK(k >= 0 && zipf_read(&z, (uint64_t)k, &out, &len, err, sizeof err) != 0 && out == NULL,
              "zipf: a wrong CRC-32 refused");
        k = zipf_find(&z, "method12");
        CHECK(k >= 0 && zipf_read(&z, (uint64_t)k, &out, &len, err, sizeof err) != 0 && (strstr(err, "12") != NULL || strstr(err, "BZIP2") != NULL),
              "zipf: method 12 refused, named (%s)", err);
        zipf_close(&z);
    }
    CHECK(zipf_open(&z, __FILE__, err, sizeof err) != 0, "zipf: not a ZIP refused");
    /* ZIP64: 70000 entries */
    many = (ZEnt *)calloc(70000u, sizeof(ZEnt));
    names = (char (*)[16])calloc(70000u, 16u);
    for (i = 0; i < 70000u; i++) {
        snprintf(names[i], 16u, "f%05u.bin", (unsigned)i);
        many[i].name = names[i];
        many[i].data = bin + i % 2000u;
        many[i].len = 4u + i % 7u;
        many[i].method = i % 3u == 0u ? 8 : 0;
    }
    snprintf(path, sizeof path, "%s/pmod-zip64.zip", g_out);
    CHECK(write_zip(path, many, 70000u, 1) == 0, "zip64: write");
    CHECK(zipf_open(&z, path, err, sizeof err) == 0, "zipf_open ZIP64: %s", err);
    if (z.e != NULL) {
        int same = z.count == 70000u;
        for (i = 0; same && i < 70000u; i += 999u) {
            same = read_eq(&z, names[i], many[i].data, many[i].len);
        }
        CHECK(same && read_eq(&z, names[69999], many[69999].data, many[69999].len) &&
                  read_eq(&z, names[1000], many[1000].data, many[1000].len),
              "zipf: ZIP64 end records, 70000 entries, the 0x0001 extra field (count %llu)",
              (unsigned long long)z.count);
        zipf_close(&z);
    }
    free(many);
    free(names);
}

/* ---- the synthetic pack ----------------------------------------------------------------------------------------- */
static void write_file(const char *dir, const char *name, const uint8_t *d, size_t n)
{
    char p[1024];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    f = fopen(p, "wb");
    if (f != NULL) {
        (void)fwrite(d, 1u, n, f);
        fclose(f);
    }
}

typedef struct PackFile {
    char name[24];
    uint8_t *data;
    size_t len;
} PackFile;
static PackFile g_pf[12];
static int g_npf;

static void pf_png(const char *name, const uint32_t *px, int32_t w, int32_t h)
{
    PackFile *f = &g_pf[g_npf++];
    snprintf(f->name, sizeof f->name, "%s", name);
    f->data = png_encode(px, w, h, 1, &f->len);
}

static void pf_flat(const char *name, uint32_t argb, int32_t w, int32_t h)
{
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    int32_t i;
    for (i = 0; i < w * h; i++) {
        px[i] = argb;
    }
    pf_png(name, px, w, h);
    free(px);
}

#define C_RED 0xFFFF0000u
#define C_BLUE 0xFF0000FFu
#define C_WHITE 0xFFFFFFFFu
#define C_MAT 0xFF20A040u
#define C_GREEN 0xFF00C000u
#define C_YELLOW 0xFFFFFF00u

static const char g_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Synthetic\", \"later_field\": [1, 2],\n"
    "  \"assets\": [\n"
    "    {\"id\": \"a0\", \"pic\": 7, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"file\": \"red.png\"},\n"
    "    {\"id\": \"a1\", \"pic\": 7, \"x\": 4, \"y\": 0, \"w\": 4, \"h\": 4, \"file\": \"red.png\",\n"
    "     \"frames\": {\"files\": [\"red.png\", \"blue.png\"], \"period_ms\": 100}},\n"
    "    {\"id\": \"tinted\", \"pic\": 8, \"file\": \"white.png\", \"tint\": \"mask.png\"},\n"
    "    {\"id\": \"road\", \"pic\": 9, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"overflow\": 2, \"file\": \"road.png\"},\n"
    "    {\"id\": \"unit\", \"pic\": 11, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"layer\": 1, \"file\": \"blue.png\"},\n"
    "    {\"id\": \"nopic\", \"file\": \"red.png\"},\n"
    "    {\"id\": \"badpath\", \"pic\": 7, \"file\": \"../x.png\"},\n"
    "    {\"id\": \"missing\", \"pic\": 10, \"file\": \"missing.png\"},\n"
    "    5\n"
    "  ],\n"
    "  \"materials\": [{\"index\": 40, \"file\": \"mat.png\", \"scale\": 1}, {\"index\": 300, \"file\": \"mat.png\"}],\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 4,\n"
    "    \"animated\": [{\"cells\": [[0, 0]], \"frames\": {\"files\": [\"sheet.png\", \"sheet.png\"], \"period_ms\": 500}}],\n"
    "    \"overrides\": [{\"key\": 1234, \"terrain\": 10, \"file\": \"blue.png\"}, {\"file\": \"blue.png\"}]},\n"
    "  \"glyphs\": [{\"face\": \"*\", \"font_file\": \"fonts/f.ttf\"}, {\"face\": \"civfonts/3\"}],\n"
    "  \"chrome\": [{\"element\": \"caption.active\", \"file\": \"red.png\", \"slice\": [1, 1, 1, 1]}],\n"
    "  \"cursors\": [{\"cursor\": \"civ.exe/CURSOR/101\", \"file\": \"red.png\", \"hotspot\": [1, 2]}],\n"
    "  \"exe\": [{\"resource\": \"civ.exe/BITMAP/12\", \"file\": \"blue.png\"}],\n"
    "  \"rules\": [{\"match\": {\"kind\": \"MATERIAL\", \"index\": 0}, \"file\": \"blue.png\"}, {\"file\": \"x.png\"}]\n"
    "}\n";

static void make_pack_files(void)
{
    uint32_t px[8 * 8];
    int i;
    g_npf = 0;
    pf_flat("red.png", C_RED, 4, 4);
    pf_flat("blue.png", C_BLUE, 4, 4);
    pf_flat("white.png", C_WHITE, 4, 4);
    for (i = 0; i < 16; i++) {
        px[i] = (i % 4) < 2 ? 0xFFFFFFFFu : 0xFF000000u;   /* the left half civ-coloured */
    }
    pf_png("mask.png", px, 4, 4);
    for (i = 0; i < 64; i++) {
        int x = i % 8;
        int y = i / 8;
        px[i] = x >= 2 && x < 6 && y >= 2 && y < 6 ? C_GREEN : C_YELLOW;   /* the rectangle, its 2-pixel margin */
    }
    pf_png("road.png", px, 8, 8);
    pf_flat("mat.png", C_MAT, 2, 2);
    pf_flat("sheet.png", 0xFF808080u, 16, 16);
}

static int g_nfiles;
static char g_files[16][24];

static void on_file(void *ctx, const char *name)
{
    (void)ctx;
    if (g_nfiles < 16) {
        snprintf(g_files[g_nfiles], sizeof g_files[0], "%s", name);
    }
    g_nfiles++;
}

static void check_pack_counts(const char *what)
{
    const PmodPack *p = pmod_pack();
    const char *notes = NULL;
    uint32_t nn = pmod_pack_notes(&notes);
    int has_pic = 0;
    int has_path = 0;
    int has_obj = 0;
    int has_font = 0;
    int has_idx = 0;
    uint32_t i;
    const char *s = notes;
    CHECK(p != NULL, "%s: loaded", what);
    if (p == NULL) {
        return;
    }
    CHECK(p->nassets == 6 && p->nmaterials == 1 && p->nglyphs == 1 && p->nchrome == 1 && p->ncursors == 1 &&
              p->nexe == 1 && p->nrules == 1 && p->terrain.sheet >= 0 && p->terrain.cell == 4 &&
              p->terrain.nanim == 1 && p->terrain.nover == 1 && p->max_overflow == 2 && p->any_anim &&
              p->material_of[40] == 0 && strcmp(p->name, "Synthetic") == 0,
          "%s: the sections' entries (assets %d materials %d glyphs %d chrome %d cursors %d exe %d rules %d over %d)",
          what, p->nassets, p->nmaterials, p->nglyphs, p->nchrome, p->ncursors, p->nexe, p->nrules,
          p->terrain.nover);
    for (i = 0; i < nn && s != NULL; i++, s += strlen(s) + 1u) {
        has_pic |= strstr(s, "no picture id") != NULL;
        has_path |= strstr(s, "safe relative path") != NULL;
        has_obj |= strstr(s, "not an object") != NULL;
        has_font |= strstr(s, "font_file") != NULL;
        has_idx |= strstr(s, "palette index") != NULL;
    }
    CHECK(has_pic && has_path && has_obj && has_font && has_idx,
          "%s: the skipped entries noted (%u notes: pic %d path %d object %d font %d index %d)", what, (unsigned)nn,
          has_pic, has_path, has_obj, has_font, has_idx);
    {
        PmodImg im;
        int r = pmod_img_get(p->assets[0].e.file, &im);
        CHECK(r == 0 && im.w == 4 && im.h == 4 && im.px[5] == C_RED, "%s: red.png decoded on demand", what);
        CHECK(p->assets[4].layer == 1 && p->assets[3].layer == 0, "%s: the layers", what);
        CHECK(pmod_img_get(p->assets[5].e.file, &im) != 0, "%s: a missing file's entry gives no image", what);
    }
}

static void test_pack(void)
{
    char dir[1024];
    char sub[1024];
    char path[1024];
    ZEnt e[16];
    char zn[16][40];
    int i;
    make_pack_files();
    snprintf(dir, sizeof dir, "%s/pmod-pack", g_out);
    (void)MKDIR(dir);
    for (i = 0; i < g_npf; i++) {
        write_file(dir, g_pf[i].name, g_pf[i].data, g_pf[i].len);
    }
    write_file(dir, "manifest.json", (const uint8_t *)g_manifest, sizeof g_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "pack folder: loaded (%s)", present_modern_reason());
    check_pack_counts("pack folder");
    /* refusals: no manifest, a manifest that is not JSON */
    snprintf(sub, sizeof sub, "%s/pmod-empty", g_out);
    (void)MKDIR(sub);
    CHECK(present_modern_set_pack(sub) == -1 && present_modern_reason()[0] != '\0' && pmod_pack() == NULL,
          "pack: no manifest.json refused (%s)", present_modern_reason());
    snprintf(sub, sizeof sub, "%s/pmod-badjson", g_out);
    (void)MKDIR(sub);
    write_file(sub, "manifest.json", (const uint8_t *)"{\"assets\": [", 12u);
    CHECK(present_modern_set_pack(sub) == -1 && pmod_pack() == NULL, "pack: invalid JSON refused (%s)",
          present_modern_reason());
    /* a ZIP with the pack in a sub-folder: the manifest deflated, the images stored */
    memset(e, 0, sizeof e);
    for (i = 0; i < g_npf; i++) {
        snprintf(zn[i], sizeof zn[i], "Synthetic/%s", g_pf[i].name);
        e[i].name = zn[i];
        e[i].data = g_pf[i].data;
        e[i].len = g_pf[i].len;
    }
    e[g_npf].name = "Synthetic/manifest.json";
    e[g_npf].data = (const uint8_t *)g_manifest;
    e[g_npf].len = sizeof g_manifest - 1u;
    e[g_npf].method = 8;
    e[g_npf + 1].name = "readme.txt";
    e[g_npf + 1].data = (const uint8_t *)"x";
    e[g_npf + 1].len = 1u;
    snprintf(path, sizeof path, "%s/pmod-pack.zip", g_out);
    CHECK(write_zip(path, e, (uint32_t)g_npf + 2u, 0) == 0, "pack zip: written");
    CHECK(present_modern_set_pack(path) == 0, "pack ZIP: loaded (%s)", present_modern_reason());
    check_pack_counts("pack ZIP");
    /* the referenced files */
    g_nfiles = 0;
    CHECK(pmod_manifest_files((const uint8_t *)g_manifest, sizeof g_manifest - 1u, on_file, NULL) == 10 &&
              g_nfiles == 10 && strcmp(g_files[0], "red.png") == 0 && strcmp(g_files[1], "blue.png") == 0 &&
              strcmp(g_files[2], "white.png") == 0 && strcmp(g_files[3], "mask.png") == 0 &&
              strcmp(g_files[4], "road.png") == 0 && strcmp(g_files[5], "missing.png") == 0 &&
              strcmp(g_files[6], "mat.png") == 0 && strcmp(g_files[7], "sheet.png") == 0 &&
              strcmp(g_files[8], "fonts/f.ttf") == 0 && strcmp(g_files[9], "x.png") == 0,
          "pmod_manifest_files: 10 names once each in order, the unsafe one left out (%d)", g_nfiles);
    CHECK(pmod_manifest_files((const uint8_t *)"{", 1u, on_file, NULL) == -1, "pmod_manifest_files: invalid JSON");
    /* back to the folder (the compositor's test) */
    CHECK(present_modern_set_pack(dir) == 0, "pack folder again");
}

/* ---- the compositor ------------------------------------------------------------------------------------------- */
#define CLASSIC 0x00123456u
static uint8_t g_rgb[768];
static uint32_t prgb(uint8_t i)
{
    return (uint32_t)g_rgb[3 * i] << 16 | (uint32_t)g_rgb[3 * i + 1] << 8 | g_rgb[3 * i + 2];
}

typedef struct Scene {
    int32_t W, H;
    uint8_t *scr;
    PresentFrame f;
} Scene;

/* regions (logical pixels) */
#define R1_L 10
#define R1_T 10
#define R1_R 50
#define R1_B 40
#define R2_L 100
#define R2_T 100
#define R3_L 200
#define R3_T 100
#define R4_L 300
#define R4_T 200
#define R5_L 400
#define R5_T 200

static void set_px(Scene *s, uint32_t *top, int32_t x, int32_t y, uint8_t idx, uint32_t word)
{
    s->scr[(size_t)y * (size_t)s->W + (size_t)x] = idx;
    top[(size_t)y * (size_t)s->W + (size_t)x] = word;
}

static void make_scene(Scene *s)
{
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint8_t pic7[8 * 4];
    uint8_t pic8[4 * 4];
    uint8_t pic9[4 * 4];
    uint8_t pic11[4 * 4];
    uint8_t ref[32 * 32];
    uint32_t tid;
    int32_t x;
    int32_t y;
    int i;
    s->W = W16_SCREEN_W;
    s->H = W16_SCREEN_H;
    s->scr = (uint8_t *)calloc((size_t)s->W * (size_t)s->H, 1u);
    for (i = 0; i < 256; i++) {
        g_rgb[3 * i] = (uint8_t)i;
        g_rgb[3 * i + 1] = (uint8_t)(i * 7);
        g_rgb[3 * i + 2] = (uint8_t)(255 - i);
    }
    memset(top, 0, (size_t)s->W * (size_t)s->H * sizeof(uint32_t));
    /* R1: MATERIAL(40); its right part's index differs (verification fails); its bottom rows not shown (the guard) */
    for (y = R1_T; y < R1_B; y++) {
        for (x = R1_L; x < R1_R; x++) {
            set_px(s, top, x, y, (uint8_t)(x < 40 ? 40 : 41), w16_prov_material(40u));
        }
    }
    /* R2: picture 7 (table 0), 8 x 4, its left half asset a0, its right half the animated a1 */
    memset(pic7, 50, sizeof pic7);
    (void)pmod_test_pic(0u, 7u, 0u, 8, 4, pic7);
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 8; x++) {
            set_px(s, top, R2_L + x, R2_T + y, 50u, w16_prov_pic(0u, (uint32_t)x, (uint32_t)y));
        }
    }
    /* R3: picture 8 (table 1) of bytes 60 shown as 61 through a substitution; the white asset tinted by the mask */
    memset(pic8, 60, sizeof pic8);
    (void)pmod_test_pic(1u, 8u, 0u, 4, 4, pic8);
    pmod_test_subst(60u, 61u);
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            set_px(s, top, R3_L + x, R3_T + y, 61u, w16_prov_pic(1u, (uint32_t)x, (uint32_t)y));
        }
    }
    /* R4: a road segment (picture 9, table 2) in the middle of terrain (a dictionary tile of index 80) */
    memset(pic9, 70, sizeof pic9);
    (void)pmod_test_pic(2u, 9u, 0u, 4, 4, pic9);
    memset(ref, 80, sizeof ref);
    tid = pmod_test_tile(0x1234u, 3, ref, 0u, NULL);
    for (y = -6; y < 10; y++) {
        for (x = -6; x < 10; x++) {
            if (x >= 0 && x < 4 && y >= 0 && y < 4) {
                set_px(s, top, R4_L + x, R4_T + y, 70u, w16_prov_pic(2u, (uint32_t)x, (uint32_t)y));
            } else {
                set_px(s, top, R4_L + x, R4_T + y, 80u,
                       w16_prov_tile(tid, (uint32_t)(x + 6) & 31u, (uint32_t)(y + 6) & 31u));
            }
        }
    }
    /* R5: a unit (picture 11, table 3) whose classic shape claims only its rectangle's centre 2 x 2; the rest of the
     * rectangle is terrain, which the Modern unit covers (correction 10.13) */
    memset(pic11, 90, sizeof pic11);
    (void)pmod_test_pic(3u, 11u, 0u, 4, 4, pic11);
    for (y = -2; y < 6; y++) {
        for (x = -2; x < 6; x++) {
            if (x >= 1 && x < 3 && y >= 1 && y < 3) {
                set_px(s, top, R5_L + x, R5_T + y, 90u, w16_prov_pic(3u, (uint32_t)x, (uint32_t)y));
            } else {
                set_px(s, top, R5_L + x, R5_T + y, 80u,
                       w16_prov_tile(tid, (uint32_t)(x + 2) & 31u, (uint32_t)(y + 2) & 31u));
            }
        }
    }
    s->f.w = s->W;
    s->f.h = s->H;
    s->f.px = (uint32_t *)calloc((size_t)s->W * (size_t)s->H, sizeof(uint32_t));
    for (y = 0; y < s->H; y++) {
        for (x = 0; x < s->W; x++) {
            s->f.px[(size_t)y * (size_t)s->W + (size_t)x] = prgb(s->scr[(size_t)y * (size_t)s->W + (size_t)x]);
        }
    }
    for (y = R1_B - 5; y < R1_B; y++) {
        for (x = R1_L; x < R1_R; x++) {
            s->f.px[(size_t)y * (size_t)s->W + (size_t)x] ^= 0x010101u;   /* not the screen: a skinned pixel */
        }
    }
}

/* what the compositor shows at logical (fx, fy) (CLASSIC: the classic pixel); 0 when only "drawn" is known */
static uint32_t expected(int32_t fx, int32_t fy, uint64_t t_ms, int exact, int *drawn)
{
    *drawn = 1;
    if (fx >= R1_L && fx < R1_R && fy >= R1_T && fy < R1_B) {
        if (fx >= 40 || fy >= R1_B - 5) {
            *drawn = 0;
            return CLASSIC;
        }
        return C_MAT & 0xFFFFFFu;
    }
    if (fx >= R2_L && fx < R2_L + 8 && fy >= R2_T && fy < R2_T + 4) {
        return fx < R2_L + 4 || (t_ms % 200u) < 100u ? 0xFF0000u : 0x0000FFu;
    }
    if (fx >= R3_L && fx < R3_L + 4 && fy >= R3_T && fy < R3_T + 4) {
        return fx == R3_L ? prgb(61u) : fx == R3_L + 3 ? 0xFFFFFFu : 0u;
    }
    if (fx >= R4_L - 6 && fx < R4_L + 10 && fy >= R4_T - 6 && fy < R4_T + 10) {
        int32_t dx = fx < R4_L ? R4_L - fx : fx >= R4_L + 4 ? fx - (R4_L + 3) : 0;
        int32_t dy = fy < R4_T ? R4_T - fy : fy >= R4_T + 4 ? fy - (R4_T + 3) : 0;
        int32_t d = dx > dy ? dx : dy;
        if (d == 0) {
            return exact ? C_GREEN & 0xFFFFFFu : 0u;
        }
        if (d <= 2) {
            return exact ? C_YELLOW & 0xFFFFFFu : 0u;
        }
    }
    if (fx >= R5_L && fx < R5_L + 4 && fy >= R5_T && fy < R5_T + 4) {
        return C_BLUE & 0xFFFFFFu;                 /* the claims and the covered terrain alike */
    }
    *drawn = 0;
    return CLASSIC;
}

static void compose_mode(Scene *s, const char *what, int32_t cw, int32_t ch, int policy, uint64_t t_ms)
{
    PresentLayout L;
    uint32_t *view = (uint32_t *)malloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
    PresentRect out;
    int32_t hx;
    int32_t hy;
    int32_t bad = 0;
    int32_t ndrawn = 0;
    int32_t first_bad_x = -1;
    int32_t first_bad_y = -1;
    uint32_t first_got = 0u;
    size_t i;
    present_layout_compute(&L, cw, ch, s->W, s->H, policy, PRESENT_NEAREST, PRESENT_SQUARE);
    for (i = 0; i < (size_t)cw * (size_t)ch; i++) {
        view[i] = CLASSIC;
    }
    out.l = 0;
    out.t = 0;
    out.r = cw;
    out.b = ch;
    pmod_set_time(t_ms * 1000u);
    pmod_compose(&s->f, view, cw, ch, &L, &out);
    for (hy = L.oy < 0 ? 0 : L.oy; hy < ch && hy < L.oy + L.sh; hy++) {
        int64_t ny = (2 * (int64_t)(hy - L.oy) + 1) * L.h * 32768;
        int32_t fy = (int32_t)(ny / (65536 * (int64_t)L.sh));
        for (hx = L.ox < 0 ? 0 : L.ox; hx < cw && hx < L.ox + L.sw; hx++) {
            int64_t nx = (2 * (int64_t)(hx - L.ox) + 1) * L.w * 32768;
            int32_t fx = (int32_t)(nx / (65536 * (int64_t)L.sw));
            int drawn;
            uint32_t e = expected(fx, fy, t_ms, L.sw == L.w && L.sh == L.h, &drawn);
            uint32_t g = view[(size_t)hy * (size_t)cw + (size_t)hx];
            int ok = e != 0u ? g == e : g != CLASSIC;
            ndrawn += drawn;
            if (!ok) {
                if (bad++ == 0) {
                    first_bad_x = fx;
                    first_bad_y = fy;
                    first_got = g;
                }
            }
        }
    }
    CHECK(bad == 0 && ndrawn > 0,
          "compose %s (%dx%d, scaled %dx%d at %d,%d) t %llu ms: %d pixels wrong (first logical %d,%d got %06X)", what,
          cw, ch, L.sw, L.sh, L.ox, L.oy, (unsigned long long)t_ms, bad, first_bad_x, first_bad_y,
          (unsigned)first_got);
    free(view);
}

static void test_compose(void)
{
    Scene s;
    PresentRect all;
    PresentRect due;
    PresentRect fr;
    PresentLayout L;
    const PmodCompStats *st;
    memset(&s, 0, sizeof s);
    CHECK(present_modern_prepare() == 0, "present_modern_prepare");
    present_modern_enable(1);
    CHECK(present_modern_active(), "Modern active (prepared, a pack, the switch on)");
    make_scene(&s);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    CHECK(pmod_take_redraw() == 1 && pmod_take_redraw() == 0, "the mirror made: one whole redraw");
    pmod_comp_stats_reset();
    compose_mode(&s, "integer 1x", s.W, s.H, PRESENT_INTEGER, 0u);
    st = pmod_comp_stats();
    CHECK(st->drawn > 0u && st->fallback == 10u * 25u, "stats: drawn %llu, fallback %llu (the failed verification)",
          (unsigned long long)st->drawn, (unsigned long long)st->fallback);
    compose_mode(&s, "integer 2x", 2 * s.W, 2 * s.H, PRESENT_INTEGER, 0u);
    compose_mode(&s, "fit", 1000, 700, PRESENT_FIT, 0u);
    compose_mode(&s, "fit small", 500, 400, PRESENT_FIT, 0u);
    compose_mode(&s, "1:1", s.W + 200, s.H + 100, PRESENT_ONE, 0u);
    /* the animation: a1 changes at 100 ms; the due rectangle covers it */
    compose_mode(&s, "integer 1x", s.W, s.H, PRESENT_INTEGER, 0u);
    CHECK(!pmod_anim_due(99999u, &due), "not due before the frame boundary");
    /* MODERN-23: held while the player acts: not due, nothing taken; due again at the release */
    pmod_anim_hold(1);
    present_layout_compute(&L, s.W, s.H, s.W, s.H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(pmod_anim_held() && !pmod_anim_due(100000u, &due) && present_rect_empty(&due) &&
              !pmod_anim_due(200000u, NULL) && !pmod_take_due(&L, &s.f, 200000u, &fr),
          "hold (MODERN-23): the asset's step not due and not taken while held");
    pmod_anim_hold(0);
    CHECK(!pmod_anim_held() && !pmod_anim_due(99999u, NULL), "hold (MODERN-23): released, the boundary unchanged");
    CHECK(pmod_anim_due(100000u, &due) && due.l <= R2_L + 4 && due.r >= R2_L + 8 && due.t <= R2_T &&
              due.b >= R2_T + 4,
          "due at 100 ms over the animated asset (%d,%d,%d,%d)", due.l, due.t, due.r, due.b);
    present_layout_compute(&L, s.W, s.H, s.W, s.H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    CHECK(pmod_take_due(&L, &s.f, 100000u, &fr) && fr.l <= R2_L + 4 && fr.r >= R2_L + 8 && !pmod_anim_due(100000u, NULL),
          "pmod_take_due: the frame rectangle, then not due");
    compose_mode(&s, "integer 1x", s.W, s.H, PRESENT_INTEGER, 100u);
    compose_mode(&s, "fit", 1000, 700, PRESENT_FIT, 150u);
    compose_mode(&s, "integer 2x", 2 * s.W, 2 * s.H, PRESENT_INTEGER, 200u);
    /* off: nothing drawn */
    present_modern_enable(0);
    {
        uint32_t *view = (uint32_t *)malloc((size_t)s.W * (size_t)s.H * sizeof(uint32_t));
        size_t i;
        int same = 1;
        PresentRect out = all;
        for (i = 0; i < (size_t)s.W * (size_t)s.H; i++) {
            view[i] = CLASSIC;
        }
        pmod_compose(&s.f, view, s.W, s.H, &L, &out);
        for (i = 0; i < (size_t)s.W * (size_t)s.H; i++) {
            same &= view[i] == CLASSIC;
        }
        CHECK(same && !present_modern_active() && !pmod_anim_due(1000000u, NULL),
              "Modern off: the view untouched, nothing due");
        free(view);
    }
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-15: the compose's memo ------------------------------------------------------------------------------- */
/* the whole view of cw x ch (fit) composed over CLASSIC into view; *st the compose's counters.  fresh: everything kept
 * forgotten first (pmod_comp_invalidate), the reference a compose without the memo gives */
static void memo_compose(Scene *s, int32_t cw, int32_t ch, uint32_t *view, int fresh, PmodCompStats *st)
{
    PresentLayout L;
    PresentRect out;
    size_t i;
    present_layout_compute(&L, cw, ch, s->W, s->H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    for (i = 0; i < (size_t)cw * (size_t)ch; i++) {
        view[i] = CLASSIC;
    }
    out.l = 0;
    out.t = 0;
    out.r = cw;
    out.b = ch;
    if (fresh) {
        pmod_comp_invalidate();
    }
    pmod_comp_stats_reset();
    pmod_set_time(0u);
    pmod_compose(&s->f, view, cw, ch, &L, &out);
    *st = *pmod_comp_stats();
}

/* the memo's compose (view m) against the reference's (view r): the same pixels and counters */
static void memo_same(const char *what, const uint32_t *m, const uint32_t *r, size_t n, const PmodCompStats *sm,
                      const PmodCompStats *sr)
{
    size_t i;
    size_t bad = 0u;
    for (i = 0u; i < n; i++) {
        bad += m[i] != r[i];
    }
    CHECK(bad == 0u && sm->drawn == sr->drawn && sm->fallback == sr->fallback && sm->unverified == sr->unverified,
          "memo, %s: the view as composed afresh (%u pixels differ; drawn %llu/%llu fallback %llu/%llu unverified "
          "%llu/%llu)",
          what, (unsigned)bad, (unsigned long long)sm->drawn, (unsigned long long)sr->drawn,
          (unsigned long long)sm->fallback, (unsigned long long)sr->fallback, (unsigned long long)sm->unverified,
          (unsigned long long)sr->unverified);
}

static void test_memo(void)
{
    Scene s;
    PresentRect all;
    PresentRect r5;
    PmodCompStats sr;
    PmodCompStats sm;
    const int32_t cw = 960;
    const int32_t ch = 720;
    uint32_t *vr = (uint32_t *)malloc((size_t)2 * cw * 2 * ch * sizeof(uint32_t));
    uint32_t *vm = (uint32_t *)malloc((size_t)2 * cw * 2 * ch * sizeof(uint32_t));
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    size_t n = (size_t)cw * (size_t)ch;
    int32_t x;
    int32_t y;
    uint8_t pic7[8 * 4];
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    CHECK(present_modern_active(), "memo: Modern active");
    make_scene(&s);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    /* the same screen presented again (a palette step's whole-screen present, nothing changed): the pixels kept */
    memo_compose(&s, cw, ch, vr, 1, &sr);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_same("the same screen again", vm, vr, n, &sm, &sr);
    CHECK(sm.reused > 0u && sm.reused < sm.drawn + sm.fallback + sm.unverified,
          "memo, the same screen again: kept pixels given (%llu), the animated asset composed again",
          (unsigned long long)sm.reused);
    /* the palette: the substituted colour of R3 (its tint) changes; the pixels that read it are composed again */
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
    for (y = 0; y < s.H; y++) {
        for (x = 0; x < s.W; x++) {
            s.f.px[(size_t)y * (size_t)s.W + (size_t)x] = prgb(s.scr[(size_t)y * (size_t)s.W + (size_t)x]);
        }
    }
    for (y = R1_B - 5; y < R1_B; y++) {
        for (x = R1_L; x < R1_R; x++) {
            s.f.px[(size_t)y * (size_t)s.W + (size_t)x] ^= 0x010101u;
        }
    }
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, cw, ch, vr, 1, &sr);
    memo_same("a palette change", vm, vr, n, &sm, &sr);
    {
        PresentLayout L;
        int32_t hx;
        int32_t hy;
        present_layout_compute(&L, cw, ch, s.W, s.H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
        hx = L.ox + (int32_t)(((int64_t)R3_L * 2 + 1) * L.sw / (2 * s.W));
        hy = L.oy + (int32_t)(((int64_t)R3_T * 2 + 1) * L.sh / (2 * s.H));
        CHECK(vm[(size_t)hy * (size_t)cw + (size_t)hx] == prgb(61u) && sm.reused > 0u,
              "memo, a palette change: the tint shows the new colour (%06X, want %06X), other pixels kept",
              (unsigned)vm[(size_t)hy * (size_t)cw + (size_t)hx], (unsigned)prgb(61u));
    }
    /* the mirror: R5's unit goes (its claims become terrain); a present of its rectangle */
    for (y = 1; y < 3; y++) {
        for (x = 1; x < 3; x++) {
            uint32_t tw = top[(size_t)(R5_T) * (size_t)s.W + (size_t)(R5_L - 2)];
            set_px(&s, top, R5_L + x, R5_T + y, 80u, tw);
            s.f.px[(size_t)(R5_T + y) * (size_t)s.W + (size_t)(R5_L + x)] = prgb(80u);
        }
    }
    r5.l = R5_L - 2;
    r5.t = R5_T - 2;
    r5.r = R5_L + 6;
    r5.b = R5_T + 6;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &r5);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, cw, ch, vr, 1, &sr);
    memo_same("a mirror change (a unit gone)", vm, vr, n, &sm, &sr);
    CHECK(sm.reused > 0u, "memo, a mirror change of picture and tile pixels: the pixels away from it kept, %llu",
          (unsigned long long)sm.reused);
    /* the mirror: one of R1's MATERIAL pixels takes another index (a blink over a material: local) */
    memo_compose(&s, cw, ch, vm, 0, &sm);
    s.scr[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = 42u;
    s.f.px[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = prgb(42u);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, cw, ch, vr, 1, &sr);
    memo_same("a material pixel's index changed", vm, vr, n, &sm, &sr);
    CHECK(sm.reused > 0u, "memo, a material pixel's index changed: the pixels away from it kept, %llu",
          (unsigned long long)sm.reused);
    /* the mirror: that pixel takes another material (its word changes: not local; MODERN-27: its pixel and LOCAL_RAD
     * around forgotten, and the chrome elements whose extents it altered: none here) */
    memo_compose(&s, cw, ch, vm, 0, &sm);
    top[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = w16_prov_material(41u);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, cw, ch, vr, 1, &sr);
    memo_same("a material pixel's word changed", vm, vr, n, &sm, &sr);
    CHECK(sm.reused > 0u, "memo, a material pixel's word changed: the pixels away from it kept (MODERN-27), %llu",
          (unsigned long long)sm.reused);
    /* the probes' tables: picture 7 read again with other bytes (its claims no longer verify) */
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memset(pic7, 51, sizeof pic7);
    (void)pmod_test_pic(0u, 7u, 0u, 8, 4, pic7);
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, cw, ch, vr, 1, &sr);
    memo_same("a picture's bytes changed", vm, vr, n, &sm, &sr);
    CHECK(sm.reused == 0u && sm.fallback > 0u, "memo, a picture's bytes changed: nothing kept (%llu)",
          (unsigned long long)sm.reused);
    memset(pic7, 50, sizeof pic7);
    (void)pmod_test_pic(0u, 7u, 0u, 8, 4, pic7);
    /* a resize: another client */
    memo_compose(&s, cw, ch, vm, 0, &sm);
    memo_compose(&s, 2 * cw, 2 * ch, vm, 0, &sm);
    memo_compose(&s, 2 * cw, 2 * ch, vr, 1, &sr);
    memo_same("a resize", vm, vr, (size_t)4 * n, &sm, &sr);
    CHECK(sm.reused == 0u, "memo, a resize: nothing kept (%llu)", (unsigned long long)sm.reused);
    memo_compose(&s, 2 * cw, 2 * ch, vm, 0, &sm);
    CHECK(sm.reused > 0u, "memo, after the resize: kept again (%llu)", (unsigned long long)sm.reused);
    /* a pack change (what the loader calls) */
    pmod_comp_reset();
    memo_compose(&s, 2 * cw, 2 * ch, vm, 0, &sm);
    memo_same("a pack change", vm, vr, (size_t)4 * n, &sm, &sr);
    CHECK(sm.reused == 0u, "memo, a pack change: nothing kept (%llu)", (unsigned long long)sm.reused);
    /* a live switch: Modern off (nothing kept) and on again */
    present_modern_enable(0);
    present_modern_enable(1);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    memo_compose(&s, 2 * cw, 2 * ch, vm, 0, &sm);
    memo_same("a live switch off and on", vm, vr, (size_t)4 * n, &sm, &sr);
    CHECK(sm.reused == 0u, "memo, a live switch: nothing kept (%llu)", (unsigned long long)sm.reused);
    /* the caches (the sample planes and caches, the claims, the glyph neighbours, the opaque picture path) against
     * none: made, then given, at the clients above and at one smaller than the screen (several screen pixels a client
     * pixel: the boxes of taps), and after a palette change */
    {
        static const int32_t sz[4][2] = {{960, 720}, {1920, 1440}, {256, 192}, {256, 192}};
        char what[96];
        int k;
        int pass;
        for (k = 0; k < 4; k++) {
            if (k == 3) {
                g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x33u);
                pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
            }
            pmod_test_caches(0);
            memo_compose(&s, sz[k][0], sz[k][1], vr, 1, &sr);
            pmod_test_caches(1);
            for (pass = 0; pass < 2; pass++) {
                memo_compose(&s, sz[k][0], sz[k][1], vm, 0, &sm);
                snprintf(what, sizeof what, "the caches against none, %dx%d%s, %s", (int)sz[k][0], (int)sz[k][1],
                         k == 3 ? " after a palette change" : "", pass == 0 ? "made" : "given");
                memo_same(what, vm, vr, (size_t)sz[k][0] * (size_t)sz[k][1], &sm, &sr);
            }
        }
    }
    present_modern_enable(0);
    free(vr);
    free(vm);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-24: the compose's rows in bands (pmod_test_par) ------------------------------------------------------
 * The bands (each a screen tile row in tests) composed last first on this thread against the rows in order: the same
 * view, counters, due set and terrain step, composed afresh and with the memo, at several clients and after a palette
 * change.  host_par_run's threads run the same bands in any order (pmod_comp.c compose_body). */
static void par_pair(const char *what, Scene *s, int32_t cw, int32_t ch, uint32_t *vp, uint32_t *vs, int fresh)
{
    PmodCompStats sp;
    PmodCompStats ss;
    PresentRect dp;
    PresentRect ds;
    PresentRect tp;
    PresentRect ts;
    int ap;
    int as;
    int np;
    int ns;
    size_t i;
    size_t bad = 0u;
    size_t n = (size_t)cw * (size_t)ch;
    pmod_test_par(0);
    memo_compose(s, cw, ch, vs, 1, &ss);
    memset(&ds, 0, sizeof ds);
    as = pmod_anim_due(100000u, &ds);
    ns = pmod_anim_terrain(vs, cw, ch, 5000000u, &ts);
    pmod_test_par(1);
    memo_compose(s, cw, ch, vp, fresh, &sp);
    memset(&dp, 0, sizeof dp);
    ap = pmod_anim_due(100000u, &dp);
    np = pmod_anim_terrain(vp, cw, ch, 5000000u, &tp);
    pmod_test_par(0);
    for (i = 0u; i < n; i++) {
        bad += vp[i] != vs[i];
    }
    CHECK(bad == 0u && sp.drawn == ss.drawn && sp.fallback == ss.fallback && sp.unverified == ss.unverified &&
              (!fresh || sp.reused == ss.reused) && sp.par_composes == 1u && sp.par_bands > 1u &&
              ss.par_composes == 0u,
          "bands (MODERN-24), %s: the view of the rows in order (%u pixels differ; drawn %llu/%llu fallback %llu/%llu "
          "unverified %llu/%llu reused %llu/%llu; %llu bands)",
          what, (unsigned)bad, (unsigned long long)sp.drawn, (unsigned long long)ss.drawn,
          (unsigned long long)sp.fallback, (unsigned long long)ss.fallback, (unsigned long long)sp.unverified,
          (unsigned long long)ss.unverified, (unsigned long long)sp.reused, (unsigned long long)ss.reused,
          (unsigned long long)sp.par_bands);
    CHECK(ap == as && dp.l == ds.l && dp.t == ds.t && dp.r == ds.r && dp.b == ds.b && np == ns &&
              (!np || (tp.l == ts.l && tp.t == ts.t && tp.r == ts.r && tp.b == ts.b)),
          "bands (MODERN-24), %s: the due set (%d %d,%d,%d,%d / %d %d,%d,%d,%d) and the terrain step (%d / %d) of the "
          "rows in order",
          what, ap, dp.l, dp.t, dp.r, dp.b, as, ds.l, ds.t, ds.r, ds.b, np, ns);
}

/* the frame's pixels from the screen's indices and the palette, R1's skinned rows kept (as make_scene) */
static void par_frame(Scene *s)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < s->W * s->H; x++) {
        s->f.px[x] = prgb(s->scr[x]);
    }
    for (y = R1_B - 5; y < R1_B; y++) {
        for (x = R1_L; x < R1_R; x++) {
            s->f.px[(size_t)y * (size_t)s->W + (size_t)x] ^= 0x010101u;
        }
    }
}

static void test_par(void)
{
    Scene s;
    PresentRect all;
    static const int32_t sz[5][2] = {{960, 720}, {1920, 1440}, {2560, 1529}, {256, 192}, {640, 480}};
    uint32_t *vp = (uint32_t *)malloc((size_t)2560 * 1529 * sizeof(uint32_t));
    uint32_t *vs = (uint32_t *)malloc((size_t)2560 * 1529 * sizeof(uint32_t));
    char what[96];
    int k;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    CHECK(present_modern_active(), "bands (MODERN-24): Modern active");
    make_scene(&s);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    for (k = 0; k < 5; k++) {
        snprintf(what, sizeof what, "%dx%d afresh", (int)sz[k][0], (int)sz[k][1]);
        par_pair(what, &s, sz[k][0], sz[k][1], vp, vs, 1);
    }
    /* with the memo: the same screen again, then a palette change (the pixels that read it composed again) */
    par_pair("1920x1440 the memo's", &s, 1920, 1440, vp, vs, 0);
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
    par_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    pmod_test_par(1);
    {
        PmodCompStats st;
        memo_compose(&s, 1920, 1440, vp, 0, &st);   /* the memo's words as the bands leave them */
    }
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
    par_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    par_pair("1920x1440 the memo's after a palette change", &s, 1920, 1440, vp, vs, 0);
    /* without the caches (each pixel's own composite) */
    pmod_test_caches(0);
    par_pair("2560x1529 without the caches", &s, 2560, 1529, vp, vs, 1);
    pmod_test_caches(1);
    /* real threads (civ64.exe's pool, host_headless_par): the bands taken in any order by 8 threads, the caches made
     * afresh (pmod_comp_reset) and given, several times: the view and counters of one thread */
    for (k = 0; k < 3; k++) {
        int it;
        for (it = 0; it < 4; it++) {
            PmodCompStats sp;
            PmodCompStats ss;
            size_t i;
            size_t bad = 0u;
            size_t n = (size_t)sz[k][0] * (size_t)sz[k][1];
            host_headless_par(0);
            pmod_comp_reset();
            memo_compose(&s, sz[k][0], sz[k][1], vs, 1, &ss);
            host_headless_par(8);
            if (it < 2) {
                pmod_comp_reset();              /* the caches made by the bands */
            }
            memo_compose(&s, sz[k][0], sz[k][1], vp, 1, &sp);
            host_headless_par(0);
            for (i = 0u; i < n; i++) {
                bad += vp[i] != vs[i];
            }
            CHECK(bad == 0u && sp.drawn == ss.drawn && sp.fallback == ss.fallback && sp.unverified == ss.unverified &&
                      sp.par_composes == 1u && sp.par_bands > 8u && ss.par_composes == 0u,
                  "bands (MODERN-24) on 8 threads, %dx%d, %s, run %d: the view of one thread (%u pixels differ; drawn "
                  "%llu/%llu, %llu bands)",
                  (int)sz[k][0], (int)sz[k][1], it < 2 ? "the caches afresh" : "the caches given", it, (unsigned)bad,
                  (unsigned long long)sp.drawn, (unsigned long long)ss.drawn, (unsigned long long)sp.par_bands);
        }
    }
    /* MODERN-26: the compose begun on the pool (pmod_compose_start: the caller's thread goes on while 8 threads
     * compose; 256 x 192 is one band) and ended by pmod_compose_take: the view and counters of one thread */
    for (k = 0; k < 5; k++) {
        PresentLayout L;
        PresentRect out;
        PmodCompStats ss;
        PmodCompStats sp;
        size_t i;
        size_t bad = 0u;
        size_t n = (size_t)sz[k][0] * (size_t)sz[k][1];
        int started;
        int took;
        host_headless_par(0);
        pmod_comp_reset();
        memo_compose(&s, sz[k][0], sz[k][1], vs, 1, &ss);
        host_headless_par(8);
        host_headless_par_async(1);
        pmod_comp_reset();
        present_layout_compute(&L, sz[k][0], sz[k][1], s.W, s.H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
        for (i = 0u; i < n; i++) {
            vp[i] = CLASSIC;
        }
        out.l = 0;
        out.t = 0;
        out.r = sz[k][0];
        out.b = sz[k][1];
        pmod_comp_invalidate();
        pmod_comp_stats_reset();
        pmod_set_time(0u);
        started = pmod_compose_start(&s.f, vp, sz[k][0], sz[k][1], &L, &out);
        while (pmod_compose_busy()) {
        }
        took = pmod_compose_take(&out);
        sp = *pmod_comp_stats();
        host_headless_par_async(0);
        host_headless_par(0);
        for (i = 0u; i < n; i++) {
            bad += vp[i] != vs[i];
        }
        CHECK(started == 1 && took == 1 && pmod_compose_take(&out) == 0 && bad == 0u && sp.drawn == ss.drawn &&
                  sp.fallback == ss.fallback && sp.unverified == ss.unverified && sp.par_composes == 1u,
              "the compose begun on the pool (MODERN-26), %dx%d: the view of one thread (begun %d, ended %d, %u pixels "
              "differ; drawn %llu/%llu, %llu bands)",
              (int)sz[k][0], (int)sz[k][1], started, took, (unsigned)bad, (unsigned long long)sp.drawn,
              (unsigned long long)ss.drawn, (unsigned long long)sp.par_bands);
    }
    /* MODERN-27: a compose under pmod_compose_small_par (an animation step's job in the tick: under PAR_MIN_PX, in
     * bands of whole frame rows on 8 threads with the caller's): the view and counters of one thread */
    {
        static const int32_t sm[3][2] = {{256, 192}, {160, 120}, {640, 96}};
        for (k = 0; k < 3; k++) {
            PmodCompStats ss;
            PmodCompStats sp;
            size_t i;
            size_t bad = 0u;
            size_t n = (size_t)sm[k][0] * (size_t)sm[k][1];
            host_headless_par(0);
            pmod_comp_reset();
            memo_compose(&s, sm[k][0], sm[k][1], vs, 1, &ss);
            host_headless_par(8);
            pmod_comp_reset();
            pmod_compose_small_par(1);
            memo_compose(&s, sm[k][0], sm[k][1], vp, 1, &sp);
            pmod_compose_small_par(0);
            host_headless_par(0);
            for (i = 0u; i < n; i++) {
                bad += vp[i] != vs[i];
            }
            CHECK(bad == 0u && sp.drawn == ss.drawn && sp.fallback == ss.fallback && sp.unverified == ss.unverified &&
                      sp.par_composes == 1u && sp.par_bands > 1u && ss.par_composes == 0u,
                  "a small compose on the pool's threads (MODERN-27 pmod_compose_small_par), %dx%d: the view of one "
                  "thread (%u pixels differ; drawn %llu/%llu, %llu bands)",
                  (int)sm[k][0], (int)sm[k][1], (unsigned)bad, (unsigned long long)sp.drawn,
                  (unsigned long long)ss.drawn, (unsigned long long)sp.par_bands);
        }
    }
    pmod_test_stop_min(1);                      /* MODERN-27: the stops at once */
    /* MODERN-27 (item 5): the compose begun on the pool stopped at once (pmod_compose_stop: its bands not yet begun
     * left out), the client rows of the frame rows left out scaled afresh (CLASSIC here) from one row above them (a
     * composed one, as a job's scale may reach) and composed again: the view of one thread, whichever bands ran */
    {
        int partial = 0;
        int runs = 0;
        for (k = 0; k < 5; k++) {
            int it;
            for (it = 0; it < 4; it++) {
                PresentLayout L;
                PresentRect out;
                PmodCompStats ss;
                size_t i;
                size_t bad = 0u;
                size_t n = (size_t)sz[k][0] * (size_t)sz[k][1];
                int32_t rest = -2;
                int32_t hy0 = -1;
                int started;
                int took;
                host_headless_par(0);
                pmod_comp_reset();
                memo_compose(&s, sz[k][0], sz[k][1], vs, 1, &ss);
                host_headless_par(8);
                host_headless_par_async(1);
                pmod_comp_reset();
                present_layout_compute(&L, sz[k][0], sz[k][1], s.W, s.H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
                for (i = 0u; i < n; i++) {
                    vp[i] = CLASSIC;
                }
                out.l = 0;
                out.t = 0;
                out.r = sz[k][0];
                out.b = sz[k][1];
                pmod_comp_invalidate();
                pmod_comp_stats_reset();
                pmod_set_time(0u);
                started = pmod_compose_start(&s.f, vp, sz[k][0], sz[k][1], &L, &out);
                pmod_compose_stop(&rest);
                took = pmod_compose_take(&out);
                host_headless_par_async(0);
                host_headless_par(0);
                runs++;
                if (took && rest >= 0) {
                    PresentRect r2;
                    int32_t hy;
                    for (hy = L.oy; hy < L.oy + L.sh && hy0 < 0; hy++) {
                        int64_t ny = (2 * (int64_t)(hy - L.oy) + 1) * L.h * 32768;
                        if ((int32_t)(ny / (65536 * (int64_t)L.sh)) >= rest) {
                            hy0 = hy > 0 ? hy - 1 : 0;
                        }
                    }
                    if (hy0 >= 0) {
                        for (i = (size_t)hy0 * (size_t)sz[k][0]; i < n; i++) {
                            vp[i] = CLASSIC;
                        }
                        r2.l = 0;
                        r2.t = hy0;
                        r2.r = sz[k][0];
                        r2.b = sz[k][1];
                        pmod_set_time(0u);
                        pmod_compose(&s.f, vp, sz[k][0], sz[k][1], &L, &r2);
                        partial++;
                    }
                }
                for (i = 0u; i < n; i++) {
                    bad += vp[i] != vs[i];
                }
                CHECK(started == 1 && took == 1 && (rest == -1 || (rest >= 0 && hy0 >= 0 && out.b <= hy0 + 1)) &&
                          bad == 0u,
                      "the compose begun on the pool stopped at once (MODERN-27), %dx%d, run %d: the view of one "
                      "thread (begun %d, ended %d, rows from frame row %d again, %u pixels differ)",
                      (int)sz[k][0], (int)sz[k][1], it, started, took, (int)rest, (unsigned)bad);
            }
        }
        printf("stopped composes: %d of %d left bands out (informational)\n", partial, runs);
    }
    /* MODERN-27 (item 5): a pass's form on the pool, pmod_compose_start_scaled: the frame's rows scaled in the bands
     * (nearest and sharp; whole frame rows each); stopped at once or a moment on, the rows of the bands left out
     * untouched, then those frame rows begun again (composed here): the view of present_scale and one thread's
     * compose */
    {
        int partial = 0;
        int runs = 0;
        for (k = 0; k < 5; k++) {
            int it;
            for (it = 0; it < 4; it++) {
                PresentLayout L;
                PresentScaler sc;
                PresentRect fr;
                PresentRect out;
                PresentRect ref;
                size_t i;
                size_t bad = 0u;
                size_t moved = 0u;
                size_t n = (size_t)sz[k][0] * (size_t)sz[k][1];
                int32_t rest = -2;
                int started;
                int took;
                present_layout_compute(&L, sz[k][0], sz[k][1], s.W, s.H, PRESENT_FIT,
                                       (it & 1) != 0 ? PRESENT_SHARP : PRESENT_NEAREST, PRESENT_SQUARE);
                memset(&sc, 0, sizeof sc);
                present_scaler_set(&sc, &L);
                fr.l = 0;
                fr.t = 0;
                fr.r = s.W;
                fr.b = s.H;
                host_headless_par(0);
                pmod_comp_reset();
                for (i = 0u; i < n; i++) {
                    vs[i] = CLASSIC;
                }
                present_scale(&sc, s.f.px, vs, &fr, &ref);
                pmod_comp_invalidate();
                pmod_comp_stats_reset();
                pmod_set_time(0u);
                pmod_compose(&s.f, vs, sz[k][0], sz[k][1], &L, &ref);
                host_headless_par(8);
                host_headless_par_async(1);
                pmod_comp_reset();
                for (i = 0u; i < n; i++) {
                    vp[i] = CLASSIC;
                }
                pmod_comp_invalidate();
                pmod_comp_stats_reset();
                pmod_set_time(0u);
                started = pmod_compose_start_scaled(&s.f, vp, sz[k][0], sz[k][1], &sc, &fr, &out);
                if (it >= 2) {
                    volatile unsigned spin;             /* a moment on: bands halted between their rows */
                    for (spin = 0u; spin < 30000u * (unsigned)(it - 1 + k); spin++) {
                    }
                }
                pmod_compose_stop(&rest);
                took = pmod_compose_take(&out);
                host_headless_par_async(0);
                runs++;
                if (took && rest >= 0) {
                    PresentRect fr2 = fr;
                    PresentRect o3;
                    for (i = (size_t)out.b * (size_t)sz[k][0]; i < n; i++) {
                        moved += vp[i] != CLASSIC;
                    }
                    fr2.t = rest;
                    pmod_set_time(0u);
                    (void)pmod_compose_start_scaled(&s.f, vp, sz[k][0], sz[k][1], &sc, &fr2, &o3);   /* here */
                    partial++;
                }
                host_headless_par(0);
                for (i = 0u; i < n; i++) {
                    bad += vp[i] != vs[i];
                }
                present_scaler_free(&sc);
                CHECK(started == 1 && took == 1 && moved == 0u && bad == 0u,
                      "the pass's compose on the pool, its rows scaled in its bands (MODERN-27), %dx%d, %s, run %d, "
                      "stopped: the rows of the bands left out untouched (%u moved), then composed: "
                      "the view of present_scale and one thread (begun %d, ended %d, from frame row %d, %u pixels differ)",
                      (int)sz[k][0], (int)sz[k][1], (it & 1) != 0 ? "sharp" : "nearest", it, (unsigned)moved,
                      started, took, (int)rest, (unsigned)bad);
            }
        }
        printf("stopped scaled composes: %d of %d left bands out (informational)\n", partial, runs);
    }
    pmod_test_stop_min(0);
    present_modern_enable(0);
    free(vp);
    free(vs);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-44 (the audit's F6): the cover scan of the mirror's changed rows only (pmod_comp.c g_cvr) -------------
 * On 8 threads the 640 x 480 frame's claims are found in bands and kept.  A change of the screen's words in a few rows
 * (R4's road and terrain copied 40 pixels right, R5's unit's claims made terrain) presented: the next compose finds
 * again only the bands holding those rows (pmod_test_cover_rows) and shows what a compose afresh (every band) shows. */
static void test_cover_rows(void)
{
    Scene s;
    PresentRect all;
    PresentRect chg;
    PmodCompStats sp;
    PmodCompStats ss;
    uint32_t *top;
    uint32_t *vp = (uint32_t *)malloc((size_t)960 * 720 * sizeof(uint32_t));
    uint32_t *vs = (uint32_t *)malloc((size_t)960 * 720 * sizeof(uint32_t));
    uint32_t n0;
    uint32_t n1;
    int32_t bands = -1;
    int32_t x;
    int32_t y;
    size_t i;
    size_t bad = 0u;
    size_t moved = 0u;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    CHECK(present_modern_active(), "the cover scan's rows (MODERN-44): Modern active");
    make_scene(&s);
    top = w16_prov_store_top(w16_prov_screen_store());
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    host_headless_par(8);
    pmod_comp_reset();
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    memo_compose(&s, 960, 720, vp, 1, &sp);     /* every band found, the claims kept */
    n0 = pmod_test_cover_rows(NULL);
    for (y = -6; y < 10; y++) {
        for (x = -6; x < 10; x++) {
            size_t o = (size_t)(R4_T + y) * (size_t)s.W + (size_t)(R4_L + x);
            s.scr[o + 40u] = s.scr[o];
            top[o + 40u] = top[o];
        }
    }
    for (y = 1; y < 3; y++) {
        for (x = 1; x < 3; x++) {
            size_t o = (size_t)(R5_T + y) * (size_t)s.W + (size_t)(R5_L - 1);   /* a terrain word of index 80 */
            set_px(&s, top, R5_L + x, R5_T + y, 80u, top[o]);
        }
    }
    par_frame(&s);
    chg.l = R4_L - 6;
    chg.t = R4_T - 6;
    chg.r = R5_L + 6;
    chg.b = R4_T + 10;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &chg);
    (void)pmod_take_redraw();
    memcpy(vs, vp, (size_t)960 * 720 * sizeof(uint32_t));
    memo_compose(&s, 960, 720, vp, 0, &sp);     /* the changed rows' bands found again */
    n1 = pmod_test_cover_rows(&bands);
    for (i = 0u; i < (size_t)960 * 720; i++) {
        moved += vp[i] != vs[i];
    }
    pmod_comp_reset();
    memo_compose(&s, 960, 720, vs, 1, &ss);     /* every band */
    host_headless_par(0);
    for (i = 0u; i < (size_t)960 * 720; i++) {
        bad += vp[i] != vs[i];
    }
    CHECK(n1 == n0 + 1u && bands >= 1 && bands <= 3 && moved > 0u && bad == 0u,
          "the cover scan's rows (MODERN-44): after a change in rows %d..%d the bands holding them found again (%u "
          "partial scans, %d bands) show what every band shows (%u pixels changed, %u differ)",
          (int)chg.t, (int)chg.b, (unsigned)(n1 - n0), (int)bands, (unsigned)moved, (unsigned)bad);
    present_modern_enable(0);
    free(vp);
    free(vs);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-44 (the DOS -> Modern switch's stale zoom layer, X stale 2): the mirror at a new size stays valid ------
 * The windowless frame changes the screen's height (2579 x 1569 -> 1549 in the probe); the mirror made again at the
 * new size by a present without a palette stays valid, so the zoom layer's reads in the core's view
 * (pmod_mirror_word_at) find the words at once (they found none until the next present, and the pixels the layer
 * kept so stayed until a zoom).  A read while the mirror is not valid (Modern off: pmod_comp_invalidate frees it)
 * forgets the layer's kept pixels once more when it is valid again (pmod_map_epoch); without such a read only the
 * new mirror's own change does. */
static void test_mirror_size(void)
{
    Scene s;
    PresentRect all;
    uint32_t w0;
    uint32_t w1;
    uint32_t wn;
    uint32_t e0;
    uint32_t d_read;
    uint32_t d_none;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    CHECK(present_modern_active(), "the mirror's new size (MODERN-44): Modern active");
    make_scene(&s);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_comp_reset();
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    w0 = pmod_mirror_word_at(R2_L + 1, R2_T + 1);
    all.b = s.H - 2;
    pmod_on_core_present(s.scr, s.W, s.H - 2, NULL, &all);
    w1 = pmod_mirror_word_at(R2_L + 1, R2_T + 1);
    (void)pmod_take_redraw();
    CHECK(w0 != W16_PROV_NONE && w1 == w0,
          "the mirror's new size (MODERN-44): after a present 2 rows shorter without a palette the mirror's word at "
          "%d,%d is still found (%08X, before %08X)", R2_L + 1, R2_T + 1, (unsigned)w1, (unsigned)w0);
    all.b = s.H;
    /* not valid (Modern off), read, valid again */
    present_modern_enable(0);
    pmod_comp_invalidate();
    present_modern_enable(1);
    e0 = pmod_map_epoch();
    wn = pmod_mirror_word_at(R2_L + 1, R2_T + 1);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    d_read = pmod_map_epoch() - e0;
    w1 = pmod_mirror_word_at(R2_L + 1, R2_T + 1);
    (void)pmod_take_redraw();
    /* not valid, nothing read, valid again */
    present_modern_enable(0);
    pmod_comp_invalidate();
    present_modern_enable(1);
    e0 = pmod_map_epoch();
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    d_none = pmod_map_epoch() - e0;
    (void)pmod_take_redraw();
    CHECK(wn == W16_PROV_NONE && w1 == w0 && d_read == d_none + 1u && d_none >= 1u,
          "the mirror's new size (MODERN-44): a read while the mirror is not valid finds no word (%08X) and its "
          "kept pixels are forgotten once more when it is valid again (epoch steps %u with the read, %u without; "
          "the word then %08X)", (unsigned)wn, (unsigned)d_read, (unsigned)d_none, (unsigned)w1);
    present_modern_enable(0);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-18: the palette's pass (pmod_pal_jobs) -------------------------------------------------------------- */
/* the jobs' client pixels (those whose sample falls in a job, and one more each way) composed over CLASSIC into view;
 * the rest of view stays as the compose before left it (present.c's pass composes only the jobs) */
static void pal_compose_jobs(Scene *s, int32_t cw, int32_t ch, uint32_t *view, const PresentRect *jobs, int n)
{
    PresentLayout L;
    int k;
    present_layout_compute(&L, cw, ch, s->W, s->H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    pmod_set_time(0u);
    for (k = 0; k < n; k++) {
        PresentRect o;
        int32_t x;
        int32_t y;
        o.l = L.ox + (int32_t)((int64_t)jobs[k].l * L.sw / L.w) - 1;
        o.t = L.oy + (int32_t)((int64_t)jobs[k].t * L.sh / L.h) - 1;
        o.r = L.ox + (int32_t)(((int64_t)jobs[k].r * L.sw + L.w - 1) / L.w) + 1;
        o.b = L.oy + (int32_t)(((int64_t)jobs[k].b * L.sh + L.h - 1) / L.h) + 1;
        o.l = o.l < 0 ? 0 : o.l;
        o.t = o.t < 0 ? 0 : o.t;
        o.r = o.r > cw ? cw : o.r;
        o.b = o.b > ch ? ch : o.b;
        for (y = o.t; y < o.b; y++) {
            for (x = o.l; x < o.r; x++) {
                view[(size_t)y * (size_t)cw + (size_t)x] = CLASSIC;
            }
        }
        pmod_compose(&s->f, view, cw, ch, &L, &o);
    }
}

static int pal_jobs_of(Scene *s, int32_t cw, int32_t ch, PresentRect *jobs, int max)
{
    PresentLayout L;
    present_layout_compute(&L, cw, ch, s->W, s->H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    return pmod_pal_jobs(&s->f, cw, ch, &L, 0, jobs, max);
}

/* the frame's pixels from the screen's indices and the palette */
static void pal_frame(Scene *s)
{
    int32_t i;
    for (i = 0; i < s->W * s->H; i++) {
        s->f.px[i] = prgb(s->scr[i]);
    }
}

static uint64_t g_pal_tiles;           /* MODERN-22: the screen tiles the last pass (pal_step, pal_quiet) looked at */

/* one pass as present.c makes it: the jobs (or, refused, the whole view) composed into vm, then the reference (a fresh
 * whole compose) into vr: the same view.  The jobs' count (-1 refused); *area their frame pixels */
static int pal_step(Scene *s, const char *what, int32_t cw, int32_t ch, uint32_t *vm, uint32_t *vr, int max,
                    uint64_t *area)
{
    static PresentRect jobs[512];
    PmodCompStats st;
    size_t i;
    size_t bad = 0u;
    uint64_t t0 = pmod_comp_stats()->pal_tiles;
    int nj = pal_jobs_of(s, cw, ch, jobs, max);
    int k;
    g_pal_tiles = pmod_comp_stats()->pal_tiles - t0;
    *area = 0u;
    for (k = 0; k < nj; k++) {
        *area += (uint64_t)(jobs[k].r - jobs[k].l) * (uint64_t)(jobs[k].b - jobs[k].t);
    }
    if (nj < 0) {
        memo_compose(s, cw, ch, vm, 0, &st);
    } else if (nj > 0) {
        pal_compose_jobs(s, cw, ch, vm, jobs, nj);
    }
    if (nj >= 2 && nj == max) {
        CHECK(jobs[nj - 1].l == 0 && jobs[nj - 1].r == s->W && jobs[nj - 1].b == s->H,
              "pal jobs, %s: more runs than room, the last job covers the rest (%d,%d,%d,%d)", what,
              (int)jobs[nj - 1].l, (int)jobs[nj - 1].t, (int)jobs[nj - 1].r, (int)jobs[nj - 1].b);
    }
    memo_compose(s, cw, ch, vr, 1, &st);
    for (i = 0u; i < (size_t)cw * (size_t)ch; i++) {
        bad += vm[i] != vr[i];
    }
    CHECK(bad == 0u, "pal jobs, %s: the jobs (%d, %llu frame pixels) give the view a whole compose gives (%u pixels "
          "differ)", what, nj, (unsigned long long)*area, (unsigned)bad);
    return nj;
}

static void test_pal_jobs(void)
{
    Scene s;
    PresentRect all;
    PresentRect jobs[4];
    PmodCompStats sm;
    const int32_t cw = 960;
    const int32_t ch = 720;
    size_t n = (size_t)cw * (size_t)ch;
    uint32_t *vr = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *vm = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint64_t whole;
    uint64_t area = 0u;
    int nj;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    make_scene(&s);
    whole = (uint64_t)s.W * (uint64_t)s.H;
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    memo_compose(&s, cw, ch, vm, 1, &sm);
    /* nothing changed: only what reads the time (the animated asset) */
    nj = pal_step(&s, "nothing changed", cw, ch, vm, vr, 512, &area);
    CHECK(nj >= 0 && area < whole, "pal jobs: nothing changed, not every pixel (%d, %llu)", nj,
          (unsigned long long)area);
    /* a palette step: the tint's colour 61 changes (the scene's other colours stay) */
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    pmod_comp_stats_reset();
    nj = pal_step(&s, "a palette step", cw, ch, vm, vr, 512, &area);
    CHECK(nj > 0 && area < whole / 2u, "pal jobs: a palette step, %d jobs over %llu of %llu frame pixels", nj,
          (unsigned long long)area, (unsigned long long)whole);
    /* the same with room for two jobs */
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    nj = pal_step(&s, "a palette step, two jobs", cw, ch, vm, vr, 2, &area);
    CHECK(nj >= 1 && nj <= 2, "pal jobs: a palette step in at most two jobs (%d)", nj);
    /* a local mirror change (one MATERIAL pixel's index) with a palette step, the whole screen presented */
    s.scr[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = 42u;
    g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x21u);
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    nj = pal_step(&s, "a local change and a palette step", cw, ch, vm, vr, 512, &area);
    CHECK(nj > 0 && area < whole, "pal jobs: a local change, its neighbourhood only (%d jobs, %llu of %llu)", nj,
          (unsigned long long)area, (unsigned long long)whole);
    /* a local change applied by a compose before the pass: the pass still covers it (MODERN-27: by the pixels the
     * forget left, not g_lracc) */
    s.scr[(size_t)R1_T * (size_t)s.W + (size_t)R1_L + 1] = 42u;
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    {
        PresentLayout L;
        PresentRect o;
        present_layout_compute(&L, cw, ch, s.W, s.H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
        o.l = 0;
        o.t = 0;
        o.r = 4;
        o.b = 4;
        pmod_set_time(0u);
        pmod_compose(&s.f, vm, cw, ch, &L, &o);    /* a corner composed: the local forget applied */
    }
    nj = pal_step(&s, "a local change applied before the pass", cw, ch, vm, vr, 512, &area);
    CHECK(nj > 0, "pal jobs: the applied local change in the jobs (%d)", nj);
    /* a change that is not local (a material pixel's word): pending, its jobs (MODERN-27: the usual pass before) */
    top[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = w16_prov_material(41u);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    CHECK(pal_jobs_of(&s, cw, ch, jobs, 4) >= 0, "pal jobs: a change that is not local, pending: its jobs (MODERN-27)");
    memo_compose(&s, cw, ch, vm, 0, &sm);
    /* applied by that compose: the jobs as the reference composes (MODERN-27: its pixels and around them) */
    nj = pal_step(&s, "after a change that is not local", cw, ch, vm, vr, 512, &area);
    pmod_pass_whole();
    present_modern_enable(0);
    free(vr);
    free(vm);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-22: the tiles a pass looks at (pmod_pal_jobs, g_tf) --------------------------------------------------
 * A pass looks at every pixel of a tile that may hold a job and clears the flags of one that holds none; a tile whose
 * pixels only a changed entry within a pixel can make jobs (fallback, unverified, drawn over its classic colour) is
 * looked at when such an entry is in it.  A pass without the reference's compose (which forgets every pixel), its
 * jobs composed into vm: the quiet passes as present.c makes them, the tiles' flags kept between them. */
static int pal_quiet(Scene *s, int32_t cw, int32_t ch, uint32_t *vm, int anim_clean)
{
    static PresentRect jobs[512];
    PmodCompStats st;
    PresentLayout L;
    uint64_t t0 = pmod_comp_stats()->pal_tiles;
    int nj;
    present_layout_compute(&L, cw, ch, s->W, s->H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    nj = pmod_pal_jobs(&s->f, cw, ch, &L, anim_clean, jobs, 512);
    g_pal_tiles = pmod_comp_stats()->pal_tiles - t0;
    if (nj < 0) {
        memo_compose(s, cw, ch, vm, 0, &st);
    } else if (nj > 0) {
        pal_compose_jobs(s, cw, ch, vm, jobs, nj);
    }
    return nj;
}

static void test_pal_tiles(void)
{
    Scene s;
    PresentRect all;
    PmodCompStats sm;
    const int32_t cw = 960;
    const int32_t ch = 720;
    size_t n = (size_t)cw * (size_t)ch;
    uint32_t *vr = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *vm = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint64_t ntiles;
    uint64_t t1;
    uint64_t t2;
    uint64_t area = 0u;
    int n1;
    int n2;
    int nj;
    int k;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    make_scene(&s);
    ntiles = (uint64_t)((s.W + 15) / 16) * (uint64_t)((s.H + 7) / 8);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    memo_compose(&s, cw, ch, vm, 1, &sm);
    n1 = pal_quiet(&s, cw, ch, vm, 0);
    t1 = g_pal_tiles;
    n2 = pal_quiet(&s, cw, ch, vm, 0);
    t2 = g_pal_tiles;
    CHECK(n1 >= 0 && n2 == n1 && t1 == ntiles && t2 < ntiles / 8u,
          "pal tiles: after a whole forget a pass looks at every tile (%llu of %llu), the next only at those that may "
          "hold a job (%llu; %d and %d jobs)", (unsigned long long)t1, (unsigned long long)ntiles,
          (unsigned long long)t2, n1, n2);
    /* each change after quiet passes (their flags kept): the jobs give the view a whole compose gives */
    for (k = 0; k < 4; k++) {
        static const char *const what[4] = {"a tint's colour (read from the palette) after quiet passes",
                                            "an unverified pixel's classic colour after quiet passes",
                                            "a local change after quiet passes",
                                            "the background's classic colour after quiet passes"};
        (void)pal_quiet(&s, cw, ch, vm, 0);
        (void)pal_quiet(&s, cw, ch, vm, 0);
        if (k == 0) {
            g_rgb[3 * 61] = (uint8_t)(g_rgb[3 * 61] ^ 0x5Au);
        } else if (k == 1) {
            g_rgb[3 * 41 + 1] = (uint8_t)(g_rgb[3 * 41 + 1] ^ 0x33u);
        } else if (k == 2) {
            s.scr[(size_t)(R1_T + 1) * (size_t)s.W + (size_t)R1_L + 2] = 42u;
        } else {
            g_rgb[2] = (uint8_t)(g_rgb[2] ^ 0x44u);
        }
        pal_frame(&s);
        pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
        nj = pal_step(&s, what[k], cw, ch, vm, vr, 512, &area);
        CHECK(nj > 0 && (k == 3 || g_pal_tiles < ntiles / 4u),
              "pal tiles: %s: %d jobs, %llu tiles looked at of %llu", what[k], nj, (unsigned long long)g_pal_tiles,
              (unsigned long long)ntiles);
    }
    /* the animated asset's pixels (not kept, composed again at its steps): jobs only when not anim_clean, and with
     * anim_clean their tiles not looked at once a pass found nothing else in them */
    (void)pal_quiet(&s, cw, ch, vm, 0);
    n1 = pal_quiet(&s, cw, ch, vm, 0);
    t1 = g_pal_tiles;
    (void)pal_quiet(&s, cw, ch, vm, 1);
    n2 = pal_quiet(&s, cw, ch, vm, 1);
    t2 = g_pal_tiles;
    CHECK(n2 < n1 && t2 < t1,
          "pal tiles: the animated asset's pixels, jobs only without anim_clean (%d / %d jobs), its tiles left alone "
          "with it (%llu / %llu tiles; the rest drawn over the test's CLASSIC fill, never kept)", n1, n2,
          (unsigned long long)t1, (unsigned long long)t2);
    n2 = pal_quiet(&s, cw, ch, vm, 0);
    CHECK(n2 == n1, "pal tiles: without anim_clean again, the same jobs (%d / %d)", n2, n1);
    pmod_pass_whole();
    present_modern_enable(0);
    free(vr);
    free(vm);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-22: a change in two windows ------------------------------------------------------------------------
 * The blinking active unit changes its square on the map (PIC and TILE words: local) and its dot on the World Map (a
 * MATERIAL word: inside one window); as one change it was neither, and the memo forgot every pixel.  Here a terrain
 * pixel of R4 changes its index in a "CIV" window and R1's first pixel takes another material in a "WdwSmMap" window: the
 * pass's jobs cover their neighbourhoods only and give the view a whole compose gives.  A material change outside
 * every window still forgets every pixel. */
static void test_pal_windows(void)
{
    Scene s;
    PresentRect all;
    PresentRect jobs[4];
    PmodCompStats sm;
    const int32_t cw = 960;
    const int32_t ch = 720;
    size_t n = (size_t)cw * (size_t)ch;
    uint32_t *vr = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *vm = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint64_t whole;
    uint64_t area = 0u;
    size_t road;
    int nj;
    memset(&s, 0, sizeof s);
    present_modern_enable(1);
    make_scene(&s);
    whole = (uint64_t)s.W * (uint64_t)s.H;
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_test_window(0, 0, R1_L + 20, 60, "WdwSmMap");     /* R1's left half */
    pmod_test_window(R4_L - 50, R4_T - 50, R5_L + 50, R5_T + 50, "CIV");
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    (void)pmod_take_redraw();
    memo_compose(&s, cw, ch, vm, 1, &sm);
    road = (size_t)(R4_T - 6) * (size_t)s.W + (size_t)(R4_L - 6);
    s.scr[road] = 81u;                          /* a terrain pixel's index (local) */
    top[(size_t)R1_T * (size_t)s.W + (size_t)R1_L] = w16_prov_material(41u);
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    nj = pal_step(&s, "a change in two windows", cw, ch, vm, vr, 512, &area);
    CHECK(nj >= 0 && area < whole / 4u, "pal jobs: a change in two windows, their neighbourhoods only (%d jobs, %llu "
          "of %llu)", nj, (unsigned long long)area, (unsigned long long)whole);
    /* a local change with a material change outside every window: its jobs (MODERN-27: the whole memo before) */
    s.scr[road] = 80u;
    top[(size_t)R1_T * (size_t)s.W + (size_t)(R1_L + 30)] = w16_prov_material(41u);
    pal_frame(&s);
    pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
    CHECK(pal_jobs_of(&s, cw, ch, jobs, 4) >= 0,
          "pal jobs: a material change outside every window with a local one: its jobs (MODERN-27)");
    memo_compose(&s, cw, ch, vm, 0, &sm);
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_pass_whole();
    present_modern_enable(0);
    free(vr);
    free(vm);
    free(s.scr);
    free(s.f.px);
}

/* ---- MODERN-03c: a ZIP64 entry of 4 GB and more, read streaming ------------------------------------------------ */
/* One deflated entry declaring 4 GB + 16 bytes (ZIP64 sizes in the local header and the central directory): a
 * dynamic-Huffman block whose literal/length code gives <length 258, distance 1> 1 bit and its one distance code 1
 * bit, so every 2 bits of the stream are 258 zero bytes; the stream is cut after 192 KB (about 200 MB of output).  The
 * reader must start (no size cap): its sink stops after the first chunk, which must hold only zero bytes. */
#define BIG_USIZE (0x100000000ull + 16u)

typedef struct BigSink {
    uint64_t got;
    int calls;
    int nonzero;
} BigSink;

static int big_sink(void *ctx, const uint8_t *p, size_t n)
{
    BigSink *s = (BigSink *)ctx;
    size_t i;
    for (i = 0u; i < n; i++) {
        s->nonzero |= p[i] != 0u;
    }
    s->got += n;
    s->calls++;
    return -1;                                   /* stop after the first chunk */
}

static void big_stream(Buf *out, size_t len)
{
    Bits w;
    int i;
    /* the code-length code's lengths in the order 16 17 18 0 8 7 9 6 10 5 11 4 12 3 13 2 14 1: 18 has 1 bit, 1 and 2
     * have 2 (canonical: 18 = 0, 1 = 10, 2 = 11) */
    static const uint8_t cl[18] = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2};
    w.b = out;
    w.acc = 0u;
    w.n = 0;
    bits(&w, 1u, 1);                             /* BFINAL */
    bits(&w, 2u, 2);                             /* dynamic */
    bits(&w, 29u, 5);                            /* HLIT: 286 codes */
    bits(&w, 1u, 5);                             /* HDIST: 2 codes */
    bits(&w, 14u, 4);                            /* HCLEN: 18 code-length codes */
    for (i = 0; i < 18; i++) {
        bits(&w, cl[i], 3);
    }
    /* literal 0: 2; 1..255: 0; 256: 2; 257..284: 0; 285: 1; the distances 0 and 1: 1 each */
    huff(&w, 3u, 2);
    huff(&w, 0u, 1);
    bits(&w, 127u, 7);                           /* 138 zeros */
    huff(&w, 0u, 1);
    bits(&w, 106u, 7);                           /* 117 zeros */
    huff(&w, 3u, 2);
    huff(&w, 0u, 1);
    bits(&w, 17u, 7);                            /* 28 zeros */
    huff(&w, 2u, 2);
    huff(&w, 2u, 2);
    huff(&w, 2u, 2);
    /* literal/length canonical: 285 = 0, 0 = 10, 256 = 11; distances 0 = 0, 1 = 1 */
    huff(&w, 2u, 2);                             /* the literal 0 */
    while (out->n < len) {
        bits(&w, 0u, 2);                         /* <258, 1>: 258 zero bytes */
    }
}

static void test_zip_big(void)
{
    Buf z;
    Buf c;
    char path[1024];
    char err[200];
    ZipfArchive za;
    FILE *f;
    BigSink s;
    int64_t k;
    memset(&z, 0, sizeof z);
    memset(&c, 0, sizeof c);
    big_stream(&c, 192u * 1024u);
    put32le(&z, 0x04034B50u);                     /* the local header, its sizes in the ZIP64 extra field */
    put16le(&z, 45u);
    put16le(&z, 0u);
    put16le(&z, 8u);
    put16le(&z, 0u);
    put16le(&z, 0x21u);
    put32le(&z, 0x12345678u);
    put32le(&z, 0xFFFFFFFFu);
    put32le(&z, 0xFFFFFFFFu);
    put16le(&z, 7u);
    put16le(&z, 20u);
    put(&z, "big.bin", 7u);
    put16le(&z, 1u);
    put16le(&z, 16u);
    put32le(&z, 16u);                        /* BIG_USIZE & 0xFFFFFFFF */
    put32le(&z, 1u);                         /* BIG_USIZE >> 32 */
    put32le(&z, (uint32_t)c.n);
    put32le(&z, 0u);
    put(&z, c.p, c.n);
    {
        size_t cdoff = z.n;
        size_t cdn;
        put32le(&z, 0x02014B50u);
        put16le(&z, 45u);
        put16le(&z, 45u);
        put16le(&z, 0u);
        put16le(&z, 8u);
        put16le(&z, 0u);
        put16le(&z, 0x21u);
        put32le(&z, 0x12345678u);
        put32le(&z, 0xFFFFFFFFu);
        put32le(&z, 0xFFFFFFFFu);
        put16le(&z, 7u);
        put16le(&z, 20u);
        put16le(&z, 0u);
        put16le(&z, 0u);
        put16le(&z, 0u);
        put32le(&z, 0u);
        put32le(&z, 0u);                          /* the local header's offset */
        put(&z, "big.bin", 7u);
        put16le(&z, 1u);
        put16le(&z, 16u);
        put32le(&z, 16u);                        /* BIG_USIZE & 0xFFFFFFFF */
        put32le(&z, 1u);                         /* BIG_USIZE >> 32 */
        put32le(&z, (uint32_t)c.n);
        put32le(&z, 0u);
        cdn = z.n - cdoff;
        put32le(&z, 0x06054B50u);
        put32le(&z, 0u);
        put16le(&z, 1u);
        put16le(&z, 1u);
        put32le(&z, (uint32_t)cdn);
        put32le(&z, (uint32_t)cdoff);
        put16le(&z, 0u);
    }
    snprintf(path, sizeof path, "%s/pmod-big.zip", g_out);
    f = fopen(path, "wb");
    CHECK(f != NULL, "zip big: write %s", path);
    if (f == NULL) {
        free(z.p);
        free(c.p);
        return;
    }
    (void)fwrite(z.p, 1u, z.n, f);
    fclose(f);
    CHECK(zipf_open(&za, path, err, sizeof err) == 0, "zipf_open of a 4 GB entry's archive: %s", err);
    if (za.e != NULL) {
        k = zipf_find(&za, "big.bin");
        CHECK(k >= 0 && za.e[k].usize == BIG_USIZE && za.e[k].csize == (uint64_t)c.n,
              "zipf: the ZIP64 sizes read (%llu bytes)", k >= 0 ? (unsigned long long)za.e[k].usize : 0ull);
        memset(&s, 0, sizeof s);
        err[0] = '\0';
        CHECK(k >= 0 && zipf_read_to(&za, (uint64_t)k, big_sink, &s, err, sizeof err) != 0 && strcmp(err, "stopped") == 0 &&
                  s.calls == 1 && s.got > 0u && !s.nonzero,
              "zipf_read_to: a 4 GB + 16 entry is read streaming, no cap (first chunk %llu zero bytes; %s)",
              (unsigned long long)s.got, err);
        zipf_close(&za);
    }
    free(z.p);
    free(c.p);
}

/* ---- MODERN-03c: glyphs, chrome, civ.exe's icon, rules, cursors and the zoom layer's sprites ------------------- */
#define C_TEXT 15u                                 /* the glyphs' palette index */
#define C_SPR 0xFF804020u
#define C_CUR1 0xFF112233u
#define C_CUR2 0xFF445566u
#define G_L 500                                    /* face 5's glyph 'A' (4 x 4) */
#define G_T 300
#define CH_L 520                                   /* caption.active, 20 x 6 */
#define CH_T 300
#define IC_L 560                                   /* the icon element, 8 x 8 */
#define IC_T 300
#define RU_L 580                                   /* MATERIAL(45) in a window of class MyClass, 6 x 4 */
#define RU_T 300
#define RO_L 620                                   /* MATERIAL(45) outside it */
#define C2_T 320                                   /* MODERN-14: caption.active, 20 x 6 at (CH_L, C2_T), text over x 0 */

static const char g_ui_manifest[] =
    "{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"UI\",\n"
    " \"assets\": [{\"id\": \"spr\", \"pic\": 12, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"file\": \"spr.png\"}],\n"
    " \"glyphs\": [{\"face\": \"face/5\", \"atlas\": \"atlas.png\"},\n"
    "             {\"face\": \"face/6\", \"atlas\": \"atlas2.png\", \"cells\": \"cells.json\"},\n"
    "             {\"face\": \"face/7\", \"font_file\": \"f.ttf\", \"weight\": 700}],\n"
    " \"chrome\": [{\"element\": \"caption.active\", \"file\": \"cap.png\", \"slice\": [1, 1, 1, 1]}],\n"
    " \"cursors\": [{\"cursor\": \"civ.exe/CURSOR/101\", \"file\": \"cur.png\", \"hotspot\": [4, 6],\n"
    "               \"frames\": {\"files\": [\"cur.png\", \"cur2.png\"], \"period_ms\": 100}},\n"
    "              {\"cursor\": \"IDC/32512\", \"file\": \"spr.png\"},\n"
    "              {\"cursor\": \"civ.exe/GROUP_CURSOR/129\", \"file\": \"cur2.png\", \"hotspot\": [12, 20], \"scale\": 4}],\n"
    " \"exe\": [{\"resource\": \"civ.exe/ICON/1\", \"file\": \"icon.png\"},\n"
    "          {\"resource\": \"civ.exe/BITMAP/3\", \"file\": \"icon.png\"}],\n"
    " \"rules\": [{\"match\": {\"kind\": \"MATERIAL\", \"index\": 45, \"window_class\": \"MyClass\"}, \"file\": \"rule.png\"}],\n"
    " \"ink\": {\"light\": \"#eee8D5\", \"dark\": 90}\n"
    "}\n";

static int g_ras_calls;
static int32_t g_ras_w, g_ras_h, g_ras_asc, g_ras_weight;
static size_t g_ras_n;

/* a stand-in for the host's rasteriser: the cell's left half covered */
static int fake_raster(void *ctx, const uint8_t *font, size_t n, const char *family, int32_t weight, uint8_t ch,
                       int32_t w, int32_t h, int32_t ascent, uint8_t *alpha)
{
    int32_t x;
    int32_t y;
    (void)ctx;
    (void)font;
    (void)family;
    (void)ch;
    g_ras_calls++;
    g_ras_w = w;
    g_ras_h = h;
    g_ras_asc = ascent;
    g_ras_weight = weight;
    g_ras_n = n;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            alpha[(size_t)y * (size_t)w + (size_t)x] = (uint8_t)(x < w / 2 ? 255 : 0);
        }
    }
    return 0;
}

static void ui_pack(char *dir, size_t n)
{
    static const char cells[] = "{\"glyphs\": [{\"char\": 66, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"cw\": 2, \"ch\": 2}]}";
    uint32_t *px = (uint32_t *)calloc(64u * 64u, sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t x;
    int32_t y;
    snprintf(dir, n, "%s/pmod-ui", g_out);
    (void)MKDIR(dir);
    /* atlas.png: 64 x 64, a 16 x 16 grid of 4 x 4 cells; 'A' (65, cell 1,4) white in its left two columns */
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 2; x++) {
            px[(size_t)(16 + y) * 64u + (size_t)(4 + x)] = 0xFFFFFFFFu;
        }
    }
    png = png_encode(px, 64, 64, 1, &len);
    write_file(dir, "atlas.png", png, len);
    host_free(png);
    for (x = 0; x < 64 * 64; x++) {
        px[x] = C_CUR1;
    }
    png = png_encode(px, 64, 64, 1, &len);
    write_file(dir, "cur.png", png, len);
    host_free(png);
    for (x = 0; x < 64 * 64; x++) {
        px[x] = C_CUR2;
    }
    png = png_encode(px, 64, 64, 1, &len);
    write_file(dir, "cur2.png", png, len);
    host_free(png);
    /* cap.png: 6 x 6, a red border of 1 around blue */
    for (y = 0; y < 6; y++) {
        for (x = 0; x < 6; x++) {
            px[y * 6 + x] = x == 0 || y == 0 || x == 5 || y == 5 ? C_RED : C_BLUE;
        }
    }
    png = png_encode(px, 6, 6, 1, &len);
    write_file(dir, "cap.png", png, len);
    host_free(png);
    free(px);
    g_npf = 0;
    pf_flat("atlas2.png", C_WHITE, 8, 8);
    pf_flat("spr.png", C_SPR, 4, 4);
    pf_flat("icon.png", C_GREEN, 4, 4);
    pf_flat("rule.png", C_YELLOW, 2, 2);
    for (x = 0; x < g_npf; x++) {
        write_file(dir, g_pf[x].name, g_pf[x].data, g_pf[x].len);
    }
    write_file(dir, "cells.json", (const uint8_t *)cells, sizeof cells - 1u);
    write_file(dir, "f.ttf", (const uint8_t *)"not a real font", 15u);
    write_file(dir, "manifest.json", (const uint8_t *)g_ui_manifest, sizeof g_ui_manifest - 1u);
}

static void ui_rect(uint8_t *scr, uint32_t *top, int32_t l, int32_t t, int32_t w, int32_t h, uint8_t idx, int kind,
                    uint32_t arg)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            size_t i = (size_t)(t + y) * W16_SCREEN_W + (size_t)(l + x);
            scr[i] = idx;
            top[i] = kind == 0 ? w16_prov_glyph(arg, 'A', (uint32_t)x, (uint32_t)y)
                     : kind == 1 ? w16_prov_chrome(arg, (uint32_t)x, (uint32_t)y)
                                 : w16_prov_material(arg);
        }
    }
}

static void test_ui(void)
{
    char dir[1024];
    uint8_t cw[256];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    PmodCursorArt ca;
    uint32_t *view;
    uint32_t art = 0u;
    uint32_t rgb = 0u;
    int32_t gcw = 0;
    int32_t gch = 0;
    size_t i;
    const char *notes = NULL;
    const char *s;
    uint32_t nn;
    int never = 0;
    uint8_t pic12[16];
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    ui_pack(dir, sizeof dir);
    CHECK(present_modern_set_pack(dir) == 0, "UI pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(scr);
        return;
    }
    nn = pmod_pack_notes(&notes);
    for (i = 0u, s = notes; i < nn && s != NULL; i++, s += strlen(s) + 1u) {
        never |= strstr(s, "civ.exe/BITMAP/3") != NULL && strstr(s, "never shown") != NULL;
    }
    CHECK(pmod_pack()->nglyphs == 3 && pmod_pack()->nchrome == 1 && pmod_pack()->ncursors == 3 &&
              pmod_pack()->nexe == 2 && pmod_pack()->nrules == 1 && pmod_pack()->glyphs[2].weight == 700 &&
              pmod_pack()->glyphs[2].scale == 4 && never,
          "UI pack: the sections; an exe bitmap the game never shows is noted (%d)", never);
    CHECK(pmod_pack()->ink_light == 0xEEE8D5u && pmod_pack()->ink_dark == 90,
          "UI pack: MODERN-17's ink rule (light %06X, dark %d)", (unsigned)pmod_pack()->ink_light,
          (int)pmod_pack()->ink_dark);
    {
        /* DISPLAY-69 (I): over dark panel art, black and navy text take the light ink; the Intelligence Report's
         * red "WAR" and green tribe line keep their hue, lifted to luma 90; yellow and light text are unchanged */
        uint32_t red = pmod_test_text_on(0xFF0000u, 0x202020u, W16_PROV_MATERIAL);
        uint32_t grn = pmod_test_text_on(0x008000u, 0x202020u, W16_PROV_MATERIAL);
        uint32_t lr = (77u * (red >> 16) + 150u * ((red >> 8) & 255u) + 29u * (red & 255u)) >> 8;
        uint32_t lg = (77u * (grn >> 16) + 150u * ((grn >> 8) & 255u) + 29u * (grn & 255u)) >> 8;
        CHECK(pmod_test_text_on(0x000000u, 0x202020u, W16_PROV_MATERIAL) == 0xEEE8D5u &&
                  pmod_test_text_on(0x000080u, 0x202020u, W16_PROV_MATERIAL) == 0xEEE8D5u &&
                  pmod_test_text_on(0xFFFF00u, 0x202020u, W16_PROV_MATERIAL) == 0xFFFF00u &&
                  pmod_test_text_on(0xFF0000u, 0x202020u, W16_PROV_GLYPH) == 0xFF0000u,
              "DISPLAY-69 (I): black and navy take the light ink, yellow and text off the panels unchanged");
        CHECK((red >> 16) > ((red >> 8) & 255u) && (red >> 16) > (red & 255u) && lr >= 89u && lr <= 100u &&
                  ((grn >> 8) & 255u) > (grn >> 16) && ((grn >> 8) & 255u) > (grn & 255u) && lg >= 89u && lg <= 100u,
              "DISPLAY-69 (I): red and green keep their hue, lifted to the ink's luma (%06X %u, %06X %u)",
              (unsigned)red, (unsigned)lr, (unsigned)grn, (unsigned)lg);
    }
    present_modern_enable(1);
    /* the scene: index 0 (NONE) everywhere, then the glyph, the chrome, the icon and the materials */
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    ui_rect(scr, top, G_L, G_T, 4, 4, (uint8_t)C_TEXT, 0, 5u);
    ui_rect(scr, top, CH_L, CH_T, 20, 6, 30u, 1, W16_CHROME_CAPTION_ACTIVE);
    ui_rect(scr, top, IC_L, IC_T, 8, 8, 31u, 1, W16_CHROME_ICON);
    ui_rect(scr, top, RU_L, RU_T, 6, 4, 45u, 2, 45u);
    ui_rect(scr, top, RO_L, RU_T, 6, 4, 45u, 2, 45u);
    ui_rect(scr, top, CH_L, C2_T, 20, 6, 30u, 1, W16_CHROME_CAPTION_ACTIVE);
    for (i = 2u; i < 4u; i++) {                 /* its column 0, rows 2 and 3: text drawn over it (below NONE) */
        top[(size_t)(C2_T + (int32_t)i) * (size_t)W + (size_t)CH_L] = w16_prov_glyph(5u, 'A', 0u, (uint32_t)i - 2u);
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(cw, 4, sizeof cw);
    pmod_test_face(5u, 4, 3, 0u, cw);
    pmod_test_face(7u, 4, 3, 0u, cw);
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_test_window(RU_L - 5, RU_T - 5, RU_L + 20, RU_T + 10, "MyClass");
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x, y) view[(size_t)(y) * (size_t)W + (size_t)(x)]
    {
        int ok = 1;
        int32_t x;
        int32_t y;
        for (y = 0; y < 4; y++) {
            for (x = 0; x < 4; x++) {
                ok &= V(G_L + x, G_T + y) == (x < 2 ? prgb((uint8_t)C_TEXT) : prgb(0u));
            }
        }
        CHECK(ok && V(G_L - 1, G_T) == CLASSIC && V(G_L + 4, G_T + 1) == CLASSIC,
              "glyphs: the atlas's 'A' in the text colour over the background's colour, nothing outside (%06X %06X)",
              (unsigned)V(G_L, G_T), (unsigned)V(G_L + 3, G_T));
    }
    CHECK(V(CH_L, CH_T) == (C_RED & 0xFFFFFFu) && V(CH_L + 10, CH_T + 3) == (C_BLUE & 0xFFFFFFu) &&
              V(CH_L + 19, CH_T + 3) == (C_RED & 0xFFFFFFu) && V(CH_L + 10, CH_T) == (C_RED & 0xFFFFFFu) &&
              V(CH_L + 10, CH_T + 5) == (C_RED & 0xFFFFFFu) && V(CH_L + 5, CH_T + 3) == (C_BLUE & 0xFFFFFFu),
          "chrome: caption.active nine-sliced over its 20 x 6 (corner %06X middle %06X right %06X)",
          (unsigned)V(CH_L, CH_T), (unsigned)V(CH_L + 10, CH_T + 3), (unsigned)V(CH_L + 19, CH_T + 3));
    /* MODERN-14: the extent runs on through text over the element (its first pixel's column holds glyphs): the
     * middle stays the middle, not the bottom row (the icon title cut by the screen's left edge) */
    CHECK(V(CH_L + 10, C2_T + 3) == (C_BLUE & 0xFFFFFFu) && V(CH_L + 10, C2_T + 5) == (C_RED & 0xFFFFFFu) &&
              V(CH_L + 19, C2_T + 3) == (C_RED & 0xFFFFFFu) && V(CH_L + 10, C2_T) == (C_RED & 0xFFFFFFu),
          "chrome: the element's extent through text drawn over it (middle %06X bottom %06X)",
          (unsigned)V(CH_L + 10, C2_T + 3), (unsigned)V(CH_L + 10, C2_T + 5));
    CHECK(V(IC_L, IC_T) == (C_GREEN & 0xFFFFFFu) && V(IC_L + 7, IC_T + 7) == (C_GREEN & 0xFFFFFFu),
          "exe: civ.exe's icon over the icon element (%06X)", (unsigned)V(IC_L, IC_T));
    CHECK(V(RU_L + 2, RU_T + 1) == (C_YELLOW & 0xFFFFFFu) && V(RO_L + 2, RU_T + 1) == CLASSIC,
          "rules: MATERIAL 45 in a window of class MyClass textured, outside it not (%06X %06X)",
          (unsigned)V(RU_L + 2, RU_T + 1), (unsigned)V(RO_L + 2, RU_T + 1));
#undef V
    /* nine-slice: one axis */
    CHECK(pmod_nine(0.5, 20, 1.0, 1, 1, 6) == 0.5 && pmod_nine(19.5, 20, 1.0, 1, 1, 6) == 5.5 &&
              pmod_nine(10.0, 20, 1.0, 1, 1, 6) == 1.0 + 9.0 * 4.0 / 18.0 && pmod_nine(1.0, 4, 1.0, 0, 0, 8) == 2.0 &&
              pmod_nine(0.25, 1, 1.0, 1, 1, 6) == 0.5,
          "pmod_nine: corners kept, the middle stretched, no slices scaled, a small element's corners shrunk");
    /* glyph cells from a cells file; the font file through the host's rasteriser */
    CHECK(pmod_ui_glyph_cell(w16_prov_glyph(6u, 66u, 0u, 0u), &gcw, &gch) == 1 && gcw == 2 && gch == 2 &&
              pmod_ui_glyph(pmod_pack(), w16_prov_glyph(6u, 66u, 0u, 0u), 0.5, 0.5, 1.0, &art) == 1 &&
              art == 0xFFFFFFFFu && pmod_ui_glyph(pmod_pack(), w16_prov_glyph(6u, 66u, 0u, 0u), 2.5, 0.5, 1.0, &art) == 1 &&
              art == 0u,
          "glyphs: a cells file's cell and its cw x ch (%d x %d)", gcw, gch);
    CHECK(pmod_ui_glyph(pmod_pack(), w16_prov_glyph(7u, 'x', 0u, 0u), 0.5, 0.5, 1.0, &art) == 0,
          "glyphs: a font file without a rasteriser draws nothing");
    present_modern_set_rasteriser(fake_raster, NULL);
    CHECK(pmod_ui_glyph(pmod_pack(), w16_prov_glyph(7u, 'x', 0u, 0u), 0.5, 0.5, 1.0, &art) == 1 &&
              art == 0xFFFFFFFFu && pmod_ui_glyph(pmod_pack(), w16_prov_glyph(7u, 'x', 0u, 0u), 3.5, 0.5, 1.0, &art) == 1 &&
              (art >> 24) == 0u && g_ras_calls == 1 && g_ras_w == 16 && g_ras_h == 16 && g_ras_asc == 12 &&
              g_ras_weight == 700 && g_ras_n == 15u,
          "glyphs: a font file rasterised once by the host at 4 x (%d calls, %d x %d, ascent %d)", g_ras_calls, g_ras_w,
          g_ras_h, g_ras_asc);
    present_modern_set_rasteriser(NULL, NULL);
    /* cursors */
    pmod_cursor_note(0, 101u);
    pmod_set_time(0u);
    CHECK(pmod_cursor_art(&ca) == 1 && ca.w == 64 && ca.h == 64 && ca.scale == 2.0 && ca.hot_x == 4 && ca.hot_y == 6 &&
              ca.argb[0] == C_CUR1 && !pmod_cursor_due(50000u) && pmod_cursor_due(100000u),
          "cursors: civ.exe/CURSOR/101 at 2 image pixels per pixel, its hot spot, its next frame due at 100 ms");
    pmod_set_time(100000u);
    CHECK(pmod_cursor_art(&ca) == 1 && ca.argb[0] == C_CUR2, "cursors: the second frame at 100 ms");
    pmod_cursor_note(1, 32512u);
    CHECK(pmod_cursor_art(&ca) == 1 && ca.w == 4 && ca.argb[0] == C_SPR && !pmod_cursor_due(1000000000u),
          "cursors: a predefined cursor by IDC/<n>, not animated");
    pmod_cursor_note(0, 999u);
    CHECK(pmod_cursor_art(&ca) == 0, "cursors: a cursor the pack lacks stays the game's");
    /* MODERN-14: any cursor's art (the menu areas' torch, the arrow before the game's first cursor), the current
     * cursor (999, without art) unchanged; GROUP_CURSOR/<id> names the id the game loads */
    CHECK(pmod_cursor_art_of(0, 129u, &ca) == 1 && ca.w == 64 && ca.scale == 4.0 && ca.hot_x == 12 &&
              ca.hot_y == 20 && ca.argb[0] == C_CUR2 && pmod_cursor_art_of(1, 32512u, &ca) == 1 && ca.w == 4 &&
              ca.argb[0] == C_SPR && pmod_cursor_art_of(1, 32514u, &ca) == 0 && ca.argb == NULL &&
              pmod_cursor_art(&ca) == 0 && !pmod_cursor_due(1000000000u),
          "cursors: pmod_cursor_art_of: civ.exe/GROUP_CURSOR/129 at its scale and hot spot, IDC/32512, none for "
          "IDC/32514; the game's cursor unchanged");
    /* the zoom layer's sprites: a PIC word of a shape block */
    memset(pic12, 95, sizeof pic12);
    (void)pmod_test_pic(4u, 12u, 0u, 4, 4, pic12);
    CHECK(pmod_map_sprite(w16_prov_pic(4u, 1u, 1u), 95u, 0, 0, NULL, 32768u, 32768u, 1.0, 0x000000u, &rgb) == 1 &&
              rgb == (C_SPR & 0xFFFFFFu) &&
              pmod_map_sprite(w16_prov_pic(4u, 1u, 1u), 96u, 0, 0, NULL, 32768u, 32768u, 1.0, 0u, &rgb) == 0 &&
              pmod_map_sprite(W16_PROV_NONE, 95u, 0, 0, NULL, 32768u, 32768u, 1.0, 0u, &rgb) == 0,
          "zoom sprites: a verified PIC word drawn from the pack, a changed index or no word not (%06X)", (unsigned)rgb);
    present_modern_enable(0);
    pmod_cursor_note(0, 101u);
    CHECK(pmod_cursor_art(&ca) == 0 && pmod_cursor_art_of(0, 129u, &ca) == 0 &&
              pmod_map_sprite(w16_prov_pic(4u, 1u, 1u), 95u, 0, 0, NULL, 32768u, 32768u, 1.0, 0u, &rgb) == 0,
          "Modern off: no cursor art, no sprites");
    pmod_test_window(0, 0, 0, 0, NULL);         /* MODERN-22: the test's windows stay until cleared */
    free(view);
    free(f.px);
    free(scr);
}

/* ---- MODERN-38: the local changes pending when the memo forgets every pixel ---------------------------------------
 * The caption (caption.active nine-sliced: a red border around blue) grows from 20 to 24 pixels.  The change is not
 * local (CHROME words) and alters the element's extent, so the memo forgets the element's pixels (ek_forget): its old
 * right border, outside the changed pixels, turns to the middle's blue.  With the whole memo forgotten in the same
 * present (pmod_test_caches, as the city window's closing: "city window") pmod_pal_jobs refuses and the pass composes the
 * damage; the first compose dropped the pending forgets, so the old border stayed red (the verify mode's dark corner
 * of the status panel).  The damage with pmod_lr_jobs's jobs gives the view a whole compose gives. */
static void lr_caption(Scene *s, uint32_t *top, int32_t w)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < 6; y++) {
        for (x = 0; x < 24; x++) {
            size_t i = (size_t)(CH_T + y) * (size_t)s->W + (size_t)(CH_L + x);
            s->scr[i] = (uint8_t)(x < w ? 30u : 0u);
            top[i] = x < w ? w16_prov_chrome(W16_CHROME_CAPTION_ACTIVE, (uint32_t)x, (uint32_t)y) : 0u;
        }
    }
    pal_frame(s);
}

static void test_lr_jobs(void)
{
    char dir[1024];
    Scene s;
    PresentRect all;
    PresentRect dmg;
    PresentRect jobs[64];
    PresentLayout L;
    PmodCompStats st;
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    const int32_t cw = 2 * W16_SCREEN_W;
    const int32_t ch = 2 * W16_SCREEN_H;
    size_t n = (size_t)cw * (size_t)ch;
    uint32_t *vm = (uint32_t *)malloc(n * sizeof(uint32_t));
    uint32_t *vr = (uint32_t *)malloc(n * sizeof(uint32_t));
    int round;
    ui_pack(dir, sizeof dir);
    CHECK(present_modern_set_pack(dir) == 0, "lr jobs: the UI pack loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(vm);
        free(vr);
        return;
    }
    memset(&s, 0, sizeof s);
    s.W = W16_SCREEN_W;
    s.H = W16_SCREEN_H;
    s.scr = (uint8_t *)calloc((size_t)s.W * (size_t)s.H, 1u);
    s.f.w = s.W;
    s.f.h = s.H;
    s.f.px = (uint32_t *)calloc((size_t)s.W * (size_t)s.H, sizeof(uint32_t));
    memset(top, 0, (size_t)s.W * (size_t)s.H * sizeof(uint32_t));
    present_modern_enable(1);
    pmod_test_window(0, 0, 0, 0, NULL);
    present_layout_compute(&L, cw, ch, s.W, s.H, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    all.l = 0;
    all.t = 0;
    all.r = s.W;
    all.b = s.H;
    dmg.l = CH_L + 20;
    dmg.t = CH_T;
    dmg.r = CH_L + 24;
    dmg.b = CH_T + 6;
    for (round = 0; round < 3; round++) {
        size_t i;
        size_t bad = 0u;
        int nl = 0;
        int nj;
        /* round 2: bands over the frame right of the caption's old end (as a city window's damage): the tiles whole
         * inside them make no job and their far pixels are not looked at, the view still a whole compose's */
        PresentRect band = dmg;
        if (round == 2) {
            band.l = CH_L + 20;
            band.t = 0;
            band.r = s.W;
            band.b = s.H;
        }
        /* the caption at 20 pixels composed whole: the memo holds it */
        lr_caption(&s, top, 20);
        pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &all);
        (void)pmod_take_redraw();
        memo_compose(&s, cw, ch, vm, 1, &st);
        /* it grows to 24 (the damage its new pixels), and the whole memo forgotten in the same present */
        lr_caption(&s, top, 24);
        pmod_on_core_present(s.scr, s.W, s.H, g_rgb, &dmg);
        pmod_test_caches(1);
        nj = pal_jobs_of(&s, cw, ch, jobs, 64);
        if (round == 2) {
            CHECK(pmod_lr_jobs(&s.f, cw, ch, &L, &all, jobs, 64) == 0, "lr jobs: none when the damage holds the frame");
        }
        if (round >= 1) {
            nl = pmod_lr_jobs(&s.f, cw, ch, &L, &band, jobs, 64);
        }
        pal_compose_jobs(&s, cw, ch, vm, &band, 1);   /* the pass's bands over the damage */
        if (nl > 0) {
            pal_compose_jobs(&s, cw, ch, vm, jobs, nl);
        }
        memo_compose(&s, cw, ch, vr, 1, &st);    /* the reference */
        for (i = 0u; i < n; i++) {
            bad += vm[i] != vr[i];
        }
        if (round == 0) {
            CHECK(nj < 0 && bad > 0u, "lr jobs: the memo forgotten with an extent's change pending, pmod_pal_jobs "
                  "refuses (%d) and the damage alone leaves the old border (%u pixels differ)", nj, (unsigned)bad);
        } else {
            CHECK(nj < 0 && nl > 0 && bad == 0u, "lr jobs: the damage%s and the pending changes' jobs (%d) give the "
                  "view a whole compose gives (%u pixels differ)", round == 2 ? " (bands right of it)" : "", nl,
                  (unsigned)bad);
        }
    }
    present_modern_enable(0);
    memset(top, 0, (size_t)s.W * (size_t)s.H * sizeof(uint32_t));
    free(s.scr);
    free(s.f.px);
    free(vm);
    free(vr);
}

/* ---- MODERN-06: a tint mask takes the civ colour of the whole drawn unit (design correction 10.17) ---------------
 * Picture 13 (table index 5) is an 8 x 8 unit: its top six rows the classic shape (black outline 30, the dark key 21
 * at (1, 2) before the light key 20 at (3, 3) in scan order), its bottom two rows transparent (terrain shows: TILE).
 * The Modern unit is grey with a tint mask white over rows 5..7 (a ring below the unit, as the Settlers' ring): row 5
 * lies over the classic outline, rows 6..7 over terrain.  Three civs, each its own light and dark substitutions,
 * stand side by side; each ring must show its own civ's light colour times the art's luminance, also in the zoom
 * layer (pmod_map_sprite reading the world canvas).  Before the correction the ring over the outline stayed grey (the
 * pixel shows no civ colour) and the ring over terrain took the first substituted colour met (the dark one). */
#define T_PIC 13u
#define T_L 560
#define T_T 300
static const uint8_t g_tint_light[3] = {100, 110, 120};
static const uint8_t g_tint_dark[3] = {101, 111, 121};
static const uint8_t g_tint_rgb[3][2][3] = {{{255, 255, 0}, {128, 128, 0}},      /* yellow */
                                            {{80, 160, 255}, {0, 0, 128}},       /* blue */
                                            {{255, 0, 0}, {128, 0, 0}}};         /* red */

static const char g_tint_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"unit\", \"pic\": 13, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"layer\": 4,\n"
    "               \"file\": \"unit.png\", \"tint\": \"unit.tint.png\"}] }\n";

static uint8_t tint_byte(int32_t x, int32_t y)
{
    return x == 1 && y == 2 ? 21u : x == 3 && y == 3 ? 20u : 30u;
}

/* the expected tinted grey: (c * 128 + 127) / 255 per channel (lum 128, m 255) */
static uint32_t tint_exp(const uint8_t c[3])
{
    return ((uint32_t)((c[0] * 128 + 127) / 255) << 16) | ((uint32_t)((c[1] * 128 + 127) / 255) << 8) |
           (uint32_t)((c[2] * 128 + 127) / 255);
}

/* the zoom layer's world: the three units at world (64 + 16 civ, 64), terrain elsewhere (word NONE) */
static int tint_world(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t c = (wx - 64) / 16;
    int64_t x = (wx - 64) % 16;
    int64_t y = wy - 64;
    *word = W16_PROV_NONE;
    *index = 80u;
    if (wx >= 64 && c < 3 && x < 8 && y >= 0 && y < 6) {
        uint8_t b = tint_byte((int32_t)x, (int32_t)y);
        *word = w16_prov_pic(5u, (uint32_t)x, (uint32_t)y);
        *index = b == 20u ? g_tint_light[c] : b == 21u ? g_tint_dark[c] : b;
    }
    return 1;
}

static void test_tint(void)
{
    char dir[1024];
    uint32_t *px = (uint32_t *)calloc(32u * 32u, sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    uint8_t pic[64];
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t saved[768];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view;
    uint32_t tid;
    uint32_t rgb = 0u;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int c;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-tint", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 32u * 32u; i++) {
        px[i] = 0xFF808080u;                    /* the unit: grey */
    }
    png = png_encode(px, 32, 32, 1, &len);
    write_file(dir, "unit.png", png, len);
    host_free(png);
    for (i = 0u; i < 32u * 32u; i++) {
        px[i] = i / 32u >= 20u ? 0xFFFFFFFFu : 0xFF000000u;  /* the ring: source rows 5..7 */
    }
    png = png_encode(px, 32, 32, 1, &len);
    write_file(dir, "unit.tint.png", png, len);
    host_free(png);
    free(px);
    write_file(dir, "manifest.json", (const uint8_t *)g_tint_manifest, sizeof g_tint_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "tint pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    memcpy(saved, g_rgb, sizeof saved);
    for (c = 0; c < 3; c++) {
        memcpy(g_rgb + 3 * g_tint_light[c], g_tint_rgb[c][0], 3u);
        memcpy(g_rgb + 3 * g_tint_dark[c], g_tint_rgb[c][1], 3u);
        pmod_test_subst(20u, g_tint_light[c]);
        pmod_test_subst(21u, g_tint_dark[c]);
    }
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            pic[y * 8 + x] = y < 6 ? tint_byte(x, y) : 0u;
        }
    }
    (void)pmod_test_pic(5u, (uint16_t)T_PIC, 0u, 8, 8, pic);
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid = pmod_test_tile(0x4321u, 2, ref, 0x4321u, bare);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = -4; y < 12; y++) {
        for (x = -4; x < 3 * 16; x++) {
            size_t si = (size_t)(T_T + y) * (size_t)W + (size_t)(T_L + x);
            int32_t cx = x >= 0 ? x / 16 : -1;
            int32_t ux = x >= 0 ? x % 16 : -1;
            if (cx >= 0 && ux < 8 && y >= 0 && y < 6) {
                uint8_t b = tint_byte(ux, y);
                scr[si] = b == 20u ? g_tint_light[cx] : b == 21u ? g_tint_dark[cx] : b;
                top[si] = w16_prov_pic(5u, (uint32_t)ux, (uint32_t)y);
            } else {
                scr[si] = 80u;                  /* terrain, the unit's transparent rows included */
                top[si] = w16_prov_tile(tid, (uint32_t)(x + 4) & 31u, (uint32_t)(y + 4) & 31u);
            }
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x, y) view[(size_t)(T_T + (y)) * (size_t)W + (size_t)(T_L + (x))]
    for (c = 0; c < 3; c++) {
        uint32_t e = tint_exp(g_tint_rgb[c][0]);
        int32_t o = 16 * c;
        CHECK(V(o + 4, 5) == e && V(o + 2, 5) == e,
              "tint: civ %d's ring over the classic outline in its light colour (%06X, expected %06X)", c,
              (unsigned)V(o + 4, 5), (unsigned)e);
        CHECK(V(o + 4, 7) == e && V(o + 1, 6) == e,
              "tint: civ %d's ring over the terrain in its light colour, not the dark key met first (%06X)", c,
              (unsigned)V(o + 4, 7));
        CHECK(V(o + 4, 1) == 0x808080u && V(o + 1, 2) == 0x808080u && V(o + 3, 3) == 0x808080u,
              "tint: civ %d's unit outside the mask untinted, its key pixels too (%06X %06X %06X)", c,
              (unsigned)V(o + 4, 1), (unsigned)V(o + 1, 2), (unsigned)V(o + 3, 3));
        CHECK(pmod_map_sprite(w16_prov_pic(5u, 4u, 5u), 30u, 64 + 16 * c + 4, 69, tint_world, 32768u, 32768u, 1.0,
                              0u, &rgb) == 1 && rgb == e,
              "tint: civ %d's ring in the zoom layer, the colour from the world canvas (%06X)", c, (unsigned)rgb);
        CHECK(pmod_map_sprite(w16_prov_pic(5u, 4u, 5u), 30u, 64 + 16 * c + 4, 69, tint_world, 32768u, 32768u, 1.0,
                              0u, &rgb) == 1 && rgb == e,
              "tint: civ %d's ring in the zoom layer again (the cached pixel checked) (%06X)", c, (unsigned)rgb);
    }
#undef V
    memcpy(g_rgb, saved, sizeof saved);
    free(view);
    free(f.px);
    free(scr);
}

/* ---- MODERN-32: a sentried unit (the user's report of 2026-11-06 UTC: "representation of sentry unit on map somewhat
 * malformed") -------------------------------------------------------------------------------------------------------
 * DrawUnitAt 1110:10DB..114C draws a sentried unit as a copy of its civ's sprite (whose key colours InitGameColorTables
 * made the civ's colours) with the civ's light colour greyed to EGA 7 and its dark colour to EGA 8.  Its claims held
 * the picture's key byte under a grey: no recorded substitution made that, so they failed verification and the
 * classic grey box showed inside the Modern figure.  Now they verify through the two substitutions (pmod_verify's 2)
 * and the whole instance is drawn in the sentry look (pmod_sentry_look): its tint mask takes the grey it shows, the
 * figure desaturated and dimmed, on the screen and in the zoom layer, and back to its civ's colours when woken.
 * The tint test's pack and picture; civ 1's unit (the middle one) is sentried; the greys are entries 200 and 201. */
#define G7 200u
#define G8 201u
static int g_sentried = 1;

/* the zoom layer's world for it: the three units at world (64 + 16 civ, 96), civ 1's sentried while g_sentried */
static int sentry_world(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t c = (wx - 64) / 16;
    int64_t x = (wx - 64) % 16;
    int64_t y = wy - 96;
    *word = W16_PROV_NONE;
    *index = 80u;
    if (wx >= 64 && c < 3 && x < 8 && y >= 0 && y < 6) {
        uint8_t b = tint_byte((int32_t)x, (int32_t)y);
        int grey = c == 1 && g_sentried;
        *word = w16_prov_pic(5u, (uint32_t)x, (uint32_t)y);
        *index = b == 20u ? (grey ? G7 : g_tint_light[c]) : b == 21u ? (grey ? G8 : g_tint_dark[c]) : b;
    }
    return 1;
}

/* a stack in the zoom layer's world, square (6, 4): DrawUnit 1110:0F70's plain sprite of civ 1's unit two pixels down
 * and right, then DrawUnitAt's sentried unit over it (its claims wherever the two overlap) */
static int stack_world(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t x = wx - 192;
    int64_t y = wy - 128;
    *word = W16_PROV_NONE;
    *index = 80u;
    if (x >= 0 && x < 8 && y >= 0 && y < 8) {
        uint8_t b = y < 6 ? tint_byte((int32_t)x, (int32_t)y) : 0u;
        *word = w16_prov_pic(5u, (uint32_t)x, (uint32_t)y);
        *index = b == 20u ? G7 : b == 21u ? G8 : b;
    } else if (x >= 2 && x < 10 && y >= 2 && y < 10) {
        uint8_t b = y - 2 < 6 ? tint_byte((int32_t)x - 2, (int32_t)y - 2) : 0u;
        *word = w16_prov_pic(5u, (uint32_t)x - 2u, (uint32_t)y - 2u);
        *index = b == 20u ? g_tint_light[1] : b == 21u ? g_tint_dark[1] : b;
    }
    return 1;
}

static void sentry_compose(uint8_t *scr, uint32_t *top, uint32_t tid, uint32_t *view)
{
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    size_t i;
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = -4; y < 12; y++) {
        for (x = -4; x < 3 * 16; x++) {
            size_t si = (size_t)(T_T + y) * (size_t)W + (size_t)(T_L + x);
            int32_t cx = x >= 0 ? x / 16 : -1;
            int32_t ux = x >= 0 ? x % 16 : -1;
            if (cx >= 0 && ux < 8 && y >= 0 && y < 6) {
                uint8_t b = tint_byte(ux, y);
                int grey = cx == 1 && g_sentried;
                scr[si] = b == 20u ? (grey ? G7 : g_tint_light[cx]) : b == 21u ? (grey ? G8 : g_tint_dark[cx]) : b;
                top[si] = w16_prov_pic(5u, (uint32_t)ux, (uint32_t)y);
            } else {
                scr[si] = 80u;
                top[si] = w16_prov_tile(tid, (uint32_t)(x + 4) & 31u, (uint32_t)(y + 4) & 31u);
            }
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_compose(&f, view, W, H, &L, &out);
    free(f.px);
}

static void test_sentry(void)
{
    char dir[1024];
    uint32_t *px = (uint32_t *)calloc(32u * 32u, sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    uint8_t pic[64];
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t saved[768];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    static const uint8_t grey7[3] = {192, 192, 192};
    uint32_t tid;
    uint32_t rgb = 0u;
    uint32_t ring;                              /* the sentried unit's ring: its grey tint in the sentry look */
    uint32_t body;                              /* its figure outside the mask */
    uint32_t p;
    int32_t x;
    int32_t y;
    int c;
    int sub = -1;
    size_t i;
    /* the look itself: alpha kept, a premultiplied colour stays premultiplied, a grey only dimmed */
    p = pmod_sentry_look(0xFF808080u);
    CHECK(p == 0xFF5F5F5Fu, "sentry look: a grey dimmed to 190/256 (%08X)", (unsigned)p);
    p = pmod_sentry_look(0xFFFF0000u);
    CHECK(p == 0xFF4C3030u, "sentry look: red desaturated by 216/256 and dimmed (%08X)", (unsigned)p);
    p = pmod_sentry_look(0x80800000u);
    CHECK((p >> 24) == 0x80u && ((p >> 16) & 255u) <= 0x80u && ((p >> 8) & 255u) <= 0x80u && (p & 255u) <= 0x80u,
          "sentry look: a premultiplied colour keeps its alpha, no channel above it (%08X)", (unsigned)p);
    CHECK(pmod_sentry_look(0u) == 0u, "sentry look: transparent stays transparent");
    snprintf(dir, sizeof dir, "%s/pmod-sentry", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 32u * 32u; i++) {
        px[i] = 0xFF808080u;
    }
    png = png_encode(px, 32, 32, 1, &len);
    write_file(dir, "unit.png", png, len);
    host_free(png);
    for (i = 0u; i < 32u * 32u; i++) {
        px[i] = i / 32u >= 20u ? 0xFFFFFFFFu : 0xFF000000u;
    }
    png = png_encode(px, 32, 32, 1, &len);
    write_file(dir, "unit.tint.png", png, len);
    host_free(png);
    free(px);
    write_file(dir, "manifest.json", (const uint8_t *)g_tint_manifest, sizeof g_tint_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "sentry pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(scr);
        free(view);
        return;
    }
    present_modern_enable(1);
    memcpy(saved, g_rgb, sizeof saved);
    memcpy(g_rgb + 3 * G7, grey7, 3u);
    g_rgb[3 * G8] = g_rgb[3 * G8 + 1] = g_rgb[3 * G8 + 2] = 128u;
    for (c = 0; c < 3; c++) {
        memcpy(g_rgb + 3 * g_tint_light[c], g_tint_rgb[c][0], 3u);
        memcpy(g_rgb + 3 * g_tint_dark[c], g_tint_rgb[c][1], 3u);
        pmod_test_subst(20u, g_tint_light[c]);  /* InitGameColorTables */
        pmod_test_subst(21u, g_tint_dark[c]);
        pmod_test_subst(g_tint_light[c], (uint8_t)G7);  /* DrawUnitAt's grey (every civ's colours) */
        pmod_test_subst(g_tint_dark[c], (uint8_t)G8);
    }
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            pic[y * 8 + x] = y < 6 ? tint_byte(x, y) : 0u;
        }
    }
    (void)pmod_test_pic(5u, (uint16_t)T_PIC, 0u, 8, 8, pic);
    CHECK(pmod_verify(w16_prov_pic(5u, 3u, 3u), g_tint_light[1], &sub) == 1 && sub == 1,
          "sentry: the light key as the civ's colour, one substitution (%d)", sub);
    CHECK(pmod_verify(w16_prov_pic(5u, 3u, 3u), (uint8_t)G7, &sub) == 1 && sub == 2,
          "sentry: the light key as grey 7, two substitutions (%d)", sub);
    CHECK(pmod_verify(w16_prov_pic(5u, 1u, 2u), (uint8_t)G8, &sub) == 1 && sub == 2,
          "sentry: the dark key as grey 8, two substitutions (%d)", sub);
    CHECK(pmod_verify(w16_prov_pic(5u, 0u, 0u), (uint8_t)G7, NULL) == 0,
          "sentry: a byte no substitution changes, shown grey: still refused");
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid = pmod_test_tile(0x4321u, 2, ref, 0x4321u, bare);
    ring = pmod_sentry_look(0xFF000000u | tint_exp(grey7)) & 0xFFFFFFu;
    body = pmod_sentry_look(0xFF808080u) & 0xFFFFFFu;
    g_sentried = 1;
    sentry_compose(scr, top, tid, view);
#define V(x, y) view[(size_t)(T_T + (y)) * (size_t)W16_SCREEN_W + (size_t)(T_L + (x))]
    CHECK(V(16 + 4, 5) == ring && V(16 + 2, 5) == ring,
          "sentry: the ring over the classic outline in the grey, in the sentry look (%06X, expected %06X)",
          (unsigned)V(16 + 4, 5), (unsigned)ring);
    CHECK(V(16 + 4, 7) == ring && V(16 + 1, 6) == ring,
          "sentry: the ring over the terrain (the instance's) in the sentry look (%06X)", (unsigned)V(16 + 4, 7));
    CHECK(V(16 + 4, 1) == body && V(16 + 1, 2) == body && V(16 + 3, 3) == body,
          "sentry: the figure, its key pixels too (verified, no classic grey box), in the sentry look (%06X %06X "
          "%06X, expected %06X)",
          (unsigned)V(16 + 4, 1), (unsigned)V(16 + 1, 2), (unsigned)V(16 + 3, 3), (unsigned)body);
    for (c = 0; c < 3; c += 2) {
        uint32_t e = tint_exp(g_tint_rgb[c][0]);
        CHECK(V(16 * c + 4, 5) == e && V(16 * c + 4, 1) == 0x808080u,
              "sentry: civ %d's unit beside it as before (%06X %06X)", c, (unsigned)V(16 * c + 4, 5),
              (unsigned)V(16 * c + 4, 1));
    }
    CHECK(pmod_map_sprite(w16_prov_pic(5u, 4u, 5u), 30u, 64 + 16 + 4, 101, sentry_world, 32768u, 32768u, 1.0, 0u,
                          &rgb) == 1 && rgb == ring,
          "sentry: the zoom layer's ring, the sentry look from the world canvas (%06X)", (unsigned)rgb);
    CHECK(pmod_map_sprite(w16_prov_pic(5u, 4u, 1u), 30u, 64 + 16 + 4, 97, sentry_world, 32768u, 32768u, 1.0, 0u,
                          &rgb) == 1 && rgb == body,
          "sentry: the zoom layer's figure (the cached pixel checked) (%06X)", (unsigned)rgb);
    /* woken: the core draws its civ's colours again */
    g_sentried = 0;
    CHECK(pmod_map_sprite(w16_prov_pic(5u, 4u, 5u), 30u, 64 + 16 + 4, 101, sentry_world, 32768u, 32768u, 1.0, 0u,
                          &rgb) == 1 && rgb == tint_exp(g_tint_rgb[1][0]),
          "sentry: woken, the zoom layer's ring in its civ's colour (the cache's pixel changed index) (%06X)",
          (unsigned)rgb);
    sentry_compose(scr, top, tid, view);
    CHECK(V(16 + 4, 5) == tint_exp(g_tint_rgb[1][0]) && V(16 + 4, 7) == tint_exp(g_tint_rgb[1][0]) &&
              V(16 + 4, 1) == 0x808080u,
          "sentry: woken, the screen's unit in its civ's colours (%06X %06X %06X)", (unsigned)V(16 + 4, 5),
          (unsigned)V(16 + 4, 7), (unsigned)V(16 + 4, 1));
    g_sentried = 1;
    sentry_compose(scr, top, tid, view);
    CHECK(V(16 + 4, 5) == ring && V(16 + 4, 1) == body, "sentry: sentried again (%06X %06X)", (unsigned)V(16 + 4, 5),
          (unsigned)V(16 + 4, 1));
#undef V
    /* a sentried unit over its stack's shape in the zoom layer: the unit drawn last, as the core draws it (the scan
     * meets the unit's claims first; without the order the shape's colours covered the overlap) */
    pmod_map_cover_begin();
    CHECK(pmod_map_cover(192 + 4, 128 + 3, 32768u, 32768u, 1.0, stack_world, 0u, &rgb) == 1 && rgb == body,
          "sentry: a stack in the zoom layer, the sentried unit over its stack's shape (%06X, expected %06X)",
          (unsigned)rgb, (unsigned)body);
    CHECK(pmod_map_cover(192 + 9, 128 + 9, 32768u, 32768u, 1.0, stack_world, 0u, &rgb) == 1 && rgb == 0x808080u,
          "sentry: a stack in the zoom layer, the shape's own corner not in the sentry look (%06X)", (unsigned)rgb);
    memcpy(g_rgb, saved, sizeof saved);
    free(view);
    free(scr);
}

/* ---- MODERN-06: a stack's under (design correction 10.20), interpolated asset frames, the due rectangles -----------
 * The A1 defect, 2026-11-02 UTC: the classic stack of units draws the lower unit's opaque box two pixels down and right
 * under the top one.  Here unit B (picture 14, table 6, 8 x 8 of classic byte 30) lies at (2, 2) and unit A over it at
 * (0, 0), on terrain (a bare tile of terrain 1: green in the sheet).  The Modern unit is grey in its centre 4 x 4 and
 * transparent around.  Where A is transparent and B's claim below it is transparent too, the terrain must show; before
 * the correction the classic box (byte 30) showed there.  Picture 15 (table 7) is an asset of two frames, red and
 * blue, 100 ms each, interpolated: at 50 ms half of each (by alpha). */
static const char g_stack_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"unit\", \"pic\": 14, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"layer\": 1, \"file\": \"unit.png\"},\n"
    "             {\"id\": \"glow\", \"pic\": 15, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"file\": \"red.png\",\n"
    "              \"frames\": {\"files\": [\"red.png\", \"blue.png\"], \"period_ms\": 100, \"interpolate\": true}}],\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64}}\n";

#define S_L 520
#define S_T 330
#define S_G 600                                 /* the glow's column */

static void flat_png(const char *dir, const char *name, int32_t w, int32_t h, uint32_t c)
{
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t i;
    for (i = 0; i < w * h; i++) {
        px[i] = c;
    }
    png = png_encode(px, w, h, 1, &len);
    write_file(dir, name, png, len);
    host_free(png);
    free(px);
}

static void test_stack(void)
{
    char dir[1024];
    uint32_t px[8 * 8];
    uint8_t *png;
    size_t len;
    uint8_t pic[64];
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    uint32_t *view;
    uint32_t tid;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentRect fr[PMOD_DUE_MAX];
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int n;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-stack", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u; i++) {
        int32_t ux = (int32_t)(i % 8u);
        int32_t uy = (int32_t)(i / 8u);
        px[i] = ux >= 2 && ux < 6 && uy >= 2 && uy < 6 ? 0xFF808080u : 0x00000000u;
    }
    png = png_encode(px, 8, 8, 1, &len);
    write_file(dir, "unit.png", png, len);
    host_free(png);
    flat_png(dir, "red.png", 4, 4, 0xFFFF0000u);
    flat_png(dir, "blue.png", 4, 4, 0xFF0000FFu);
    flat_png(dir, "sheet.png", 64, 128, 0xFF00C000u);
    write_file(dir, "manifest.json", (const uint8_t *)g_stack_manifest, sizeof g_stack_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "stack pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || below == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    memset(pic, 30, sizeof pic);
    (void)pmod_test_pic(6u, 14u, 0u, 8, 8, pic);
    memset(pic, 40, sizeof pic);
    (void)pmod_test_pic(7u, 15u, 0u, 4, 4, pic);
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid = pmod_test_tile(0x4411u, 1, ref, 0x4411u, bare);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = -8; y < 18; y++) {                 /* terrain, then B, then A (its below the previous top) */
        for (x = -8; x < 18; x++) {
            size_t si = (size_t)(S_T + y) * (size_t)W + (size_t)(S_L + x);
            scr[si] = 80u;
            top[si] = w16_prov_tile(tid, (uint32_t)(x + 8), (uint32_t)(y + 8));
            if (x >= 2 && x < 10 && y >= 2 && y < 10) {
                below[si] = top[si];
                top[si] = w16_prov_pic(6u, (uint32_t)(x - 2), (uint32_t)(y - 2));
                scr[si] = 30u;
            }
            if (x >= 0 && x < 8 && y >= 0 && y < 8) {
                below[si] = top[si];
                top[si] = w16_prov_pic(6u, (uint32_t)x, (uint32_t)y);
                scr[si] = 30u;
            }
        }
    }
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            size_t si = (size_t)(S_T + y) * (size_t)W + (size_t)(S_G + x);
            scr[si] = 40u;
            top[si] = w16_prov_pic(7u, (uint32_t)x, (uint32_t)y);
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(50000u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x, y) view[(size_t)(S_T + (y)) * (size_t)W + (size_t)(S_L + (x))]
    CHECK(V(-3, 4) == 0x00C000u && V(1, 1) == 0x00C000u,
          "stack: the terrain around and under A's transparent edge over terrain (%06X %06X)", (unsigned)V(-3, 4),
          (unsigned)V(1, 1));
    CHECK(V(7, 3) == 0x00C000u && V(3, 7) == 0x00C000u && V(6, 2) == 0x00C000u,
          "stack: A's transparent edge over B's transparent edge shows the terrain, not B's classic box (%06X %06X "
          "%06X, the box %06X)",
          (unsigned)V(7, 3), (unsigned)V(3, 7), (unsigned)V(6, 2), (unsigned)prgb(30u));
    CHECK(V(3, 3) == 0x808080u && V(6, 6) == 0x808080u && V(9, 9) == 0x00C000u,
          "stack: A's centre, B's centre under A's edge, B's edge over terrain (%06X %06X %06X)", (unsigned)V(3, 3),
          (unsigned)V(6, 6), (unsigned)V(9, 9));
#undef V
    {
        uint32_t g = view[(size_t)(S_T + 1) * (size_t)W + (size_t)(S_G + 1)];
        CHECK(g == 0x800080u, "interpolated asset frames: half red, half blue at 50 ms (%06X)", (unsigned)g);
    }
    /* the due rectangles: the glow's next cross-fade step (PMOD_LERP_MS, 80 ms on), one rectangle over it */
    n = pmod_take_due_n(&L, &f, 129000u, fr, PMOD_DUE_MAX);
    CHECK(n == 0, "pmod_take_due_n: nothing due before the step at 130 ms (%d)", n);
    n = pmod_take_due_n(&L, &f, 130000u, fr, PMOD_DUE_MAX);
    CHECK(n == 1 && fr[0].l <= S_G && fr[0].r >= S_G + 4 && fr[0].t <= S_T && fr[0].b >= S_T + 4 &&
              fr[0].r - fr[0].l < 64 && pmod_take_due_n(&L, &f, 130000u, fr, PMOD_DUE_MAX) == 0,
          "pmod_take_due_n: one rectangle over the glow (%d: %d,%d,%d,%d), then nothing", n, n > 0 ? fr[0].l : 0,
          n > 0 ? fr[0].t : 0, n > 0 ? fr[0].r : 0, n > 0 ? fr[0].b : 0);
    /* MODERN-22: a far read.  A unit's transparent edge over no terrain (its below word NONE) shows the terrain that
     * terrain_near finds 29 pixels to its right (the same square's tile); that terrain goes (its words NONE: a local change).  Beyond NEAR_RAD
     * only the far pixels (g_mf) are forgotten and are jobs: the edge is composed again (the classic black under it),
     * the jobs are the change's neighbourhood and that pixel, and the view is what a fresh compose gives. */
    {
        static PresentRect jobs[64];
        uint32_t *vr = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
        const int32_t X0 = 304;                 /* a tile column (16) of the pass's own */
        const int32_t Y0 = 392;
        uint64_t area = 0u;
        size_t bad = 0u;
        int covered = 0;
        int nj;
        int k;
        for (y = -4; y < 12; y++) {
            for (x = 0; x < 60; x++) {
                size_t si = (size_t)(Y0 + y) * (size_t)W + (size_t)(X0 + x);
                below[si] = W16_PROV_NONE;
                if (x < 8 && y >= 0 && y < 8) {
                    top[si] = w16_prov_pic(6u, (uint32_t)x, (uint32_t)y);
                    scr[si] = 30u;
                } else if (x >= 36 && x < 39) {
                    top[si] = w16_prov_tile(tid, (uint32_t)(x - 7), (uint32_t)(y + 4));
                    scr[si] = 80u;
                } else {
                    top[si] = W16_PROV_NONE;
                    scr[si] = 0u;
                }
                f.px[si] = prgb(scr[si]);
            }
        }
        pmod_on_core_present(scr, W, H, g_rgb, &all);
        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
            view[i] = CLASSIC;
        }
        out = all;
        pmod_set_time(50000u);
        pmod_compose(&f, view, W, H, &L, &out);
#define V(x, y) view[(size_t)(Y0 + (y)) * (size_t)W + (size_t)(X0 + (x))]
        CHECK(V(7, 3) == 0x00C000u && V(3, 3) == 0x808080u,
              "far read: the unit's edge shows the terrain 29 pixels away, its centre its art (%06X %06X)",
              (unsigned)V(7, 3), (unsigned)V(3, 3));
        (void)pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);   /* the earlier tests' local changes taken (g_lracc) */
        for (y = -4; y < 12; y++) {
            for (x = 36; x < 39; x++) {
                size_t si = (size_t)(Y0 + y) * (size_t)W + (size_t)(X0 + x);
                top[si] = W16_PROV_NONE;
                scr[si] = 0u;
                f.px[si] = prgb(0u);
            }
        }
        pmod_on_core_present(scr, W, H, g_rgb, &all);
        nj = pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);
        for (k = 0; k < nj; k++) {
            PresentRect o = jobs[k];
            int32_t hy;
            area += (uint64_t)(o.r - o.l) * (uint64_t)(o.b - o.t);
            covered |= X0 + 7 >= o.l && X0 + 7 < o.r && Y0 + 3 >= o.t && Y0 + 3 < o.b;
            for (hy = o.t; hy < o.b; hy++) {
                int32_t hx;
                for (hx = o.l; hx < o.r; hx++) {
                    view[(size_t)hy * (size_t)W + (size_t)hx] = CLASSIC;
                }
            }
            pmod_compose(&f, view, W, H, &L, &o);
        }
        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
            vr[i] = CLASSIC;
        }
        pmod_comp_invalidate();
        out = all;
        pmod_compose(&f, vr, W, H, &L, &out);
        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
            bad += view[i] != vr[i];
        }
        CHECK(nj > 0 && covered && area < 8000u,
              "far read: the jobs (%d, %llu screen pixels) cover the change and the far pixel (%d), not the old "
              "radius's 72 000", nj, (unsigned long long)area, covered);
        CHECK(bad == 0u && V(7, 3) == prgb(0u) && V(3, 3) == 0x808080u,
              "far read: the jobs give the view a fresh compose gives (%u pixels differ), the edge over black (%06X)",
              (unsigned)bad, (unsigned)V(7, 3));
#undef V
        free(vr);
    }
    free(view);
    free(f.px);
    free(scr);
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
}

/* ---- MODERN-47: the units present below the city window's map ------------------------------------------------------
 * The user's report of 2026-11-09 UTC (the city window's unit cards went, the composite draws the units): a fortified
 * unit present, just below the city window's map box (its 5 x 5 squares of 24 pixels, g_csm), showed a bar of the box's
 * bottom squares' terrain over it.  Its walls lie over its picture, so the walls' transparent pixels take their under
 * from the near searches: terrain_near along the column, else the backdrop of the instance's footprint, whose nearest
 * pixel was the one just above it, a square of the box.  Now neither reads across the box's edge (csm_apart).
 * Here the box at (C_BX, C_BY) holds terrain (TILE words, the sheet's green) and the ground around is black (NONE);
 * unit A (picture 14, table 6, grey in its centre 4 x 4, transparent around) lies just below the box over a picture
 * without art (table 8: the walls over the unit), its column's tiles such that terrain_near finds no square of its own
 * (the backdrop's case); unit T likewise where terrain_near finds the box's bottom square (its case); unit I lies inside
 * the box over its terrain.  Without the box the bars show (the green); with it A and T show the black ground beside
 * them, I its terrain, and the box's coming forgets what it must (the jobs give the view a fresh compose gives). */
#define C_BX 100
#define C_BY 100
#define C_AX 150                                /* unit A's column, the backdrop's case */
#define C_TX 120                                /* unit T's column, terrain_near's case */
#define C_IX 140                                /* unit I, inside the box */
#define C_IY 140

static void test_city_units(void)
{
    char dir[1024];
    uint32_t px[8 * 8];
    uint8_t *png;
    size_t len;
    uint8_t pic[64];
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    uint32_t *view;
    uint32_t *vr;
    uint32_t tid;
    static PresentRect jobs[64];
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    size_t bad = 0u;
    int nj;
    int k;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-city-units", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u; i++) {
        int32_t ux = (int32_t)(i % 8u);
        int32_t uy = (int32_t)(i / 8u);
        px[i] = ux >= 2 && ux < 6 && uy >= 2 && uy < 6 ? 0xFF808080u : 0x00000000u;
    }
    png = png_encode(px, 8, 8, 1, &len);
    write_file(dir, "unit.png", png, len);
    host_free(png);
    flat_png(dir, "red.png", 4, 4, 0xFFFF0000u);
    flat_png(dir, "blue.png", 4, 4, 0xFF0000FFu);
    flat_png(dir, "sheet.png", 64, 128, 0xFF00C000u);
    write_file(dir, "manifest.json", (const uint8_t *)g_stack_manifest, sizeof g_stack_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "city units pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || below == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    memset(pic, 30, sizeof pic);
    (void)pmod_test_pic(6u, 14u, 0u, 8, 8, pic);
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid = pmod_test_tile(0x4411u, 1, ref, 0x4411u, bare);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = C_BY; y < C_BY + 5 * 24; y++) {    /* the box's terrain: A's column ends each square at its row 31 */
        for (x = C_BX; x < C_BX + 5 * 24; x++) {
            size_t si = (size_t)y * (size_t)W + (size_t)x;
            int32_t ty = x >= C_IX ? (y - C_BY - 24) & 31 : (y - C_BY) & 31;
            scr[si] = 80u;
            top[si] = w16_prov_tile(tid, (uint32_t)((x - C_BX) & 31), (uint32_t)ty);
        }
    }
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            const int32_t ux[3] = {C_AX, C_TX, C_IX};
            const int32_t uy[3] = {C_BY + 5 * 24, C_BY + 5 * 24, C_IY};
            for (k = 0; k < 3; k++) {
                size_t si = (size_t)(uy[k] + y) * (size_t)W + (size_t)(ux[k] + x);
                below[si] = k < 2 ? w16_prov_pic(8u, (uint32_t)x, (uint32_t)y) : top[si];
                top[si] = w16_prov_pic(6u, (uint32_t)x, (uint32_t)y);
                scr[si] = 30u;
            }
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    pmod_test_csm(0, 0, 0);
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    vr = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    pmod_comp_invalidate();
    out = all;
    pmod_set_time(50000u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x0, y0, x, y) view[(size_t)((y0) + (y)) * (size_t)W + (size_t)((x0) + (x))]
    CHECK(V(C_AX, C_BY + 120, 3, 0) == 0x00C000u && V(C_TX, C_BY + 120, 3, 0) == 0x00C000u &&
              V(C_IX, C_IY, 1, 1) == 0x00C000u,
          "city units, no box: the bars of the box's terrain over A and T (backdrop %06X, terrain_near %06X), I's edge "
          "its terrain (%06X)",
          (unsigned)V(C_AX, C_BY + 120, 3, 0), (unsigned)V(C_TX, C_BY + 120, 3, 0), (unsigned)V(C_IX, C_IY, 1, 1));
    (void)pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);   /* the earlier changes taken */
    pmod_test_csm(1, C_BX, C_BY);                     /* the city window's map: as csm_take at a core present */
    nj = pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);
    for (k = 0; k < nj; k++) {
        PresentRect o = jobs[k];
        int32_t hy;
        for (hy = o.t; hy < o.b; hy++) {
            int32_t hx;
            for (hx = o.l; hx < o.r; hx++) {
                view[(size_t)hy * (size_t)W + (size_t)hx] = CLASSIC;
            }
        }
        pmod_compose(&f, view, W, H, &L, &o);
    }
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        vr[i] = CLASSIC;
    }
    pmod_comp_invalidate();
    out = all;
    pmod_compose(&f, vr, W, H, &L, &out);
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        bad += view[i] != vr[i];
    }
    CHECK(V(C_AX, C_BY + 120, 3, 0) == prgb(0u) && V(C_AX, C_BY + 120, 6, 1) == prgb(0u) &&
              V(C_TX, C_BY + 120, 3, 0) == prgb(0u),
          "city units, the box: A's and T's top edge the ground beside them, no bar (%06X %06X %06X, the ground %06X)",
          (unsigned)V(C_AX, C_BY + 120, 3, 0), (unsigned)V(C_AX, C_BY + 120, 6, 1), (unsigned)V(C_TX, C_BY + 120, 3, 0),
          (unsigned)prgb(0u));
    CHECK(V(C_AX, C_BY + 120, 3, 3) == 0x808080u && V(C_TX, C_BY + 120, 4, 4) == 0x808080u &&
              V(C_IX, C_IY, 1, 1) == 0x00C000u && V(C_IX, C_IY, 3, 3) == 0x808080u,
          "city units, the box: the figures' art, I's edge its terrain inside the box (%06X %06X %06X %06X)",
          (unsigned)V(C_AX, C_BY + 120, 3, 3), (unsigned)V(C_TX, C_BY + 120, 4, 4), (unsigned)V(C_IX, C_IY, 1, 1),
          (unsigned)V(C_IX, C_IY, 3, 3));
    CHECK(nj > 0 && bad == 0u,
          "city units, the box's coming: the jobs (%d) give the view a fresh compose gives (%u pixels differ)", nj,
          (unsigned)bad);
#undef V
    pmod_test_csm(0, 0, 0);
    (void)pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);
    free(vr);
    free(view);
    free(f.px);
    free(scr);
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
}

/* ---- MODERN-47: the walls over a fortified unit in the city window ---------------------------------------------------
 * The lead's decision of 2026-11-09 UTC (the user: no unit in the city window shows a rectangle round it): the core's
 * walls over a fortified unit (DrawMapSprite 0x1D: pic200's city-walls frame, the pack's pic200/city/city_walls), whose
 * art showed at the classic frame's pixels (corner brackets), are not drawn in the city window's client (fw_hide; the
 * overlay writes an 'F' instead); elsewhere they are.  Here unit picture 60 (table 40: an opaque classic box, its art
 * grey in its centre 4 x 4, transparent round it) with the walls (picture 61, table 41: the classic frame its border,
 * the art red there) over its border: U inside the client (the city window's map box at (W_BX, W_BY), the client 512 x
 * 320 from 214, 44 before it), V outside; the walls' bottom beam lies over the ground (NONE below it), the rest over
 * the unit: the walls round a unit are known by the word at their middle.  Without the window both show the red; with
 * it U shows the ground (black) where the walls were (the beam too) and its figure, V the red, and the window's coming
 * and going forget what they must. */
static const char g_walls_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"unit\", \"pic\": 60, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"layer\": 1,\n"
    "              \"file\": \"pic200__unit__01.png\"},\n"
    "             {\"id\": \"walls\", \"pic\": 61, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"layer\": 1,\n"
    "              \"file\": \"pic200__city__city_walls.png\"}],\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64}}\n";
#define W_BX 300
#define W_BY 100
#define W_UX 120                                /* U: in the client (86, 56) .. (598, 376), not in the box */
#define W_UY 300
#define W_VX 700                                /* V: outside it */
#define W_VY 300

static void test_city_walls(void)
{
    char dir[1024];
    uint32_t px[8 * 8];
    uint32_t wx[8 * 8];
    uint8_t *png;
    size_t len;
    uint8_t upic[64];
    uint8_t wpic[64];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    uint32_t *view;
    uint32_t *vr;
    static PresentRect jobs[64];
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    size_t bad = 0u;
    int nj;
    int k;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-city-walls", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u; i++) {
        int32_t ux = (int32_t)(i % 8u);
        int32_t uy = (int32_t)(i / 8u);
        int edge = ux == 0 || uy == 0 || ux == 7 || uy == 7;
        px[i] = ux >= 2 && ux < 6 && uy >= 2 && uy < 6 ? 0xFF808080u : 0x00000000u;
        wx[i] = edge ? 0xFFFF0000u : 0x00000000u;
        upic[i] = 30u;                          /* the classic unit: an opaque box */
        wpic[i] = edge ? 40u : 0u;              /* the classic walls: the frame */
    }
    png = png_encode(px, 8, 8, 1, &len);
    write_file(dir, "pic200__unit__01.png", png, len);
    host_free(png);
    png = png_encode(wx, 8, 8, 1, &len);
    write_file(dir, "pic200__city__city_walls.png", png, len);
    host_free(png);
    flat_png(dir, "sheet.png", 64, 128, 0xFF00C000u);
    write_file(dir, "manifest.json", (const uint8_t *)g_walls_manifest, sizeof g_walls_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "city walls pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || below == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    (void)pmod_test_pic(40u, 60u, 0u, 8, 8, upic);
    (void)pmod_test_pic(41u, 61u, 0u, 8, 8, wpic);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (k = 0; k < 2; k++) {
        int32_t ox = k == 0 ? W_UX : W_VX;
        int32_t oy = k == 0 ? W_UY : W_VY;
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                size_t si = (size_t)(oy + y) * (size_t)W + (size_t)(ox + x);
                if (x == 0 || y == 0 || x == 7 || y == 7) {
                    /* the unit, then the walls; the walls' bottom beam past the unit's box, over the ground (as
                     * the game's frame reaches a pixel past the unit's classic box) */
                    below[si] = y == 7 ? W16_PROV_NONE : w16_prov_pic(40u, (uint32_t)x, (uint32_t)y);
                    top[si] = w16_prov_pic(41u, (uint32_t)x, (uint32_t)y);
                    scr[si] = 40u;
                } else {
                    top[si] = w16_prov_pic(40u, (uint32_t)x, (uint32_t)y);
                    scr[si] = 30u;
                }
            }
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    pmod_test_csm(0, 0, 0);
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    vr = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    pmod_comp_invalidate();
    out = all;
    pmod_set_time(50000u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x0, y0, x, y) view[(size_t)((y0) + (y)) * (size_t)W + (size_t)((x0) + (x))]
    CHECK(V(W_UX, W_UY, 0, 3) == 0xFF0000u && V(W_UX, W_UY, 4, 7) == 0xFF0000u && V(W_VX, W_VY, 0, 3) == 0xFF0000u,
          "city walls, no window: the walls' art over both units (%06X %06X %06X)", (unsigned)V(W_UX, W_UY, 0, 3),
          (unsigned)V(W_UX, W_UY, 4, 7), (unsigned)V(W_VX, W_VY, 0, 3));
    (void)pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);   /* the earlier changes taken */
    pmod_test_csm(1, W_BX, W_BY);                     /* the city window: as csm_take at a core present */
    nj = pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);
    for (k = 0; k < nj; k++) {
        PresentRect o = jobs[k];
        int32_t hy;
        for (hy = o.t; hy < o.b; hy++) {
            int32_t hx;
            for (hx = o.l; hx < o.r; hx++) {
                view[(size_t)hy * (size_t)W + (size_t)hx] = CLASSIC;
            }
        }
        pmod_compose(&f, view, W, H, &L, &o);
    }
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        vr[i] = CLASSIC;
    }
    pmod_comp_invalidate();
    out = all;
    pmod_compose(&f, vr, W, H, &L, &out);
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        bad += view[i] != vr[i];
    }
    CHECK(V(W_UX, W_UY, 0, 3) == prgb(0u) && V(W_UX, W_UY, 4, 7) == prgb(0u) && V(W_UX, W_UY, 7, 0) == prgb(0u) &&
              V(W_UX, W_UY, 3, 3) == 0x808080u && V(W_UX, W_UY, 1, 1) == prgb(0u),
          "city walls, the window: U's walls left out, the ground and its figure (%06X %06X %06X %06X %06X, the ground "
          "%06X)",
          (unsigned)V(W_UX, W_UY, 0, 3), (unsigned)V(W_UX, W_UY, 4, 7), (unsigned)V(W_UX, W_UY, 7, 0),
          (unsigned)V(W_UX, W_UY, 3, 3), (unsigned)V(W_UX, W_UY, 1, 1), (unsigned)prgb(0u));
    CHECK(V(W_VX, W_VY, 0, 3) == 0xFF0000u && V(W_VX, W_VY, 3, 3) == 0x808080u,
          "city walls, the window: V outside it keeps its walls (%06X %06X)", (unsigned)V(W_VX, W_VY, 0, 3),
          (unsigned)V(W_VX, W_VY, 3, 3));
    CHECK(nj > 0 && bad == 0u,
          "city walls, the window's coming: the jobs (%d) give the view a fresh compose gives (%u pixels differ)", nj,
          (unsigned)bad);
    pmod_test_csm(0, 0, 0);                           /* and its going */
    nj = pmod_pal_jobs(&f, W, H, &L, 0, jobs, 64);
    for (k = 0; k < nj; k++) {
        PresentRect o = jobs[k];
        int32_t hy;
        for (hy = o.t; hy < o.b; hy++) {
            int32_t hx;
            for (hx = o.l; hx < o.r; hx++) {
                view[(size_t)hy * (size_t)W + (size_t)hx] = CLASSIC;
            }
        }
        pmod_compose(&f, view, W, H, &L, &o);
    }
    CHECK(V(W_UX, W_UY, 0, 3) == 0xFF0000u, "city walls, the window gone: U's walls again (%06X)",
          (unsigned)V(W_UX, W_UY, 0, 3));
#undef V
    free(vr);
    free(view);
    free(f.px);
    free(scr);
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
}

/* ---- MODERN-06: the sheet's reduced levels, packed animated cells and interpolated frames ----------------------
 * A sheet of one column and three rows of 64 px cells: cell (0, 1) a one-pixel checker of red and blue, cell (0, 2)
 * animated.  The animated entry lists cells (0, 0) and (0, 2), packed two columns wide: each frame file holds cell
 * (0, 0) at the left (red: read by mistake it shows) and cell (0, 2) at the right, green in frame 0 and white in frame
 * 1, 100 ms each, interpolated.  Composed 1:1 a host pixel covers one square pixel, two sheet pixels: level 1 (32 px
 * cells) is drawn, the checker averaged to purple. */
static const char g_anim_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64,\n"
    "    \"animated\": [{\"cells\": [[0, 0], [0, 2]], \"packed\": true, \"columns\": 2,\n"
    "                  \"frames\": {\"files\": [\"f0.png\", \"f1.png\"], \"period_ms\": 100, \"interpolate\": true}}]}}\n";

#define A_L 500
#define A_T 400

static void anim_png(const char *dir, const char *name, int32_t w, int32_t h, uint32_t left, uint32_t right)
{
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t i;
    for (i = 0; i < w * h; i++) {
        px[i] = i % w < 64 ? left : right;
    }
    png = png_encode(px, w, h, 1, &len);
    write_file(dir, name, png, len);
    host_free(png);
    free(px);
}

/* the frames' cross-fade at t ms as the compositor makes it: green into white, 100 ms each, looped */
static uint32_t anim_exp(uint64_t t)
{
    uint64_t c = t % 200u;
    uint32_t a = c < 100u ? 0xFF00C000u : 0xFFFFFFFFu;
    uint32_t b = c < 100u ? 0xFFFFFFFFu : 0xFF00C000u;
    uint32_t w = (uint32_t)(((c % 100u) * 256u + 50u) / 100u);
    uint32_t r = 0u;
    int sh;
    for (sh = 0; sh < 24; sh += 8) {
        r |= (((((a >> sh) & 255u) * (256u - w) + ((b >> sh) & 255u) * w + 128u) >> 8) & 255u) << sh;
    }
    return r;
}

static void test_terrain_anim(void)
{
    char dir[1024];
    uint32_t *px = (uint32_t *)malloc(64u * 192u * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view;
    uint32_t tid[2];
    const PmodPack *p;
    const PmodTerrainAnim *an;
    PmodImg im;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentRect due = {0, 0, 0, 0};
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t nx = 0;
    uint32_t w256 = 0u;
    int32_t x;
    int32_t y;
    int k;
    size_t i;
    static const uint64_t times[3] = {50u, 100u, 150u};
    static const uint32_t want[3] = {0x80E080u, 0xFFFFFFu, 0x80E080u};
    snprintf(dir, sizeof dir, "%s/pmod-anim", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u * 192u; i++) {
        size_t yy = i / 64u;
        px[i] = yy < 64u || yy >= 128u ? 0xFF808080u : ((i % 64u + yy) & 1u) ? 0xFFFF0000u : 0xFF0000FFu;
    }
    png = png_encode(px, 64, 192, 1, &len);
    write_file(dir, "sheet.png", png, len);
    host_free(png);
    free(px);
    anim_png(dir, "f0.png", 128, 64, 0xFFFF0000u, 0xFF00C000u);
    anim_png(dir, "f1.png", 128, 64, 0xFFFF0000u, 0xFFFFFFFFu);
    write_file(dir, "manifest.json", (const uint8_t *)g_anim_manifest, sizeof g_anim_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "anim pack: loaded (%s)", present_modern_reason());
    p = pmod_pack();
    if (p == NULL) {
        free(scr);
        return;
    }
    {
        /* MODERN-18: the prewarm.  Headless has no worker (the first poll leaves everything to first use); its jobs
         * run inline: the sheet and both frames with their levels (cell 64: down to level 4), adopted by the poll,
         * the same pixels as first use makes after the pack is opened again */
        static const int lvl[4] = {0, 1, 2, 3};
        uint32_t hp[3][4];
        int32_t jobs = -1;
        int32_t settled = -1;
        int32_t nj;
        int32_t fi[3];
        int a;
        int b;
        int same = 1;
        pmod_prewarm_poll();
        CHECK(pmod_prewarm_state(&jobs, &settled) == 2 && jobs == 0,
              "prewarm: headless, no worker: nothing decoded ahead (state %d, jobs %d)",
              pmod_prewarm_state(NULL, NULL), (int)jobs);
        nj = pmod_prewarm_test_inline();
        pmod_prewarm_poll();
        CHECK(nj == 3 && pmod_prewarm_state(&jobs, &settled) == 2 && jobs == 3 && settled == 3,
              "prewarm: the sheet and its two frames decoded ahead and adopted (%d jobs, %d settled)", (int)nj,
              (int)settled);
        for (b = 0; b < 2; b++) {
            p = pmod_pack();
            fi[0] = p->terrain.sheet;
            fi[1] = p->terrain.nanim == 1 && p->terrain.anim[0].fr.n == 2 ? p->terrain.anim[0].fr.file[0] : -1;
            fi[2] = p->terrain.nanim == 1 && p->terrain.anim[0].fr.n == 2 ? p->terrain.anim[0].fr.file[1] : -1;
            for (a = 0; a < 3; a++) {
                int l;
                for (l = 0; l < 4; l++) {
                    uint32_t hsh = 2166136261u;
                    int32_t q;
                    if (pmod_img_level(fi[a], lvl[l], &im) != 0) {
                        same = 0;
                        continue;
                    }
                    for (q = 0; q < im.w * im.h; q++) {
                        hsh = (hsh ^ im.px[q]) * 16777619u;
                    }
                    hsh ^= (uint32_t)im.w * 65599u + (uint32_t)im.h;
                    if (b == 0) {
                        hp[a][l] = hsh;
                    } else {
                        same &= hp[a][l] == hsh;
                    }
                }
            }
            if (b == 0) {
                CHECK(present_modern_set_pack(dir) == 0, "prewarm: the pack opened again (first use decodes)");
            }
        }
        CHECK(same, "prewarm: the adopted images and levels equal first use's");
        p = pmod_pack();
    }
    an = p->terrain.nanim == 1 ? &p->terrain.anim[0] : NULL;
    CHECK(an != NULL && an->packed == 1 && an->cols == 2 && an->ncells == 2 && an->fr.n == 2 && an->fr.lerp == 1 &&
              an->fr.end_ms[1] == 200u,
          "anim pack: the packed entry (packed %d columns %d cells %d frames %d interpolate %d)",
          an != NULL ? an->packed : -1, an != NULL ? (int)an->cols : -1, an != NULL ? (int)an->ncells : -1,
          an != NULL ? (int)an->fr.n : -1, an != NULL ? an->fr.lerp : -1);
    /* the levels: 2 x 2 premultiplied boxes, an odd last row averaged with itself */
    CHECK(pmod_img_level(p->terrain.sheet, 1, &im) == 0 && im.w == 32 && im.h == 96 && im.px[40 * 32 + 5] == 0xFF800080u &&
              im.px[5] == 0xFF808080u,
          "levels: level 1 halves the sheet, the checker averaged (%dx%d %08X)", (int)im.w, (int)im.h,
          im.w == 32 ? (unsigned)im.px[40 * 32 + 5] : 0u);
    CHECK(pmod_img_level(p->terrain.sheet, 6, &im) == 0 && im.w == 1 && im.h == 3 && im.px[1] == 0xFF800080u &&
              pmod_img_level(p->terrain.sheet, 7, &im) == 0 && im.w == 1 && im.h == 2,
          "levels: down to one column, an odd height rounded up (%dx%d)", (int)im.w, (int)im.h);
    CHECK(pmod_img_level(p->terrain.sheet, 1, &im) == 0 && im.px[40 * 32 + 5] == 0xFF800080u,
          "levels: level 1 again from the cache");
    /* the frame index of interpolated frames */
    CHECK(pmod_frame_index(&an->fr, 50u, 0u, &nx, &w256) == 0 && nx == 1 && w256 == 128u,
          "interpolate: half way through frame 0 towards frame 1 (%d %u)", (int)nx, (unsigned)w256);
    CHECK(pmod_frame_index(&an->fr, 100u, 0u, &nx, &w256) == 1 && nx == 0 && w256 == 0u,
          "interpolate: frame 1 alone at its start (%d %u)", (int)nx, (unsigned)w256);
    CHECK(pmod_frame_index(&an->fr, 375u, 0u, &nx, &w256) == 1 && nx == 0 && w256 == 192u,
          "interpolate: looped, frame 1 three quarters towards frame 0 (%d %u)", (int)nx, (unsigned)w256);
    /* the screen: the checker tile (terrain 1) and the animated tile (terrain 2), 8 x 8 each */
    present_modern_enable(1);
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid[0] = pmod_test_tile(0x4321u, 1, ref, 0x4321u, bare);
    tid[1] = pmod_test_tile(0x4301u, 2, ref, 0x4301u, bare);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 24; x++) {
            size_t si = (size_t)(A_T + y) * (size_t)W + (size_t)(A_L + x);
            scr[si] = 80u;
            top[si] = x < 8 ? w16_prov_tile(tid[0], (uint32_t)x + 8u, (uint32_t)y + 8u)
                            : x >= 16 ? w16_prov_tile(tid[1], (uint32_t)x - 8u, (uint32_t)y + 8u) : W16_PROV_NONE;
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
#define V(x, y) view[(size_t)(A_T + (y)) * (size_t)W + (size_t)(A_L + (x))]
    for (k = 0; k < 3; k++) {
        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
            view[i] = CLASSIC;
        }
        out = all;
        pmod_set_time(times[k] * 1000u);
        pmod_compose(&f, view, W, H, &L, &out);
        CHECK(V(3, 3) == 0x800080u && V(6, 1) == 0x800080u,
              "levels: at 1:1 the checker cell from level 1, purple (%06X)", (unsigned)V(3, 3));
        CHECK(V(19, 3) == want[k] && V(22, 6) == want[k],
              "animated cell at %u ms: the packed cell of the frames cross-faded (%06X, expected %06X)",
              (unsigned)times[k], (unsigned)V(19, 3), (unsigned)want[k]);
        CHECK(V(12, 3) == CLASSIC, "animated cell at %u ms: no claim, the classic pixel", (unsigned)times[k]);
        CHECK(!pmod_anim_due((times[k] + 79u) * 1000u, NULL) && pmod_anim_due((times[k] + 80u) * 1000u, NULL) &&
                  !pmod_anim_due((times[k] + 80u) * 1000u, &due),
              "animated cell at %u ms: due one cross-fade step later, as terrain alone (not composed again)",
              (unsigned)times[k]);
        /* the step by itself: the animated tile's pixels sampled again, nothing else written */
        {
            uint32_t e2 = anim_exp(times[k] + 80u);
            uint32_t was = V(19, 3);
            /* MODERN-23: held while the player acts: no step, the view untouched; released, the step samples the
             * frame of its own time (the look and the speed kept) */
            pmod_anim_hold(1);
            CHECK(!pmod_anim_due((times[k] + 80u) * 1000u, NULL) &&
                      pmod_anim_terrain(view, W, H, (times[k] + 80u) * 1000u, &due) == 0 && present_rect_empty(&due) &&
                      V(19, 3) == was,
                  "hold (MODERN-23) at %u ms: the terrain's step not due and not taken, the view unchanged",
                  (unsigned)times[k]);
            pmod_anim_hold(0);
            CHECK(pmod_anim_terrain(view, W, H, (times[k] + 80u) * 1000u, &due) == 1 && due.l == A_L + 16 &&
                      due.r == A_L + 24 && due.t == A_T && due.b == A_T + 8 && V(19, 3) == e2 && V(22, 6) == e2 &&
                      V(3, 3) == 0x800080u && V(12, 3) == CLASSIC,
                  "animated cell at %u ms: the step at +80 ms samples the tile again alone (%d,%d,%d,%d) (%06X, "
                  "expected %06X)",
                  (unsigned)times[k], due.l, due.t, due.r, due.b, (unsigned)V(19, 3), (unsigned)e2);
            CHECK(pmod_anim_terrain(view, W, H, (times[k] + 81u) * 1000u, &due) == 0,
                  "animated cell at %u ms: no step again before the next boundary", (unsigned)times[k]);
        }
    }
#undef V
    free(view);
    {
        /* the cost of a cross-fade step: the whole screen animated terrain, composed into 1920 x 1440 (3x); and of
         * the same compose of terrain that is not animated */
        int32_t cw = 3 * W;
        int32_t ch = 3 * H;
        int pass;
        view = (uint32_t *)malloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
        present_layout_compute(&L, cw, ch, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
        for (pass = 0; pass < 2; pass++) {
            clock_t t0;
            double ms;
            for (y = 0; y < H; y++) {
                for (x = 0; x < W; x++) {
                    top[(size_t)y * (size_t)W + (size_t)x] = w16_prov_tile(tid[1 - pass], (uint32_t)x & 31u,
                                                                           (uint32_t)y & 31u);
                    scr[(size_t)y * (size_t)W + (size_t)x] = 80u;
                    f.px[(size_t)y * (size_t)W + (size_t)x] = prgb(80u);
                }
            }
            pmod_on_core_present(scr, W, H, g_rgb, &all);
            (void)pmod_take_redraw();
            pmod_set_time(10000u);
            out.l = 0;
            out.t = 0;
            out.r = cw;
            out.b = ch;
            pmod_compose(&f, view, cw, ch, &L, &out);
            pmod_comp_stats_reset();
            t0 = clock();
            for (k = 0; k < 5; k++) {
                pmod_set_time((uint64_t)(20 + 20 * k) * 1000u);
                out.l = 0;
                out.t = 0;
                out.r = cw;
                out.b = ch;
                pmod_compose(&f, view, cw, ch, &L, &out);
            }
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / 5.0;
            printf("timing: a compose of %s terrain over 640x480 -> %dx%d: %.2f ms, %u pixels drawn (informational)\n",
                   pass == 0 ? "cross-faded" : "still", (int)cw, (int)ch, ms,
                   (unsigned)(pmod_comp_stats()->drawn / 5u));
            if (pass == 0) {
                /* the step by itself (pmod_anim_terrain), as present.c's layer() takes it */
                int steps = 0;
                t0 = clock();
                for (k = 0; k < 10; k++) {
                    steps += pmod_anim_terrain(view, cw, ch, (uint64_t)(1000 + 80 * k) * 1000u, &due);
                }
                ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / 10.0;
                CHECK(steps == 10 && due.l == 0 && due.t == 0 && due.r == cw && due.b == ch,
                      "anim: every step samples the whole animated view again by itself (%d steps)", steps);
                printf("timing: a step of the animated terrain alone over %dx%d: %.2f ms (informational)\n", (int)cw,
                       (int)ch, ms);
            }
        }
        free(view);
    }
    free(f.px);
    free(scr);
}

/* ---- MODERN-23: the player first (profile.h present_interaction_rule) -------------------------------------------
 * An interaction lasts PRESENT_INTERACT_US after a key or button event, and while the damage drawn since waits, up to
 * PRESENT_INTERACT_MAX_US; a pointer's move begins none (present_note_input keeps the event's host time only for keys
 * and buttons: here through the rule with the headless clock). */
static void test_interaction(void)
{
    HostEvent e;
    CHECK(present_interaction_rule(0u, 0) && present_interaction_rule(PRESENT_INTERACT_US - 1u, 0) &&
              !present_interaction_rule(PRESENT_INTERACT_US, 0) && present_interaction_rule(PRESENT_INTERACT_US, 1) &&
              present_interaction_rule(PRESENT_INTERACT_MAX_US - 1u, 1) &&
              !present_interaction_rule(PRESENT_INTERACT_MAX_US, 1) && !present_interaction_rule(UINT64_MAX, 1),
          "interaction: %u ms after a press, then while its damage waits, up to %u ms",
          (unsigned)(PRESENT_INTERACT_US / 1000u), (unsigned)(PRESENT_INTERACT_MAX_US / 1000u));
    CHECK(PRESENT_INTERACT_SLICE_US <= 16000u, "interaction: a slice at most a display period (%u us)",
          (unsigned)PRESENT_INTERACT_SLICE_US);
    memset(&e, 0, sizeof e);
    e.type = HOST_EV_MOUSEMOVE;
    present_note_input(&e);                     /* no interaction state outside a tick: no effect to see, no crash */
    e.type = HOST_EV_KEYDOWN;
    present_note_input(&e);
    present_note_input(NULL);
    CHECK(!present_interacting(), "interaction: none before a presentation tick under the host clock");
    {
        /* the response first: the jobs over the damage first, each group in its own order, none lost or doubled */
        PresentRect jobs[6] = {{0, 0, 100, 4}, {0, 40, 100, 44}, {0, 4, 100, 8}, {0, 44, 100, 48},
                               {0, 80, 100, 84}, {50, 42, 60, 46}};
        static const int32_t want_t[6] = {40, 44, 42, 0, 4, 80};
        PresentRect r = {10, 42, 90, 46};       /* the press's damage: rows 42..45 */
        PresentRect none = {200, 200, 210, 210};
        PresentRect all = {0, 0, 100, 100};
        int i;
        int ok = 1;
        int n = present_jobs_response_first(jobs, 6, &r);
        for (i = 0; i < 6; i++) {
            ok = ok && jobs[i].t == want_t[i];
        }
        CHECK(n == 3 && ok && jobs[2].l == 50 && jobs[2].r == 60,
              "interaction: the response's 3 jobs first, each group in order (%d; %d %d %d %d %d %d)", n,
              (int)jobs[0].t, (int)jobs[1].t, (int)jobs[2].t, (int)jobs[3].t, (int)jobs[4].t, (int)jobs[5].t);
        CHECK(present_jobs_response_first(jobs, 6, &none) == 0 && jobs[0].t == 40 && jobs[5].t == 80,
              "interaction: no job over the damage: the order kept, nothing first");
        CHECK(present_jobs_response_first(jobs, 6, &all) == 0 && jobs[0].t == 40 && jobs[5].t == 80,
              "interaction: every job over the damage: one pass as before");
        CHECK(present_jobs_response_first(jobs, 0, &r) == 0 && present_jobs_response_first(NULL, 6, &r) == 0 &&
                  present_jobs_response_first(jobs, 6, NULL) == 0,
              "interaction: the response first without jobs or damage: nothing");
    }
}

/* ---- MODERN-21: the open sea still ------------------------------------------------------------------------------
 * A sheet of two columns and 14 rows of 64 px cells: the ocean quarter cells (0, 13) (set 0, open water) dark blue
 * and (1, 13) (set 1, land at the north) grey, the rest black.  The animated entry packs cells (0, 13) and (1, 13):
 * frame 0 green / red, frame 1 white / blue, 100 ms each.  Three squares side by side: the open sea with
 * PMOD_KEY_STILL (as the probe names it), the same key without it (an inland body) and a shore square whose NW
 * quarter is set 1. */
static const char g_sea_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64,\n"
    "    \"animated\": [{\"cells\": [[0, 13], [1, 13]], \"packed\": true, \"columns\": 2,\n"
    "                  \"frames\": {\"files\": [\"f0.png\", \"f1.png\"], \"period_ms\": 100}}]}}\n";

static void test_open_sea(void)
{
    char dir[1024];
    uint32_t *px = (uint32_t *)malloc(128u * 896u * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    uint8_t ref[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    uint32_t tid[3];
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentRect due = {0, 0, 0, 0};
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int k;
    size_t i;
    const uint32_t open = 0x40000000u;
    static const uint32_t water[2] = {0x00C000u, 0xFFFFFFu};   /* set 0 per frame */
    static const uint32_t shore[2] = {0xFF0000u, 0x0000FFu};   /* set 1 per frame */
    snprintf(dir, sizeof dir, "%s/pmod-sea", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 128u * 896u; i++) {
        size_t yy = i / 128u;
        px[i] = yy < 13u * 64u ? 0xFF000000u : i % 128u < 64u ? 0xFF103050u : 0xFF808080u;
    }
    png = png_encode(px, 128, 896, 1, &len);
    write_file(dir, "sheet.png", png, len);
    host_free(png);
    free(px);
    anim_png(dir, "f0.png", 128, 64, 0xFF000000u | water[0], 0xFF000000u | shore[0]);
    anim_png(dir, "f1.png", 128, 64, 0xFF000000u | water[1], 0xFF000000u | shore[1]);
    write_file(dir, "manifest.json", (const uint8_t *)g_sea_manifest, sizeof g_sea_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "sea pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || view == NULL) {
        free(scr);
        free(view);
        return;
    }
    present_modern_enable(1);
    memset(ref, 80, sizeof ref);
    memset(bare, 1, sizeof bare);
    tid[0] = pmod_test_tile(open | PMOD_KEY_STILL, 10, ref, open | PMOD_KEY_STILL, bare);
    tid[1] = pmod_test_tile(open, 10, ref, open, bare);
    tid[2] = pmod_test_tile(open | 0x10u, 10, ref, open | 0x10u, bare);
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
#define SEA_L 200
#define SEA_T 300
#define V(x, y) view[(size_t)(SEA_T + (y)) * (size_t)W + (size_t)(SEA_L + (x))]
    for (k = 0; k < 2; k++) {
        int n = k == 0 ? 1 : 3;                 /* first the still square alone, then all three */
        uint64_t t;
        memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
        memset(scr, 0, (size_t)W * (size_t)H);
        for (y = 0; y < 32; y++) {
            for (x = 0; x < 32 * n; x++) {
                size_t si = (size_t)(SEA_T + y) * (size_t)W + (size_t)(SEA_L + x);
                scr[si] = 80u;
                top[si] = w16_prov_tile(tid[x / 32], (uint32_t)x & 31u, (uint32_t)y);
            }
        }
        pmod_on_core_present(scr, W, H, g_rgb, &all);
        (void)pmod_take_redraw();
        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
            f.px[i] = prgb(scr[i]);
        }
        for (t = 0u; t < 2u; t++) {
            uint64_t ms = 1000u * (uint64_t)(k + 1) + 50u + 100u * t;
            for (i = 0u; i < (size_t)W * (size_t)H; i++) {
                view[i] = CLASSIC;
            }
            out = all;
            pmod_set_time(ms * 1000u);
            pmod_compose(&f, view, W, H, &L, &out);
            CHECK(V(8, 8) == 0x103050u && V(24, 24) == 0x103050u && V(16, 2) == 0x103050u,
                  "open sea at %u ms: the sheet's own cell, still (%06X %06X)", (unsigned)ms, (unsigned)V(8, 8),
                  (unsigned)V(24, 24));
            if (n == 3) {
                CHECK(V(32 + 8, 8) == water[t] && V(32 + 24, 24) == water[t],
                      "inland open water at %u ms: the frame's set-0 cell (%06X, expected %06X)", (unsigned)ms,
                      (unsigned)V(32 + 8, 8), (unsigned)water[t]);
                CHECK(V(64 + 8, 8) == shore[t] && V(64 + 24, 8) == water[t] && V(64 + 24, 24) == water[t],
                      "shore square at %u ms: its shore quarter and its open quarters both from the frame (%06X %06X)",
                      (unsigned)ms, (unsigned)V(64 + 8, 8), (unsigned)V(64 + 24, 8));
            }
        }
        {
            uint64_t far = (1000u * (uint64_t)(k + 1) + 400u) * 1000u;
            if (n == 1) {
                CHECK(!pmod_anim_due(far, NULL) && pmod_anim_terrain(view, W, H, far, &due) == 0,
                      "open sea alone: no animated terrain, no step due");
            } else {
                CHECK(pmod_anim_due(far, NULL) && pmod_anim_terrain(view, W, H, far, &due) == 1 &&
                          due.l == SEA_L + 32 && due.r == SEA_L + 96 && due.t == SEA_T && due.b == SEA_T + 32,
                      "inland and shore squares: the step redraws them alone, not the still square (%d,%d,%d,%d)",
                      due.l, due.t, due.r, due.b);
            }
        }
    }
#undef V
#undef SEA_L
#undef SEA_T
    free(f.px);
    free(view);
    free(scr);
}

/* ---- MODERN-22: an animated entry's still part --------------------------------------------------------------------
 * Picture 20 (table 11, 16 x 16 of byte 75) drawn whole, 1:1; its asset's two frames (64 x 64, four image pixels a
 * screen pixel) are alike but for their top-right 16 x 16 (the smoke: red, then blue; elsewhere green), 100 ms each,
 * interpolated.  Before both frames are decoded every pixel is animated; once they are, only the pixels whose samples
 * reach the smoke are: the step's rectangle holds the smoke's 4 x 4 screen pixels and the samples' margin, the memo
 * keeps the rest, and the view is the one an entry animated everywhere gives (pmod_test_still(0)) at every time. */
static const char g_still_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"smoke\", \"pic\": 20, \"x\": 0, \"y\": 0, \"w\": 16, \"h\": 16, \"file\": \"s0.png\",\n"
    "              \"frames\": {\"files\": [\"s0.png\", \"s1.png\"], \"period_ms\": 100, \"interpolate\": true}}]}\n";

#define ST_L 560
#define ST_T 420

static void still_png(const char *dir, const char *name, uint32_t smoke)
{
    uint32_t *px = (uint32_t *)malloc(64u * 64u * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t i;
    for (i = 0; i < 64 * 64; i++) {
        px[i] = i % 64 >= 48 && i / 64 < 16 ? smoke : 0xFF00C000u;
    }
    png = png_encode(px, 64, 64, 1, &len);
    write_file(dir, name, png, len);
    host_free(png);
    free(px);
}

static void test_still_frames(void)
{
    char dir[1024];
    uint8_t pic[16 * 16];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view;
    uint32_t *ref;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentRect fr[PMOD_DUE_MAX];
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int n;
    int k;
    size_t i;
    size_t bad = 0u;
    snprintf(dir, sizeof dir, "%s/pmod-still", g_out);
    (void)MKDIR(dir);
    still_png(dir, "s0.png", 0xFFFF0000u);
    still_png(dir, "s1.png", 0xFF0000FFu);
    write_file(dir, "manifest.json", (const uint8_t *)g_still_manifest, sizeof g_still_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "still pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || scr == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    pmod_test_still(1);
    memset(pic, 75, sizeof pic);
    (void)pmod_test_pic(11u, 20u, 0u, 16, 16, pic);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            size_t si = (size_t)(ST_T + y) * (size_t)W + (size_t)(ST_L + x);
            scr[si] = 75u;
            top[si] = w16_prov_pic(11u, (uint32_t)x, (uint32_t)y);
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    ref = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_compose(&f, view, W, H, &L, &out);    /* frame 0 alone (no cross-fade yet): frame 1 not decoded */
    n = pmod_take_due_n(&L, &f, 80000u, fr, PMOD_DUE_MAX);
    CHECK(n == 1 && fr[0].l == ST_L && fr[0].t == ST_T && fr[0].r == ST_L + 16 && fr[0].b == ST_T + 16,
          "still: before the table is made, every pixel of the animated entry is animated (%d: %d,%d,%d,%d)", n,
          n > 0 ? fr[0].l : 0, n > 0 ? fr[0].t : 0, n > 0 ? fr[0].r : 0, n > 0 ? fr[0].b : 0);
    out = all;
    pmod_set_time(50000u);
    pmod_compose(&f, view, W, H, &L, &out);    /* the cross-fade: frame 1 decoded (the table tried again later) */
    (void)pmod_take_due_n(&L, &f, 130000u, fr, PMOD_DUE_MAX);
    /* half a second on the table is made (every frame decoded); the next compose notes the smoke only */
    out = all;
    pmod_set_time(650000u);
    pmod_compose(&f, view, W, H, &L, &out);
    n = pmod_take_due_n(&L, &f, 730000u, fr, PMOD_DUE_MAX);
    CHECK(n == 1 && fr[0].l >= ST_L + 9 && fr[0].l <= ST_L + 12 && fr[0].r == ST_L + 16 && fr[0].t == ST_T &&
              fr[0].b >= ST_T + 4 && fr[0].b <= ST_T + 7,
          "still: the step's rectangle is the smoke and the samples' margin (%d: %d,%d,%d,%d)", n, n > 0 ? fr[0].l : 0,
          n > 0 ? fr[0].t : 0, n > 0 ? fr[0].r : 0, n > 0 ? fr[0].b : 0);
#define V(x, y) view[(size_t)(ST_T + (y)) * (size_t)W + (size_t)(ST_L + (x))]
    CHECK(V(2, 10) == 0x00C000u && (V(14, 1) & 0x00FF00u) == 0u && V(14, 1) != 0u,
          "still: the still part green, the smoke red and blue at 650 ms (%06X %06X)", (unsigned)V(2, 10),
          (unsigned)V(14, 1));
    /* the same views as an entry animated everywhere gives without the caches, at several times; the view composed
     * with the memo a little earlier first, so its still pixels are the memo's */
    for (k = 0; k < 6; k++) {
        uint64_t t = 800000u + 37000u * (uint64_t)k;
        size_t j;
        for (j = 0u; j < (size_t)W * (size_t)H; j++) {
            ref[j] = CLASSIC;
        }
        pmod_test_caches(0);
        pmod_test_still(0);
        out = all;
        pmod_set_time(t);
        pmod_compose(&f, ref, W, H, &L, &out);
        pmod_test_caches(1);
        pmod_test_still(1);
        out = all;
        pmod_set_time(t - 61000u);
        pmod_compose(&f, view, W, H, &L, &out);
        out = all;
        pmod_set_time(t);
        pmod_compose(&f, view, W, H, &L, &out);
        for (y = -2; y < 18; y++) {
            for (x = -2; x < 18; x++) {
                size_t si = (size_t)(ST_T + y) * (size_t)W + (size_t)(ST_L + x);
                bad += view[si] != ref[si];
            }
        }
    }
    CHECK(bad == 0u, "still: the views equal an entry animated everywhere at six times (%u pixels differ)",
          (unsigned)bad);
    {
        /* the memo keeps the still pixels: a later whole compose gives them as it made them */
        uint64_t reused;
        pmod_comp_stats_reset();
        out.l = ST_L;
        out.t = ST_T;
        out.r = ST_L + 16;
        out.b = ST_T + 16;
        pmod_set_time(1500000u);
        pmod_compose(&f, view, W, H, &L, &out);
        reused = pmod_comp_stats()->reused;
        CHECK(reused >= 16u * 16u - 7u * 7u && V(14, 1) != 0x00C000u,
              "still: the memo keeps the still pixels (%llu of 256 reused), the smoke drawn (%06X)",
              (unsigned long long)reused, (unsigned)V(14, 1));
    }
#undef V
    free(ref);
    free(view);
    free(f.px);
    free(scr);
}
#undef ST_L
#undef ST_T

/* ---- MODERN-22: the animated terrain's still part -----------------------------------------------------------------
 * test_terrain_anim's sheet and packed entry, its frames not interpolated: the animated cell (0, 2) is grey in its left
 * half in both frames and green, then white in its right half (100 ms each).  One square of it drawn 1:1 (level 1:
 * 32 px composites).  Before frame 1 is decoded the whole square is animated terrain; the table is tried again at
 * pmod_take_redraw (half a second on), which then asks for the view again; then only the pixels whose samples reach
 * the right half are: the step's rectangle starts in the square's middle, the memo keeps the rest, and the views are
 * those of an entry animated everywhere (pmod_test_still(0)). */
static const char g_tstill_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64,\n"
    "    \"animated\": [{\"cells\": [[0, 0], [0, 2]], \"packed\": true, \"columns\": 2,\n"
    "                  \"frames\": {\"files\": [\"f0.png\", \"f1.png\"], \"period_ms\": 100}}]}}\n";

static void tstill_png(const char *dir, const char *name, uint32_t right)
{
    uint32_t *px = (uint32_t *)malloc(128u * 64u * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t i;
    for (i = 0; i < 128 * 64; i++) {
        px[i] = i % 128 < 64 ? 0xFFFF0000u : i % 128 < 96 ? 0xFF808080u : right;
    }
    png = png_encode(px, 128, 64, 1, &len);
    write_file(dir, name, png, len);
    host_free(png);
    free(px);
}

#define TS_L 360
#define TS_T 200

static void test_terrain_still(void)
{
    char dir[1024];
    uint32_t *px = (uint32_t *)malloc(64u * 192u * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    uint8_t ref8[32 * 32];
    uint8_t bare[32 * 32];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    uint32_t *ref = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    uint32_t tid;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentRect due = {0, 0, 0, 0};
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int k;
    int r1;
    int r2;
    size_t i;
    size_t bad = 0u;
    snprintf(dir, sizeof dir, "%s/pmod-tstill", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u * 192u; i++) {
        size_t yy = i / 64u;
        px[i] = yy < 64u || yy >= 128u ? 0xFF808080u : 0xFF0000FFu;
    }
    png = png_encode(px, 64, 192, 1, &len);
    write_file(dir, "sheet.png", png, len);
    host_free(png);
    free(px);
    tstill_png(dir, "f0.png", 0xFF00C000u);
    tstill_png(dir, "f1.png", 0xFFFFFFFFu);
    write_file(dir, "manifest.json", (const uint8_t *)g_tstill_manifest, sizeof g_tstill_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "terrain still pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || view == NULL || ref == NULL || scr == NULL) {
        free(scr);
        free(view);
        free(ref);
        return;
    }
    present_modern_enable(1);
    pmod_test_still(1);
    memset(ref8, 80, sizeof ref8);
    memset(bare, 1, sizeof bare);
    tid = pmod_test_tile(0x4301u, 2, ref8, 0x4301u, bare);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            size_t si = (size_t)(TS_T + y) * (size_t)W + (size_t)(TS_L + x);
            scr[si] = 80u;
            top[si] = w16_prov_tile(tid, (uint32_t)x, (uint32_t)y);
        }
    }
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
#define V(x, y) view[(size_t)(TS_T + (y)) * (size_t)W + (size_t)(TS_L + (x))]
    out = all;
    pmod_set_time(50000u);
    pmod_compose(&f, view, W, H, &L, &out);    /* frame 0 alone: frame 1 not decoded, no table */
    CHECK(pmod_anim_terrain(view, W, H, 100000u, &due) == 1 && due.l == TS_L && due.r == TS_L + 32 &&
              due.t == TS_T && due.b == TS_T + 32 && V(4, 10) == 0x808080u && V(28, 10) == 0xFFFFFFu,
          "terrain still: before the table, the whole square is animated terrain (%d,%d,%d,%d) (%06X %06X)", due.l,
          due.t, due.r, due.b, (unsigned)V(4, 10), (unsigned)V(28, 10));
    out = all;
    pmod_set_time(150000u);
    pmod_compose(&f, view, W, H, &L, &out);    /* frame 1 decoded; the table not tried again yet */
    pmod_set_time(300000u);
    r1 = pmod_take_redraw();
    pmod_set_time(700000u);
    r2 = pmod_take_redraw();
    k = pmod_take_redraw();
    CHECK(r1 == 0 && r2 == 1 && k == 0,
          "terrain still: the table made at pmod_take_redraw half a second on, and the view asked for again once "
          "(%d %d %d)", r1, r2, k);
    out = all;
    pmod_compose(&f, view, W, H, &L, &out);
    CHECK(pmod_anim_terrain(view, W, H, 800000u, &due) == 1 && due.l >= TS_L + 9 && due.l <= TS_L + 14 &&
              due.r == TS_L + 32 && due.t == TS_T && due.b == TS_T + 32,
          "terrain still: the step's rectangle is the moving half and the samples' margin (%d,%d,%d,%d)", due.l, due.t,
          due.r, due.b);
    CHECK(V(4, 10) == 0x808080u && V(28, 10) == 0x00C000u,
          "terrain still: the still half grey, the moving half green at 800 ms (%06X %06X)", (unsigned)V(4, 10),
          (unsigned)V(28, 10));
    /* the same views as the entry animated everywhere gives without the caches, at several times; the view composed
     * with the memo a little earlier first, so its still pixels are the memo's */
    for (k = 0; k < 6; k++) {
        uint64_t t = 1000000u + 37000u * (uint64_t)k;
        size_t j;
        for (j = 0u; j < (size_t)W * (size_t)H; j++) {
            ref[j] = CLASSIC;
        }
        pmod_test_caches(0);
        pmod_test_still(0);
        out = all;
        pmod_set_time(t);
        pmod_compose(&f, ref, W, H, &L, &out);
        pmod_test_caches(1);
        pmod_test_still(1);
        (void)pmod_take_redraw();
        out = all;
        pmod_set_time(t - 61000u);
        pmod_compose(&f, view, W, H, &L, &out);
        out = all;
        pmod_set_time(t);
        pmod_compose(&f, view, W, H, &L, &out);
        for (y = -2; y < 34; y++) {
            for (x = -2; x < 34; x++) {
                size_t si = (size_t)(TS_T + y) * (size_t)W + (size_t)(TS_L + x);
                bad += view[si] != ref[si];
            }
        }
    }
    CHECK(bad == 0u, "terrain still: the views equal the entry animated everywhere at six times (%u pixels differ)",
          (unsigned)bad);
    {
        /* the memo keeps the still pixels: a later whole compose gives them as it made them */
        uint64_t reused;
        pmod_comp_stats_reset();
        out.l = TS_L;
        out.t = TS_T;
        out.r = TS_L + 32;
        out.b = TS_T + 32;
        pmod_set_time(1600000u);
        pmod_compose(&f, view, W, H, &L, &out);
        reused = pmod_comp_stats()->reused;
        CHECK(reused >= 32u * 9u && V(4, 10) == 0x808080u && V(28, 10) == 0x00C000u,
              "terrain still: the memo keeps the still pixels (%llu of 1024 reused) (%06X %06X)",
              (unsigned long long)reused, (unsigned)V(4, 10), (unsigned)V(28, 10));
    }
    /* without the tables, the whole square animated again */
    pmod_test_still(0);
    pmod_test_caches(1);                        /* (the memo forgotten) */
    out = all;
    pmod_set_time(2000000u);
    pmod_compose(&f, view, W, H, &L, &out);
    CHECK(pmod_anim_terrain(view, W, H, 2100000u, &due) == 1 && due.l == TS_L && due.r == TS_L + 32,
          "terrain still: pmod_test_still(0) animates the whole square (%d,%d,%d,%d)", due.l, due.t, due.r, due.b);
    pmod_test_still(1);
#undef V
    free(ref);
    free(view);
    free(f.px);
    free(scr);
}
#undef TS_L
#undef TS_T

/* ---- MODERN-13: covers off the map ------------------------------------------------------------------------------
 * A backdrop (picture 16, table 8, 40 x 30, byte 50, art green) drawn opaque; over it a figure of the sheet picture 17
 * (table 9, 20 x 10: two 10 x 10 frames, each with a 4 x 4 silhouette of byte 60 at (3..6, 3..6)), drawn keyed (below:
 * the backdrop).  Frame 0's art is red with a transparent pixel at (4, 4), frame 1's blue; both `cover`.  In the
 * figure's rectangle: a badge (picture 18, table 10, 4 x 4, byte 70, layer 1, yellow) at (0..3, 6..9) over the backdrop,
 * a fill (MATERIAL 90) drawn over the figure's silhouette pixel (6, 6), a backdrop fill (MATERIAL 91, below NONE) at
 * (8, 1), a glyph pixel at (1, 1), and a dialog window over (8..9, 5..9).  Then frame 0 becomes frame 1 in place and the
 * figure moves 12 pixels right, each with a core damage of the silhouettes only: the footprints are composed again
 * through pmod_take_due_n (no trail).  A pack without `cover` draws only the silhouette. */
#define CV_L 440                                /* the backdrop's corner */
#define CV_T 400
#define CV_FX (CV_L + 10)                       /* the figure's rectangle */
#define CV_FY (CV_T + 8)

static const char g_cover_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"bd\", \"pic\": 16, \"x\": 0, \"y\": 0, \"w\": 40, \"h\": 30, \"file\": \"green.png\"},\n"
    "    {\"id\": \"fig/0\", \"pic\": 17, \"x\": 0, \"y\": 0, \"w\": 10, \"h\": 10, \"file\": \"f0.png\", \"cover\": true},\n"
    "    {\"id\": \"fig/1\", \"pic\": 17, \"x\": 10, \"y\": 0, \"w\": 10, \"h\": 10, \"file\": \"f1.png\", \"cover\": true},\n"
    "    {\"id\": \"badge\", \"pic\": 18, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"layer\": 1, \"file\": \"yellow.png\"},\n"
    "    {\"id\": \"whole\", \"pic\": 19, \"file\": \"yellow.png\", \"cover\": true}]}\n";
static const char g_nocover_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"bd\", \"pic\": 16, \"x\": 0, \"y\": 0, \"w\": 40, \"h\": 30, \"file\": \"green.png\"},\n"
    "    {\"id\": \"fig/0\", \"pic\": 17, \"x\": 0, \"y\": 0, \"w\": 10, \"h\": 10, \"file\": \"f0.png\"},\n"
    "    {\"id\": \"fig/1\", \"pic\": 17, \"x\": 10, \"y\": 0, \"w\": 10, \"h\": 10, \"file\": \"f1.png\"},\n"
    "    {\"id\": \"badge\", \"pic\": 18, \"x\": 0, \"y\": 0, \"w\": 4, \"h\": 4, \"layer\": 1, \"file\": \"yellow.png\"}]}\n";

typedef struct CvScene {
    uint8_t *scr;
    uint32_t *top, *below, *view;
    PresentFrame f;
    PresentLayout L;
    int windows;
} CvScene;

/* the figure's frame `fr` with its rectangle's corner at (x0, y0): the silhouette over the backdrop (below: the old
 * top); `put` 0 gives the backdrop back there */
static void cv_figure(CvScene *s, int32_t x0, int32_t y0, int fr, int put)
{
    int32_t x;
    int32_t y;
    for (y = 3; y < 7; y++) {
        for (x = 3; x < 7; x++) {
            size_t si = (size_t)(y0 + y) * (size_t)W16_SCREEN_W + (size_t)(x0 + x);
            if (put) {
                s->below[si] = s->top[si];
                s->top[si] = w16_prov_pic(9u, (uint32_t)(10 * fr + x), (uint32_t)y);
                s->scr[si] = 60u;
            } else {
                s->top[si] = w16_prov_pic(8u, (uint32_t)(x0 + x - CV_L), (uint32_t)(y0 + y - CV_T));
                s->below[si] = W16_PROV_NONE;
                s->scr[si] = 50u;
            }
        }
    }
}

/* a core present of damage d, then layer()'s compose: the classic frame over the damage, the compose, then each
 * rectangle pmod_take_due_n gives (the classic frame again, composed); the count of those */
static int cv_present(CvScene *s, const PresentRect *d, int whole)
{
    PresentRect fr[PMOD_DUE_MAX];
    PresentRect out;
    int32_t x;
    int32_t y;
    int n;
    int k;
    size_t i;
    pmod_on_core_present(s->scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, d);
    (void)pmod_take_redraw();
    if (s->windows) {
        /* topmost first: the dialog, then the window the figure is drawn in (pmod_on_core_present read the
         * emulation's, none) */
        pmod_test_window(0, 0, 0, 0, NULL);
        pmod_test_window(CV_FX + 8, CV_FY + 5, CV_FX + 10, CV_FY + 10, "Dialog");
        pmod_test_window(CV_L - 20, CV_T - 20, CV_L + 60, CV_T + 50, "Main");
    }
    for (i = 0u; i < (size_t)W16_SCREEN_W * W16_SCREEN_H; i++) {
        s->f.px[i] = prgb(s->scr[i]);
    }
    if (whole) {
        for (i = 0u; i < (size_t)W16_SCREEN_W * W16_SCREEN_H; i++) {
            s->view[i] = CLASSIC;
        }
    } else {
        for (y = d->t; y < d->b; y++) {
            for (x = d->l; x < d->r; x++) {
                s->view[(size_t)y * W16_SCREEN_W + (size_t)x] = s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x];
            }
        }
    }
    out = *d;
    pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    n = pmod_take_due_n(&s->L, &s->f, 1000u, fr, PMOD_DUE_MAX);
    for (k = 0; k < n; k++) {
        for (y = fr[k].t; y < fr[k].b; y++) {
            for (x = fr[k].l; x < fr[k].r; x++) {
                s->view[(size_t)y * W16_SCREEN_W + (size_t)x] = s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x];
            }
        }
        out = fr[k];
        pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    }
    return n;
}

/* MODERN-22: a core present of damage d composed as present.c's pass composes it: the pass's jobs (pmod_pal_jobs), each
 * over the classic frame, then the due rectangles; the jobs' count (-1: refused, the damage composed instead) */
static int cv_pass(CvScene *s, const PresentRect *d)
{
    PresentRect jobs[64];
    PresentRect fr[PMOD_DUE_MAX];
    PresentRect out;
    int32_t x;
    int32_t y;
    int nj;
    int n;
    int k;
    size_t i;
    pmod_on_core_present(s->scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, d);
    (void)pmod_take_redraw();
    for (i = 0u; i < (size_t)W16_SCREEN_W * W16_SCREEN_H; i++) {
        s->f.px[i] = prgb(s->scr[i]);
    }
    pmod_set_time(0u);
    nj = pmod_pal_jobs(&s->f, W16_SCREEN_W, W16_SCREEN_H, &s->L, 0, jobs, 64);
    if (nj < 0) {
        jobs[0] = *d;
    }
    for (k = 0; k < (nj < 0 ? 1 : nj); k++) {
        for (y = jobs[k].t; y < jobs[k].b; y++) {
            for (x = jobs[k].l; x < jobs[k].r; x++) {
                s->view[(size_t)y * W16_SCREEN_W + (size_t)x] = s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x];
            }
        }
        out = jobs[k];
        pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    }
    n = pmod_take_due_n(&s->L, &s->f, 1000u, fr, PMOD_DUE_MAX);
    for (k = 0; k < n; k++) {
        for (y = fr[k].t; y < fr[k].b; y++) {
            for (x = fr[k].l; x < fr[k].r; x++) {
                s->view[(size_t)y * W16_SCREEN_W + (size_t)x] = s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x];
            }
        }
        out = fr[k];
        pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    }
    return nj;
}

/* MODERN-22: the view of a whole fresh compose (over the classic frame, then the due rectangles) against s->view
 * inside rectangle r: the pixels that differ */
static size_t cv_against_whole(CvScene *s, const PresentRect *r)
{
    uint32_t *keep = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    PresentRect all;
    PresentRect fr[PMOD_DUE_MAX];
    PresentRect out;
    size_t bad = 0u;
    size_t i;
    int32_t x;
    int32_t y;
    int n;
    int k;
    memcpy(keep, s->view, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memcpy(s->view, s->f.px, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    all.l = 0;
    all.t = 0;
    all.r = W16_SCREEN_W;
    all.b = W16_SCREEN_H;
    pmod_comp_invalidate();
    out = all;
    pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    n = pmod_take_due_n(&s->L, &s->f, 1000u, fr, PMOD_DUE_MAX);
    for (k = 0; k < n; k++) {
        for (y = fr[k].t; y < fr[k].b; y++) {
            for (x = fr[k].l; x < fr[k].r; x++) {
                s->view[(size_t)y * W16_SCREEN_W + (size_t)x] = s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x];
            }
        }
        out = fr[k];
        pmod_compose(&s->f, s->view, W16_SCREEN_W, W16_SCREEN_H, &s->L, &out);
    }
    for (y = r->t; y < r->b; y++) {
        for (x = r->l; x < r->r; x++) {
            i = (size_t)y * W16_SCREEN_W + (size_t)x;
            bad += keep[i] != s->view[i];
        }
    }
    free(keep);
    return bad;
}

static void test_cover(void)
{
    char dir[1024];
    uint32_t px[10 * 10];
    uint8_t *png;
    size_t len;
    uint8_t pic[40 * 30];
    const char *notes = NULL;
    const char *t;
    uint32_t nn;
    uint32_t i;
    int noted = 0;
    int32_t x;
    int32_t y;
    int n;
    CvScene s;
    PresentRect fr[PMOD_DUE_MAX];
    PresentRect all;
    PresentRect d;
    memset(&s, 0, sizeof s);
    snprintf(dir, sizeof dir, "%s/pmod-cover", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 100u; i++) {
        px[i] = i == 44u ? 0x00000000u : 0xFFFF0000u;
    }
    png = png_encode(px, 10, 10, 1, &len);
    write_file(dir, "f0.png", png, len);
    host_free(png);
    flat_png(dir, "f1.png", 10, 10, 0xFF0000FFu);
    flat_png(dir, "green.png", 40, 30, 0xFF00C000u);
    flat_png(dir, "yellow.png", 4, 4, 0xFFFFFF00u);
    write_file(dir, "manifest.json", (const uint8_t *)g_cover_manifest, sizeof g_cover_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "cover pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        return;
    }
    nn = pmod_pack_notes(&notes);
    for (i = 0u, t = notes; i < nn && t != NULL; i++, t += strlen(t) + 1u) {
        noted |= strstr(t, "whole") != NULL && strstr(t, "cover needs a rectangle") != NULL;
    }
    CHECK(pmod_pack()->any_cover == 1u && pmod_pack()->nassets == 5 && pmod_pack()->assets[1].cover == 1 &&
              pmod_pack()->assets[2].cover == 1 && pmod_pack()->assets[0].cover == 0 &&
              pmod_pack()->assets[4].cover == 0 && noted,
          "cover pack: `cover` read per rectangle; on a whole picture it is ignored with a note (%d)", noted);
    present_modern_enable(1);
    memset(pic, 50, sizeof pic);
    (void)pmod_test_pic(8u, 16u, 0u, 40, 30, pic);
    memset(pic, 0, 200u);
    for (y = 3; y < 7; y++) {
        for (x = 3; x < 7; x++) {
            pic[y * 20 + x] = 60u;
            pic[y * 20 + 10 + x] = 60u;
        }
    }
    (void)pmod_test_pic(9u, 17u, 0u, 20, 10, pic);
    memset(pic, 70, 16u);
    (void)pmod_test_pic(10u, 18u, 0u, 4, 4, pic);
    s.scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    s.top = w16_prov_store_top(w16_prov_screen_store());
    s.below = w16_prov_store_below(w16_prov_screen_store());
    s.view = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    s.f.w = W16_SCREEN_W;
    s.f.h = W16_SCREEN_H;
    s.f.px = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    s.windows = 1;
    present_layout_compute(&s.L, W16_SCREEN_W, W16_SCREEN_H, W16_SCREEN_W, W16_SCREEN_H, PRESENT_INTEGER,
                           PRESENT_NEAREST, PRESENT_SQUARE);
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    for (y = 0; y < 30; y++) {
        for (x = 0; x < 40; x++) {
            size_t si = (size_t)(CV_T + y) * W16_SCREEN_W + (size_t)(CV_L + x);
            s.top[si] = w16_prov_pic(8u, (uint32_t)x, (uint32_t)y);
            s.scr[si] = 50u;
        }
    }
    cv_figure(&s, CV_FX, CV_FY, 0, 1);
    for (y = 6; y < 10; y++) {                  /* the badge (layer 1) over the backdrop */
        for (x = 0; x < 4; x++) {
            size_t si = (size_t)(CV_FY + y) * W16_SCREEN_W + (size_t)(CV_FX + x);
            s.below[si] = s.top[si];
            s.top[si] = w16_prov_pic(10u, (uint32_t)x, (uint32_t)(y - 6));
            s.scr[si] = 70u;
        }
    }
    {
        size_t si = (size_t)(CV_FY + 6) * W16_SCREEN_W + (size_t)(CV_FX + 6);   /* a fill drawn over the figure */
        s.below[si] = s.top[si];
        s.top[si] = w16_prov_material(90u);
        s.scr[si] = 90u;
        si = (size_t)(CV_FY + 1) * W16_SCREEN_W + (size_t)(CV_FX + 8);          /* a fill of the backdrop */
        s.top[si] = w16_prov_material(91u);
        s.below[si] = W16_PROV_NONE;
        s.scr[si] = 91u;
        si = (size_t)(CV_FY + 1) * W16_SCREEN_W + (size_t)(CV_FX + 1);          /* text */
        s.top[si] = w16_prov_glyph(3u, 65u, 1u, 1u);
        s.scr[si] = 15u;
    }
    all.l = 0;
    all.t = 0;
    all.r = W16_SCREEN_W;
    all.b = W16_SCREEN_H;
    (void)cv_present(&s, &all, 1);
#define V(x, y) s.view[(size_t)(CV_FY + (y)) * W16_SCREEN_W + (size_t)(CV_FX + (x))]
    CHECK(V(0, 0) == 0xFF0000u && V(9, 2) == 0xFF0000u && V(-1, 0) == 0x00C000u &&
              V(10, 0) == 0x00C000u,
          "cover: the figure's art over the backdrop in its whole rectangle, not beyond (%06X %06X, %06X %06X)",
          (unsigned)V(0, 0), (unsigned)V(9, 2), (unsigned)V(-1, 0), (unsigned)V(10, 0));
    CHECK(V(5, 5) == 0xFF0000u && V(4, 4) == 0x00C000u,
          "cover: its own pixels drawn; where its art is transparent the backdrop's art shows, not the classic "
          "figure (%06X %06X)",
          (unsigned)V(5, 5), (unsigned)V(4, 4));
    CHECK(V(1, 7) == 0xFFFF00u && V(3, 9) == 0xFFFF00u,
          "cover: never over an instance of a higher layer (%06X)", (unsigned)V(1, 7));
    CHECK(V(6, 6) == prgb(90u), "cover: never over a fill drawn over the figure (%06X)", (unsigned)V(6, 6));
    CHECK(V(8, 1) == 0xFF0000u, "cover: over a fill of the backdrop (%06X)", (unsigned)V(8, 1));
    CHECK(V(1, 1) == CLASSIC || V(1, 1) == prgb(15u), "cover: never over text (%06X)", (unsigned)V(1, 1));
    CHECK(V(9, 8) == 0x00C000u && V(8, 5) == 0x00C000u && V(7, 8) == 0xFF0000u,
          "cover: never inside another window (%06X %06X, beside it %06X)", (unsigned)V(9, 8), (unsigned)V(8, 5),
          (unsigned)V(7, 8));
    CHECK(pmod_take_due_n(&s.L, &s.f, 1000u, fr, PMOD_DUE_MAX) == 0, "cover: nothing left due after the compose");
    /* frame 0 becomes frame 1 in place: the core's damage is the silhouette alone */
    s.windows = 0;
    pmod_test_window(0, 0, 0, 0, NULL);
    for (y = 3; y < 7; y++) {
        for (x = 3; x < 7; x++) {
            size_t si = (size_t)(CV_FY + y) * W16_SCREEN_W + (size_t)(CV_FX + x);
            if (w16_prov_kind(s.top[si]) == W16_PROV_PIC) {
                s.top[si] = w16_prov_pic(9u, (uint32_t)(10 + x), (uint32_t)y);
            }
        }
    }
    d.l = CV_FX + 3;
    d.t = CV_FY + 3;
    d.r = CV_FX + 7;
    d.b = CV_FY + 7;
    n = cv_present(&s, &d, 0);
    CHECK(n >= 1 && V(0, 0) == 0x0000FFu && V(9, 2) == 0x0000FFu && V(8, 1) == 0x0000FFu && V(4, 4) == 0x0000FFu &&
              V(1, 7) == 0xFFFF00u,
          "cover, a frame switched in place: the whole rectangle shows the new frame, outside the core's damage too "
          "(%d rectangles; %06X %06X %06X)",
          n, (unsigned)V(0, 0), (unsigned)V(9, 2), (unsigned)V(8, 1));
    /* frame 1 moves 12 pixels right: the backdrop again at the old silhouette */
    cv_figure(&s, CV_FX, CV_FY, 1, 0);
    cv_figure(&s, CV_FX + 12, CV_FY, 1, 1);
    d.l = CV_FX + 3;
    d.t = CV_FY + 3;
    d.r = CV_FX + 12 + 7;
    d.b = CV_FY + 7;
    n = cv_present(&s, &d, 0);
    CHECK(n >= 1 && V(0, 0) == 0x00C000u && V(9, 1) == 0x00C000u && V(8, 1) == prgb(91u) && V(5, 5) == 0x00C000u,
          "cover, moved: no trail where the figure was (%d rectangles; %06X %06X %06X %06X)", n, (unsigned)V(0, 0),
          (unsigned)V(9, 1), (unsigned)V(8, 1), (unsigned)V(5, 5));
    CHECK(V(12, 0) == 0x0000FFu && V(21, 9) == 0x0000FFu && V(17, 5) == 0x0000FFu && V(22, 0) == 0x00C000u,
          "cover, moved: the whole new rectangle drawn (%06X %06X %06X %06X)", (unsigned)V(12, 0), (unsigned)V(21, 9),
          (unsigned)V(17, 5), (unsigned)V(22, 0));
    /* MODERN-22: the figure blinks off and on (a local change whose cover goes and comes): the pass's own jobs, not the
     * whole damage, give the view a whole compose gives */
    {
        PresentRect area;
        int k;
        area.l = CV_L - 24;
        area.t = CV_T - 24;
        area.r = CV_L + 64;
        area.b = CV_T + 54;
        /* a second figure stays (the covers do not go altogether, which forgets every pixel) */
        cv_figure(&s, CV_L, CV_FY, 0, 1);
        d.l = CV_L + 3;
        d.t = CV_FY + 3;
        d.r = CV_L + 7;
        d.b = CV_FY + 7;
        (void)cv_pass(&s, &d);
        d.l = CV_FX + 12 + 3;
        d.r = CV_FX + 12 + 7;
        (void)cv_pass(&s, &d);                  /* the earlier presents' local changes taken */
        for (k = 0; k < 2; k++) {
            int nj;
            size_t bad;
            cv_figure(&s, CV_FX + 12, CV_FY, 1, k);
            nj = cv_pass(&s, &d);
            bad = cv_against_whole(&s, &area);
            CHECK(nj > 0 && bad == 0u && V(17, 5) == (k == 0 ? 0x00C000u : 0x0000FFu),
                  "cover, the figure %s: the pass's jobs (%d, not refused) and the due rectangles give the whole "
                  "compose's view (%u pixels differ; %06X)",
                  k == 0 ? "gone" : "back", nj, (unsigned)bad, (unsigned)V(17, 5));
        }
    }
    /* without `cover` (the default): only the silhouette */
    write_file(dir, "manifest.json", (const uint8_t *)g_nocover_manifest, sizeof g_nocover_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0 && pmod_pack() != NULL && pmod_pack()->any_cover == 0u &&
              pmod_pack()->assets[1].cover == 0,
          "no cover: the pack loaded without `cover`");
    present_modern_enable(1);
    (void)cv_present(&s, &all, 1);
    CHECK(V(12, 0) == 0x00C000u && V(21, 9) == 0x00C000u && V(15, 5) == 0x0000FFu,
          "no cover (the default): the figure's art at its silhouette only, the backdrop around (%06X %06X %06X)",
          (unsigned)V(12, 0), (unsigned)V(21, 9), (unsigned)V(15, 5));
#undef V
    free(s.view);
    free(s.f.px);
    free(s.scr);
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
}

/* ---- MODERN-06: the blinking unit on a city in the zoom layer (design correction 10.24) ------------------------------
 * The defect of 2026-11-03: at zoom levels other than 0 the active unit blinking on a city showed a thin black corner of
 * the city's box beside the Modern unit.  The classic city box is a fill with a black frame; the unit, drawn over it at
 * the square's corner, hides the frame's top and left sides and leaves its right column and bottom row.  The layer's
 * pmod_map_under walked the top words only, ran out of the square on the top and left onto the terrain and gave the
 * unit the terrain under it, while the frame's remaining fills kept their classic black: an L beside the unit and no box.
 * On the screen (zoom 0) the unit lies on what its claims were drawn over (the below plane): the box.  Here the box is
 * 9 x 9 at world (64, 64), its frame fill 0 and its inside fill 50; the city's picture (20, table 12) is 2 x 2 at (6, 6)
 * of the box; the unit (picture 19, table 11) is 8 x 8 at the box's corner.  The Modern unit is grey in its centre 4 x 4
 * and transparent around; the city's art is red. */
static const char g_blink_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"unit\", \"pic\": 19, \"x\": 0, \"y\": 0, \"w\": 8, \"h\": 8, \"layer\": 4, \"file\": \"unit.png\"},\n"
    "             {\"id\": \"city\", \"pic\": 20, \"x\": 0, \"y\": 0, \"w\": 2, \"h\": 2, \"layer\": 2, \"file\": \"city.png\"}] }\n";

#define B_X 64
#define B_Y 64
static int g_blink_unit;                        /* the blink's phase: the unit shown */

/* the hidden phase's word and index at box pixel (x, y) */
static void blink_city(int64_t x, int64_t y, uint32_t *word, uint8_t *index)
{
    if (x >= 6 && x < 8 && y >= 6 && y < 8) {
        *word = w16_prov_pic(12u, (uint32_t)(x - 6), (uint32_t)(y - 6));
        *index = 40u;
    } else if (x == 0 || y == 0 || x == 8 || y == 8) {
        *word = w16_prov_material(0u);
        *index = 0u;
    } else {
        *word = w16_prov_material(50u);
        *index = 50u;
    }
}

static int blink_world(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t x = wx - B_X;
    int64_t y = wy - B_Y;
    *word = W16_PROV_NONE;                      /* terrain around the box */
    *index = 80u;
    if (x < 0 || y < 0 || x > 8 || y > 8) {
        return 1;
    }
    if (g_blink_unit && x < 8 && y < 8) {
        *word = w16_prov_pic(11u, (uint32_t)x, (uint32_t)y);
        *index = 30u;
    } else {
        blink_city(x, y, word, index);
    }
    return 1;
}

static int blink_below(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t x = wx - B_X;
    int64_t y = wy - B_Y;
    *word = W16_PROV_NONE;
    *index = 0u;
    if (x < 0 || y < 0 || x > 8 || y > 8) {
        return 1;
    }
    if (g_blink_unit && x < 8 && y < 8) {
        blink_city(x, y, word, index);          /* the unit was drawn over the city */
    } else if (x >= 6 && x < 8 && y >= 6 && y < 8) {
        *word = w16_prov_material(50u);         /* the city's picture over the box's fill */
    }
    return 1;
}

/* box pixel (x, y) in the zoom layer as put_modern draws a claim: 1 with *rgb, 0 (the layer keeps the classic pixel) */
static int blink_put(int32_t x, int32_t y, PmodWorldAt below_at, uint32_t *rgb)
{
    uint32_t w;
    uint8_t ix;
    uint32_t under;
    (void)blink_world(B_X + x, B_Y + y, &w, &ix);
    return pmod_map_under(w, B_X + x, B_Y + y, 32768u, 32768u, 1.0, blink_world, below_at, &under) &&
           pmod_map_cover(B_X + x, B_Y + y, 32768u, 32768u, 1.0, blink_world, under, rgb);
}

/* MODERN-17 (the user's direction): no tribe-colour box in front of a city on the Modern map, the city's name and
 * size in its tribe's colour */
static void test_city_box(PmodWorldAt below_at)
{
    PmapWinRes keep = pmap_res;
    uint32_t a = 0u;
    uint32_t b = 0u;
    uint32_t n;
    int k;
    /* the ink: a dark tribe colour is lifted to a readable luma, a light one kept */
    CHECK(pmod_city_ink(0xFFFF55u) == 0xFFFF55u && pmod_city_ink(0x55FFFFu) == 0x55FFFFu,
          "city ink: light tribe colours kept (%06X %06X)", (unsigned)pmod_city_ink(0xFFFF55u),
          (unsigned)pmod_city_ink(0x55FFFFu));
    n = 0u;
    for (k = 0; k < 6; k++) {
        static const uint32_t dark[6] = {0x000000u, 0x0000AAu, 0x000080u, 0xAA0000u, 0x555555u, 0x00AA00u};
        uint32_t c = pmod_city_ink(dark[k]);
        uint32_t l = (((c >> 16) & 255u) * 77u + ((c >> 8) & 255u) * 150u + (c & 255u) * 29u) >> 8;
        n += l >= 111u ? 1u : 0u;
    }
    CHECK(n == 6u, "city ink: black, the blues, red, grey and green lifted to luma 112 or more (%u of 6)", (unsigned)n);
    /* the blink scene's square (2, 2) made a city: a claim over the box's fill no longer lies on the fill */
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmod_test_city(B_X / 32, B_Y / 32, 1, 10, 9, 22, 23, 40, 37, 15);
    g_blink_unit = 1;
    pmod_map_cover_begin();
    CHECK(!blink_put(6, 4, below_at, &a) || a != prgb(50u),
          "city box: the unit's transparent art is not drawn over the tribe-colour fill in a city's square (%06X)",
          (unsigned)a);
    CHECK(!blink_put(4, 6, below_at, &b) || b != prgb(50u), "city box: nor the city's art (%06X)", (unsigned)b);
    g_blink_unit = 0;
    /* the names: the label's yellow (ega 14) in its city's tribe colour, the shadow kept */
    memset(&pmap_res, 0, sizeof pmap_res);
    pmap_res.ok = 1;
    pmap_res.ega[14] = 60u;
    pmap_res.phys[60] = 60u;
    pmap_res.phys_black = 0u;
    pmap_res.light[3] = 70u;
    pmap_res.light[4] = 80u;
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmod_test_city(5, 5, 3, 10, 9, 22, 23, 40, 37, 15);
    pmod_test_city(7, 5, 4, 10, 9, 22, 23, 40, 37, 15);
    CHECK(pmod_map_city(W16_PROV_NONE, 60u, 5 * 32 + 16, 5 * 32 + 40, 32768u, 32768u, 1.0, NULL, &a) &&
              a == pmod_city_ink(prgb(70u)),
          "city name: its text in the tribe's colour (%06X, %06X)", (unsigned)a, (unsigned)pmod_city_ink(prgb(70u)));
    CHECK(pmod_map_city(W16_PROV_NONE, 60u, 7 * 32 + 16 - 15, 5 * 32 + 40, 32768u, 32768u, 1.0, NULL, &a) &&
              a == pmod_city_ink(prgb(80u)),
          "city name: two names side by side, each in its own tribe's colour (%06X)", (unsigned)a);
    CHECK(!pmod_map_city(W16_PROV_NONE, 0u, 5 * 32 + 17, 5 * 32 + 41, 32768u, 32768u, 1.0, NULL, &a),
          "city name: the black shadow is kept");
    CHECK(!pmod_map_city(W16_PROV_NONE, 60u, 5 * 32 + 16 + 30, 5 * 32 + 40, 32768u, 32768u, 1.0, NULL, &a) &&
              !pmod_map_city(W16_PROV_NONE, 60u, 5 * 32 + 16, 5 * 32 + 60, 32768u, 32768u, 1.0, NULL, &a),
          "city name: yellow outside a name's span or rows is not a name");
    pmod_test_city(5, 5, -1, 0, 0, 0, 0, 0, 0, 0);
    CHECK(!pmod_map_city(W16_PROV_NONE, 60u, 5 * 32 + 16, 5 * 32 + 40, 32768u, 32768u, 1.0, NULL, &a),
          "city name: a city's change (gone) takes its colour away");
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmap_res = keep;
}

/* ---- MODERN-18 (MODERN-19's D8 and D4): the fog at every zoom; the ring under the active unit ---------------------
 * D8: the core's black in the map window (MATERIAL 0, class CIV) takes the pack's rule at zoom 0; the zoom layer draws
 * the unexplored area itself through pmod_map_fog, which must give the same pixel at the same host point (a fog 8 x 8
 * of distinct colours, scale 2).  D4: the unit's square (32 x 32 at RQ_X, RQ_Y) over a backdrop picture (22, table 15,
 * byte 50, green); the unit (picture 21, table 14, a sheet of two: its 30 x 30 at the sheet's (30, 0), drawn at the
 * square's (1, 1), file pic200__unit__01.png: a red
 * figure in columns 12..17, rows 4..26, transparent around it) drawn keyed (its silhouette's words alone).  The ring
 * (style/ring, flat white at alpha 64: twice that coverage, half over the backdrop) lies at four fifths of the figure's
 * height, never over its opaque pixels, drawn once however often the compose asks; the unit hidden (its blink), no
 * ring and the old ring's pixels composed again. */
#define RF_L 200                                /* the fog's rectangle (index 0, MATERIAL 0) in a window of class CIV */
#define RF_T 300
#define RF_W 40
#define RF_H 24
#define RQ_X 520                                /* the unit's square */
#define RQ_Y 300

static const char g_rf_manifest[] =
    "{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"RingFog\",\n"
    " \"assets\": [{\"id\": \"bd\", \"pic\": 22, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"file\": \"green.png\"},\n"
    "   {\"id\": \"unit\", \"pic\": 21, \"x\": 30, \"y\": 0, \"w\": 30, \"h\": 30, \"file\": \"pic200__unit__01.png\"}],\n"
    " \"startup\": {\"images\": [{\"role\": \"style/ring\", \"file\": \"ring.png\"}]},\n"
    " \"rules\": [{\"match\": {\"kind\": \"MATERIAL\", \"index\": 0, \"window_class\": \"CIV\"}, \"file\": \"fog.png\",\n"
    "             \"scale\": 2}]\n"
    "}\n";

/* the unit's silhouette pixel (picture coordinates) */
static int rf_fig(int32_t x, int32_t y)
{
    return x >= 12 && x < 18 && y >= 4 && y < 27;
}

/* the square: the backdrop's words, and the unit's silhouette over them when shown */
static void rf_square(CvScene *s, int shown)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            size_t si = (size_t)(RQ_Y + y) * W16_SCREEN_W + (size_t)(RQ_X + x);
            s->top[si] = w16_prov_pic(15u, (uint32_t)x, (uint32_t)y);
            s->below[si] = W16_PROV_NONE;
            s->scr[si] = 50u;
            if (shown && x >= 1 && y >= 1 && x < 31 && y < 31 && rf_fig(x - 1, y - 1)) {
                s->below[si] = s->top[si];
                s->top[si] = w16_prov_pic(14u, (uint32_t)(30 + x - 1), (uint32_t)(y - 1));
                s->scr[si] = 60u;
            }
        }
    }
}

static void test_ring_fog(void)
{
    char dir[1024];
    uint32_t px[30 * 30];
    uint8_t pic[60 * 30];
    uint8_t *png;
    size_t len;
    int32_t x;
    int32_t y;
    int32_t ai = -2;
    uint32_t i;
    uint32_t a0;
    uint32_t b0;
    CvScene s;
    PresentRect all;
    PresentRect d;
    PresentRect out;
    snprintf(dir, sizeof dir, "%s/pmod-ringfog", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u; i++) {                /* the fog: a colour of its own at each of its 8 x 8 pixels */
        px[i] = 0xFF000000u | (i * 4u) << 16 | (255u - i * 3u) << 8 | (i * 7u % 256u);
    }
    png = png_encode(px, 8, 8, 1, &len);
    write_file(dir, "fog.png", png, len);
    host_free(png);
    for (y = 0; y < 30; y++) {
        for (x = 0; x < 30; x++) {
            px[y * 30 + x] = rf_fig(x, y) ? 0xFFFF0000u : 0x00000000u;
            pic[y * 60 + x] = 0u;
            pic[y * 60 + 30 + x] = rf_fig(x, y) ? 60u : 0u;
        }
    }
    png = png_encode(px, 30, 30, 1, &len);
    write_file(dir, "pic200__unit__01.png", png, len);
    host_free(png);
    flat_png(dir, "green.png", 32, 32, 0xFF00C000u);
    flat_png(dir, "ring.png", 64, 32, 0x40FFFFFFu);
    write_file(dir, "manifest.json", (const uint8_t *)g_rf_manifest, sizeof g_rf_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "ring/fog pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        return;
    }
    present_modern_enable(1);
    (void)pmod_test_pic(14u, 21u, 0u, 60, 30, pic);
    {
        uint8_t bd[32 * 32];
        memset(bd, 50, sizeof bd);
        (void)pmod_test_pic(15u, 22u, 0u, 32, 32, bd);
    }
    memset(&s, 0, sizeof s);
    s.scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    s.top = w16_prov_store_top(w16_prov_screen_store());
    s.below = w16_prov_store_below(w16_prov_screen_store());
    s.view = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    s.f.w = W16_SCREEN_W;
    s.f.h = W16_SCREEN_H;
    s.f.px = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    s.windows = 0;
    present_layout_compute(&s.L, W16_SCREEN_W, W16_SCREEN_H, W16_SCREEN_W, W16_SCREEN_H, PRESENT_INTEGER,
                           PRESENT_NEAREST, PRESENT_SQUARE);
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    all.l = 0;
    all.t = 0;
    all.r = W16_SCREEN_W;
    all.b = W16_SCREEN_H;
    /* D8: the fog */
    for (y = RF_T; y < RF_T + RF_H; y++) {
        for (x = RF_L; x < RF_L + RF_W; x++) {
            s.top[(size_t)y * W16_SCREEN_W + (size_t)x] = w16_prov_material(0u);
        }
    }
    pmod_on_core_present(s.scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, &all);
    (void)pmod_take_redraw();
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_test_window(RF_L - 4, RF_T - 4, RF_L + RF_W + 4, RF_T + RF_H + 4, "CIV");
    for (i = 0u; i < (uint32_t)(W16_SCREEN_W * W16_SCREEN_H); i++) {
        s.f.px[i] = prgb(s.scr[i]);
        s.view[i] = CLASSIC;
    }
    out = all;
    pmod_compose(&s.f, s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    pmod_map_fog_begin(&s.L);
    {
        uint32_t same = 0u;
        uint32_t differ = 0u;
        uint32_t first = 0u;
        int distinct = 0;
        for (y = RF_T; y < RF_T + RF_H; y++) {
            for (x = RF_L; x < RF_L + RF_W; x++) {
                uint32_t rgb = 0u;
                uint32_t v = s.view[(size_t)y * W16_SCREEN_W + (size_t)x];
                if (pmod_map_fog(x, y, &rgb) && rgb == v) {
                    same++;
                } else {
                    differ++;
                }
                if (x == RF_L && y == RF_T) {
                    first = v;
                } else if (v != first) {
                    distinct = 1;
                }
            }
        }
        CHECK(differ == 0u && same == (uint32_t)(RF_W * RF_H) && distinct && first != CLASSIC,
              "fog (D8): the zoom layer's fog at each host pixel is the zoom-0 rule's texture there (%u same, %u "
              "differ)",
              (unsigned)same, (unsigned)differ);
    }
    CHECK(pmod_map_unexplored(W16_PROV_NONE, 0u) && pmod_map_unexplored(w16_prov_material(0u), 0u) &&
              !pmod_map_unexplored(w16_prov_material(5u), 0u) && !pmod_map_unexplored(W16_PROV_NONE, 3u) &&
              !pmod_map_unexplored(w16_prov_pic(15u, 1u, 1u), 0u),
          "fog (D8): unexplored is the black index with no word or a MATERIAL 0 word, nothing else");
    for (y = RF_T; y < RF_T + RF_H; y++) {
        for (x = RF_L; x < RF_L + RF_W; x++) {
            s.top[(size_t)y * W16_SCREEN_W + (size_t)x] = W16_PROV_NONE;
        }
    }
    pmod_test_window(0, 0, 0, 0, NULL);
    /* D4: the ring */
    rf_square(&s, 1);
    (void)cv_present(&s, &all, 1);
    pmod_test_ring(1, RQ_X, RQ_Y);
#define V(x, y) s.view[(size_t)(RQ_Y + 1 + (y)) * W16_SCREEN_W + (size_t)(RQ_X + 1 + (x))]
    a0 = V(2, 23);
    b0 = V(14, 23);
    CHECK(pmod_ring_shown(&ai) && ai == 1 && a0 == 0x00C000u && b0 == 0xFF0000u,
          "ring (D4): the unit's figure found in its square (asset %d); before the ring the backdrop and the figure "
          "(%06X %06X)",
          (int)ai, (unsigned)a0, (unsigned)b0);
    out = all;
    pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    a0 = V(4, 23);
    CHECK(a0 == 0x80E080u && V(14, 23) == 0xFF0000u && V(4, 10) == 0x00C000u && V(1, 23) == 0x00C000u &&
              V(28, 23) == 0x00C000u,
          "ring (D4): drawn on the ground at the feet, beside the figure, never over its opaque pixels nor above or "
          "beside its rectangle (%06X %06X %06X %06X %06X)",
          (unsigned)a0, (unsigned)V(14, 23), (unsigned)V(4, 10), (unsigned)V(1, 23), (unsigned)V(28, 23));
    out = all;
    pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    d.l = RQ_X;
    d.t = RQ_Y;
    d.r = RQ_X + 32;
    d.b = RQ_Y + 32;
    out = d;
    pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    CHECK(V(4, 23) == a0, "ring (D4): drawn once however often the passes ask (%06X, first %06X)",
          (unsigned)V(4, 23), (unsigned)a0);
    (void)cv_present(&s, &all, 1);              /* composed again: drawn again, the same */
    out = all;
    pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    CHECK(V(4, 23) == a0 && pmod_ring_shown(NULL), "ring (D4): over a fresh compose, the same (%06X)",
          (unsigned)V(4, 23));
    /* the blink's hidden phase: the core's damage is the silhouette; the old ring's pixels come back as due */
    rf_square(&s, 0);
    d.l = RQ_X + 13;
    d.t = RQ_Y + 5;
    d.r = RQ_X + 19;
    d.b = RQ_Y + 28;
    {
        int n = cv_present(&s, &d, 0);
        out = all;
        pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
        CHECK(!pmod_ring_shown(&ai) && ai == -1 && n >= 1 && V(4, 23) == 0x00C000u && V(14, 23) == 0x00C000u,
              "ring (D4): the unit hidden (its blink): no ring, its pixels composed again as due (%d rectangles; "
              "%06X %06X)",
              n, (unsigned)V(4, 23), (unsigned)V(14, 23));
    }
    rf_square(&s, 1);                           /* shown again */
    d.l = RQ_X + 13;
    d.t = RQ_Y + 5;
    d.r = RQ_X + 19;
    d.b = RQ_Y + 28;
    {
        int n = cv_present(&s, &d, 0);
        out = all;
        pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
        CHECK(pmod_ring_shown(NULL) && n >= 1 && V(4, 23) == a0 && V(14, 23) == 0xFF0000u,
              "ring (D4): shown again with the unit, its rectangle due beyond the core's damage (%d rectangles; "
              "%06X)",
              n, (unsigned)V(4, 23));
    }
    present_modern_enable(0);
    out = all;
    rf_square(&s, 0);
    (void)cv_present(&s, &all, 1);
    pmod_ring_compose(s.view, W16_SCREEN_W, W16_SCREEN_H, &s.L, &out);
    CHECK(V(4, 23) != a0, "ring (D4): Modern off: no ring (%06X)", (unsigned)V(4, 23));
#undef V
    pmod_test_ring(-1, 0, 0);
    present_modern_enable(1);
    free(s.view);
    free(s.f.px);
    free(s.scr);
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
}

/* ---- MODERN-18: the zoom layer across the world's east-west seam (the user's report of 2026-11-03) ------------------
 * Zoomed in, the Settlers' Modern wagon lay over the Windows unit's box and the fog edges kept their Windows dither:
 * the core's view (32 VIEW_LEFT + the scroll) ran over the seam, the layer's pixels east of it are unwrapped (2560 and
 * more) and pmod_map_cover read a square's instances at its wrapped column, outside the view, from the world canvas
 * (no words at levels above 0): no instance, the classic box kept and the wagon drawn over it by pmod_map_sprite.  Here
 * the view is S_VW world pixels from S_XV; the unit (picture 19, table 11, 8 x 8) at unwrapped (S_UX, B_Y) over a fill
 * (50); outside the view the reader gives no words and black, as the world canvas without its plane. */
#define S_XV 2400
#define S_VW 640
static int64_t g_seam_ux;

static int seam_world(int64_t wx, int64_t wy, uint32_t *word, uint8_t *index)
{
    int64_t x = wx - g_seam_ux;
    int64_t y = wy - B_Y;
    *word = W16_PROV_NONE;
    *index = 0u;
    if (wy < 0 || wy >= 1600) {
        return 0;
    }
    if (wx < S_XV || wx >= S_XV + S_VW) {
        return 1;                               /* outside the view: the world canvas, no words */
    }
    if (x >= 0 && x < 8 && y >= 0 && y < 8) {
        *word = w16_prov_pic(11u, (uint32_t)x, (uint32_t)y);
        *index = 30u;
    } else {
        *word = w16_prov_material(50u);
        *index = 50u;
    }
    return 1;
}

/* a unit pixel as put_modern draws it: 1 with *rgb when the Modern instances cover it (the classic box never shows) */
static int seam_put(int64_t wx, int64_t wy, uint32_t u, uint32_t v, double fp, uint32_t *rgb)
{
    uint32_t w;
    uint8_t ix;
    uint32_t under;
    (void)seam_world(wx, wy, &w, &ix);
    return pmod_map_under(w, wx, wy, u, v, fp, seam_world, NULL, &under) &&
           pmod_map_cover(wx, wy, u, v, fp, seam_world, under, rgb);
}

static void test_zoom_seam(void)
{
    static const double fps[5] = {4.0, 2.0, 1.0, 0.5, 0.25};    /* zoom -2, -1, 0, +1, +2: world pixels per host pixel */
    static const int64_t ux[3] = {S_XV + 96, 2560 + 64, 2560 + 64 + 32 * 5};   /* west of, at, east of the seam */
    int c;
    int z;
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    for (c = 0; c < 3; c++) {
        for (z = 0; z < 5; z++) {
            uint32_t bad = 0u;
            uint32_t grey = 0u;
            uint32_t fill = 0u;
            uint32_t k;
            g_seam_ux = ux[c];
            pmod_map_cover_begin();             /* a put of the layer */
            for (k = 0u; k < 64u * 4u; k++) {   /* every unit pixel at four sub-pixel phases */
                int64_t x = (int64_t)(k % 8u);
                int64_t y = (int64_t)((k / 8u) % 8u);
                uint32_t ph = (k / 64u) * 16384u + 8192u;
                uint32_t rgb = 0u;
                if (!seam_put(g_seam_ux + x, B_Y + y, ph, ph, fps[z], &rgb)) {
                    bad++;
                } else if (rgb == 0x808080u) {
                    grey++;
                } else if (rgb == prgb(50u)) {
                    fill++;
                } else if (rgb == prgb(30u)) {
                    bad++;
                }
            }
            CHECK(bad == 0u && (fps[z] > 1.0 || (grey > 0u && fill > 0u)),
                  "zoom seam, the unit at unwrapped x %lld (wrapped %lld), %g world pixels per host pixel: every unit "
                  "pixel covered by the Modern art over what lies under it, no classic pixel (%u kept, %u art, %u under)",
                  (long long)g_seam_ux, (long long)(g_seam_ux % 2560), fps[z], (unsigned)bad, (unsigned)grey,
                  (unsigned)fill);
        }
    }
    /* two copies of the square in one put (a zoomed-out row): each read at its own place */
    g_seam_ux = 2560 + 64;
    pmod_map_cover_begin();
    {
        uint32_t a = 0u;
        uint32_t b = 0u;
        int ka = seam_put(2560 + 64 + 3, B_Y + 3, 32768u, 32768u, 1.0, &a);
        int kb = seam_put(64 + 3, B_Y + 3, 32768u, 32768u, 1.0, &b);   /* the western copy: outside the view */
        int kc = seam_put(2560 + 64 + 3, B_Y + 3, 32768u, 32768u, 1.0, &a);
        CHECK(ka && kc && a == 0x808080u && !kb,
              "zoom seam: the copy in the view keeps its instances after the copy outside it was read (%d %d %d, %06X)",
              ka, kb, kc, (unsigned)a);
    }
}

static void test_blink_city(void)
{
    char dir[1024];
    uint32_t px[8 * 8];
    uint8_t *png;
    size_t len;
    uint8_t pic[64];
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    uint32_t rgb = 0u;
    uint32_t under = 0u;
    uint32_t a = 0u;
    uint32_t b = 0u;
    uint32_t c = 0u;
    PresentRect all;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-blink", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 64u; i++) {
        int32_t ux = (int32_t)(i % 8u);
        int32_t uy = (int32_t)(i / 8u);
        px[i] = ux >= 2 && ux < 6 && uy >= 2 && uy < 6 ? 0xFF808080u : 0x00000000u;
    }
    png = png_encode(px, 8, 8, 1, &len);
    write_file(dir, "unit.png", png, len);
    host_free(png);
    flat_png(dir, "city.png", 2, 2, 0xFFFF0000u);
    write_file(dir, "manifest.json", (const uint8_t *)g_blink_manifest, sizeof g_blink_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "blink pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || below == NULL) {
        free(scr);
        return;
    }
    present_modern_enable(1);
    memset(pic, 30, sizeof pic);
    (void)pmod_test_pic(11u, 19u, 0u, 8, 8, pic);
    memset(pic, 40, sizeof pic);
    (void)pmod_test_pic(12u, 20u, 0u, 2, 2, pic);
    memset(top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    all.l = 0;
    all.t = 0;
    all.r = W16_SCREEN_W;
    all.b = W16_SCREEN_H;
    pmod_on_core_present(scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, &all);   /* the palette the layer reads */
    (void)pmod_take_redraw();
    /* the hidden phase: the city's picture on the box */
    g_blink_unit = 0;
    pmod_map_cover_begin();
    CHECK(blink_put(6, 6, blink_below, &rgb) && rgb == 0xFF0000u && blink_put(7, 7, NULL, &c) && c == 0xFF0000u,
          "blink, the city alone: its art over the box, with or without the below plane (%06X %06X)", (unsigned)rgb,
          (unsigned)c);
    /* the unit shown: before 10.24 (no below plane) its claims ran out of the square: no box under it */
    g_blink_unit = 1;
    pmod_map_cover_begin();
    a = (uint32_t)pmod_map_under(w16_prov_pic(11u, 6u, 4u), B_X + 6, B_Y + 4, 32768u, 32768u, 1.0, blink_world, NULL,
                                 &under);
    CHECK(a == 0u, "blink, the unit shown, the top words alone: open on the top and left, the terrain (none in this "
                   "pack)");
    CHECK(blink_put(6, 4, blink_below, &a) && a == prgb(50u) && blink_put(4, 6, blink_below, &b) && b == prgb(50u),
          "blink, the unit shown: its transparent art over the box's fill it was drawn over, not the terrain (%06X "
          "%06X, the fill %06X)",
          (unsigned)a, (unsigned)b, (unsigned)prgb(50u));
    CHECK(blink_put(0, 4, blink_below, &a) && a == prgb(0u) && blink_put(5, 0, blink_below, &b) && b == prgb(0u),
          "blink, the unit shown: the frame's top and left sides under its transparent edge, as at zoom 0 (%06X "
          "%06X, the frame %06X)",
          (unsigned)a, (unsigned)b, (unsigned)prgb(0u));
    CHECK(blink_put(3, 3, blink_below, &a) && a == 0x808080u && blink_put(6, 6, blink_below, &b) && b == 0xFF0000u &&
              blink_put(7, 7, blink_below, &c) && c == 0xFF0000u,
          "blink, the unit shown: its own art; under its transparent part the hidden city's art (%06X %06X %06X)",
          (unsigned)a, (unsigned)b, (unsigned)c);
    CHECK(blink_put(8, 3, blink_below, &a) == 0 && blink_put(3, 8, blink_below, &b) == 0,
          "blink, the unit shown: the frame's right column and bottom row keep their classic pixels (a fill)");
    /* MODERN-42: within one put the walk under a claim and the squares' instances are kept per world pixel: the same
     * pixel read again, and read without the below plane in between, gives each reader's own answer */
    pmod_map_cover_begin();
    a = 1u;
    b = 2u;
    CHECK(blink_put(6, 4, blink_below, &a) && a == prgb(50u) &&
              pmod_map_under(w16_prov_pic(11u, 6u, 4u), B_X + 6, B_Y + 4, 32768u, 32768u, 1.0, blink_world, NULL,
                             &under) == 0 &&
              blink_put(6, 4, blink_below, &b) && b == a && blink_put(6, 6, blink_below, &c) && c == 0xFF0000u,
          "MODERN-42: one put, a pixel again and with another below reader: the same answers (%06X %06X %06X)",
          (unsigned)a, (unsigned)b, (unsigned)c);
    g_blink_unit = 0;
    test_city_box(blink_below);
    test_zoom_seam();                           /* MODERN-18 */
    memset(top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    free(scr);
}

/* ---- MODERN-17: pictures in their own colours (the gold coin) and the Modern pack's figures ---------------------- */
#define OW_L 40                                    /* face 8's '$' (6 x 6, own) */
#define OW_T 400
#define OB_L 70                                    /* face 8's 'B' (6 x 6, the text colour) */
#define C_COIN 0xFFC08020u
#define SH_L 100                                   /* a shadowed 'B': the text's origin; the shadow's (+1, +1) */
#define SH_T 400

static const char g_own_manifest[] =
    "{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Own\",\n"
    " \"glyphs\": [{\"face\": \"face/8\", \"atlas\": \"own.png\", \"cells\": \"own.json\"}],\n"
    " \"ink\": {\"light\": \"#EEE8D5\", \"dark\": 96}}\n";

/* the cell's ink rows over an 1/8 pixel grid: *top the first, *bot past the last (original pixels); 0 without ink */
static int glyph_rows(const PmodPack *pk, uint32_t face, uint8_t ch, int32_t cw, int32_t chh, double *top, double *bot)
{
    int32_t y;
    int found = 0;
    for (y = 0; y < chh * 8; y++) {
        int32_t x;
        int ink = 0;
        for (x = 0; x < cw * 8 && !ink; x++) {
            uint32_t a = 0u;
            ink = pmod_ui_glyph(pk, w16_prov_glyph(face, ch, 0u, 0u), (x + 0.5) / 8.0, (y + 0.5) / 8.0, 0.125, &a) &&
                  (a >> 24) >= 128u;
        }
        if (ink) {
            if (!found) {
                *top = y / 8.0;
            }
            *bot = (y + 1) / 8.0;
            found = 1;
        }
    }
    return found;
}

/* MODERN-17 (the user's report: "some kind of left over highlight box" on the boxes, buttons and scroll parts): with
 * the Civ-Modern pack, every element the window manager draws as a box (its bevel inside the element's rectangle)
 * covers its whole footprint: composed over two different classic underlays, each of its pixels comes out the same
 * (no translucent pixel lets the classic bevel through) */
static void test_chrome_cover(void)
{
    static const struct { uint32_t el; int32_t w, h; } E[] = {
        {W16_CHROME_SYSBOX, 18, 18}, {W16_CHROME_SYSBOX_OPEN, 18, 18}, {W16_CHROME_MINBOX, 18, 18},
        {W16_CHROME_MINBOX_PRESSED, 18, 18}, {W16_CHROME_MAXBOX, 18, 18}, {W16_CHROME_MAXBOX_PRESSED, 18, 18},
        {W16_CHROME_RESTOREBOX, 18, 18}, {W16_CHROME_RESTOREBOX_PRESSED, 18, 18}, {W16_CHROME_VSCROLL_UP, 17, 17},
        {W16_CHROME_VSCROLL_UP_PRESSED, 17, 17}, {W16_CHROME_VSCROLL_DOWN, 17, 17},
        {W16_CHROME_VSCROLL_DOWN_PRESSED, 17, 17}, {W16_CHROME_HSCROLL_LEFT, 17, 17},
        {W16_CHROME_HSCROLL_LEFT_PRESSED, 17, 17}, {W16_CHROME_HSCROLL_RIGHT, 17, 17},
        {W16_CHROME_HSCROLL_RIGHT_PRESSED, 17, 17}, {W16_CHROME_SIZEBOX, 17, 17}, {W16_CHROME_VSCROLL_THUMB, 17, 30},
        {W16_CHROME_HSCROLL_THUMB, 30, 17}, {W16_CHROME_VSCROLL_TRACK, 17, 40}, {W16_CHROME_HSCROLL_TRACK, 40, 17},
        {W16_CHROME_BUTTON_PUSH, 60, 24}, {W16_CHROME_BUTTON_PUSH_PRESSED, 60, 24}, {W16_CHROME_BUTTON_DEFAULT, 60, 24},
        {W16_CHROME_BUTTON_DEFAULT_PRESSED, 60, 24}, {W16_CHROME_CAPTION_ACTIVE, 100, 19},
        {W16_CHROME_CAPTION_INACTIVE, 100, 19}, {W16_CHROME_MENUBAR, 100, 18}};
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    uint8_t *scr = (uint8_t *)calloc((size_t)W * (size_t)H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *va = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    uint32_t *vb = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    size_t i;
    size_t e;
    char bad[512];
    size_t nb = 0u;
    bad[0] = '\0';
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    for (e = 0u; e < sizeof E / sizeof E[0]; e++) {
        int32_t l = 10 + (int32_t)(e % 5u) * 125;
        int32_t t = 10 + (int32_t)(e / 5u) * 36;
        int32_t x;
        int32_t y;
        for (y = 0; y < E[e].h; y++) {
            for (x = 0; x < E[e].w; x++) {
                top[(size_t)(t + y) * (size_t)W + (size_t)(l + x)] = w16_prov_chrome(E[e].el, (uint32_t)x, (uint32_t)y);
                scr[(size_t)(t + y) * (size_t)W + (size_t)(l + x)] = (uint8_t)(x == 0 || y == 0 ? 15u : 8u);
            }
        }
    }
    present_modern_enable(1);
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
        va[i] = 0x00FFFFFFu;
        vb[i] = 0x00000000u;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_test_caches(0);                        /* each compose made in full */
    pmod_compose(&f, va, W, H, &L, &out);
    out = all;
    pmod_compose(&f, vb, W, H, &L, &out);
    pmod_test_caches(1);
    for (e = 0u; e < sizeof E / sizeof E[0]; e++) {
        int32_t l = 10 + (int32_t)(e % 5u) * 125;
        int32_t t = 10 + (int32_t)(e / 5u) * 36;
        int32_t x;
        int32_t y;
        int n = 0;
        for (y = 0; y < E[e].h; y++) {
            for (x = 0; x < E[e].w; x++) {
                size_t o = (size_t)(t + y) * (size_t)W + (size_t)(l + x);
                n += va[o] != vb[o];
            }
        }
        if (n > 0 && nb + 48u < sizeof bad) {
            nb += (size_t)snprintf(bad + nb, sizeof bad - nb, " %s:%d", w16_prov_chrome_name(E[e].el), n);
        }
    }
    CHECK(nb == 0u, "Civ-Modern chrome: every box, arrow, thumb, track, button, caption and the menu bar covers its "
                    "footprint, the classic bevel never shows through (translucent pixels:%s)", nb ? bad : " none");
    present_modern_enable(0);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    free(f.px);
    free(va);
    free(vb);
    free(scr);
}

static void test_glyph_own(const char *gamedata)
{
    char dir[1024];
    char path[1200];
    static const char cells[] =
        "{\"glyphs\": [{\"char\": 36, \"x\": 0, \"y\": 0, \"w\": 6, \"h\": 6, \"cw\": 6, \"ch\": 6, \"own\": 1},\n"
        "             {\"char\": 66, \"x\": 6, \"y\": 0, \"w\": 6, \"h\": 6, \"cw\": 6, \"ch\": 6}]}";
    uint32_t px[12 * 6];
    uint8_t cw[256];
    uint8_t *png;
    size_t len;
    size_t i;
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *view;
    PresentFrame f;
    PresentRect all;
    PresentRect out;
    PresentLayout L;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    FILE *fp;
    snprintf(dir, sizeof dir, "%s/pmod-own", g_out);
    (void)MKDIR(dir);
    for (i = 0u; i < 12u * 6u; i++) {
        px[i] = i % 12u < 6u ? C_COIN : C_WHITE;
    }
    png = png_encode(px, 12, 6, 1, &len);
    write_file(dir, "own.png", png, len);
    host_free(png);
    write_file(dir, "own.json", (const uint8_t *)cells, sizeof cells - 1u);
    write_file(dir, "manifest.json", (const uint8_t *)g_own_manifest, sizeof g_own_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "own pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(scr);
        return;
    }
    memset(cw, 6, sizeof cw);
    pmod_test_face(8u, 6, 5, 0u, cw);
    CHECK(pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(8u, '$', 2u, 2u)) == 1 &&
              pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(8u, 'B', 2u, 2u)) == 0 &&
              pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(9u, '$', 2u, 2u)) == 0,
          "own: the cells file's `own` (the '$' cell's, not 'B''s nor another face's)");
    /* the scene: each glyph one ink pixel at its cell's (2, 2), in the text colour; NONE (index 0) around */
    present_modern_enable(1);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    scr[(size_t)(OW_T + 2) * (size_t)W + (size_t)(OW_L + 2)] = (uint8_t)C_TEXT;
    top[(size_t)(OW_T + 2) * (size_t)W + (size_t)(OW_L + 2)] = w16_prov_glyph(8u, '$', 2u, 2u);
    scr[(size_t)(OW_T + 2) * (size_t)W + (size_t)(OB_L + 2)] = (uint8_t)C_TEXT;
    top[(size_t)(OW_T + 2) * (size_t)W + (size_t)(OB_L + 2)] = w16_prov_glyph(8u, 'B', 2u, 2u);
    /* a shadowed 'B' on a dark panel (MATERIAL 2): the text (index 15) one ink pixel at its cell's (2, 2), the
     * shadow (index 1, darker) the same character one pixel down and right, one ink pixel at its (2, 2) */
    for (i = 0u; i < 64u; i++) {
        size_t o = (size_t)(SH_T - 1 + (int32_t)(i / 8u)) * (size_t)W + (size_t)(SH_L - 1 + (int32_t)(i % 8u));
        scr[o] = 2u;
        top[o] = w16_prov_material(2u);
    }
    scr[(size_t)(SH_T + 2) * (size_t)W + (size_t)(SH_L + 2)] = (uint8_t)C_TEXT;
    top[(size_t)(SH_T + 2) * (size_t)W + (size_t)(SH_L + 2)] = w16_prov_glyph(8u, 'B', 2u, 2u);
    scr[(size_t)(SH_T + 3) * (size_t)W + (size_t)(SH_L + 3)] = 1u;
    top[(size_t)(SH_T + 3) * (size_t)W + (size_t)(SH_L + 3)] = w16_prov_glyph(8u, 'B', 2u, 2u);
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    pmod_on_core_present(scr, W, H, g_rgb, &all);
    (void)pmod_take_redraw();
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        f.px[i] = prgb(scr[i]);
    }
    view = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
        view[i] = CLASSIC;
    }
    present_layout_compute(&L, W, H, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    out = all;
    pmod_set_time(0u);
    pmod_compose(&f, view, W, H, &L, &out);
#define V(x, y) view[(size_t)(y) * (size_t)W + (size_t)(x)]
    CHECK(V(OW_L + 2, OW_T + 2) == (C_COIN & 0xFFFFFFu) && V(OW_L + 4, OW_T + 2) == (C_COIN & 0xFFFFFFu) &&
              V(OW_L + 0, OW_T + 0) == (C_COIN & 0xFFFFFFu) && V(OW_L + 3, OW_T + 4) == (C_COIN & 0xFFFFFFu) &&
              V(OW_L + 5, OW_T + 2) == CLASSIC && V(OW_L + 2, OW_T + 5) == CLASSIC,
          "own: the '$' picture in its own colour whatever the text colour, two pixels past the ink, no further "
          "(%06X %06X %06X)", (unsigned)V(OW_L + 2, OW_T + 2), (unsigned)V(OW_L + 4, OW_T + 2),
          (unsigned)V(OW_L + 5, OW_T + 2));
    CHECK(V(OB_L + 2, OW_T + 2) == prgb((uint8_t)C_TEXT) && V(OB_L + 3, OW_T + 2) == prgb((uint8_t)C_TEXT) &&
              V(OB_L + 4, OW_T + 2) == CLASSIC && V(OB_L + 2, OW_T + 4) == CLASSIC,
          "own: another cell in the text colour, one pixel past the ink (%06X %06X %06X)",
          (unsigned)V(OB_L + 2, OW_T + 2), (unsigned)V(OB_L + 3, OW_T + 2), (unsigned)V(OB_L + 4, OW_T + 2));
    /* MODERN-49 (1b): the coloured shadow (index 1) under the lifted text shows grey, its luma (0x21) */
    CHECK(V(SH_L + 2, SH_T + 2) == 0xEEE8D5u && V(SH_L + 3, SH_T + 3) == 0xEEE8D5u && V(SH_L + 4, SH_T + 4) == 0x212121u,
          "shadowed text: the text's ink over its shadow's pixel (the light ink on the dark panel), the shadow dark "
          "grey past it (%06X %06X %06X)", (unsigned)V(SH_L + 2, SH_T + 2), (unsigned)V(SH_L + 3, SH_T + 3),
          (unsigned)V(SH_L + 4, SH_T + 4));
#undef V
    present_modern_enable(0);
    free(view);
    free(f.px);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    free(scr);
    /* the Civ-Modern pack's atlases (make_glyphs.py), when the git-ignored art is there: CIVTIMES12's (217) figures
     * are lining (every digit on the baseline at cap height, 'H''s), its '$' is the coin in its own colours (and only
     * the '$' of every civfonts face); the system face keeps its '$' */
    snprintf(path, sizeof path, "%s/../../../../assets/modern-civ64/pack/Civ-Modern.zip", gamedata);
    fp = fopen(path, "rb");
    if (fp == NULL) {
        printf("note: %s absent: the Modern pack's figure checks skipped\n", path);
        return;
    }
    fclose(fp);
    CHECK(present_modern_set_pack(path) == 0, "Civ-Modern pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() != NULL) {
        static const uint16_t res[] = {200, 203, 210, 216, 217, 218, 220, 222};
        double ht = 0.0;
        double hb = 0.0;
        int ok = 1;
        int own = 1;
        int c;
        double worst = 0.0;
        memset(cw, 6, sizeof cw);
        pmod_test_face(15u, 12, 9, 217u, cw);
        ok = glyph_rows(pmod_pack(), 15u, 'H', 6, 12, &ht, &hb);
        for (c = '0'; c <= '9' && ok; c++) {
            double t = 0.0;
            double b = 0.0;
            ok = glyph_rows(pmod_pack(), 15u, (uint8_t)c, 6, 12, &t, &b);
            worst = fabs(t - ht) > worst ? fabs(t - ht) : worst;
            worst = fabs(b - hb) > worst ? fabs(b - hb) : worst;
        }
        CHECK(ok && worst <= 0.5,
              "Civ-Modern: CIVTIMES12's digits are lining figures, top and baseline within half a pixel of 'H''s "
              "(H %.3f..%.3f, worst %.3f)", ht, hb, worst);
        for (i = 0u; i < sizeof res / sizeof res[0]; i++) {
            pmod_test_face(16u, 12, 9, res[i], cw);
            own &= pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(16u, '$', 0u, 0u)) == 1;
            for (c = 33; c < 256; c++) {
                own &= c == '$' || pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(16u, (uint8_t)c, 0u, 0u)) == 0;
            }
        }
        own &= pmod_ui_glyph_own(pmod_pack(), w16_prov_glyph(0u, '$', 0u, 0u)) == 0;
        CHECK(own, "Civ-Modern: every civfonts face's '$' (and nothing else) is the coin in its own colours; the "
                   "system face's '$' is not");
        test_chrome_cover();
    }
    (void)present_modern_set_pack(NULL);
}

/* ---- MODERN-28: the per-tile maps -------------------------------------------------------------------------------
 * The pass's map of the pixels with a changed entry within one pixel (pal_jobs), built over the whole screen at each
 * pass before, is made per tile the pass reads (pc_block): over every tile it gives the whole map (the screen's edges
 * clipped), changed entries at tile and screen edges on a screen of no whole tiles, sparse and dense.  The ek scans'
 * per-tile chrome element masks, kept between the mirror's changes, equal the mirror's words after a new mirror and
 * after a copy that changes chrome words (and after each scroll shift: test_scroll). */
static void test_m28_maps(void)
{
    const int32_t w = 203;
    const int32_t h = 77;
    uint8_t *scr = (uint8_t *)malloc((size_t)w * (size_t)h);
    uint8_t *out = (uint8_t *)malloc((size_t)w * (size_t)h);
    uint8_t chg[256];
    static const int32_t at[][2] = {{0, 0}, {15, 0}, {16, 7}, {15, 8}, {16, 8}, {202, 76}, {192, 76}, {100, 40},
                                    {0, 76}, {202, 0}, {31, 39}, {47, 40}};
    PresentRect all;
    Scene sc;
    uint32_t *top;
    int32_t x, y;
    int i, k, n;
    present_modern_enable(1);
    for (i = 0; i < w * h; i++) {
        scr[i] = (uint8_t)(100u + ((uint32_t)i * 7u + (uint32_t)(i / w) * 3u) % 40u);
    }
    for (k = 0; k < (int)(sizeof at / sizeof at[0]); k++) {
        scr[(size_t)at[k][1] * (size_t)w + (size_t)at[k][0]] = (uint8_t)(200 + (k & 1));
    }
    all.l = 0;
    all.t = 0;
    all.r = w;
    all.b = h;
    pmod_on_core_present(scr, w, h, g_rgb, &all);     /* another size: the mirror made again */
    pmod_on_core_present(scr, w, h, g_rgb, &all);     /* (valid at the present after) */
    memset(chg, 0, sizeof chg);
    chg[200] = 1u;
    chg[201] = 1u;
    for (k = 0; k < 3; k++) {
        size_t bad = 0u;
        int tiles = 0;
        int32_t tx, ty;
        if (k == 1) {
            chg[105] = 1u;                      /* dense: an ordinary entry too */
        } else if (k == 2) {
            memset(chg, 0, sizeof chg);         /* none */
        }
        n = pmod_test_pc_map(chg, out);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                int32_t dx, dy;
                uint8_t v = 0u;
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        if (x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h &&
                            chg[scr[(size_t)(y + dy) * (size_t)w + (size_t)(x + dx)]]) {
                            v = 1u;
                        }
                    }
                }
                bad += out[(size_t)y * (size_t)w + (size_t)x] != v;
            }
        }
        for (ty = 0; ty * 8 < h; ty++) {
            for (tx = 0; tx * 16 < w; tx++) {
                int one = 0;
                for (y = ty * 8; y < h && y < ty * 8 + 8; y++) {
                    for (x = tx * 16; x < w && x < tx * 16 + 16; x++) {
                        int32_t dx, dy;
                        for (dy = -1; dy <= 1; dy++) {
                            for (dx = -1; dx <= 1; dx++) {
                                one |= x + dx >= 0 && x + dx < w && y + dy >= 0 && y + dy < h &&
                                       chg[scr[(size_t)(y + dy) * (size_t)w + (size_t)(x + dx)]];
                            }
                        }
                    }
                }
                tiles += one;
            }
        }
        CHECK(bad == 0u && n == tiles,
              "pal jobs' changed-entry map per tile (MODERN-28 pc_block), %s, %dx%d: the whole map's pixels (%u "
              "differ), %d tiles with one (want %d)", k == 0 ? "sparse" : k == 1 ? "dense" : "none", (int)w, (int)h,
              (unsigned)bad, n, tiles);
    }
    pmod_comp_reset();
    /* the element masks: a new mirror, then chrome words changed by a copy of their rectangle (the masks fresh before) */
    memset(&sc, 0, sizeof sc);
    make_scene(&sc);
    top = w16_prov_store_top(w16_prov_screen_store());
    all.r = sc.W;
    all.b = sc.H;
    pmod_on_core_present(sc.scr, sc.W, sc.H, g_rgb, &all);
    pmod_on_core_present(sc.scr, sc.W, sc.H, g_rgb, &all);
    n = pmod_test_ekm_stale();
    CHECK(n == 0, "ek scans' tile masks (MODERN-28): a new mirror, every tile's mask its words' (%d stale)", n);
    for (k = 0; k < 3; k++) {
        PresentRect r;
        static const uint32_t el[3] = {W16_CHROME_MENUBAR, W16_CHROME_POPUP, W16_CHROME_MENUBAR_HILITE};
        r.l = 37 + 61 * k;
        r.t = 5 + 23 * k;
        r.r = r.l + 50;
        r.b = r.t + 13;
        (void)pmod_test_ekm_stale();            /* every mask fresh: a mark the copy misses shows */
        for (y = r.t; y < r.b; y++) {
            for (x = r.l; x < r.r; x++) {
                top[(size_t)y * (size_t)sc.W + (size_t)x] =
                    w16_prov_chrome(el[k], (uint32_t)(x - r.l), (uint32_t)(y - r.t));
            }
        }
        pmod_on_core_present(sc.scr, sc.W, sc.H, g_rgb, &r);
        n = pmod_test_ekm_stale();
        CHECK(n == 0, "ek scans' tile masks (MODERN-28): chrome element %u drawn at (%d, %d), each tile's mask its "
              "words' (%d stale)", (unsigned)el[k], (int)r.l, (int)r.t, n);
    }
    memset(top, 0, (size_t)sc.W * (size_t)sc.H * sizeof(uint32_t));
    pmod_comp_reset();
    present_modern_enable(0);
    free(sc.scr);
    free(sc.f.px);
    free(scr);
    free(out);
}

/* ---- MODERN-27: the scroll shift --------------------------------------------------------------------------------
 * A map window's client (SC_CW x SC_CH at SC_CX, SC_CY) over a world of 2560 x 1600 pixels: squares of two pictures
 * (table 20 and 21, 32 x 32, word-anchored art), some of MATERIAL 40 (a texture tiled at the client position), units
 * (table 22, a cover asset 16 x 16 over its 8 x 8 silhouette) and cities whose names (GLYPH words of face 5, the
 * names' yellow) take their tribe's colour by the view (label_ink).  Beyond the poles the core's black.  The view
 * scrolls: right, across the east-west seam (the view's left wrapping to 0), up past the north pole, a jump (no shift),
 * down past the south pole, diagonally; twice a compose runs between the view's change and the core's present (a
 * pass's job after take_view: the new view over the old mirror).  Each core present's damage is the client; the
 * picture moves with pmod_take_shift / pmod_shift_picture, and the pass composes pmod_pal_jobs's jobs over the classic
 * frame, then the due rectangles, as present.c does.  Each view must equal a fresh compose of the whole, at 1:1 (with
 * the frame off the client's corner) and at 2x, the work of a short scroll less than half of the client's. */
static int32_t g_sc_cx = 96;                    /* MODERN-40: variables (test_scroll_wrap's client is wider) */
static int32_t g_sc_cy = 64;
static int32_t g_sc_cw = 416;
static int32_t g_sc_ch = 320;
#define SC_CX g_sc_cx
#define SC_CY g_sc_cy
#define SC_CW g_sc_cw
#define SC_CH g_sc_ch
#define SC_LW 40                                /* a name's width, its rows below the square's top, its height */
#define SC_LT 34
#define SC_LH 4

static const char g_sc_manifest[] =
    "{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Scroll\",\n"
    " \"assets\": [{\"id\": \"ta\", \"pic\": 30, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"file\": \"ta.png\"},\n"
    "   {\"id\": \"tb\", \"pic\": 31, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"file\": \"tb.png\"},\n"
    "   {\"id\": \"unit\", \"pic\": 32, \"x\": 0, \"y\": 0, \"w\": 16, \"h\": 16, \"file\": \"unit.png\", \"cover\": true}],\n"
    " \"materials\": [{\"index\": 40, \"file\": \"mat.png\", \"scale\": 1}],\n"
    " \"glyphs\": [{\"face\": \"face/5\", \"atlas\": \"atlas.png\"}],\n"
    " \"rules\": [{\"match\": {\"kind\": \"MATERIAL\", \"index\": 41}, \"file\": \"fog.png\", \"scale\": 1}]\n"
    "}\n";

typedef struct Sc {
    uint8_t *scr;
    uint32_t *top, *below;
    PresentFrame f;
    PresentLayout L;
    uint32_t *view;
    int32_t cw, ch;
} Sc;

static uint8_t sc_pa(int32_t u, int32_t v)
{
    return (uint8_t)(50 + ((u + v) & 7));
}

static uint8_t sc_pb(int32_t u, int32_t v)
{
    return (uint8_t)(64 + ((u * 3 + v) & 7));
}

static int sc_material(int32_t col, int32_t row)
{
    return (col * 7 + row * 3) % 11 == 0;
}

static int sc_city(int32_t col, int32_t row)
{
    return row < 49 && (col * 5 + row * 7) % 13 == 0;
}

/* MODERN-40 (test_scroll_wrap): the world changed between two views where the wrap brings columns back: a unit moved
 * to the next square (g_sc_umove: from col, row to col, row), a square drawn with the other picture (g_sc_flip) */
static int32_t g_sc_umove[4] = {-1, -1, -1, -1};
static int32_t g_sc_flip[2] = {-1, -1};

static int sc_unit0(int32_t col, int32_t row)
{
    return (col * 3 + row * 11) % 19 == 0 && !sc_material(col, row) && !sc_city(col, row);
}

static int sc_unit(int32_t col, int32_t row)
{
    if (col == g_sc_umove[0] && row == g_sc_umove[1]) {
        return 0;
    }
    if (col == g_sc_umove[2] && row == g_sc_umove[3]) {
        return 1;
    }
    return sc_unit0(col, row);
}

/* MODERN-38: squares of MATERIAL 41, which the pack's rule draws (as the map's unexplored black: a texture tiled in
 * host space, at the client position) */
static int sc_fog(int32_t col, int32_t row)
{
    return (col * 5 + row * 2) % 17 == 0 && !sc_material(col, row) && !sc_city(col, row) && !sc_unit(col, row);
}

/* the core's map client drawn for the view (xv, yv): the terrain, the units over it, the names over both */
static void sc_draw(Sc *s, int32_t xv, int32_t yv)
{
    int32_t sx;
    int32_t sy;
    int32_t c;
    int32_t r;
    int32_t x;
    int32_t y;
    int pass;
    for (sy = SC_CY; sy < SC_CY + SC_CH; sy++) {
        for (sx = SC_CX; sx < SC_CX + SC_CW; sx++) {
            size_t i = (size_t)sy * W16_SCREEN_W + (size_t)sx;
            int64_t wy = (int64_t)yv + (sy - SC_CY);
            int64_t wx = (((int64_t)xv + (sx - SC_CX)) % 2560 + 2560) % 2560;
            int32_t col = (int32_t)(wx / 32);
            int32_t row = (int32_t)(wy / 32);
            int32_t u = (int32_t)(wx % 32);
            int32_t v = (int32_t)(((wy % 32) + 32) % 32);
            s->below[i] = W16_PROV_NONE;
            if (wy < 0 || wy >= 1600) {
                s->scr[i] = 0u;                 /* beyond the poles: the core's black */
                s->top[i] = W16_PROV_NONE;
            } else if (sc_material(col, row)) {
                s->scr[i] = 40u;
                s->top[i] = w16_prov_material(40u);
            } else if (sc_fog(col, row)) {
                s->scr[i] = 41u;                /* MODERN-38 */
                s->top[i] = w16_prov_material(41u);
            } else if (((col + row) % 2 == 0) != (col == g_sc_flip[0] && row == g_sc_flip[1])) {
                s->scr[i] = sc_pa(u, v);
                s->top[i] = w16_prov_pic(20u, (uint32_t)u, (uint32_t)v);
            } else {
                s->scr[i] = sc_pb(u, v);
                s->top[i] = w16_prov_pic(21u, (uint32_t)u, (uint32_t)v);
            }
        }
    }
    for (pass = 0; pass < 2; pass++) {
        for (r = (yv - 64) / 32 - 1; r * 32 < yv + SC_CH + 32; r++) {
            for (c = (xv - 32) / 32 - 1; c * 32 < xv + SC_CW + 32; c++) {
                int32_t col = ((c % 80) + 80) % 80;
                if (r < 0 || r >= 50) {
                    continue;
                }
                if (pass == 0 && sc_unit(col, r)) {
                    for (y = 4; y < 12; y++) {
                        for (x = 4; x < 12; x++) {
                            sx = SC_CX + c * 32 + 8 + x - xv;
                            sy = SC_CY + r * 32 + 8 + y - yv;
                            if (sx >= SC_CX && sx < SC_CX + SC_CW && sy >= SC_CY && sy < SC_CY + SC_CH) {
                                size_t i = (size_t)sy * W16_SCREEN_W + (size_t)sx;
                                s->below[i] = s->top[i];
                                s->top[i] = w16_prov_pic(22u, (uint32_t)x, (uint32_t)y);
                                s->scr[i] = 90u;
                            }
                        }
                    }
                }
                if (pass == 1 && sc_city(col, r)) {
                    for (y = 0; y < SC_LH; y++) {
                        for (x = 0; x < SC_LW; x++) {
                            sx = SC_CX + c * 32 + 16 - SC_LW / 2 + x - xv;
                            sy = SC_CY + r * 32 + SC_LT + y - yv;
                            if (sx >= SC_CX && sx < SC_CX + SC_CW && sy >= SC_CY && sy < SC_CY + SC_CH) {
                                size_t i = (size_t)sy * W16_SCREEN_W + (size_t)sx;
                                s->below[i] = s->top[i];
                                s->top[i] = w16_prov_glyph(5u, 'A', (uint32_t)(x % 4), (uint32_t)y);
                                s->scr[i] = 60u;
                            }
                        }
                    }
                }
            }
        }
    }
    for (y = 0; y < W16_SCREEN_H; y++) {
        for (x = 0; x < W16_SCREEN_W; x++) {
            s->f.px[(size_t)y * W16_SCREEN_W + (size_t)x] = prgb(s->scr[(size_t)y * W16_SCREEN_W + (size_t)x]);
        }
    }
}

/* frame rectangle fr: the classic frame into the view (nearest), then composed (present_scale, pmod_compose) */
static int64_t sc_compose(Sc *s, const PresentRect *fr)
{
    const PresentLayout *L = &s->L;
    PresentRect o;
    int32_t hx;
    int32_t hy;
    o.l = L->ox + (int32_t)((int64_t)fr->l * L->sw / L->w);
    o.t = L->oy + (int32_t)((int64_t)fr->t * L->sh / L->h);
    o.r = L->ox + (int32_t)(((int64_t)fr->r * L->sw + L->w - 1) / L->w);
    o.b = L->oy + (int32_t)(((int64_t)fr->b * L->sh + L->h - 1) / L->h);
    present_rect_clip(&o, s->cw, s->ch);
    if (present_rect_empty(&o)) {
        return 0;
    }
    for (hy = o.t; hy < o.b; hy++) {
        int32_t fy = (int32_t)(((2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768) / (65536 * (int64_t)L->sh));
        for (hx = o.l; hx < o.r; hx++) {
            int32_t fx = (int32_t)(((2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768) / (65536 * (int64_t)L->sw));
            if (fx >= 0 && fy >= 0 && fx < s->f.w && fy < s->f.h) {
                s->view[(size_t)hy * (size_t)s->cw + (size_t)hx] = s->f.px[(size_t)fy * (size_t)s->f.w + (size_t)fx];
            }
        }
    }
    pmod_compose(&s->f, s->view, s->cw, s->ch, &s->L, &o);
    return (int64_t)(fr->r - fr->l) * (int64_t)(fr->b - fr->t);
}

/* the due rectangles (the covers that came or went) */
static void sc_due(Sc *s)
{
    PresentRect fr[PMOD_DUE_MAX];
    int n = pmod_take_due_n(&s->L, &s->f, 0u, fr, PMOD_DUE_MAX);
    int k;
    for (k = 0; k < n; k++) {
        (void)sc_compose(s, &fr[k]);
    }
}

/* a core present of the client for the view (xv, yv) (whole: of the screen): the view taken first (take_view), then
 * the present; early: a pass's job composed between the two over the client (the new view over the old mirror) */
static int sc_present(Sc *s, int32_t xv, int32_t yv, int early, int whole)
{
    PresentRect R;
    PresentRect rc;
    int32_t dx;
    int32_t dy;
    int shifted;
    R.l = whole ? 0 : SC_CX;
    R.t = whole ? 0 : SC_CY;
    R.r = whole ? W16_SCREEN_W : SC_CX + SC_CW;
    R.b = whole ? W16_SCREEN_H : SC_CY + SC_CH;
    pmap_g.view.xv = xv;
    pmap_g.view.yv = yv;
    pmap_g.view.gen++;
    if (early) {
        pmod_comp_invalidate();                 /* every pixel composed: the cities and names at the new view */
        (void)sc_compose(s, &R);
    }
    sc_draw(s, xv, yv);
    pmod_on_core_present(s->scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, &R);
    (void)pmod_take_redraw();
    shifted = pmod_take_shift(&rc, &dx, &dy);
    if (shifted) {
        pmod_shift_picture(s->view, s->cw, &rc, dx, dy);
    }
    return shifted;
}

/* the whole client composed afresh (the reference) */
static void sc_whole(Sc *s)
{
    PresentRect all;
    size_t i;
    all.l = 0;
    all.t = 0;
    all.r = W16_SCREEN_W;
    all.b = W16_SCREEN_H;
    for (i = 0u; i < (size_t)s->cw * (size_t)s->ch; i++) {
        s->view[i] = CLASSIC;
    }
    pmod_comp_invalidate();
    (void)sc_compose(s, &all);
    sc_due(s);
}

static int g_sc_tall;                       /* MODERN-40: the jobs tall (pmod_pal_jobs_tall), as present.c's after a shift */

/* the pass after a present: its jobs (refused: the client), then the due rectangles; the map's frame pixels its jobs
 * composed */
static int64_t sc_pass(Sc *s)
{
    static PresentRect jobs[512];           /* present.c's MPASS_MAX */
    int64_t area = 0;
    int nj;
    int k;
    pmod_pal_jobs_tall(g_sc_tall);
    nj = pmod_pal_jobs(&s->f, s->cw, s->ch, &s->L, 1, jobs, 512);
    pmod_pal_jobs_tall(0);
    if (nj < 0) {
        jobs[0].l = SC_CX;
        jobs[0].t = SC_CY;
        jobs[0].r = SC_CX + SC_CW;
        jobs[0].b = SC_CY + SC_CH;
        nj = 1;
    }
    for (k = 0; k < nj; k++) {
        PresentRect c = jobs[k];
        (void)sc_compose(s, &jobs[k]);
        c.l = c.l > SC_CX ? c.l : SC_CX;        /* its map pixels */
        c.t = c.t > SC_CY ? c.t : SC_CY;
        c.r = c.r < SC_CX + SC_CW ? c.r : SC_CX + SC_CW;
        c.b = c.b < SC_CY + SC_CH ? c.b : SC_CY + SC_CH;
        if (c.r > c.l && c.b > c.t) {
            area += (int64_t)(c.r - c.l) * (c.b - c.t);
        }
    }
    sc_due(s);
    return area;
}

static void sc_png(const char *dir, const char *name, int32_t w, int32_t h, uint32_t (*fn)(int32_t x, int32_t y))
{
    uint32_t *px = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
    uint8_t *png;
    size_t len;
    int32_t x;
    int32_t y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            px[(size_t)y * (size_t)w + (size_t)x] = fn(x, y);
        }
    }
    png = png_encode(px, w, h, 1, &len);
    write_file(dir, name, png, len);
    host_free(png);
    free(px);
}

static uint32_t sc_ta(int32_t x, int32_t y)
{
    return 0xFF000040u | (uint32_t)(x * 8) << 16 | (uint32_t)(y * 8) << 8;
}

static uint32_t sc_tb(int32_t x, int32_t y)
{
    return 0xFF800000u | (uint32_t)(x * 8) << 8 | (uint32_t)(y * 8);
}

static uint32_t sc_unit_px(int32_t x, int32_t y)
{
    return x + y < 3 ? 0u : 0xFFC00000u | (uint32_t)(x * 16) << 8 | (uint32_t)(y * 16);   /* a corner transparent */
}

static uint32_t sc_mat(int32_t x, int32_t y)
{
    return 0xFF000080u | (uint32_t)((y * 4 + x) * 16) << 16 | (uint32_t)(255 - (y * 4 + x) * 16) << 8;
}

/* MODERN-38: the rule's texture, 5 x 3 (no scroll of 32 or 64 pixels is a whole number of its periods) */
static uint32_t sc_fog_px(int32_t x, int32_t y)
{
    return 0xFF202020u | (uint32_t)(x * 40) << 16 | (uint32_t)(y * 80) << 8;
}

static uint32_t sc_atlas(int32_t x, int32_t y)
{
    return x >= 4 && x < 6 && y >= 16 && y < 20 ? 0xFFFFFFFFu : 0u;   /* 'A' (cell 1, 4): its left two columns */
}

typedef struct ScStep {
    int32_t xv, yv;
    int early;
    int shift;                                  /* a shift expected */
} ScStep;

/* MODERN-40 (test_scroll_wrap): the world as it is at step k (-1: as it was): the unit moved from step 5 on, a palette
 * entry of the pictures changed from step 6, a square's picture from step 7 (each where step k's view shows columns
 * the wrap brought back from the view before) */
static void sc_world(int k)
{
    static uint8_t keep[3];
    static int kept;
    int32_t c;
    int32_t r;
    g_sc_umove[0] = g_sc_umove[1] = g_sc_umove[2] = g_sc_umove[3] = -1;
    g_sc_flip[0] = g_sc_flip[1] = -1;
    for (c = 5; k >= 5 && c < 30 && g_sc_umove[0] < 0; c++) {
        for (r = 11; r < 14 && g_sc_umove[0] < 0; r++) {
            if (sc_unit0(c, r) && !sc_unit0(c + 1, r) && !sc_material(c + 1, r) && !sc_city(c + 1, r) &&
                !sc_fog(c + 1, r)) {
                g_sc_umove[0] = c;              /* in the columns step 5 brings back (world x 100 .. 1,140) */
                g_sc_umove[1] = r;
                g_sc_umove[2] = c + 1;
                g_sc_umove[3] = r;
            }
        }
    }
    if (!kept) {
        memcpy(keep, g_rgb + 3 * 53, 3);
        kept = 1;
    }
    if (k >= 6) {
        g_rgb[3 * 53] = (uint8_t)(keep[0] ^ 0x55u);   /* sc_pa's entry 53 */
        g_rgb[3 * 53 + 1] = (uint8_t)(keep[1] ^ 0x33u);
    } else {
        memcpy(g_rgb + 3 * 53, keep, 3);
    }
    if (k < 0) {
        kept = 0;
    }
    if (k >= 7) {
        g_sc_flip[0] = 50;                      /* in the columns step 7 brings back (world x 1,300 .. 2,340) */
        g_sc_flip[1] = 12;
    }
}

static void test_scroll_in(int wide)
{
    static const ScStep nsteps0[] = {{2400, 320, 0, 0}, {2432, 320, 0, 1}, {2496, 320, 1, 1}, {2528, 320, 0, 1},
                                     {0, 320, 0, 1},    {0, 288, 0, 1},    {0, 0, 1, 1},      {0, -64, 0, 1},
                                     {32, -32, 0, 1},   {32, 1280, 0, 0},  {32, 1312, 0, 1},  {64, 1344, 0, 1}};
    /* MODERN-40: a client of 2,400 x 384 over the world of 2,560: scrolls of about 480 to 1,200 pixels, each bringing
     * back about 320 to 1,040 columns the view before showed at the other side, diagonally twice, one with a compose
     * between the view's change and the present; rows 128 .. 255 of the client lie beyond LOCAL_RAD of its top and
     * bottom edges, so that their kept pixels are composed again only by the shift's own forgets, and no scroll is a
     * whole number of the rule's texture's periods (5 x 3): its pixels at the client position, forgotten at the shift,
     * are composed by the pass only where their tiles' flags mark them */
    static const ScStep wsteps[] = {{0, 320, 0, 0},    {1121, 320, 0, 1}, {322, 320, 0, 1},  {2400, 352, 1, 1},
                                    {1301, 352, 0, 1}, {100, 352, 0, 1},  {1302, 352, 0, 1}, {2500, 330, 0, 1},
                                    {1703, 330, 0, 1}};
    const ScStep *steps = wide ? wsteps : nsteps0;
    const int nsteps = wide ? (int)(sizeof wsteps / sizeof wsteps[0]) : (int)(sizeof nsteps0 / sizeof nsteps0[0]);
    int nexp = 0;
    int ow = W16_SCREEN_W;
    int oh = W16_SCREEN_H;
    int64_t warea[2] = {0, 0};                  /* MODERN-40: the wide variant's scrolls' work, wrapped and not */
    char dir[1024];
    uint8_t pic[32 * 32];
    uint8_t cwid[256];
    PmapWinRes keep = pmap_res;
    PmapMap m;
    PmapView v;
    Sc s;
    uint32_t **ref = (uint32_t **)calloc((size_t)nsteps, sizeof(uint32_t *));
    int32_t x;
    int32_t y;
    int sc;
    int k;
    for (k = 0; k < nsteps; k++) {
        nexp += steps[k].shift;
    }
    if (wide) {
        w16_screen_resize(2600, 480, 0u);       /* MODERN-40 */
        g_sc_cx = 64;
        g_sc_cy = 64;
        g_sc_cw = 2400;
        g_sc_ch = 384;
    }
    snprintf(dir, sizeof dir, "%s/pmod-scroll", g_out);
    (void)MKDIR(dir);
    sc_png(dir, "ta.png", 32, 32, sc_ta);
    sc_png(dir, "tb.png", 32, 32, sc_tb);
    sc_png(dir, "unit.png", 16, 16, sc_unit_px);
    sc_png(dir, "mat.png", 4, 4, sc_mat);
    sc_png(dir, "fog.png", 5, 3, sc_fog_px);    /* MODERN-38 */
    sc_png(dir, "atlas.png", 64, 64, sc_atlas);
    write_file(dir, "manifest.json", (const uint8_t *)g_sc_manifest, sizeof g_sc_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "scroll pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(ref);
        return;
    }
    present_modern_enable(1);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            pic[y * 32 + x] = sc_pa(x, y);
        }
    }
    (void)pmod_test_pic(20u, 30u, 0u, 32, 32, pic);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            pic[y * 32 + x] = sc_pb(x, y);
        }
    }
    (void)pmod_test_pic(21u, 31u, 0u, 32, 32, pic);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            pic[y * 16 + x] = x >= 4 && x < 12 && y >= 4 && y < 12 ? 90u : 0u;
        }
    }
    (void)pmod_test_pic(22u, 32u, 0u, 16, 16, pic);
    memset(cwid, 4, sizeof cwid);
    pmod_test_face(5u, 4, 3, 0u, cwid);
    pmod_test_window(0, 0, 0, 0, NULL);
    /* the names' yellow (ega 14) and the tribes' light colours */
    memset(&pmap_res, 0, sizeof pmap_res);
    pmap_res.ok = 1;
    pmap_res.ega[14] = 60u;
    pmap_res.phys[60] = 60u;
    pmap_res.phys_black = 0u;
    for (k = 1; k < 8; k++) {
        pmap_res.light[k] = (uint8_t)(100 + 10 * k);
    }
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    for (x = 0; x < 80; x++) {
        for (y = 0; y < 50; y++) {
            if (sc_city(x, y)) {
                pmod_test_city(x, y, 1 + (x + y) % 7, 0, 0, 0, 0, SC_LW, SC_LT, SC_LH);
            }
        }
    }
    memset(&s, 0, sizeof s);
    s.scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    s.top = w16_prov_store_top(w16_prov_screen_store());
    s.below = w16_prov_store_below(w16_prov_screen_store());
    s.f.w = W16_SCREEN_W;
    s.f.h = W16_SCREEN_H;
    s.f.px = (uint32_t *)malloc((size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(&m, 0, sizeof m);
    m.hwnd = 7u;
    m.shown = 1u;
    m.cx = SC_CX;
    m.cy = SC_CY;
    m.cw = SC_CW;
    m.ch = SC_CH;
    m.nvis = 1;
    m.vis[0].l = SC_CX;
    m.vis[0].t = SC_CY;
    m.vis[0].r = SC_CX + SC_CW;
    m.vis[0].b = SC_CY + SC_CH;
    memset(&v, 0, sizeof v);
    v.hwnd = 7u;
    v.cw = SC_CW;
    v.ch = SC_CH;
    v.cols = SC_CW / 32;
    v.rows = SC_CH / 32;
    for (sc = 0; sc < (wide ? 2 : 3); sc++) {
        /* MODERN-40: 1:1 once more with the pass's jobs tall (sc 2); the wide client 1:1 with the wrap and without */
        const char *what = wide ? (sc == 0 ? "wide 1:1, the wrap" : "wide 1:1, no wrap")
                                : sc == 0 ? "1:1" : sc == 1 ? "2x" : "1:1, tall jobs";
        int32_t nshift = 0;
        int32_t nwrong = 0;
        int32_t nstale = 0;                     /* MODERN-28: the ek scans' tile masks */
        int64_t worst = 0;
        size_t bad = 0u;
        int first = -1;
        size_t fi = 0u;                         /* MODERN-40: the first differing host pixel, its two values */
        uint32_t fref = 0u;
        uint32_t fgot = 0u;
        int scale2 = !wide && sc == 1;
        s.cw = !scale2 ? W16_SCREEN_W + 64 : 2 * W16_SCREEN_W;
        s.ch = !scale2 ? W16_SCREEN_H + 32 : 2 * W16_SCREEN_H;
        g_sc_tall = sc == 2 || wide;
        pmod_test_wrap(!wide || sc == 0);
        present_layout_compute(&s.L, s.cw, s.ch, W16_SCREEN_W, W16_SCREEN_H, !scale2 ? PRESENT_ONE : PRESENT_INTEGER,
                               PRESENT_NEAREST, PRESENT_SQUARE);
        s.view = (uint32_t *)malloc((size_t)s.cw * (size_t)s.ch * sizeof(uint32_t));
        pmod_set_time(0u);
        /* the references: each view composed afresh */
        pmap_test_map(&m, &v, 0);
        if (wide) {
            /* MODERN-40: a present at a view far below the steps' first: after the screen's resize the first present
             * leaves the mirror for the next one (pmod_on_core_present; the product's pmod_sync takes it at the tick),
             * and step 0 is then no scroll of the view before */
            sc_world(0);
            (void)sc_present(&s, steps[0].xv, steps[0].yv + 640, 0, 1);
        }
        for (k = 0; k < nsteps; k++) {
            if (wide) {
                sc_world(k);                    /* MODERN-40 */
            }
            (void)sc_present(&s, steps[k].xv, steps[k].yv, 0, k == 0);
            sc_whole(&s);
            ref[k] = (uint32_t *)malloc((size_t)s.cw * (size_t)s.ch * sizeof(uint32_t));
            memcpy(ref[k], s.view, (size_t)s.cw * (size_t)s.ch * sizeof(uint32_t));
        }
        /* the scrolls: the memo, the shift and the pass */
        pmap_test_map(&m, &v, 0);
        if (wide) {
            sc_world(0);                        /* MODERN-40: as above */
            (void)sc_present(&s, steps[0].xv, steps[0].yv + 640, 0, 1);
            sc_whole(&s);
        }
        for (k = 0; k < nsteps; k++) {
            int shifted;
            int64_t area;
            size_t i;
            size_t nb = 0u;
            PmodCompStats st0;
            if (k > 0) {
                /* MODERN-40: an idle frame at the view before and its pass: the tiles whose pixels are all kept are
                 * looked at and their flags cleared (as between the user's scrolls), so that the shift's forgets alone
                 * must mark the pixels they forget */
                (void)sc_present(&s, steps[k - 1].xv, steps[k - 1].yv, 0, 0);
                (void)sc_pass(&s);
            }
            st0 = *pmod_comp_stats();           /* MODERN-40: the pixels composed anew */
            (void)pmod_test_ekm_stale();        /* MODERN-28: every mask fresh before the shift */
            if (wide) {
                sc_world(k);                    /* MODERN-40 */
            }
            shifted = sc_present(&s, steps[k].xv, steps[k].yv, steps[k].early, k == 0);
            nstale += pmod_test_ekm_stale() > 0;
            if (k == 0) {
                sc_whole(&s);
                area = (int64_t)SC_CW * SC_CH;
            } else {
                area = sc_pass(&s);
            }
            nshift += shifted;
            nwrong += shifted != steps[k].shift;
            if (wide && k > 0 && !steps[k].early) {
                const PmodCompStats *st1 = pmod_comp_stats();
                warea[sc] += (int64_t)((st1->drawn - st0.drawn) - (st1->reused - st0.reused));   /* MODERN-40 */
            }
            if (shifted && k > 0 && !steps[k].early && (steps[k].yv - steps[k - 1].yv) * (steps[k].yv - steps[k - 1].yv) <= 64 * 64 &&
                area > worst) {
                worst = area;                   /* a short scroll's work */
            }
            for (i = 0u; i < (size_t)s.cw * (size_t)s.ch; i++) {
                if (s.view[i] != ref[k][i] && nb == 0u && first < 0) {
                    fi = i;                     /* MODERN-40: the first difference, for the message */
                    fref = ref[k][i];
                    fgot = s.view[i];
                }
                nb += s.view[i] != ref[k][i];
            }
            if (nb > 0u && first < 0) {
                first = k;
            }
            bad += nb;
        }
        CHECK(nwrong == 0 && nshift == nexp,
              "scroll shift (%s): the view moved at every scroll by less than the client (%d of %d; %d unexpected)",
              what, (int)nshift, nexp, (int)nwrong);
        CHECK(nstale == 0, "scroll shift (%s): the ek scans' tile masks after each present (MODERN-28): %d steps with "
              "stale masks", what, (int)nstale);
        CHECK(bad == 0u,
              "scroll shift (%s): every view equals the whole compose afresh, across the seam, past both poles, names "
              "and units across the strips' edges, composes between the view's change and the present, the rule's "
              "texture at the client position (MODERN-38: the map's unexplored squares) (%u pixels differ, first at "
              "step %d, host %d, %d: %06X for %06X)",
              what, (unsigned)bad, first, (int)(fi % (size_t)s.cw), (int)(fi / (size_t)s.cw), (unsigned)fgot,
              (unsigned)fref);
        CHECK(wide || (worst > 0 && worst * (g_sc_tall ? 8 : 2) < (int64_t)SC_CW * SC_CH * (g_sc_tall ? 5 : 1)),
              "scroll shift (%s): a short scroll composes less than half of the client (tall jobs: a quarter more) "
              "(%lld of %d frame pixels)", what, (long long)worst, SC_CW * SC_CH);
        for (k = 0; k < nsteps; k++) {
            free(ref[k]);
            ref[k] = NULL;
        }
        free(s.view);
        s.view = NULL;
    }
    if (wide) {
        /* MODERN-40: the columns brought back by the wrap are kept, the world's changes there composed again (the
         * views above equal the whole compose afresh) */
        CHECK(warea[0] > 0 && warea[0] * 4 < warea[1] * 3,
              "scroll wrap: the scrolls compose at least a quarter fewer pixels anew with the wrap than without "
              "(%lld against %lld host pixels; the forgets along the strips' and the client's edges and the world's "
              "changes a large part of either)", (long long)warea[0], (long long)warea[1]);
        sc_world(-1);
        pmod_test_wrap(1);
    }
    g_sc_tall = 0;
    memset(&m, 0, sizeof m);
    pmap_test_map(&m, NULL, 0);                 /* no map window again */
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmap_res = keep;
    memset(s.top, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    memset(s.below, 0, (size_t)W16_SCREEN_W * W16_SCREEN_H * sizeof(uint32_t));
    free(s.f.px);
    free(s.scr);
    free(ref);
    if (wide) {
        uint8_t *z = (uint8_t *)calloc((size_t)ow * (size_t)oh, 1u);
        PresentRect za;
        w16_screen_resize(ow, oh, 0u);          /* MODERN-40 */
        za.l = 0;
        za.t = 0;
        za.r = ow;
        za.b = oh;
        /* the mirror at the old size: the next test's first present takes it whole (as after its own start) */
        pmod_on_core_present(z, ow, oh, g_rgb, &za);
        free(z);
        g_sc_cx = 96;
        g_sc_cy = 64;
        g_sc_cw = 416;
        g_sc_ch = 320;
    }
}

static void test_scroll(void)
{
    test_scroll_in(0);
}

/* MODERN-40: the scroll shift's wrap (pmod_comp.c wrap_rect): a client wider than half the world, scrolls whose
 * exposed strip shows columns the view before showed at the other side; each view equal to the whole compose afresh
 * (the moved and the wrapped pixels as kept, the world's changes between the views there composed again: a unit moved,
 * a palette entry, a square's picture; the rule's texture at the client position and the material's), and the scrolls'
 * pixels composed anew at least a quarter fewer than without the wrap */
static void test_scroll_wrap(void)
{
    test_scroll_in(1);
}

/* ---- MODERN-31: the squares under the units (B2), a railroad junction's centre (B4), a glyph beside a railroad (B5)
 * and the city's number plate (B3) ----------------------------------------------------------------------------------
 * The map window (UQ_CX, UQ_CY, 8 x 6 squares) shows squares (10..17, 10..15) of a snapshot whose bare key and terrain
 * (0x4411, 1) are the flat green sheet's.  Picture 40 (table 26) holds three railroad pieces of 32 x 32: N (its classic
 * pixels columns 14..17 of rows 0..15; its art columns 12..19 of rows 0..17), H (rows 14..17 / its art 12..19, a
 * transparent hole at (14..17, 14..17)) and V (columns 14..17 / 12..19, the same hole); picture 41 (table 27) the unit,
 * a 30 x 30 classic box whose art is red at (20..27, 20..27) and transparent elsewhere.
 * B2: square (12, 12) of tile T1 (the N piece) under the unit's box: wherever the unit's art is transparent the square
 * shows what it shows without the unit, the N piece's whole art (none of its claims is in the top plane), 1:1 and 2x.
 * B4: square (14, 12) of tile T2 (H, then V over it): the hole's pixels (V over H, no TILE word on their row or column
 * within the square) show the terrain, not the backdrop's pixel left of the square (a magenta claim without art). */
static const char g_uq_manifest[] =
    "{ \"format\": \"civ64-modern-pack\", \"version\": 1,\n"
    "  \"assets\": [{\"id\": \"rn\", \"pic\": 40, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"layer\": 1, \"file\": \"rn.png\"},\n"
    "             {\"id\": \"rh\", \"pic\": 40, \"x\": 32, \"y\": 0, \"w\": 32, \"h\": 32, \"layer\": 1, \"file\": \"rh.png\"},\n"
    "             {\"id\": \"rv\", \"pic\": 40, \"x\": 64, \"y\": 0, \"w\": 32, \"h\": 32, \"layer\": 1, \"file\": \"rv.png\"},\n"
    "             {\"id\": \"un\", \"pic\": 41, \"x\": 0, \"y\": 0, \"w\": 30, \"h\": 30, \"layer\": 4, \"file\": \"un.png\"},\n"
    "             {\"id\": \"city\", \"pic\": 200, \"x\": 386, \"y\": 226, \"w\": 30, \"h\": 30, \"layer\": 3,\n"
    "              \"file\": \"city.png\", \"tint\": \"city.tint.png\"}],\n"
    "  \"glyphs\": [{\"face\": \"face/8\", \"atlas\": \"gl.png\", \"cells\": \"gl.json\"}],\n"
    "  \"terrain\": {\"sheet\": \"sheet.png\", \"cell\": 64}}\n";

#define UQ_CX 64                                /* the map window's client */
#define UQ_CY 64
#define UQ_CW 256
#define UQ_CH 192
#define UQ_COL 10                               /* the view's first square */
#define UQ_ROW 10
#define UQ_RN 0xFF804020u
#define UQ_RH 0xFF603010u
#define UQ_RV 0xFF402008u
#define UQ_UN 0xFFC00000u
#define UQ_GREEN 0x00C000u
#define UQ_CITY 0xFF805030u                     /* the city's art (120 x 120: 4 image pixels a classic pixel) */
#define UQ_RIM 0xFF302010u                      /* its plate's dark outline, 2 image pixels */
#define UQ_PLATE 0xFFBDBDBDu                    /* the plate: image (40..79, 44..75), its tint mask */

static int uq_hole(int32_t x, int32_t y)
{
    return x >= 14 && x < 18 && y >= 14 && y < 18;
}

static uint32_t uq_rn(int32_t x, int32_t y)
{
    return x >= 12 && x < 20 && y < 18 ? UQ_RN : 0u;
}

static uint32_t uq_rh(int32_t x, int32_t y)
{
    return y >= 12 && y < 20 && !uq_hole(x, y) ? UQ_RH : 0u;
}

static uint32_t uq_rv(int32_t x, int32_t y)
{
    return x >= 12 && x < 20 && !uq_hole(x, y) ? UQ_RV : 0u;
}

static uint32_t uq_un(int32_t x, int32_t y)
{
    return x >= 20 && x < 28 && y >= 20 && y < 28 ? UQ_UN : 0u;
}

static int uq_plate(int32_t x, int32_t y)
{
    return x >= 40 && x < 80 && y >= 44 && y < 76;
}

static uint32_t uq_city(int32_t x, int32_t y)
{
    if (uq_plate(x, y)) {
        return UQ_PLATE;
    }
    return x >= 38 && x < 82 && y >= 42 && y < 78 ? UQ_RIM : UQ_CITY;
}

static uint32_t uq_cmask(int32_t x, int32_t y)
{
    return uq_plate(x, y) ? 0xFFFFFFFFu : 0xFF000000u;
}

static uint32_t uq_none(int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    return 0u;
}

/* the unit's art is transparent at square pixel (x, y) and two pixels around (a 2x host pixel's taps) */
static int uq_clear(int32_t x, int32_t y)
{
    return x < 18 || x >= 30 || y < 18 || y >= 30;
}

/* the screen's bytes and words: tile T0 everywhere, T1 at square (2, 2), T2 at (4, 2), the marker left of T2, and
 * the unit's box over T1 when `unit`; MODERN-31 B5: a glyph without ink (face 8's 'g') on T2's H piece at (18, 15),
 * beside the V piece's transparent centre; B3: a city at square (6, 4), its picture (table 29) over the box's fill;
 * MODERN-36: the box's black frame (MATERIAL 0) in the square's last two columns and rows, beside the picture */
static void uq_scene(uint8_t *scr, uint32_t *top, uint32_t *below, uint32_t t0, uint32_t t1, uint32_t t2, int unit)
{
    int32_t x;
    int32_t y;
    for (y = 0; y < UQ_CH; y++) {
        for (x = 0; x < UQ_CW; x++) {
            size_t si = (size_t)(UQ_CY + y) * W16_SCREEN_W + (size_t)(UQ_CX + x);
            int32_t qc = x / 32;
            int32_t qr = y / 32;
            uint32_t u = (uint32_t)(x % 32);
            uint32_t v = (uint32_t)(y % 32);
            top[si] = w16_prov_tile(t0, u, v);
            below[si] = W16_PROV_NONE;
            scr[si] = 80u;
            if (qc == 2 && qr == 2) {
                top[si] = w16_prov_tile(t1, u, v);
                if (u >= 14u && u < 18u && v < 16u) {
                    top[si] = w16_prov_pic(26u, u, v);
                    scr[si] = 50u;
                }
                if (unit && u < 30u && v < 30u) {
                    below[si] = top[si];
                    top[si] = w16_prov_pic(27u, u, v);
                    scr[si] = 30u;
                }
            } else if (qc == 4 && qr == 2) {
                top[si] = w16_prov_tile(t2, u, v);
                if (v >= 14u && v < 18u) {
                    top[si] = w16_prov_pic(26u, 32u + u, v);
                    scr[si] = 50u;
                }
                if (u >= 14u && u < 18u) {
                    below[si] = w16_prov_kind(top[si]) == W16_PROV_PIC ? top[si] : W16_PROV_NONE;
                    top[si] = w16_prov_pic(26u, 64u + u, v);
                    scr[si] = 50u;
                }
            } else if (qc == 3 && qr == 2 && u == 31u && v == 15u) {
                top[si] = w16_prov_pic(28u, 0u, 0u);    /* a claim without art (a name's ink) */
                scr[si] = 70u;
            } else if (qc == 6 && qr == 4 && u < 30u && v < 30u) {
                below[si] = w16_prov_material(60u);
                top[si] = w16_prov_pic(29u, 386u + u, 226u + v);
                scr[si] = 61u;
            } else if (qc == 6 && qr == 4) {
                top[si] = w16_prov_material(0u);
                scr[si] = 0u;
            }
            if (qc == 4 && qr == 2 && u == 18u && v == 15u) {
                below[si] = top[si];
                top[si] = w16_prov_glyph(8u, 'g', 3u, 3u);
                scr[si] = 15u;
            }
        }
    }
}

static void test_square_under(void)
{
    char dir[1024];
    static const char gl[] =
        "{\"glyphs\": [{\"char\": 103, \"x\": 0, \"y\": 0, \"w\": 6, \"h\": 6, \"cw\": 6, \"ch\": 6}]}";
    uint8_t pic[96 * 32];
    uint8_t ref[32 * 32];
    uint8_t tpx[32 * 32];
    uint8_t cw6[256];
    uint8_t *cpic = (uint8_t *)calloc(416u * 256u, 1u);
    uint8_t *scr = (uint8_t *)calloc((size_t)W16_SCREEN_W * W16_SCREEN_H, 1u);
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    uint32_t t0;
    uint32_t t1;
    uint32_t t2;
    PmapMap m;
    PmapView v;
    PresentFrame f;
    PresentRect all;
    int32_t W = W16_SCREEN_W;
    int32_t H = W16_SCREEN_H;
    int32_t x;
    int32_t y;
    int sc;
    size_t i;
    snprintf(dir, sizeof dir, "%s/pmod-square", g_out);
    (void)MKDIR(dir);
    sc_png(dir, "rn.png", 32, 32, uq_rn);
    sc_png(dir, "rh.png", 32, 32, uq_rh);
    sc_png(dir, "rv.png", 32, 32, uq_rv);
    sc_png(dir, "un.png", 30, 30, uq_un);
    sc_png(dir, "city.png", 120, 120, uq_city);
    sc_png(dir, "city.tint.png", 120, 120, uq_cmask);
    sc_png(dir, "gl.png", 6, 6, uq_none);
    write_file(dir, "gl.json", (const uint8_t *)gl, sizeof gl - 1u);
    flat_png(dir, "sheet.png", 64, 128, 0xFF00C000u);
    write_file(dir, "manifest.json", (const uint8_t *)g_uq_manifest, sizeof g_uq_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "square pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL || top == NULL || below == NULL) {
        free(cpic);
        free(scr);
        return;
    }
    present_modern_enable(1);
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmod_test_city(UQ_COL + 6, UQ_ROW + 4, 1, 0, 0, 0, 0, 0, 0, 0);    /* B3: no size number, no name */
    memset(cw6, 6, sizeof cw6);
    pmod_test_face(8u, 6, 5, 0u, cw6);
    for (y = 0; y < 30; y++) {
        memset(&cpic[(size_t)(226 + y) * 416u + 386u], 61, 30u);
    }
    (void)pmod_test_pic(29u, 200u, 0u, 416, 256, cpic);
    /* the pictures: the pieces' classic pixels (50), the unit's box (30) */
    memset(pic, 0, sizeof pic);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            if (x >= 14 && x < 18 && y < 16) {
                pic[y * 96 + x] = 50u;
            }
            if (y >= 14 && y < 18) {
                pic[y * 96 + 32 + x] = 50u;
            }
            if (x >= 14 && x < 18) {
                pic[y * 96 + 64 + x] = 50u;
            }
        }
    }
    (void)pmod_test_pic(26u, 40u, 0u, 96, 32, pic);
    memset(pic, 30, 30 * 30);
    (void)pmod_test_pic(27u, 41u, 0u, 30, 30, pic);
    /* the tiles: T0 bare, T1 the N piece, T2 H and V; their pieces' placements */
    memset(ref, 80, sizeof ref);
    memset(tpx, 1, sizeof tpx);
    t0 = pmod_test_tile(0x4411u, 1, ref, 0x4411u, tpx);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            int r = x >= 14 && x < 18 && y < 16;
            ref[y * 32 + x] = r ? 50u : 80u;
            tpx[y * 32 + x] = (uint8_t)!r;
        }
    }
    t1 = pmod_test_tile(0x5001u, 1, ref, 0x4411u, tpx);
    pmod_test_tile_place(t1, w16_prov_pic(26u, 14u, 0u), 14, 0);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            int r = (x >= 14 && x < 18) || (y >= 14 && y < 18);
            ref[y * 32 + x] = r ? 50u : 80u;
            tpx[y * 32 + x] = (uint8_t)!r;
        }
    }
    t2 = pmod_test_tile(0x5002u, 1, ref, 0x4411u, tpx);
    pmod_test_tile_place(t2, w16_prov_pic(26u, 32u, 14u), 0, 14);
    pmod_test_tile_place(t2, w16_prov_pic(26u, 78u, 0u), 14, 0);
    /* the map window over the snapshot's squares */
    for (x = 0; x < UQ_CW / 32; x++) {
        for (y = 0; y < UQ_CH / 32; y++) {
            pmod_test_square(UQ_COL + x, UQ_ROW + y, 0x4411u, 1);
        }
    }
    memset(&m, 0, sizeof m);
    m.hwnd = 7u;
    m.shown = 1u;
    m.cx = UQ_CX;
    m.cy = UQ_CY;
    m.cw = UQ_CW;
    m.ch = UQ_CH;
    m.nvis = 1;
    m.vis[0].l = UQ_CX;
    m.vis[0].t = UQ_CY;
    m.vis[0].r = UQ_CX + UQ_CW;
    m.vis[0].b = UQ_CY + UQ_CH;
    memset(&v, 0, sizeof v);
    v.hwnd = 7u;
    v.xv = 32 * UQ_COL;
    v.yv = 32 * UQ_ROW;
    v.cw = UQ_CW;
    v.ch = UQ_CH;
    v.cols = UQ_CW / 32;
    v.rows = UQ_CH / 32;
    pmap_test_map(&m, &v, 0);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    all.l = 0;
    all.t = 0;
    all.r = W;
    all.b = H;
    memset(&f, 0, sizeof f);
    f.w = W;
    f.h = H;
    f.px = (uint32_t *)malloc((size_t)W * (size_t)H * sizeof(uint32_t));
    for (sc = 1; sc <= 2; sc++) {
        PresentLayout L;
        PresentRect out;
        int32_t cw = sc * W;
        int32_t ch = sc * H;
        uint32_t *view[2];
        size_t bad = 0u;
        size_t rails = 0u;
        size_t hole = 0u;
        size_t gbad = 0u;
        size_t plate = 0u;
        size_t grey = 0u;
        size_t art = 0u;
        size_t rim = 0u;
        int un;
        int32_t S1X = UQ_CX + 2 * 32;
        int32_t S2X = UQ_CX + 4 * 32;
        int32_t SY = UQ_CY + 2 * 32;
        int32_t CX = UQ_CX + 6 * 32;
        int32_t CY = UQ_CY + 4 * 32;
        present_layout_compute(&L, cw, ch, W, H, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
        for (un = 0; un < 2; un++) {
            uq_scene(scr, top, below, t0, t1, t2, un);
            pmod_on_core_present(scr, W, H, g_rgb, &all);
            (void)pmod_take_redraw();
            for (i = 0u; i < (size_t)W * (size_t)H; i++) {
                f.px[i] = prgb(scr[i]);
            }
            view[un] = (uint32_t *)malloc((size_t)cw * (size_t)ch * sizeof(uint32_t));
            for (i = 0u; i < (size_t)cw * (size_t)ch; i++) {
                view[un][i] = CLASSIC;
            }
            pmod_comp_invalidate();
            pmod_set_time(0u);
            out = all;
            pmod_compose(&f, view[un], cw, ch, &L, &out);
        }
#define UV(k, X, Y) view[k][(size_t)(L.oy + (Y) * sc) * (size_t)cw + (size_t)(L.ox + (X) * sc)]
        for (y = 0; y < 32 * sc; y++) {
            for (x = 0; x < 32 * sc; x++) {
                int32_t qx = x / sc;
                int32_t qy = y / sc;
                size_t hi = (size_t)(L.oy + SY * sc + y) * (size_t)cw + (size_t)(L.ox + S1X * sc + x);
                if (!uq_clear(qx, qy)) {
                    continue;
                }
                bad += view[1][hi] != view[0][hi];
                rails += view[0][hi] == (UQ_RN & 0xFFFFFFu);
            }
        }
        CHECK(bad == 0u && rails >= (size_t)(100 * sc * sc) &&
                  UV(1, S1X + 24, SY + 24) == (UQ_UN & 0xFFFFFFu),
              "square under a unit (%dx): the unit's transparent art shows the square as it is without the unit, its "
              "hidden railroad's whole art (%u host pixels differ; %u of the railroad's), the unit's art over it "
              "(%06X)", sc, (unsigned)bad, (unsigned)rails, (unsigned)UV(1, S1X + 24, SY + 24));
        CHECK(UV(1, S1X + 13, SY + 5) == (UQ_RN & 0xFFFFFFu) && UV(1, S1X + 18, SY + 16) == (UQ_RN & 0xFFFFFFu),
              "square under a unit (%dx): the railroad's art past its classic pixels, below the unit's box (%06X %06X)",
              sc, (unsigned)UV(1, S1X + 13, SY + 5), (unsigned)UV(1, S1X + 18, SY + 16));
        for (y = 14 * sc + (sc - 1); y < 18 * sc - (sc - 1); y++) {
            for (x = 14 * sc + (sc - 1); x < 18 * sc - (sc - 1); x++) {
                size_t hi = (size_t)(L.oy + SY * sc + y) * (size_t)cw + (size_t)(L.ox + S2X * sc + x);
                hole += view[0][hi] != UQ_GREEN;
            }
        }
        CHECK(hole == 0u && UV(0, S2X + 15, SY + 5) == (UQ_RV & 0xFFFFFFu) &&
                  UV(0, S2X + 5, SY + 15) == (UQ_RH & 0xFFFFFFu),
              "railroad junction (%dx): its centre shows the square's terrain, not the pixel beside the square (%u host "
              "pixels not the terrain; %06X, the pieces %06X %06X)", sc, (unsigned)hole,
              (unsigned)UV(0, S2X + 15, SY + 15), (unsigned)UV(0, S2X + 15, SY + 5), (unsigned)UV(0, S2X + 5, SY + 15));
        /* B5: the glyph has no ink at its pixel: its background is what the compose draws at the pixel beside it
         * (the V piece's transparent centre over the square's terrain), not the V piece's art over its classic pixel */
        for (y = 0; y < sc; y++) {
            for (x = 0; x < sc; x++) {
                size_t g = (size_t)(L.oy + (SY + 15) * sc + y) * (size_t)cw + (size_t)(L.ox + (S2X + 18) * sc + x);
                gbad += view[0][g] != view[0][g - (size_t)sc];
            }
        }
        CHECK(gbad == 0u && (sc != 1 || UV(0, S2X + 18, SY + 15) == UQ_GREEN),
              "glyph beside a railroad (%dx): a glyph pixel without the pack's ink shows the compose's pixel beside it, "
              "the railroad's centre over the terrain (%u host pixels differ; %06X, the rail's classic %06X)", sc,
              (unsigned)gbad, (unsigned)UV(0, S2X + 18, SY + 15), (unsigned)prgb(50u));
        /* B3: the city's plate (its tint mask) and its outline are not drawn: the square's terrain shows there; the
         * art elsewhere as it is */
        for (y = 0; y < 30 * sc; y++) {
            for (x = 0; x < 30 * sc; x++) {
                uint32_t c = view[0][(size_t)(L.oy + CY * sc + y) * (size_t)cw + (size_t)(L.ox + CX * sc + x)];
                int32_t r = (int32_t)(c >> 16 & 255u);
                int32_t g = (int32_t)(c >> 8 & 255u);
                int32_t b = (int32_t)(c & 255u);
                int32_t qx = x / sc;
                int32_t qy = y / sc;
                grey += r > 120 && r - g < 8 && g - r < 8 && g - b < 8 && b - g < 8;
                plate += qx >= 11 && qx < 19 && qy >= 12 && qy < 18 && c != UQ_GREEN;
                rim += qx == 9 && qy >= 12 && qy < 18 && c != UQ_GREEN;
                art += qx >= 2 && qx < 7 && qy >= 2 && qy < 7 && c != (UQ_CITY & 0xFFFFFFu);
            }
        }
        CHECK(grey == 0u && plate == 0u && rim == 0u && art == 0u,
              "city's plate (%dx): not drawn; the square's terrain inside it (%u host pixels not the terrain) and over "
              "its outline (%u), no grey pixel in the city's square (%u), the art away from it as it is (%u differ)", sc,
              (unsigned)plate, (unsigned)rim, (unsigned)grey, (unsigned)art);
        {
            /* MODERN-36: the same scene on the windowless canvas, the map piece moved to the canvas's corner: the
             * city's square composed as on the framed map (its box, the frame here, stayed classic there) */
            static PwlScene ws;
            const PresentFrame *cv;
            PresentRect d = all;
            PresentLayout LW;
            PresentRect wo;
            int32_t mdx = 0;
            int32_t mdy = 0;
            int32_t wcw;
            int32_t wch;
            uint32_t *wv;
            size_t wbad = 0u;
            size_t wgrey = 0u;
            size_t frame = 0u;
            for (y = 0; y < 32 * sc; y++) {
                for (x = 30 * sc; x < 32 * sc; x++) {
                    frame += view[0][(size_t)(L.oy + CY * sc + y) * (size_t)cw + (size_t)(L.ox + CX * sc + x)] !=
                             UQ_GREEN;
                    frame += view[0][(size_t)(L.oy + CY * sc + x) * (size_t)cw + (size_t)(L.ox + CX * sc + y)] !=
                             UQ_GREEN;
                }
            }
            CHECK(frame == 0u,
                  "city's box (%dx): its frame beside the picture not drawn on the framed map, the square's terrain "
                  "there (%u host pixels not the terrain)", sc, (unsigned)frame);
            memset(&ws, 0, sizeof ws);
            ws.fw = W;
            ws.fh = H;
            ws.win[PWL_M].ok = 1u;
            ws.win[PWL_M].hwnd = 7u;
            ws.win[PWL_M].wr = (PresentRect){UQ_CX - 3, UQ_CY - 3, UQ_CX + UQ_CW + 3, UQ_CY + UQ_CH + 3};
            ws.win[PWL_M].cr = (PresentRect){UQ_CX, UQ_CY, UQ_CX + UQ_CW, UQ_CY + UQ_CH};
            ws.win[PWL_M].nvis = 1;
            ws.win[PWL_M].vis[0] = ws.win[PWL_M].cr;
            CHECK(pwl_set(1) == 1, "windowless city (%dx): the option on", sc);
            pwl_test_scene(&ws);
            pwl_read(PRESENT_PROFILE_WINDOWS);
            cv = pwl_frame(&f, &d);
            CHECK(cv != &f && pwl_showing() && pwl_map_offset(&mdx, &mdy) && (mdx != 0 || mdy != 0),
                  "windowless city (%dx): the canvas shown, the map piece moved (%d, %d)", sc, (int)mdx, (int)mdy);
            wcw = sc * cv->w;
            wch = sc * cv->h;
            present_layout_compute(&LW, wcw, wch, cv->w, cv->h, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
            wv = (uint32_t *)malloc((size_t)wcw * (size_t)wch * sizeof(uint32_t));
            for (i = 0u; i < (size_t)wcw * (size_t)wch; i++) {
                wv[i] = CLASSIC;
            }
            pmod_comp_invalidate();
            pmod_set_time(0u);
            wo = (PresentRect){0, 0, wcw, wch};     /* host pixels */
            pmod_compose(cv, wv, wcw, wch, &LW, &wo);
            for (y = 0; y < 32 * sc; y++) {
                for (x = 0; x < 32 * sc; x++) {
                    uint32_t c = wv[(size_t)(LW.oy + (CY + mdy) * sc + y) * (size_t)wcw +
                                    (size_t)(LW.ox + (CX + mdx) * sc + x)];
                    int32_t r = (int32_t)(c >> 16 & 255u);
                    int32_t g = (int32_t)(c >> 8 & 255u);
                    int32_t b = (int32_t)(c & 255u);
                    wbad += c != view[1][(size_t)(L.oy + CY * sc + y) * (size_t)cw + (size_t)(L.ox + CX * sc + x)];
                    wgrey += r > 120 && r - g < 8 && g - r < 8 && g - b < 8 && b - g < 8;
                }
            }
            CHECK(wbad == 0u && wgrey == 0u,
                  "windowless city (%dx): the city's square on the canvas as on the framed map (%u host pixels differ, "
                  "%u grey: the plate)", sc, (unsigned)wbad, (unsigned)wgrey);
            {
                /* MODERN-41: the memo on the canvas: composed again with nothing changed (the arrangement, the map's
                 * offset and the mirror as they were: a palette step's case) its pixels are the memo's, as the first
                 * compose's and as a plain one's; the map piece moved forgets them */
                size_t nw = (size_t)wcw * (size_t)wch;
                uint32_t *w2 = (uint32_t *)malloc(nw * sizeof(uint32_t));
                uint32_t *w3 = (uint32_t *)malloc(nw * sizeof(uint32_t));
                size_t d2 = 0u;
                size_t d3 = 0u;
                PmodCompStats s2;
                PresentRect o3;
                for (i = 0u; i < nw; i++) {
                    w2[i] = CLASSIC;
                    w3[i] = CLASSIC;
                }
                pmod_comp_stats_reset();
                wo = (PresentRect){0, 0, wcw, wch};
                pmod_compose(cv, w2, wcw, wch, &LW, &wo);
                s2 = *pmod_comp_stats();
                o3 = (PresentRect){0, 0, wcw, wch};
                pmod_compose_plain(cv, w3, wcw, wch, &LW, &o3);
                for (i = 0u; i < nw; i++) {
                    d2 += w2[i] != wv[i];
                    d3 += w2[i] != w3[i];
                }
                CHECK(s2.reused > 0u && d2 == 0u && d3 == 0u,
                      "windowless memo (%dx): composed again unchanged, %llu pixels the memo's, as the first compose "
                      "(%u differ) and a plain one (%u differ)", sc, (unsigned long long)s2.reused, (unsigned)d2,
                      (unsigned)d3);
                free(w2);
                free(w3);
            }
            {
                /* MODERN-42: a local change on the canvas (the unit gone from its square: its picture words and the
                 * instance it was) forgets only the pixels near it, mapped through the arrangement (the map piece
                 * moved): the rest are the memo's (MODERN-41 forgot every pixel), and the canvas is a plain
                 * compose's */
                size_t nw = (size_t)wcw * (size_t)wch;
                uint32_t *w4 = (uint32_t *)malloc(nw * sizeof(uint32_t));
                uint32_t *w5 = (uint32_t *)malloc(nw * sizeof(uint32_t));
                size_t d4 = 0u;
                PmodCompStats s4;
                PresentRect o5;
                PresentRect d2 = all;
                for (i = 0u; i < nw; i++) {
                    w4[i] = CLASSIC;
                    w5[i] = CLASSIC;
                }
                uq_scene(scr, top, below, t0, t1, t2, 0);
                pmod_on_core_present(scr, W, H, g_rgb, &all);
                (void)pmod_take_redraw();
                for (i = 0u; i < (size_t)W * (size_t)H; i++) {
                    f.px[i] = prgb(scr[i]);
                }
                cv = pwl_frame(&f, &d2);
                pmod_comp_stats_reset();
                wo = (PresentRect){0, 0, wcw, wch};
                pmod_compose(cv, w4, wcw, wch, &LW, &wo);
                s4 = *pmod_comp_stats();
                o5 = (PresentRect){0, 0, wcw, wch};
                pmod_compose_plain(cv, w5, wcw, wch, &LW, &o5);
                for (i = 0u; i < nw; i++) {
                    d4 += w4[i] != w5[i];
                }
                CHECK(cv != &f && s4.reused > 0u && s4.reused < s4.drawn + s4.fallback + s4.unverified && d4 == 0u,
                      "windowless local change (%dx): the unit gone, %llu of %llu pixels the memo's (not every pixel "
                      "forgotten, not none), the canvas as a plain compose's (%u differ)", sc,
                      (unsigned long long)s4.reused,
                      (unsigned long long)(s4.drawn + s4.fallback + s4.unverified), (unsigned)d4);
                {
                    /* MODERN-43: a palette step on the canvas presents only the screen pixels holding the changed
                     * entry (gdi_pal.c pal_rect): composed again only where a pixel shows a classic colour or reads
                     * the palette near them (pmod_pal_tiles) and where pmod_wl_pal_rect names (the pixels depending
                     * on the palette otherwise), the whole canvas is a plain compose's in the new colours; an entry
                     * no pixel holds (an empty present), then the screen's commonest */
                    static uint8_t pkeep[768];
                    int pp;
                    memcpy(pkeep, g_rgb, sizeof pkeep);
                    for (pp = 0; pp < 2; pp++) {
                        static uint32_t pcnt[256];
                        PresentRect sd = {0, 0, 0, 0};
                        PresentRect cd;
                        PresentRect pr;
                        PresentRect po;
                        int pe = -1;
                        int pk;
                        int pj;
                        int pt = 0;
                        size_t d6 = 0u;
                        size_t comp = 0u;
                        memset(pcnt, 0, sizeof pcnt);
                        for (i = 0u; i < (size_t)W * (size_t)H; i++) {
                            pcnt[scr[i]]++;
                        }
                        for (pj = 255; pp == 0 && pj >= 16 && pe < 0; pj--) {
                            pe = pcnt[pj] == 0u ? pj : -1;
                        }
                        for (pj = 0; pp == 1 && pj < 256; pj++) {
                            pe = pe < 0 || pcnt[pj] > pcnt[pe] ? pj : pe;
                        }
                        g_rgb[3 * pe] ^= 0x55u;
                        g_rgb[3 * pe + 2] ^= 0x2Au;
                        for (y = 0; y < H; y++) {
                            for (x = 0; x < W; x++) {
                                uint8_t ix = scr[(size_t)y * (size_t)W + (size_t)x];
                                f.px[(size_t)y * (size_t)W + (size_t)x] = prgb(ix);
                                if (ix == (uint8_t)pe) {
                                    PresentRect px1 = {x, y, x + 1, y + 1};
                                    present_rect_union(&sd, &px1);
                                }
                            }
                        }
                        pmod_on_core_present(scr, W, H, g_rgb, &sd);
                        cd = sd;
                        cv = pwl_frame(&f, &cd);
                        pk = pmod_wl_pal_rect(cv, wcw, wch, &LW, 0, NULL, &pr);
                        if (pk < 0) {
                            cd = (PresentRect){0, 0, cv->w, cv->h};
                        } else if (pk > 0) {
                            /* as present.c pal_step_damage: no index changed; the canvas's own damage, the tiles
                             * showing a classic colour or reading the palette within a pixel of a changed colour,
                             * the palette's other dependants */
                            PresentRect pc = cd;
                            PresentRect pb;
                            PresentRect own;
                            pc.l -= 1;
                            pc.t -= 1;
                            pc.r += 1;
                            pc.b += 1;
                            present_rect_clip(&pc, cv->w, cv->h);
                            pt = pmod_pal_tiles(cv, &pc, &pb);
                            cd = (PresentRect){0, 0, 0, 0};
                            if (pwl_frame_own(&own)) {
                                present_rect_union(&cd, &own);
                            }
                            present_rect_union(&cd, &pb);
                            present_rect_union(&cd, &pr);
                            if (pt < 0) {
                                cd = (PresentRect){0, 0, cv->w, cv->h};
                            }
                        }
                        if (!present_rect_empty(&cd)) {
                            po = (PresentRect){LW.ox + cd.l * sc, LW.oy + cd.t * sc, LW.ox + cd.r * sc,
                                               LW.oy + cd.b * sc};
                            present_rect_clip(&po, wcw, wch);
                            comp = (size_t)(po.r - po.l) * (size_t)(po.b - po.t);
                            pmod_compose(cv, w4, wcw, wch, &LW, &po);
                        }
                        o5 = (PresentRect){0, 0, wcw, wch};
                        pmod_compose_plain(cv, w5, wcw, wch, &LW, &o5);
                        for (i = 0u; i < nw; i++) {
                            d6 += w4[i] != w5[i];
                        }
                        CHECK(pk > 0 && pt >= 0 && d6 == 0u && (pp == 1 || present_rect_empty(&sd)) &&
                                  (pp == 0 || !present_rect_empty(&sd)),
                              "windowless palette step (%dx, %s entry %d): %d, %u of %u host pixels composed again, "
                              "the canvas as a plain compose's in the new colours (%u differ)", sc,
                              pp == 0 ? "an unshown" : "the commonest", pe, pk, (unsigned)comp, (unsigned)nw,
                              (unsigned)d6);
                    }
                    memcpy(g_rgb, pkeep, sizeof pkeep);
                    for (i = 0u; i < (size_t)W * (size_t)H; i++) {
                        f.px[i] = prgb(scr[i]);
                    }
                    pmod_on_core_present(scr, W, H, g_rgb, &all);
                }
                free(w4);
                free(w5);
            }
            free(wv);
            (void)pwl_set(0);
            pwl_test_scene(NULL);
            pwl_reset();
        }
#undef UV
        free(view[0]);
        free(view[1]);
    }
    memset(&m, 0, sizeof m);
    pmap_test_map(&m, NULL, 0);                 /* no map window again */
    pmod_test_square(-1, 0, 0u, 0);
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    memset(top, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    memset(below, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    free(f.px);
    free(cpic);
    free(scr);
}

/* ---- DISPLAY-69 (glitch B; the user's report of 2026-11-26: "There are some bugs, graphical glitches especially on
 * modern graphics"): the windowless canvas at map level 0, a bar menu open over the map client --------------------
 * The map window's client (WH_CX, WH_CY: 8 x 6 squares of pictures 30 and 31 by turns, a cover unit of picture 32 at
 * squares (2, 2) and (6, 1)), its menu bar above it, the World Map and Status windows left of it (the canvas's column,
 * 48 pixels wide), a bar menu's popup (WH_P*: its pixels' words NONE) over the client's top with the unit at (2, 2)
 * under it, cut out of the client's visible region; pmap's M the map port's bitmap (the map without the popup, with
 * its words).  The canvas shows the popup at its bar title and the client's covered part one column width right of
 * it, from M (wl.c put_mirror).  Against the same canvas without the popup (the client wholly visible, no float): the
 * hole's host pixels are its composite (the unit there too), with the pass off the canvas's classic pixels (the
 * glitch); every other host pixel (the float, the visible map, the column, the bar) as with the pass off; composed
 * again unchanged the same (the memo's), as a plain compose (the verify mode's); the due rectangles drained in one
 * round and none after (the covers' bookkeeping restored: no endless dues); after a palette step as a plain compose;
 * Modern off nothing composed (the classic graphics keep the hole classic).  1:1 and 2x; informational: the pass's
 * cost */
static const char g_wh_manifest[] =
    "{\"format\": \"civ64-modern-pack\", \"version\": 1, \"name\": \"Hole\",\n"
    " \"assets\": [{\"id\": \"ta\", \"pic\": 30, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"file\": \"ta.png\"},\n"
    "   {\"id\": \"tb\", \"pic\": 31, \"x\": 0, \"y\": 0, \"w\": 32, \"h\": 32, \"file\": \"tb.png\"},\n"
    "   {\"id\": \"unit\", \"pic\": 32, \"x\": 0, \"y\": 0, \"w\": 16, \"h\": 16, \"file\": \"unit.png\", \"cover\": true}]\n"
    "}\n";

#define WH_CX 64                                /* the map window's client (screen) */
#define WH_CY 64
#define WH_CW 256
#define WH_CH 192
#define WH_PL (WH_CX + 60)                      /* the popup (screen) */
#define WH_PT WH_CY
#define WH_PR (WH_CX + 100)
#define WH_PB (WH_CY + 120)

static int wh_unit(int32_t c, int32_t r)
{
    return (c == 2 && r == 2) || (c == 6 && r == 1);
}

/* the screen (popup: with the popup over the client) and the map port's bitmap (client coordinates), their words */
static void wh_draw(uint8_t *scr, uint32_t *top, uint32_t *below, uint8_t *port, uint32_t *ptop, uint32_t *pbelow,
                    int popup)
{
    size_t n = (size_t)W16_SCREEN_W * W16_SCREEN_H;
    int32_t x;
    int32_t y;
    memset(scr, 3, n);                          /* the desktop, the frames, the column's clients, the bar: NONE */
    memset(top, 0, n * sizeof(uint32_t));
    memset(below, 0, n * sizeof(uint32_t));
    for (y = 0; y < WH_CH; y++) {
        for (x = 0; x < WH_CW; x++) {
            size_t pi = (size_t)y * WH_CW + (size_t)x;
            size_t si = (size_t)(WH_CY + y) * W16_SCREEN_W + (size_t)(WH_CX + x);
            int32_t c = x / 32;
            int32_t r = y / 32;
            int32_t u = x % 32;
            int32_t v = y % 32;
            int a = (c + r) % 2 == 0;
            uint8_t b = a ? sc_pa(u, v) : sc_pb(u, v);
            uint32_t t = w16_prov_pic(a ? 20u : 21u, (uint32_t)u, (uint32_t)v);
            uint32_t bw = W16_PROV_NONE;
            if (wh_unit(c, r) && u >= 12 && u < 20 && v >= 12 && v < 20) {
                bw = t;                         /* the unit's 16 x 16 picture at (8, 8): its pixels 4 .. 11 */
                t = w16_prov_pic(22u, (uint32_t)(u - 8), (uint32_t)(v - 8));
                b = 90u;
            }
            port[pi] = b;
            ptop[pi] = t;
            pbelow[pi] = bw;
            if (popup && WH_CX + x >= WH_PL && WH_CX + x < WH_PR && WH_CY + y >= WH_PT && WH_CY + y < WH_PB) {
                scr[si] = 7u;                   /* the popup (its text w16's: no word) */
            } else {
                scr[si] = b;
                top[si] = t;
                below[si] = bw;
            }
        }
    }
}

static PresentRect wh_r(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    o.l = l;
    o.t = t;
    o.r = r;
    o.b = b;
    return o;
}

/* the client's visible region (popup: around the popup), the scene's or pmap's */
static int wh_vis(PresentRect *v, int popup)
{
    if (!popup) {
        v[0] = wh_r(WH_CX, WH_CY, WH_CX + WH_CW, WH_CY + WH_CH);
        return 1;
    }
    v[0] = wh_r(WH_CX, WH_CY, WH_PL, WH_PB);
    v[1] = wh_r(WH_PR, WH_CY, WH_CX + WH_CW, WH_PB);
    v[2] = wh_r(WH_CX, WH_PB, WH_CX + WH_CW, WH_CY + WH_CH);
    return 3;
}

/* the windowless scene: the map window, its bar, the World Map and Status windows left of it; the popup a float with
 * the bar */
static void wh_scene(PwlScene *ws, int popup)
{
    memset(ws, 0, sizeof *ws);
    ws->fw = W16_SCREEN_W;
    ws->fh = W16_SCREEN_H;
    ws->win[PWL_M].ok = 1u;
    ws->win[PWL_M].hwnd = 7u;
    ws->win[PWL_M].wr = wh_r(WH_CX - 3, WH_CY - 21, WH_CX + WH_CW + 3, WH_CY + WH_CH + 3);
    ws->win[PWL_M].cr = wh_r(WH_CX, WH_CY, WH_CX + WH_CW, WH_CY + WH_CH);
    ws->win[PWL_M].nvis = wh_vis(ws->win[PWL_M].vis, popup);
    ws->win[PWL_W].ok = 1u;
    ws->win[PWL_W].hwnd = 8u;
    ws->win[PWL_W].wr = wh_r(0, 40, 54, 110);
    ws->win[PWL_W].cr = wh_r(3, 62, 51, 107);
    ws->win[PWL_W].nvis = 1;
    ws->win[PWL_W].vis[0] = ws->win[PWL_W].cr;
    ws->win[PWL_S].ok = 1u;
    ws->win[PWL_S].hwnd = 9u;
    ws->win[PWL_S].wr = wh_r(0, 110, 54, 250);
    ws->win[PWL_S].cr = wh_r(3, 132, 51, 247);
    ws->win[PWL_S].nvis = 1;
    ws->win[PWL_S].vis[0] = ws->win[PWL_S].cr;
    ws->bar = wh_r(WH_CX, WH_CY - 18, WH_CX + WH_CW, WH_CY);
    ws->nbarvis = 1;
    ws->barvis[0] = ws->bar;
    if (popup) {
        ws->nfloat = 1;
        ws->fl[0] = wh_r(WH_PL, WH_PT, WH_PR, WH_PB);
        ws->fla[0] = ws->fl[0];
        ws->flbar[0] = 1u;
    }
}

/* pmap's map window (its visible region as the scene's) and M: the port's bitmap where the client is covered, the
 * screen elsewhere, the bitmap's words; given to the canvas (pmap_client_mirror) */
static void wh_pmap(int popup, const uint8_t *scr, const uint8_t *port, const uint32_t *ptop, const uint32_t *pbelow)
{
    PmapMap m;
    PmapView v;
    PresentRect u;
    memset(&m, 0, sizeof m);
    m.hwnd = 7u;
    m.shown = 1u;
    m.cx = WH_CX;
    m.cy = WH_CY;
    m.cw = WH_CW;
    m.ch = WH_CH;
    m.nvis = wh_vis(m.vis, popup);
    memset(&v, 0, sizeof v);
    v.hwnd = 7u;
    v.cw = WH_CW;
    v.ch = WH_CH;
    v.cols = WH_CW / 32;
    v.rows = WH_CH / 32;
    pmap_test_map(&m, &v, 0);
    u = wh_r(0, 0, WH_CW, WH_CH);
    pmap_test_refill_prov(&u, scr, W16_SCREEN_W, W16_SCREEN_H, port, ptop, pbelow, WH_CW, WH_CH);
    pmap_test_client_mirror(1, g_rgb);
}

/* the test's real clock (the headless host's host_now_us is the virtual one) */
static uint64_t wh_real_us(void)
{
    struct timespec ts;
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) {
        return 0u;
    }
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

/* the canvas point of host pixel (hx, hy) (compose_rows' fx, fy) */
static void wh_canvas(const PresentLayout *L, int32_t hx, int32_t hy, int32_t *fx, int32_t *fy)
{
    *fx = (int32_t)(((2 * (int64_t)(hx - L->ox) + 1) * L->w * 32768) / (65536 * (int64_t)L->sw));
    *fy = (int32_t)(((2 * (int64_t)(hy - L->oy) + 1) * L->h * 32768) / (65536 * (int64_t)L->sh));
}

/* canvas rectangle fr (NULL: the whole canvas): the classic canvas into the view (nearest), then composed (as
 * present.c: present_scale, pmod_compose; plain: pmod_compose_plain) */
static void wh_compose(const PresentFrame *cv, uint32_t *view, int32_t cw, int32_t ch, const PresentLayout *L,
                       const PresentRect *fr, int plain)
{
    PresentRect c = fr != NULL ? *fr : wh_r(0, 0, cv->w, cv->h);
    PresentRect o;
    int32_t hx;
    int32_t hy;
    o.l = L->ox + (int32_t)((int64_t)c.l * L->sw / L->w);
    o.t = L->oy + (int32_t)((int64_t)c.t * L->sh / L->h);
    o.r = L->ox + (int32_t)(((int64_t)c.r * L->sw + L->w - 1) / L->w);
    o.b = L->oy + (int32_t)(((int64_t)c.b * L->sh + L->h - 1) / L->h);
    present_rect_clip(&o, cw, ch);
    if (present_rect_empty(&o)) {
        return;
    }
    for (hy = o.t; hy < o.b; hy++) {
        for (hx = o.l; hx < o.r; hx++) {
            int32_t fx;
            int32_t fy;
            wh_canvas(L, hx, hy, &fx, &fy);
            if (fx >= 0 && fy >= 0 && fx < cv->w && fy < cv->h) {
                view[(size_t)hy * (size_t)cw + (size_t)hx] = cv->px[(size_t)fy * (size_t)cv->w + (size_t)fx];
            }
        }
    }
    if (plain) {
        pmod_compose_plain(cv, view, cw, ch, L, &o);
    } else {
        pmod_compose(cv, view, cw, ch, L, &o);
    }
}

/* the due rectangles composed until none is due (at most 8 rounds): the rounds that had any */
static int wh_dues(const PresentFrame *cv, uint32_t *view, int32_t cw, int32_t ch, const PresentLayout *L)
{
    static PresentRect fr[PMOD_DUE_MAX];
    int rounds = 0;
    int r;
    for (r = 0; r < 8; r++) {
        int n = pmod_take_due_n(L, cv, 0u, fr, PMOD_DUE_MAX);
        int k;
        if (n <= 0) {
            break;
        }
        rounds++;
        for (k = 0; k < n; k++) {
            wh_compose(cv, view, cw, ch, L, &fr[k], 0);
        }
    }
    return rounds;
}

/* the screen, pmap's M, the scene and a core present of them: the canvas */
static const PresentFrame *wh_present(PresentFrame *f, uint8_t *scr, uint32_t *top, uint32_t *below, uint8_t *port,
                                      uint32_t *ptop, uint32_t *pbelow, PwlScene *ws, int popup, int draw)
{
    PresentRect all = wh_r(0, 0, W16_SCREEN_W, W16_SCREEN_H);
    PresentRect d = all;
    size_t i;
    if (draw) {
        wh_draw(scr, top, below, port, ptop, pbelow, popup);
    }
    wh_pmap(popup, scr, port, ptop, pbelow);
    wh_scene(ws, popup);
    pwl_test_scene(ws);
    pwl_read(PRESENT_PROFILE_WINDOWS);
    pmod_on_core_present(scr, W16_SCREEN_W, W16_SCREEN_H, g_rgb, &all);
    (void)pmod_take_redraw();
    for (i = 0u; i < (size_t)W16_SCREEN_W * W16_SCREEN_H; i++) {
        f->px[i] = prgb(scr[i]);
    }
    return pwl_frame(f, &d);
}

static void test_wl_hole(void)
{
    char dir[1024];
    uint8_t pic[32 * 32];
    static PwlScene ws;
    static uint8_t pkeep[768];
    size_t ns = (size_t)W16_SCREEN_W * W16_SCREEN_H;
    size_t np = (size_t)WH_CW * WH_CH;
    uint8_t *scr = (uint8_t *)calloc(ns, 1u);
    uint8_t *port = (uint8_t *)calloc(np, 1u);
    uint32_t *ptop = (uint32_t *)calloc(np, sizeof(uint32_t));
    uint32_t *pbelow = (uint32_t *)calloc(np, sizeof(uint32_t));
    uint32_t *top = w16_prov_store_top(w16_prov_screen_store());
    uint32_t *below = w16_prov_store_below(w16_prov_screen_store());
    PmapMap m;
    PresentFrame f;
    int32_t x;
    int32_t y;
    int sc;
    if (scr == NULL || port == NULL || ptop == NULL || pbelow == NULL || top == NULL || below == NULL) {
        CHECK(0, "hole: memory");
        free(scr);
        free(port);
        free(ptop);
        free(pbelow);
        return;
    }
    snprintf(dir, sizeof dir, "%s/pmod-hole", g_out);
    (void)MKDIR(dir);
    sc_png(dir, "ta.png", 32, 32, sc_ta);
    sc_png(dir, "tb.png", 32, 32, sc_tb);
    sc_png(dir, "unit.png", 16, 16, sc_unit_px);
    write_file(dir, "manifest.json", (const uint8_t *)g_wh_manifest, sizeof g_wh_manifest - 1u);
    CHECK(present_modern_set_pack(dir) == 0, "hole pack: loaded (%s)", present_modern_reason());
    if (pmod_pack() == NULL) {
        free(scr);
        free(port);
        free(ptop);
        free(pbelow);
        return;
    }
    present_modern_enable(1);
    pmod_test_window(0, 0, 0, 0, NULL);
    pmod_test_city(-1, 0, -1, 0, 0, 0, 0, 0, 0, 0);
    pmod_test_square(-1, 0, 0u, 0);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            pic[y * 32 + x] = sc_pa(x, y);
        }
    }
    (void)pmod_test_pic(20u, 30u, 0u, 32, 32, pic);
    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            pic[y * 32 + x] = sc_pb(x, y);
        }
    }
    (void)pmod_test_pic(21u, 31u, 0u, 32, 32, pic);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            pic[y * 16 + x] = x >= 4 && x < 12 && y >= 4 && y < 12 ? 90u : 0u;
        }
    }
    (void)pmod_test_pic(22u, 32u, 0u, 16, 16, pic);
    memcpy(pkeep, g_rgb, sizeof pkeep);
    memset(&f, 0, sizeof f);
    f.w = W16_SCREEN_W;
    f.h = W16_SCREEN_H;
    f.px = (uint32_t *)malloc(ns * sizeof(uint32_t));
    CHECK(pwl_set(1) == 1, "hole: the option on");
    for (sc = 1; sc <= 2; sc++) {
        const PresentFrame *cv;
        PresentLayout LW;
        PresentRect hc;
        PmodHoleStats h0;
        PmodHoleStats h1;
        PmodCompStats s2;
        uint32_t *vref;
        uint32_t *voff;
        uint32_t *von;
        uint32_t *vinc;
        uint32_t *vpl;
        uint32_t *vcl;
        int32_t mdx = 0;
        int32_t mdy = 0;
        int32_t wcw;
        int32_t wch;
        int32_t hx;
        int32_t hy;
        size_t nw;
        size_t nhole = 0u;
        size_t dref = 0u;
        size_t doff = 0u;
        size_t dcl = 0u;
        size_t dglitch = 0u;
        size_t nunit = 0u;
        size_t dinc = 0u;
        size_t dpl = 0u;
        size_t dpal = 0u;
        size_t dmod = 0u;
        int roff;
        int ron;
        int rinc;
        uint64_t t0;
        uint64_t t_off;
        uint64_t t_on;
        uint64_t tmove[2] = {0u, 0u};
        uint64_t tone[2] = {0u, 0u};
        int nc = 0;
        size_t i;
        /* the reference: no popup, the client wholly visible */
        cv = wh_present(&f, scr, top, below, port, ptop, pbelow, &ws, 0, 1);
        CHECK(cv != &f && pwl_showing() && cv->w == 304 && cv->h == 210 && pmap_level() == 0,
              "hole (%dx): the canvas (%dx%d), map level 0", sc, (int)cv->w, (int)cv->h);
        wcw = sc * cv->w;
        wch = sc * cv->h;
        nw = (size_t)wcw * (size_t)wch;
        present_layout_compute(&LW, wcw, wch, cv->w, cv->h, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
        vref = (uint32_t *)malloc(nw * sizeof(uint32_t));
        voff = (uint32_t *)malloc(nw * sizeof(uint32_t));
        von = (uint32_t *)malloc(nw * sizeof(uint32_t));
        vinc = (uint32_t *)malloc(nw * sizeof(uint32_t));
        vpl = (uint32_t *)malloc(nw * sizeof(uint32_t));
        vcl = (uint32_t *)malloc(nw * sizeof(uint32_t));
        for (i = 0u; i < nw; i++) {
            vref[i] = voff[i] = von[i] = vinc[i] = vpl[i] = vcl[i] = CLASSIC;
        }
        pmod_comp_invalidate();
        pmod_set_time(0u);
        wh_compose(cv, vref, wcw, wch, &LW, NULL, 0);
        (void)wh_dues(cv, vref, wcw, wch, &LW);
        /* the popup open: its hole one column width right of the float */
        cv = wh_present(&f, scr, top, below, port, ptop, pbelow, &ws, 1, 1);
        CHECK(cv != &f && pwl_showing() && pwl_map_offset(&mdx, &mdy) && mdx == -16 && mdy == -46 &&
                  pwl_arr()->nfloat == 1 && pwl_arr()->f[0].dx == -64 && pwl_arr()->f[0].dy == -46,
              "hole (%dx): M at (%d, %d), the popup with the bar 48 pixels left of its hole", sc, (int)mdx,
              (int)mdy);
        hc = wh_r(WH_PL + mdx, WH_PT + mdy, WH_PR + mdx, WH_PB + mdy);
        /* the classic canvas there: pmap's M, the map without the popup */
        for (y = hc.t; y < hc.b; y++) {
            for (x = hc.l; x < hc.r; x++) {
                dcl += (cv->px[(size_t)y * (size_t)cv->w + (size_t)x] & 0xFFFFFFu) !=
                       prgb(port[(size_t)(y - mdy - WH_CY) * WH_CW + (size_t)(x - mdx - WH_CX)]);
            }
        }
        CHECK(dcl == 0u, "hole (%dx): the canvas's hole from pmap's M (put_mirror; %u pixels differ)", sc,
              (unsigned)dcl);
        /* the pass on, first after the reference: the unit under the popup went from the screen, its footprint's due
         * rectangles (over the float and over the hole) composed again, the latter with the pass */
        h0 = *pmod_hole_stats();
        pmod_comp_invalidate();
        pmod_set_time(0u);
        t0 = wh_real_us();
        wh_compose(cv, von, wcw, wch, &LW, NULL, 0);
        t_on = wh_real_us() - t0;
        ron = wh_dues(cv, von, wcw, wch, &LW);
        h1 = *pmod_hole_stats();
        /* the pass off: the glitch (the hole's classic pixels stay) */
        pmod_test_hole(1);
        pmod_comp_invalidate();
        pmod_set_time(0u);
        t0 = wh_real_us();
        wh_compose(cv, voff, wcw, wch, &LW, NULL, 0);
        t_off = wh_real_us() - t0;
        roff = wh_dues(cv, voff, wcw, wch, &LW);
        pmod_test_hole(0);
        for (hy = 0; hy < wch; hy++) {
            for (hx = 0; hx < wcw; hx++) {
                size_t k = (size_t)hy * (size_t)wcw + (size_t)hx;
                int32_t fx;
                int32_t fy;
                wh_canvas(&LW, hx, hy, &fx, &fy);
                if (fx >= hc.l && fx < hc.r && fy >= hc.t && fy < hc.b) {
                    uint32_t c = von[k];
                    nhole++;
                    dref += c != vref[k];
                    dglitch += voff[k] != (cv->px[(size_t)fy * (size_t)cv->w + (size_t)fx] & 0xFFFFFFu) ||
                               voff[k] == vref[k];
                    nunit += (c >> 16 & 255u) == 0xC0u && (c & 255u) != 0x40u;   /* the unit's art (sc_unit_px) */
                } else {
                    doff += von[k] != voff[k];
                }
            }
        }
        CHECK(nhole == (size_t)(40 * 120) * (size_t)(sc * sc) && dref == 0u && nunit > 0u,
              "hole (%dx): its %u host pixels composed as the canvas without the popup (%u differ), the unit under "
              "the popup there (%u of its pixels)", sc, (unsigned)nhole, (unsigned)dref, (unsigned)nunit);
        CHECK(dglitch < nhole / 8u,
              "hole (%dx): with the pass off its classic pixels (the glitch: %u of %u not the canvas's or the "
              "reference's)", sc, (unsigned)dglitch, (unsigned)nhole);
        CHECK(doff == 0u, "hole (%dx): every other host pixel (the float, the visible map, the column, the bar) as "
                          "with the pass off (%u differ)", sc, (unsigned)doff);
        CHECK(h1.passes > h0.passes && h1.patched - h0.patched == (h1.passes - h0.passes) * 4800u &&
                  h1.composed > h0.composed,
              "hole (%dx): %llu passes of 4800 screen pixels patched (%llu), %llu host pixels composed", sc,
              (unsigned long long)(h1.passes - h0.passes), (unsigned long long)(h1.patched - h0.patched),
              (unsigned long long)(h1.composed - h0.composed));
        CHECK(ron == 1 && roff == 0,
              "hole (%dx): the due rectangles (the unit gone from the screen under the popup) drained in %d round, "
              "none after it (%d rounds, the pass off)", sc, ron, roff);
        /* composed again unchanged: the memo's composite, no due; a plain compose's (the verify mode's) */
        memcpy(vinc, von, nw * sizeof(uint32_t));
        pmod_comp_stats_reset();
        wh_compose(cv, vinc, wcw, wch, &LW, NULL, 0);
        s2 = *pmod_comp_stats();
        rinc = wh_dues(cv, vinc, wcw, wch, &LW);
        wh_compose(cv, vpl, wcw, wch, &LW, NULL, 1);
        rinc += wh_dues(cv, vinc, wcw, wch, &LW);
        for (i = 0u; i < nw; i++) {
            dinc += vinc[i] != von[i];
            dpl += vpl[i] != von[i];
        }
        CHECK(dinc == 0u && dpl == 0u && rinc == 0 && s2.reused > 0u,
              "hole (%dx): composed again unchanged (%llu pixels the memo's) the same (%u differ), as a plain "
              "compose (%u differ), no due rectangle (%d rounds)", sc, (unsigned long long)s2.reused,
              (unsigned)dinc, (unsigned)dpl, rinc);
        /* a palette step: an entry of the hole's terrain (sc_pa's 50) changed, the screen presented again */
        g_rgb[3 * 50] ^= 0x55u;
        g_rgb[3 * 50 + 2] ^= 0x2Au;
        cv = wh_present(&f, scr, top, below, port, ptop, pbelow, &ws, 1, 0);
        wh_compose(cv, vinc, wcw, wch, &LW, NULL, 0);
        (void)wh_dues(cv, vinc, wcw, wch, &LW);
        for (i = 0u; i < nw; i++) {
            vpl[i] = CLASSIC;
        }
        wh_compose(cv, vpl, wcw, wch, &LW, NULL, 1);
        for (i = 0u; i < nw; i++) {
            dpal += vinc[i] != vpl[i];
        }
        CHECK(dpal == 0u, "hole (%dx): after a palette step as a plain compose (%u differ)", sc, (unsigned)dpal);
        memcpy(g_rgb, pkeep, sizeof pkeep);
        cv = wh_present(&f, scr, top, below, port, ptop, pbelow, &ws, 1, 0);
        {
            /* informational (the test's real clock): a highlight move's cost, the popup's frame damage composed again
             * (its canvas rectangles: the float's pixels as the memo kept them, the hole's with the pass), with the
             * pass and without; a compose of one hole pixel (the pass's patch and its two cover builds) */
            PresentRect cr[PWL_PIECES + 1 + PWL_FLOATS];
            PresentRect pr = wh_r(WH_PL, WH_PT, WH_PR, WH_PB);
            PresentRect one = wh_r(hc.l, hc.t, hc.l + 1, hc.t + 1);
            int off;
            nc = pwl_frame_to_canvas(&pr, cr, PWL_PIECES + 1 + PWL_FLOATS);
            for (off = 0; off < 2; off++) {
                int rep;
                int k;
                pmod_test_hole(off);
                t0 = wh_real_us();
                for (rep = 0; rep < 20; rep++) {
                    for (k = 0; k < nc; k++) {
                        wh_compose(cv, vinc, wcw, wch, &LW, &cr[k], 0);
                    }
                }
                tmove[off] = (wh_real_us() - t0) / 20u;
                t0 = wh_real_us();
                for (rep = 0; rep < 20; rep++) {
                    wh_compose(cv, vinc, wcw, wch, &LW, &one, 0);
                }
                tone[off] = (wh_real_us() - t0) / 20u;
            }
            pmod_test_hole(0);
        }
        /* Modern off: nothing composed, the hole classic as the canvas shows it */
        present_modern_enable(0);
        wh_compose(cv, vcl, wcw, wch, &LW, NULL, 0);
        for (hy = 0; hy < wch; hy++) {
            for (hx = 0; hx < wcw; hx++) {
                int32_t fx;
                int32_t fy;
                wh_canvas(&LW, hx, hy, &fx, &fy);
                if (fx >= 0 && fy >= 0 && fx < cv->w && fy < cv->h) {
                    dmod += vcl[(size_t)hy * (size_t)wcw + (size_t)hx] != cv->px[(size_t)fy * (size_t)cv->w + (size_t)fx];
                }
            }
        }
        present_modern_enable(1);
        CHECK(dmod == 0u, "hole (%dx): Modern off, nothing composed: the hole and all classic (%u differ)", sc,
              (unsigned)dmod);
        printf("DISPLAY-69 hole pass (%dx, informational, the test's real clock): the canvas's first compose %llu us "
               "with the pass, %llu us without; a highlight move (the popup's damage, %d canvas rectangles) %llu us "
               "with, %llu us without; one hole pixel %llu us with, %llu us without; the first compose and its due "
               "rectangles: %llu passes, %llu screen pixels patched, %llu host pixels composed\n",
               sc, (unsigned long long)t_on, (unsigned long long)t_off, nc, (unsigned long long)tmove[0],
               (unsigned long long)tmove[1], (unsigned long long)tone[0], (unsigned long long)tone[1],
               (unsigned long long)(h1.passes - h0.passes), (unsigned long long)(h1.patched - h0.patched),
               (unsigned long long)(h1.composed - h0.composed));
        free(vref);
        free(voff);
        free(von);
        free(vinc);
        free(vpl);
        free(vcl);
    }
    memcpy(g_rgb, pkeep, sizeof pkeep);
    pmap_test_client_mirror(0, NULL);
    (void)pwl_set(0);
    pwl_test_scene(NULL);
    pwl_reset();
    memset(&m, 0, sizeof m);
    pmap_test_map(&m, NULL, 0);                 /* no map window again */
    memset(top, 0, ns * sizeof(uint32_t));
    memset(below, 0, ns * sizeof(uint32_t));
    free(f.px);
    free(scr);
    free(port);
    free(ptop);
    free(pbelow);
}

/* ---- main ----------------------------------------------------------------------------------------------------- */
static void fresh(void)
{
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    cpu.sp = VM_STACK_TOP;
    cpu.bp = 0;
    cpu.si = 0;
    cpu.di = 0;
    cpu.ds = VM_SEL_DGROUP;
}

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint8_t h_off[32];
    uint8_t h_on[32];
    uint64_t c_off = 0u;
    uint64_t c_on = 0u;
    if (argc < 3) {
        fprintf(stderr, "usage: test_pmod <gamedata> <outdir>\n");
        return 2;
    }
    g_out = argv[2];
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return 1;
    }
    free(data);
    fresh();
    CHECK(obs_init() == 0, "obs_init");
    /* the planes off: the core's draws against the replays; no table filled */
    draw_all(h_off, &c_off);
    CHECK(pmod_pic_count() == 0u && pmod_tile_count() == 0u && pmod_probe_stats()->composites == 0u,
          "planes off: the probes fill nothing");
    /* the planes on: the same bytes and clock, and the words */
    w16_prov_enable(1);
    draw_all(h_on, &c_on);
    CHECK(memcmp(h_off, h_on, 32u) == 0 && c_off == c_on,
          "P0: the draws' bytes and virtual clock equal with the planes off and on (%llu / %llu us)",
          (unsigned long long)c_off, (unsigned long long)c_on);
    CHECK(pmod_probe_stats()->composites > 0u && pmod_probe_stats()->port_draws > 0u &&
              pmod_probe_stats()->overlays > 0u && pmod_probe_stats()->refused == 0u,
          "planes on: the probes replayed every draw (composite %u port %u overlay %u refused %u)",
          (unsigned)pmod_probe_stats()->composites, (unsigned)pmod_probe_stats()->port_draws,
          (unsigned)pmod_probe_stats()->overlays, (unsigned)pmod_probe_stats()->refused);
    test_brush_fill();                          /* MODERN-11b */
    test_water_bodies();                        /* MODERN-21 */
    test_json();
    test_png();
    test_zip();
    test_zip_big();                             /* MODERN-03c */
    test_pack();
    test_compose();
    test_memo();                                /* MODERN-15 */
    test_par();                                 /* MODERN-24 */
    test_cover_rows();                          /* MODERN-44 */
    test_mirror_size();                         /* MODERN-44 */
    test_pal_jobs();                            /* MODERN-18 */
    test_pal_windows();                         /* MODERN-22 */
    test_pal_tiles();                           /* MODERN-22 */
    test_ui();                                  /* MODERN-03c */
    test_lr_jobs();                             /* MODERN-38 */
    test_tint();                                /* MODERN-06 */
    test_sentry();                              /* MODERN-32 */
    test_terrain_anim();                        /* MODERN-06 */
    test_open_sea();                            /* MODERN-21 */
    test_interaction();                         /* MODERN-23 */
    test_still_frames();                        /* MODERN-22 */
    test_terrain_still();                       /* MODERN-22 */
    test_stack();                               /* MODERN-06 */
    test_city_units();                          /* MODERN-47 */
    test_city_walls();                          /* MODERN-47 */
    test_cover();                               /* MODERN-13 */
    test_ring_fog();                            /* MODERN-18 (D8, D4) */
    test_blink_city();                          /* MODERN-06, 10.24 */
    test_scroll();                              /* MODERN-27 */
    test_scroll_wrap();                         /* MODERN-40 */
    test_square_under();                        /* MODERN-31 */
    test_m28_maps();                            /* MODERN-28 */
    test_glyph_own(argv[1]);                    /* MODERN-17 */
    test_wl_hole();                             /* DISPLAY-69 (glitch B) */
    printf("DISPLAY-69: the hole test again on civ64.exe's pool of 6 threads (the cover builds' bands, their partial "
           "scans)\n");
    host_headless_par(6);
    test_wl_hole();
    host_headless_par(0);
    /* MODERN-24: the compose's tests again with every compose's rows in bands (a band per screen tile row) composed
     * last first (pmod_test_par): their checks hold as with the rows in order */
    printf("MODERN-24: the compose's tests again, the rows in bands composed last first\n");
    pmod_test_par(1);
    test_pack();                                /* (the pack the next ones use) */
    test_compose();
    test_memo();
    test_pal_jobs();
    test_pal_windows();
    test_pal_tiles();
    test_tint();
    test_terrain_anim();
    test_open_sea();
    test_still_frames();
    test_terrain_still();
    test_stack();
    test_city_units();
    test_city_walls();
    test_cover();
    test_ring_fog();
    test_blink_city();
    test_scroll();
    test_scroll_wrap();                         /* MODERN-40 */
    test_square_under();
    {
        /* MODERN-28: the animated terrain's steps in bands made their entries in the serial scan's order */
        int32_t checked = 0;
        int32_t bad = pmod_test_at_order(&checked);
        CHECK(checked > 0 && bad == 0, "MODERN-28: the animation's entries found on the bands, made in the serial "
              "scan's order (%d of %d steps differed)", (int)bad, (int)checked);
    }
    {
        /* MODERN-28: the asset steps' rectangles by tiles: a blob one exact rectangle, a diagonal band covered by
         * rectangles of at most five times its pixels (one box: 68 times), joined to a cap */
        int bad = pmod_test_dt();
        CHECK(bad == 0, "MODERN-28: the due set's tiles (case %d failed)", bad);
    }
    test_uncovered();                           /* MODERN-28 */
    test_wl_hole();                             /* DISPLAY-69: the hole pass's bands */
    pmod_test_par(0);
    (void)present_modern_set_pack(NULL);
    w16_prov_enable(0);
    vm_shutdown();
    printf("test_pmod: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

#else /* !CIV_OBSERVER */

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    (void)g_out;
    CHECK(present_modern_prepare() == -1, "no observer: Modern cannot be prepared");
    test_water_bodies();                        /* MODERN-21 */
    test_uncovered();                           /* MODERN-28 */
    printf("test_pmod: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}

#endif
