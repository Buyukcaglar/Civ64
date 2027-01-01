/*
 * test_pmsk.c - the Modern game style's overlays (MODERN-19, present/modern/pmsk.h,
 * docs/modern-style-conformance-20261103.md): the menu labels as shown (the mnemonic markers and the accelerator
 * text removed, capitals), the core's text read back from GLYPH provenance words (instances, reading order, spaces
 * from the gaps, the one-pixel shadow dropped, lines by row and gap) and the quiet side: without a pack the compose
 * writes nothing and grows no damage, and pmsk_on_present / pmsk_reset do nothing.  MODERN-30: the boxes' option
 * rows (their column's width, the look of the setup pages' options, the labels as shown; without a pack pmsk_poll
 * finds nothing).  MODERN-32: a city-window unit's state (pmsk_card_state): a sentried unit (its figure's claims verified
 * only through two substitutions), a fortified one (the walls' claims), the order letter, through the probes' test
 * tables; MODERN-47: the letter the overlay writes for it (pmsk_unit_mark).
 *
 * Usage: test_pmsk <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <string.h>

#include "../platform/w16/vm.h"      /* CIV_OBSERVER */
#include "../present/frame.h"
#include "../present/modern/pmsk.h"
#include "../present/pmod.h"     /* MODERN-32: the probes' test tables, pmod_verify */
#include "../present/scale.h"
#include "pdos_check.h"
#include "prov.h"

/* a synthetic screen of provenance words */
#define SW 200
#define SH 60
static uint32_t g_words[SH][SW];

static uint32_t word_at(void *ctx, int32_t x, int32_t y)
{
    (void)ctx;
    if (x < 0 || y < 0 || x >= SW || y >= SH) {
        return 0u;
    }
    return g_words[y][x];
}

/* a glyph of face, char at cell origin (ox, oy): a cw x ch cell with ink on the columns [1, iw] */
static void glyph(uint32_t face, uint8_t ch, int32_t ox, int32_t oy, int32_t iw, int32_t cellh)
{
    int32_t x, y;
    for (y = 1; y < cellh - 1; y++) {
        for (x = 1; x <= iw; x++) {
            if (ox + x < SW && oy + y < SH) {
                g_words[oy + y][ox + x] = w16_prov_glyph(face, ch, (uint32_t)x, (uint32_t)y);
            }
        }
    }
}

/* a glyph whose ink fills the cell's columns [c0, c1] */
static void glyph_cols(uint32_t face, uint8_t ch, int32_t ox, int32_t oy, int32_t c0, int32_t c1)
{
    int32_t x, y;
    for (y = 1; y < 11; y++) {
        for (x = c0; x <= c1; x++) {
            g_words[oy + y][ox + x] = w16_prov_glyph(face, ch, (uint32_t)x, (uint32_t)y);
        }
    }
}

/* a run of text: each glyph 6 wide with ink 1..4, a space advancing 4 */
static void text(uint32_t face, const char *s, int32_t x, int32_t y)
{
    for (; *s != '\0'; s++) {
        if (*s != ' ') {
            glyph(face, (uint8_t)*s, x, y, 4, 12);
            x += 6;
        } else {
            x += 4;
        }
    }
}

/* MODERN-32: the screen's index bytes, and the kinds of picture claims: table 3 a unit's figure, table 4 the walls */
static uint8_t g_idx[SH][SW];

static uint8_t idx_at(void *ctx, int32_t x, int32_t y)
{
    (void)ctx;
    return x < 0 || y < 0 || x >= SW || y >= SH ? 0u : g_idx[y][x];
}

static int kind_of(void *ctx, uint32_t w)
{
    (void)ctx;
    return w16_prov_pic_id(w) == 3u ? 1 : w16_prov_pic_id(w) == 4u ? 2 : 0;
}

/* the unit's 8 x 8 picture: the dark key colour 21 at (1, 2), the light key colour 20 at (3, 3), else 30 */
static uint8_t card_byte(int32_t x, int32_t y)
{
    return x == 1 && y == 2 ? 21u : x == 3 && y == 3 ? 20u : 30u;
}

/* a unit card at (ox, oy): its figure's words and indices (the keys shown as `light` and `dark`), the walls' words
 * over its border when `walls` */
static void card(int32_t ox, int32_t oy, uint8_t light, uint8_t dark, int walls)
{
    int32_t x, y;
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 8; x++) {
            uint8_t b = card_byte(x, y);
            if (walls && (x == 0 || y == 0 || x == 7 || y == 7)) {
                g_words[oy + y][ox + x] = w16_prov_pic(4u, (uint32_t)x, (uint32_t)y);
                g_idx[oy + y][ox + x] = 40u;
            } else {
                g_words[oy + y][ox + x] = w16_prov_pic(3u, (uint32_t)x, (uint32_t)y);
                g_idx[oy + y][ox + x] = b == 20u ? light : b == 21u ? dark : b;
            }
        }
    }
}

static int line_is(const PmskLine *l, const char *s)
{
    return l->n == (int32_t)strlen(s) && memcmp(l->ch, s, (size_t)l->n) == 0;
}

int main(int argc, char **argv)
{
    char out[32];
    PmskLine lines[8];
    int n;
    (void)argc;
    (void)argv;

    /* ---- the menu labels ---- */
    pmsk_menu_label("&File", out, (int)sizeof out);
    CHECK(strcmp(out, "FILE") == 0, "&File -> %s", out);
    pmsk_menu_label("Civilo&pedia", out, (int)sizeof out);
    CHECK(strcmp(out, "CIVILOPEDIA") == 0, "Civilo&pedia -> %s", out);
    pmsk_menu_label("Save &Game\tCtrl+S", out, (int)sizeof out);
    CHECK(strcmp(out, "SAVE GAME") == 0, "the accelerator dropped: %s", out);
    pmsk_menu_label("R&&D", out, (int)sizeof out);
    CHECK(strcmp(out, "R&D") == 0, "&& a literal &: %s", out);
    pmsk_menu_label("\xe9t\xe9", out, (int)sizeof out);
    CHECK(strcmp(out, "\xc9T\xc9") == 0, "Windows-1252 capitals");
    pmsk_menu_label("Advisors", out, 4);
    CHECK(strcmp(out, "ADV") == 0, "cut at n - 1: %s", out);
    pmsk_menu_label(NULL, out, (int)sizeof out);
    CHECK(out[0] == '\0', "NULL: empty");

    /* ---- the text read back ---- */
    memset(g_words, 0, sizeof g_words);
    text(3u, "4000 BC", 10, 4);
    text(3u, "50$ 0.5.5", 10, 20);
    text(3u, "Moves: 1", 10, 36);
    text(3u, "far", 150, 36);           /* the same row past the gap: its own line */
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 6, lines, 8);
    CHECK(n == 4, "four lines: %d", n);
    if (n == 4) {
        CHECK(line_is(&lines[0], "4000 BC"), "line 0 %.*s", (int)lines[0].n, (const char *)lines[0].ch);
        CHECK(line_is(&lines[1], "50$ 0.5.5"), "line 1 %.*s", (int)lines[1].n, (const char *)lines[1].ch);
        CHECK(line_is(&lines[2], "Moves: 1"), "line 2 %.*s", (int)lines[2].n, (const char *)lines[2].ch);
        CHECK(line_is(&lines[3], "far"), "line 3 %.*s", (int)lines[3].n, (const char *)lines[3].ch);
        CHECK(lines[0].x == 10 && lines[0].y == 4 && lines[0].face == 3, "line 0 at its first cell, face 3");
        CHECK(lines[3].x == 150, "the far line's origin %d", (int)lines[3].x);
    }
    /* three clear columns between inks are one word (a narrow "1" in the figure column), four or more a space */
    memset(g_words, 0, sizeof g_words);
    glyph(3u, (uint8_t)'1', 10, 4, 3, 12);      /* ink 11..13 */
    glyph(3u, (uint8_t)'0', 16, 4, 4, 12);      /* ink 17..20: three clear columns */
    glyph(3u, (uint8_t)'B', 30, 4, 4, 12);      /* ink 31..34: ten clear columns, inside the gap */
    glyph(3u, (uint8_t)'C', 35, 4, 4, 12);      /* ink 36..39: one clear column */
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 12, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "10 BC"), "narrow glyphs: %d lines, %.*s", n, n > 0 ? (int)lines[0].n : 0,
          (const char *)lines[0].ch);
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 6, lines, 8);
    CHECK(n == 2 && line_is(&lines[0], "10") && line_is(&lines[1], "BC"), "past the gap: two lines (%d)", n);
    /* MODERN-19b: "of Turn": the f's ink reaches its cell's end, a space advances three and the T's ink starts at its
       cell: three clear columns, a space by the cells; between digits the cells never make one */
    memset(g_words, 0, sizeof g_words);
    glyph(3u, (uint8_t)'o', 10, 4, 4, 12);      /* ink 11..14 */
    glyph_cols(3u, (uint8_t)'f', 15, 4, 0, 3);  /* ink 15..18: the f's whole cell (advance 4) */
    glyph_cols(3u, (uint8_t)'T', 22, 4, 0, 6);  /* the space (3) then the T's cell 22, its ink from 22 */
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 12, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "of T"), "a space by the cells: %d lines, %.*s", n,
          n > 0 ? (int)lines[0].n : 0, (const char *)lines[0].ch);
    memset(g_words, 0, sizeof g_words);
    glyph(3u, (uint8_t)'1', 10, 4, 2, 12);      /* ink 11..12 */
    glyph_cols(3u, (uint8_t)'0', 16, 4, 0, 4);  /* cell 16 (three past the 1's ink), ink 16..20 */
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 12, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "10"), "digits: no space by the cells: %.*s", n > 0 ? (int)lines[0].n : 0,
          (const char *)lines[0].ch);
    memset(g_words, 0, sizeof g_words);
    glyph(3u, (uint8_t)'5', 10, 4, 4, 12);      /* ink 11..14 */
    glyph(3u, (uint8_t)'.', 16, 4, 1, 12);      /* ink 17 */
    glyph_cols(3u, (uint8_t)'2', 21, 4, 0, 4);  /* cell 21 (three past the point's ink) */
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 12, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "5.2"), "a point: no space by the cells: %.*s", n > 0 ? (int)lines[0].n : 0,
          (const char *)lines[0].ch);
    /* a glyph whose cell starts inside the rectangle but whose ink lies outside it (a map label under a frameless
       window's border): not read */
    memset(g_words, 0, sizeof g_words);
    glyph(3u, (uint8_t)'A', 10, 4, 4, 12);      /* ink 11..14: inside */
    glyph_cols(3u, (uint8_t)'i', 26, 4, 3, 4);  /* cell 26, ink 29..30: outside a rectangle ending at 29 */
    n = pmsk_read_lines(word_at, NULL, 0, 0, 29, SH, 12, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "A"), "ink outside: not read: %d lines, %.*s", n, n > 0 ? (int)lines[0].n : 0,
          (const char *)lines[0].ch);
    /* D1: the DOS graphics' menu titles by the first command */
    CHECK(pmsk_dos_title(101) != NULL && strcmp(pmsk_dos_title(101), "GAME") == 0, "File: GAME");
    CHECK(pmsk_dos_title(301) != NULL && strcmp(pmsk_dos_title(301), "ORDERS") == 0, "Orders: ORDERS");
    CHECK(pmsk_dos_title(601) != NULL && strcmp(pmsk_dos_title(601), "CIVILOPEDIA") == 0, "Civilopedia");
    CHECK(pmsk_dos_title(201) == NULL && pmsk_dos_title(701) == NULL && pmsk_dos_title(801) == NULL &&
          pmsk_dos_title(0) == NULL, "Edit, City, Help and none: no DOS title");
    /* the shadow: the same glyphs one pixel up and left, drawn under */
    memset(g_words, 0, sizeof g_words);
    text(3u, "AB", 9, 3);
    text(3u, "AB", 10, 4);
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 6, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "AB") && lines[0].x == 10, "the shadow dropped (%d lines)", n);
    /* the rectangle bounds the cell origins */
    memset(g_words, 0, sizeof g_words);
    text(3u, "XY", 10, 4);
    text(3u, "Z", 10, 30);
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, 20, 6, lines, 8);
    CHECK(n == 1 && line_is(&lines[0], "XY"), "only the rows inside (%d)", n);
    n = pmsk_read_lines(word_at, NULL, 0, 0, SW, SH, 6, lines, 1);
    CHECK(n == 1, "at most max lines (%d)", n);
    CHECK(pmsk_read_lines(NULL, NULL, 0, 0, SW, SH, 6, lines, 8) == 0, "no word function: none");
    CHECK(pmsk_read_lines(word_at, NULL, 5, 0, 5, SH, 6, lines, 8) == 0, "an empty rectangle: none");

    /* ---- the quiet side: no pack ---- */
    {
        static uint32_t view[64 * 48];
        static uint32_t px[64 * 48];
        PresentFrame f;
        PresentLayout L;
        PresentRect r = {1, 2, 3, 4};
        size_t i;
        int same = 1;
        memset(&f, 0, sizeof f);
        memset(&L, 0, sizeof L);
        f.w = 64;
        f.h = 48;
        f.px = px;
        L.cw = 64;
        L.ch = 48;
        L.w = 64;
        L.h = 48;
        L.sw = 64;
        L.sh = 48;
        for (i = 0; i < 64u * 48u; i++) {
            view[i] = 0x123456u;
        }
        pmsk_on_present();
        pmsk_mirror_changed(5, 5, 40, 30);     /* MODERN-44: the Status raster's mirror changes (and empty ones) */
        pmsk_mirror_changed(9, 9, 9, 20);
        pmsk_compose(&f, view, 64, 48, &L, &r);
        pmsk_mirror_changed(0, 0, 64, 48);
        pmsk_compose(&f, view, 64, 48, &L, &r);
        pmsk_reset();
        for (i = 0; i < 64u * 48u; i++) {
            same &= view[i] == 0x123456u;
        }
        CHECK(same, "no pack: the view untouched");
        CHECK(r.l == 1 && r.t == 2 && r.r == 3 && r.b == 4, "no pack: the damage unchanged");
        pmsk_compose(NULL, NULL, 0, 0, NULL, NULL);
        CHECK(1, "NULL arguments: no fault");
    }

    /* ---- MODERN-30: the boxes' option rows ---- */
    {
        /* a box's column of three controls (parent 7, left 10), a second column of the same box (left 100), another
         * box's control (parent 9, left 10) */
        static const PmskRadio in[5] = {
            {7u, 10, 20, 50, 34}, {7u, 10, 34, 80, 48}, {7u, 10, 48, 60, 62}, {7u, 100, 20, 130, 34},
            {9u, 10, 20, 200, 34}};
        static const int32_t right[5] = {80, 80, 80, 130, 200};
        PmskRadio rows[5];
        uint32_t fill = 0u, edge = 0u;
        int i, r;
        pmsk_radio_rows(in, 5, rows);
        for (i = 0; i < 5; i++) {
            CHECK(rows[i].parent == in[i].parent && rows[i].l == in[i].l && rows[i].t == in[i].t &&
                      rows[i].b == in[i].b && rows[i].r == right[i],
                  "row %d: the control's rectangle to its column's right edge (%d)", i, (int)rows[i].r);
        }
        /* pmst_draw.c option(): PMST_STONE 0x212528, PMST_HOVER 0x2d3738, PMST_SELECTED 0x2d7775, PMST_GOLD 0xa78d58 */
        r = pmsk_radio_look(0, 0, 0, &fill, &edge);
        CHECK(r == 0 && fill == 0x212528u && edge == 0x2d3738u, "a plain row: the box's ground alone");
        r = pmsk_radio_look(1, 0, 0, &fill, &edge);
        CHECK(r == 1 && fill == 0x2d7775u && edge == 0x2d7775u, "the selected row: filled and edged");
        r = pmsk_radio_look(0, 1, 0, &fill, &edge);
        CHECK(r == 1 && fill == 0x2d3738u && edge == 0x2d3738u, "the row under the pointer: lit");
        r = pmsk_radio_look(0, 0, 1, &fill, &edge);
        CHECK(r == 1 && fill == 0x212528u && edge == 0xa78d58u, "the focused row: a gold edge");
        r = pmsk_radio_look(1, 1, 0, &fill, &edge);
        CHECK(r == 1 && fill == 0x2d7775u && edge == 0x2d7775u, "selected and hovered: the selection's fill");
        r = pmsk_radio_look(1, 1, 1, &fill, &edge);
        CHECK(r == 1 && fill == 0x2d7775u && edge == 0xa78d58u, "selected and focused: the gold edge");
        pmsk_radio_label("  &Keep playing  ", out, (int)sizeof out);
        CHECK(strcmp(out, "Keep playing") == 0, "the marker and the spaces at the ends dropped: %s", out);
        pmsk_radio_label("Yes, Quit\tEsc", out, (int)sizeof out);
        CHECK(strcmp(out, "Yes, Quit") == 0, "the text after a tab dropped: %s", out);
        pmsk_radio_label("R&&D", out, (int)sizeof out);
        CHECK(strcmp(out, "R&D") == 0, "&& a literal &: %s", out);
        pmsk_radio_label("Advisors", out, 4);
        CHECK(strcmp(out, "Adv") == 0, "cut at n - 1, the letters as they are: %s", out);
        pmsk_radio_label("& ", out, (int)sizeof out);
        CHECK(out[0] == '\0', "a marker and a space: empty");
        pmsk_radio_label(NULL, out, (int)sizeof out);
        CHECK(out[0] == '\0', "NULL: empty");
        CHECK(pmsk_poll() == 0, "no pack: no row to poll");
    }

    /* ---- MODERN-32: a city card's state ---- */
    {
        uint8_t pic[64], walls[64];
        PmskCard st;
        int32_t x, y, s = -1;
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                pic[y * 8 + x] = card_byte(x, y);
                walls[y * 8 + x] = 40u;
            }
        }
        (void)pmod_test_pic(3u, 200u, 0u, 8, 8, pic);
        (void)pmod_test_pic(4u, 200u, 0u, 8, 8, walls);
        /* InitGameColorTables: the keys to the civ's colours 100 (light) and 101 (dark); DrawUnitAt's grey for a
         * sentried unit: the civ's colours to 207 (EGA 7) and 208 (EGA 8) */
        pmod_test_subst(20u, 100u);
        pmod_test_subst(21u, 101u);
        pmod_test_subst(100u, 207u);
        pmod_test_subst(101u, 208u);
        CHECK(pmod_verify(w16_prov_pic(3u, 3u, 3u), 100u, &s) == 1 && s == 1, "the civ's light colour: one step (%d)",
              s);
        CHECK(pmod_verify(w16_prov_pic(3u, 3u, 3u), 207u, &s) == 1 && s == 2, "its grey: two steps (%d)", s);
        CHECK(pmod_verify(w16_prov_pic(3u, 1u, 2u), 208u, &s) == 1 && s == 2, "the dark key's grey: two steps (%d)", s);
        CHECK(pmod_verify(w16_prov_pic(3u, 0u, 0u), 30u, &s) == 1 && s == 0, "the picture's own byte (%d)", s);
        CHECK(pmod_verify(w16_prov_pic(3u, 3u, 3u), 208u, NULL) == 0, "the light key as the dark grey: no chain");
        CHECK(pmod_verify(w16_prov_pic(3u, 0u, 0u), 207u, NULL) == 0, "a byte of no substitution as a grey: refused");
        memset(g_words, 0, sizeof g_words);
        memset(g_idx, 0, sizeof g_idx);
        card(10, 10, 100u, 101u, 0);            /* idle */
        card(30, 10, 207u, 208u, 0);            /* sentried */
        card(50, 10, 100u, 101u, 1);            /* fortified */
        card(70, 10, 100u, 101u, 0);            /* fortifying: the letter F */
        g_words[12][72] = w16_prov_glyph(3u, (uint32_t)'F', 1u, 1u);
        g_words[13][73] = w16_prov_glyph(3u, (uint32_t)'F', 2u, 2u);
        card(90, 10, 207u, 208u, 1);            /* sentried and fortified (its walls hide no key) */
        card(110, 10, 55u, 101u, 0);            /* a key pixel of a colour no substitution makes: not sentried */
        g_words[14][112] = w16_prov_glyph(3u, (uint32_t)'x', 1u, 1u);   /* a small letter: not an order */
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 10, 10, 18, 18, &st);
        CHECK(st.sentry == 0 && st.fort == 0 && st.letter == 0, "idle: %d %d %d", st.sentry, st.fort, st.letter);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 30, 10, 38, 18, &st);
        CHECK(st.sentry == 1 && st.fort == 0 && st.letter == 0, "sentried: %d %d %d", st.sentry, st.fort, st.letter);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 50, 10, 58, 18, &st);
        CHECK(st.sentry == 0 && st.fort == 1 && st.letter == 0, "fortified: %d %d %d", st.sentry, st.fort, st.letter);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 70, 10, 78, 18, &st);
        CHECK(st.sentry == 0 && st.fort == 0 && st.letter == 'F', "fortifying: %d %d %c", st.sentry, st.fort,
              st.letter != 0 ? st.letter : '-');
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 90, 10, 98, 18, &st);
        CHECK(st.sentry == 1 && st.fort == 1, "sentried and fortified: %d %d", st.sentry, st.fort);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 110, 10, 118, 18, &st);
        CHECK(st.sentry == 0 && st.letter == 0, "an unknown colour, a small letter: %d %d", st.sentry, st.letter);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 34, 10, 38, 18, &st);
        CHECK(st.sentry == 0, "only the rectangle read: the sentried card's keys (31, 12), (33, 13) outside it (%d)",
              st.sentry);
        pmsk_card_state(word_at, idx_at, kind_of, NULL, 30, 10, 38, 18, &st);
        CHECK(st.sentry == 1, "again: the same (%d)", st.sentry);
        /* MODERN-47: the letter in place of the cards' frame: F fortified, S sentried, none over the core's letter */
        {
            static const int32_t ox[6] = {10, 30, 50, 70, 90, 110};
            static const int want[6] = {0, 'S', 'F', 0, 'F', 0};
            int k;
            for (k = 0; k < 6; k++) {
                int m;
                pmsk_card_state(word_at, idx_at, kind_of, NULL, ox[k], 10, ox[k] + 8, 18, &st);
                m = pmsk_unit_mark(&st);
                CHECK(m == want[k], "unit %d's letter: %c (want %c)", k, m != 0 ? m : '-',
                      want[k] != 0 ? want[k] : '-');
            }
            st.sentry = 1;
            st.fort = 0;
            st.letter = 'G';
            CHECK(pmsk_unit_mark(&st) == 0, "a sentried unit under the core's order letter: that letter alone");
        }
    }

    /* ---- MODERN-32: the Status panel's portrait (the unit the lines name, not the square's other units) ---- */
    {
        PmskLine sl[4];
        int stat[4] = {1, 0, 0, 0};
        int32_t figure[28], portrait[28];
        int k;
        memset(sl, 0, sizeof sl);
        for (k = 0; k < 28; k++) {
            figure[k] = 100 + k;
            portrait[k] = 200 + k;
        }
        figure[12] = -1;                        /* Mech. Inf.: no map figure, its portrait */
        sl[0].face = 3;
        sl[0].n = 7;
        memcpy(sl[0].ch, "Nuclear", 7);         /* a statistic line (stat 1): not a name */
        sl[1].face = 3;
        sl[1].n = 8;
        memcpy(sl[1].ch, "Settlers", 8);
        sl[2].face = 3;
        sl[2].n = 8;
        memcpy(sl[2].ch, "Moves: 1", 8);
        k = pmsk_status_unit(sl, 3, stat);
        CHECK(k == 0, "the Settlers line names the active unit: %d", k);
        CHECK(pmsk_status_file(k, figure, portrait, 77) == 100,
              "with the Nuclear drawn in the panel (77), the Settlers' figure: %d",
              (int)pmsk_status_file(k, figure, portrait, 77));
        sl[1].n = 20;
        memcpy(sl[1].ch, "Mech. Inf. (Veteran)", 20);
        k = pmsk_status_unit(sl, 3, stat);
        CHECK(k == 12 && pmsk_status_file(k, figure, portrait, 77) == 212,
              "Mech. Inf. (Veteran): unit 12, its portrait without a figure: %d", k);
        sl[1].n = 9;
        memcpy(sl[1].ch, "Settlersx", 9);
        k = pmsk_status_unit(sl, 3, stat);
        CHECK(k == -1 && pmsk_status_file(k, figure, portrait, 77) == 77,
              "no line names a unit: the panel's picture: %d", k);
        sl[1].face = 0;
        sl[1].n = 8;
        k = pmsk_status_unit(sl, 3, stat);
        CHECK(k == -1, "a line without a face is not read: %d", k);
    }
    return pdos_check_finish("test_pmsk");
}
