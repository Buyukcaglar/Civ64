/*
 * test_pdos_reskin.c - class R re-skins on the N canvas (present/dos/pdos_reskin.c; extension D5b; design
 * docs/verify/ext-d1-draft-B.md 11.1..11.4, 6.1, 15.1's N parts) on a synthetic font set (no DOS byte):
 * - the builder: header lines split at line feeds, wrapped at PDOS_R_WRAP columns, leading spaces and '_'
 *   dropped, the core's text folded; rows as ' ' + text with the '&' marks removed;
 * - the row height (FontLineHeight 9 -> 8; 10 stays, with the header's colour-0 copy), framed (y even)
 *   versus frameless (y odd: the bar colour read from the composed page 0 under the box, an R element
 *   included), the colours (box 7, bevel, outline 0, header 15, items 0, disabled 3, a third row added to a
 *   drawn spec), the highlight (bar -> 11; R:1D05:0238's recolouring when it moves, so a highlight
 *   leaving a disabled row turns its colour-3 text into 22: OPEN L28's effect as DOS shows it);
 * - the clamp inside the canvas keeping y's parity; the element's place, size and opacity;
 * - pdos_compose_n_read below an element and over it;
 * - the message box from a synthetic W16qMsgBox (CIV_OBSERVER builds): lines, buttons, the default; no row for an
 *   IDCANCEL button (the user's rule of 2026-10-16: no Go Back or Cancel row), the default remapped or none;
 * - pdos_r_hit: rows, the header, a disabled row, the control and its rectangle, outside, frame 2, z order;
 * - pdos_reskin_menu, pdos_reskin_view_row, pdos_reskin_is_elem, removal, no leak.
 * Extension D6f (15.1's A parts; 11.2, 11.3, 11.4; extension D6fS-b: the bar and the DOS menus' texts are
 * test_pdos_menu.c's):
 * - the check mark '^' on a marked row;
 * - the A canvas (2x): the box laid out framed at the surface's (0, 0), placed at its Windows window's top-left,
 *   clamped inside the canvas, a window above excluded from pdos_r_hit's frame-2 points (mapped by place and scale
 *   2), moved back to the N canvas; a message box's drag highlight.
 * Extension D6fS-a: the boxes as large as their content (Choices D6f-2 and D6f-6 reversed: a drop-down smaller than its
 * popup, a box smaller than its Windows window); the covers (pdos_r_cover_*): a window's and a popup's underlay
 * composed with the core palette over the base below every A element, the earlier cover's pixel kept where two
 * cover, the hidden windows and popups, closing kept while a repaint is pending and released after, the A frame held
 * over a closing cover (a core change there shown only once it is released), the screen clip, a new screen size,
 * PDOS_R_COVERS in use; a hidden popup's point off its drop-down: a screen corner off the bar and every cover.
 * Extension D6fS-b (the orchestrator's rulings M2 and H2): pdos_reskin_menu_mouse on two drop-downs: on the deepest a
 * hover changes nothing, a press and a held move put the DOS highlight on the row under the point (a disabled row
 * keeps it, below the rows none) and go to the Windows popup's top-left; a release on an enabled row with an item goes
 * to its centre (an Options row also asks for the reopening), on a disabled row or a grayed item to the top-left, on a
 * row without a command (a blank row, a command the popup lacks) to a corner off the menus; a lower drop-down's press
 * and release end the loop, its move nothing; off every drop-down the point is unchanged and a press takes the
 * highlight off; pdos_reskin_menu_choice (Return, Space) on the highlighted row; pdos_reskin_view_row on a drop-down;
 * pdos_reskin_drop_top; no bar: no zone.
 * Extension D6fSc (the user's report of 2026-10-17 about 18:28 UTC): DOS's line rule (pdos_r_dos_wrap,
 * pdos_r_spec_dos_lines: the core's text wrapped at PDOS_R_DOS_WRAP x 8 = 200 pixels, its '\r' a break, "\r\n" one; a
 * hand-broken text (a line feed or '^', the joining space after '^' dropped) kept as it is up to D5b's 272 pixels; the
 * leading spaces and '_', the trailing spaces dropped; an empty line kept; max; the fold keeping the breaks); the
 * message box's Windows lines re-flowed (joined into paragraphs, an empty or indented line keeping its break); the
 * named boxes' DOS texts read through the store (pdos_r_pair_text, no DOS byte held: compared with the registry's
 * strings and KING.TXT's section): the quit question (DOS's two header lines and rows; in DOS font 1 its widest line 95
 * pixels, right = x + 103, where the core's one line is 173), the revolution question (DOS's one line of 216 pixels kept
 * although wider than the fallback's 200), the tax and luxuries menus (DOS's header and row texts with the core's two
 * numbers in DOS's slots), and the refusals (another row count, a row without two numbers, no pairing).
 * Extension D6fSd (the brief verify/BRIEF-d6fsd.md): the section texts (pdos_r_src_file, pdos_r_src_load,
 * pdos_r_src_tokens: the probes' state, the names and the core's token values; pdos_r_pair_section for the 16 KING.TXT
 * sections the core shows through ShowTextDialog and ERROR.TXT's 12, against the test's own reading of the DOS file
 * through the store (whose files are the registry's, by their hashes): the tokens, '^' breaks, words and capitals,
 * items; the revolution question equal to D6fSc's pairing; D4's suffix on its own line; the fallbacks: a section DOS
 * lacks, DOS's item count not the core's, no tokens yet, a second substitution, an unpaired prefix, a name too long, a
 * text too long) and the DOS places (pdos_r_dos_place for the quit, revolution, palace, tax and research boxes; the
 * clamp at the canvas edges of a box at its DOS place).
 * Extension D7g (the user's reports of 2026-10-17 about 15:37 and 15:41, the orchestrator's ruling of 15:46): the
 * science advisor's texts read through the store and built at run time (no DOS byte held): the research choice
 * (pdos_r_science_text: DOS's three header lines with the core's word for its wise men, cut after the last line
 * feed; each advance by its DOS name, "The " + a DOS name mapped to it, an unknown one kept) and the
 * recommendation (pdos_r_advice_text: DOS's text for the core's, with the names and separators, units then
 * improvements, cut after the last line feed; the "." form; the refusals); pdos_r_dos_advance; the Escape rule
 * FIRST; the recommendation's flow (pdos_r_advice_*: the Windows dismissal posted once, only with the DOS graphics
 * visible, the box's MenuZ ready on its own dialog and room for two events; a switch to DOS while it waits; the
 * picture held at the close only when posted or DOS visible; its lifetime to the second ShowTextDialog return).
 * Usage: test_pdos_reskin <gamedata> <outdir> (D6f: <gamedata>\..\dosdata read through E's store)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/frame.h"
#include "../present/dos/pdos_aplay.h"                 /* extension D7g2: PDOS_APLAY_NUKE_ID */
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_charmap.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_font.h"
#include "../present/dos/pdos_fontmap.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_menu.h"
#include "../present/dos/pdos_obs44.h"                 /* MODERN-44 */
#include "../present/dos/pdos_reskin.h"
#include "../present/dos/pdos_scn_news.h"              /* extension D7g2: D7i's A element ids */
#include "../present/dos/pdos_scn_pedia.h"             /* extension D7g2: D7h2's cover ids */
#include "../present/dos/pdos_ui.h"
#include "../present/present.h"                         /* MODERN-44: present_verify_on */
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"                                   /* MODERN-44: pdos_mkevent */

/* two fonts of the codes 20h..7Eh, fixed width 5 + spacing 1 (6 pixels a character), every glyph but the
 * space a full 5-column block: font 1 height 7 + line spacing 2 (FontLineHeight 9, rows of 8), font 2
 * height 8 + 2 (10: rows of 10) */
#define NGLYPH 95
#define F1_P 14u
#define F1_ROWS 9u
#define F2_P (F1_P + NGLYPH * F1_ROWS + 8u)
#define F2_ROWS 10u
#define FILE_SIZE (F2_P + NGLYPH * F2_ROWS)
static uint8_t g_file[FILE_SIZE];
static PdosFontSet g_set;

static void font_at(uint32_t p, uint8_t height, uint8_t extra)
{
    uint32_t r;
    uint32_t g;
    g_file[p - 8u] = 0x20u;          /* first */
    g_file[p - 7u] = 0x7Eu;          /* last */
    g_file[p - 6u] = 1u;             /* one byte a row */
    g_file[p - 5u] = 5u;             /* fixed width 5 */
    g_file[p - 4u] = height;
    g_file[p - 3u] = 1u;             /* character spacing */
    g_file[p - 2u] = extra;          /* line spacing */
    for (r = 0u; r < height; r++) {
        for (g = 1u; g < NGLYPH; g++) {
            g_file[p + r * NGLYPH + g] = 0xF8u;
        }
    }
}

static void build_fonts(void)
{
    memset(g_file, 0, sizeof g_file);
    g_file[0] = 2u;
    g_file[2] = (uint8_t)(F1_P & 0xFFu);
    g_file[3] = (uint8_t)(F1_P >> 8);
    g_file[4] = (uint8_t)(F2_P & 0xFFu);
    g_file[5] = (uint8_t)(F2_P >> 8);
    font_at(F1_P, 7u, 2u);
    font_at(F2_P, 8u, 2u);
}

/* the composed N canvas's index at (x, y) */
static uint8_t px(int32_t x, int32_t y)
{
    PresentRect r;
    uint8_t v = 0xEEu;
    r.l = x;
    r.t = y;
    r.r = x + 1;
    r.b = y + 1;
    pdos_compose_n_read(r, 0u, &v, 1);
    return v;
}

static void fresh(void)
{
    pdos_reskin_reset();
    pdos_compose_reset();
    memset(pdos_mn()->page[0].px, 2, PDOS_PAGE_BYTES);    /* the scene: colour 2 */
    pdos_surf_dirty(&pdos_mn()->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
}

static const uint8_t *U(const char *s)
{
    return (const uint8_t *)s;
}

static void test_builder(void)
{
    static PdosRSpec s;
    pdos_r_spec_init(&s, 0x10u, PDOS_RK_BUILT, 5, 6);
    CHECK(s.font == PDOS_R_FONT && s.sel == -1 && s.nhdr == 0 && s.nrows == 0 && s.x == 5 && s.y == 6,
          "spec init: font %d, no line, no highlight", s.font);
    CHECK(pdos_r_spec_row(&s, U("&Yes"), 4u, 1, 0x21u, NULL, 0, 0) == 0 &&
              pdos_r_spec_row(&s, U("A&&B"), 4u, 1, 0x22u, NULL, 1, 1) == 1,
          "two rows");
    CHECK(pdos_r_spec_header(&s, U("One\nTwo\r\n\n  _Lead\n"), 19u, 1) == 4 && s.nhdr == 4 && s.nrows == 2,
          "header lines split at line feeds (%d headers)", s.nhdr);
    CHECK(strcmp((const char *)s.line[0], "One") == 0 && strcmp((const char *)s.line[1], "Two") == 0 &&
              s.line[2][0] == 0u && strcmp((const char *)s.line[3], "Lead") == 0,
          "header lines: '\\r' dropped, an empty line kept, leading spaces and '_' dropped, the final line feed "
          "ends the text (%s|%s|%s|%s)", s.line[0], s.line[1], s.line[2], s.line[3]);
    CHECK(strcmp((const char *)s.line[4], " Yes") == 0 && strcmp((const char *)s.line[5], " A&B") == 0,
          "rows after the headers: ' ' + text, '&' removed, '&&' kept as '&' (%s|%s)", s.line[4], s.line[5]);
    CHECK(s.ctl[0] == 0x21u && s.ctl[1] == 0x22u && s.item[1] == 1 && s.disabled == 2u,
          "rows' controls, items, the disabled bit");
    pdos_r_spec_init(&s, 0x10u, PDOS_RK_BUILT, 0, 0);
    /* 50 characters (300 pixels in font 1) wrap at 34 columns x 8 = 272 pixels, at the last space */
    CHECK(pdos_r_spec_header(&s, U("aaaa bbbb cccc dddd eeee ffff gggg hhhh iiii \xE9\xE9\xE9\xE9"), 49u, 1) == 2,
          "a long line wraps into two (%d)", s.nhdr);
    CHECK(strcmp((const char *)s.line[0], "aaaa bbbb cccc dddd eeee ffff gggg hhhh iiii") == 0 &&
              strcmp((const char *)s.line[1], "eeee") == 0,
          "wrapped at the last space before 272 pixels, the core's text folded (%s|%s)", s.line[0], s.line[1]);
}

static uint16_t g_id = 0x100u;

static void framed_spec(PdosRSpec *s)
{
    W16Rect r0 = {100, 200, 140, 210};
    W16Rect r1 = {100, 212, 140, 222};
    pdos_r_spec_init(s, g_id, PDOS_RK_MENU, 20, 30);
    (void)pdos_r_spec_header(s, U("HEAD"), 4u, 1);
    (void)pdos_r_spec_row(s, U("ONE"), 3u, 1, 0x111u, &r0, 0, 0);
    (void)pdos_r_spec_row(s, U("TWO"), 3u, 1, 0x112u, &r1, 1, 1);
    s->sel = 0;
}

static void test_framed(void)
{
    static PdosRSpec s;
    const PdosMenuBox *b;
    const PdosSurf *sf;
    int32_t ex = -1;
    int32_t ey = -1;
    fresh();
    framed_spec(&s);
    CHECK(pdos_r_set(&s) == 0 && pdos_r_count() == 1 && pdos_compose_elem_count(PDOS_CV_N) == 1,
          "the framed box is an N element");
    b = pdos_r_box(g_id);
    sf = pdos_r_surface(g_id, &ex, &ey);
    CHECK(b != NULL && b->h == 8 && b->framed == 1u && b->nitems == 2 && b->first_item == 1 && b->nlines == 3 &&
              b->w == 24 && b->right == 52 && b->bottom == 60 && b->bar == 7u && b->bar2 == 22 && b->hdr == 15u,
          "layout: rows of 8 (FontLineHeight 9), framed at y 30, W 24, right 52, bottom 60, bar 7/22, header 15");
    CHECK(sf != NULL && ex == 20 && ey == 30 && sf->w == 35 && sf->h == 33,
          "the element at (20, 30), 35 x 33 (the outline to right + 2, bottom + 2)");
    CHECK(px(20, 30) == 0u && px(54, 62) == 0u && px(19, 30) == 2u && px(55, 62) == 2u,
          "the outline colour 0 at its corners; the scene around it");
    CHECK(px(23, 33) == 7u && px(21, 40) == 15u, "the box colour 7 inside, the bevel's left line 15");
    CHECK(px(25, 35) == 15u && px(29, 41) == 15u && px(30, 35) == 7u,
          "the header in colour 15 at (x + 5, y + 5), five columns, seven rows");
    CHECK(px(31, 43) == 0u && px(24, 44) == 11u && px(23, 42) == 11u && px(51, 49) == 11u,
          "row 0 highlighted: its text 0 on the bar's 11 over (x + 3, y + 12, W + 5, 8)");
    CHECK(px(31, 51) == 3u && px(24, 52) == 7u, "row 1 disabled: colour 3 on the box colour");
    CHECK(pdos_r_select(g_id, 1) == 1 && px(24, 44) == 7u && px(24, 52) == 11u && px(31, 51) == 3u,
          "the highlight moves to row 1: row 0 back to 7, row 1's bar 11, its colour 3 kept");
    CHECK(pdos_r_select(g_id, 0) == 1 && px(31, 51) == 22u && px(24, 52) == 7u,
          "leaving the disabled row turns its text 3 into 22 (R:1D05:0248..02B7; OPEN L28)");
    s.sel = 1;
    CHECK(pdos_r_set(&s) == 0 && b->sel == 1 && px(24, 52) == 11u && px(31, 51) == 3u,
          "a spec with only the highlight changed moves it on the drawn box (22 -> 3 on the new row)");
    s.sel = 0;
    CHECK(pdos_r_set(&s) == 0 && b->sel == 0 && px(24, 44) == 11u && px(31, 51) == 22u,
          "and back: the disabled row's text 22 again, so the box was not drawn again (the history kept)");
    s.sel = 1;
    (void)pdos_r_spec_row(&s, U("Go &Back"), 8u, 1, 0x113u, NULL, -1, 1);
    CHECK(pdos_r_set(&s) == 0 && pdos_r_box(g_id)->nitems == 3 && px(31, 59) == 3u && px(24, 52) == 11u &&
              px(31, 51) == 3u,
          "a changed spec draws again: its third row disabled in colour 3, row 1 highlighted (the builder's rule; "
          "the MenuZ re-skin adds no Go Back or Cancel row since the user's rule of 2026-10-16)");
}

static void test_frameless(void)
{
    static PdosRSpec s;
    const PdosMenuBox *b;
    int32_t ex = 0;
    int32_t ey = 0;
    fresh();
    pdos_r_spec_init(&s, 0x200u, PDOS_RK_BUILT, 150, 101);
    (void)pdos_r_spec_header(&s, U("AB"), 2u, 0);
    (void)pdos_r_spec_row(&s, U("CD"), 2u, 0, 0u, NULL, -1, 0);
    s.sel = 0;
    CHECK(pdos_r_set(&s) == 0, "a frameless box");
    b = pdos_r_box(0x200u);
    (void)pdos_r_surface(0x200u, &ex, &ey);
    CHECK(b != NULL && b->framed == 0u && b->bar == 2u && b->bar2 == -1 && b->hdr == 15u && ex == 150 && ey == 101,
          "y odd: frameless, the bar the scene's colour 2 under (x, y), no second bar colour");
    CHECK(px(150, 101) == 2u && px(155, 106) == 15u && px(161, 114) == 0u && px(154, 114) == 11u &&
              px(154, 106) == 2u,
          "no frame: the scene kept, the header 15, the row 0 on the highlight 11 (bar 2 -> 11)");
    /* over the framed box: the bar is read from the composed canvas, the R element under it included */
    framed_spec(&s);
    CHECK(pdos_r_set(&s) == 0, "the framed box again");
    pdos_r_spec_init(&s, 0x300u, PDOS_RK_BUILT, 24, 35);
    (void)pdos_r_spec_row(&s, U("Z"), 1u, 0, 0u, NULL, -1, 0);
    CHECK(pdos_r_set(&s) == 0 && pdos_r_box(0x300u)->bar == 7u && px(24, 35) == 7u,
          "a frameless box over an R element reads its colour 7 (the composed page 0, B2)");
    CHECK(pdos_r_top(NULL) == 0x300u, "the later element is the topmost");
    pdos_r_remove(0x300u);
    CHECK(pdos_r_box(0x300u) == NULL && pdos_r_count() == 2 && px(24, 35) == 7u && pdos_r_top(NULL) == g_id,
          "removed: the box under it shows again");
}

#if CIV_OBSERVER
/* MODERN-44: flush's guard (pdos_reskin.c: no menu call and no frameless box, nothing to draw again) keeps what the
 * full loops draw: with a framed box alone the guard's decisions agree with the loops in the verify mode; a
 * frameless box turns the guard off, and a change of page 0 under it draws it again from the new page; removed, the
 * guard is on again; outside the verify mode no comparison is made */
static void test_flush_guard(void)
{
    static PdosRSpec s;
    ObsEvent e = pdos_mkevent(OBS_WND_TEXT, 0u, 1000u);
    uint64_t n = 0u, d = 0u, n0;
    fresh();
    framed_spec(&s);
    CHECK(pdos_r_set(&s) == 0, "guard: a framed box");
    present_verify_on = 1;
    obs_verify_reset();
    pdos_reskin_on_event(&e);
    obs_verify_counts(OBS_VFY_RESKIN, &n, &d);
    CHECK(n == (PDOS_OBS44 ? (uint64_t)PDOS_R_BOXES : 0u) && d == 0u,
          "guard: a framed box alone: %llu decisions compared, 0 disagreements", (unsigned long long)n);
    n0 = n;
    pdos_r_spec_init(&s, 0x200u, PDOS_RK_BUILT, 150, 101);
    (void)pdos_r_spec_header(&s, U("AB"), 2u, 0);
    (void)pdos_r_spec_row(&s, U("CD"), 2u, 0, 0u, NULL, -1, 0);
    s.sel = 0;
    CHECK(pdos_r_set(&s) == 0 && pdos_r_box(0x200u)->framed == 0u && px(150, 101) == 2u,
          "guard: a frameless box over the scene's colour 2");
    memset(pdos_mn()->page[0].px, 5, PDOS_PAGE_BYTES);
    pdos_surf_dirty(&pdos_mn()->page[0], 0, 0, PDOS_SCR_W, PDOS_SCR_H);
    pdos_reskin_on_event(&e);
    obs_verify_counts(OBS_VFY_RESKIN, &n, &d);
    CHECK(px(150, 101) == 5u && n == n0 && d == 0u, "guard: off for a frameless box, drawn again over page 0's 5");
    pdos_r_remove(0x200u);
    pdos_reskin_on_event(&e);
    obs_verify_counts(OBS_VFY_RESKIN, &n, &d);
    CHECK(pdos_r_box(0x200u) == NULL && n == n0 + (PDOS_OBS44 ? (uint64_t)PDOS_R_BOXES : 0u) && d == 0u,
          "guard: the frameless box removed, the guard on again, 0 disagreements");
    present_verify_on = 0;
    obs_verify_reset();
    pdos_reskin_on_event(&e);
    obs_verify_counts(OBS_VFY_RESKIN, &n, &d);
    CHECK(n == 0u && d == 0u, "guard: no comparison outside the verify mode");
}
#endif

static void test_clamp_font2(void)
{
    static PdosRSpec s;
    const PdosMenuBox *b;
    const PdosSurf *sf;
    int32_t ex = 0;
    int32_t ey = 0;
    fresh();
    pdos_r_spec_init(&s, 0x400u, PDOS_RK_BUILT, 300, 190);
    (void)pdos_r_spec_header(&s, U("TITLE"), 5u, 0);
    (void)pdos_r_spec_row(&s, U("A"), 1u, 0, 0u, NULL, -1, 0);
    (void)pdos_r_spec_row(&s, U("B"), 1u, 0, 0u, NULL, -1, 0);
    (void)pdos_r_spec_row(&s, U("C"), 1u, 0, 0u, NULL, -1, 0);
    CHECK(pdos_r_set(&s) == 0, "a box at (300, 190)");
    sf = pdos_r_surface(0x400u, &ex, &ey);
    CHECK(sf != NULL && ex + sf->w == 320 && sf->h == 41 && ey == 158 && pdos_r_box(0x400u)->framed == 1u,
          "clamped inside the canvas: x %d (w %d), y 159 -> 158 keeping its parity (h %d)", (int)ex, (int)sf->w,
          (int)sf->h);
    pdos_r_spec_init(&s, 0x500u, PDOS_RK_BUILT, 10, 40);
    s.font = 2u;
    (void)pdos_r_spec_header(&s, U("H"), 1u, 0);
    (void)pdos_r_spec_row(&s, U("I"), 1u, 0, 0u, NULL, -1, 0);
    CHECK(pdos_r_set(&s) == 0, "a box in font 2");
    b = pdos_r_box(0x500u);
    CHECK(b != NULL && b->h == 10 && b->font == 2u && b->bottom == 40 + 2 * 10 + 6,
          "font 2 (FontLineHeight 10): rows of 10");
    CHECK(px(15, 45) == 15u && px(15, 52) == 15u && px(15, 53) == 0u && px(21, 45) == 7u,
          "the header in 15 over its colour-0 copy one row lower (h > 9, R:1D05:0849..0880)");
}

static void test_compose_read(void)
{
    static PdosRSpec s;
    uint8_t buf[4 * 3];
    PresentRect r;
    fresh();
    framed_spec(&s);
    (void)pdos_r_set(&s);
    r.l = 19;
    r.t = 30;
    r.r = 23;
    r.b = 33;
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read(r, 0u, buf, 4);
    CHECK(buf[0] == 2u && buf[1] == 0u && buf[2] == 0u && buf[4 + 2] == 8u && buf[8 + 2] == 15u,
          "n_read: the element over page 0 (the outline 0, the bevel's top 8 and left 15)");
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read(r, g_id, buf, 4);
    CHECK(buf[0] == 2u && buf[1] == 2u && buf[4 + 2] == 2u, "n_read below the element: page 0 alone");
    r.l = -2;
    r.t = -1;
    r.r = 1;
    r.b = 1;
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read(r, 0u, buf, 3);
    CHECK(buf[0] == 0xEEu && buf[2] == 0xEEu && buf[3 + 2] == 2u, "n_read outside the canvas leaves dst");
}

#if CIV_OBSERVER
static void test_msgbox(void)
{
    static W16qMsgBox mb;
    static PdosRSpec s;
    W16Rect br[3] = {{10, 20, 50, 40}, {60, 20, 100, 40}, {0, 0, 0, 0}};
    PdosRHit hit;
    const PdosMenuBox *b;
    int32_t ex = 0;
    int32_t ey = 0;
    int16_t mx;
    int16_t my;
    fresh();
    memset(&mb, 0, sizeof mb);
    mb.hwnd = 0x600u;
    mb.nlines = 2;
    strcpy(mb.line[0], "Save the game?");
    strcpy(mb.line[1], "Caf\xE9");
    mb.nbtn = 2;
    mb.def = 1;
    mb.btn[0].id = 6;
    mb.btn[0].hwnd = 0x601u;
    strcpy(mb.btn[0].label, "Yes");
    mb.btn[1].id = 7;
    mb.btn[1].hwnd = 0x602u;
    strcpy(mb.btn[1].label, "No");
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.kind == PDOS_RK_MSGBOX && s.id == 0x600u && s.nhdr == 1 && s.nrows == 2 && s.sel == 1 &&
              strcmp((const char *)s.line[0], "Save the game? Cafe") == 0 &&
              strcmp((const char *)s.line[1], " Yes") == 0 && strcmp((const char *)s.line[2], " No") == 0,
          "the message box's spec: its lines (folded; extension D6fSc: the two Windows lines re-flowed into one) as "
          "headers, a row per button, the default highlighted (%s)", s.line[0]);
    CHECK(s.ctl[0] == 0x601u && s.ctl[1] == 0x602u && s.item[0] == -1 && s.ctl_rect[1].l == 60,
          "the rows' buttons and rectangles, no core item");
    CHECK(pdos_r_set(&s) == 0 && pdos_reskin_is_elem(0x600u) && !pdos_reskin_is_elem(0x601u),
          "shown as an R element (B4)");
    b = pdos_r_box(0x600u);
    (void)pdos_r_surface(0x600u, &ex, &ey);
    CHECK(b != NULL && b->framed == 1u && b->sel == 1 && b->first_item == 1 && ex == 40 && ey == 60,
          "framed at (40, 60), No highlighted, the rows after the header line");
    mx = (int16_t)(ex + 10);
    my = (int16_t)(ey + 4 + 2 * b->h + 1);
    CHECK(pdos_r_hit(PDOS_FRAME_N, mx, my, &hit) == 1 && hit.hwnd == 0x600u && hit.row == 1 && hit.ctl == 0x602u &&
              hit.item == -1 && !hit.disabled && hit.ctl_rect.l == 60 && hit.ctl_rect.b == 40,
          "pdos_r_hit on the No row: the button and its rectangle");
    CHECK(pdos_reskin_menu(NULL) == NULL && pdos_reskin_view_row(0x600u, 0) == 1 && b->sel == 0,
          "a message box is no re-skinned menu (no I-menu rows); extension D6f: the drag highlight on its rows "
          "(I-menu/msgbox-press)");
    pdos_r_remove(0x600u);
    CHECK(!pdos_reskin_is_elem(0x600u), "removed");

    /* the user's rule of 2026-10-16: an OK / Cancel box shows no Cancel row; Escape reaches the core's box */
    mb.nbtn = 2;
    mb.def = 0;
    mb.btn[0].id = 1;
    mb.btn[0].hwnd = 0x601u;
    strcpy(mb.btn[0].label, "OK");
    mb.btn[1].id = 2;
    mb.btn[1].hwnd = 0x602u;
    strcpy(mb.btn[1].label, "Cancel");
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.nhdr == 1 && s.nrows == 1 && s.sel == 0 && strcmp((const char *)s.line[1], " OK") == 0 &&
              s.ctl[0] == 0x601u,
          "OK and Cancel: one row (OK, the default); no Cancel row");
    mb.def = 1;
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.nrows == 1 && s.sel == -1, "the Cancel button the default: no highlighted row");
    mb.nbtn = 3;
    mb.def = 2;
    mb.btn[0].id = 6;
    strcpy(mb.btn[0].label, "Yes");
    mb.btn[1].id = 7;
    strcpy(mb.btn[1].label, "No");
    mb.btn[2].id = 2;
    mb.btn[2].hwnd = 0x603u;
    strcpy(mb.btn[2].label, "Cancel");
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.nrows == 2 && s.sel == -1 && strcmp((const char *)s.line[2], " No") == 0 && s.ctl[1] == 0x602u,
          "Yes, No and Cancel: the rows Yes and No (their buttons kept), no Cancel row");
    mb.def = 1;
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.nrows == 2 && s.sel == 1, "the default No: row 1");

    /* extension D6fSc: w16's lines (its 400-pixel wrap) joined and wrapped at 200 pixels (33 characters of 6); an empty
       line and an indented line keep their breaks, the indent dropped */
    mb.nlines = 4;
    strcpy(mb.line[0], "Help is not available: Windows 10 and 11 have no viewer for");
    strcpy(mb.line[1], "Windows 3.1 help files.");
    mb.line[2][0] = '\0';
    strcpy(mb.line[3], "  Select OK.");
    mb.nbtn = 1;
    mb.def = 0;
    mb.btn[0].id = 1;
    strcpy(mb.btn[0].label, "OK");
    pdos_r_spec_msgbox(&s, &mb, br, 40, 60);
    CHECK(s.nhdr == 5 && s.nrows == 1 && strcmp((const char *)s.line[0], "Help is not available: Windows 10") == 0 &&
              strcmp((const char *)s.line[1], "and 11 have no viewer for Windows") == 0 &&
              strcmp((const char *)s.line[2], "3.1 help files.") == 0 && s.line[3][0] == 0u &&
              strcmp((const char *)s.line[4], "Select OK.") == 0 && strcmp((const char *)s.line[5], " OK") == 0,
          "the Windows lines re-flowed at 200 pixels, the empty line and the indented line kept (%d: %s|%s|%s|%s|%s)",
          s.nhdr, s.line[0], s.line[1], s.line[2], s.line[3], s.line[4]);
}
#endif

/* extension D6fSc: DOS's line rule on the synthetic font (6 pixels a character: 33 to the 200-pixel line) */
static void test_dos_lines(void)
{
    static uint8_t l[PDOS_R_LINES][PDOS_R_LINE];
    static PdosRSpec s;
    char x40[41];
    char t[64];
    int n;
    /* the core's text: wrapped at 200 pixels (D5b's 272 would keep the 234 pixels on one line) */
    n = pdos_r_dos_wrap(U("aaaa bbbb cccc dddd eeee ffff gggg hhhh"), 39u, 1, l, PDOS_R_LINES);
    CHECK(PDOS_R_DOS_WRAP == 25 && n == 2 && strcmp((const char *)l[0], "aaaa bbbb cccc dddd eeee ffff") == 0 &&
              strcmp((const char *)l[1], "gggg hhhh") == 0,
          "the core's 234-pixel line wraps at the last space before 200 pixels (%d: %s|%s)", n, l[0], l[1]);
    n = pdos_r_dos_wrap(U("Military Advisor:\r\rWe need\r\nmore.\r"), 33u, 1, l, PDOS_R_LINES);
    CHECK(n == 4 && strcmp((const char *)l[0], "Military Advisor:") == 0 && l[1][0] == 0u &&
              strcmp((const char *)l[2], "We need") == 0 && strcmp((const char *)l[3], "more.") == 0,
          "the core's '\\r' a break (an empty line kept), \"\\r\\n\" one, a final break no line (%d)", n);
    memset(x40, 'x', 40u);
    x40[40] = '\0';
    n = pdos_r_dos_wrap(U(x40), 40u, 1, l, PDOS_R_LINES);
    CHECK(n == 2 && strlen((const char *)l[0]) == 33u && strlen((const char *)l[1]) == 7u,
          "a word longer than the core's line cut where it passes 200 pixels (%d)", n);
    snprintf(t, sizeof t, "%s\nwant to Quit?\n", x40);
    n = pdos_r_dos_wrap(U(t), strlen(t), 1, l, PDOS_R_LINES);
    CHECK(n == 2 && strcmp((const char *)l[0], x40) == 0 && strcmp((const char *)l[1], "want to Quit?") == 0,
          "a hand-broken text (a line feed): its 240-pixel line kept whole, the final line feed no line (%d)", n);
    n = pdos_r_dos_wrap(U("One^ Two^Three ^ _Four  "), 24u, 1, l, PDOS_R_LINES);
    CHECK(n == 4 && strcmp((const char *)l[0], "One") == 0 && strcmp((const char *)l[1], "Two") == 0 &&
              strcmp((const char *)l[2], "Three") == 0 && strcmp((const char *)l[3], "Four") == 0,
          "'^' a forced break, the joining space dropped, another byte kept; leading '_' and spaces, trailing spaces "
          "dropped (%d: %s|%s|%s|%s)", n, l[0], l[1], l[2], l[3]);
    memset(t, 'y', 60u);
    t[60] = '\0';
    t[45] = '\n';
    n = pdos_r_dos_wrap(U(t), 60u, 1, l, PDOS_R_LINES);
    CHECK(n == 2 && strlen((const char *)l[0]) == 45u, "a hand-broken 270-pixel line kept (%d)", n);
    t[45] = 'y';
    t[50] = '\n';
    n = pdos_r_dos_wrap(U(t), 60u, 1, l, PDOS_R_LINES);
    CHECK(n == 3 && strlen((const char *)l[0]) == 45u && strlen((const char *)l[1]) == 5u,
          "a hand-broken line past D5b's 272 pixels still wrapped there (%d)", n);
    CHECK(pdos_r_dos_wrap(U("a\nb\nc\n"), 6u, 1, l, 2) == 2 && pdos_r_dos_wrap(U(""), 0u, 1, l, 4) == 0 &&
              pdos_r_dos_wrap(U("abc"), 3u, 1, l, 0) == 0 && pdos_r_dos_wrap(U("ab\0cd"), 5u, 1, l, 4) == 1,
          "max lines, an empty text, max 0, a NUL ending the text");
    pdos_r_spec_init(&s, 0x10u, PDOS_RK_BUILT, 0, 0);
    (void)pdos_r_spec_row(&s, U("Row"), 3u, 1, 0x21u, NULL, 0, 0);
    CHECK(pdos_r_spec_dos_lines(&s, U("Caf\xE9\rNext\t1"), 11u, 1) == 2 && s.nhdr == 2 && s.nrows == 1 &&
              strcmp((const char *)s.line[0], "Cafe") == 0 && strcmp((const char *)s.line[1], "Next 1") == 0 &&
              strcmp((const char *)s.line[2], " Row") == 0,
          "pdos_r_spec_dos_lines: folded (the '\\r' kept as a break), before the rows (%s|%s|%s)", s.line[0],
          s.line[1], s.line[2]);
}

/* the DOS string of registry table tab (its string i) up to its first line starting with ' ' (the items): the header
 * lines with their line feeds into hdr; the item lines' texts (after the ' ', up to the line feed) into rows */
static int dos_parts(int tab, uint32_t i, char *hdr, size_t hcap, char (*rows)[PDOS_R_LINE], int maxrows)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(tab, i, &len);
    uint32_t a = 0u;
    size_t h = 0u;
    int n = 0;
    if (t == NULL || len == 0u) {
        return -1;
    }
    hdr[0] = '\0';
    while (a < len) {
        uint32_t b = a;
        while (b < len && t[b] != 0x0Au) {
            b++;
        }
        if (b > a && t[a] == ' ') {
            if (n < maxrows && b - a - 1u < PDOS_R_LINE) {
                memcpy(rows[n], t + a + 1u, b - a - 1u);
                rows[n][b - a - 1u] = '\0';
            }
            n++;
        } else if (n == 0 && h + (b - a) + 2u < hcap) {
            memcpy(hdr + h, t + a, b - a);
            h += b - a;
            hdr[h++] = '\n';
            hdr[h] = '\0';
        }
        a = b + 1u;
    }
    return n;
}

/* the widest line of a spec set at (100, 80) on the N canvas in the current fonts, and its right - x */
static int16_t spec_width(PdosRSpec *s, int16_t *rx)
{
    const PdosMenuBox *b;
    int16_t w = -1;
    *rx = -1;
    fresh();
    if (pdos_r_set(s) == 0 && (b = pdos_r_box(s->id)) != NULL) {
        w = b->w;
        *rx = (int16_t)(b->right - b->x);
    }
    pdos_r_remove(s->id);
    return w;
}

/* extension D6fSc: the named boxes' DOS texts (the store's strings: no DOS byte here) and widths in DOS font 1 */
static void test_pair(void)
{
    static PdosRPair pt;
    static PdosRSpec s;
    static char rows[8][PDOS_R_LINE];
    static char hdr[256];
    static const char *const quit[2] = {"Keep playing", "Yes, Quit"};   /* the core's (1048:0278's) rows */
    static const char *const quit3[3] = {"Keep playing", "Yes, Quit", "More"};
    static const char *const rev[2] = {"No thanks.", "Yes, we need a new government."};
    static const char *const tax[3] = {"0% Tax, (60% Science)", "10% Tax, (50% Science)", "60% Tax, (0% Science)"};
    static const char *const lux[2] = {"0% Luxuries, (40% Science)", "40% Luxuries, (0% Science)"};
    static const char *const bad[2] = {"0% Tax, (60% Science)", "no numbers"};
    char want[PDOS_R_LINE];
    uint32_t l1 = 0u;
    uint32_t l2 = 0u;
    const uint8_t *s1;
    const uint8_t *s2;
    int16_t rx = 0;
    int16_t w;
    int n;
    int k;
    int ok;
    /* the quit question: DOS's header lines and rows (R:0403:38B6) for the core's two rows */
    n = dos_parts(PDOS_T_BOX_QUIT, 0u, hdr, sizeof hdr, rows, 8);
    CHECK(n == 2 && pdos_r_pair_text(PDOS_R_PAIR_QUIT, quit, 2, &pt) == 1 && pt.nrows == 2 &&
              strcmp((const char *)pt.hdr, hdr) == 0 && pt.nhdr == strlen(hdr) &&
              strcmp((const char *)pt.row[0], rows[0]) == 0 && strcmp((const char *)pt.row[1], rows[1]) == 0,
          "the quit question paired: DOS's header and rows (%d rows)", n);
    pdos_r_spec_init(&s, 0x700u, PDOS_RK_MENU, 100, 80);
    (void)pdos_r_spec_dos_lines(&s, pt.hdr, pt.nhdr, 0);
    for (k = 0; k < pt.nrows; k++) {
        (void)pdos_r_spec_row(&s, pt.row[k], strlen((const char *)pt.row[k]), 0, (uint16_t)(0x701u + k), NULL, k, 0);
    }
    CHECK(s.nhdr == 2 && s.nrows == 2 && strncmp(hdr, (const char *)s.line[0], strlen((const char *)s.line[0])) == 0 &&
              hdr[strlen((const char *)s.line[0])] == '\n',
          "the quit question's spec: DOS's two header lines (its hand breaks kept), two rows (%d, %d)", s.nhdr,
          s.nrows);
    pdos_glyph_fonts(NULL);                        /* DOS font 1 from the store */
    w = spec_width(&s, &rx);
    CHECK(w == 95 && rx == 103, "the quit question in DOS font 1: widest line 95 pixels, right = x + 103 (%d, %d)", w,
          rx);
    pdos_r_spec_init(&s, 0x700u, PDOS_RK_MENU, 100, 80);
    (void)pdos_r_spec_dos_lines(&s, U("Are you sure you want to quit?"), 30u, 1);
    w = spec_width(&s, &rx);
    CHECK(s.nhdr == 1 && w == 173 && rx == 181,
          "unpaired, the core's text is one line of 173 pixels (D6fS-b's box; the fallback keeps it) (%d, %d)", w, rx);
    CHECK(pdos_r_pair_text(PDOS_R_PAIR_QUIT, quit3, 3, &pt) == 0 && pt.nrows == 0 && pt.nhdr == 0u,
          "the quit question with three core rows: not paired");

    /* the revolution question: KING.TXT's section (R:0403:3547, R:1F4D:044F) */
    ok = pdos_r_pair_text(PDOS_R_PAIR_REV, rev, 2, &pt);
    CHECK(ok == 1 && pt.nrows == 2 && strcmp((const char *)pt.row[0], rev[0]) == 0 &&
              strcmp((const char *)pt.row[1], rev[1]) == 0,
          "the revolution question paired: KING.TXT's rows (the core's words)");
    pdos_r_spec_init(&s, 0x710u, PDOS_RK_MENU, 64, 80);
    (void)pdos_r_spec_dos_lines(&s, pt.hdr, pt.nhdr, 0);
    w = spec_width(&s, &rx);
    CHECK(s.nhdr == 1 && w == 216 && rx == 224,
          "the revolution question's DOS line kept whole: 216 pixels, wider than the fallback's 200 (%d, %d, %d)",
          s.nhdr, w, rx);
    pdos_r_spec_init(&s, 0x710u, PDOS_RK_MENU, 64, 80);
    (void)pdos_r_spec_dos_lines(&s, pt.hdr, pt.nhdr - 1u, 0);   /* without its line feed: as the core's text */
    CHECK(s.nhdr == 2, "the same line as the core's text would wrap at 200 pixels (%d lines)", s.nhdr);
    pdos_glyph_fonts(&g_set);

    /* the tax and luxuries rate menus: DOS's header and row texts, the core's numbers in DOS's slots */
    n = dos_parts(PDOS_T_BOX_RATES, 0u, hdr, sizeof hdr, rows, 8);
    s1 = pdos_table_str(PDOS_T_BOX_RATES, 1u, &l1);
    s2 = pdos_table_str(PDOS_T_BOX_RATES, 2u, &l2);
    ok = pdos_r_pair_text(PDOS_R_PAIR_TAX, tax, 3, &pt);
    CHECK(n == 1 && rows[0][0] == '\0' && s1 != NULL && s2 != NULL && ok == 1 && pt.nrows == 3 &&
              strcmp((const char *)pt.hdr, hdr) == 0,
          "the tax menu paired: DOS's header (%d, %d)", n, ok);
    for (k = 0; k < 3 && ok; k++) {
        static const char *const a[3] = {"0", "10", "60"};
        static const char *const b[3] = {"60", "50", "0"};
        uint32_t m2 = 0u;
        while (m2 < l2 && s2[m2] != 0x0Au) {
            m2++;
        }
        snprintf(want, sizeof want, "%s%.*s%s%.*s", a[k], (int)l1, (const char *)s1, b[k], (int)m2, (const char *)s2);
        CHECK(strcmp((const char *)pt.row[k], want) == 0, "tax row %d: DOS's texts around the core's numbers", k);
    }
    n = dos_parts(PDOS_T_BOX_RATES, 3u, hdr, sizeof hdr, rows, 8);
    s1 = pdos_table_str(PDOS_T_BOX_RATES, 4u, &l1);
    ok = pdos_r_pair_text(PDOS_R_PAIR_LUX, lux, 2, &pt);
    CHECK(n == 1 && ok == 1 && pt.nrows == 2 && strcmp((const char *)pt.hdr, hdr) == 0 && s1 != NULL &&
              strncmp((const char *)pt.row[1], "40", 2u) == 0 && memcmp(pt.row[1] + 2, s1, l1) == 0 &&
              pt.row[1][2u + l1] == '0',
          "the luxuries menu paired: DOS's header, its row texts around the core's numbers");
    CHECK(pdos_r_pair_text(PDOS_R_PAIR_TAX, bad, 2, &pt) == 0 && pt.nrows == 0 &&
              pdos_r_pair_text(PDOS_R_PAIR_NONE, quit, 2, &pt) == 0 && pdos_r_pair_text(99, quit, 2, &pt) == 0 &&
              pdos_r_pair_text(PDOS_R_PAIR_QUIT, quit, 0, &pt) == 0,
          "not paired: a core row without two numbers, no pairing, an unknown one, no rows");
    fresh();
}

/* ---- extension D6fSd: the section texts and the DOS places ---- */
/* the test's own reading of DOS section name of file (through the store: no DOS byte here): its records joined, the five
 * tokens replaced by vals (folded), each '^' a space and the byte after it a line feed (FORMATS 3.3, R:1F4D:0000); split
 * as R:1D05:0475 takes a box text: the header lines (each with its line feed) into hdr, the items (a line starting with
 * ' ' or '_') without that byte and their trailing spaces into rows.  The item count; -1 when the section is missing */
static int ref_section(int file, const char *name, const char *const vals[PDOS_R_SRC_TOKENS], char *hdr, size_t hcap,
                       char (*rows)[PDOS_R_LINE], int maxrows)
{
    static const char *const tok[PDOS_R_SRC_TOKENS] = {"$US", "$THEM", "$BUCKS", "$RPLC1", "$RPLC2"};
    static char t[2048];
    char nm[40];
    const uint8_t *sec = NULL;
    uint32_t sl = 0u;
    size_t n;
    size_t i;
    size_t h = 0u;
    size_t a = 0u;
    int k;
    int nr = 0;
    snprintf(nm, sizeof nm, "*%s", name);
    if (pdos_text_section(file, nm, &sec, &sl) < 0 || sec == NULL || sl + 1u > sizeof t) {
        return -1;
    }
    memcpy(t, sec, sl);
    t[sl] = '\0';
    for (k = 0; k < PDOS_R_SRC_TOKENS; k++) {
        uint8_t v[96];
        char *q;
        const char *src = vals != NULL && vals[k] != NULL ? vals[k] : "";
        (void)pdos_fold(U(src), strlen(src), v, sizeof v);
        while ((q = strstr(t, tok[k])) != NULL) {
            size_t tl = strlen(tok[k]);
            size_t vl = strlen((const char *)v);
            size_t rest = strlen(q + tl);
            if ((size_t)(q - t) + vl + rest + 1u > sizeof t) {
                return -1;
            }
            memmove(q + vl, q + tl, rest + 1u);
            memcpy(q, v, vl);
        }
    }
    n = strlen(t);
    for (i = 0u; i < n; i++) {
        if (t[i] == '^') {
            t[i] = ' ';
            if (i + 1u < n) {
                t[++i] = '\n';
            }
        }
    }
    hdr[0] = '\0';
    while (a < n) {
        size_t b = a;
        while (b < n && t[b] != '\n') {
            b++;
        }
        if (b > a && (t[a] == ' ' || t[a] == '_')) {
            size_t e = b;
            while (e > a + 1u && t[e - 1u] == ' ') {
                e--;
            }
            if (nr < maxrows && e - a - 1u < PDOS_R_LINE) {
                memcpy(rows[nr], t + a + 1u, e - a - 1u);
                rows[nr][e - a - 1u] = '\0';
            }
            nr++;
        } else if (nr == 0 && h + (b - a) + 2u < hcap) {
            memcpy(hdr + h, t + a, b - a);
            h += b - a;
            hdr[h++] = '\n';
            hdr[h] = '\0';
        }
        a = b + 1u;
    }
    return nr;
}

/* s noted as the probes note a text: LoadTextResource's entry (prefix, name), SubstituteTextTokens's exit (vals) */
static void src_note(PdosRSrc *s, const char *prefix, const char *name, const char *const vals[PDOS_R_SRC_TOKENS])
{
    static uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR];
    int k;
    memset(par, 0, sizeof par);
    for (k = 0; k < PDOS_R_SRC_TOKENS; k++) {
        if (vals != NULL && vals[k] != NULL) {
            size_t n = strlen(vals[k]);
            memcpy(par + (size_t)k * PDOS_R_SRC_PAR, vals[k], n < PDOS_R_SRC_PAR ? n : PDOS_R_SRC_PAR);
        }
    }
    pdos_r_src_load(s, prefix, name);
    pdos_r_src_tokens(s, par);
}

/* one section paired against the reference: 1 when equal (header and rows), else 0 with a diagnostic */
static int pair_eq(const char *prefix, int file, const char *name, const char *const vals[PDOS_R_SRC_TOKENS],
                   const char *suffix, int *nitems)
{
    static PdosRSrc s;
    static PdosRPair pt;
    static char rows[PDOS_R_ROWS][PDOS_R_LINE];
    static char hdr[PDOS_R_PAIR_HDR + 64];
    int n = ref_section(file, name, vals, hdr, sizeof hdr, rows, PDOS_R_ROWS);
    int k;
    *nitems = n;
    if (n < 0) {
        return 0;
    }
    if (suffix != NULL) {
        size_t h = strlen(hdr);
        snprintf(hdr + h, sizeof hdr - h, "%s\n", suffix);
    }
    src_note(&s, prefix, name, vals);
    if (pdos_r_pair_section(&s, suffix != NULL ? U(suffix) : NULL, suffix != NULL ? strlen(suffix) : 0u, n, &pt) != 1 ||
        pt.nrows != n || strcmp((const char *)pt.hdr, hdr) != 0 || pt.nhdr != strlen(hdr)) {
        return 0;
    }
    for (k = 0; k < n; k++) {
        if (strcmp((const char *)pt.row[k], rows[k]) != 0) {
            return 0;
        }
    }
    return 1;
}

static void test_section(void)
{
    /* the KING texts the core shows through ShowTextDialog (template 136): FoundCity, ProcessCityDisaster, ResolveCombat,
       ProcessGameTurn (2), RunPalaceImprovement, HoldDiplomaticAudience's refusals (2), StartCivilWar's ESCHISM,
       CreateUnit, MoveCivUnits' revolution question (StartCivilWar's SCHISM is in neither file: below) */
    static const char *const king[16] = {"PMAX", "D1", "D2", "D3", "D4", "D5", "D6", "LEADER", "TAXES", "FAME",
                                         "PALACE", "PROVOKE", "RID", "ESCHISM", "UMAX", "REV"};
    static const int king_items[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 2};
    static const char *const err[12] = {"ADDCITY", "AMPHIB", "FIGHTER", "FUEL", "NOIRR", "NOMINE", "NOWATER", "OCCUPY",
                                        "PILLAGE", "SETTLERS", "TRIREME", "ZOC"};
    static const char *const vals[PDOS_R_SRC_TOKENS] = {"Romans", "Greeks", "150", "Babylon", "Caf\xE9"};
    static const char *const rev[2] = {"No thanks.", "Yes, we need a new government."};
    static uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR];
    static uint8_t lng[1400];
    static PdosRSrc s;
    static PdosRPair pt;
    static PdosRPair pr;
    int good = 0;
    int items_ok = 0;
    int n = 0;
    int i;
    /* the source: the store's files are the registry's (pdos_assets_open checks each pinned file's SHA-256) */
    CHECK(pdos_assets_status() == PDOS_OK && pdos_file_id("KING.TXT") == PDOS_F_KING_TXT &&
              pdos_file_id("ERROR.TXT") == PDOS_F_ERROR_TXT && pdos_r_src_file("KNG") == PDOS_F_KING_TXT &&
              pdos_r_src_file("ERR") == PDOS_F_ERROR_TXT && pdos_r_src_file("HLP") == PDOS_F_HELP_TXT &&
              pdos_r_src_file("MAK") == PDOS_F_PRODUCE_TXT && pdos_r_src_file("XYZ") == -1 &&
              pdos_r_src_file("kng") == -1 && pdos_r_src_file(NULL) == -1,
          "the prefixes' DOS files (KNG KING.TXT, ERR ERROR.TXT, HLP HELP.TXT, MAK PRODUCE.TXT), the registry's");

    /* the probes' state: the load notes the name, the substitution the core's values */
    pdos_r_src_load(&s, "KNG", "PALACE");
    CHECK(s.state == 1u && s.file == PDOS_F_KING_TXT && strcmp(s.name, "PALACE") == 0 &&
              pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 0 && pt.nhdr == 0u,
          "LoadTextResource(\"KNG\", \"PALACE\"): the name noted, not paired before the substitution");
    memset(par, 'x', sizeof par);                 /* slot 0 without a NUL: cut at 31 bytes */
    memcpy(par + PDOS_R_SRC_PAR, "Greeks", 7u);
    memset(par + 2u * PDOS_R_SRC_PAR, 0, 3u * PDOS_R_SRC_PAR);
    pdos_r_src_tokens(&s, par);
    CHECK(s.state == 2u && strlen(s.par[0]) == PDOS_R_SRC_PAR - 1u && strcmp(s.par[1], "Greeks") == 0 &&
              s.par[2][0] == '\0' && pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 1,
          "SubstituteTextTokens's exit: the core's values (a value without its NUL cut at 31), paired");
    pdos_r_src_tokens(&s, par);
    CHECK(s.state == 0u && pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 0,
          "a second substitution without a load (ChooseCityProduction's): the noted text is no longer the core's");
    pdos_r_src_tokens(&s, par);
    CHECK(s.state == 0u, "a substitution without any load: nothing");
    pdos_r_src_load(&s, "KNG", "ABCDEFGHIJKLMNOPQRSTUVWX");   /* 24 characters: no room for the NUL */
    CHECK(s.state == 1u && s.file == -1 && s.name[0] == '\0', "a name too long: unpaired");
    pdos_r_src_load(&s, "KNG", "");
    CHECK(s.file == -1, "no name: unpaired");
    src_note(&s, "XYZ", "PALACE", vals);
    CHECK(s.state == 2u && s.file == -1 && pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 0,
          "another prefix: unpaired (the core's text by D6fSc's line rule)");

    /* the 16 KING sections and ERROR.TXT's 12 against the test's reading of the DOS file */
    for (i = 0; i < 16; i++) {
        int ni = -1;
        if (pair_eq("KNG", PDOS_F_KING_TXT, king[i], vals, NULL, &ni)) {
            good++;
        } else {
            printf("  KING.TXT %s: not equal (%d items)\n", king[i], ni);
        }
        items_ok += ni == king_items[i];
    }
    CHECK(good == 16 && items_ok == 16,
          "16 KING.TXT sections paired: DOS's breaks, words, capitals and items, the core's token values (%d, %d)", good,
          items_ok);
    good = 0;
    for (i = 0; i < 12; i++) {
        int ni = -1;
        if (pair_eq("ERR", PDOS_F_ERROR_TXT, err[i], vals, NULL, &ni) && ni == 0) {
            good++;
        } else {
            printf("  ERROR.TXT %s: not equal (%d items)\n", err[i], ni);
        }
    }
    CHECK(good == 12, "ERROR.TXT's 12 sections paired (%d)", good);
    src_note(&s, "KNG", "D1", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 1 && strstr((const char *)pt.hdr, "Babylon") != NULL &&
              strstr((const char *)pt.hdr, "$RPLC1") == NULL,
          "D1: the core's city name in DOS's $RPLC1 slot");
    src_note(&s, "KNG", "ESCHISM", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 1 && strstr((const char *)pt.hdr, "Romans") != NULL &&
              strstr((const char *)pt.hdr, "Greeks") != NULL && strchr((const char *)pt.hdr, '$') == NULL,
          "ESCHISM: the core's two names in $US and $THEM");
    {
        static const char *const v2[PDOS_R_SRC_TOKENS] = {"Caf\xE9", NULL, NULL, "Babylon", NULL};
        CHECK(pair_eq("KNG", PDOS_F_KING_TXT, "D5", v2, NULL, &n) && n == 0, "D5: a Windows-1252 value folded");
    }

    /* the revolution question: the same as D6fSc's pairing (R:0403:3547's section) */
    src_note(&s, "KNG", "REV", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 2, &pt) == 1 && pdos_r_pair_text(PDOS_R_PAIR_REV, rev, 2, &pr) == 1 &&
              pt.nhdr == pr.nhdr && memcmp(pt.hdr, pr.hdr, pt.nhdr) == 0 && pt.nrows == 2 &&
              strcmp((const char *)pt.row[0], (const char *)pr.row[0]) == 0 &&
              strcmp((const char *)pt.row[1], (const char *)pr.row[1]) == 0,
          "REV by its name: the same header and rows as D6fSc's revolution question");

    /* D4: what the core appends (no separator in the core's text) on its own line */
    CHECK(pair_eq("KNG", PDOS_F_KING_TXT, "D4", vals, "Citizens demand GRANARY.", &n) && n == 0,
          "D4 with the core's suffix: DOS's lines, then the suffix on its own line");
    src_note(&s, "KNG", "D4", vals);
    CHECK(pdos_r_pair_section(&s, U("One\r\nTwo\rThree"), 14u, 0, &pt) == 1 &&
              strstr((const char *)pt.hdr, "\nOne\nTwo\nThree\n") != NULL,
          "a suffix's CR, LF and CR LF: one line break each");
    memset(lng, 'a', sizeof lng);
    CHECK(pdos_r_pair_section(&s, lng, sizeof lng, 0, &pt) == 0 && pt.nhdr == 0u && pt.nrows == 0,
          "a suffix too long: the fallback");
    CHECK(pdos_r_pair_section(&s, U("\r _Item"), 7u, 0, &pt) == 0,
          "a suffix that adds an item: DOS's item count not the core's (the fallback)");

    /* the fallbacks: no DOS section, DOS's item count not the core's */
    src_note(&s, "KNG", "SCHISM", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 0, &pt) == 0,
          "SCHISM (StartCivilWar's, in neither file: the core's text is empty): no DOS section, the fallback");
    src_note(&s, "KNG", "THREAT1", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 1, &pt) == 0, "THREAT1 (Windows only): no DOS section, the fallback");
    src_note(&s, "KNG", "THREAT2", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 1, &pt) == 0, "THREAT2 (Windows only): the fallback");
    src_note(&s, "KNG", "THREAT", vals);
    n = ref_section(PDOS_F_KING_TXT, "THREAT", vals, (char *)lng, sizeof lng, NULL, 0);
    CHECK(n == 3 && pdos_r_pair_section(&s, NULL, 0u, 1, &pt) == 0 && pdos_r_pair_section(&s, NULL, 0u, 3, &pt) == 1,
          "THREAT: DOS's three items against the core's one: the fallback (%d)", n);
    src_note(&s, "KNG", "REV", vals);
    CHECK(pdos_r_pair_section(&s, NULL, 0u, 1, &pt) == 0 && pdos_r_pair_section(&s, NULL, 0u, 3, &pt) == 0 &&
              pdos_r_pair_section(&s, NULL, 0u, PDOS_R_ROWS + 1, &pt) == 0 &&
              pdos_r_pair_section(&s, NULL, 0u, -1, &pt) == 0 && pdos_r_pair_section(&s, NULL, 0u, 2, NULL) == 0 &&
              pdos_r_pair_section(NULL, NULL, 0u, 2, &pt) == 0,
          "REV with one or three rows, too many, negative; no output; no source: the fallback");
    fresh();
}

/* the leader messages (D7k's boxes, template 142; ShowLeaderMessage 1160:328E after LoadKingText): the same section
 * rule, drawn in the leader font (8 + LEADER_FONT[tribe], 10 -> 3) */
static void test_leader_sections(void)
{
    static const char *const sec[22] = {"CANCEL", "CRUSADE", "EXCHANGE", "GIVECASH", "GIVECIV", "GROVEL", "HELPME",
                                        "MERCENARY", "PEACE", "TAKECIV", "TRIBUTE", "ATTITUDE", "ATWAR", "GAPE",
                                        "GIVEMORE", "MOBILIZE", "NOCONTACT", "PROVOKE", "REJECT", "RID", "TREATY",
                                        "UNFORTUNATE"};
    /* the core's names in the slots (a civilization, a leader, a city, an amount), then every letter and digit and the
       punctuation the core's names use */
    static const char *const vals[2][PDOS_R_SRC_TOKENS] = {
        {"Zulus", "Romans", "150", "Shaka", "Zimbabwe"},
        {"ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz", "0123456789", "M.Gandhi O'Neil-Tse", "Caf\xE9"}};
    static PdosRSrc s;
    static PdosRPair pt;
    int fonts[PDOS_FONT_MAX + 1];
    int nf = 0;
    int good = 0;
    int items_ok = 0;
    int miss = 0;
    int fonts_ok = 1;
    int t;
    int i;
    int v;
    memset(fonts, 0, sizeof fonts);
    for (t = 0; t < 16; t++) {                    /* PDOS_LEADER_TRIBES: LEADER_FONT by tribe id 0..15 */
        int f = pdos_leader_font(pdos_table_u8(PDOS_T_LEADER_FONT, (uint32_t)t));
        int k;
        int seen = 0;
        if (f < 1 || f > pdos_font_count()) {
            fonts_ok = 0;
            continue;
        }
        for (k = 0; k < nf; k++) {
            seen |= fonts[k] == f;
        }
        if (!seen) {
            fonts[nf++] = f;
        }
    }
    CHECK(fonts_ok && nf >= 1, "the leader fonts of the 16 tribes: %d distinct, each a DOS font", nf);
    for (v = 0; v < 2; v++) {
        for (i = 0; i < 22; i++) {
            int ni = -1;
            int k;
            int f;
            if (pair_eq("KNG", PDOS_F_KING_TXT, sec[i], vals[v], NULL, &ni)) {
                good++;
            } else {
                printf("  KING.TXT %s: not equal (%d items)\n", sec[i], ni);
            }
            items_ok += ni == (i < 11 ? 2 : 0);
            src_note(&s, "KNG", sec[i], vals[v]);
            if (pdos_r_pair_section(&s, NULL, 0u, ni, &pt) != 1) {
                continue;
            }
            for (f = 0; f < nf; f++) {
                int m = pdos_r_glyph_missing(pt.hdr, (size_t)pt.nhdr, fonts[f]);
                for (k = 0; k < pt.nrows; k++) {
                    m += pdos_r_glyph_missing(pt.row[k], sizeof pt.row[k], fonts[f]);
                }
                if (m != 0) {
                    printf("  KING.TXT %s: %d bytes without a glyph in font %d\n", sec[i], m, fonts[f]);
                }
                miss += m;
            }
        }
    }
    CHECK(good == 44 && items_ok == 44,
          "22 leader sections paired twice (the core's names; every letter and digit): DOS's text, its items as the "
          "core's (11 with two, 11 none) (%d, %d)", good, items_ok);
    CHECK(miss == 0, "every byte of the 22 paired leader texts drawn in each leader font (%d without a glyph)", miss);
    CHECK(pdos_r_glyph_missing(U("A \n\rA"), 5u, fonts[0]) == 0 && pdos_r_glyph_missing(U("A\x80\xFF"), 3u, fonts[0]) == 2 &&
              pdos_r_glyph_missing(U("AA"), 1u, 0) == 1 && pdos_r_glyph_missing(NULL, 4u, fonts[0]) == 0 &&
              pdos_r_glyph_missing(U("A\0A"), 3u, fonts[0]) == 0,
          "the glyph count: breaks and spaces drawn, 80h and above not (G#4), no font none, stops at the NUL");
    src_note(&s, "KNG", "THREAT", vals[0]);
    CHECK(pdos_r_pair_section(&s, U("_One_Two"), 8u, 3, &pt) == 0 && pdos_r_pair_section(&s, NULL, 0u, 1, &pt) == 0,
          "THREAT with items appended after its text, or with one row (DOS's three items): the fallback, D7k's text");
    fresh();
}

/* the DOS places: the DOS map view's origin (80, 8) at the map window's client origin, scale 2, then the clamp */
/* extension D7g2 (the orchestrator's direction of 2026-10-18): the private element ids on the A canvas (outside the
 * window and menu handles) are distinct: the menu bar, the drop-downs' levels 0..7, the underlay, the held
 * recommendation, D7n's explosion (PDOS_R_HELD_ID and PDOS_APLAY_NUKE_ID were both 0xFF30) and D7i's newspaper;
 * a unit that adds one extends the list */
static void test_a_ids(void)
{
    uint16_t ids[24];
    int n = 0;
    int i;
    int j;
    int dup = 0;
    int low = 0;
    ids[n++] = PDOS_R_BAR_ID;
    for (i = 0; i <= 7; i++) {
        ids[n++] = (uint16_t)(PDOS_R_DROP_ID + (unsigned)i);
    }
    ids[n++] = PDOS_R_COVER_ID;
    ids[n++] = PDOS_R_HELD_ID;
    ids[n++] = PDOS_APLAY_NUKE_ID;
    ids[n++] = PDOS_NEWS_STRIP_ID;                /* D7i's newspaper */
    ids[n++] = PDOS_NEWS_EDGE_ID;
    ids[n++] = PDOS_NEWS_BOX_ID;
    ids[n++] = PDOS_PEDIA_COVER_N_ID;             /* D7h2's page covers (the city layer, the A canvas) */
    ids[n++] = PDOS_PEDIA_COVER_A_ID;
    for (i = 0; i < n; i++) {
        low += ids[i] < 0xFF00u;
        for (j = 0; j < i; j++) {
            dup += ids[i] == ids[j];
        }
    }
    CHECK(n == 17 && dup == 0 && low == 0, "the A canvas's private element ids: %d, all distinct (%d equal pairs) and "
          "from FF00h (%d below)", n, dup, low);
}

static void test_dos_place(void)
{
    static PdosRSpec s;
    PdosRPlace pl;
    int32_t ax = 0;
    int32_t ay = 0;
    int32_t ex = -1;
    int32_t ey = -1;
    int ok = 1;
    pdos_r_dos_place(PDOS_R_QUIT_X, PDOS_R_QUIT_Y, 171, 40, &ax, &ay);
    ok = ax == 211 && ay == 184;
    CHECK(ok && PDOS_R_QUIT_X == 100 && PDOS_R_QUIT_Y == 80,
          "the quit question's (100, 80) at the client origin (171, 40): (211, 184) (%d, %d)", (int)ax, (int)ay);
    pdos_r_dos_place(100, 80, 0, 0, &ax, &ay);
    CHECK(ax == 40 && ay == 144, "the tax rate menu's (100, 80) at client (0, 0): (40, 144)");
    pdos_r_dos_place(64, 80, 171, 40, &ax, &ay);
    CHECK(ax == 139 && ay == 184, "the revolution question's (64, 80): (139, 184)");
    pdos_r_dos_place(20, 16, 171, 40, &ax, &ay);
    CHECK(ax == 51 && ay == 56, "the palace's (20, 16): (51, 56)");
    pdos_r_dos_place(8, 0xA8 - 3 * 8, 171, 40, &ax, &ay);
    CHECK(ax == 27 && ay == 312, "1170:286F's (8, 168 - 8 x 3): (27, 312)");
    pdos_r_dos_place(80, 8, 171, 40, &ax, &ay);
    CHECK(ax == 171 && ay == 40, "the map view's origin at the client origin");
    pdos_r_dos_place(80, 8, 5, 6, NULL, NULL);    /* no outputs: nothing written */

    /* the clamp: a box at its DOS place moved inside the canvas */
    fresh();
    framed_spec(&s);
    memset(&pl, 0, sizeof pl);
    pl.cw = 640;
    pl.ch = 400;
    pdos_r_dos_place(PDOS_R_QUIT_X, PDOS_R_QUIT_Y, 171, 40, &pl.x, &pl.y);
    CHECK(pdos_r_set_at(&s, &pl) == 0 && pdos_r_surface(g_id, &ex, &ey) != NULL && ex == 211 && ey == 184,
          "the box at the quit question's DOS place (211, 184)");
    pdos_r_dos_place(300, 190, 171, 40, &pl.x, &pl.y);
    CHECK(pl.x == 611 && pl.y == 404 && pdos_r_place(g_id, &pl) == 0 && pdos_r_surface(g_id, &ex, &ey) != NULL &&
              ex == 640 - 70 && ey == 400 - 66,
          "DOS (300, 190) passes the canvas's right and bottom edges: moved left and up (%d, %d)", (int)ex, (int)ey);
    pdos_r_dos_place(20, 0, 0, 0, &pl.x, &pl.y);
    CHECK(pl.x == -120 && pl.y == -16 && pdos_r_place(g_id, &pl) == 0 && pdos_r_surface(g_id, &ex, &ey) != NULL &&
              ex == 0 && ey == 0,
          "left of and above the canvas: at its top-left (%d, %d)", (int)ex, (int)ey);
    pdos_r_remove(g_id);
    CHECK(pdos_r_count() == 0, "removed");
}
/* ---- end of extension D6fSd ---- */

/* ---- extension D7g: the science advisor's texts and the recommendation's flow ------------------------------- */
/* string k of SCIENCE_TEXTS appended to out (NUL-terminated at cap); its length */
static size_t sci_cat(char *out, size_t cap, int k)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(PDOS_T_SCIENCE_TEXTS, (uint32_t)k, &len);
    size_t o = strlen(out);
    if (t != NULL && o + len < cap) {
        memcpy(out + o, t, len);
        out[o + len] = '\0';
    }
    return t != NULL ? len : 0u;
}

/* string k's first line (up to its line feed) */
static size_t sci_first(char *out, size_t cap, int k)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table_str(PDOS_T_SCIENCE_TEXTS, (uint32_t)k, &len);
    size_t n = 0u;
    out[0] = '\0';
    while (t != NULL && n < len && t[n] != 0x0Au && n + 1u < cap) {
        out[n] = (char)t[n];
        n++;
    }
    out[n] = '\0';
    return n;
}

/* record r's name of a registered record table (rec bytes a record) */
static void rec_name(int tab, uint32_t rec, uint32_t r, char *out, size_t cap)
{
    uint32_t len = 0u;
    const uint8_t *t = pdos_table(tab, &len);
    size_t n = 0u;
    out[0] = '\0';
    if (t == NULL || (r + 1u) * rec > len) {
        return;
    }
    while (n < rec && t[r * rec + n] != 0u && n + 1u < cap) {
        out[n] = (char)t[r * rec + n];
        n++;
    }
    out[n] = '\0';
}

static void cut_after_lf(char *t)
{
    size_t n = strlen(t);
    while (n > 0u && t[n - 1u] != '\n') {
        n--;
    }
    t[n] = '\0';
}

static void test_science(void)
{
    static PdosRPair pt;
    static char want[1024];
    static char core[1024];
    char wise[64];
    char sci[64];
    char a0[32];
    char a1[32];
    char a2[32];
    char impr[40];
    char build[40];
    char stop[16];
    char pre[96];
    char the_a0[48];
    char title[128];
    const char *rows[3];
    size_t dn = 0u;
    const uint8_t *d;
    uint32_t len = 0u;
    const uint8_t *t0;
    uint32_t i;
    size_t pn = 0u;
    int nn = -1;
    int ok;
    /* the DOS names (ADVANCE_NAMES' records 0..2, 22 bytes each; R:0ADE:1A28) and an improvement (IMPR_RECORDS'
       record 0, 30 bytes, improvement 1) */
    rec_name(PDOS_T_ADVANCE_NAMES, 0x16u, 0u, a0, sizeof a0);
    rec_name(PDOS_T_ADVANCE_NAMES, 0x16u, 1u, a1, sizeof a1);
    rec_name(PDOS_T_ADVANCE_NAMES, 0x16u, 2u, a2, sizeof a2);
    rec_name(PDOS_T_IMPR_RECORDS, 0x1Eu, 0u, impr, sizeof impr);
    CHECK(a0[0] != '\0' && a1[0] != '\0' && a2[0] != '\0' && impr[0] != '\0', "the store's names");
    snprintf(the_a0, sizeof the_a0, "The %s", a0);
    d = pdos_r_dos_advance((const uint8_t *)a1, strlen(a1), &dn);
    ok = d != NULL && dn == strlen(a1) && memcmp(d, a1, dn) == 0;
    d = pdos_r_dos_advance((const uint8_t *)the_a0, strlen(the_a0), &dn);
    ok = ok && d != NULL && dn == strlen(a0) && memcmp(d, a0, dn) == 0;
    CHECK(ok && pdos_r_dos_advance((const uint8_t *)"Zq unknown", 10u, &dn) == NULL &&
              pdos_r_dos_advance((const uint8_t *)a0, 0u, &dn) == NULL,
          "pdos_r_dos_advance: the same name, \"The \" + a DOS name to that name, none for an unknown name");

    /* the research choice (R:0ADE:1B3D..1B75): DOS's header with the core's word, the rows by DOS name */
    (void)sci_first(wise, sizeof wise, 7);
    (void)sci_first(sci, sizeof sci, 6);
    snprintf(title, sizeof title, "Which way, our %s?_", wise);
    rows[0] = the_a0;
    rows[1] = a1;
    rows[2] = "Zq unknown";
    want[0] = '\0';
    (void)sci_cat(want, sizeof want, 5);
    (void)sci_cat(want, sizeof want, 7);
    (void)sci_cat(want, sizeof want, 8);
    cut_after_lf(want);
    CHECK(pdos_r_science_text(title, strlen(title), rows, 3, &pt) == 1 && pt.nrows == 3 &&
              strcmp((const char *)pt.hdr, want) == 0 && pt.nhdr == strlen(want) && want[0] != '\0' &&
              strcmp((const char *)pt.row[0], a0) == 0 && strcmp((const char *)pt.row[1], a1) == 0 &&
              strcmp((const char *)pt.row[2], "Zq unknown") == 0,
          "the research choice: DOS's header lines with the core's \"wise men\", cut after the last line feed (%u "
          "bytes); the advances by their DOS names, an unknown one kept", (unsigned)pt.nhdr);
    snprintf(title, sizeof title, "Our %s ask", sci);
    want[0] = '\0';
    (void)sci_cat(want, sizeof want, 5);
    (void)sci_cat(want, sizeof want, 6);
    (void)sci_cat(want, sizeof want, 8);
    cut_after_lf(want);
    CHECK(pdos_r_science_text(title, strlen(title), rows, 1, &pt) == 1 && strcmp((const char *)pt.hdr, want) == 0 &&
              pt.nrows == 1,
          "and with the core's \"scientists\" DOS's other word (R:0ADE:1B4D..1B68)");
    CHECK(pdos_r_science_text("Pick one", 8u, rows, 2, &pt) == 0 && pt.nrows == 0 && pt.nhdr == 0u &&
              pdos_r_science_text(title, strlen(title), rows, 0, &pt) == 0 &&
              pdos_r_science_text(title, strlen(title), NULL, 2, &pt) == 0,
          "not paired: a title with neither word, no rows");

    /* the recommendation (R:0ADE:1A18..1AFE): the core's text into DOS's */
    t0 = pdos_table_str(PDOS_T_SCIENCE_TEXTS, 0u, &len);
    for (i = 0u; t0 != NULL && i < len && t0[i] != 0x0Au; i++) {
    }
    for (i++; t0 != NULL && i < len && pn + 1u < sizeof pre; i++) {
        pre[pn++] = t0[i] == 0x0Au ? ' ' : (char)t0[i];
    }
    pre[pn] = '\0';
    (void)sci_first(build, sizeof build, 2);
    (void)sci_first(stop, sizeof stop, 1);
    for (i = 0u; build[i] != '\0'; i++) {
        build[i] = (char)(build[i] >= 'A' && build[i] <= 'Z' ? build[i] + 32 : build[i]);   /* the core's lower case */
    }
    snprintf(core, sizeof core, "%s%s %s\r   - Zqunit\r   - %s", pre, the_a0, build, impr);
    want[0] = '\0';
    (void)sci_cat(want, sizeof want, 0);
    snprintf(want + strlen(want), sizeof want - strlen(want), "%s", a0);
    (void)sci_cat(want, sizeof want, 1);
    (void)sci_cat(want, sizeof want, 2);
    snprintf(want + strlen(want), sizeof want - strlen(want), "Zqunit");
    (void)sci_cat(want, sizeof want, 3);
    snprintf(want + strlen(want), sizeof want - strlen(want), "%s", impr);
    (void)sci_cat(want, sizeof want, 4);
    cut_after_lf(want);
    CHECK(pn > 0u && build[0] != '\0' && pdos_r_advice_text(core, strlen(core), &pt, &nn) == 1 && nn == 2 &&
              strcmp((const char *)pt.hdr, want) == 0 && pt.nhdr == strlen(want),
          "the recommendation: DOS's \"Science Advisor:\" text, the advance by its DOS name, the unit's and the "
          "improvement's separators, cut after the last line feed (%d names)", nn);
    snprintf(core, sizeof core, "%s%s%s", pre, a2, stop);
    want[0] = '\0';
    (void)sci_cat(want, sizeof want, 0);
    snprintf(want + strlen(want), sizeof want - strlen(want), "%s", a2);
    (void)sci_cat(want, sizeof want, 1);
    cut_after_lf(want);
    CHECK(pdos_r_advice_text(core, strlen(core), &pt, &nn) == 1 && nn == 0 && strcmp((const char *)pt.hdr, want) == 0,
          "and with nothing to build: the advance and DOS's stop (R:0ADE:1A62..1A9A)");
    snprintf(core, sizeof core, "%s%s %s\r   - \r", pre, a2, build);
    ok = pdos_r_advice_text(core, strlen(core), &pt, &nn) == 0 && pt.nhdr == 0u;
    snprintf(core, sizeof core, "%s%s", pre, a2);
    ok = ok && pdos_r_advice_text(core, strlen(core), &pt, &nn) == 0;
    ok = ok && pdos_r_advice_text("Hello there.", 12u, &pt, &nn) == 0 && nn == 0;
    CHECK(ok, "not paired: an empty name, no stop and no build line, another opening");

    /* the Escape rule: the research choice's -1 is its first advance */
    CHECK(pdos_r_escape_item(PDOS_R_ESC_FIRST, 3) == 0 && pdos_r_escape_item(PDOS_R_ESC_FIRST, -1) == 0,
          "Escape on the research choice: item 0 (R:0ADE:1C8A..1C90)");
}

static void test_advice_flow(void)
{
    PdosRAdvice a;
    HostEvent ev[4];
    int n;
    pdos_r_advice_reset(&a);
    CHECK(a.state == PDOS_R_ADV_IDLE && pdos_r_advice_post(&a, 1, 1, 0x136u, ev, 4) == 0 &&
              pdos_r_advice_std_exit(&a) == 0 && pdos_r_advice_closed(&a, 0x136u, 1) == 0,
          "idle: nothing posted, nothing held");
    /* the DOS graphics visible: posted once, when the box's MenuZ waits on its own dialog */
    pdos_r_advice_shown(&a, 0x136u);
    CHECK(a.state == PDOS_R_ADV_SHOWN && pdos_r_advice_post(&a, 1, 0, 0x136u, ev, 4) == 0 &&
              pdos_r_advice_post(&a, 1, 1, 0x145u, ev, 4) == 0 && pdos_r_advice_post(&a, 1, 1, 0u, ev, 4) == 0 &&
              pdos_r_advice_post(&a, 1, 1, 0x136u, ev, 1) == 0 && pdos_r_advice_post(&a, 1, 1, 0x136u, NULL, 4) == 0 &&
              a.posted == 0u,
          "shown: not posted before its MenuZ is in its input loop, on another dialog, without room for two events");
    n = pdos_r_advice_post(&a, 1, 1, 0x136u, ev, 4);
    CHECK(n == 2 && ev[0].type == HOST_EV_KEYDOWN && ev[0].vk == 0x0Du && ev[0].scan == 0x1Cu && ev[0].ch == 0x800Du &&
              ev[1].type == HOST_EV_KEYUP && ev[1].vk == 0x0Du && a.state == PDOS_R_ADV_POSTED && a.posted == 1u,
          "posted: Return pressed and released (the Windows dismissal), once");
    CHECK(pdos_r_advice_post(&a, 1, 1, 0x136u, ev, 4) == 0 && a.posted == 1u, "never twice");
    CHECK(pdos_r_advice_closed(&a, 0x145u, 1) == 0 && pdos_r_advice_closed(&a, 0x136u, 0) == 1 &&
              a.state == PDOS_R_ADV_HELD && a.held == 1u && a.dlg == 0u,
          "its dialog's close holds the picture (posted: also when the Windows graphics show now); another window: no");
    CHECK(pdos_r_advice_std_exit(&a) == 0 && a.state == PDOS_R_ADV_HELD && pdos_r_advice_std_exit(&a) == 1 &&
              a.state == PDOS_R_ADV_IDLE && a.ended == 1u && pdos_r_advice_std_exit(&a) == 0,
          "the held picture: kept past the recommendation's own ShowTextDialog return, gone at the next (the research "
          "choice's)");
    /* the Windows graphics visible: no dismissal; the Windows player's close holds nothing */
    pdos_r_advice_shown(&a, 0x136u);
    CHECK(pdos_r_advice_post(&a, 0, 1, 0x136u, ev, 4) == 0 && pdos_r_advice_closed(&a, 0x136u, 0) == 0 &&
              a.state == PDOS_R_ADV_IDLE && a.posted == 1u && a.held == 1u && pdos_r_advice_std_exit(&a) == 0,
          "with the Windows graphics: nothing posted, the player's own dismissal holds nothing");
    /* a switch to the DOS graphics while the box waits: posted at the next sync */
    pdos_r_advice_shown(&a, 0x136u);
    CHECK(pdos_r_advice_post(&a, 0, 1, 0x136u, ev, 4) == 0 && pdos_r_advice_post(&a, 1, 1, 0x136u, ev, 4) == 2 &&
              a.posted == 2u,
          "a switch to the DOS graphics while it waits: posted then");
    (void)pdos_r_advice_closed(&a, 0x136u, 1);
    (void)pdos_r_advice_std_exit(&a);
    (void)pdos_r_advice_std_exit(&a);
    /* closed while shown with the DOS graphics visible (not posted): held, as DOS's picture */
    pdos_r_advice_shown(&a, 0x136u);
    CHECK(pdos_r_advice_closed(&a, 0x136u, 1) == 1 && a.state == PDOS_R_ADV_HELD && a.shown == 4u,
          "closed unposted with the DOS graphics visible: held");
    pdos_r_advice_reset(&a);
    CHECK(a.state == PDOS_R_ADV_IDLE && a.shown == 0u, "reset");
}
/* ---- end of extension D7g ---- */

static void test_hit(void)
{
    static PdosRSpec s;
    PdosRHit hit;
    uint16_t hw = 0u;
    fresh();
    framed_spec(&s);
    (void)pdos_r_set(&s);
    CHECK(pdos_r_hit(PDOS_FRAME_N, 30, 45, &hit) == 1 && hit.hwnd == g_id && hit.row == 0 && hit.item == 0 &&
              hit.ctl == 0x111u && !hit.disabled && hit.ctl_rect.t == 200,
          "row 0: its control, item and rectangle");
    CHECK(pdos_r_hit(PDOS_FRAME_N, 30, 53, &hit) == 1 && hit.row == 1 && hit.disabled == 1u && hit.ctl == 0x112u,
          "row 1: disabled");
    CHECK(pdos_r_hit(PDOS_FRAME_N, 30, 36, &hit) == 1 && hit.hwnd == g_id && hit.row == -1 && hit.ctl == 0u &&
              hit.item == -1,
          "the header: the element, no row");
    CHECK(pdos_r_hit(PDOS_FRAME_N, 19, 45, &hit) == 0 && hit.hwnd == 0u && hit.row == -1, "outside: none");
    CHECK(pdos_r_hit(PDOS_FRAME_A, 30, 45, &hit) == 0, "frame 2: no A element (the box is on the N canvas)");
    CHECK(pdos_reskin_menu(&hw) == pdos_r_box(g_id) && hw == g_id, "the topmost element is a MenuZ box");
    CHECK(pdos_reskin_view_row(g_id, 1) == 1 && pdos_r_box(g_id)->sel == 1 && pdos_r_spec(g_id)->sel == 1,
          "the drag highlight on the box");
    pdos_r_spec_init(&s, 0x700u, PDOS_RK_BUILT, 20, 40);
    (void)pdos_r_spec_row(&s, U("TOP"), 3u, 0, 0x701u, NULL, -1, 0);
    (void)pdos_r_set(&s);
    CHECK(pdos_r_hit(PDOS_FRAME_N, 30, 45, &hit) == 1 && hit.hwnd == 0x700u && hit.row == 0 && hit.ctl == 0x701u,
          "two boxes over a point: the later one's row");
    CHECK(pdos_reskin_menu(&hw) == NULL && hw == 0u, "a renderer's box on top: no re-skinned menu");
    CHECK(pdos_reskin_is_elem(g_id) && pdos_reskin_is_elem(0x700u) && !pdos_reskin_is_elem(0u), "is_elem");
}

static void test_full(void)
{
    static PdosRSpec s;
    int i;
    fresh();
    for (i = 0; i < PDOS_R_BOXES; i++) {
        pdos_r_spec_init(&s, (uint16_t)(0x800 + i), PDOS_RK_BUILT, (int16_t)(10 * i), 10);
        (void)pdos_r_spec_row(&s, U("X"), 1u, 0, 0u, NULL, -1, 0);
        CHECK(pdos_r_set(&s) == 0, "box %d", i);
    }
    pdos_diag_reset();
    pdos_r_spec_init(&s, 0x8FFu, PDOS_RK_BUILT, 0, 0);
    (void)pdos_r_spec_row(&s, U("X"), 1u, 0, 0u, NULL, -1, 0);
    CHECK(pdos_r_set(&s) == -1 && pdos_diag_count(PDOS_DIAG_ELEM_FULL) == 1u && pdos_r_count() == PDOS_R_BOXES,
          "a fifth box refused (elem_full)");
    pdos_r_spec_init(&s, 0x900u, PDOS_RK_BUILT, 0, 0);
    pdos_r_remove(0x800u);
    CHECK(pdos_r_set(&s) == -1 && pdos_r_count() == PDOS_R_BOXES - 1, "an empty spec shows nothing");
    pdos_reskin_reset();
    CHECK(pdos_r_count() == 0 && pdos_compose_elem_count(PDOS_CV_N) == 0, "reset: every element removed");
}

/* ---- extension D6f ------------------------------------------------------------------------------------------ */
static uint8_t spx(const PdosSurf *s, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < s->w && y < s->h ? s->px[y * s->stride + x] : 0xEEu;
}

static void test_marks(void)
{
    static PdosRSpec s;
    fresh();
    framed_spec(&s);
    s.sel = 1;
    CHECK(pdos_r_set(&s) == 0 && px(27, 45) == 7u, "row 0 unmarked: its leading space on the box colour");
    s.marks = 1u;
    CHECK(pdos_r_set(&s) == 0 && px(25, 43) == 0u && px(29, 49) == 0u && px(30, 45) == 7u && px(31, 43) == 0u,
          "row 0 marked: the DOS check mark '^' in its first column (R:1D05:0939..0951), the text after it");
}

static PdosRPlace a_place(int32_t x, int32_t y)
{
    PdosRPlace pl;
    memset(&pl, 0, sizeof pl);
    pl.x = x;
    pl.y = y;
    pl.cw = 640;
    pl.ch = 400;
    return pl;
}

static void test_aplace(void)
{
    static PdosRSpec s;
    PdosRPlace pl = a_place(100, 50);
    PdosRHit hit;
    const PdosSurf *sf;
    const PdosMenuBox *b;
    int32_t ex = -1;
    int32_t ey = -1;
    uint16_t hw = 0u;
    int kind = 0;
    fresh();
    framed_spec(&s);
    CHECK(pdos_r_set_at(&s, &pl) == 0 && pdos_r_canvas(g_id) == PDOS_CV_A && pdos_compose_elem_count(PDOS_CV_A) == 1 &&
              pdos_compose_elem_count(PDOS_CV_N) == 0,
          "the box on the A canvas only (C1: one surface per element)");
    b = pdos_r_box(g_id);
    sf = pdos_r_surface(g_id, &ex, &ey);
    CHECK(b != NULL && sf != NULL && b->x == 0 && b->y == 0 && b->framed == 1u && ex == 100 && ey == 50 &&
              sf->w == 35 && sf->h == 33,
          "laid out framed at the surface's (0, 0), placed at the window's top-left (100, 50), 35 x 33 DOS pixels");
    CHECK(spx(sf, 0, 0) == 0u && spx(sf, 34, 32) == 0u && spx(sf, 5, 5) == 15u && spx(sf, 11, 13) == 0u,
          "drawn at DOS resolution: the outline 0, the header 15, row 0's text 0");
    CHECK(pdos_r_hit(PDOS_FRAME_A, 120, 80, &hit) == 1 && hit.hwnd == g_id && hit.row == 0 && hit.ctl == 0x111u &&
              hit.item == 0 && pdos_r_hit(PDOS_FRAME_A, 121, 81, &hit) == 1 && hit.row == 0,
          "frame 2: (120, 80) is DOS (10, 15) of the box (scale 2): row 0");
    CHECK(pdos_r_hit(PDOS_FRAME_A, 120, 96, &hit) == 1 && hit.row == 1 && hit.disabled == 1u &&
              pdos_r_hit(PDOS_FRAME_A, 120, 62, &hit) == 1 && hit.row == -1 && hit.hwnd == g_id,
          "row 1 (disabled) and the header");
    CHECK(pdos_r_hit(PDOS_FRAME_A, 99, 80, &hit) == 0 && pdos_r_hit(PDOS_FRAME_A, 170, 80, &hit) == 0 &&
              pdos_r_hit(PDOS_FRAME_A, 120, 116, &hit) == 0 && pdos_r_hit(PDOS_FRAME_N, 30, 45, &hit) == 0,
          "outside the 70 x 66 element: none; frame 1: no N element");
    CHECK(pdos_r_top_on(PDOS_CV_A, &kind) == g_id && kind == PDOS_RK_MENU && pdos_r_top_on(PDOS_CV_N, NULL) == 0u &&
              pdos_reskin_menu(NULL) == NULL && pdos_reskin_menu_on(PDOS_CV_A, &hw) == b && hw == g_id,
          "the A canvas's topmost box (pdos_reskin_menu: the N canvas's only)");
    pl = a_place(620, 390);
    CHECK(pdos_r_place(g_id, &pl) == 0 && pdos_r_surface(g_id, &ex, &ey) != NULL && ex == 640 - 70 && ey == 400 - 66,
          "clamped inside the canvas, moved left and up (%d, %d)", (int)ex, (int)ey);
    pl = a_place(-9, -3);
    CHECK(pdos_r_place(g_id, &pl) == 0 && pdos_r_surface(g_id, &ex, &ey) != NULL && ex == 0 && ey == 0,
          "and at the canvas's top-left");
    pl = a_place(100, 50);
    pl.nexcl = 1;
    pl.excl[0].l = 110;
    pl.excl[0].t = 70;
    pl.excl[0].r = 130;
    pl.excl[0].b = 90;
    CHECK(pdos_r_place(g_id, &pl) == 0 && pdos_r_hit(PDOS_FRAME_A, 120, 80, &hit) == 0 &&
              pdos_r_hit(PDOS_FRAME_A, 140, 80, &hit) == 1 && hit.row == 0,
          "a window above the box (6.2): its points on no element, the rest of the row kept");
    CHECK(pdos_r_place(g_id, NULL) == 0 && pdos_r_canvas(g_id) == PDOS_CV_N && pdos_compose_elem_count(PDOS_CV_A) == 0 &&
              pdos_compose_elem_count(PDOS_CV_N) == 1 && pdos_r_surface(g_id, &ex, &ey) != NULL && ex == 20 &&
              ey == 30 && px(20, 30) == 0u && pdos_r_hit(PDOS_FRAME_N, 30, 45, &hit) == 1 && hit.row == 0,
          "back to the N canvas at its DOS position (20, 30)");
    pdos_r_remove(g_id);
    CHECK(pdos_r_count() == 0, "removed");
}

/* extension D6fS-b: a drop-down's row */
static void drop_row(PdosRSpec *s, const char *text, uint16_t cmd, const W16Rect *r, int dis)
{
    int row = pdos_r_spec_row(s, U(text), strlen(text), 0, 0u, r, -1, dis);
    if (row >= 0) {
        s->cmd[row] = cmd;
    }
}

static void test_drop(void)
{
    static PdosRSpec s;
    static PdosRSpec s2;
    W16Rect r0 = {300, 100, 400, 120};
    W16Rect r2 = {300, 126, 400, 146};
    W16Rect r4 = {300, 146, 400, 166};
    W16Rect r5 = {300, 166, 400, 186};
    W16Rect q0 = {410, 140, 500, 160};
    W16Rect q1 = {410, 160, 500, 180};
    W16Rect none = {0, 0, 0, 0};
    PdosRPlace pl = a_place(300, 100);
    const PdosSurf *sf;
    const PdosMenuBox *top;
    uint16_t tid = 0u;
    uint16_t id1 = (uint16_t)(PDOS_R_DROP_ID + 1u);
    uint16_t id2 = (uint16_t)(PDOS_R_DROP_ID + 2u);
    int16_t mx = 0;
    int16_t my = 0;
    int ro = 0;
    fresh();
    pl.win.l = 280;                                   /* the Windows popup (hidden): its top-left on no item */
    pl.win.t = 90;
    pl.win.r = 420;
    pl.win.b = 240;
    pdos_r_spec_init(&s, id1, PDOS_RK_DROP, 0, 0);
    drop_row(&s, "Alpha", 102u, &r0, 0);              /* row 0 */
    drop_row(&s, "", PDOS_M_GAP, &none, 1);           /* row 1: a separator (disabled) */
    drop_row(&s, "Gamma", 103u, &r2, 0);              /* row 2 */
    drop_row(&s, "Delta", PDOS_M_GAP, &none, 0);      /* row 3: a blank row (no command) */
    drop_row(&s, "Eps", (uint16_t)(104u | PDOS_R_CMD_GRAYED), &r4, 0);   /* row 4: its item grayed */
    drop_row(&s, "Zeta", 107u, &r5, 0);               /* row 5: an Options row */
    drop_row(&s, "Eta", 108u, &none, 0);              /* row 6: a command the popup lacks */
    s.sel = 0;
    CHECK(pdos_r_set_at(&s, &pl) == 0 && pdos_reskin_drops() == 1, "a drop-down on the A canvas");
    sf = pdos_r_surface(s.id, NULL, NULL);
    CHECK(sf != NULL && sf->w == 47 && sf->h == 65,
          "as large as its content (extension D6fS-a: no least size; ' Alpha' 36 + 8 + 3 wide, 7 rows of 8 + 6 + 3 "
          "high): %d x %d",
          sf != NULL ? (int)sf->w : -1, sf != NULL ? (int)sf->h : -1);
    top = pdos_reskin_drop_top(&tid);
    CHECK(top != NULL && tid == id1 && top == pdos_r_box(id1), "the deepest drop-down: level 1");
    /* rows at screen y 112 + 16k (DOS (y - 100) / 2 = 6 + 8k: trunc((6 + 8k - 4) / 8) = k) */
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 0, 310, 144, &mx, &my, &ro) == 2 && mx == 280 && my == 90 &&
              pdos_r_spec(id1)->sel == 0,
          "M2/H2: a hover on row 2 -> the popup's top-left (on no item), the highlight unchanged");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 310, 144, &mx, &my, &ro) == 2 && mx == 280 && my == 90 &&
              pdos_r_spec(id1)->sel == 2,
          "a press on row 2: the highlight there (R:1D05:016A..01C8), the loop gets the top-left");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 1, 310, 128, &mx, &my, &ro) == 2 && pdos_r_spec(id1)->sel == 2,
          "a held move onto the disabled separator keeps the highlight");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 1, 310, 224, &mx, &my, &ro) == 2 && pdos_r_spec(id1)->sel == -1,
          "below the rows: none");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 1, 310, 112, &mx, &my, &ro) == 2 && pdos_r_spec(id1)->sel == 0,
          "a held move onto row 0: highlighted");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 112, &mx, &my, &ro) == 1 && mx == 350 && my == 110 &&
              ro == 0 && pdos_r_spec(id1)->sel == 0,
          "a release on row 0: its Windows item's centre (350, 110), the loop chooses it");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 128, &mx, &my, &ro) == 2 && mx == 280 && my == 90,
          "on the disabled separator: the top-left (nothing chosen, R:1D05:0377)");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 160, &mx, &my, &ro) == 3 && mx == 0 && my == 479 &&
              pdos_r_spec(id1)->sel == 3,
          "on the blank row: a corner off the menus (the loop ends, as DOS's blank row does nothing)");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 176, &mx, &my, &ro) == 2 && mx == 280 && my == 90,
          "on a row whose item the core grays: the top-left (nothing)");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 192, &mx, &my, &ro) == 1 && mx == 350 && my == 176 &&
              ro == 107,
          "on an Options row: its item's centre, and the reopening asked for (ruling 4: 107)");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 208, &mx, &my, &ro) == 3 && mx == 0 && my == 479 &&
              ro == 0,
          "on a row whose command the popup lacks: the loop ends");
    CHECK(pdos_reskin_view_row(id1, 2) == 1 && pdos_r_spec(id1)->sel == 2 &&
              pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_ITEM && mx == 350 && my == 136 && ro == 0,
          "Return or Space (the view's highlight on row 2): its item's centre");
    CHECK(pdos_reskin_view_row(id1, 1) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_NONE &&
              pdos_reskin_view_row(id1, 4) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_NONE,
          "on a disabled row or a grayed item: nothing");
    CHECK(pdos_reskin_view_row(id1, 3) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_END &&
              pdos_reskin_view_row(id1, 6) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_END &&
              pdos_reskin_view_row(id1, -1) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_END,
          "on the blank row, a command the popup lacks, or none highlighted (R:1D05:0337: -1): the loop ends");
    CHECK(pdos_reskin_view_row(id1, 5) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_ITEM && ro == 107,
          "on an Options row: the reopening asked for");
    (void)pdos_reskin_view_row(id1, 2);
    mx = 7;
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 1, 10, 400, &mx, &my, &ro) == 0 && mx == 7 &&
              pdos_r_spec(id1)->sel == -1,
          "off every drop-down: the point unchanged; a held move there takes the highlight off (the pointer outside "
          "the box)");
    (void)pdos_reskin_view_row(id1, 2);
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 0, 10, 400, &mx, &my, &ro) == 0 && pdos_r_spec(id1)->sel == 2 &&
              pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 10, 400, &mx, &my, &ro) == 0 && mx == 7 &&
              pdos_r_spec(id1)->sel == -1,
          "a hover there keeps it, a press takes it off");
    CHECK(pdos_reskin_bar_zone(10, 5) == -1, "no bar: no zone");
    /* a second level (the Options box over GAME): only the deepest is the DOS box in its loop */
    pl = a_place(420, 150);
    pl.win.l = 405;
    pl.win.t = 135;
    pl.win.r = 505;
    pl.win.b = 185;
    pdos_r_spec_init(&s2, id2, PDOS_RK_DROP, 0, 0);
    drop_row(&s2, "One", 105u, &q0, 0);
    drop_row(&s2, "Two", 106u, &q1, 0);
    s2.sel = 0;
    (void)pdos_reskin_view_row(id1, 2);
    CHECK(pdos_r_set_at(&s2, &pl) == 0 && pdos_reskin_drops() == 2 && pdos_reskin_drop_top(&tid) == pdos_r_box(id2) &&
              tid == id2,
          "two drop-downs: the deepest is level 2");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 0, 310, 112, &mx, &my, &ro) == 2 && mx == 0 && my == 479 &&
              pdos_r_spec(id1)->sel == 2 && pdos_r_spec(id2)->sel == 0,
          "a move over level 1: nothing (a corner off the menus), no highlight changed");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 310, 112, &mx, &my, &ro) == 3 && mx == 0 && my == 479 &&
              pdos_r_spec(id1)->sel == 2 && pdos_r_spec(id2)->sel == -1,
          "a press on level 1: outside the DOS box (level 2 loses its highlight), the loop ends");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 112, &mx, &my, &ro) == 3,
          "a release on level 1: the loop ends");
    CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 430, 178, &mx, &my, &ro) == 2 && mx == 405 && my == 135 &&
              pdos_r_spec(id2)->sel == 1 &&
              pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 430, 178, &mx, &my, &ro) == 1 && mx == 455 && my == 170 &&
              ro == 106,
          "level 2's rows as level 1's were (a press: its top-left; a release: its item, 106 reopens)");
    CHECK(pdos_reskin_view_row(id2, 0) == 1 && pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_ITEM && mx == 455 &&
              my == 150 && ro == 105,
          "Return on level 2's row 0");
    /* extension D6fS-a: the hidden popup (280, 90)-(420, 240) larger than its drop-down: its points off the
       drop-downs go to a screen corner off the bar and every cover (the loop's outside: the press ends the loop) */
    pdos_r_remove(id2);
    {
        W16Rect pr = {280, 90, 420, 240};
        W16Rect pr2 = {0, 400, 40, 480};
        CHECK(pdos_r_cover_open(1, 1u, 0x3001u, &pr, NULL, 0, NULL, 640, 480) == 0 &&
                  pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 410, 112, &mx, &my, &ro) == 3 && mx == 0 && my == 479 &&
                  pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 236, &mx, &my, &ro) == 3 && mx == 0 &&
                  my == 479 && pdos_reskin_menu_mouse(PDOS_R_MM_MOVE, 1, 410, 112, &mx, &my, &ro) == 2,
              "a hidden popup's point off its drop-down: a press or release 3 at the screen's bottom-left corner, a "
              "move 2 (%d, %d)",
              (int)mx, (int)my);
        CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 112, &mx, &my, &ro) == 1 && mx == 350 && my == 110,
              "the drop-down's own points as before");
        CHECK(pdos_r_cover_open(1, 2u, 0x3002u, &pr2, NULL, 0, NULL, 640, 480) == 0 &&
                  pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 410, 112, &mx, &my, &ro) == 3 && mx == 639 && my == 479,
              "a cover on that corner: the next corner off every cover (%d, %d)", (int)mx, (int)my);
        pdos_r_cover_close(1, 1u, 0x3001u);
        pdos_r_cover_close(1, 2u, 0x3002u);
        mx = 7;
        CHECK(pdos_reskin_menu_mouse(PDOS_R_MM_PRESS, 1, 410, 112, &mx, &my, &ro) == 0 && mx == 7,
              "a closing cover maps nothing");
        CHECK(pdos_r_cover_release(NULL) == 2, "released");
    }
    pdos_r_remove(s.id);
    CHECK(pdos_reskin_drops() == 0 && pdos_reskin_menu_mouse(PDOS_R_MM_RELEASE, 0, 310, 112, &mx, &my, &ro) == 0 &&
              pdos_reskin_drop_top(&tid) == NULL && tid == 0u &&
              pdos_reskin_menu_choice(&mx, &my, &ro) == PDOS_R_MC_END,
          "removed: no drop-down (Return ends the loop)");
}

/* extension D6fS-a: Choice D6f-6 reversed: an A box as large as its content whatever its Windows window's size (the
 * covers hide the window); the re-skins' A rectangles (the zoom layer's covers) */
static void test_awin(void)
{
    static PdosRSpec s;
    PdosRPlace pl = a_place(100, 50);
    PresentRect r[4];
    PdosRHit hit;
    const PdosSurf *sf;
    fresh();
    framed_spec(&s);
    pl.win.l = 100;                                /* a Windows dialog of 91 x 101 pixels: taller and wider */
    pl.win.t = 50;
    pl.win.r = 191;
    pl.win.b = 151;
    CHECK(pdos_r_set_at(&s, &pl) == 0, "a box replacing a larger Windows window");
    sf = pdos_r_surface(g_id, NULL, NULL);
    CHECK(sf != NULL && sf->w == 35 && sf->h == 33 && spx(sf, 34, 32) == 0u && spx(sf, 0, 0) == 0u &&
              spx(sf, 5, 5) == 15u,
          "the text's size, 35 x 33 DOS pixels (the outline at its own corner): %d x %d",
          sf != NULL ? (int)sf->w : -1, sf != NULL ? (int)sf->h : -1);
    CHECK(pdos_reskin_a_rects(r, 4) == 1 && r[0].l == 100 && r[0].t == 50 && r[0].r == 170 && r[0].b == 116,
          "its A rectangle is the box's (%d, %d, %d, %d)", (int)r[0].l, (int)r[0].t, (int)r[0].r, (int)r[0].b);
    CHECK(pdos_r_hit(PDOS_FRAME_A, 120, 80, &hit) == 1 && hit.row == 0 && pdos_r_hit(PDOS_FRAME_A, 180, 140, &hit) == 0,
          "row 0 where it was; the window's part beyond the box is on no element");
    pl.win.r = 160;                                /* the window smaller than the box: the text's size */
    pl.win.b = 90;
    sf = NULL;
    CHECK(pdos_r_place(g_id, &pl) == 0 && (sf = pdos_r_surface(g_id, NULL, NULL)) != NULL && sf->w == 35 && sf->h == 33,
          "a window smaller than the box: the box as before (35 x 33)");
    memset(&pl.win, 0, sizeof pl.win);
    CHECK(pdos_r_place(g_id, &pl) == 0 && (sf = pdos_r_surface(g_id, NULL, NULL)) != NULL && sf->w == 35 && sf->h == 33 &&
              pdos_reskin_a_rects(r, 4) == 1 && r[0].r == 170 && r[0].b == 116,
          "no window: the text's size");
    CHECK(pdos_r_place(g_id, NULL) == 0 && pdos_reskin_a_rects(r, 4) == 0, "on the N canvas: no A rectangle");
    pdos_r_remove(g_id);
    CHECK(pdos_r_count() == 0 && pdos_reskin_a_rects(r, 4) == 0, "removed");
}
/* ---- end of extension D6f ---- */

/* ---- extension D6fS-a: the covers ---- */
static int pend_yes(const W16Rect *r)
{
    (void)r;
    return 1;
}

/* the composed A frame over a core frame of 0x00ABCDEF: the pixels of rectangle (l, t, r, b) other than want */
static int a_off(const PresentFrame *f, int32_t l, int32_t t, int32_t r, int32_t b, uint32_t want, const W16Rect *skip)
{
    int32_t x;
    int32_t y;
    int bad = 0;
    for (y = t; y < b; y++) {
        for (x = l; x < r; x++) {
            if (skip != NULL && x >= skip->l && x < skip->r && y >= skip->t && y < skip->b) {
                continue;
            }
            bad += f->px[(size_t)y * (size_t)f->w + (size_t)x] != want;
        }
    }
    return bad;
}

static void test_covers(void)
{
    static uint8_t scr[640 * 480];
    static uint8_t pal[768];
    static PresentFrame core;
    PresentRect full = {0, 0, 640, 480};
    PresentRect out[PDOS_R_COVERS + 1];
    PresentRect d;
    uint16_t hw[4];
    W16Rect r1 = {100, 100, 200, 150};
    W16Rect r2 = {150, 120, 260, 170};
    W16Rect all = {0, 0, 640, 480};
    W16Rect edge = {600, 460, 700, 520};
    const PresentFrame *f;
    PdosSurf es;
    PdosElem e;
    int i;
    fresh();
    present_frame_init(&core, 640, 480);
    for (i = 0; i < 640 * 480; i++) {
        core.px[i] = 0x00ABCDEFu;                  /* the core frame: the Windows windows drawn */
    }
    memset(scr, 5, sizeof scr);                    /* the screen's indices before the window appears */
    memset(pal, 0, sizeof pal);
    pal[15] = 10;                                  /* index 5 */
    pal[16] = 20;
    pal[17] = 30;
    pal[18] = 40;                                  /* index 6 */
    pal[19] = 50;
    pal[20] = 60;
    pdos_r_cover_palette(pal);
    CHECK(pdos_r_covers(out, 4, -1) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 0, "no cover, no element");
    CHECK(pdos_r_cover_open(0, 0x2001u, 0u, &r1, scr, 640, &all, 640, 480) == 0 &&
              pdos_compose_elem_count(PDOS_CV_A) == 1 && pdos_r_covers(out, 4, -1) == 1 && out[0].l == 100 &&
              out[0].t == 100 && out[0].r == 200 && out[0].b == 150 && pdos_reskin_hidden_wnds(hw, 4) == 1 &&
              hw[0] == 0x2001u && pdos_reskin_popup_hidden(1) == 0,
          "a window's cover: one element, its rectangle, the window hidden");
    memset(scr, 6, sizeof scr);                    /* the screen now: the window drawn (6) */
    CHECK(pdos_r_cover_open(1, 1u, 0x3001u, &r2, scr, 640, &all, 640, 480) == 0 && pdos_reskin_popup_hidden(1) == 1 &&
              pdos_reskin_popup_hidden(2) == 0 && pdos_reskin_hidden_wnds(hw, 4) == 1 &&
              pdos_compose_elem_count(PDOS_CV_A) == 1,
          "a popup's cover over it: popup level 1 hidden, still one element");
    pdos_compose_core_present(full);
    f = pdos_compose_frame(&core, &d);
    CHECK(f != &core && a_off(f, 100, 100, 200, 150, 0x000A141Eu, NULL) == 0 &&
              a_off(f, 150, 120, 260, 170, 0x0028323Cu, &r1) == 0 && a_off(f, 0, 0, 640, 100, 0x00ABCDEFu, NULL) == 0 &&
              a_off(f, 260, 100, 640, 480, 0x00ABCDEFu, NULL) == 0 && a_off(f, 0, 170, 640, 480, 0x00ABCDEFu, NULL) == 0,
          "the underlay in the core palette over the base: the window's what lay under it (5), the popup's (6) where "
          "the window's cover does not keep an earlier pixel, the base elsewhere");
    /* an A element set after the covers composes over them; the underlay keeps its place below when set again */
    pdos_surf_init(&es, 4, 4, 0);
    memset(es.px, 7, 16);
    pdos_dac_set(&pdos_ma()->dac, 7, 63, 0, 0);
    memset(&e, 0, sizeof e);
    e.id = 0x77u;
    e.canvas = PDOS_CV_A;
    e.s = &es;
    e.x = 110;
    e.y = 110;
    e.k = 2u;
    e.visible = 1u;
    CHECK(pdos_compose_elem_set(&e) == 0, "an A element over the cover");
    pal[15] = 11;                                  /* the core palette changes: the underlay is set again */
    pdos_r_cover_palette(pal);
    f = pdos_compose_frame(&core, &d);
    CHECK(a_off(f, 110, 110, 118, 118, 0x00FF0000u, NULL) == 0 && f->px[100 * 640 + 100] == 0x000B141Eu &&
              pdos_compose_elem_count(PDOS_CV_A) == 2,
          "the element stays above the underlay set again; the underlay in the new palette (%06X)",
          f->px[100 * 640 + 100]);
    pdos_compose_elem_remove(0x77u, PDOS_CV_A);
    pdos_surf_free(&es);
    /* closing and releasing */
    pdos_r_cover_close(0, 0x2002u, 0u);
    CHECK(pdos_r_covers(out, 4, 1) == 0 && pdos_reskin_hidden_wnds(hw, 4) == 1, "another window's close: nothing");
    pdos_r_cover_close(0, 0x2001u, 0u);
    CHECK(pdos_r_covers(out, 4, 1) == 1 && pdos_reskin_hidden_wnds(hw, 4) == 0,
          "the window's close: closing, no longer hidden (its handle may be reused)");
    core.px[120 * 640 + 120] = 0x00112233u;        /* the screen beneath repainted while the cover is closing */
    pdos_compose_core_present(full);
    pdos_r_cover_close(1, 1u, 0x3999u);
    CHECK(pdos_reskin_popup_hidden(1) == 1 && pdos_r_covers(out, 4, 0) == 1, "another menu at level 1: not closed");
    CHECK(pdos_r_cover_release(pend_yes) == 0 && pdos_r_covers(out, 4, -1) == 2,
          "a repaint pending over the closing cover: kept");
    f = pdos_compose_frame(&core, &d);
    CHECK(a_off(f, 100, 100, 200, 150, 0x000B141Eu, NULL) == 0,
          "and still shown, the A frame held there (the core's change beneath not shown)");
    CHECK(pdos_r_cover_release(NULL) == 1 && pdos_r_covers(out, 4, -1) == 1 && out[0].l == 150 && out[0].t == 120,
          "none pending: released, the popup's left");
    f = pdos_compose_frame(&core, &d);
    CHECK(f->px[120 * 640 + 120] == 0x00112233u && f->px[110 * 640 + 110] == 0x00ABCDEFu &&
              a_off(f, 150, 120, 200, 150, 0x000B141Eu, NULL) == 0 && a_off(f, 150, 120, 260, 170, 0x0028323Cu, &r1) == 0,
          "released: the area shows the base with its change; the popup keeps its pixels, the earlier cover's where both "
          "covered");
    core.px[120 * 640 + 120] = 0x00ABCDEFu;
    pdos_r_cover_close(1, 1u, 0x3001u);
    CHECK(pdos_reskin_popup_hidden(1) == 0 && pdos_r_cover_release(NULL) == 1 && pdos_r_covers(out, 4, -1) == 0 &&
              pdos_compose_elem_count(PDOS_CV_A) == 0,
          "the popup closed and released: no cover, no element");
    f = pdos_compose_frame(&core, &d);
    CHECK(f == &core, "the A frame is the core frame again");
    /* the screen clip, no source, a new screen size, every cover in use */
    CHECK(pdos_r_cover_open(0, 0x2002u, 0u, &edge, NULL, 0, NULL, 640, 480) == 0 && pdos_r_covers(out, 4, -1) == 1 &&
              out[0].l == 600 && out[0].t == 460 && out[0].r == 640 && out[0].b == 480,
          "clipped to the screen");
    pdos_compose_core_present(full);
    f = pdos_compose_frame(&core, &d);
    CHECK(a_off(f, 600, 460, 640, 480, 0u, NULL) == 0, "no source: index 0 (the core palette's colour 0)");
    CHECK(pdos_r_cover_open(0, 0x2003u, 0u, &all, NULL, 0, NULL, 0, 480) == -1 &&
              pdos_r_cover_open(0, 0x2003u, 0u, &edge, NULL, 0, NULL, 600, 400) == -1,
          "an empty screen or rectangle: refused");
    CHECK(pdos_r_cover_open(0, 0x2003u, 0u, &r1, NULL, 0, NULL, 320, 200) == 0 && pdos_r_covers(out, 4, -1) == 1 &&
              out[0].l == 100 && pdos_reskin_hidden_wnds(hw, 4) == 1 && hw[0] == 0x2003u,
          "a new screen size drops the old covers first");
    for (i = 1; i < PDOS_R_COVERS; i++) {
        W16Rect c = {(int16_t)i, 0, (int16_t)(i + 1), 1};
        (void)pdos_r_cover_open(0, (uint16_t)(0x2100u + i), 0u, &c, NULL, 0, NULL, 320, 200);
    }
    CHECK(pdos_r_covers(out, PDOS_R_COVERS + 1, -1) == PDOS_R_COVERS &&
              pdos_r_cover_open(0, 0x2200u, 0u, &r1, NULL, 0, NULL, 320, 200) == -1,
          "PDOS_R_COVERS in use: refused");
    pdos_reskin_reset();
    CHECK(pdos_r_covers(out, 4, -1) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 0 && pdos_reskin_hidden_wnds(hw, 4) == 0,
          "the reset drops every cover");
    pdos_compose_reset();                          /* the A frame's private composition */
    present_frame_free(&core);
}
/* ---- end of extension D6fS-a ---- */

int main(int argc, char **argv)
{
    long live0;
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_reskin <gamedata> <outdir>\n");
        return 2;
    }
    /* extension D6f: the DOS strings through E's store (no DOS byte held) */
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dos, pdos_assets_message());
        return pdos_check_finish("test_pdos_reskin");
    }
    build_fonts();
    CHECK(pdos_font_parse(g_file, sizeof g_file, &g_set) == PDOS_D_OK && g_set.count == 2, "the synthetic fonts");
    pdos_glyph_fonts(&g_set);
    CHECK(pdos_char_width(1, 'A') == 6 && pdos_line_height(1) == 9 && pdos_line_height(2) == 10,
          "font metrics: 6, 9, 10");
    fresh();                                       /* the machines exist before the leak count starts */
    live0 = hh_live_allocs;
    test_builder();
    test_dos_lines();                              /* extension D6fSc */
    test_pair();
    test_section();                                /* extension D6fSd */
    test_leader_sections();
    test_dos_place();
    test_a_ids();                                  /* extension D7g2 */
    test_science();                                /* extension D7g */
    test_advice_flow();
    test_framed();
    test_frameless();
    test_clamp_font2();
    test_compose_read();
#if CIV_OBSERVER
    test_msgbox();
    test_flush_guard();                            /* MODERN-44 */
#endif
    test_hit();
    test_full();
    test_marks();                                  /* extension D6f */
    test_aplace();
    test_drop();
    test_awin();
    test_covers();                                 /* extension D6fS-a */
    pdos_reskin_reset();
    pdos_glyph_fonts(NULL);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_reskin");
}
