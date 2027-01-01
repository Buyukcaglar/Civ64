/*
 * test_pdos_draw.c - the DOS machine and the portable-C driver of extension D4a (present/dos/
 * pdos_mach.c, pdos_draw.c; design docs/verify/ext-d1-draft-B.md 3, 4.1, 4.2; extension prompt 7.6).
 *
 * Every vector is hand-written from the listing's contract (G:0000:xxxx, R:0000:xxxx; cited in the
 * source); no DOS byte is held (prompt 2.3).  Usage: test_pdos_draw <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_mach.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static uint8_t px(const PdosMach *m, int page, int x, int y)
{
    return m->page[page].px[(size_t)y * 320u + (size_t)x];
}

static uint32_t count_nonzero(const PdosSurf *s)
{
    uint32_t n = 0u;
    int32_t i;
    for (i = 0; i < s->stride * s->h; i++) {
        n += s->px[i] != 0u ? 1u : 0u;
    }
    return n;
}

static int rect_is(PresentRect r, int l, int t, int rr, int b)
{
    return r.l == l && r.t == t && r.r == rr && r.b == b;
}

static void test_machine(void)
{
    PdosMach m;
    PresentRect d;
    int i;
    long live0 = hh_live_allocs;
    pdos_mach_init(&m);
    for (i = 0; i < PDOS_PAGES; i++) {
        CHECK(m.page[i].w == 320 && m.page[i].h == 200 && m.page[i].stride == 320 &&
                  m.page[i].page == 1u,
              "page %d geometry", i);
        CHECK(m.page[i].span == &m.span_x && *pdos_surf_span(&m.page[i]) == 319u,
              "page %d uses the machine's span column (G:0000:1986 013Fh)", i);
        CHECK(count_nonzero(&m.page[i]) == 0u, "page %d black", i);
        CHECK(m.port[i].s == &m.page[i] && m.port[i].ox == 0 && m.port[i].oy == 0 &&
                  m.port[i].maxx == 319 && m.port[i].maxy == 199 && m.port[i].k == 1u,
              "port %d", i);
        CHECK(m.port[i].colour == 0x0Fu && m.port[i].bg == 4u, "port %d colour and background", i);
    }
    CHECK(m.port[0].style == 1u && m.port[0].font == 1u, "the screen port: opaque, font 1");
    CHECK(m.port[1].style == 0u && m.port[1].font == 0u, "page 1's port: style 0, font 0");
    CHECK(m.cur == &m.port[0] && m.vga == 1u && m.box_texture == 0u, "current port, vga, box texture");
    CHECK(pdos_mach_port(&m, 3) == &m.port[3] && pdos_mach_port(&m, 4) == NULL &&
              pdos_mach_port(&m, -1) == NULL,
          "pdos_mach_port");
    CHECK(m.dac.gen == 1u, "DAC generation");
    d = pdos_surf_take_damage(&m.page[0]);
    CHECK(rect_is(d, 0, 0, 320, 200), "initial damage is the whole page");
    d = pdos_surf_take_damage(&m.page[0]);
    CHECK(present_rect_empty(&d), "the damage was emptied");
    {
        uint32_t g = m.page[0].gen;
        pdos_surf_dirty(&m.page[0], 10, 20, 30, 40);
        pdos_surf_dirty(&m.page[0], 5, 25, 12, 26);
        d = pdos_surf_take_damage(&m.page[0]);
        CHECK(rect_is(d, 5, 20, 30, 40) && m.page[0].gen == g + 2u, "dirty unions, gen counts");
        pdos_surf_dirty(&m.page[0], 7, 7, 7, 7);
        d = pdos_surf_take_damage(&m.page[0]);
        CHECK(present_rect_empty(&d) && m.page[0].gen == g + 3u, "an empty rectangle only bumps gen");
        pdos_surf_dirty(&m.page[0], -50, -50, 900, 900);
        d = pdos_surf_take_damage(&m.page[0]);
        CHECK(rect_is(d, 0, 0, 320, 200), "dirty clips to the surface");
    }
    m.page[2].px[1234] = 9u;
    m.port[2].ox = 5;
    m.port[2].style = 1u;
    m.span_x = 7u;
    pdos_mach_reset(&m);
    CHECK(count_nonzero(&m.page[2]) == 0u && m.port[2].ox == 0 && m.port[2].style == 0u,
          "pdos_mach_reset: a new run");
    CHECK(m.span_x == 319u && m.page[2].span == &m.span_x, "pdos_mach_reset: the span column 013Fh");
    {
        PdosSurf s;
        pdos_surf_init(&s, 7, 5, 0);
        CHECK(s.w == 7 && s.h == 5 && s.stride == 7 && s.page == 0u && s.span == NULL &&
                  *pdos_surf_span(&s) == 0xFFFFu,
              "a plain surface");
        s.px[3] = 1u;
        pdos_surf_resize(&s, 11, 3);
        CHECK(s.w == 11 && s.h == 3 && count_nonzero(&s) == 0u, "resize: black, new size");
        pdos_surf_free(&s);
        pdos_surf_init(&s, 0, -4, 0);
        CHECK(s.w == 1 && s.h == 1, "a size below 1 becomes 1");
        pdos_surf_free(&s);
    }
    pdos_mach_free(&m);
    CHECK(hh_live_allocs == live0, "the machine frees what it allocated (%ld)", hh_live_allocs - live0);
}

static void test_pixel_and_ops(void)
{
    PdosMach m;
    PdosPort *p;
    pdos_mach_init(&m);
    p = &m.port[1];
    pdos_diag_reset();
    pdos_pixel(p, 3, 4, 7u);
    CHECK(px(&m, 1, 3, 4) == 7u && count_nonzero(&m.page[1]) == 1u, "PutPixel stores");
    pdos_pixel(p, -1, 4, 9u);
    pdos_pixel(p, 3, -1, 9u);
    pdos_pixel(p, 320, 4, 9u);
    pdos_pixel(p, 3, 200, 9u);
    CHECK(count_nonzero(&m.page[1]) == 1u, "R:0000:105C: nothing outside 0..maxx, 0..maxy");
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 0u, "the early return is not an out-of-bounds write");
    m.page[1].px[5u * 320u + 8u] = 0x0Au;
    pdos_pixel(p, 8, 5, 0x030Fu);                       /* XOR */
    CHECK(px(&m, 1, 8, 5) == (0x0Au ^ 0x0Fu), "XOR");
    pdos_pixel(p, 8, 5, 0x030Fu);
    CHECK(px(&m, 1, 8, 5) == 0x0Au, "XOR twice restores");
    m.page[1].px[5u * 320u + 9u] = 0x3Cu;
    pdos_pixel(p, 9, 5, 0x010Fu);                       /* AND */
    CHECK(px(&m, 1, 9, 5) == (0x3Cu & 0x0Fu), "AND");
    m.page[1].px[5u * 320u + 10u] = 0x30u;
    pdos_pixel(p, 10, 5, 0x020Fu);                      /* OR */
    CHECK(px(&m, 1, 10, 5) == 0x3Fu, "OR");
    CHECK(pdos_colour_op(0x0300u) == PDOS_OP_XOR && pdos_colour_op(0x04FFu) == PDOS_OP_STORE &&
              pdos_colour_op(0x0100u) == PDOS_OP_AND && pdos_colour_op(0x0200u) == PDOS_OP_OR,
          "the raster operation is bits 0..1 of the colour's high byte");
    /* the origin is added */
    p->ox = 50;
    p->oy = 10;
    pdos_pixel(p, 1, 2, 5u);
    CHECK(px(&m, 1, 51, 12) == 5u, "origin added");
    /* the 16-bit offset wraps into the next row; 64000 and above is dropped and counted */
    p->ox = 0;
    p->oy = 0;
    p->maxx = 600;
    p->maxy = 300;
    pdos_put(p, 320, 0, 6u, PDOS_OP_STORE, NULL);
    CHECK(px(&m, 1, 0, 1) == 6u, "a coordinate past the row wraps into the next one (4.1)");
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 0u, "no diagnostic yet");
    pdos_put(p, 0, 200, 6u, PDOS_OP_STORE, NULL);
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 1u, "offset 64000 is dropped and counted");
    CHECK(pdos_get(p, 0, 200) == 0u && pdos_diag_count(PDOS_DIAG_OOB) == 2u, "a read there is 0, counted");
    CHECK(pdos_get(p, 3, 4) == 7u, "pdos_get");
    CHECK(pdos_get_pixel(&m.page[1], 3, 4) == 7u && pdos_get_pixel(&m.page[1], 0, 1) == 6u,
          "GetPixel G:0000:038C");
    CHECK(pdos_get_pixel(&m.page[1], 319, 199) == 0u && pdos_diag_count(PDOS_DIAG_OOB) == 2u,
          "the last pixel is in");
    pdos_mach_free(&m);
    pdos_diag_reset();
}

static void test_fill(void)
{
    PdosMach m;
    PdosPort *p;
    PresentRect d;
    int x;
    int y;
    int bad = 0;
    pdos_mach_init(&m);
    p = &m.port[2];
    pdos_diag_reset();
    (void)pdos_surf_take_damage(&m.page[2]);
    pdos_fill_rect(p, 10, 20, 5, 3, 7u);
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            uint8_t want = (x >= 10 && x < 15 && y >= 20 && y < 23) ? 7u : 0u;
            bad += px(&m, 2, x, y) != want;
        }
    }
    CHECK(bad == 0, "FillRect fills exactly the rectangle (%d pixels differ)", bad);
    d = pdos_surf_take_damage(&m.page[2]);
    CHECK(rect_is(d, 10, 20, 15, 23), "damage is the filled rectangle");
    pdos_fill_rect(p, 0, 0, 0, 5, 9u);
    pdos_fill_rect(p, 0, 0, 5, 0, 9u);
    pdos_fill_rect(p, 0, 0, -3, 5, 9u);
    pdos_fill_rect(p, 0, 0, 5, -3, 9u);
    pdos_fill_rect(p, 0, -1, 5, 5, 9u);
    d = pdos_surf_take_damage(&m.page[2]);
    CHECK(count_nonzero(&m.page[2]) == 15u && present_rect_empty(&d),
          "w <= 0, h <= 0 and a negative first row draw nothing (R:0000:0C01, G:0000:040E)");
    pdos_fill_rect(p, 0, 50, 1, 4, 9u);
    CHECK(count_nonzero(&m.page[2]) == 15u, "a one-pixel row is skipped at column 0 (G:0000:0432)");
    pdos_fill_rect(p, 319, 50, 1, 4, 9u);
    CHECK(count_nonzero(&m.page[2]) == 15u, "and at the span column 319");
    pdos_fill_rect(p, 0, 50, 2, 1, 9u);
    CHECK(px(&m, 2, 0, 50) == 9u && px(&m, 2, 1, 50) == 9u, "a two-pixel row at column 0 is drawn");
    pdos_fill_rect(p, 5, 60, 1, 1, 9u);
    CHECK(px(&m, 2, 5, 60) == 9u, "a one-pixel row elsewhere is drawn");
    /* the colour's high byte (raster operation) is ignored by G#39 */
    pdos_fill_rect(p, 20, 70, 2, 1, 0x0309u);
    CHECK(px(&m, 2, 20, 70) == 9u && px(&m, 2, 21, 70) == 9u, "FillSpans stores plainly");
    pdos_fill_rect(p, 20, 70, 2, 1, 0x030Au);
    CHECK(px(&m, 2, 20, 70) == 0x0Au, "even with XOR in the colour word");
    /* the span column after a line or pixel is the port's largest x */
    p->maxx = 100;
    pdos_pixel(p, 1, 1, 3u);
    pdos_fill_rect(p, 100, 80, 1, 2, 4u);
    CHECK(px(&m, 2, 100, 80) == 0u, "a one-pixel row at the largest x is skipped after a pixel");
    pdos_fill_rect(p, 319, 80, 1, 2, 4u);
    CHECK(px(&m, 2, 319, 80) == 4u, "and 319 no longer is");
    p->maxx = 319;
    /* review F3: G:0000:1986 is one driver variable; a line through a port of page 0 whose largest x
     * is 199 sets it (G#49, G:0000:047E), and a one-pixel fill on page 1 at x = 199 then skips its
     * column (G:0000:0436) */
    m.port[0].maxx = 199;
    pdos_line(&m.port[0], 0, 150, 10, 150, 2u);
    CHECK(m.span_x == 199u, "a line on page 0 sets the machine's span column to its port's largest x");
    pdos_fill_rect(&m.port[1], 199, 10, 1, 3, 4u);
    CHECK(px(&m, 1, 199, 10) == 0u && px(&m, 1, 199, 12) == 0u,
          "a one-pixel fill on page 1 at x = 199 is skipped after a line on page 0");
    pdos_fill_rect(&m.port[1], 198, 10, 1, 1, 4u);
    CHECK(px(&m, 1, 198, 10) == 4u, "and x = 198 is drawn");
    m.port[0].maxx = 319;
    /* the origin */
    p->ox = 50;
    p->oy = 100;
    pdos_fill_rect(p, 0, 0, 2, 2, 8u);
    CHECK(px(&m, 2, 50, 100) == 8u && px(&m, 2, 51, 101) == 8u && px(&m, 2, 49, 100) == 0u, "origin added");
    p->ox = 0;
    p->oy = 0;
    /* a row past the right edge wraps into the next row (the 16-bit offset) */
    pdos_fill_rect(p, 318, 120, 4, 1, 6u);
    CHECK(px(&m, 2, 318, 120) == 6u && px(&m, 2, 319, 120) == 6u && px(&m, 2, 0, 121) == 6u &&
              px(&m, 2, 1, 121) == 6u,
          "a span past the row end wraps");
    /* rows past 199 are not drawn and counted */
    pdos_diag_reset();
    pdos_fill_rect(p, 0, 199, 4, 2, 5u);
    CHECK(px(&m, 2, 0, 199) == 5u && px(&m, 2, 3, 199) == 5u, "the last row is drawn");
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 1u, "row 200 is dropped and counted once");
    pdos_mach_free(&m);
    pdos_diag_reset();
    {                                           /* a plain surface clips by coordinates */
        PdosSurf s;
        PdosPort q;
        pdos_surf_init(&s, 40, 30, 0);
        pdos_port_init(&q, &s, 1);
        CHECK(q.maxx == 39 && q.maxy == 29 && q.style == 1u && q.colour == 15u && q.font == 1u,
              "pdos_port_init");
        pdos_fill_rect(&q, 35, 25, 10, 10, 3u);
        CHECK(s.px[25 * 40 + 35] == 3u && s.px[29 * 40 + 39] == 3u && count_nonzero(&s) == 25u,
              "a plain surface keeps only what is inside");
        CHECK(pdos_diag_count(PDOS_DIAG_OOB) > 0u, "the rest is counted");
        pdos_surf_free(&s);
    }
    pdos_diag_reset();
}

typedef struct Pt {
    int x, y;
} Pt;

static int has_pixels(const PdosMach *m, int page, const Pt *want, int n)
{
    int x;
    int y;
    int i;
    int bad = 0;
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            int in = 0;
            for (i = 0; i < n; i++) {
                in |= want[i].x == x && want[i].y == y;
            }
            bad += (px(m, page, x, y) != 0u) != (in != 0);
        }
    }
    return bad;
}

static uint32_t lcg_state = 12345u;
static int32_t lcg_range(int32_t lo, int32_t hi)
{
    lcg_state = lcg_state * 1103515245u + 12345u;
    return lo + (int32_t)((lcg_state >> 8) % (uint32_t)(hi - lo + 1));
}

static void test_line(void)
{
    PdosMach m;
    PdosPort *p;
    int i;
    int bad;
    pdos_mach_init(&m);
    p = &m.port[1];
    pdos_diag_reset();
    {   /* (0,0)-(10,3): major 10, minor 3, the error from -(11 / 2) = -5: hand-stepped, 11 pixels */
        static const Pt want[] = {{0, 0}, {1, 0}, {2, 1}, {3, 1}, {4, 1}, {5, 2},
                                  {6, 2}, {7, 2}, {8, 2}, {9, 3}, {10, 3}};
        pdos_line(p, 0, 0, 10, 3, 5u);
        CHECK(has_pixels(&m, 1, want, 11) == 0, "Bresenham (0,0)-(10,3), G:0000:0599");
        pdos_clear_page(&m, 1, 0);
        pdos_line(p, 10, 3, 0, 0, 5u);
        CHECK(has_pixels(&m, 1, want, 11) == 0, "the end points are ordered by y");
        pdos_clear_page(&m, 1, 0);
    }
    {   /* steep: (0,0)-(3,10) */
        static const Pt want[] = {{0, 0}, {0, 1}, {1, 2}, {1, 3}, {1, 4}, {2, 5},
                                  {2, 6}, {2, 7}, {2, 8}, {3, 9}, {3, 10}};
        pdos_line(p, 0, 0, 3, 10, 5u);
        CHECK(has_pixels(&m, 1, want, 11) == 0, "a steep line steps y");
        pdos_clear_page(&m, 1, 0);
    }
    {   /* right to left at one y runs leftwards */
        static const Pt want[] = {{10, 4}, {9, 4}, {8, 4}, {7, 4}, {6, 4}, {5, 4}, {4, 4}, {3, 4}, {2, 4}};
        pdos_line(p, 10, 4, 2, 4, 5u);
        CHECK(has_pixels(&m, 1, want, 9) == 0, "a horizontal line, 9 pixels");
        pdos_clear_page(&m, 1, 0);
    }
    {
        static const Pt want[] = {{5, 2}, {5, 3}, {5, 4}, {5, 5}, {5, 6}, {5, 7}, {5, 8}, {5, 9}};
        pdos_line(p, 5, 2, 5, 9, 5u);
        CHECK(has_pixels(&m, 1, want, 8) == 0, "a vertical line, 8 pixels");
        pdos_clear_page(&m, 1, 0);
    }
    {
        static const Pt want[] = {{4, 0}, {3, 1}, {2, 2}, {1, 3}, {0, 4}};
        pdos_line(p, 4, 0, 0, 4, 5u);
        CHECK(has_pixels(&m, 1, want, 5) == 0, "a diagonal down-left");
        pdos_clear_page(&m, 1, 0);
        pdos_line(p, 0, 4, 4, 0, 5u);
        CHECK(has_pixels(&m, 1, want, 5) == 0, "and the same line drawn the other way");
        pdos_clear_page(&m, 1, 0);
    }
    {
        static const Pt want[] = {{7, 7}};
        pdos_line(p, 7, 7, 7, 7, 5u);
        CHECK(has_pixels(&m, 1, want, 1) == 0, "one pixel");
        pdos_clear_page(&m, 1, 0);
    }
    /* the clip (R:0000:0E3C) */
    p->maxx = 19;
    p->maxy = 9;
    pdos_line(p, -10, 5, 30, 5, 5u);
    bad = 0;
    for (i = 0; i < 320; i++) {
        bad += (px(&m, 1, i, 5) != 0u) != (i < 20);
    }
    CHECK(bad == 0 && count_nonzero(&m.page[1]) == 20u, "a horizontal line clipped to 0..19 (%d)", bad);
    pdos_clear_page(&m, 1, 0);
    pdos_line(p, 5, -20, 5, 40, 5u);
    CHECK(count_nonzero(&m.page[1]) == 10u && px(&m, 1, 5, 0) == 5u && px(&m, 1, 5, 9) == 5u,
          "a vertical line clipped to 0..9");
    pdos_clear_page(&m, 1, 0);
    pdos_line(p, -5, 2, -1, 30, 5u);
    pdos_line(p, 25, 2, 40, -3, 5u);
    pdos_line(p, 0, 50, 19, 60, 5u);
    CHECK(count_nonzero(&m.page[1]) == 0u, "a line wholly on one side is rejected");
    {
        static const Pt want[] = {{0, 0}, {1, 1}, {2, 2}, {3, 3}, {4, 4}, {5, 5}};
        pdos_line(p, -5, -5, 5, 5, 5u);
        CHECK(has_pixels(&m, 1, want, 6) == 0, "a diagonal clipped at both axes keeps (0,0)-(5,5)");
        pdos_clear_page(&m, 1, 0);
    }
    /* XOR twice restores; the raster operation of the colour word */
    pdos_line(p, 0, 0, 12, 7, 0x0301u);
    CHECK(count_nonzero(&m.page[1]) == 13u, "XOR draws 13 pixels");
    pdos_line(p, 0, 0, 12, 7, 0x0301u);
    CHECK(count_nonzero(&m.page[1]) == 0u, "XOR twice restores");
    /* nothing ever lands outside the port: random lines, including far outside and overflowing */
    p->maxx = 199;
    p->maxy = 99;
    for (i = 0; i < 3000; i++) {
        int16_t x1 = (int16_t)lcg_range(i < 1500 ? -400 : -32768, i < 1500 ? 600 : 32767);
        int16_t y1 = (int16_t)lcg_range(i < 1500 ? -400 : -32768, i < 1500 ? 400 : 32767);
        int16_t x2 = (int16_t)lcg_range(i < 1500 ? -400 : -32768, i < 1500 ? 600 : 32767);
        int16_t y2 = (int16_t)lcg_range(i < 1500 ? -400 : -32768, i < 1500 ? 400 : 32767);
        pdos_line(p, x1, y1, x2, y2, 3u);
    }
    {
        int x;
        int y;
        bad = 0;
        for (y = 0; y < 200; y++) {
            for (x = 0; x < 320; x++) {
                if ((x > 199 || y > 99) && px(&m, 1, x, y) != 0u) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0, "3000 random lines wrote %d pixels outside the clip", bad);
        CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 0u, "and no out-of-bounds write was needed");
    }
    pdos_mach_free(&m);
    pdos_diag_reset();
}

static void test_k2(void)
{
    PdosSurf s;
    PdosPort q;
    PresentRect d;
    int x;
    int y;
    int bad = 0;
    pdos_surf_init(&s, 64, 48, 0);
    pdos_port_init(&q, &s, 2);
    CHECK(q.k == 2u && q.maxx == 31 && q.maxy == 23, "a k = 2 port: sizes in DOS pixels");
    (void)pdos_surf_take_damage(&s);
    pdos_pixel(&q, 3, 2, 7u);
    for (y = 0; y < 48; y++) {
        for (x = 0; x < 64; x++) {
            bad += (s.px[y * 64 + x] != 0u) != (x >= 6 && x < 8 && y >= 4 && y < 6);
        }
    }
    d = pdos_surf_take_damage(&s);
    CHECK(bad == 0 && rect_is(d, 6, 4, 8, 6), "a DOS pixel is a 2 x 2 block (%d)", bad);
    q.ox = 2;
    q.oy = 4;
    pdos_pixel(&q, 3, 2, 8u);
    CHECK(s.px[8 * 64 + 8] == 8u && s.px[9 * 64 + 9] == 8u, "the origin is in surface pixels");
    CHECK(pdos_get(&q, 3, 2) == 8u, "a read takes the block's top-left");
    q.ox = 0;
    q.oy = 0;
    (void)pdos_surf_take_damage(&s);
    pdos_fill_rect(&q, 1, 1, 2, 2, 5u);
    d = pdos_surf_take_damage(&s);
    CHECK(rect_is(d, 2, 2, 6, 6) && s.px[2 * 64 + 2] == 5u && s.px[5 * 64 + 5] == 5u,
          "FillRect on a k = 2 port");
    pdos_line(&q, 0, 10, 4, 10, 9u);
    CHECK(s.px[20 * 64 + 0] == 9u && s.px[21 * 64 + 9] == 9u && s.px[20 * 64 + 10] == 0u,
          "a line of 5 DOS pixels is 10 surface pixels wide");
    pdos_surf_free(&s);
}

static void test_sprite(void)
{
    PdosMach m;
    PdosPort *p;
    PresentRect r;
    static const uint8_t spx[6] = {1, 0, 2, 0, 3, 4};
    PdosShape sh;
    sh.w = 3;
    sh.h = 2;
    sh.px = spx;
    pdos_mach_init(&m);
    p = &m.port[1];
    pdos_diag_reset();
    memset(m.page[1].px, 9, PDOS_PAGE_BYTES);
    pdos_sprite(p, 10, 10, &sh);
    CHECK(px(&m, 1, 10, 10) == 1u && px(&m, 1, 11, 10) == 9u && px(&m, 1, 12, 10) == 2u &&
              px(&m, 1, 10, 11) == 9u && px(&m, 1, 11, 11) == 3u && px(&m, 1, 12, 11) == 4u,
          "DrawSprite: colour 0 is transparent (G:0000:0DE1)");
    pdos_sprite(p, 50, 50, NULL);
    {
        PdosShape e = sh;
        e.w = 0;
        pdos_sprite(p, 50, 50, &e);
        e = sh;
        e.h = 0;
        pdos_sprite(p, 50, 50, &e);
        e = sh;
        e.px = NULL;
        pdos_sprite(p, 50, 50, &e);
    }
    CHECK(px(&m, 1, 50, 50) == 9u, "NULL, width 0, height 0 and no pixels draw nothing (G:0000:0D12)");
    memset(m.page[1].px, 9, PDOS_PAGE_BYTES);
    r = pdos_sprite_clipped(p, 100, 20, &sh);
    CHECK(rect_is(r, 100, 20, 103, 22) && px(&m, 1, 102, 21) == 4u, "a sprite inside returns its rectangle");
    r = pdos_sprite_clipped(p, -1, 30, &sh);
    CHECK(rect_is(r, 0, 30, 2, 32), "left clip: rectangle");
    CHECK(px(&m, 1, 0, 30) == 9u && px(&m, 1, 1, 30) == 2u && px(&m, 1, 0, 31) == 3u &&
              px(&m, 1, 1, 31) == 4u,
          "left clip: the first column is skipped");
    r = pdos_sprite_clipped(p, 5, -1, &sh);
    CHECK(rect_is(r, 5, 0, 8, 1) && px(&m, 1, 6, 0) == 3u && px(&m, 1, 7, 0) == 4u, "top clip");
    r = pdos_sprite_clipped(p, 318, 198, &sh);
    CHECK(rect_is(r, 318, 198, 320, 200) && px(&m, 1, 319, 199) == 3u, "bottom and right clip");
    CHECK(px(&m, 1, 0, 199) == 9u, "nothing wrapped round the right edge");
    r = pdos_sprite_clipped(p, 320, 10, &sh);
    CHECK(present_rect_empty(&r), "x > maxx");
    r = pdos_sprite_clipped(p, -3, 10, &sh);
    CHECK(present_rect_empty(&r), "x + w <= 0");
    r = pdos_sprite_clipped(p, 10, 200, &sh);
    CHECK(present_rect_empty(&r), "y > maxy");
    r = pdos_sprite_clipped(p, 10, -2, &sh);
    CHECK(present_rect_empty(&r), "y + h <= 0");
    p->maxx = 10;
    p->maxy = 10;
    memset(m.page[1].px, 9, PDOS_PAGE_BYTES);
    r = pdos_sprite_clipped(p, 9, 9, &sh);
    CHECK(rect_is(r, 9, 9, 11, 11) && px(&m, 1, 11, 9) == 9u, "the clip is the port's, not the page's");
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 0u, "no out-of-bounds write");
    pdos_mach_free(&m);
    pdos_diag_reset();
}

static void test_copy(void)
{
    PdosMach m;
    PresentRect d;
    PdosShapeBuf g;
    int x;
    int y;
    int bad = 0;
    static const uint8_t row[8] = {1, 2, 3, 4, 5, 6, 0, 0};
    uint8_t src[5] = {10, 11, 12, 13, 99};
    pdos_mach_init(&m);
    pdos_diag_reset();
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            m.page[1].px[y * 320 + x] = (uint8_t)(x * 3 + y * 5 + 1);
        }
    }
    (void)pdos_surf_take_damage(&m.page[2]);
    m.port[1].ox = 10;
    m.port[1].oy = 20;
    m.port[2].ox = 100;
    m.port[2].oy = 50;
    pdos_copy_rect(&m.port[1], 3, 4, 7, 5, &m.port[2], 8, 9);       /* an odd width: words then a byte */
    for (y = 0; y < 5; y++) {
        for (x = 0; x < 7; x++) {
            bad += px(&m, 2, 100 + 8 + x, 50 + 9 + y) != px(&m, 1, 10 + 3 + x, 20 + 4 + y);
        }
    }
    d = pdos_surf_take_damage(&m.page[2]);
    CHECK(bad == 0 && count_nonzero(&m.page[2]) <= 35u && rect_is(d, 108, 59, 115, 64),
          "CopyRect: origins added, damage is the destination rectangle (%d)", bad);
    pdos_copy_rect(&m.port[1], 0, 0, 0, 5, &m.port[2], 0, 0);
    pdos_copy_rect(&m.port[1], 0, 0, 5, 0, &m.port[2], 0, 0);
    d = pdos_surf_take_damage(&m.page[2]);
    CHECK(present_rect_empty(&d), "w = 0 or h = 0 copy nothing (G:0000:082A)");
    /* an overlapping copy within a row: words are read, then written, left to right (G:0000:0830):
     * [1,2,3,4,5,6] to x + 1 gives [1,1,2,2,4,4,6], not a smear of 1 */
    pdos_surf_clear(&m.page[3]);
    memcpy(m.page[3].px, row, 8);
    m.port[3].ox = 0;
    m.port[3].oy = 0;
    pdos_copy_rect(&m.port[3], 0, 0, 6, 1, &m.port[3], 1, 0);
    {
        static const uint8_t want[8] = {1, 1, 2, 2, 4, 4, 6, 0};
        CHECK(memcmp(m.page[3].px, want, 8) == 0,
              "an overlapping copy behaves as rep movsw does: %u %u %u %u %u %u %u", m.page[3].px[0],
              m.page[3].px[1], m.page[3].px[2], m.page[3].px[3], m.page[3].px[4], m.page[3].px[5],
              m.page[3].px[6]);
    }
    /* WriteRow: (count + 1) / 2 words, so an odd count writes one byte more */
    pdos_surf_clear(&m.page[2]);
    pdos_write_row(&m.page[2], 5, 3, src, 3);
    CHECK(px(&m, 2, 5, 3) == 10u && px(&m, 2, 6, 3) == 11u && px(&m, 2, 7, 3) == 12u &&
              px(&m, 2, 8, 3) == 13u && px(&m, 2, 9, 3) == 0u,
          "WriteRow G:0000:03DF: an odd count of 3 writes 4 bytes");
    pdos_write_row(&m.page[2], 20, 3, src, 2);
    CHECK(px(&m, 2, 21, 3) == 11u && px(&m, 2, 22, 3) == 0u, "an even count");
    pdos_write_row(&m.page[2], 40, 3, src, 0);
    CHECK(px(&m, 2, 40, 3) == 0u, "count 0 writes nothing");
    {                                           /* review F1 */
        uint32_t nz = count_nonzero(&m.page[2]);
        uint32_t g0 = m.page[2].gen;
        pdos_write_row(&m.page[2], 60, 3, src, 0xFFFFu);
        CHECK(count_nonzero(&m.page[2]) == nz && px(&m, 2, 60, 3) == 0u && m.page[2].gen == g0,
              "count FFFFh writes nothing: `inc cx; shr cx, 1` in 16 bits gives 0 words (G:0000:03F7)");
    }
    /* grab: absolute coordinates; a read outside is 0 and counted */
    pdos_grab(&m.page[1], 2, 3, 4, 2, &g);
    bad = 0;
    for (y = 0; y < 2; y++) {
        for (x = 0; x < 4; x++) {
            bad += g.sh.px[y * 4 + x] != px(&m, 1, 2 + x, 3 + y);
        }
    }
    CHECK(g.sh.w == 4 && g.sh.h == 2 && bad == 0, "GrabSprite G:0000:0B85");
    pdos_shapebuf_free(&g);
    CHECK(g.own == NULL && g.sh.w == 0, "free resets");
    pdos_grab(&m.page[1], 318, 199, 4, 2, &g);
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) > 0u && g.sh.px[2] == 0u && g.sh.px[3] == 0u,
          "a grab past the page is 0 and counted");
    pdos_shapebuf_free(&g);
    pdos_grab(&m.page[1], 0, 0, 0, 5, &g);
    CHECK(g.own == NULL && g.sh.w == 0, "an empty grab owns nothing");
    pdos_shapebuf_free(&g);
    /* RecolourRect */
    pdos_surf_clear(&m.page[2]);
    memset(m.page[2].px, 1, 64u * 320u);
    m.page[2].px[5 * 320 + 12] = 2u;
    m.port[2].ox = 10;
    m.port[2].oy = 4;
    pdos_recolour(&m.port[2], 0, 0, 6, 3, 1u, 9u);
    CHECK(px(&m, 2, 10, 4) == 9u && px(&m, 2, 15, 6) == 9u && px(&m, 2, 16, 6) == 1u &&
              px(&m, 2, 12, 5) == 2u && px(&m, 2, 10, 7) == 1u && px(&m, 2, 9, 4) == 1u,
          "RecolourRect G:0000:009A: only the old colour, only the rectangle");
    /* ShowPage, ClearPage */
    pdos_surf_clear(&m.page[0]);
    (void)pdos_surf_take_damage(&m.page[0]);
    pdos_show_page(&m, 1);
    d = pdos_surf_take_damage(&m.page[0]);
    CHECK(memcmp(m.page[0].px, m.page[1].px, PDOS_PAGE_BYTES) == 0 && rect_is(d, 0, 0, 320, 200),
          "ShowPage copies page 1 to the screen");
    pdos_clear_page(&m, 3, 17);
    pdos_show_page(&m, 3);
    CHECK(px(&m, 0, 319, 199) == 17u && px(&m, 3, 0, 0) == 17u, "ClearPage fills a page");
    pdos_show_page(&m, 0);
    pdos_show_page(&m, 4);
    pdos_show_page(&m, -1);
    pdos_clear_page(&m, 4, 1);
    CHECK(px(&m, 0, 5, 5) == 17u, "ShowPage 0 and a bad page do nothing");
    pdos_mach_free(&m);
    pdos_diag_reset();
}

static void test_dissolve(void)
{
    PdosMach m;
    PdosDissolve d;
    uint32_t frames = 0u;
    int32_t i;
    int bad = 0;
    pdos_mach_init(&m);
    for (i = 0; i < 64000; i++) {
        m.page[1].px[i] = (uint8_t)(i * 7 + 3);
    }
    pdos_dissolve_start(&d, 1, 20);
    CHECK(d.per_frame == 440u && d.lfsr == 1u && d.done == 0u, "duration 20: 2260h / 20 = 440 pixels a frame");
    while (!pdos_dissolve_frame(&d, &m) && frames < 1000u) {
        frames++;
    }
    frames++;
    CHECK(frames == 146u, "146 frames for duration 20 (%u)", frames);
    for (i = 0; i < 64000; i++) {
        bad += m.page[0].px[i] != m.page[1].px[i];
    }
    CHECK(bad == 0 && d.done == 64000u, "every offset 0..63999 is copied (%d differ)", bad);
    /* the order: a register of mask B400h from 1: the first offset is B400h - 1 = 46079, then 5A00h - 1 */
    pdos_surf_clear(&m.page[0]);
    memset(m.page[1].px, 0xAA, PDOS_PAGE_BYTES);
    pdos_dissolve_start(&d, 1, 20000);
    CHECK(d.per_frame == 1u, "a long duration still copies one pixel a frame (G:0000:06FD)");
    (void)pdos_dissolve_frame(&d, &m);
    CHECK(count_nonzero(&m.page[0]) == 1u && m.page[0].px[46079] == 0xAAu, "the first offset is 46079");
    (void)pdos_dissolve_frame(&d, &m);
    CHECK(count_nonzero(&m.page[0]) == 2u && m.page[0].px[23039] == 0xAAu, "the second offset is 23039");
    pdos_dissolve_finish(&d, &m);
    CHECK(count_nonzero(&m.page[0]) == 64000u && d.done == 64000u, "finish copies the rest");
    pdos_surf_clear(&m.page[0]);
    pdos_dissolve_start(&d, 1, 0);
    CHECK(pdos_dissolve_frame(&d, &m) == 1 && count_nonzero(&m.page[0]) == 64000u,
          "duration 0: the whole page in the first frame");
    pdos_surf_clear(&m.page[0]);
    pdos_dissolve_start(&d, 0, 20);
    CHECK(pdos_dissolve_frame(&d, &m) == 1 && count_nonzero(&m.page[0]) == 0u,
          "a started page 0 finishes at once and copies nothing");
    pdos_mach_free(&m);
}

/* RecolourRect with w = 0 runs 65536 columns: past the page's 64000 bytes reads and writes are dropped and counted */
static void test_recolour_wrap(void)
{
    PdosMach m;
    pdos_mach_init(&m);
    pdos_diag_reset();
    memset(m.page[1].px, 1, PDOS_PAGE_BYTES);
    pdos_recolour(&m.port[1], 0, 0, 0u, 1u, 1u, 2u);
    CHECK(count_nonzero(&m.page[1]) == 64000u && m.page[1].px[0] == 2u && m.page[1].px[63999] == 2u,
          "G#3 with w = 0 recolours the 64000 bytes of the page (the loop runs 65536 times)");
    CHECK(pdos_diag_count(PDOS_DIAG_OOB) == 1536u, "and the 1536 reads past the page are dropped and counted (%u)",
          pdos_diag_count(PDOS_DIAG_OOB));
    pdos_diag_reset();
    pdos_clear_page(&m, 1, 0);
    pdos_recolour(&m.port[1], 0, 0, 0u, 1u, 0u, 3u);
    CHECK(m.page[1].px[0] == 3u && m.page[1].px[63999] == 3u && pdos_diag_count(PDOS_DIAG_OOB) == 3072u,
          "with old = 0 the dropped reads (0) match and their writes are dropped and counted too (%u)",
          pdos_diag_count(PDOS_DIAG_OOB));
    pdos_mach_free(&m);
    pdos_diag_reset();
}

/* every function again on a k = 2 port with an odd origin: the k = 1 result scaled 2x and shifted (design 15.1) */
#define KW 100
#define KH 80
static void k_ops(PdosPort *p, PdosSurf *s, const PdosShape *sh)
{
    pdos_fill_rect(p, 10, 10, 30, 20, 7u);
    pdos_fill_rect(p, 0, 0, 1, 5, 3u);                  /* a one-pixel row at column 0: skipped */
    pdos_fill_rect(p, 1, 0, 1, 5, 3u);
    pdos_fill_rect(p, 60, 60, 25, 15, 4u);
    pdos_line(p, 0, 0, 60, 40, 5u);
    pdos_line(p, 5, 70, 90, 10, 0x0307u);               /* XOR over what is there */
    pdos_line(p, 90, 10, 5, 70, 0x0307u);               /* and back */
    pdos_line(p, -20, 30, 150, 50, 6u);                 /* clipped */
    pdos_pixel(p, 30, 30, 9u);
    pdos_pixel(p, 99, 79, 9u);
    pdos_pixel(p, 100, 79, 9u);                         /* outside the clip */
    (void)pdos_sprite_clipped(p, -2, 3, sh);
    (void)pdos_sprite_clipped(p, 95, 77, sh);
    pdos_sprite(p, 50, 20, sh);
    pdos_recolour(p, 8, 8, 40, 30, 7u, 11u);
    pdos_copy_rect(p, 5, 5, 20, 12, p, 40, 45);
    pdos_copy_rect(p, 40, 45, 21, 8, p, 41, 46);        /* overlapping, odd width */
    (void)s;
}

static void test_k2_equivalence(void)
{
    static const uint8_t spx[35] = {1, 2, 0, 3, 4, 5, 6, 7, 0, 0, 8, 9, 1, 2, 3, 4, 5, 6, 7, 8,
                                    9, 1, 0, 0, 3, 3, 4, 4, 5, 5, 6, 0, 7, 7, 8};
    PdosShape sh;
    PdosSurf a;
    PdosSurf b;
    PdosPort pa;
    PdosPort pb;
    int x;
    int y;
    int bad = 0;
    int stray = 0;
    sh.w = 7;
    sh.h = 5;
    sh.px = spx;
    pdos_diag_reset();
    pdos_surf_init(&a, KW, KH, 0);
    pdos_surf_init(&b, 2 * KW + 8, 2 * KH + 8, 0);
    pdos_port_init(&pa, &a, 1);
    pdos_port_init(&pb, &b, 2);
    pb.ox = 3;                                          /* odd origin, in surface pixels */
    pb.oy = 5;
    pb.maxx = pa.maxx;
    pb.maxy = pa.maxy;
    k_ops(&pa, &a, &sh);
    k_ops(&pb, &b, &sh);
    for (y = 0; y < KH; y++) {
        for (x = 0; x < KW; x++) {
            uint8_t v = a.px[y * KW + x];
            int bx = 3 + 2 * x;
            int by = 5 + 2 * y;
            bad += b.px[by * b.stride + bx] != v || b.px[by * b.stride + bx + 1] != v || b.px[(by + 1) * b.stride + bx] != v ||
                   b.px[(by + 1) * b.stride + bx + 1] != v;
        }
    }
    for (y = 0; y < b.h; y++) {
        for (x = 0; x < b.w; x++) {
            int inside = x >= 3 && x < 3 + 2 * KW && y >= 5 && y < 5 + 2 * KH;
            stray += !inside && b.px[y * b.stride + x] != 0u;
        }
    }
    CHECK(bad == 0, "B23: the k = 2 result is the k = 1 result at 2x, shifted by the odd origin (%d blocks differ)", bad);
    CHECK(stray == 0, "and nothing is drawn outside the shifted area (%d)", stray);
    CHECK(count_nonzero(&a) > 1000u, "(the operations drew %u pixels)", count_nonzero(&a));
    pdos_surf_free(&a);
    pdos_surf_free(&b);
    pdos_diag_reset();
}

/* MODERN-40: pdos_put_row is pdos_put with PDOS_OP_STORE pixel by pixel, in order: the same bytes, box (from an empty
 * one and from one already holding a pixel) and out-of-bounds count, on VGA, EGA and PC-98 pages and on plain
 * surfaces of k 1 and 2, inside the surface, across and past its edges and where the 16-bit coordinates wrap */
static void test_put_row(void)
{
    static const int32_t xs[] = {-40, -13, -1, 0, 1, 7, 18, 29, 150, 290, 305, 312, 319, 320, 400};
    static const int32_t ys[] = {-1, 0, 3, 23, 29, 47, 199, 200};
    static const int32_t ns[] = {0, 1, 5, 16, 40};
    static const int16_t org[] = {0, 3, -5, 32700};
    uint8_t v[40];
    int kind;
    int bad = 0;
    int cases = 0;
    int i;
    for (i = 0; i < 40; i++) {
        v[i] = (uint8_t)(i * 37 + 11);
    }
    v[3] = 0u;
    v[5] = 0x10u;
    v[9] = 0xFFu;
    for (kind = 0; kind < 5; kind++) {
        PdosMach ma;
        PdosMach mb;
        PdosSurf sa;
        PdosSurf sb;
        PdosSurf *a;
        PdosSurf *b;
        PdosPort pa0;
        PdosPort pb0;
        size_t sz;
        size_t j;
        int o;
        int xi;
        int yi;
        int ni;
        if (kind < 3) {
            pdos_mach_init(&ma);
            pdos_mach_init(&mb);
            if (kind == 1) {
                ma.vga = 0u;                            /* EGA */
                mb.vga = 0u;
            } else if (kind == 2) {
                pdos_mach_set_p98(&ma, 1);              /* PC-98: pages of k 2 */
                pdos_mach_set_p98(&mb, 1);
            }
            a = &ma.page[1];
            b = &mb.page[1];
            pa0 = ma.port[1];
            pb0 = mb.port[1];
        } else {
            pdos_surf_init(&sa, kind == 3 ? 40 : 64, kind == 3 ? 30 : 48, 0);
            pdos_surf_init(&sb, kind == 3 ? 40 : 64, kind == 3 ? 30 : 48, 0);
            a = &sa;
            b = &sb;
            pdos_port_init(&pa0, a, kind == 3 ? 1 : 2);
            pdos_port_init(&pb0, b, kind == 3 ? 1 : 2);
        }
        sz = (size_t)a->stride * (size_t)a->h;
        for (o = 0; o < 4; o++) {
            for (xi = 0; xi < (int)(sizeof xs / sizeof xs[0]); xi++) {
                for (yi = 0; yi < (int)(sizeof ys / sizeof ys[0]); yi++) {
                    for (ni = 0; ni < (int)(sizeof ns / sizeof ns[0]); ni++) {
                        PdosPort pa = pa0;
                        PdosPort pb = pb0;
                        PresentRect ra;
                        PresentRect rb;
                        uint32_t oa;
                        uint32_t ob;
                        memset(&ra, 0, sizeof ra);
                        if ((xi + yi) % 2 != 0) {
                            ra.l = 5;                   /* a box already holding a pixel */
                            ra.t = 6;
                            ra.r = 6;
                            ra.b = 7;
                        }
                        rb = ra;
                        pa.ox = org[o];
                        pb.ox = org[o];
                        pa.oy = (int16_t)(o == 3 ? 2 : org[o]);
                        pb.oy = pa.oy;
                        for (j = 0u; j < sz; j++) {
                            a->px[j] = (uint8_t)(j * 7u);
                            b->px[j] = (uint8_t)(j * 7u);
                        }
                        pdos_diag_reset();
                        pdos_put_row(&pa, xs[xi], ys[yi], v, ns[ni], &ra);
                        oa = pdos_diag_count(PDOS_DIAG_OOB);
                        pdos_diag_reset();
                        for (i = 0; i < ns[ni]; i++) {
                            pdos_put(&pb, xs[xi] + i, ys[yi], v[i], PDOS_OP_STORE, &rb);
                        }
                        ob = pdos_diag_count(PDOS_DIAG_OOB);
                        bad += memcmp(a->px, b->px, sz) != 0 || !rect_is(ra, rb.l, rb.t, rb.r, rb.b) || oa != ob;
                        cases++;
                    }
                }
            }
        }
        if (kind < 3) {
            pdos_mach_free(&ma);
            pdos_mach_free(&mb);
        } else {
            pdos_surf_free(&sa);
            pdos_surf_free(&sb);
        }
    }
    pdos_diag_reset();
    CHECK(bad == 0, "MODERN-40: pdos_put_row is pdos_put pixel by pixel: the same bytes, box and out-of-bounds count "
          "(%d of %d rows differ)", bad, cases);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    (void)argc;
    (void)argv;
    test_machine();
    test_pixel_and_ops();
    test_fill();
    test_line();
    test_k2();
    test_sprite();
    test_copy();
    test_dissolve();
    test_recolour_wrap();
    test_k2_equivalence();
    test_put_row();                             /* MODERN-40 */
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_draw");
}
