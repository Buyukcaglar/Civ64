/*
 * test_pdos_pal.c - DOS palettes of extension D4a (present/dos/pdos_pal.c; design
 * docs/verify/ext-d1-draft-B.md 5.1..5.5, 15.1; docs/dos/PALETTE.md): the 6-to-8-bit table, DAC
 * loads and splices, the scene recipes on synthetic palettes, the fade arithmetic, cycling slots and
 * the play palette; then, on the real DOS files read at run time from build\dosdata, the P4 report
 * of 5.4: for every file of PALETTE 6's table and every recipe, the entries 0..15 that differ from
 * the 16 standard EGA colours, compared with the document's table (a difference fails).
 *
 * The test holds no DOS byte: the synthetic palettes are generated; the EGA colours are PC facts;
 * PALETTE 6's table is a list of entry numbers (extension prompt 2.3).  The report goes to
 * <outdir>\pdos-p4-report.txt.  Usage: test_pdos_pal <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_pal.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* ---- 5.1 the table ------------------------------------------------------------------------------- */
static void test_v8(void)
{
    int v;
    int bad = 0;
    int mono = 0;
    PdosDac d;
    uint8_t rgb[768];
    for (v = 0; v < 64; v++) {
        double exact = (double)v * 255.0 / 63.0;
        int nearest = (int)(exact + 0.5);
        bad += pdos_v8[v] != nearest;
        bad += pdos_v8[v] != (v * 255 + 31) / 63;
        if (v > 0) {
            mono += pdos_v8[v] <= pdos_v8[v - 1];
        }
    }
    CHECK(bad == 0, "B1: v8 is the nearest integer to v * 255 / 63 for all 64 values (%d differ)", bad);
    CHECK(mono == 0 && pdos_v8[0] == 0 && pdos_v8[63] == 255, "strictly increasing from 0 to 255");
    CHECK(pdos_v8[11] == 45 && pdos_v8[32] == 130 && pdos_v8[61] == 247 && pdos_v8[62] == 251,
          "spot values");
    memset(&d, 0, sizeof d);
    pdos_dac_set(&d, 7, 63, 0, 32);
    pdos_dac_set(&d, 8, 64 + 5, 128 + 1, 192 + 2);              /* masked to 6 bits */
    pdos_dac_to_rgb8(&d, rgb);
    CHECK(rgb[21] == 255 && rgb[22] == 0 && rgb[23] == 130, "DAC (63, 0, 32) -> (255, 0, 130)");
    CHECK(rgb[24] == pdos_v8[5] && rgb[25] == pdos_v8[1] && rgb[26] == pdos_v8[2], "set masks to 6 bits");
    CHECK(rgb[0] == 0 && rgb[767] == 0, "other entries stay black");
}

/* ---- 5.2 loads and splices (synthetic palettes) ------------------------------------------------ */
static void make_pic(PdosPic *p, int first, int last, int tag)
{
    int i;
    memset(p, 0, sizeof *p);
    p->has_m0 = 1u;
    p->m0_first = (uint8_t)first;
    p->m0_last = (uint8_t)last;
    for (i = 0; i < 256; i++) {          /* entry-order: the chunk data holds entry (first + i) */
        p->m0[3 * i] = (uint8_t)((first + i) & 63);
        p->m0[3 * i + 1] = (uint8_t)tag;
        p->m0[3 * i + 2] = (uint8_t)(((first + i) >> 6) & 3);
    }
}

static int is_entry(const PdosDac *d, int i, int tag)
{
    return d->v[i][0] == (i & 63) && d->v[i][1] == tag && d->v[i][2] == ((i >> 6) & 3);
}

static void test_loads(void)
{
    PdosDac d;
    PdosPic p;
    PdosPic none;
    uint32_t g;
    int i;
    int bad = 0;
    uint8_t raw[12] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    memset(&d, 0, sizeof d);
    pdos_dac_fill(&d, 63 + 1, 7, 9);
    CHECK(d.v[0][0] == 0 && d.v[255][1] == 7 && d.v[100][2] == 9, "pdos_dac_fill masks to 6 bits");
    pdos_dac_clear(&d);
    CHECK(d.v[0][0] == 0 && d.v[255][1] == 0, "clear");
    g = d.gen;
    make_pic(&p, 10, 20, 3);
    memset(&none, 0, sizeof none);
    pdos_dac_load_m0(&d, &p);
    for (i = 0; i < 256; i++) {
        if (i >= 10 && i <= 20) {
            bad += !is_entry(&d, i, 3);
        } else {
            bad += d.v[i][0] != 0u || d.v[i][1] != 0u || d.v[i][2] != 0u;
        }
    }
    CHECK(bad == 0 && d.gen > g, "G#28: entries first..last from the chunk's start (%d wrong)", bad);
    g = d.gen;
    pdos_dac_load_m0(&d, &none);
    pdos_dac_load_m0(&d, NULL);
    pdos_dac_from_m0(&d, &none);
    pdos_dac_from_m0(&d, NULL);
    CHECK(d.gen == g, "a picture without an M0 chunk (or NULL) changes nothing");
    make_pic(&p, 5, 250, 4);
    pdos_dac_clear(&d);
    pdos_dac_load_m0(&d, &p);
    CHECK(is_entry(&d, 5, 4) && is_entry(&d, 250, 4) && d.v[251][1] == 0u && d.v[4][1] == 0u,
          "a range up to 250");
    make_pic(&p, 200, 255, 4);
    p.m0_last = 255;
    pdos_dac_clear(&d);
    pdos_dac_load_m0(&d, &p);
    CHECK(is_entry(&d, 200, 4) && is_entry(&d, 255, 4), "a range to 255");
    /* from_m0: the 768 bytes as entries 0..255 whatever first and last say (R:0000:04AA) */
    make_pic(&p, 10, 20, 6);
    pdos_dac_clear(&d);
    pdos_dac_from_m0(&d, &p);
    CHECK(d.v[0][0] == 10 && d.v[0][1] == 6 && d.v[1][0] == 11 && d.v[245][0] == (255 & 63),
          "from_m0 ignores first and last");
    pdos_dac_clear(&d);
    pdos_dac_load_raw(&d, 3, 5, raw);
    CHECK(d.v[3][0] == 1 && d.v[3][2] == 3 && d.v[5][0] == 7 && d.v[5][2] == 9 && d.v[6][0] == 0 &&
              d.v[2][0] == 0,
          "load_raw: entries first..last, 3 bytes each");
    {
        PdosDac s;
        memset(&s, 0, sizeof s);
        for (i = 0; i < 256; i++) {
            s.v[i][0] = (uint8_t)(i & 63);
            s.v[i][1] = 9;
        }
        pdos_dac_clear(&d);
        pdos_dac_copy_range(&d, &s, 20, 30);
        CHECK(d.v[20][1] == 9 && d.v[30][0] == 30 && d.v[31][1] == 0 && d.v[19][1] == 0, "copy_range");
        pdos_dac_copy_range(&d, &s, 250, 400);
        CHECK(d.v[255][1] == 9, "copy_range is clamped to 255");
    }
    pdos_dac_set(&d, 256 + 3, 1, 2, 3);
    CHECK(d.v[3][0] == 1 && d.v[3][1] == 2, "an index is taken modulo 256");
}

static void test_recipes(void)
{
    PdosDac d;
    PdosPic sp256;
    PdosPic back;
    PdosPic king;
    PdosPic icon;
    PdosPic disc;
    uint8_t iface[48];
    int i;
    int bad;
    make_pic(&sp256, 0, 255, 1);
    make_pic(&back, 0, 255, 2);
    make_pic(&king, 0, 255, 3);
    make_pic(&icon, 0, 255, 4);
    make_pic(&disc, 0, 255, 5);
    pdos_iface_save(iface, &sp256);
    CHECK(memcmp(iface, sp256.m0, 48u) == 0, "O5:16CA: the saved interface colours are SP256.PAL's first 48 bytes");
    /* R:1DC4:047D */
    memset(&d, 0, sizeof d);
    pdos_recipe_pedia(&d, &icon, iface);
    bad = 0;
    for (i = 0; i < 256; i++) {
        if (i < 16) {
            bad += !is_entry(&d, i, 1);
        } else if (i == 45) {
            bad += d.v[45][0] != 51 || d.v[45][1] != 39 || d.v[45][2] != 25;
        } else {
            bad += !is_entry(&d, i, 4);
        }
    }
    CHECK(bad == 0, "R:1DC4:047D: entries 0..15 from SP256, entry 45 = (51, 39, 25), the rest as stored (%d wrong)", bad);
    memset(&d, 0, sizeof d);
    pdos_recipe_pedia(&d, &icon, NULL);
    CHECK(is_entry(&d, 3, 4) && d.v[45][0] == 51, "iface NULL: the chunk as stored, entry 45 still forced");
    memset(&d, 0, sizeof d);
    {
        PdosPic nopal;
        memset(&nopal, 0, sizeof nopal);
        pdos_recipe_pedia(&d, &nopal, iface);
        CHECK(d.v[45][0] == 0 && d.v[0][1] == 0, "a palette without M0 changes nothing");
    }
    /* the terrain page: SP256 applied, DAC 253 grey */
    memset(&d, 0, sizeof d);
    pdos_recipe_terrain_page(&d, &sp256);
    CHECK(is_entry(&d, 100, 1) && d.v[253][0] == 61 && d.v[253][1] == 61 && d.v[253][2] == 61,
          "O8:0AF0: SP256 applied, DAC 253 = (61, 61, 61)");
    pdos_recipe_grey253(&d, 3);
    CHECK(d.v[253][0] == 3 && d.v[253][1] == 3 && d.v[253][2] == 3, "O19:1698: DAC 253 = (3, 3, 3)");
    /* R:0238:1BEB */
    memset(&d, 0, sizeof d);
    pdos_recipe_play(&d, &sp256, &back);
    bad = 0;
    for (i = 0; i < 256; i++) {
        bad += !is_entry(&d, i, i < 128 ? 1 : 2);
    }
    CHECK(bad == 0, "R:0238:1BEB: SP256 0..127, the back palette 128..255 (%d wrong)", bad);
    /* O6:22CA, O9:1228 */
    memset(&d, 0, sizeof d);
    pdos_recipe_king(&d, &back, &king);
    bad = 0;
    for (i = 0; i < 256; i++) {
        bad += !is_entry(&d, i, (i >= 64 && i <= 143) ? 3 : 2);
    }
    CHECK(bad == 0, "O6:22CA: the king palette's entries 64..143 over the base (%d wrong)", bad);
    /* R:0ADE:1584 */
    memset(&d, 0, sizeof d);
    pdos_recipe_discovery(&d, &icon, &disc);
    bad = 0;
    for (i = 0; i < 256; i++) {
        bad += !is_entry(&d, i, i < 85 ? 5 : 4);
    }
    CHECK(bad == 0, "R:0ADE:1584: the first 85 entries from the discovery palette (%d wrong)", bad);
}

/* ---- 5.3 fades ------------------------------------------------------------------------------------ */
static void test_fade(void)
{
    static PdosDac a, b, o;
    static const uint16_t ws[] = {0u, 1u, 255u, 256u, 4095u, 16384u, 32767u, 32768u, 32769u, 49152u,
                                  65279u, 65534u, 65535u};
    size_t k;
    int s;
    int t;
    int bad = 0;
    int endp = 0;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    for (k = 0; k < sizeof ws / sizeof ws[0]; k++) {
        uint16_t w = ws[k];
        for (s = 0; s < 64; s++) {
            for (t = 0; t < 64; t += 1) {
                int e = (s * 7 + t * 3) & 255;
                a.v[e][0] = (uint8_t)s;
                b.v[e][0] = (uint8_t)t;
                a.v[e][1] = (uint8_t)t;
                b.v[e][1] = (uint8_t)s;
                a.v[e][2] = (uint8_t)s;
                b.v[e][2] = (uint8_t)s;
                pdos_fade_step(&o, &a, &b, w);
                {
                    uint64_t num = (uint64_t)s * (65535u - w) + (uint64_t)t * w;
                    uint8_t want0 = (uint8_t)((num + 32768u) >> 16);
                    uint64_t num1 = (uint64_t)t * (65535u - w) + (uint64_t)s * w;
                    uint8_t want1 = (uint8_t)((num1 + 32768u) >> 16);
                    bad += o.v[e][0] != want0 || o.v[e][1] != want1 || o.v[e][2] != s;
                }
                if (w == 0u) {
                    endp += o.v[e][0] != s;
                } else if (w == 65535u) {
                    endp += o.v[e][0] != t;
                }
            }
        }
    }
    CHECK(bad == 0, "R:0000:05B7: round((s (65535 - w) + t w) / 65536) for all s, t in 0..63 (%d wrong)", bad);
    CHECK(endp == 0, "w = 0 gives the start and w = 65535 the target exactly");
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.v[3][0] = 62;
    b.v[3][0] = 0;
    a.v[4][0] = 0;
    b.v[4][0] = 62;
    pdos_fade_step(&o, &a, &b, 32768u);
    CHECK(o.v[3][0] == 31 && o.v[4][0] == 31, "the midpoint of 62 <-> 0 is 31");
    a.v[5][0] = 1;
    b.v[5][0] = 0;
    a.v[6][0] = 0;
    b.v[6][0] = 1;
    pdos_fade_step(&o, &a, &b, 32768u);
    CHECK(o.v[5][0] == 0 && o.v[6][0] == 1, "the low word's top bit rounds the half up (adc bx, 0)");
    /* out may be start */
    memset(&a, 0, sizeof a);
    a.v[9][0] = 40;
    b.v[9][0] = 8;
    pdos_fade_step(&a, &a, &b, 65535u);
    CHECK(a.v[9][0] == 8, "out may alias start");
    /* monotonic */
    {
        int prev = 63;
        int w;
        int dec = 0;
        memset(&a, 0, sizeof a);
        memset(&b, 0, sizeof b);
        a.v[0][0] = 63;
        for (w = 0; w <= 65535; w += 97) {
            pdos_fade_step(&o, &a, &b, (uint16_t)w);
            dec += o.v[0][0] > prev;
            prev = o.v[0][0];
        }
        CHECK(dec == 0 && prev <= 1, "a fade to black never brightens");
    }
}

/* ---- 5.3 cycling ------------------------------------------------------------------------------- */
static void fill_distinct(PdosDac *d)
{
    int i;
    memset(d, 0, sizeof *d);
    for (i = 0; i < 256; i++) {
        d->v[i][0] = (uint8_t)((i * 3) & 63);
        d->v[i][1] = (uint8_t)((i * 5 + 1) & 63);
        d->v[i][2] = (uint8_t)((i * 7 + 2) & 63);
    }
}

static int same_entry(const PdosDac *a, int ia, const PdosDac *b, int ib)
{
    return memcmp(a->v[ia], b->v[ib], 3u) == 0;
}

static void test_cycle(void)
{
    PdosDac d;
    PdosDac orig;
    PdosCycle c;
    int i;
    int bad;
    fill_distinct(&orig);
    d = orig;
    memset(&c, 0, sizeof c);
    CHECK(pdos_cycle_setup(&c, &d, 10, 13) == 1 && c.count == 4 && c.lo == 10 && c.pos == 0,
          "setup: count = hi - lo + 1");
    bad = 0;
    for (i = 0; i < 4; i++) {
        bad += memcmp(c.colours[i], orig.v[10 + i], 3u) != 0;
    }
    for (i = 0; i < 3; i++) {
        bad += memcmp(c.colours[4 + i], orig.v[10 + i], 3u) != 0;
    }
    CHECK(bad == 0, "the entries are captured, then a copy minus the last");
    pdos_cycle_step(&c, &d, 1);
    CHECK(c.pos == 3 && c.dir == 1 && same_entry(&d, 10, &orig, 13) && same_entry(&d, 11, &orig, 10) &&
              same_entry(&d, 12, &orig, 11) && same_entry(&d, 13, &orig, 12) && same_entry(&d, 14, &orig, 14),
          "dir + : each entry takes its lower neighbour's colour, the last wraps to the first");
    pdos_cycle_step(&c, &d, 1);
    CHECK(c.pos == 2 && same_entry(&d, 10, &orig, 12) && same_entry(&d, 11, &orig, 13) &&
              same_entry(&d, 12, &orig, 10) && same_entry(&d, 13, &orig, 11),
          "the second step");
    d = orig;
    pdos_cycle_setup(&c, &d, 10, 13);
    pdos_cycle_step(&c, &d, -1);
    CHECK(c.pos == 1 && c.dir == -1 && same_entry(&d, 10, &orig, 11) && same_entry(&d, 11, &orig, 12) &&
              same_entry(&d, 12, &orig, 13) && same_entry(&d, 13, &orig, 10),
          "dir - : each entry takes its upper neighbour's colour");
    pdos_cycle_step(&c, &d, -1);
    pdos_cycle_step(&c, &d, -1);
    pdos_cycle_step(&c, &d, -1);
    CHECK(c.pos == 0 && same_entry(&d, 10, &orig, 10) && same_entry(&d, 13, &orig, 13),
          "count steps return to the start");
    /* the count is capped at 16; hi <= lo is refused and changes nothing */
    d = orig;
    memset(&c, 0, sizeof c);
    CHECK(pdos_cycle_setup(&c, &d, 0, 40) == 1 && c.count == 16, "count capped at 16");
    CHECK(pdos_cycle_setup(&c, &d, 96, 127) == 1 && c.count == 16 && c.lo == 96, "96..127: 16");
    {
        PdosCycle before = c;
        CHECK(pdos_cycle_setup(&c, &d, 20, 20) == 0 && memcmp(&c, &before, sizeof c) == 0,
              "hi == lo: nothing is changed (the listing's unsigned compare)");
        CHECK(pdos_cycle_setup(&c, &d, 30, 20) == 0 && memcmp(&c, &before, sizeof c) == 0, "hi < lo likewise");
    }
    /* captured colours are those of the moment of setup */
    d = orig;
    pdos_cycle_setup(&c, &d, 10, 13);
    pdos_dac_set(&d, 10, 1, 1, 1);
    pdos_cycle_step(&c, &d, 1);
    CHECK(same_entry(&d, 11, &orig, 10), "the captured colour is written, not the DAC's present one");
    /* an unset slot does nothing */
    {
        PdosCycle unset;
        uint32_t gen;
        memset(&unset, 0, sizeof unset);
        d = orig;
        gen = d.gen;
        pdos_cycle_step(&unset, &d, 1);
        pdos_cycle_advance(&unset, &d, 1, 5u);
        CHECK(memcmp(&d, &orig, sizeof d) == 0 && d.gen == gen, "a stopped slot: no write, no generation");
    }
    /* advance(n) equals n single steps */
    {
        static const int counts[] = {2, 3, 5, 8, 16};
        size_t ci;
        int dir;
        uint32_t n;
        int mismatches = 0;
        for (ci = 0; ci < sizeof counts / sizeof counts[0]; ci++) {
            for (dir = -1; dir <= 1; dir += 2) {
                for (n = 0u; n <= 45u; n++) {
                    PdosDac da = orig;
                    PdosDac db = orig;
                    PdosCycle ca;
                    PdosCycle cb;
                    uint32_t k;
                    memset(&ca, 0, sizeof ca);
                    memset(&cb, 0, sizeof cb);
                    pdos_cycle_setup(&ca, &da, 20, 20 + counts[ci] - 1);
                    pdos_cycle_setup(&cb, &db, 20, 20 + counts[ci] - 1);
                    for (k = 0u; k < n; k++) {
                        pdos_cycle_step(&ca, &da, dir);
                    }
                    pdos_cycle_advance(&cb, &db, dir, n);
                    mismatches += memcmp(da.v, db.v, sizeof da.v) != 0 || ca.pos != cb.pos;
                    if (n > 0u) {
                        mismatches += ca.dir != cb.dir;
                    }
                }
            }
        }
        CHECK(mismatches == 0, "advance(n) equals n single steps for counts 2..16, both directions (%d differ)", mismatches);
        {
            PdosDac da = orig;
            uint32_t gen = da.gen;
            memset(&c, 0, sizeof c);
            pdos_cycle_setup(&c, &da, 20, 27);
            pdos_cycle_advance(&c, &da, 1, 0u);
            CHECK(da.gen == gen, "n = 0 writes nothing");
        }
    }
}

/* ---- 5.5 the play palette ------------------------------------------------------------------------- */
static void test_play(void)
{
    PdosPlay p;
    PdosPlay keep;
    PdosPlay q;
    PdosDac d;
    PdosDac orig;
    PdosPic sp257;
    PdosPic sp256;
    PdosPic back;
    uint32_t g1;
    uint32_t g2;
    const uint8_t *t;
    int i;
    int bad;
    memset(&d, 0, sizeof d);
    pdos_play_reset(&p);
    CHECK(p.dac_gen == ~0u && p.slot[0].count == 0, "reset: never converted, no slot");
    make_pic(&sp257, 0, 255, 1);
    pdos_play_first(&p, &d, &sp257);
    CHECK(is_entry(&d, 0, 1) && is_entry(&d, 200, 1), "WdwMapOpen: SP257's palette applied");
    CHECK(p.slot[0].lo == 96 && p.slot[0].count == 8 && p.slot[1].lo == 104 && p.slot[1].count == 8 &&
              p.slot[2].lo == 112 && p.slot[2].count == 16,
          "R:1DC4:05DD: slots 96..103, 104..111, 112..127");
    CHECK(p.slot[0].dir == 1 && p.slot[1].dir == 1 && p.slot[2].dir == 1, "direction +");
    orig = d;
    pdos_play_cycle(&p, &d);
    bad = 0;
    for (i = 0; i < 256; i++) {
        int from = i;
        if (i >= 96 && i <= 103) {
            from = i == 96 ? 103 : i - 1;
        } else if (i >= 104 && i <= 111) {
            from = i == 104 ? 111 : i - 1;
        } else if (i >= 112 && i <= 127) {
            from = i == 112 ? 127 : i - 1;
        }
        bad += !same_entry(&d, i, &orig, from);
    }
    CHECK(bad == 0, "each core cycle steps every slot once (%d entries wrong)", bad);
    for (i = 1; i < 8; i++) {
        pdos_play_cycle(&p, &d);
    }
    bad = 0;
    for (i = 96; i < 112; i++) {
        bad += !same_entry(&d, i, &orig, i);
    }
    for (i = 112; i < 128; i++) {
        bad += !same_entry(&d, i, &orig, 112 + ((i - 112 - 8) & 15));
    }
    CHECK(bad == 0, "after 8 cycles the 8-entry slots are home and the 16-entry slot is half way round (%d)", bad);
    for (i = 8; i < 16; i++) {
        pdos_play_cycle(&p, &d);
    }
    bad = 0;
    for (i = 96; i < 128; i++) {
        bad += !same_entry(&d, i, &orig, i);
    }
    CHECK(bad == 0, "after 16 cycles everything is home");
    /* rgb8 follows the DAC's generation */
    t = pdos_play_rgb8(&p, &d, &g1);
    CHECK(t == p.rgb8 && t[3 * 5] == pdos_v8[d.v[5][0]], "rgb8 converted through the 6-to-8 table");
    (void)pdos_play_rgb8(&p, &d, &g2);
    CHECK(g1 == g2, "unchanged DAC: same generation");
    pdos_dac_set(&d, 5, 1, 2, 3);
    t = pdos_play_rgb8(&p, &d, &g2);
    CHECK(g2 == g1 + 1u && t[15] == pdos_v8[1] && t[16] == pdos_v8[2], "a DAC write reconverts and bumps the generation");
    /* the return from a full-screen scene (extension D6e: the D6c review's R3) */
    for (i = 0; i < 3; i++) {
        pdos_play_cycle(&p, &d);
    }
    keep = p;
    make_pic(&sp256, 0, 255, 3);
    make_pic(&back, 0, 255, 2);
    pdos_play_back(&p, &d, &sp256, &back);
    bad = 0;
    for (i = 0; i < 256; i++) {
        bad += !is_entry(&d, i, i < 128 ? 3 : 2);
    }
    CHECK(bad == 0, "R:0238:1BEB: the recipe palette is the DAC (%d entries wrong)", bad);
    CHECK(memcmp(p.slot, keep.slot, sizeof p.slot) == 0 && p.slot[0].pos == 5 && p.slot[1].pos == 5 &&
              p.slot[2].pos == 13 && p.slot[2].count == 16 && p.slot[0].dir == 1,
          "R:1DC4:0626: the slots keep their captured colours and positions, direction + (no capture)");
    pdos_play_cycle(&p, &d);
    bad = 0;
    for (i = 0; i < 256; i++) {
        if (i >= 96 && i <= 111) {
            int lo = i < 104 ? 96 : 104;
            bad += !same_entry(&d, i, &orig, lo + ((i - lo - 4) & 7));
        } else if (i >= 112 && i <= 127) {
            bad += !same_entry(&d, i, &orig, 112 + ((i - 112 - 4) & 15));
        } else {
            bad += !is_entry(&d, i, i < 128 ? 3 : 2);
        }
    }
    CHECK(bad == 0, "the next cycle writes the captured colours one step on over the recipe's 96..127 (%d wrong)", bad);
    pdos_play_reset(&q);
    pdos_play_back(&q, &d, &sp256, &back);
    CHECK(q.slot[0].lo == 96 && q.slot[0].count == 8 && q.slot[2].count == 16 && q.slot[2].pos == 0 &&
              memcmp(q.slot[2].colours[0], d.v[112], 3u) == 0 && is_entry(&d, 112, 3),
          "slots never set up: set up from the recipe palette (the guard)");
}

/* ---- 5.4 the P4 report (real DOS files) ------------------------------------------------------- */
static const uint8_t EGA6[16][3] = {                    /* the 16 standard EGA colours, 6-bit (PC fact) */
    {0, 0, 0},    {0, 0, 42},   {0, 42, 0},   {0, 42, 42}, {42, 0, 0},   {42, 0, 42},
    {42, 21, 0},  {42, 42, 42}, {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
    {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}};

#define M(n) (1u << (n))
#define ALL 0xFFFFu
typedef struct P4Row {
    const char *files;          /* space-separated file names */
    unsigned mask;              /* PALETTE 6: the entries 0..15 that differ from EGA */
} P4Row;

static const P4Row P4[] = {
    {"BIRTH0.PIC BIRTH1.PIC BIRTH2.PIC BIRTH3.PIC BIRTH4.PIC BIRTH5.PIC BIRTH6.PIC BIRTH7.PIC BIRTH8.PIC "
     "BIRTH0.PAL BIRTH1.PAL BIRTH2.PAL BIRTH3.PAL BIRTH4.PAL BIRTH5.PAL BIRTH6.PAL BIRTH7.PAL BIRTH8.PAL "
     "CUSTOM.PIC MAP.PIC CASTLE0.PIC CASTLE1.PIC CASTLE2.PIC CASTLE3.PIC CASTLE4.PIC CBACKS1.PIC CBACKS2.PIC "
     "CBACKS3.PIC CBRUSH0.PIC CBRUSH1.PIC CBRUSH2.PIC CBRUSH3.PIC CBRUSH4.PIC CBRUSH5.PIC DISCOVR1.PIC "
     "DISCOVR1.PAL PLANET1.PIC PLANET2.PIC SPACEST.PIC ADSCREEN.PIC",
     0u},
    {"DIFFS.PIC CBACK.PIC", M(5)},
    {"DISCOVR2.PIC DISCOVR2.PAL SLAM1.PIC SLAM1.PAL SAD.PIC SLAM2.PIC", M(15)},
    {"LOGO.PIC", M(5) | M(7) | M(8) | M(11) | M(15)},
    {"DOCKER.PIC", M(0) | M(5) | M(11)},
    {"HILL.PIC HILL.PAL", M(5) | M(6) | M(7) | M(8) | M(9) | M(10) | M(11) | M(14)},
    {"SP256.PAL SP257.PIC SP257.PAL SP299.PIC TER257.PIC ICONPGT1.PIC ICONPGT2.PIC",
     ALL & ~(M(0) | M(3) | M(13))},
    {"NUKE1.PIC", ALL & ~(M(0) | M(3) | M(13) | M(15))},
    {"ICONPG1.PIC ICONPG2.PIC ICONPG3.PIC ICONPG4.PIC ICONPG5.PIC ICONPG6.PIC ICONPG7.PIC ICONPG8.PIC "
     "ICONPGA.PIC ICONPGB.PIC ICONPGC.PIC ICONPGD.PIC ICONPGE.PIC ICONPG1.PAL ICONPGA.PAL CITYPIX2.PIC POP.PIC",
     ALL & ~(M(0) | M(13))},
    {"CITYPIX1.PIC CITYPIX3.PIC INVADER2.PIC INVADER3.PIC INVADERS.PIC LOVE1.PIC LOVE2.PIC RIOT.PIC RIOT2.PIC "
     "SETTLERS.PIC WONDERS.PIC WONDERS2.PIC",
     ALL & ~M(13)},
    {"KINK00.PIC KINK03.PIC SLAG2.PIC", ALL & ~M(15)},
    {"KING00.PIC KING01.PIC KING02.PIC KING03.PIC KING05.PIC KING00.PAL KING01.PAL KING02.PAL KING03.PAL "
     "KING05.PAL ARCH.PIC GOVT1A.PIC GOVT1M.PIC GOVT3A.PIC BACK0A.PIC BACK0M.PIC BACK2A.PIC BACK2M.PIC "
     "BACK3A.PIC",
     ALL & ~M(0)},
    {"KING04.PIC KING06.PIC KING07.PIC KING08.PIC KING09.PIC KING10.PIC KING11.PIC KING12.PIC KING13.PIC "
     "KING04.PAL KING06.PAL KING07.PAL KING08.PAL KING09.PAL KING10.PAL KING11.PAL KING12.PAL KING13.PAL "
     "GOVT0A.PIC GOVT0M.PIC GOVT2A.PIC GOVT2M.PIC",
     ALL},
    {"BACK0A.PAL BACK1A.PAL BACK1M.PAL BACK2A.PAL BACK2M.PAL BACK3A.PAL BACK1A.PIC BACK1M.PIC",
     M(3) | (ALL & ~(M(0) | M(1) | M(2) | M(3) | M(4)))},
    {"BACK0M.PAL", M(2) | M(3) | (ALL & ~(M(0) | M(1) | M(2) | M(3) | M(4)))},
    {"TORCH.PIC", M(0) | M(5)},
};

static unsigned diff_mask(const PdosDac *d)
{
    unsigned m = 0u;
    int i;
    for (i = 0; i < 16; i++) {
        if (memcmp(d->v[i], EGA6[i], 3u) != 0) {
            m |= M(i);
        }
    }
    return m;
}

static void list(char *out, size_t cap, unsigned m)
{
    int i;
    size_t n = 0u;
    out[0] = 0;
    if (m == 0u) {
        snprintf(out, cap, "none");
        return;
    }
    for (i = 0; i < 16; i++) {
        if ((m & M(i)) != 0u && n + 4u < cap) {
            n += (size_t)snprintf(out + n, cap - n, "%s%d", n == 0u ? "" : " ", i);
        }
    }
}

static const PdosPic *pic_named(const char *name)
{
    int id = pdos_file_id(name);
    return id < 0 ? NULL : pdos_pic(id);
}

static void p4_line(FILE *rep, const char *what, unsigned got, unsigned want)
{
    char a[96];
    char b[96];
    list(a, sizeof a, got);
    list(b, sizeof b, want);
    if (rep != NULL) {
        fprintf(rep, "%-34s differs from EGA at: %s%s\n", what, a, got == want ? "" : "   <-- document: ");
        if (got != want) {
            fprintf(rep, "%34s %s\n", "", b);
        }
    }
    CHECK(got == want, "P4: %s differs from EGA at [%s], PALETTE 6 says [%s]", what, a, b);
}

static void test_p4(const char *dosdir, const char *outdir)
{
    FILE *rep = NULL;
    char path[1200];
    size_t r;
    int nfiles = 0;
    int missing = 0;
    PdosDac d;
    const PdosPic *sp256;
    const PdosPic *sp257;
    uint8_t iface[48];
    static const char *const backs[] = {"BACK0A.PAL", "BACK0M.PAL", "BACK1A.PAL", "BACK1M.PAL",
                                        "BACK2A.PAL", "BACK2M.PAL", "BACK3A.PAL"};
    static const char *const icons[] = {"ICONPG1.PAL", "ICONPGA.PAL", "HILL.PAL"};
    size_t i;
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        return;
    }
    snprintf(path, sizeof path, "%s\\pdos-p4-report.txt", outdir);
    rep = fopen(path, "w");
    if (rep != NULL) {
        fprintf(rep, "P4 report (draft B 5.4): entries 0..15 that differ from the 16 standard EGA colours\n");
    }
    for (r = 0u; r < sizeof P4 / sizeof P4[0]; r++) {
        char names[1400];
        char *tok;
        snprintf(names, sizeof names, "%s", P4[r].files);
        for (tok = strtok(names, " "); tok != NULL; tok = strtok(NULL, " ")) {
            const PdosPic *pic = pic_named(tok);
            nfiles++;
            if (pic == NULL || !pic->has_m0) {
                missing++;
                CHECK(0, "P4: %s has no palette", tok);
                continue;
            }
            memset(&d, 0, sizeof d);
            pdos_dac_load_m0(&d, pic);
            p4_line(rep, tok, diff_mask(&d), P4[r].mask);
        }
    }
    CHECK(missing == 0 && nfiles >= 140, "P4: %d palettes checked, %d missing", nfiles, missing);
    sp256 = pic_named("SP256.PAL");
    sp257 = pic_named("SP257.PIC");
    if (sp256 == NULL || sp257 == NULL) {
        CHECK(0, "SP256.PAL and SP257.PIC are in the store");
        if (rep != NULL) {
            fclose(rep);
        }
        pdos_assets_close();
        (void)hh_set_dos_source(NULL);
        return;
    }
    pdos_iface_save(iface, sp256);
    /* the recipes */
    for (i = 0u; i < sizeof icons / sizeof icons[0]; i++) {
        const PdosPic *ip = pic_named(icons[i]);
        char what[64];
        memset(&d, 0, sizeof d);
        pdos_recipe_pedia(&d, ip, iface);
        snprintf(what, sizeof what, "pedia(%s)", icons[i]);
        p4_line(rep, what, diff_mask(&d), ALL & ~(M(0) | M(3) | M(13)));
        CHECK(d.v[45][0] == 51 && d.v[45][1] == 39 && d.v[45][2] == 25, "%s: entry 45 is (51, 39, 25)", what);
    }
    memset(&d, 0, sizeof d);
    pdos_recipe_terrain_page(&d, sp256);
    p4_line(rep, "terrain page (SP256)", diff_mask(&d), ALL & ~(M(0) | M(3) | M(13)));
    CHECK(d.v[253][0] == 61 && d.v[253][1] == 61 && d.v[253][2] == 61, "the terrain page's DAC 253 is grey 61");
    for (i = 0u; i < sizeof backs / sizeof backs[0]; i++) {
        const PdosPic *bp = pic_named(backs[i]);
        char what[64];
        unsigned want = (i == 1u ? M(2) : 0u) | M(3) | (ALL & ~(M(0) | M(1) | M(2) | M(3) | M(4)));
        int e;
        int same_hi = 1;
        PdosDac back;
        memset(&d, 0, sizeof d);
        pdos_recipe_play(&d, sp256, bp);
        snprintf(what, sizeof what, "play(SP256 + %s)", backs[i]);
        p4_line(rep, what, diff_mask(&d), ALL & ~(M(0) | M(3) | M(13)));
        memset(&back, 0, sizeof back);
        pdos_dac_from_m0(&back, bp);
        for (e = 128; e < 256; e++) {
            same_hi &= same_entry(&d, e, &back, e);
        }
        CHECK(same_hi, "%s: entries 128..255 are the back palette's", what);
        memset(&d, 0, sizeof d);
        {
            const PdosPic *kp = pic_named("KING03.PAL");
            pdos_recipe_king(&d, bp, kp);
            snprintf(what, sizeof what, "king(%s + KING03.PAL)", backs[i]);
            p4_line(rep, what, diff_mask(&d), want);
        }
    }
    {
        const PdosPic *disc1 = pic_named("DISCOVR1.PAL");
        const PdosPic *disc2 = pic_named("DISCOVR2.PAL");
        const PdosPic *ic = pic_named("ICONPG1.PAL");
        memset(&d, 0, sizeof d);
        pdos_recipe_discovery(&d, ic, disc1);
        p4_line(rep, "discovery(ICONPG1 + DISCOVR1)", diff_mask(&d), 0u);
        memset(&d, 0, sizeof d);
        pdos_recipe_discovery(&d, ic, disc2);
        p4_line(rep, "discovery(ICONPG1 + DISCOVR2)", diff_mask(&d), M(15));
    }
    {   /* the first play state: SP257.PIC's palette (equal to SP256.PAL's on the play entries) */
        PdosPlay play;
        int e;
        int eq = 1;
        PdosDac s6;
        memset(&d, 0, sizeof d);
        pdos_play_reset(&play);
        pdos_play_first(&play, &d, sp257);
        p4_line(rep, "play first (SP257.PIC)", diff_mask(&d), ALL & ~(M(0) | M(3) | M(13)));
        memset(&s6, 0, sizeof s6);
        pdos_dac_from_m0(&s6, sp256);
        for (e = 0; e < 128; e++) {
            eq &= same_entry(&d, e, &s6, e);
        }
        CHECK(eq, "SP257.PIC's palette equals SP256.PAL's for entries 0..127 (PALETTE 5)");
        CHECK(play.slot[0].count == 8 && play.slot[1].count == 8 && play.slot[2].count == 16,
              "the real play slots: 8, 8 and 16 entries");
    }
    if (rep != NULL) {
        fclose(rep);
    }
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_pal <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_v8();
    test_loads();
    test_recipes();
    test_fade();
    test_cycle();
    test_play();
    test_p4(dos, argv[2]);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_pal");
}
