/*
 * test_pdos_glyph.c - the DOS text engine G#21 and the root's text helpers of extension D4a
 * (present/dos/pdos_glyph.c, pdos_charmap.c; design docs/verify/ext-d1-draft-B.md 10.2, 10.3, 10.4).
 *
 * The font is synthetic and hand-written (one font of four glyphs, A..D, two bytes per row, fixed
 * width 8, spacing 1, height 3, one line-spacing row): no DOS byte is held (extension prompt 2.3).
 * The expected pixels come from a reference model written here from the contract in pdos_glyph.h.
 * Usage: test_pdos_glyph <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_charmap.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_glyph.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* glyph rows (high byte, low byte): bit 15 is the leftmost column; the low byte's top bit is the
 * ninth (spacing) column */
static const uint16_t GL[4][4] = {
    {0x8100u, 0xFF80u, 0x8100u, 0x8000u},       /* A */
    {0xF000u, 0x0F00u, 0xF000u, 0x0F00u},       /* B */
    {0xFF00u, 0xFF00u, 0xFF00u, 0xFF00u},       /* C */
    {0x0100u, 0x0200u, 0x0400u, 0x0800u},       /* D */
};

static uint8_t g_file[44];
static PdosFontSet g_set;

static void build_font(void)
{
    int g;
    int r;
    memset(g_file, 0, sizeof g_file);
    g_file[0] = 1u;                    /* one font */
    g_file[2] = 12u;                   /* its bitmap at 12 */
    g_file[4] = 'A';                   /* first */
    g_file[5] = 'D';                   /* last */
    g_file[6] = 2u;                    /* two bytes per row */
    g_file[7] = 8u;                    /* fixed width 8 */
    g_file[8] = 3u;                    /* height */
    g_file[9] = 1u;                    /* spacing */
    g_file[10] = 1u;                   /* extra (line spacing) */
    for (r = 0; r < 4; r++) {
        for (g = 0; g < 4; g++) {
            g_file[12 + r * 8 + g * 2] = (uint8_t)(GL[g][r] >> 8);
            g_file[12 + r * 8 + g * 2 + 1] = (uint8_t)(GL[g][r] & 0xFFu);
        }
    }
}

static int bit_of(int glyph, int row, int col)       /* col 0..15 */
{
    return (GL[glyph][row] >> (15 - col)) & 1;
}

#define SW 100
#define SH 200
static PdosSurf g_s;
static PdosPort g_p;
static uint8_t g_ref[SW * SH];

/* the reference renderer for unclipped text of A..D: `opaque` or transparent */
static void ref_draw(int x, int y, const char *s, int opaque, int fg, int bg)
{
    int rows = opaque ? 4 : 3;
    size_t n = strlen(s);
    size_t i;
    int xx = x;
    for (i = 0; i < n; i++) {
        int g = s[i] - 'A';
        int cols = (opaque || i + 1u == n) ? 9 : 8;
        int r;
        int c;
        for (r = 0; r < rows; r++) {
            for (c = 0; c < cols; c++) {
                int b = bit_of(g, r, c);
                if (opaque) {
                    g_ref[(y + r) * SW + xx + c] = (uint8_t)(b ? fg : bg);
                } else if (b) {
                    g_ref[(y + r) * SW + xx + c] = (uint8_t)fg;
                }
            }
        }
        xx += 9;
    }
}

static int diff(void)
{
    int i;
    int bad = 0;
    for (i = 0; i < SW * SH; i++) {
        bad += g_s.px[i] != g_ref[i];
    }
    return bad;
}

static int lit(void)
{
    int i;
    int n = 0;
    for (i = 0; i < SW * SH; i++) {
        n += g_s.px[i] != 0u;
    }
    return n;
}

static uint8_t at(int x, int y)
{
    return g_s.px[y * SW + x];
}

static void fresh(void)
{
    pdos_surf_clear(&g_s);
    pdos_port_init(&g_p, &g_s, 1);
    g_p.colour = 5u;
    g_p.bg = 2u;
    g_p.style = 1u;
    g_p.font = 1u;
    memset(g_ref, 0, sizeof g_ref);
}

static void test_metrics(void)
{
    CHECK(pdos_font_parse(g_file, sizeof g_file, &g_set) == PDOS_D_OK && g_set.count == 1,
          "the synthetic font parses");
    CHECK(pdos_fontset_row(&g_set, 1, 'A', 1) == 0xFF80u && pdos_fontset_row(&g_set, 1, 'D', 3) == 0x0800u,
          "rows are the glyph's two bytes");
    pdos_glyph_fonts(&g_set);
    CHECK(pdos_char_width(1, 'A') == 9 && pdos_char_width(1, 'D') == 9, "G#4: fixed 8 + spacing 1");
    CHECK(pdos_char_width(1, 'E') == 0 && pdos_char_width(1, '@') == 0 && pdos_char_width(1, ' ') == 0 &&
              pdos_char_width(1, 0) == 0,
          "a code outside first..last is 0");
    CHECK(pdos_char_width(1, 0x80 + 'A') == 0 && pdos_char_width(1, 0xC1) == 0, "80h and above are 0");
    CHECK(pdos_char_width(0, 'A') == 0 && pdos_char_width(2, 'A') == 0 && pdos_char_width(-1, 'A') == 0,
          "a bad font is 0");
    CHECK(pdos_line_height(1) == 4 && pdos_line_height(0) == 0 && pdos_line_height(2) == 0,
          "G#12: height + line spacing");
    pdos_glyph_fonts(NULL);
}

static void test_opaque_transparent(void)
{
    int16_t r;
    pdos_glyph_fonts(&g_set);
    fresh();
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    ref_draw(10, 20, "A", 1, 5, 2);
    CHECK(r == 19 && diff() == 0, "opaque 'A': 9 columns x 4 rows, set bits 5, clear bits 2 (r=%d, %d differ)", r, diff());
    fresh();
    r = pdos_draw_text(&g_p, 3, 5, (const uint8_t *)"ABCD");
    ref_draw(3, 5, "ABCD", 1, 5, 2);
    CHECK(r == 3 + 36 && diff() == 0, "opaque \"ABCD\" (r=%d)", r);
    fresh();
    g_p.style = 0u;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"AB");
    ref_draw(10, 20, "AB", 0, 5, 2);
    CHECK(r == 28 && diff() == 0, "transparent \"AB\": 3 rows, 8 columns, the last char's 9 (r=%d)", r);
    fresh();
    g_p.style = 3u;                                     /* bit 0 set: 4 rows; not 1: transparent */
    (void)pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    ref_draw(10, 20, "A", 0, 5, 2);
    g_ref[23 * SW + 10] = 5u;                           /* row 3 of A: 0x8000 */
    CHECK(diff() == 0, "style 3: transparent with the line-spacing row");
    /* the raster operation of the colour word applies to the transparent set bits */
    fresh();
    g_p.style = 0u;
    memset(g_s.px, 0x0A, (size_t)SW * SH);
    g_p.colour = 0x0305u;                               /* XOR 5 */
    (void)pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    CHECK(at(10, 20) == (0x0Au ^ 5u) && at(11, 20) == 0x0Au && at(10, 21) == (0x0Au ^ 5u),
          "transparent text uses the colour word's raster operation");
    CHECK((g_p.colour & 0xFF00u) == 0x0300u && (g_p.colour & 0xFFu) == 5u, "and keeps the high byte");
    /* the opaque mode stores plainly */
    fresh();
    g_p.colour = 0x0305u;
    memset(g_s.px, 0x0A, (size_t)SW * SH);
    (void)pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    CHECK(at(10, 20) == 5u && at(11, 20) == 2u, "opaque text stores plainly");
    /* the origin is added to the drawing, not to the returned x */
    fresh();
    g_p.ox = 5;
    g_p.oy = 3;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    ref_draw(15, 23, "A", 1, 5, 2);
    CHECK(r == 19 && diff() == 0, "the origin is added to the pixels (r=%d)", r);
    /* damage is the drawn rectangle */
    fresh();
    (void)pdos_surf_take_damage(&g_s);
    (void)pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"AB");
    {
        PresentRect d = pdos_surf_take_damage(&g_s);
        CHECK(d.l == 10 && d.t == 20 && d.r == 28 && d.b == 24, "damage is the text's rectangle (%d %d %d %d)",
              d.l, d.t, d.r, d.b);
    }
    pdos_glyph_fonts(NULL);
}

static void test_codes(void)
{
    int16_t r;
    pdos_glyph_fonts(&g_set);
    /* a byte of 80h or above sets the colour for the rest of the string */
    fresh();
    r = pdos_draw_text(&g_p, 0, 0, (const uint8_t *)"A\x86" "B");
    ref_draw(0, 0, "A", 1, 5, 2);
    ref_draw(9, 0, "B", 1, 6, 2);
    CHECK(r == 18 && diff() == 0, "A, a colour byte 86h, B: the rest is colour 6 (r=%d, %d differ)", r, diff());
    CHECK((g_p.colour & 0xFFu) == 6u, "the final colour is stored in the port's low byte");
    fresh();
    r = pdos_draw_text(&g_p, 0, 0, (const uint8_t *)"\x87" "AB");
    ref_draw(0, 0, "AB", 1, 7, 2);
    CHECK(r == 18 && diff() == 0 && (g_p.colour & 0xFFu) == 7u, "a colour byte first");
    /* codes outside first..last are skipped without advance */
    fresh();
    r = pdos_draw_text(&g_p, 0, 0, (const uint8_t *)"AZ B");
    ref_draw(0, 0, "AB", 1, 5, 2);
    CHECK(r == 18 && diff() == 0, "codes outside the font advance nothing (r=%d)", r);
    /* the empty string, NULL, a bad font: x - ox */
    fresh();
    CHECK(pdos_draw_text(&g_p, 7, 7, (const uint8_t *)"") == 7 && pdos_draw_text(&g_p, 7, 7, NULL) == 7,
          "an empty string returns x");
    g_p.ox = 30;
    CHECK(pdos_draw_text(&g_p, 7, 7, (const uint8_t *)"") == 7 - 30, "an early exit returns x - ox (G:0000:1346)");
    g_p.ox = 0;
    g_p.font = 0u;
    CHECK(pdos_draw_text(&g_p, 7, 7, (const uint8_t *)"A") == 7 && lit() == 0, "font 0 draws nothing");
    g_p.font = 2u;
    CHECK(pdos_draw_text(&g_p, 7, 7, (const uint8_t *)"A") == 7 && lit() == 0, "a font beyond the file draws nothing");
    g_p.font = 1u;
    /* the caller's string is never written */
    {
        uint8_t s[] = "AB";
        g_p.maxx = 12;
        (void)pdos_draw_text(&g_p, 10, 0, s);
        CHECK(s[0] == 'A' && s[1] == 'B' && s[2] == 0u, "the cut that DOS writes is made on a copy");
    }
    pdos_glyph_fonts(NULL);
}

static void test_clip(void)
{
    int16_t r;
    int rr;
    int c;
    int bad;
    pdos_glyph_fonts(&g_set);
    /* right clip (G:0000:125C): maxx = 14, x = 10: room for 5 columns */
    fresh();
    g_p.maxx = 14;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    ref_draw(10, 20, "A", 1, 5, 2);
    for (rr = 0; rr < 4; rr++) {
        for (c = 15; c < 19; c++) {
            g_ref[(20 + rr) * SW + c] = 0u;
        }
    }
    CHECK(r == 15 && diff() == 0, "opaque 'A' cut at the right: 5 columns (r=%d, %d differ)", r, diff());
    fresh();
    g_p.maxx = 20;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"AB");
    ref_draw(10, 20, "AB", 1, 5, 2);
    for (rr = 0; rr < 4; rr++) {
        for (c = 21; c < 28; c++) {
            g_ref[(20 + rr) * SW + c] = 0u;
        }
    }
    CHECK(r == 21 && diff() == 0, "\"AB\" cut inside B: 9 + 2 columns (r=%d)", r);
    fresh();
    g_p.maxx = 20;
    g_p.style = 0u;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"AB");
    ref_draw(10, 20, "AB", 0, 5, 2);
    for (rr = 0; rr < 4; rr++) {
        for (c = 21; c < 28; c++) {
            g_ref[(20 + rr) * SW + c] = 0u;
        }
    }
    CHECK(r == 21 && diff() == 0, "transparent: A's 8 columns, then B's 2 (r=%d)", r);
    fresh();
    g_p.maxx = 9;
    CHECK(pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A") == 10 && lit() == 0, "x > maxx draws nothing");
    g_p.maxx = -1;
    CHECK(pdos_draw_text(&g_p, 0, 20, (const uint8_t *)"A") == 0 && lit() == 0, "maxx < 0 draws nothing");
    g_p.maxx = 10;
    r = pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A");
    CHECK(r == 11 && lit() > 0 && at(11, 21) == 0u && at(10, 21) == 5u, "x == maxx draws one column (r=%d)", r);
    /* left clip (G:0000:1208): x = -3 skips three glyph columns */
    fresh();
    r = pdos_draw_text(&g_p, -3, 20, (const uint8_t *)"A");
    bad = 0;
    for (rr = 0; rr < 4; rr++) {
        for (c = 0; c < 6; c++) {
            bad += at(c, 20 + rr) != (bit_of(0, rr, 3 + c) ? 5u : 2u);
        }
        bad += at(6, 20 + rr) != 0u;
    }
    CHECK(r == 6 && bad == 0, "left clip: columns 3..8 of A at x = 0..5 (r=%d, %d differ)", r, bad);
    fresh();
    r = pdos_draw_text(&g_p, -9, 20, (const uint8_t *)"AB");
    ref_draw(0, 20, "B", 1, 5, 2);
    CHECK(r == 9 && diff() == 0, "a whole character left of the port is dropped (r=%d)", r);
    fresh();
    g_p.ox = 4;
    r = pdos_draw_text(&g_p, -100, 20, (const uint8_t *)"AB");
    CHECK(r == 0 - 4 && lit() == 0, "a string wholly left of the port returns 0 - ox (G:0000:124F) (r=%d)", r);
    g_p.ox = 0;
    /* both: x = -3, maxx = 4 */
    fresh();
    g_p.maxx = 4;
    r = pdos_draw_text(&g_p, -3, 20, (const uint8_t *)"A");
    bad = 0;
    for (rr = 0; rr < 4; rr++) {
        for (c = 0; c < 5; c++) {
            bad += at(c, 20 + rr) != (bit_of(0, rr, 3 + c) ? 5u : 2u);
        }
        bad += at(5, 20 + rr) != 0u;
    }
    CHECK(r == 5 && bad == 0, "left and right clip together (r=%d, %d differ)", r, bad);
    /* vertical clip (G:0000:12BE) */
    fresh();
    r = pdos_draw_text(&g_p, 10, -1, (const uint8_t *)"A");
    bad = 0;
    for (rr = 0; rr < 3; rr++) {
        for (c = 0; c < 9; c++) {
            bad += at(10 + c, rr) != (bit_of(0, rr + 1, c) ? 5u : 2u);
        }
    }
    bad += at(10, 3) != 0u;
    CHECK(r == 19 && bad == 0, "y = -1 skips the first glyph row (r=%d, %d differ)", r, bad);
    fresh();
    r = pdos_draw_text(&g_p, 10, -3, (const uint8_t *)"A");
    CHECK(r == 19 && at(10, 0) == (bit_of(0, 3, 0) ? 5u : 2u) && at(10, 1) == 0u, "y = -3 draws the last row only");
    fresh();
    CHECK(pdos_draw_text(&g_p, 10, -4, (const uint8_t *)"A") == 10 && lit() == 0, "y = -4: nothing (rows <= neg)");
    g_p.style = 0u;
    CHECK(pdos_draw_text(&g_p, 10, -3, (const uint8_t *)"A") == 10 && lit() == 0, "transparent has 3 rows: y = -3 draws nothing");
    g_p.style = 1u;
    g_p.maxy = 19;
    CHECK(pdos_draw_text(&g_p, 10, 20, (const uint8_t *)"A") == 10 && lit() == 0, "y > maxy: nothing");
    r = pdos_draw_text(&g_p, 10, 19, (const uint8_t *)"A");
    CHECK(r == 19 && at(10, 19) == 5u && at(11, 19) == 2u && at(10, 20) == 0u,
          "the bottom clip keeps one row (r=%d)", r);
    fresh();
    g_p.maxy = 22;
    (void)pdos_draw_text(&g_p, 10, 21, (const uint8_t *)"A");
    CHECK(at(10, 21) != 0u && at(10, 22) != 0u && at(10, 23) == 0u, "two rows fit under maxy = 22");
    fresh();
    g_p.maxy = -1;
    CHECK(pdos_draw_text(&g_p, 10, 0, (const uint8_t *)"A") == 10 && lit() == 0, "maxy < 0: nothing");
    pdos_glyph_fonts(NULL);
}

static void test_helpers(void)
{
    int16_t r;
    pdos_glyph_fonts(&g_set);
    fresh();
    r = pdos_text(&g_p, (const uint8_t *)"A", 10, 20, 7u);
    ref_draw(10, 20, "A", 1, 7, 2);
    CHECK(r == 19 && g_p.colour == 7u && diff() == 0, "R:0182:002A: colour set, drawn in the port's style");
    fresh();
    g_p.style = 1u;
    memset(g_s.px, 9, (size_t)SW * SH);
    r = pdos_text_t(&g_p, (const uint8_t *)"A", 10, 20, 7u);
    memset(g_ref, 9, sizeof g_ref);
    ref_draw(10, 20, "A", 0, 7, 2);
    CHECK(r == 19 && g_p.style == 1u && diff() == 0, "R:0182:005C: transparent, then style 1 again");
    fresh();
    memset(g_s.px, 9, (size_t)SW * SH);
    pdos_text_shadow(&g_p, (const uint8_t *)"A", 10, 20, 5u);
    memset(g_ref, 9, sizeof g_ref);
    ref_draw(10, 21, "A", 0, 0, 2);
    ref_draw(10, 20, "A", 0, 5, 2);
    CHECK(diff() == 0 && g_p.style == 1u, "R:0182:0086: colour 0 one row down, then the colour");
    CHECK(pdos_text_width(&g_p, (const uint8_t *)"ABCD") == 36 && pdos_text_width(&g_p, (const uint8_t *)"A Z") == 9 &&
              pdos_text_width(&g_p, (const uint8_t *)"") == 0,
          "R:0182:00EF: the sum of the widths, trailing spacing included");
    fresh();
    pdos_text_centred(&g_p, (const uint8_t *)"AB", 50, 10, 5u);
    ref_draw(41, 10, "AB", 0, 5, 2);
    CHECK(diff() == 0 && g_p.style == 1u, "R:0182:00B3: centred on cx, W = 18 -> x = 41");
    fresh();
    pdos_text_centred(&g_p, (const uint8_t *)"A", 50, 10, 5u);
    ref_draw(46, 10, "A", 0, 5, 2);
    CHECK(diff() == 0, "an odd width floors: W = 9 -> x = 46");
    pdos_glyph_fonts(NULL);
}

static void test_truncate(void)
{
    uint8_t s[16];
    pdos_glyph_fonts(&g_set);
    fresh();
    strcpy((char *)s, "ABCD");
    pdos_truncate(&g_p, s, 40);
    CHECK(strcmp((char *)s, "ABCD") == 0, "a string that fits is unchanged");
    strcpy((char *)s, "ABCD");
    pdos_truncate(&g_p, s, 30);
    CHECK(strcmp((char *)s, "AB.") == 0, "ABCD in 30: the last byte goes, the second from last becomes '.' (%s)", s);
    strcpy((char *)s, "ABCD");
    pdos_truncate(&g_p, s, 10);
    CHECK(strcmp((char *)s, "A.") == 0, "ABCD in 10: \"A.\" (%s)", s);
    strcpy((char *)s, "ABCD");
    pdos_truncate(&g_p, s, 5);
    CHECK(strcmp((char *)s, ".") == 0, "ABCD in 5: \".\" (%s)", s);
    strcpy((char *)s, "ABCD");
    pdos_truncate(&g_p, s, -1);
    CHECK(s[0] == 0u, "an empty string ends the loop (Choice B12)");
    strcpy((char *)s, "AB DA");
    pdos_truncate(&g_p, s, 20);
    CHECK(strcmp((char *)s, "AB.") == 0, "a space third from last: no dot at that step (%s)", s);
    pdos_glyph_fonts(NULL);
}

static void test_wrap(void)
{
    uint8_t buf[64];
    uint8_t keep[64];
    int16_t y;
    pdos_glyph_fonts(&g_set);
    strcpy((char *)buf, "ab cd ef gh");
    pdos_wrap_prepare(buf, sizeof buf, 5);
    CHECK(strcmp((char *)buf, "ab cd\nef gh\n") == 0, "R:1F4D:0000: a space past the column becomes a line feed (%s)", buf);
    strcpy((char *)buf, "ab cd");
    pdos_wrap_prepare(buf, sizeof buf, 20);
    CHECK(strcmp((char *)buf, "ab cd\n") == 0, "a line feed is appended after a non-empty last line");
    strcpy((char *)buf, "ab\n");
    pdos_wrap_prepare(buf, sizeof buf, 20);
    CHECK(strcmp((char *)buf, "ab\n") == 0, "and not after an empty one");
    strcpy((char *)buf, "ab^cd");
    pdos_wrap_prepare(buf, sizeof buf, 20);
    CHECK(strcmp((char *)buf, "ab \nd\n") == 0, "a '^' becomes a space and the next byte a line feed (%s)", buf);
    strcpy((char *)buf, "ab^");
    pdos_wrap_prepare(buf, 8u, 20);
    CHECK(strcmp((char *)buf, "ab \n") == 0, "'^' at the end of the buffer");
    strcpy((char *)buf, "x");
    pdos_wrap_prepare(buf, 0u, 20);
    CHECK(strcmp((char *)buf, "x") == 0, "cap 0 does nothing");
    /* drawing: widths 9, columns * 8 pixels per line, breaking at a space, line feed or '^' */
    fresh();
    strcpy((char *)buf, "AB CD");
    strcpy((char *)keep, (const char *)buf);
    y = pdos_wrap_draw(&g_p, buf, 3, 10, 2, 5u);
    memset(g_ref, 0, sizeof g_ref);
    ref_draw(10, 2, "AB", 0, 5, 2);
    ref_draw(10, 6, "CD", 0, 5, 2);
    CHECK(y == 10 && diff() == 0 && strcmp((char *)buf, (char *)keep) == 0,
          "R:1F4D:0088: two lines of 24 pixels (y=%d, %d differ), the buffer restored", y, diff());
    fresh();
    strcpy((char *)buf, "AB\nCD");
    y = pdos_wrap_draw(&g_p, buf, 10, 10, 2, 5u);
    ref_draw(10, 2, "AB", 0, 5, 2);
    ref_draw(10, 6, "CD", 0, 5, 2);
    CHECK(y == 10 && diff() == 0, "a line feed breaks the line (y=%d)", y);
    fresh();
    strcpy((char *)buf, "A\nB\nC");
    y = pdos_wrap_draw(&g_p, buf, 10, 0, 190, 5u);
    CHECK(y == 194 && at(0, 190) != 0u && at(0, 194) == 0u, "stops below y = 192 (y=%d)", y);
    fresh();
    buf[0] = 0u;
    CHECK(pdos_wrap_draw(&g_p, buf, 10, 0, 5, 5u) == 5, "an empty buffer returns y");
    pdos_glyph_fonts(NULL);
}

static void test_tokens(void)
{
    uint8_t buf[64];
    const char *v[PDOS_TOKENS] = {"Rome", "Egypt", "50", "x", "y"};
    strcpy((char *)buf, "$US asks $THEM for $BUCKS gold; $US thanks $THEM");
    pdos_tokens(buf, sizeof buf, v);
    CHECK(strcmp((char *)buf, "Rome asks Egypt for 50 gold; Rome thanks Egypt") == 0,
          "R:1F4D:0471: every occurrence of each token (%s)", buf);
    strcpy((char *)buf, "$RPLC1-$RPLC2-$US");
    pdos_tokens(buf, sizeof buf, v);
    CHECK(strcmp((char *)buf, "x-y-Rome") == 0, "the replacement strings");
    strcpy((char *)buf, "a$USb");
    {
        const char *none[PDOS_TOKENS] = {NULL, NULL, NULL, NULL, NULL};
        pdos_tokens(buf, sizeof buf, none);
        CHECK(strcmp((char *)buf, "ab") == 0, "a NULL value is empty");
        strcpy((char *)buf, "a$USb");
        pdos_tokens(buf, sizeof buf, NULL);
        CHECK(strcmp((char *)buf, "ab") == 0, "NULL values: all empty");
    }
    strcpy((char *)buf, "$US");
    {
        const char *self[PDOS_TOKENS] = {"$US", NULL, NULL, NULL, NULL};
        pdos_tokens(buf, sizeof buf, self);
        CHECK(strcmp((char *)buf, "$US") == 0, "a value that holds its own token terminates");
    }
    strcpy((char *)buf, "$US");
    pdos_tokens(buf, 5u, v);
    CHECK(strcmp((char *)buf, "Rome") == 0, "a value that fills the buffer exactly is written");
    strcpy((char *)buf, "$US");
    pdos_tokens(buf, 4u, v);
    CHECK(strcmp((char *)buf, "$US") == 0, "a value that would not fit leaves the token");
}

static void test_fold(void)
{
    int b;
    int bad = 0;
    int lens = 0;
    uint8_t out[16];
    for (b = 0; b < 256; b++) {
        const char *r = pdos_fold_byte((uint8_t)b);
        size_t n = strlen(r);
        size_t i;
        if (n < 1u || n > 3u) {
            lens++;
        }
        for (i = 0u; i < n; i++) {
            if ((uint8_t)r[i] < 0x20u || (uint8_t)r[i] > 0x7Eu) {
                bad++;
            }
        }
    }
    CHECK(bad == 0 && lens == 0, "every byte folds to one to three bytes within 20h..7Eh (%d, %d)", bad, lens);
    for (b = 0x20; b <= 0x7E; b++) {
        CHECK(pdos_fold_byte((uint8_t)b)[0] == (char)b && pdos_fold_byte((uint8_t)b)[1] == 0,
              "%02X is unchanged", b);
    }
    CHECK(strcmp(pdos_fold_byte(0x09u), " ") == 0, "09h is a space");
    CHECK(strcmp(pdos_fold_byte(0x00u), "?") == 0 && strcmp(pdos_fold_byte(0x1Fu), "?") == 0 &&
              strcmp(pdos_fold_byte(0x7Fu), "?") == 0,
          "other control bytes and 7Fh are '?'");
    CHECK(strcmp(pdos_fold_byte(0xC0u), "A") == 0 && strcmp(pdos_fold_byte(0xC5u), "A") == 0 &&
              strcmp(pdos_fold_byte(0xC7u), "C") == 0 && strcmp(pdos_fold_byte(0xC8u), "E") == 0 &&
              strcmp(pdos_fold_byte(0xCBu), "E") == 0 && strcmp(pdos_fold_byte(0xCCu), "I") == 0 &&
              strcmp(pdos_fold_byte(0xCFu), "I") == 0 && strcmp(pdos_fold_byte(0xD1u), "N") == 0 &&
              strcmp(pdos_fold_byte(0xD2u), "O") == 0 && strcmp(pdos_fold_byte(0xD6u), "O") == 0 &&
              strcmp(pdos_fold_byte(0xD8u), "O") == 0 && strcmp(pdos_fold_byte(0xD9u), "U") == 0 &&
              strcmp(pdos_fold_byte(0xDCu), "U") == 0 && strcmp(pdos_fold_byte(0xDDu), "Y") == 0 &&
              strcmp(pdos_fold_byte(0x9Fu), "Y") == 0 && strcmp(pdos_fold_byte(0x8Au), "S") == 0 &&
              strcmp(pdos_fold_byte(0x8Eu), "Z") == 0,
          "the accented capitals");
    CHECK(strcmp(pdos_fold_byte(0xE0u), "a") == 0 && strcmp(pdos_fold_byte(0xE7u), "c") == 0 &&
              strcmp(pdos_fold_byte(0xE9u), "e") == 0 && strcmp(pdos_fold_byte(0xEFu), "i") == 0 &&
              strcmp(pdos_fold_byte(0xF1u), "n") == 0 && strcmp(pdos_fold_byte(0xF6u), "o") == 0 &&
              strcmp(pdos_fold_byte(0xF8u), "o") == 0 && strcmp(pdos_fold_byte(0xFCu), "u") == 0 &&
              strcmp(pdos_fold_byte(0xFDu), "y") == 0 && strcmp(pdos_fold_byte(0xFFu), "y") == 0 &&
              strcmp(pdos_fold_byte(0x9Au), "s") == 0 && strcmp(pdos_fold_byte(0x9Eu), "z") == 0,
          "the accented small letters");
    CHECK(strcmp(pdos_fold_byte(0xC6u), "AE") == 0 && strcmp(pdos_fold_byte(0xE6u), "ae") == 0 &&
              strcmp(pdos_fold_byte(0x8Cu), "OE") == 0 && strcmp(pdos_fold_byte(0x9Cu), "oe") == 0 &&
              strcmp(pdos_fold_byte(0xDFu), "ss") == 0 && strcmp(pdos_fold_byte(0xDEu), "Th") == 0 &&
              strcmp(pdos_fold_byte(0xFEu), "th") == 0 && strcmp(pdos_fold_byte(0xD0u), "D") == 0 &&
              strcmp(pdos_fold_byte(0xF0u), "d") == 0,
          "ligatures, sharp s, thorn and eth");
    CHECK(strcmp(pdos_fold_byte(0x91u), "'") == 0 && strcmp(pdos_fold_byte(0x92u), "'") == 0 &&
              strcmp(pdos_fold_byte(0x82u), "'") == 0 && strcmp(pdos_fold_byte(0x93u), "\"") == 0 &&
              strcmp(pdos_fold_byte(0x94u), "\"") == 0 && strcmp(pdos_fold_byte(0x84u), "\"") == 0 &&
              strcmp(pdos_fold_byte(0xABu), "\"") == 0 && strcmp(pdos_fold_byte(0xBBu), "\"") == 0 &&
              strcmp(pdos_fold_byte(0x96u), "-") == 0 && strcmp(pdos_fold_byte(0x97u), "-") == 0 &&
              strcmp(pdos_fold_byte(0x85u), "...") == 0 && strcmp(pdos_fold_byte(0xA0u), " ") == 0 &&
              strcmp(pdos_fold_byte(0xA1u), "!") == 0 && strcmp(pdos_fold_byte(0xBFu), "?") == 0 &&
              strcmp(pdos_fold_byte(0xD7u), "x") == 0 && strcmp(pdos_fold_byte(0xF7u), "/") == 0 &&
              strcmp(pdos_fold_byte(0xA9u), "(C)") == 0 && strcmp(pdos_fold_byte(0xAEu), "(R)") == 0 &&
              strcmp(pdos_fold_byte(0x99u), "TM") == 0,
          "quotes, dashes, ellipsis, symbols");
    CHECK(strcmp(pdos_fold_byte(0x80u), "?") == 0 && strcmp(pdos_fold_byte(0xA4u), "?") == 0 &&
              strcmp(pdos_fold_byte(0xB5u), "?") == 0,
          "every other byte of 80h..FFh is '?'");
    {
        const uint8_t in[] = {'a', 0x85u, 'b', 0xC6u};
        size_t n = pdos_fold(in, sizeof in, out, sizeof out);
        CHECK(n == 7u && strcmp((char *)out, "a...bAE") == 0, "pdos_fold lengthens: %s (%u)", out, (unsigned)n);
        n = pdos_fold(in, sizeof in, out, 4u);
        CHECK(n == 1u && strcmp((char *)out, "a") == 0, "a replacement that would not fit whole is not written (%s)", out);
        n = pdos_fold(in, sizeof in, out, 5u);
        CHECK(n == 4u && strcmp((char *)out, "a...") == 0, "cap 5 holds 4 bytes of text: %s", out);
        n = pdos_fold(in, sizeof in, out, 6u);
        CHECK(n == 5u && strcmp((char *)out, "a...b") == 0, "cap 6 holds 5, the next replacement does not fit: %s", out);
        out[0] = 'x';
        CHECK(pdos_fold(in, sizeof in, out, 0u) == 0u && out[0] == 'x', "cap 0 writes nothing");
        CHECK(pdos_fold(in, 0u, out, sizeof out) == 0u && out[0] == 0u, "an empty input");
    }
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    (void)argc;
    (void)argv;
    build_font();
    pdos_surf_init(&g_s, SW, SH, 0);
    test_metrics();
    test_opaque_transparent();
    test_codes();
    test_clip();
    test_helpers();
    test_truncate();
    test_wrap();
    test_tokens();
    test_fold();
    pdos_surf_free(&g_s);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_glyph");
}
