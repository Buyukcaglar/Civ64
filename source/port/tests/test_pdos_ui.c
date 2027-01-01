/*
 * test_pdos_ui.c - the DOS program's drawing helpers above the driver (present/dos/pdos_ui.c; design
 * docs/verify/ext-d1-draft-B.md 4.3, 15.1): clamp, outline, bevel, texture (the fill on a non-VGA
 * machine, the 32 x 16 tile in strips), panel, box (fill, the texture for colour 7, background, bevel,
 * outline), the ornamental border (both tile sets, the corner and side tiles) and the page 2 art.
 * Extension D7g: the menu box's header variant (R:1D05:0613..0758, DGROUP:2F9E): the title (DGROUP:2FA6, " report:"
 * for headers 0..2), the box widened to the title, the frame at (x - 42, y - 8) at least 61 high, the advisor
 * portrait from page 2 (headers 3..6) or the icon (0..2), the title in colour 15 at (x + 5, y - 4), its colour-11
 * rule, the help line under a header, the extent; the texts are synthetic (the registry's are compared at run
 * time).
 * OPT-GFX-PC98-05: the PC-98's menu routine (2243:0048, 03A2, 0914) on surfaces of k 2: the layout in PC-98 pixels,
 * the box's fill, bevel and outline in the play words, the lines, the bar and the confirmation, the header's frame,
 * title and rule, the extent, the row under a point, a page of the PC-98 driver keeping 4 bits.
 *
 * The art is a synthetic function of x and y (no DOS byte); the real SP299.PIC is compared only through
 * the asset store at run time.
 * Usage: test_pdos_ui <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_glyph.h"                /* extension D7g */
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_registry.h"             /* extension D7g */
#include "../present/dos/pdos_shapes.h"
#include "../present/dos/pdos_shapes98.h"             /* OPT-GFX-PC98-05 */
#include "../present/dos/pdos_ui.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static uint8_t g_art[PDOS_PAGE_BYTES];

static uint8_t art_at(int x, int y)
{
    return (uint8_t)(((x * 5 + y * 11) % 251) + 1);
}

static void make_art(void)
{
    int x, y;
    for (y = 0; y < PDOS_SCR_H; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            g_art[y * PDOS_SCR_W + x] = art_at(x, y);
        }
    }
}

static uint8_t px(const PdosMach *m, int page, int x, int y)
{
    return m->page[page].px[y * PDOS_SCR_W + x];
}

static unsigned count_nonzero(const PdosMach *m, int page)
{
    unsigned n = 0u, i;
    for (i = 0u; i < PDOS_PAGE_BYTES; i++) {
        n += m->page[page].px[i] != 0u;
    }
    return n;
}

static void test_clamp(void)
{
    CHECK(pdos_clamp16(5, 0, 16) == 5 && pdos_clamp16(-3, 0, 16) == 0 && pdos_clamp16(40, 0, 32) == 32 &&
              pdos_clamp16(16, 0, 16) == 16 && pdos_clamp16(0, 0, 16) == 0 && pdos_clamp16(-32768, -5, 5) == -5 &&
              pdos_clamp16(32767, -5, 5) == 5,
          "pdos_clamp16 limits a signed value to lo..hi");
}

static void test_outline_bevel(void)
{
    PdosMach m;
    int x, y, bad = 0;
    pdos_mach_init(&m);
    pdos_outline(&m.port[1], 10, 20, 30, 12, 9u);
    for (y = 18; y <= 34; y++) {
        for (x = 8; x <= 42; x++) {
            int on = (y == 20 || y == 32) && x >= 10 && x <= 40;
            on = on || ((x == 10 || x == 40) && y >= 20 && y <= 32);
            bad += (px(&m, 1, x, y) == 9u) != on;
        }
    }
    CHECK(bad == 0, "outline: four lines of the rectangle (x, y)..(x + w, y + h), inclusive (%d pixels differ)", bad);
    CHECK(count_nonzero(&m, 1) == 2u * 31u + 2u * 11u, "and nothing else (%u)", count_nonzero(&m, 1));

    pdos_mach_reset(&m);
    pdos_bevel(&m.port[1], 10, 20, 30, 12, 15u, 8u);
    CHECK(px(&m, 1, 10, 20) == 8u && px(&m, 1, 25, 20) == 8u && px(&m, 1, 40, 20) == 8u,
          "bevel: the top line is c2 (8)");
    CHECK(px(&m, 1, 25, 32) == 15u && px(&m, 1, 11, 32) == 15u, "the bottom line is c1 (15)");
    CHECK(px(&m, 1, 40, 25) == 8u && px(&m, 1, 40, 32) == 8u && px(&m, 1, 40, 21) == 8u,
          "the right line is c2 and covers the bottom right corner");
    CHECK(px(&m, 1, 10, 21) == 15u && px(&m, 1, 10, 32) == 15u && px(&m, 1, 10, 30) == 15u,
          "the left line is c1 from y + 1 and covers the bottom left corner");
    CHECK(count_nonzero(&m, 1) == 2u * 31u + 2u * 11u, "and the same 84 pixels are drawn (%u)", count_nonzero(&m, 1));
    pdos_mach_free(&m);
}

static void test_texture(void)
{
    PdosMach m;
    int i, j, bad = 0;
    pdos_mach_init(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 0u;
    pdos_texture(&m, &m.port[1], 10, 5, 70, 40);
    for (j = 0; j < 200; j++) {
        for (i = 0; i < 320; i++) {
            int in = i >= 10 && i < 80 && j >= 5 && j < 45;
            bad += px(&m, 1, i, j) != (in ? 7u : 0u);
        }
    }
    CHECK(bad == 0, "texture on a machine with vga 0 (DGROUP:D762) is a fill of colour 7 (%d)", bad);

    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    pdos_texture(&m, &m.port[1], 10, 5, 70, 40);
    for (j = 0; j < 200; j++) {
        for (i = 0; i < 320; i++) {
            int in = i >= 10 && i < 80 && j >= 5 && j < 45;
            uint8_t want = 0u;
            if (in) {
                want = art_at(288 + ((i - 10) % 32), 120 + ((j - 5) % 16));    /* strips of 32 x 16 from (288, 120) */
            }
            bad += px(&m, 1, i, j) != want;
        }
    }
    CHECK(bad == 0, "texture on VGA: the 32 x 16 tile at page 2 (288, 120), repeated per strip (%d)", bad);

    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    pdos_texture(&m, &m.port[1], 0, 0, 32, 16);
    CHECK(px(&m, 1, 31, 15) == art_at(319, 135) && px(&m, 1, 0, 0) == art_at(288, 120), "a rectangle of exactly one tile");
    pdos_texture(&m, &m.port[1], 100, 100, 0, 0);
    CHECK(px(&m, 1, 100, 100) == 0u, "an empty rectangle draws nothing");
    pdos_mach_free(&m);
}

static void test_panel_box(void)
{
    PdosMach m;
    int i, j, bad = 0;
    pdos_mach_init(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    pdos_panel(&m, &m.port[1], 20, 30, 64, 40);
    CHECK(px(&m, 1, 40, 40) == art_at(288 + 20, 120 + 10), "panel: the texture inside");
    CHECK(px(&m, 1, 20, 30) == 8u && px(&m, 1, 83, 30) == 8u && px(&m, 1, 84, 30) == 0u,
          "and the bevel (x, y, w - 1, h - 1, 15, 8): the top line is 8 from x to x + w - 1 (83)");
    CHECK(px(&m, 1, 30, 69) == 15u && px(&m, 1, 20, 69) == 15u && px(&m, 1, 83, 69) == 8u,
          "the bottom line is 15 at y + h - 1 (69), its right end covered by the right line");
    CHECK(px(&m, 1, 83, 50) == 8u && px(&m, 1, 20, 50) == 15u, "the right line is 8 at x + w - 1 (83), the left 15");

    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    m.box_texture = 0u;
    pdos_box(&m, &m.port[1], 50, 60, 40, 20, 5u);
    for (j = 60; j <= 82; j++) {
        for (i = 50; i <= 92; i++) {
            uint8_t want = 5u;                                         /* the fill, (x + 1, y + 1) w x h */
            if (i == 50 || i == 92 || j == 60 || j == 82) {
                want = 0u;                                             /* the black outline (x, y, w + 2, h + 2) */
            } else if (j == 61 || (i == 91 && j >= 61) || (i == 51 && j >= 62)) {
                want = 0xFFu;                                          /* bevel: checked below */
            } else if (j == 81 && i >= 51) {
                want = 0xFFu;
            }
            if (want != 0xFFu) {
                bad += px(&m, 1, i, j) != want;
            }
        }
    }
    CHECK(bad == 0, "box: the fill of colour 5 inside a black outline (%d)", bad);
    CHECK(m.port[1].bg == 5u, "box sets the port's background to c");
    CHECK(px(&m, 1, 70, 61) == 8u && px(&m, 1, 70, 81) == 15u && px(&m, 1, 91, 70) == 8u && px(&m, 1, 51, 70) == 15u,
          "and the bevel (x + 1, y + 1, w, h, 15, 8) between them");

    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    pdos_box(&m, &m.port[1], 50, 60, 40, 20, 7u);
    CHECK(px(&m, 1, 70, 70) == 7u, "colour 7 with box_texture 0 is the plain fill");
    m.box_texture = 1u;
    pdos_box(&m, &m.port[1], 50, 60, 40, 20, 7u);
    CHECK(px(&m, 1, 70, 70) == art_at(288 + ((70 - 51) % 32), 120 + ((70 - 61) % 16)),
          "colour 7 with box_texture set is the stone texture from (x + 1, y + 1)");
    pdos_mach_free(&m);
}

static void test_border(void)
{
    PdosMach m;
    PdosRand rng;
    int want_base[2] = {0xC0, 0xE0};
    int seed, found[2] = {0, 0};
    for (seed = 0; seed < 65536 && !(found[0] && found[1]); seed += 97) {
        PdosRand probe;
        int b;
        pdos_srand(&probe, (uint16_t)seed);
        b = pdos_random(&probe, 2);
        if (!found[b]) {
            int x, y, bad = 0, base = want_base[b];
            found[b] = 1;
            pdos_mach_init(&m);
            pdos_page2_art(&m, g_art);
            pdos_srand(&rng, (uint16_t)seed);
            pdos_border(&m, &m.port[1], &rng);
            for (y = 0; y < 8; y++) {
                for (x = 0; x < 8; x++) {
                    bad += px(&m, 1, x, y) != art_at(base + x, 120 + y);                       /* top left */
                    bad += px(&m, 1, 312 + x, y) != art_at(base + 8 + x, 120 + y);             /* top right */
                    bad += px(&m, 1, 312 + x, 192 + y) != art_at(base + 24 + x, 120 + y);      /* bottom right */
                    bad += px(&m, 1, x, 192 + y) != art_at(base + 16 + x, 120 + y);           /* bottom left */
                    bad += px(&m, 1, x, 8 * 5 + y) != art_at(base + 24 + x, 128 + y);         /* left side */
                    bad += px(&m, 1, 312 + x, 8 * 23 + y) != art_at(base + 8 + x, 128 + y);   /* right side */
                    bad += px(&m, 1, 8 * 38 + x, y) != art_at(base + x, 128 + y);             /* top side */
                    bad += px(&m, 1, 8 * 7 + x, 192 + y) != art_at(base + 16 + x, 128 + y);   /* bottom side */
                }
            }
            CHECK(bad == 0, "border with random(2) = %d: tile set at x %d, corners and sides (%d pixels differ)", b, base,
                  bad);
            bad = 0;
            for (y = 8; y < 192; y++) {
                for (x = 8; x < 312; x++) {
                    bad += px(&m, 1, x, y) != 0u;
                }
            }
            CHECK(bad == 0, "and the inside of the screen is untouched (%d)", bad);
            CHECK(count_nonzero(&m, 1) == 64000u - 304u * 184u, "exactly the frame is drawn (%u pixels)", count_nonzero(&m, 1));
            pdos_mach_free(&m);
        }
    }
    CHECK(found[0] && found[1], "both tile sets are reachable through random(2)");
}

static void test_page2(const char *dosdir)
{
    PdosMach m;
    int x, y, bad = 0, outside = 0;
    pdos_mach_init(&m);
    pdos_page2_art(&m, g_art);
    for (y = 0; y < PDOS_SCR_H; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            int in = x >= PDOS_PAGE2_ART_X && x < PDOS_PAGE2_ART_X + PDOS_PAGE2_ART_W && y >= PDOS_PAGE2_ART_Y &&
                     y < PDOS_PAGE2_ART_Y + PDOS_PAGE2_ART_H;
            if (in) {
                bad += px(&m, 2, x, y) != art_at(x, y);
            } else {
                outside += px(&m, 2, x, y) != 0u;
            }
        }
    }
    CHECK(bad == 0 && outside == 0, "page 2 holds the rectangle (160, 50, 160 x 150) of the art and nothing else "
                                    "(%d wrong, %d outside)", bad, outside);
    CHECK(count_nonzero(&m, 0) == 0u && count_nonzero(&m, 1) == 0u && count_nonzero(&m, 3) == 0u,
          "no other page is touched");
    pdos_assets_close();
    CHECK(pdos_page2_from_store(&m) == 0, "a closed asset store loads nothing");
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
    } else {
        const PdosPic *pic = pdos_pic(PDOS_F_SP299_PIC);
        pdos_mach_reset(&m);
        CHECK(pdos_page2_from_store(&m) == 1 && pic != NULL && pic->px != NULL, "SP299.PIC loads from the store");
        bad = 0;
        for (y = 0; pic != NULL && y < PDOS_SCR_H; y++) {
            for (x = 0; x < PDOS_SCR_W; x++) {
                int in = x >= PDOS_PAGE2_ART_X && y >= PDOS_PAGE2_ART_Y && y < PDOS_PAGE2_ART_Y + PDOS_PAGE2_ART_H;
                bad += px(&m, 2, x, y) != (in ? pic->px[y * PDOS_SCR_W + x] : 0u);
            }
        }
        CHECK(bad == 0, "and page 2 equals its rectangle (%d pixels differ)", bad);
        pdos_assets_close();
    }
    pdos_mach_free(&m);
}

/* ---- extension D7g: the header variant (R:1D05:0613..0758) ---------------------------------------------------- */
static int count_c(const PdosMach *m, int page, int l, int t, int r, int b, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            if (x >= 0 && y >= 0 && x < PDOS_SCR_W && y < PDOS_SCR_H) {
                n += px(m, page, x, y) == c;
            }
        }
    }
    return n;
}

static void test_header(const char *dosdir)
{
    static const uint8_t c0[] = "Zero";
    static const uint8_t c1[] = "One";
    static const uint8_t c2[] = "Two";
    static const uint8_t c3[] = "Three";
    static const uint8_t c4[] = "Four";
    static const uint8_t c5[] = "Five";
    static const uint8_t c6[] = "A rather long synthetic title";
    static const uint8_t suffix[] = " rpt:";
    static const uint8_t *const caps[PDOS_MENUBOX_HEADERS] = {c0, c1, c2, c3, c4, c5, c6};
    static const uint8_t l0[] = "Pick:";
    static const uint8_t l1[] = " Aa";
    static const uint8_t l2[] = " Bb";
    static const uint8_t help[] = "(HELP)";
    const uint8_t *lines[9];
    uint8_t t[PDOS_MENUBOX_TITLE];
    PdosMach m;
    PdosPort *p;
    PdosMenuBox b0;
    PdosMenuBox b;
    int16_t el, et, er, eb;
    int16_t fh;
    int tw;
    int i;
    int bad;
    const int x = 80;
    const int y = 64;
    for (i = 0; i < 9; i++) {
        lines[i] = i == 0 ? l0 : (i & 1) ? l1 : l2;
    }
    pdos_menubox_set_header_texts(caps, suffix);
    CHECK(pdos_menubox_header_title(1, t, sizeof t) == 8 && strcmp((const char *)t, "One rpt:") == 0 &&
              pdos_menubox_header_title(6, t, sizeof t) == (int)strlen((const char *)c6) &&
              strcmp((const char *)t, (const char *)c6) == 0 &&
              pdos_menubox_header_title(7, t, sizeof t) == -1 && t[0] == 0u &&
              pdos_menubox_header_title(-1, t, sizeof t) == -1 && pdos_menubox_header_title(3, t, 4) == 3 &&
              strcmp((const char *)t, "Thr") == 0,
          "the title: DGROUP:2FA6[n], \" report:\" after headers 0..2 (R:1D05:0613..063D), cut at the buffer; none "
          "outside 0..6");
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        pdos_menubox_set_header_texts(NULL, NULL);
        return;
    }
    pdos_mach_init(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    m.box_texture = 0u;                                /* colour 7: the plain fill (DGROUP:2F98 0) */
    p = &m.port[1];
    p->font = 1u;
    /* the layout: the box widened to the title, the input kept, nothing for a frameless box or no header */
    memset(&b0, 0, sizeof b0);
    memset(&b, 0, sizeof b);
    b.header = PDOS_MENUBOX_HEADER(6);
    (void)pdos_menubox_layout(&b0, &m, p, lines, 3, (int16_t)x, (int16_t)y);
    (void)pdos_menubox_layout(&b, &m, p, lines, 3, (int16_t)x, (int16_t)y);
    tw = pdos_text_width(p, c6);
    CHECK(b.header == PDOS_MENUBOX_HEADER(6) && pdos_menubox_has_header(&b) && b.title_w == tw &&
              b0.right < x + tw + 8 && b.right == x + tw + 8 && b.bottom == b0.bottom && b0.title_w == 0 &&
              !pdos_menubox_has_header(&b0),
          "a header box is widened to its title, right = x + width + 8 (R:1D05:0644..065D: %d -> %d); the header "
          "is kept", b0.right, b.right);
    pdos_menubox_extent(&b, &el, &et, &er, &eb);
    fh = pdos_clamp16((int16_t)(b.bottom - b.y + 8), 61, 999);
    CHECK(el == x - 42 && et == y - 8 && er == b.right + 3 && eb == y - 8 + 61 + 3 && fh == 61,
          "its extent: (x - 42, y - 8) .. (right + 3, y - 8 + 61 + 3): the frame at least 61 high (R:1D05:0667..0699)");
    pdos_menubox_extent(&b0, &el, &et, &er, &eb);
    CHECK(el == x && et == y && er == b0.right + 3 && eb == b0.bottom + 3, "a box without a header: its own extent");
    {
        PdosMenuBox bo;
        memset(&bo, 0, sizeof bo);
        bo.header = PDOS_MENUBOX_HEADER(6);
        (void)pdos_menubox_layout(&bo, &m, p, lines, 3, (int16_t)x, (int16_t)(y + 1));
        CHECK(!pdos_menubox_has_header(&bo) && bo.title_w == 0 && bo.header == PDOS_MENUBOX_HEADER(6),
              "an odd y (frameless, R:1D05:05E4 -> 075B): no header");
    }
    /* the drawing: frame, portrait, title, rule */
    pdos_menubox_draw(&m, p, &b, lines);
    CHECK(px(&m, 1, x - 42, y - 8) == 0u && px(&m, 1, b.right + 2, y - 8) == 0u && px(&m, 1, x - 42, y + 55) == 0u &&
              px(&m, 1, b.right + 2, y + 55) == 0u && px(&m, 1, b.right - 3, y + 50) == 7u,
          "the header frame: the outline from (x - 42, y - 8) to (right + 2, y - 8 + 61 + 2), the fill 7 inside");
    bad = 0;
    for (i = 0; i < 40 * 60; i++) {
        bad += px(&m, 1, x - 40 + i % 40, y - 6 + i / 40) != art_at(280 + i % 40, 140 + i / 40);
    }
    CHECK(bad == 0, "header 6: the portrait from page 2 (40 * 6 + 40, 140), 40 x 60, at (x - 40, y - 6) "
                    "(R:1D05:06D2..070D; %d pixels differ)", bad);
    CHECK(count_c(&m, 1, x + 5, y - 4, x + 5 + tw, y + 3, 15u) > 0,
          "the title in colour 15 at (x + 5, y - 4) (R:1D05:0715..072B)");
    CHECK(px(&m, 1, x + 5 + tw, y + 3) == 11u && px(&m, 1, x + 4 + tw, y + 3) == 11u &&
              px(&m, 1, x + 6 + tw, y + 3) == 7u,
          "its rule in colour 11 at y + 3, from x + 5 to x + 5 + the width (R:1D05:0733..0753)");
    pdos_mach_reset(&m);
    m.vga = 1u;
    m.box_texture = 0u;
    p->font = 1u;                                      /* the reset's port font is 0 */
    pdos_menubox_draw(&m, p, &b0, lines);
    CHECK(count_c(&m, 1, x + 5, y - 4, x + 5 + tw, y, 15u) == 0 && count_c(&m, 1, x - 42, y - 8, x, y, 0u) == 42 * 8,
          "without a header nothing is drawn above or left of the box");
    /* a taller box: the portrait lower by h - 53 (R:1D05:069F..06A2, 06E3) */
    memset(&b, 0, sizeof b);
    b.header = PDOS_MENUBOX_HEADER(3);
    (void)pdos_menubox_layout(&b, &m, p, lines, 9, (int16_t)x, (int16_t)y);
    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    m.box_texture = 0u;
    p->font = 1u;                                      /* the reset's port font is 0 */
    pdos_menubox_draw(&m, p, &b, lines);
    {
        int16_t dy = (int16_t)(b.bottom - b.y - 0x34 - 1);
        pdos_menubox_extent(&b, &el, &et, &er, &eb);
        CHECK(dy > 0 && px(&m, 1, x - 40, y - 6 + dy) == art_at(160, 140) &&
                  px(&m, 1, x - 1, y - 6 + dy + 59) == art_at(199, 199) && eb == b.bottom + 3 &&
                  b.bottom - b.y + 8 > 61,
              "header 3, %d lines: the portrait from (160, 140) at (x - 40, y - 6 + h - 53); the extent is the box's "
              "own bottom", b.nlines);
    }
    /* headers 0..2: the icon DGROUP:DF62[n] (G#32) at (x - 40, y - 5) */
    memset(&b, 0, sizeof b);
    b.header = PDOS_MENUBOX_HEADER(1);
    (void)pdos_menubox_layout(&b, &m, p, lines, 3, (int16_t)x, (int16_t)y);
    pdos_mach_reset(&m);
    m.vga = 1u;
    m.box_texture = 0u;
    p->font = 1u;                                      /* the reset's port font is 0 */
    pdos_menubox_draw(&m, p, &b, lines);
    CHECK(pdos_shape(PDOS_SH_REPORT, 1) != NULL &&
              40 * 34 - count_c(&m, 1, x - 40, y - 5, x, y + 29, 7u) > 0 &&
              count_c(&m, 1, x + 5, y - 4, x + 5 + b.title_w, y + 3, 15u) > 0,
          "header 1: the icon (DF62[1], the store's) at (x - 40, y - 5) and its title \"One rpt:\"");
    /* the help line under a header (D7f's line after the header, R:1D05:075B) */
    memset(&b, 0, sizeof b);
    b.header = PDOS_MENUBOX_HEADER(6);
    b.help = 1u;
    (void)pdos_menubox_layout(&b, &m, p, lines, 3, (int16_t)x, (int16_t)y);
    pdos_menubox_set_help_text(help);
    pdos_mach_reset(&m);
    pdos_page2_art(&m, g_art);
    m.vga = 1u;
    m.box_texture = 0u;
    p->font = 1u;                                      /* the reset's port font is 0 */
    pdos_menubox_draw(&m, p, &b, lines);
    CHECK(b.bottom == b0.bottom + 2 && count_c(&m, 1, b.right - 0x4A, b.bottom - 4, b.right, b.bottom + 4, 10u) > 0 &&
              p->font == 1u,
          "with the help flag: the help line in colour 10 at (right - 74, bottom - 4) under the header");
    pdos_menubox_set_help_text(NULL);
    /* the registry's titles (DGROUP:2FA6, 2FB4) */
    pdos_menubox_set_header_texts(NULL, NULL);
    {
        uint32_t lc = 0u;
        uint32_t ls = 0u;
        const uint8_t *cap = pdos_table_str(PDOS_T_REPORT_CAPTIONS, 0u, &lc);
        const uint8_t *suf = pdos_table_str(PDOS_T_REPORT_SUFFIX, 0u, &ls);
        int n0 = pdos_menubox_header_title(0, t, sizeof t);
        int ok = cap != NULL && suf != NULL && n0 == (int)(lc + ls) && memcmp(t, cap, lc) == 0 &&
                 memcmp(t + lc, suf, ls) == 0;
        cap = pdos_table_str(PDOS_T_REPORT_CAPTIONS, 6u, &lc);
        ok = ok && cap != NULL && pdos_menubox_header_title(6, t, sizeof t) == (int)lc && memcmp(t, cap, lc) == 0;
        CHECK(ok, "the registry's titles: caption 0 with the suffix, caption 6 alone (%d bytes)", n0);
    }
    pdos_mach_free(&m);
    pdos_assets_close();
}
/* ---- end of extension D7g ---- */

/* OPT-GFX-PC98-05: a surface of k 2 (not a page): the colours as drawn */
static uint8_t s98(const PdosSurf *s, int x, int y)
{
    return x >= 0 && y >= 0 && x < s->w && y < s->h ? s->px[(size_t)y * (size_t)s->stride + (size_t)x] : 0u;
}

static int count98(const PdosSurf *s, int l, int t, int r, int b, uint8_t c)
{
    int n = 0;
    int x;
    int y;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            n += s98(s, x, y) == c;
        }
    }
    return n;
}

static void test_p98(const char *dosdir)
{
    static const uint8_t l0[] = "Pick one:";
    static const uint8_t l1[] = " Alpha";
    static const uint8_t l2[] = " Beta gamma";
    static const uint8_t l3[] = " Delta";
    static const uint8_t c3[] = "Defense";
    static const uint8_t *const caps[PDOS_MENUBOX_HEADERS] = {c3, c3, c3, c3, c3, c3, c3};
    const uint8_t *lines[4];
    const uint8_t box = (uint8_t)(PDOS_P98_MAP_DAC + 2u);
    const uint8_t bar = (uint8_t)(PDOS_P98_MAP_DAC + 14u);
    const uint8_t ink = (uint8_t)PDOS_P98_MAP_DAC;
    const uint8_t frame = (uint8_t)(PDOS_P98_MAP_DAC + 1u);
    PdosMach m;
    PdosSurf s;
    PdosPort p;
    PdosMenuBox b;
    int16_t el, et, er, eb;
    int X, Y, R, B, ry, rw;
    const int x = 60;
    const int y = 40;
    lines[0] = l0;
    lines[1] = l1;
    lines[2] = l2;
    lines[3] = l3;
    CHECK(pdos_menubox_p98_word((int)PDOS_P98W_PLAY, 0) == box && pdos_menubox_p98_word((int)PDOS_P98W_PLAY, 1) == bar &&
              pdos_menubox_p98_word((int)PDOS_P98W_TITLE, 0) == PDOS_P98_MAP_DAC + 10u &&
              pdos_menubox_p98_word((int)PDOS_P98W_SETUP, 3) == PDOS_P98_MAP_DAC + 12u &&
              pdos_menubox_p98_word((int)PDOS_P98W_FILE, 0) == PDOS_P98_MAP_DAC + 13u &&
              pdos_menubox_p98_word((int)PDOS_P98W_FILE, 1) == PDOS_P98_MAP_DAC + 14u &&
              pdos_menubox_p98_word((int)PDOS_P98W_FILE, 2) == PDOS_P98_MAP_DAC &&
              pdos_menubox_p98_word((int)PDOS_P98W_FILE, 3) == PDOS_P98_MAP_DAC + 4u &&
              pdos_menubox_p98_word(0, 0) == 0u && pdos_menubox_p98_word((int)PDOS_P98W_LAST + 1, 0) == 0u,
          "p98: the colour words (1358:1E78 play 2, 14, 0, 1; the title 10, ...; the setup ..., 12; OVL12 Load and "
          "Save 13, 14, 0, 4)");
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        return;
    }
    pdos_mach_init(&m);
    pdos_surf_init(&s, 640, 400, 0);
    s.k = 2u;
    pdos_port_init(&p, &s, 2);
    p.font = 1u;
    /* a port of k 1: DOS's routine */
    memset(&b, 0, sizeof b);
    b.p98 = PDOS_P98W_PLAY;
    (void)pdos_menubox_layout(&b, &m, &m.port[1], lines, 4, (int16_t)x, (int16_t)y);
    CHECK(b.p98 == 0u, "p98: on a port of k 1 the layout keeps DOS's routine");
    /* the layout */
    memset(&b, 0, sizeof b);
    b.p98 = PDOS_P98W_PLAY;
    (void)pdos_menubox_layout(&b, &m, &p, lines, 4, (int16_t)x, (int16_t)y);
    X = 2 * x;
    Y = 2 * y;
    R = X + 2 * b.w + 12;
    B = Y + 4 * b.h98 + 10;
    CHECK(b.p98 == PDOS_P98W_PLAY && b.x98 == X && b.y98 == Y && b.h98 == 2 * pdos_line_height(1) &&
              b.w98 == 2 * b.w && b.right98 == R && b.bottom98 == B && b.nlines == 4 && b.nitems == 3 &&
              b.first_item == 1 && b.framed && b.right == (R + 1) / 2 && b.bottom == (B + 1) / 2,
          "p98: the layout in PC-98 pixels: h = FontLineHeight %d, right = x + W + 12, bottom = y + n h + 10 (2243:03A2)",
          (int)b.h98);
    pdos_menubox_extent(&b, &el, &et, &er, &eb);
    CHECK(el == x && et == y && er == (R + 3 + 1) / 2 && eb == (B + 3 + 1) / 2,
          "p98: the extent covers the outline's right column and bottom row (right + 2, bottom + 2)");
    /* the box */
    pdos_menubox_draw(&m, &p, &b, lines);
    CHECK(s98(&s, X, Y) == frame && s98(&s, R + 2, Y) == frame && s98(&s, X, B + 2) == frame &&
              s98(&s, R + 2, B + 2) == frame && s98(&s, X + 1, Y + 1) == frame && s98(&s, R + 1, Y + 5) == frame &&
              s98(&s, X + 1, Y + 5) == box && s98(&s, X + 5, B + 1) == box && s98(&s, R, B) == box &&
              s98(&s, X - 1, Y) == 0u && s98(&s, R + 3, Y + 5) == 0u && s98(&s, X + 5, B + 3) == 0u,
          "p98: 2243:0914: the outline and the bevel's top and right in [9CF2] (frame 2 pixels on the top and right), "
          "the bevel's bottom and left in [C330], the fill [C330], nothing outside");
    CHECK(count98(&s, X + 5, Y + 5, R, Y + 5 + b.h98, ink) > 0 && count98(&s, X + 5, Y + 5 + b.h98, R, B, ink) > 0,
          "p98: the header line and the items in [BBF0] at (x + 5, y + 5 + i h)");
    /* the bar */
    ry = Y + 4 + (0 + b.first_item) * b.h98;
    rw = b.w98 + 5;
    pdos_menubox_select(&p, &b, 0);
    CHECK(count98(&s, X + 3, ry, X + 3 + rw, ry + b.h98, box) == 0 && count98(&s, X + 3, ry, X + 3 + rw, ry + b.h98, bar) > 0 &&
              count98(&s, X + 3, ry, X + 3 + rw, ry + b.h98, ink) > 0 && s98(&s, X + 2, ry + 3) == box &&
              s98(&s, X + 3 + rw, ry + 3) == box,
          "p98: the bar (x + 3, y + 4 + (row + first) h, W + 5, h): [C330] -> [7BE2], the text kept");
    pdos_menubox_select(&p, &b, 2);
    CHECK(count98(&s, X + 3, ry, X + 3 + rw, ry + b.h98, bar) == 0 &&
              count98(&s, X + 3, ry + 2 * b.h98, X + 3 + rw, ry + 3 * b.h98, bar) > 0,
          "p98: the old row back [7BE2] -> [C330], the new row's bar");
    pdos_menubox_confirm(&m, &p, &b, 2, 0);
    CHECK(count98(&s, X + 3, ry + 2 * b.h98, X + 3 + rw, ry + 3 * b.h98, bar) > 0 &&
              count98(&s, X + 3, ry + 2 * b.h98, X + 3 + rw, ry + 3 * b.h98, frame) > 0 &&
              count98(&s, X + 3, ry + 2 * b.h98, X + 3 + rw, ry + 3 * b.h98, ink) == 0,
          "p98: the confirmation (always): the bar [7BE2] -> [9CF2], the text [BBF0] -> [7BE2]");
    {
        int dis = 0;
        CHECK(pdos_menubox_row(&b, (int16_t)(x + 10), (int16_t)((Y + 4 + 2 * b.h98 + b.h98 / 2) / 2), &dis) == 1 &&
                  pdos_menubox_row(&b, (int16_t)(x - 1), (int16_t)(y + 20), &dis) == -1 &&
                  pdos_menubox_row(&b, (int16_t)((R + 2) / 2), (int16_t)(y + 20), &dis) == -1,
              "p98: the row under a point by the PC-98's formula; left of x or right of right: none");
    }
    /* the header: n = 3, the frame from (x - 42, y - 16), the title at (x + 10, y - 14), its rule in 9 at y + 4 */
    pdos_menubox_set_header_texts(caps, NULL);
    memset(s.px, 0, (size_t)s.stride * (size_t)s.h);
    memset(&b, 0, sizeof b);
    b.p98 = PDOS_P98W_PLAY;
    b.header = PDOS_MENUBOX_HEADER(3);
    (void)pdos_menubox_layout(&b, &m, &p, lines, 4, (int16_t)x, (int16_t)y);
    pdos_menubox_draw(&m, &p, &b, lines);
    {
        int tw = 2 * pdos_text_width(&p, c3);
        int fh = (B - Y + 8) < 61 ? 61 : B - Y + 8;
        pdos_menubox_extent(&b, &el, &et, &er, &eb);
        CHECK(pdos_menubox_has_header(&b) && s98(&s, X - 42, Y - 16) == frame && s98(&s, X - 41, Y - 15) == frame &&
                  s98(&s, X - 42, Y - 16 + fh + 2) == frame && s98(&s, X - 43, Y - 16) == 0u &&
                  s98(&s, X + 10, Y + 4) == PDOS_P98_MAP_DAC + 9u && s98(&s, X + 10 + tw, Y + 4) == PDOS_P98_MAP_DAC + 9u &&
                  s98(&s, X + 11 + tw, Y + 4) == box && count98(&s, X + 10, Y - 14, X + 10 + tw, Y - 2, ink) > 0 &&
                  el == x - 21 && et == y - 8 && eb == (Y - 16 + fh + 3 + 1) / 2,
              "p98: the header: its box (x - 42, y - 16, right - x + 42, clamp(bottom - y + 8, 61, 999)), the title in "
              "[BBF0] at (x + 10, y - 14), the rule in 9 at y + 4 over its width (%d)", tw);
    }
    pdos_menubox_set_header_texts(NULL, NULL);
    /* a page of the PC-98 driver: 4 bits kept */
    pdos_mach_set_p98(&m, 1);
    memset(&b, 0, sizeof b);
    b.p98 = PDOS_P98W_PLAY;
    m.port[1].font = 1u;
    (void)pdos_menubox_layout(&b, &m, &m.port[1], lines, 4, (int16_t)x, (int16_t)y);
    pdos_menubox_draw(&m, &m.port[1], &b, lines);
    pdos_menubox_select(&m.port[1], &b, 1);
    CHECK(b.p98 == PDOS_P98W_PLAY && m.page[1].px[(size_t)Y * (size_t)m.page[1].stride + (size_t)X] == 1u &&
              m.page[1].px[(size_t)(Y + 5) * (size_t)m.page[1].stride + (size_t)(X + 2)] == 2u &&
              m.page[1].px[(size_t)(Y + 4 + 2 * b.h98 + 1) * (size_t)m.page[1].stride + (size_t)(X + 4)] == 14u,
          "p98: on a page of the PC-98 driver the colours land as BASE.PIC's 1, 2 and the bar's 14");
    pdos_surf_free(&s);
    pdos_mach_free(&m);
    pdos_assets_close();
}

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_ui <gamedata> <outdir>\n");
        return 2;
    }
    pdos_compose_reset();                              /* the composer's machines: pdos_shape reads the driver */
    live0 = hh_live_allocs;
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    make_art();
    test_clamp();
    test_outline_bevel();
    test_texture();
    test_panel_box();
    test_border();
    test_page2(dos);
    test_header(dos);                                  /* extension D7g */
    test_p98(dos);                                     /* OPT-GFX-PC98-05 */
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_ui");
}
