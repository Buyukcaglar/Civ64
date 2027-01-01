/*
 * test_gdi.c - GDI of the Win16 emulation (platform/w16 rgn.c, gdi_pal.c, gdi_obj.c, gdi_dc.c,
 * gdi_draw.c), phase 3a.  Hand-written vectors follow the recorded rules in those files'
 * headers, prompt 5.5 ("Pixel model", "Colour matching", "Palette manager", "Bitmaps and
 * blits", "Virtual screen geometry, device caps and metrics") and DESIGN.md 3.6:
 * - regions: disjoint, non-empty rectangle lists under set, intersect, subtract, union and
 *   offset, compared with a pixel model over a fixed pseudo-random operation sequence; bounds;
 * - the system palette: the static colours of g_staticSystemColors (12D0:0066, read from the
 *   loaded image at run time) at 0..9 and 246..255, entries 10..245 black, the screen in the
 *   desktop colour; explicit RGB to the nearest static colour (squared distance, ties to the
 *   lowest index), other high bytes like explicit RGB, PALETTEINDEX and PALETTERGB through the
 *   default palette, the monochrome luminance rule;
 * - the palette manager: 236 PC_RESERVED entries realize to 10..245 and are counted as changed;
 *   realizing again changes nothing; AnimatePalette changes PC_RESERVED entries only, at once;
 *   a second palette releases the first one's entries (exact static matches for ordinary
 *   entries, free entries otherwise); an unrealized palette matches by RGB;
 * - device contexts: the Windows 3.1 defaults, setters returning the old value, MoveTo, the
 *   recorded device caps of prompt 5.5 for memory and screen DCs, DeleteDC and ReleaseDC;
 * - bitmaps: refused depths and sizes, 16-bit padded rows (8-bit, and monochrome most
 *   significant bit first) with padding read back as 0, partial copies, selection into one
 *   memory DC only, the DeleteObject rules;
 * - drawing: SetPixel/GetPixel results and CLR_INVALID outside the surface, FillRect and
 *   FrameRect edges, solid, pattern and NULL brushes, BitBlt SRCCOPY/SRCAND/SRCINVERT on
 *   physical indices, monochrome/colour conversions, an unsupported ROP, an overlapping blit, a
 *   source partly outside its surface, LineTo end points and the current position, a width-2
 *   pen, Polyline, Polygon's top-left fill rule;
 * - MODERN-37: BitBlt SRCCOPY between two bitmaps of one depth (the row path) against a pixel model.
 * The file holds no original bytes: expected colours are derived at run time from the static
 * colours that build/gamedata/civ.exe supplies.
 *
 * Usage: test_gdi <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;
static uint16_t g_sel;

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

#define BUF(off) VM_PTR(g_sel, (uint16_t)(off))

#define SRCCOPY 0x00CC0020u
#define SRCAND 0x008800C6u
#define SRCINVERT 0x00660046u
#define SRCPAINT 0x00EE0086u
#define CLR_INVALID 0xFFFFFFFFu
#define PALETTEINDEX(i) (0x01000000u | (uint32_t)(i))
#define PALETTERGB(c) (0x02000000u | (uint32_t)(c))
#define PC_RESERVED 0x01u

/* ---- helpers ----------------------------------------------------------------------------------- */

static void fresh(void)
{
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
}

static void wr_rect(vptr_t p, int l, int t, int r, int b)
{
    mem_wr16(p, (uint16_t)(int16_t)l);
    mem_wr16(fp_add(p, 2u), (uint16_t)(int16_t)t);
    mem_wr16(fp_add(p, 4u), (uint16_t)(int16_t)r);
    mem_wr16(fp_add(p, 6u), (uint16_t)(int16_t)b);
}

static vptr_t rect_at(uint32_t off, int l, int t, int r, int b)
{
    wr_rect(BUF(off), l, t, r, b);
    return BUF(off);
}

static W16Rect mk(int l, int t, int r, int b)
{
    W16Rect x;
    x.l = (int16_t)l;
    x.t = (int16_t)t;
    x.r = (int16_t)r;
    x.b = (int16_t)b;
    return x;
}

static uint32_t static_phys(uint32_t k)
{
    return k < 10u ? k : 236u + k;
}

/* COLORREF of the current system entry, from the (r, g, b) bytes of w16_system_rgb */
static uint32_t sys_rgb(uint32_t phys)
{
    const uint8_t *s = w16_system_rgb();
    return (uint32_t)s[3u * phys] | ((uint32_t)s[3u * phys + 1u] << 8) |
           ((uint32_t)s[3u * phys + 2u] << 16);
}

static uint32_t dist2(uint32_t a, uint32_t b)
{
    int32_t dr = (int32_t)(a & 0xFFu) - (int32_t)(b & 0xFFu);
    int32_t dg = (int32_t)((a >> 8) & 0xFFu) - (int32_t)((b >> 8) & 0xFFu);
    int32_t db = (int32_t)((a >> 16) & 0xFFu) - (int32_t)((b >> 16) & 0xFFu);
    return (uint32_t)(dr * dr + dg * dg + db * db);
}

/* the recorded explicit-RGB rule: the nearest static entry by squared RGB distance, ties to the
 * lowest physical index */
static uint8_t expect_static(uint32_t rgb)
{
    uint32_t best = 0xFFFFFFFFu;
    uint8_t besti = 0;
    uint32_t k;
    for (k = 0; k < 20u; k++) {
        uint32_t d = dist2(rgb & 0x00FFFFFFu, sys_rgb(static_phys(k)));
        if (d < best) {
            best = d;
            besti = (uint8_t)static_phys(k);
        }
    }
    return besti;
}

/* the recorded monochrome rule: light when (30 R + 59 G + 11 B) / 100 >= 128 */
static uint8_t expect_mono(uint32_t rgb)
{
    uint32_t lum = (30u * (rgb & 0xFFu) + 59u * ((rgb >> 8) & 0xFFu) + 11u * ((rgb >> 16) & 0xFFu)) /
                   100u;
    return (uint8_t)(lum >= 128u ? 1u : 0u);
}

static uint8_t *bits_of(uint16_t hbm)
{
    W16Obj *o = w16_obj_kind(hbm, GO_BITMAP);
    return o != NULL ? o->u.bmp.bits : NULL;
}

/* ---- regions ----------------------------------------------------------------------------------- */

#define GRID 24

static uint32_t g_lcg = 12345u;
static uint32_t rnd(uint32_t n)
{
    g_lcg = g_lcg * 1103515245u + 12345u;
    return ((g_lcg >> 16) & 0x7FFFu) % n;
}

static int rgn_well_formed(const W16Rgn *g)
{
    int i;
    int j;
    W16Rect x;
    for (i = 0; i < g->n; i++) {
        if (w16_rect_empty(&g->r[i])) {
            return 0;
        }
        for (j = i + 1; j < g->n; j++) {
            if (w16_rect_intersect(&x, &g->r[i], &g->r[j])) {
                return 0;
            }
        }
    }
    return 1;
}

/* every point of the grid and a 2-pixel margin: in the region (shifted by dx, dy) exactly when
 * the model has it */
static int rgn_equals_model(const W16Rgn *g, uint8_t m[GRID][GRID], int dx, int dy)
{
    int x;
    int y;
    for (y = -2; y < GRID + 2; y++) {
        for (x = -2; x < GRID + 2; x++) {
            int in = x >= 0 && y >= 0 && x < GRID && y < GRID && m[y][x] != 0u;
            if ((rgn_has_point(g, x + dx, y + dy) != 0) != in) {
                return 0;
            }
        }
    }
    return 1;
}

static int32_t rgn_area(const W16Rgn *g)
{
    int32_t a = 0;
    int i;
    for (i = 0; i < g->n; i++) {
        a += (int32_t)(g->r[i].r - g->r[i].l) * (int32_t)(g->r[i].b - g->r[i].t);
    }
    return a;
}

static W16Rect random_rect(void)
{
    int l = (int)rnd(GRID + 1u);
    int t = (int)rnd(GRID + 1u);
    int r = l + (int)rnd((uint32_t)(GRID + 1 - l));
    int b = t + (int)rnd((uint32_t)(GRID + 1 - t));
    return mk(l, t, r, b);
}

static void model_rect(uint8_t m[GRID][GRID], const W16Rect *r, int op)
{
    int x;
    int y;
    for (y = 0; y < GRID; y++) {
        for (x = 0; x < GRID; x++) {
            int in = x >= r->l && x < r->r && y >= r->t && y < r->b;
            if (op == 0) {
                m[y][x] = (uint8_t)in;                      /* set */
            } else if (op == 1) {
                m[y][x] = (uint8_t)(m[y][x] | (uint8_t)in); /* union */
            } else if (op == 2) {
                m[y][x] = (uint8_t)(m[y][x] & (uint8_t)!in); /* subtract */
            } else {
                m[y][x] = (uint8_t)(m[y][x] & (uint8_t)in); /* intersect */
            }
        }
    }
}

static void test_regions(void)
{
    static W16Rgn g;
    static W16Rgn h;
    static uint8_t m[GRID][GRID];
    static uint8_t mh[GRID][GRID];
    W16Rect r;
    W16Rect b;
    int step;
    int bad_shape = 0;
    int bad_model = 0;
    int max_n = 0;

    /* fixed vectors */
    r = mk(0, 0, 10, 10);
    rgn_set(&g, &r);
    CHECK(g.n == 1 && rgn_area(&g) == 100, "set: one rectangle of 100 pixels");
    r = mk(3, 3, 6, 6);
    rgn_sub_rect(&g, &r);
    CHECK(rgn_well_formed(&g) && rgn_area(&g) == 91 && !rgn_has_point(&g, 3, 3) &&
              !rgn_has_point(&g, 5, 5) && rgn_has_point(&g, 2, 3) && rgn_has_point(&g, 6, 6) &&
              rgn_has_point(&g, 9, 9) && !rgn_has_point(&g, 10, 9),
          "subtracting an inner 3x3 square leaves 91 disjoint pixels (n %d, area %d)", g.n,
          (int)rgn_area(&g));
    rgn_bounds(&g, &b);
    CHECK(b.l == 0 && b.t == 0 && b.r == 10 && b.b == 10, "bounds of the frame region");
    rgn_or_rect(&g, &r);
    CHECK(rgn_well_formed(&g) && rgn_area(&g) == 100, "union restores the square (area %d)",
          (int)rgn_area(&g));
    r = mk(8, 8, 14, 12);
    rgn_or_rect(&g, &r);
    CHECK(rgn_well_formed(&g) && rgn_area(&g) == 100 + 24 - 4,
          "union with an overlapping rectangle stays disjoint (area %d)", (int)rgn_area(&g));
    r = mk(5, 5, 5, 9);
    rgn_or_rect(&g, &r);
    CHECK(rgn_area(&g) == 120, "union with an empty rectangle changes nothing");
    rgn_set(&g, &r);
    rgn_bounds(&g, &b);
    CHECK(rgn_empty(&g) && b.l == 0 && b.t == 0 && b.r == 0 && b.b == 0,
          "an empty rectangle gives an empty region with bounds (0,0,0,0)");
    r = mk(0, 0, 2, 2);
    rgn_set(&g, &r);
    rgn_offset(&g, 3, -1);
    rgn_bounds(&g, &b);
    CHECK(b.l == 3 && b.t == -1 && b.r == 5 && b.b == 1 && rgn_has_point(&g, 3, -1) &&
              rgn_has_point(&g, 4, 0) && !rgn_has_point(&g, 2, 0) && !rgn_has_point(&g, 5, 0),
          "offset moves the region by (3, -1)");
    r = mk(4, 0, 9, 9);
    rgn_and_rect(&g, &r);
    CHECK(g.n == 1 && g.r[0].l == 4 && g.r[0].t == 0 && g.r[0].r == 5 && g.r[0].b == 1,
          "intersection with a rectangle");
    r = mk(0, 0, 0, 0);
    rgn_and_rect(&g, &r);
    CHECK(rgn_empty(&g), "intersection with an empty rectangle empties the region");

    /* a fixed pseudo-random sequence against the pixel model */
    memset(m, 0, sizeof m);
    rgn_clear(&g);
    for (step = 0; step < 3000; step++) {
        uint32_t op = rnd(10u);
        if (step % 16 == 0) {
            rgn_clear(&g);
            memset(m, 0, sizeof m);
        }
        r = random_rect();
        if (op == 0u) {
            rgn_set(&g, &r);
            model_rect(m, &r, 0);
        } else if (op <= 3u) {
            rgn_or_rect(&g, &r);
            model_rect(m, &r, 1);
        } else if (op <= 5u) {
            rgn_sub_rect(&g, &r);
            model_rect(m, &r, 2);
        } else if (op == 6u) {
            rgn_and_rect(&g, &r);
            model_rect(m, &r, 3);
        } else if (op == 7u) {
            /* intersection with a two-rectangle region */
            W16Rect r2 = random_rect();
            int x;
            int y;
            rgn_set(&h, &r);
            rgn_or_rect(&h, &r2);
            memset(mh, 0, sizeof mh);
            model_rect(mh, &r, 0);
            model_rect(mh, &r2, 1);
            rgn_and(&g, &h);
            for (y = 0; y < GRID; y++) {
                for (x = 0; x < GRID; x++) {
                    m[y][x] = (uint8_t)(m[y][x] & mh[y][x]);
                }
            }
        } else if (op == 8u) {
            /* a copy is independent of its source */
            rgn_copy(&h, &g);
            rgn_or_rect(&h, &r);
            if (!rgn_equals_model(&g, m, 0, 0)) {
                bad_model++;
            }
        } else {
            int dx = (int)rnd(41u) - 20;
            int dy = (int)rnd(41u) - 20;
            rgn_offset(&g, dx, dy);
            if (!rgn_equals_model(&g, m, dx, dy)) {
                bad_model++;
            }
            rgn_offset(&g, -dx, -dy);
        }
        if (!rgn_well_formed(&g)) {
            bad_shape++;
        }
        if (!rgn_equals_model(&g, m, 0, 0)) {
            bad_model++;
        }
        if (g.n > max_n) {
            max_n = g.n;
        }
    }
    CHECK(bad_shape == 0, "random sequence: %d steps left overlapping or empty rectangles",
          bad_shape);
    CHECK(bad_model == 0, "random sequence: %d steps differ from the pixel model", bad_model);
    CHECK(max_n < W16_RGN_MAX, "random sequence stays below the bounding-box fallback (%d)",
          max_n);
}

/* ---- the system palette and colour matching ------------------------------------------------- */

static void test_static_colours(void)
{
    const uint8_t *s;
    uint32_t bad = 0;
    uint32_t k;
    uint32_t i;
    uint32_t r;
    uint32_t g;
    uint32_t b;
    uint8_t desk;
    static const uint32_t lv[9] = { 0u, 32u, 64u, 96u, 128u, 160u, 192u, 224u, 255u };
    fresh();
    s = w16_system_rgb();
    for (k = 0; k < 20u; k++) {
        vptr_t e = VM_PTR(0x12D0u, (uint16_t)(0x0066u + 4u * k));
        uint32_t p = static_phys(k);
        if (s[3u * p] != mem_rd8(e) || s[3u * p + 1u] != mem_rd8(fp_add(e, 1u)) ||
            s[3u * p + 2u] != mem_rd8(fp_add(e, 2u))) {
            bad++;
        }
    }
    CHECK(bad == 0u, "static colours: %u of 20 differ from g_staticSystemColors (12D0:0066)",
          (unsigned)bad);
    bad = 0;
    for (i = 10u; i <= 245u; i++) {
        if ((s[3u * i] | s[3u * i + 1u] | s[3u * i + 2u]) != 0u) {
            bad++;
        }
    }
    CHECK(bad == 0u, "entries 10..245 start black (%u are not)", (unsigned)bad);
    desk = expect_static(W16_DESKTOP_RGB);
    CHECK(w16_screen()[0] == desk && w16_screen()[W16_SCREEN_W * W16_SCREEN_H - 1] == desk,
          "the screen starts in the desktop colour (index %u)", (unsigned)desk);

    /* explicit RGB: 729 probes */
    bad = 0;
    for (r = 0; r < 9u; r++) {
        for (g = 0; g < 9u; g++) {
            for (b = 0; b < 9u; b++) {
                uint32_t c = lv[r] | (lv[g] << 8) | (lv[b] << 16);
                if (w16_color_phys(NULL, c) != expect_static(c)) {
                    bad++;
                }
                if (w16_color_phys(NULL, PALETTERGB(c)) != expect_static(c)) {
                    bad++;
                }
            }
        }
    }
    CHECK(bad == 0u, "explicit RGB and PALETTERGB (default palette): %u of 1458 probes are not "
          "the nearest static colour", (unsigned)bad);
    /* each static colour: the lowest physical index holding that RGB */
    bad = 0;
    for (k = 0; k < 20u; k++) {
        uint32_t c = sys_rgb(static_phys(k));
        uint32_t j;
        uint32_t lowest = static_phys(k);
        for (j = 0; j < k; j++) {
            if (sys_rgb(static_phys(j)) == c) {
                lowest = static_phys(j);
                break;
            }
        }
        if (w16_color_phys(NULL, c) != lowest) {
            bad++;
        }
    }
    CHECK(bad == 0u, "static colours match themselves (lowest index): %u wrong", (unsigned)bad);
    CHECK(w16_color_phys(NULL, 0x040000FFu) == expect_static(0x0000FFu) &&
              w16_color_phys(NULL, 0xFF808080u) == expect_static(0x808080u),
          "other COLORREF high bytes match like explicit RGB");
    /* PALETTEINDEX through the default palette: logical k is static k; out of range -> entry 0 */
    bad = 0;
    for (k = 0; k < 20u; k++) {
        if (w16_color_phys(NULL, PALETTEINDEX(k)) != static_phys(k)) {
            bad++;
        }
    }
    CHECK(bad == 0u && w16_color_phys(NULL, PALETTEINDEX(20u)) == 0u &&
              w16_color_phys(NULL, PALETTEINDEX(0xFFFFu)) == 0u,
          "PALETTEINDEX through the default palette (%u wrong)", (unsigned)bad);
    /* monochrome and RGB of physical entries */
    bad = 0;
    for (i = 0; i < 256u; i++) {
        if (w16_phys_mono((uint8_t)i) != expect_mono(sys_rgb(i)) ||
            w16_phys_rgb((uint8_t)i) != sys_rgb(i)) {
            bad++;
        }
    }
    CHECK(bad == 0u, "monochrome luminance rule and w16_phys_rgb: %u entries wrong",
          (unsigned)bad);
    CHECK(w16_color_mono(NULL, 0x00FFFFFFu) == 1u && w16_color_mono(NULL, 0u) == 0u &&
              w16_color_mono(NULL, 0x00808080u) == expect_mono(sys_rgb(expect_static(0x808080u))),
          "w16_color_mono of white, black and grey");
}

/* ---- the palette manager ------------------------------------------------------------------------ */

static void logpal(vptr_t lp, uint16_t n)
{
    mem_wr16(lp, 0x0300u);
    mem_wr16(fp_add(lp, 2u), n);
}

static void palentry(vptr_t lp, uint32_t i, uint32_t rgb, uint8_t flags)
{
    vptr_t e = fp_add(lp, 4u + 4u * i);
    mem_wr8(e, (uint8_t)(rgb & 0xFFu));
    mem_wr8(fp_add(e, 1u), (uint8_t)((rgb >> 8) & 0xFFu));
    mem_wr8(fp_add(e, 2u), (uint8_t)((rgb >> 16) & 0xFFu));
    mem_wr8(fp_add(e, 3u), flags);
}

static uint32_t god_rgb(uint32_t i)
{
    return i | ((255u - i) << 8) | (((i * 7u) & 0xFFu) << 16);
}

static void test_palette_manager(void)
{
    vptr_t lp = BUF(0x400u);
    vptr_t lp2 = BUF(0x800u);
    vptr_t pe = BUF(0xA00u);
    uint16_t hpal;
    uint16_t hpal2;
    uint16_t hdc;
    uint16_t hdc2;
    uint16_t n;
    uint32_t i;
    uint32_t bad = 0;
    uint8_t white;
    uint32_t wrgb;
    fresh();
    logpal(lp, 236u);
    for (i = 0; i < 236u; i++) {
        palentry(lp, i, god_rgb(i), PC_RESERVED);
    }
    hpal = w16_CreatePalette(lp);
    hdc = w16_CreateCompatibleDC(0u);
    CHECK(hpal != 0u && hdc != 0u, "CreatePalette (236 entries) and CreateCompatibleDC");
    CHECK(w16_SelectPalette(hdc, hpal, 0) == w16_GetStockObject(W16_DEFAULT_PALETTE),
          "SelectPalette returns the default palette");
    n = w16_RealizePalette(hdc);
    CHECK(n == 236u, "RealizePalette maps 236 PC_RESERVED entries, all changed (%u)", (unsigned)n);
    for (i = 0; i < 236u; i++) {
        if (sys_rgb(10u + i) != god_rgb(i) ||
            w16_color_phys(w16_dc(hdc), PALETTEINDEX(i)) != 10u + i ||
            w16_color_phys(w16_dc(hdc), PALETTERGB(god_rgb(i))) != 10u + i) {
            bad++;
        }
    }
    CHECK(bad == 0u, "logical i is physical 10 + i (%u entries wrong)", (unsigned)bad);
    CHECK(w16_RealizePalette(hdc) == 0u, "realizing again changes nothing");
    CHECK(w16_color_phys(w16_dc(hdc), PALETTEINDEX(236u)) == 10u,
          "PALETTEINDEX past the entries uses entry 0");

    /* AnimatePalette: entries 5..7 change at once; the logical palette keeps the new colours */
    palentry(pe, 0u, 0x030201u, 0u);
    palentry(pe, 1u, 0x060504u, 0u);
    palentry(pe, 2u, 0x090807u, 0u);
    w16_AnimatePalette(hpal, 5u, 3u, fp_add(pe, 4u));
    CHECK(sys_rgb(15u) == 0x030201u && sys_rgb(16u) == 0x060504u && sys_rgb(17u) == 0x090807u &&
              sys_rgb(14u) == god_rgb(4u) && sys_rgb(18u) == god_rgb(8u),
          "AnimatePalette changes physical 15..17 at once");
    CHECK(w16_RealizePalette(hdc) == 0u,
          "AnimatePalette changed the logical entries too (and their PC_RESERVED flags stayed)");
    w16_AnimatePalette(hpal, 5u, 3u, fp_add(pe, 4u));
    CHECK(w16_RealizePalette(hdc) == 0u, "animating to the same colours changes nothing");

    /* a second palette: a PC_RESERVED entry, an ordinary entry with a static colour, an ordinary
     * entry with a new colour */
    white = expect_static(0x00FFFFFFu);
    wrgb = sys_rgb(white);
    logpal(lp2, 3u);
    palentry(lp2, 0u, 0x1E140Au, PC_RESERVED);
    palentry(lp2, 1u, wrgb, 0u);
    palentry(lp2, 2u, 0x211611u, 0u);
    hpal2 = w16_CreatePalette(lp2);
    hdc2 = w16_CreateCompatibleDC(0u);
    CHECK(w16_SelectPalette(hdc2, hpal2, 0) != 0u, "SelectPalette of the second palette");
    n = w16_RealizePalette(hdc2);
    CHECK(n == 2u, "the second palette changes 2 physical entries (%u)", (unsigned)n);
    CHECK(w16_color_phys(w16_dc(hdc2), PALETTEINDEX(0u)) == 10u &&
              w16_color_phys(w16_dc(hdc2), PALETTEINDEX(1u)) == white &&
              w16_color_phys(w16_dc(hdc2), PALETTEINDEX(2u)) == 11u,
          "reserved entry to the first free entry, static colour to its static entry, new "
          "colour to the next free entry");
    CHECK(sys_rgb(10u) == 0x1E140Au && sys_rgb(11u) == 0x211611u && sys_rgb(12u) == god_rgb(2u),
          "physical 10 and 11 hold the second palette's colours; 12 is unchanged");
    /* the first palette is no longer realized: its entries match by RGB */
    CHECK(w16_color_phys(w16_dc(hdc), PALETTEINDEX(0u)) == expect_static(god_rgb(0u)) &&
              w16_color_phys(w16_dc(hdc), PALETTEINDEX(100u)) == expect_static(god_rgb(100u)),
          "an unrealized palette matches its entries' RGB against the static colours");
    /* AnimatePalette leaves entries without PC_RESERVED alone */
    palentry(pe, 0u, 0x010101u, PC_RESERVED);
    w16_AnimatePalette(hpal2, 1u, 1u, fp_add(pe, 4u));
    CHECK(sys_rgb(white) == wrgb && w16_RealizePalette(hdc2) == 0u,
          "AnimatePalette ignores an entry without PC_RESERVED");
    CHECK(w16_DeleteObject(hpal) == 0, "DeleteObject of a selected palette fails");
    (void)w16_SelectPalette(hdc, w16_GetStockObject(W16_DEFAULT_PALETTE), 0);
    (void)w16_SelectPalette(hdc2, w16_GetStockObject(W16_DEFAULT_PALETTE), 0);
    CHECK(w16_DeleteObject(hpal) == 1 && w16_DeleteObject(hpal2) == 1 &&
              w16_DeleteDC(hdc) == 1 && w16_DeleteDC(hdc2) == 1,
          "palettes and DCs delete after deselection");
}

/* ---- device contexts ---------------------------------------------------------------------------- */

static void test_dc(void)
{
    static const int16_t caps[][2] = {
        { 8, 640 },   /* HORZRES */
        { 10, 480 },  /* VERTRES */
        { 12, 8 },    /* BITSPIXEL */
        { 14, 1 },    /* PLANES */
        { 24, 20 },   /* NUMCOLORS */
        { 88, 96 },   /* LOGPIXELSX */
        { 90, 96 },   /* LOGPIXELSY */
        { 104, 256 }, /* SIZEPALETTE */
        { 106, 20 },  /* NUMRESERVED */
    };
    uint16_t hdc;
    uint16_t hs;
    uint32_t i;
    uint32_t bad = 0;
    fresh();
    hdc = w16_CreateCompatibleDC(0u);
    CHECK(hdc != 0u && w16_CreateCompatibleDC(0x1234u) == 0u,
          "CreateCompatibleDC of the screen; of an invalid DC fails");
    CHECK(w16_GetTextColor(hdc) == 0u && w16_GetBkColor(hdc) == 0x00FFFFFFu &&
              w16_GetBkMode(hdc) == 2,
          "defaults: black text, white OPAQUE background");
    CHECK(w16_SetTextColor(hdc, 0x123456u) == 0u && w16_GetTextColor(hdc) == 0x123456u,
          "SetTextColor returns the old colour");
    CHECK(w16_SetBkColor(hdc, 0x00FF00u) == 0x00FFFFFFu && w16_GetBkColor(hdc) == 0x00FF00u,
          "SetBkColor returns the old colour");
    CHECK(w16_SetBkMode(hdc, 1) == 2 && w16_GetBkMode(hdc) == 1, "SetBkMode returns OPAQUE");
    CHECK(w16_SetTextAlign(hdc, 0x0018u) == 0u && w16_SetTextAlign(hdc, 0u) == 0x0018u,
          "SetTextAlign returns the old flags (TA_LEFT|TA_TOP first)");
    CHECK(w16_SetPolyFillMode(hdc, 2) == 1 && w16_SetPolyFillMode(hdc, 1) == 2,
          "SetPolyFillMode returns the old mode (ALTERNATE first)");
    CHECK(w16_MoveTo(hdc, 5, -3) == 0u && w16_MoveTo(hdc, 0, 0) == 0xFFFD0005u,
          "MoveTo returns the old position as MAKELONG(x, y)");
    /* the default bitmap: 1x1 monochrome, zero-filled */
    CHECK(w16_GetPixel(hdc, 0, 0) == 0u && w16_GetPixel(hdc, 1, 0) == CLR_INVALID &&
              w16_GetPixel(hdc, 0, -1) == CLR_INVALID,
          "a new memory DC holds a black 1x1 monochrome bitmap");
    /* monochrome SetPixel: the luminance of the matched static colour decides */
    {
        uint32_t lt = expect_mono(sys_rgb(expect_static(0x00C0C0C0u))) ? 0x00FFFFFFu : 0u;
        uint32_t dk = expect_mono(sys_rgb(expect_static(0x00404040u))) ? 0x00FFFFFFu : 0u;
        CHECK(lt == 0x00FFFFFFu && dk == 0u && w16_SetPixel(hdc, 0, 0, 0x00C0C0C0u) == lt &&
                  w16_GetPixel(hdc, 0, 0) == lt && w16_SetPixel(hdc, 0, 0, 0x00404040u) == dk &&
                  w16_GetPixel(hdc, 0, 0) == dk,
              "monochrome SetPixel: light grey becomes white, dark grey black");
    }
    for (i = 0; i < sizeof caps / sizeof caps[0]; i++) {
        if (w16_GetDeviceCaps(hdc, caps[i][0]) != caps[i][1]) {
            bad++;
        }
    }
    CHECK(bad == 0u && (w16_GetDeviceCaps(hdc, 38) & 0x0100) != 0 &&
              w16_GetDeviceCaps(hdc, 200) == 0 && w16_GetDeviceCaps(0x1234u, 12) == 0,
          "device caps of prompt 5.5 (%u wrong), RC_PALETTE, unlisted 0, invalid DC 0",
          (unsigned)bad);
    hs = w16_GetDC(0u);
    bad = 0;
    for (i = 0; i < sizeof caps / sizeof caps[0]; i++) {
        if (w16_GetDeviceCaps(hs, caps[i][0]) != caps[i][1]) {
            bad++;
        }
    }
    CHECK(hs != 0u && bad == 0u, "the screen DC has the same table (%u wrong)", (unsigned)bad);
    CHECK(w16_DeleteDC(hs) == 0 && w16_ReleaseDC(0u, hs) == 1 && w16_ReleaseDC(0u, hs) == 0,
          "a screen DC is released, not deleted, and only once");
    CHECK(w16_ReleaseDC(0u, hdc) == 0 && w16_DeleteDC(hdc) == 1 && w16_DeleteDC(hdc) == 0,
          "a memory DC is deleted, not released, and only once");
}

/* ---- bitmaps ------------------------------------------------------------------------------------ */

static void test_bitmaps(void)
{
    static const uint8_t in8[8] = { 1, 2, 3, 9, 4, 5, 6, 9 };
    static const uint8_t out8[8] = { 1, 2, 3, 0, 4, 5, 6, 0 };
    static const uint8_t in1[4] = { 0xA5, 0xFF, 0x01, 0x7F };
    static const uint8_t out1[4] = { 0xA5, 0xC0, 0x01, 0x40 };
    vptr_t p = BUF(0x100u);
    vptr_t q = BUF(0x200u);
    uint8_t got[16];
    uint16_t b8;
    uint16_t b1;
    uint16_t hdc1;
    uint16_t hdc2;
    uint16_t old;
    uint16_t stock;
    uint32_t i;
    int ok;
    fresh();
    CHECK(w16_CreateBitmap(4, 3, 4u, 1u, 0u) == 0u && w16_CreateBitmap(4, 3, 1u, 4u, 0u) == 0u &&
              w16_CreateBitmap(4, 3, 1u, 24u, 0u) == 0u,
          "depths other than 1 and 8 are refused");
    CHECK(w16_CreateBitmap(0, 3, 1u, 8u, 0u) == 0u && w16_CreateBitmap(3, -1, 1u, 8u, 0u) == 0u,
          "sizes below 1 are refused");
    b8 = w16_CreateBitmap(3, 2, 1u, 8u, 0u);
    mem_fill(q, 0xEEu, 16u);
    CHECK(b8 != 0u && w16_GetBitmapBits(b8, 100, q) == 8, "a 3x2 8-bit bitmap has 4-byte rows");
    mem_read_bytes(q, got, 9u);
    ok = 1;
    for (i = 0; i < 8u; i++) {
        ok &= got[i] == 0u;
    }
    CHECK(ok && got[8] == 0xEEu, "a bitmap created without bits is zero-filled");
    mem_write_bytes(p, in8, 8u);
    CHECK(w16_SetBitmapBits(b8, 8u, p) == 8 && w16_SetBitmapBits(b8, 100u, p) == 8,
          "SetBitmapBits copies at most the bitmap's size");
    mem_fill(q, 0xEEu, 16u);
    CHECK(w16_GetBitmapBits(b8, 100, q) == 8, "GetBitmapBits returns the bitmap's size");
    mem_read_bytes(q, got, 8u);
    CHECK(memcmp(got, out8, 8u) == 0, "8-bit rows round trip; padding reads back as 0");
    mem_fill(q, 0xEEu, 16u);
    CHECK(w16_GetBitmapBits(b8, 5, q) == 5 && mem_rd8(fp_add(q, 4u)) == 4u &&
              mem_rd8(fp_add(q, 5u)) == 0xEEu,
          "a partial GetBitmapBits copies only the requested bytes");
    CHECK(w16_GetBitmapBits(b8, 0, q) == 0 && w16_SetBitmapBits(0x1234u, 8u, p) == 0,
          "an empty buffer or an invalid bitmap copies nothing");
    mem_write_bytes(p, in1, 4u);
    b1 = w16_CreateBitmap(10, 2, 1u, 1u, p);
    mem_fill(q, 0xEEu, 16u);
    CHECK(b1 != 0u && w16_GetBitmapBits(b1, 100, q) == 4, "a 10x2 monochrome bitmap: 2-byte rows");
    mem_read_bytes(q, got, 4u);
    CHECK(memcmp(got, out1, 4u) == 0 && bits_of(b1)[0] == 1u && bits_of(b1)[1] == 0u &&
              bits_of(b1)[9] == 1u && bits_of(b1)[17] == 1u && bits_of(b1)[18] == 0u &&
              bits_of(b1)[19] == 1u,
          "monochrome bits are most significant bit first; padding bits read back as 0");
    CHECK(w16_SetBitmapDimension(b1, 120, 45) == 0u && w16_GetBitmapDimension(b1) == 0x002D0078u,
          "SetBitmapDimension stores the size and returns the old one");

    hdc1 = w16_CreateCompatibleDC(0u);
    hdc2 = w16_CreateCompatibleDC(0u);
    old = w16_SelectObject(hdc1, b8);
    CHECK(old != 0u && old != b8 && w16_obj_kind(old, GO_BITMAP) != NULL,
          "SelectObject returns the DC's own bitmap");
    CHECK(w16_SelectObject(hdc2, b8) == 0u, "a bitmap selected into one DC cannot go into another");
    CHECK(w16_DeleteObject(b8) == 0, "DeleteObject of a selected bitmap fails");
    CHECK(w16_SelectObject(hdc1, old) == b8 && w16_DeleteObject(b8) == 1,
          "after deselection the bitmap deletes");
    CHECK(w16_DeleteObject(b8) == 0 && w16_DeleteObject(0x1234u) == 0,
          "DeleteObject of a deleted or invalid handle fails");
    stock = w16_GetStockObject(W16_GRAY_BRUSH);
    CHECK(stock != 0u && w16_DeleteObject(stock) == 1 &&
              w16_GetStockObject(W16_GRAY_BRUSH) == stock && w16_obj(stock) != NULL,
          "DeleteObject of a stock object returns TRUE and keeps it");
    CHECK(w16_GetStockObject(9) == 0u && w16_GetStockObject(-1) == 0u &&
              w16_GetStockObject(17) == 0u,
          "GetStockObject of an undefined index returns 0");
    CHECK(w16_DeleteObject(b1) == 1 && w16_DeleteDC(hdc1) == 1 && w16_DeleteDC(hdc2) == 1,
          "cleanup");
}

/* ---- drawing ------------------------------------------------------------------------------------- */

/* a memory DC with a new w x h bitmap of the given depth, all pixels `fill` */
static uint16_t surface(int w, int h, uint16_t bpp, uint8_t fill, uint16_t *hbm)
{
    uint16_t hdc = w16_CreateCompatibleDC(0u);
    *hbm = w16_CreateBitmap((int16_t)w, (int16_t)h, 1u, bpp, 0u);
    (void)w16_SelectObject(hdc, *hbm);
    memset(bits_of(*hbm), fill, (size_t)w * (size_t)h);
    return hdc;
}

static void test_drawing(void)
{
    static const uint8_t s4[4] = { 0x0F, 0xF0, 0x3C, 0xFF };
    static const uint8_t d4[4] = { 0x55, 0x55, 0xAA, 0x00 };
    uint16_t bm;
    uint16_t bs;
    uint16_t bd;
    uint16_t hdc;
    uint16_t hs;
    uint16_t hd;
    uint16_t br;
    uint16_t br2;
    uint16_t pen;
    uint16_t pat;
    uint16_t patbm;
    uint8_t red;
    uint8_t c;
    uint8_t c2;
    uint8_t t;
    uint8_t k;
    uint8_t *px;
    int x;
    int y;
    int i;
    uint32_t bad;
    vptr_t pts = BUF(0x300u);
    fresh();
    hdc = surface(8, 8, 8u, 0u, &bm);
    px = bits_of(bm);
    red = expect_static(0x000000FFu);
    CHECK(w16_SetPixel(hdc, 1, 1, 0x000000FFu) == w16_phys_rgb(red) && px[9] == red &&
              w16_GetPixel(hdc, 1, 1) == w16_phys_rgb(red),
          "SetPixel stores the matched index and returns its RGB");
    CHECK(w16_SetPixel(hdc, 8, 0, 0u) == CLR_INVALID && w16_SetPixel(hdc, 0, -1, 0u) == CLR_INVALID &&
              w16_GetPixel(hdc, -1, 0) == CLR_INVALID && w16_GetPixel(hdc, 0, 8) == CLR_INVALID,
          "SetPixel and GetPixel outside the surface give CLR_INVALID");

    /* FillRect and FrameRect exclude the right and bottom edges */
    c = expect_static(sys_rgb(9u));
    c2 = expect_static(sys_rgb(1u));
    br = w16_CreateSolidBrush(sys_rgb(9u));
    br2 = w16_CreateSolidBrush(sys_rgb(1u));
    memset(px, 0, 64u);
    CHECK(w16_FillRect(hdc, rect_at(0x10u, 1, 2, 4, 5), br) != 0, "FillRect");
    bad = 0;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            uint8_t want = (uint8_t)((x >= 1 && x < 4 && y >= 2 && y < 5) ? c : 0u);
            if (px[y * 8 + x] != want) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "FillRect (1,2,4,5) paints x 1..3, y 2..4 only (%u pixels wrong)",
          (unsigned)bad);
    memset(px, 0, 64u);
    (void)w16_FrameRect(hdc, rect_at(0x10u, 0, 0, 5, 4), br2);
    bad = 0;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            int in = x < 5 && y < 4 && (x == 0 || x == 4 || y == 0 || y == 3);
            if (px[y * 8 + x] != (uint8_t)(in ? c2 : 0u)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "FrameRect (0,0,5,4) paints a 1-pixel frame inside (%u pixels wrong)",
          (unsigned)bad);
    memset(px, 7, 64u);
    (void)w16_FillRect(hdc, rect_at(0x10u, 0, 0, 8, 8), w16_GetStockObject(W16_NULL_BRUSH));
    bad = 0;
    for (i = 0; i < 64; i++) {
        if (px[i] != 7u) {
            bad++;
        }
    }
    CHECK(bad == 0u, "NULL_BRUSH paints nothing");

    /* a monochrome pattern brush: 0 -> text colour, 1 -> background colour, from the origin */
    {
        uint8_t prow[16];
        vptr_t pb = BUF(0x40u);
        for (y = 0; y < 8; y++) {
            prow[2 * y] = (uint8_t)((y & 1) ? 0x55u : 0xAAu);   /* bit (x, y) = (x + y + 1) & 1 */
            prow[2 * y + 1] = 0u;
        }
        mem_write_bytes(pb, prow, 16u);
        patbm = w16_CreateBitmap(8, 8, 1u, 1u, pb);
        pat = w16_CreatePatternBrush(patbm);
        CHECK(pat != 0u && w16_DeleteObject(patbm) == 1,
              "CreatePatternBrush copies the pattern, so the bitmap may be deleted");
        t = expect_static(sys_rgb(4u));
        k = expect_static(sys_rgb(2u));
        (void)w16_SetTextColor(hdc, sys_rgb(4u));
        (void)w16_SetBkColor(hdc, sys_rgb(2u));
        memset(px, 0, 64u);
        (void)w16_FillRect(hdc, rect_at(0x10u, 2, 3, 6, 7), pat);
        bad = 0;
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                uint8_t want = 0u;
                if (x >= 2 && x < 6 && y >= 3 && y < 7) {
                    want = ((x + y + 1) & 1) ? k : t;
                }
                if (px[y * 8 + x] != want) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0u, "pattern brush aligned to the logical origin (%u pixels wrong)",
              (unsigned)bad);
        (void)w16_SetTextColor(hdc, 0u);
        (void)w16_SetBkColor(hdc, 0x00FFFFFFu);
    }

    /* BitBlt on physical indices */
    hs = surface(4, 1, 8u, 0u, &bs);
    hd = surface(4, 1, 8u, 0u, &bd);
    memcpy(bits_of(bs), s4, 4u);
    memcpy(bits_of(bd), d4, 4u);
    CHECK(w16_BitBlt(hd, 0, 0, 4, 1, hs, 0, 0, SRCCOPY) != 0 && memcmp(bits_of(bd), s4, 4u) == 0,
          "SRCCOPY");
    memcpy(bits_of(bd), d4, 4u);
    (void)w16_BitBlt(hd, 0, 0, 4, 1, hs, 0, 0, SRCAND);
    CHECK(bits_of(bd)[0] == (0x55u & 0x0Fu) && bits_of(bd)[1] == (0x55u & 0xF0u) &&
              bits_of(bd)[2] == (0xAAu & 0x3Cu) && bits_of(bd)[3] == 0u,
          "SRCAND is a bitwise AND of indices");
    memcpy(bits_of(bd), d4, 4u);
    (void)w16_BitBlt(hd, 0, 0, 4, 1, hs, 0, 0, SRCINVERT);
    CHECK(bits_of(bd)[0] == (0x55u ^ 0x0Fu) && bits_of(bd)[1] == (0x55u ^ 0xF0u) &&
              bits_of(bd)[2] == (0xAAu ^ 0x3Cu) && bits_of(bd)[3] == 0xFFu,
          "SRCINVERT is a bitwise XOR of indices");
    memcpy(bits_of(bd), d4, 4u);
    CHECK(w16_BitBlt(hd, 0, 0, 4, 1, hs, 0, 0, SRCPAINT) == 0 && memcmp(bits_of(bd), d4, 4u) == 0,
          "an unsupported ROP draws nothing and returns FALSE");
    memcpy(bits_of(bd), d4, 4u);
    (void)w16_BitBlt(hd, 0, 0, 4, 1, hs, 2, 0, SRCCOPY);
    CHECK(bits_of(bd)[0] == 0x3Cu && bits_of(bd)[1] == 0xFFu && bits_of(bd)[2] == 0xAAu &&
              bits_of(bd)[3] == 0x00u,
          "destination pixels whose source lies outside the source stay unchanged");
    /* overlapping blit on one surface copies the original pixels */
    memset(px, 0, 64u);
    for (i = 0; i < 5; i++) {
        px[i] = (uint8_t)(i + 1);
    }
    (void)w16_BitBlt(hdc, 2, 0, 4, 1, hdc, 0, 0, SRCCOPY);
    CHECK(px[0] == 1u && px[1] == 2u && px[2] == 1u && px[3] == 2u && px[4] == 3u && px[5] == 4u &&
              px[6] == 0u,
          "an overlapping blit copies the original pixels");
    (void)w16_DeleteDC(hs);
    (void)w16_DeleteObject(bs);

    /* monochrome source to colour: 0 -> destination text colour, 1 -> its background colour */
    hs = surface(4, 1, 1u, 0u, &bs);
    bits_of(bs)[1] = 1u;
    bits_of(bs)[2] = 1u;
    t = expect_static(sys_rgb(1u));
    k = expect_static(sys_rgb(6u));
    (void)w16_SetTextColor(hd, sys_rgb(1u));
    (void)w16_SetBkColor(hd, sys_rgb(6u));
    (void)w16_BitBlt(hd, 0, 0, 4, 1, hs, 0, 0, SRCCOPY);
    CHECK(bits_of(bd)[0] == t && bits_of(bd)[1] == k && bits_of(bd)[2] == k && bits_of(bd)[3] == t,
          "monochrome to colour: 0 is the text colour, 1 the background colour");
    /* colour source to monochrome: the source background colour becomes 1, the rest 0 */
    bits_of(bd)[0] = k;
    bits_of(bd)[1] = t;
    bits_of(bd)[2] = k;
    bits_of(bd)[3] = 0x77u;
    (void)w16_BitBlt(hs, 0, 0, 4, 1, hd, 0, 0, SRCCOPY);
    CHECK(bits_of(bs)[0] == 1u && bits_of(bs)[1] == 0u && bits_of(bs)[2] == 1u &&
              bits_of(bs)[3] == 0u,
          "colour to monochrome: pixels equal to the source background colour become 1");
    (void)w16_DeleteDC(hs);
    (void)w16_DeleteObject(bs);
    (void)w16_DeleteDC(hd);
    (void)w16_DeleteObject(bd);

    /* lines omit their end point; LineTo moves the current position there */
    pen = w16_CreatePen(0, 1, sys_rgb(9u));
    (void)w16_SelectObject(hdc, pen);
    memset(px, 0, 64u);
    (void)w16_MoveTo(hdc, 0, 0);
    (void)w16_LineTo(hdc, 4, 0);
    CHECK(px[0] == c && px[3] == c && px[4] == 0u && w16_MoveTo(hdc, 0, 0) == 0x00000004u,
          "LineTo (0,0)-(4,0) paints x 0..3 and moves to (4,0)");
    memset(px, 0, 64u);
    (void)w16_LineTo(hdc, 3, 3);
    CHECK(px[0] == c && px[9] == c && px[18] == c && px[27] == 0u && px[1] == 0u && px[8] == 0u,
          "a diagonal line omits its end point");
    memset(px, 0, 64u);
    (void)w16_MoveTo(hdc, 7, 7);
    mem_wr16(pts, 0u);
    mem_wr16(fp_add(pts, 2u), 5u);
    mem_wr16(fp_add(pts, 4u), 3u);
    mem_wr16(fp_add(pts, 6u), 5u);
    (void)w16_Polyline(hdc, pts, 2);
    CHECK(px[40] == c && px[42] == c && px[43] == 0u && w16_MoveTo(hdc, 0, 0) == 0x00070007u,
          "Polyline paints from its own first point and keeps the current position");
    (void)w16_SelectObject(hdc, w16_GetStockObject(W16_BLACK_PEN));
    (void)w16_DeleteObject(pen);
    pen = w16_CreatePen(0, 2, sys_rgb(9u));
    (void)w16_SelectObject(hdc, pen);
    memset(px, 0, 64u);
    (void)w16_LineTo(hdc, 3, 0);
    bad = 0;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            int in = x < 4 && y < 2;
            if (px[y * 8 + x] != (uint8_t)(in ? c : 0u)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "a width-2 pen paints a 2x2 square at each line pixel (%u pixels wrong)",
          (unsigned)bad);

    /* Polygon: pixel centres inside the outline (top-left rule), no outline with NULL_PEN */
    (void)w16_SelectObject(hdc, w16_GetStockObject(W16_NULL_PEN));
    (void)w16_SelectObject(hdc, br);
    memset(px, 0, 64u);
    mem_wr16(pts, 1u);
    mem_wr16(fp_add(pts, 2u), 1u);
    mem_wr16(fp_add(pts, 4u), 4u);
    mem_wr16(fp_add(pts, 6u), 1u);
    mem_wr16(fp_add(pts, 8u), 4u);
    mem_wr16(fp_add(pts, 10u), 4u);
    mem_wr16(fp_add(pts, 12u), 1u);
    mem_wr16(fp_add(pts, 14u), 4u);
    (void)w16_Polygon(hdc, pts, 4);
    bad = 0;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            int in = x >= 1 && x < 4 && y >= 1 && y < 4;
            if (px[y * 8 + x] != (uint8_t)(in ? c : 0u)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "Polygon (1,1)-(4,4) fills the 9 pixels whose centres are inside (%u wrong)",
          (unsigned)bad);
    (void)w16_SelectObject(hdc, w16_GetStockObject(W16_BLACK_PEN));
    (void)w16_SelectObject(hdc, w16_GetStockObject(W16_WHITE_BRUSH));
    CHECK(w16_DeleteObject(pen) == 1 && w16_DeleteObject(br) == 1 && w16_DeleteObject(br2) == 1 &&
              w16_DeleteObject(pat) == 1,
          "deselected pens and brushes delete");
    (void)w16_DeleteDC(hdc);
    (void)w16_DeleteObject(bm);
}

/* MODERN-37: BitBlt SRCCOPY between two bitmaps of one depth (gdi_draw.c blt_copy_rows) against a pixel model:
 * rectangles partly outside either surface, negative origins and sizes, 8-bit and monochrome; DeleteObject and
 * DeleteDC (w16_dc_uses over the live DCs) refuse and accept as before */
static void test_blit_rows(void)
{
    int depth;
    for (depth = 0; depth < 2; depth++) {
        uint16_t bpp = depth == 0 ? 8u : 1u;
        uint16_t sb;
        uint16_t db;
        uint16_t hs = surface(23, 17, bpp, 0u, &sb);
        uint16_t hd = surface(29, 13, bpp, 0u, &db);
        uint8_t model[29 * 13];
        int it;
        int bad = 0;
        for (it = 0; it < 600; it++) {
            int dx = (int)rnd(50u) - 12;
            int dy = (int)rnd(36u) - 10;
            int w = (int)rnd(40u) - 4;
            int h = (int)rnd(30u) - 4;
            int sx = (int)rnd(46u) - 12;
            int sy = (int)rnd(36u) - 10;
            int x;
            int y;
            uint8_t *src = bits_of(sb);
            uint8_t *dst = bits_of(db);
            for (x = 0; x < 23 * 17; x++) {
                src[x] = (uint8_t)(depth == 0 ? (uint8_t)(x * 7 + it * 3 + 1) : (uint8_t)((x + it) % 3 == 0));
            }
            memcpy(model, dst, sizeof model);
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    int tx = dx + x;
                    int ty = dy + y;
                    int ux = sx + x;
                    int uy = sy + y;
                    if (tx >= 0 && ty >= 0 && tx < 29 && ty < 13 && ux >= 0 && uy >= 0 && ux < 23 && uy < 17) {
                        model[ty * 29 + tx] = src[uy * 23 + ux];
                    }
                }
            }
            CHECK(w16_BitBlt(hd, (int16_t)dx, (int16_t)dy, (int16_t)w, (int16_t)h, hs, (int16_t)sx, (int16_t)sy,
                             SRCCOPY) == 1,
                  "BitBlt SRCCOPY returns TRUE (%d bpp, try %d)", bpp, it);
            bad += memcmp(model, dst, sizeof model) != 0;
        }
        CHECK(bad == 0, "BitBlt SRCCOPY between two %d-bit bitmaps matches the pixel model (%d of 600 differ)", bpp,
              bad);
        CHECK(w16_DeleteObject(sb) == 0 && w16_DeleteObject(db) == 0, "selected bitmaps refuse DeleteObject");
        CHECK(w16_DeleteDC(hs) == 1 && w16_DeleteDC(hd) == 1, "the DCs delete");
        CHECK(w16_DeleteObject(sb) == 1 && w16_DeleteObject(db) == 1, "deselected by DeleteDC, the bitmaps delete");
    }
}

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    if (argc < 3) {
        fprintf(stderr, "usage: test_gdi <gamedata> <outdir>\n");
        return 2;
    }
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
    g_sel = vm_block_alloc(0x1000u, 0x40u, &h);
    test_regions();
    test_static_colours();
    test_palette_manager();
    test_dc();
    test_bitmaps();
    test_drawing();
    test_blit_rows();
    vm_shutdown();
    printf("test_gdi: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
