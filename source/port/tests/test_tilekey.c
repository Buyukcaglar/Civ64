/*
 * test_tilekey.c - F360 (docs/FIDELITY.md; core/seakey.h): roads and railroads on Ocean squares in the Windows
 * graphics.  The original game lets a unit build them at sea (a well known bug, kept playable); its
 * ComputeTileAppearanceKey 1118:04B4 stores the road pairs where an Ocean key keeps the coast's quarter sets, and
 * RenderTileFromKey 1118:0000 drew coast pieces chosen by the roads.  civ64 draws the square's own coast with the
 * roads over it, joined to its neighbours.
 *
 * Part 1, the keys' helpers over every land mask and road pattern: the extended key keeps bit 31 clear, is
 * different for different pictures and stands for the original key with the square's own coast.
 * Part 2, the translated ComputeTileAppearanceKey and RenderTileFromKey (core/seg035_1110_p2_s.c) run headless on
 * a synthetic map page (g_lpScreenBuffer from the translated NewPtr(64000), as InitGraphicsAndNameTables allocates
 * it) with synthetic shapes made by the translated TileNew and FillTileRect: the coast's quarter piece (set n,
 * quarter q) all 0x20 + 4n + q, the whole-square coast d all 0x50 + d, road/rail piece i transparent (0xFE, the
 * shape transparent colour) but its pixel (i, 30) 0xA0 + i.  The keys and the drawn tiles are the ones test_map
 * checks for the mirror (pmap_win.c mw_key, mw_render_key).  The hashes and pictures here are the port's, not
 * original fixtures.
 *
 * Usage: test_tilekey <gamedata> <outdir>
 */
#include <direct.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_core.h"
#include "../core/gen/civ_dispatch.h"
#include "../core/gen/civ_layout.h"
#include "../core/seakey.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/user.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

static int g_checks;
static int g_fail;
static char g_dir[1024];
static uint8_t *g_image;
static uint32_t g_image_size;
static NeFile g_ne;
static vptr_t g_page;
static uint8_t g_ocean;                         /* the map colours of Ocean and Grassland (g_terrainByMapColor) */
static uint8_t g_grass;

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

/* ---- part 1: the helpers ------------------------------------------------------------------------------------ */
/* the original key's road field (bits 4..19) and rail bit of road-pattern state r: r < 6561 the base-3 digits of
 * directions 1..8 (direction 1 the most significant; 1 a road piece, 2 a rail link), the rail bit set when a digit is
 * 2 (a link needs this square's railroad); r == 6561 a lone railroad (no digit, the rail bit) */
static uint32_t classic_roads(uint32_t r)
{
    uint32_t field = 0u;
    uint32_t rail = 0u;
    int d;
    if (r == SEAKEY_RAIL_DOT) {
        return 0x00100000u;
    }
    for (d = 8; d >= 1; d--) {
        uint32_t digit = r % 3u;
        r /= 3u;
        if (digit != 0u) {
            field |= (digit == 2u ? 3u : 2u) << (20 - 2 * d);
            rail |= (uint32_t)(digit == 2u);
        }
    }
    return field | rail << 20;
}

static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a;
    uint32_t y = *(const uint32_t *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static void helpers(void)
{
    const uint32_t n = 256u * (SEAKEY_RAIL_DOT + 1u);
    uint32_t *keys = (uint32_t *)malloc((size_t)n * sizeof(uint32_t));
    uint32_t i = 0u;
    uint32_t m;
    uint32_t r;
    uint32_t f;
    uint32_t bad_rt = 0u;
    uint32_t bad_bits = 0u;
    uint32_t dup = 0u;
    if (keys == NULL) {
        CHECK(0, "no memory for %u keys", (unsigned)n);
        return;
    }
    /* every land mask with every road pattern (no other improvement): the original key (with a road its bits 4..19
     * are the road pairs, never the quarter sets) and its extended key.  The original's rail bit with road pieces
     * only, and a link without it (a city's), draw as the patterns here: one pattern per picture */
    for (m = 0u; m < 256u; m++) {
        uint32_t si = seakey_whole(m);
        for (r = 0u; r <= SEAKEY_RAIL_DOT; r++) {
            uint32_t c = 0x40000000u | si << 27 | 0x00200000u | classic_roads(r);
            uint32_t k = seakey_make(c, m);
            keys[i++] = k;
            if ((k & 0x80000000u) != 0u || !seakey_is(k) || (k & 0xFFu) != m) {
                bad_bits++;
            }
            if (seakey_classic(k) != c || seakey_quarters(k) != seakey_quarters(m)) {
                bad_rt++;
            }
        }
    }
    CHECK(bad_bits == 0u, "%u extended keys with bit 31, without bits 30/21 or without their mask", (unsigned)bad_bits);
    CHECK(bad_rt == 0u, "%u extended keys do not stand for their original key", (unsigned)bad_rt);
    qsort(keys, (size_t)n, sizeof(uint32_t), cmp_u32);
    for (i = 1u; i < n; i++) {
        dup += (uint32_t)(keys[i] == keys[i - 1u]);
    }
    CHECK(dup == 0u, "%u extended keys shared by different coasts or roads (%u keys)", (unsigned)dup, (unsigned)n);
    free(keys);
    /* the other fields: pollution (22), the river mouths (23..26), mine (3), special (2), fortress (0) */
    bad_rt = 0u;
    for (f = 0u; f < 256u; f++) {
        uint32_t other = (f & 0x1Fu) << 22 | ((f >> 5) & 1u) << 3 | ((f >> 6) & 1u) << 2 | ((f >> 7) & 1u);
        for (m = 0u; m < 256u; m += 17u) {
            uint32_t c = 0x40000000u | seakey_whole(m) << 27 | 0x00200000u | classic_roads(486u) | other;
            uint32_t k = seakey_make(c, m);
            if (seakey_classic(k) != c || (k & 0x80000000u) != 0u) {
                bad_rt++;
            }
        }
    }
    CHECK(bad_rt == 0u, "%u extended keys lose pollution, mouths, mine, special or fortress", (unsigned)bad_rt);
    /* the quarter sets and the whole-square coasts (1118:055B..05C8) */
    CHECK(seakey_quarters(0x04u) == 0x10u && seakey_quarters(0x40u) == 0x101u && seakey_quarters(0x1Cu) == 0u &&
              seakey_whole(0x1Cu) == 1u && seakey_whole(0xF8u) == 6u && seakey_whole(0x1Du) == 0u,
          "the quarter sets and whole-square coasts of a land mask");
    CHECK(!seakey_is(0x40000100u) && !seakey_is(0x0030C000u), "an Ocean key without roads, a land key with roads");
}

/* ---- part 2: the translated functions -------------------------------------------------------------------- */
static int fresh(void)
{
    vm_init();
    if (ne_parse(&g_ne, g_image, g_image_size) != 0 || ne_load(&g_ne) != 0) {
        printf("FAIL: NE load\n");
        return -1;
    }
    hh_set_datadir(g_dir);
    dos_init();
    w16_clock_reset(20000u);
    w16_queue_reset();
    w16_user_cursor_reset();
    disp_clear_test();
    cpu.sp = VM_STACK_TOP;
    cpu.bp = 0;
    cpu.si = 0;
    cpu.di = 0;
    cpu.ds = VM_SEL_DGROUP;
    return 0;
}

static uint16_t tile_new(int w, int h)
{
    uint16_t t;
    stk_push16(0u);
    stk_push16((uint16_t)h);
    stk_push16((uint16_t)w);
    t = TileNew(RA_TEST, (int16_t)w, (int16_t)h, 0);
    stk_drop(6u);
    return t;
}

static void tile_fill(uint16_t t, int l, int top, int r, int b, uint8_t c)
{
    stk_push16(c);
    stk_push16((uint16_t)b);
    stk_push16((uint16_t)r);
    stk_push16((uint16_t)top);
    stk_push16((uint16_t)l);
    stk_push16(t);
    FillTileRect(RA_TEST, t, (int16_t)l, (int16_t)top, (int16_t)r, (int16_t)b, c);
    stk_drop(12u);
}

static void tile_read(uint16_t t, uint8_t out[32 * 32])
{
    vptr_t p = w16_GlobalLock(t);
    mem_read_bytes(p + OF_TileBlock_pixels, out, 32u * 32u);
    (void)w16_GlobalUnlock(t);
}

static void shapes(void)
{
    int n;
    int q;
    int i;
    mem_wr8(VA_g_shapeTransparentColor, 0xFEu);
    for (n = 0; n < 8; n++) {
        for (q = 0; q < 4; q++) {
            uint16_t t = tile_new(16, 16);
            tile_fill(t, 0, 0, 16, 16, (uint8_t)(0x20 + 4 * n + q));
            mem_wr16(VA_g_coastShapes + (uint32_t)(GS_g_coastShapes * n + GS2_g_coastShapes * q), t);
        }
    }
    for (n = 1; n < 7; n++) {
        uint16_t t = tile_new(32, 32);
        tile_fill(t, 0, 0, 32, 32, (uint8_t)(0x50 + n));
        mem_wr16(VA_g_wholeTileShapes + (uint32_t)(2 * n), t);
    }
    for (i = 0; i < 24; i++) {
        uint16_t t = tile_new(32, 32);
        tile_fill(t, 0, 0, 32, 32, 0xFEu);
        tile_fill(t, i, 30, i + 1, 31, (uint8_t)(0xA0 + i));
        mem_wr16(VA_g_roadRailShapes + (uint32_t)(GS_g_roadRailShapes * i), t);
    }
}

/* an all-Ocean map page; no improvements */
static void page_reset(void)
{
    int y;
    mem_fill(g_page, 0u, 64000u);
    for (y = 0; y < 50; y++) {
        mem_fill(g_page + (uint32_t)(y * 320), g_ocean, 80u);
    }
}

static void put_land(int x, int y)
{
    mem_wr8(g_page + (uint32_t)(y * 320 + x), g_grass);
}

/* the improvements as the game stores them: low nibble at (x, y + 100), high at (x, y + 150); the human's known
 * copy at x + 80 */
static void put_known(int x, int y, int bits)
{
    int ox;
    for (ox = 0; ox <= 80; ox += 80) {
        mem_wr8(g_page + (uint32_t)((y + 100) * 320 + x + ox), (uint8_t)(bits & 15));
        mem_wr8(g_page + (uint32_t)((y + 150) * 320 + x + ox), (uint8_t)(bits >> 4));
    }
}

/* HasSpecialResource 1110:1C85 with g_randomSeed 0 */
static int special(int x, int y)
{
    int v = (x >> 2) * 13 + (y >> 2) * 11;
    return y > 1 && y < 48 && ((x & 3) << 2) + (y & 3) == (v & 15);
}

static uint32_t key_at(int x, int y)
{
    uint32_t k;
    stk_push16((uint16_t)y);
    stk_push16((uint16_t)x);
    k = ComputeTileAppearanceKey(RA_TEST, (int16_t)x, (int16_t)y);
    stk_drop(4u);
    return k;
}

static void render(uint32_t key, int x, int y, uint8_t out[32 * 32])
{
    uint16_t t = tile_new(32, 32);
    stk_push16((uint16_t)y);
    stk_push16((uint16_t)x);
    stk_push32(key);
    stk_push16(t);
    (void)RenderTileFromKey(RA_TEST, t, key, (int16_t)x, (int16_t)y);
    stk_drop(10u);
    tile_read(t, out);
    (void)w16_GlobalFree(t);
}

/* the quarter pieces' colours at the quarters' centres (NW, NE, SE, SW) */
static int quarters(const uint8_t *t, int n0, int n1, int n2, int n3)
{
    return t[8 * 32 + 8] == 0x20 + 4 * n0 + 0 && t[8 * 32 + 24] == 0x20 + 4 * n1 + 1 &&
           t[24 * 32 + 24] == 0x20 + 4 * n2 + 2 && t[24 * 32 + 8] == 0x20 + 4 * n3 + 3;
}

static void core(void)
{
    static uint8_t t[32 * 32];
    jmp_buf jb;
    uint32_t k;
    uint32_t k2;
    uint16_t sp0;
    int c;
    if (fresh() != 0) {
        g_fail++;
        return;
    }
    hh_fault_jmp = &jb;
    if (setjmp(jb) != 0) {
        hh_fault_jmp = NULL;
        CHECK(0, "fault kind %d at %08X (site %08X): %s", hh_fault_kind, (unsigned)hh_fault_address,
              (unsigned)hh_fault_site, hh_fault_what);
        return;
    }
    stk_push32(64000u);
    g_page = NewPtr(RA_TEST, 64000);
    stk_drop(4u);
    CHECK(g_page != 0u && VM_OFF(g_page) == 0u, "NewPtr(64000) = %08X", (unsigned)g_page);
    mem_wr32(VA_g_lpScreenBuffer, g_page);
    g_ocean = 0xFFu;
    g_grass = 0xFFu;
    for (c = 0; c < (int)GN_g_terrainByMapColor; c++) {
        int16_t ter = (int16_t)mem_rd16(VA_g_terrainByMapColor + (uint32_t)(2 * c));
        if (ter == 10 && g_ocean == 0xFFu) {
            g_ocean = (uint8_t)c;
        }
        if (ter == 2 && g_grass == 0xFFu) {
            g_grass = (uint8_t)c;
        }
    }
    CHECK(g_ocean != 0xFFu && g_grass != 0xFFu, "map colours of Ocean %u and Grassland %u", g_ocean, g_grass);
    mem_wr16(VA_g_randomSeed, 0u);
    mem_wr16(VA_g_mapDrawMode, 0u);
    CHECK(!special(10, 10) && !special(40, 20), "no special resource on the squares drawn");
    sp0 = cpu.sp;
    shapes();

    /* next to land E, a railroad joined to a railroad on that land: the coast of land mask 0x04 (quarter sets
     * 0, 4, 1, 0) and the rail piece E (index 3 + 15) over it.  The original's key had the rail pair in bits
     * 14..15 and no coast: it drew quarter sets 0, 0, 0, 0, open water against the land */
    page_reset();
    put_land(11, 10);
    put_known(10, 10, 0x18);
    put_known(11, 10, 0x18);
    k = key_at(10, 10);
    CHECK(k == 0x4021E604u, "Ocean rail next to land: key %08X", (unsigned)k);
    CHECK(seakey_classic(k) == 0x4030C000u, "its original key %08X", (unsigned)seakey_classic(k));
    render(k, 10, 10, t);
    CHECK(quarters(t, 0, 4, 1, 0), "the coast of land E: %02X %02X %02X %02X", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8]);
    CHECK(t[30 * 32 + 18] == 0xB2u && t[30 * 32 + 2] == 0x23u && t[15 * 32 + 15] == 0x20u,
          "the rail piece E over it, no road piece, no dot (%02X %02X %02X)", t[30 * 32 + 18], t[30 * 32 + 2],
          t[15 * 32 + 15]);
    /* the land square keeps the original's key, with the rail link W to the sea */
    k2 = key_at(11, 10);
    CHECK(!seakey_is(k2) && (k2 & 0x40000000u) == 0u && (k2 & 0x00300000u) == 0x00300000u && ((k2 >> 6) & 3u) == 3u,
          "the land square's key %08X", (unsigned)k2);
    /* a lone railroad: the dot in colour 0; a road: colour 6 */
    put_known(11, 10, 0);
    k = key_at(10, 10);
    CHECK(k == (0x40200000u | (SEAKEY_RAIL_DOT << 8) | 0x04u), "a lone Ocean railroad: key %08X", (unsigned)k);
    render(k, 10, 10, t);
    CHECK(quarters(t, 0, 4, 1, 0) && t[15 * 32 + 15] == 0u && t[17 * 32 + 17] == 0u && t[13 * 32 + 13] == 0x20u,
          "its coast and the railroad dot (%02X)", t[15 * 32 + 15]);
    put_known(10, 10, 0x08);
    k = key_at(10, 10);
    CHECK(k == 0x40200004u, "a lone Ocean road: key %08X", (unsigned)k);
    render(k, 10, 10, t);
    CHECK(quarters(t, 0, 4, 1, 0) && t[15 * 32 + 15] == 6u, "its coast and the road dot (%02X)", t[15 * 32 + 15]);
    /* the same road with land W: the original key is the same (its tile cache drew one picture for both), the
     * extended key is not; quarter sets 1, 0, 0, 4 */
    page_reset();
    put_land(9, 10);
    put_known(10, 10, 0x08);
    k2 = key_at(10, 10);
    CHECK(k2 == 0x40200040u && k2 != k && seakey_classic(k2) == seakey_classic(k),
          "the road with land W: key %08X (E %08X)", (unsigned)k2, (unsigned)k);
    render(k2, 10, 10, t);
    CHECK(quarters(t, 1, 0, 0, 4), "the coast of land W: %02X %02X %02X %02X", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8]);
    /* open sea, railroads S and W of a railroad: the rail pieces S and W over open water.  The original's key had
     * the rail pairs in bits 6..7 and 10..11: quarter sets 4, 3, 4, 3, slivers of land in the sea */
    page_reset();
    put_known(40, 20, 0x18);
    put_known(40, 21, 0x18);
    put_known(39, 20, 0x18);
    k = key_at(40, 20);
    CHECK(k == (0x40200000u | (60u << 8)), "open-sea rails S and W: key %08X", (unsigned)k);
    CHECK(((seakey_classic(k) >> 4) & 0x1FFu) == 0xCCu, "the original read quarter sets 0xCC from the road bits");
    render(k, 40, 20, t);
    CHECK(quarters(t, 0, 0, 0, 0) && t[30 * 32 + 20] == 0xB4u && t[30 * 32 + 22] == 0xB6u && t[15 * 32 + 15] == 0x20u,
          "open water and the rail pieces S and W (%02X %02X %02X %02X; %02X %02X)", t[8 * 32 + 8], t[8 * 32 + 24],
          t[24 * 32 + 24], t[24 * 32 + 8], t[30 * 32 + 20], t[30 * 32 + 22]);
    /* a whole-square coast (land E, SE, S: pattern 1) under a road */
    page_reset();
    put_land(11, 10);
    put_land(11, 11);
    put_land(10, 11);
    put_known(10, 10, 0x08);
    k = key_at(10, 10);
    CHECK(k == 0x4020001Cu && (seakey_classic(k) >> 27) == 9u, "a whole-square coast with a road: key %08X",
          (unsigned)k);
    render(k, 10, 10, t);
    CHECK(t[8 * 32 + 8] == 0x51u && t[24 * 32 + 24] == 0x51u && t[15 * 32 + 15] == 6u,
          "the whole-square coast 1 and the road dot (%02X %02X)", t[8 * 32 + 8], t[15 * 32 + 15]);
    /* an Ocean square without roads keeps the original's key: the quarter sets in bits 4..12 */
    page_reset();
    put_land(11, 10);
    k = key_at(10, 10);
    CHECK(k == 0x40000100u, "an Ocean square without roads: key %08X", (unsigned)k);
    render(k, 10, 10, t);
    CHECK(quarters(t, 0, 4, 1, 0), "its coast");
    CHECK(cpu.sp == sp0, "SP restored (%04X, expected %04X)", cpu.sp, sp0);
    hh_fault_jmp = NULL;
}

int main(int argc, char **argv)
{
    char path[1024];
    if (argc < 3) {
        fprintf(stderr, "usage: test_tilekey <gamedata> <outdir>\n");
        return 2;
    }
    helpers();
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &g_image, &g_image_size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    snprintf(g_dir, sizeof g_dir, "%s/tilekey", argv[2]);
    (void)_mkdir(g_dir);
    core();
    vm_shutdown();
    free(g_image);
    printf("test_tilekey: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
