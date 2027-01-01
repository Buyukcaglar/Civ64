/*
 * pdos_scn_pedia.h - the DOS Civilopedia (extension D7h; docs/verify/BRIEF-d7.md unit D7h, decision 10;
 * docs/dos/SCENES-PLAY.md 7.13; SPRITES 8; DOS-PROFILE.md rows 11, 79..84, 99, P13..P15, T19, E11, 1.7.2 I-pedia).
 *
 * The DOS overlay O8 draws the Civilopedia on the screen (page 0); this module draws the same on the N canvas
 * (pdos_mn) while the core runs its Windows Civilopedia:
 *   - the index O8:0000 / O8:0066 (category c: -1 the complete one, 0 advances, 1 improvements, 2 units, 3 terrain,
 *     4 concepts; the core's ShowCivilopediaSection(c + 1) 1068:0295, rows 79..84): the screen filled with colour 14,
 *     the title bar (60, 2, 200, 9) in 15 with the title twice (centred at 161 in colour 0 and at 160, y 3, in 10),
 *     "EXIT" at (286, 4), "MORE" at (8, 4) for the complete index (colour 12), the list area (2, 14, 316, 184) in 15
 *     and the entries in colour 0, in the order of O8:0066's selection sort (the next name above the last one drawn
 *     by R:2045:28F0, a case-blind comparison; an equal name is drawn once, the first category's), 26 rows of 7
 *     pixels from y 16 a column, columns of 100 pixels from x 10 (150 for a category above 0) until x reaches 300,
 *     each name cut to the column (R:1F4D:04F7), from entry `start` on (MORE: start + 78, or 0 after the last page);
 *     the play palette (O8:0000 saves and restores the screen's palette, R:1DC4:065F / 0626).  The input of DOS's
 *     mouse mode ([1A3C] set, O8:0402..0492): a button press at (x, y) names column (x - 10) / width and row
 *     (y - 16) / 7 (-1 above y 16), entry 26 column + row; any key or the right button is EXIT; a row of -1 is MORE in
 *     column 0, else EXIT; an entry drawn opens O8:062A(item, category) and the index is drawn again; another place
 *     draws it again (nothing changes).  No cursor (H2: the keyboard mode's G#3 cursor, O8:049A..04F2, is drawn
 *     only without a mouse).  The pick is the core's list item of the same entry (decision 10's pairing, below);
 *   - the entry O8:062A(item, category) (the core's ShowPediaEntry 1068:06AF: category = kind + 1, the index - 1
 *     for improvements; reached from the index, from ShowCivilopediaEntry 1020:0000 (rows 11 and 99: Alt+H on the
 *     science advisor's research choice, dialog 145, the advance's entry; the production list's help, ShowCivilo-
 *     pediaEntry at 1170:1C64, which DOS shows without pictures: R:0ADE:14A6 sets DGROUP:3C62, O8:066D..0685) and
 *     from the city and map help): the screen in colour 253 (DAC 253 a grey of 61, R:1DC4:0698; 255 without
 *     pictures), the border R:0866:260E, the picture of the kind (P13..P15: the first cell of ICONPG_ADVANCE /
 *     ICONPG_UNIT / ICONPG_TERRAIN equal to the item, O8:16C4 / 1790 / 17C3, -1 none: no picture, counted; the cell
 *     of ICONPG<n>.PIC copied by O8:16F7 (clipped to the screen, centred), the palette pdos_recipe_pedia with
 *     ICONPG1.PAL / ICONPGA.PAL, pdos_recipe_terrain_page with SP256.PAL for the terrain (E11); the improvements'
 *     CITYPIX2.PIC cell (T19: items 2..21, 49 x 49 at (50 (n / 4) + 1, 50 (n & 3) + 1), n = item - 2, at (37, 17) with
 *     colour 0 transparent, pdos_recipe_pedia with HILL.PAL; no zoom); civilization 1's unit shape D4CE[96 + item]
 *     at (216, 48) on a unit's page), the category label (font 7, centred at x 204, 224 for a unit, 160 for a concept,
 *     a wonder or without pictures; y 36, colour 7), the name upper-cased (font 6, y 20, colour 0); the body and the
 *     details (font 7):
 *       page A, with the game option 40h (the core's g_gameOptions) and the section "*NAME" in BLURB<c>.TXT: that
 *       text (R:1F4D:0088, 37 columns at (12, 76), colour 1), then a wait, then (8, 76, 304, 116) filled;
 *       page B: for categories 1..4 the section "*NAME2" (36 columns at (12, 76); nothing when absent) and the
 *       details of O8:0BB5 / 0F37 / 102D / 11CA from the DOS tables (requirements, the allowed advances, units and
 *       improvements with their shapes and icons, cost, upkeep, strengths, the terrain's yields and costs) and, for
 *       an advance, the human player's source (the core's g_advanceSource: Great Library, Discovered, Taken from the
 *       civilization's plural name, folded B13) at (cx, 48) in colour 7; then the wait.
 *     Decision 10 (BRIEF-d7): the DOS body text.  O8:062A looks its texts up by the DOS name of (category, item)
 *     ("*" + strupr(name) at O8:07B5..0830, + "2" at O8:089C..08A4, in BLURB<c>.TXT, the digit at DGROUP:3FA9 =
 *     '0' + c, O8:0632..0637), and the core's entry pairs with exactly one DOS (category, item): ShowCivilopediaEntry
 *     (index, kind) is O8:062A(index, kind) (the kinds are DOS's categories; the improvements' index the same id,
 *     1020:0092..00C3), and a list choice is OnCivilopediaListSelect 1068:056E's section and position, the same
 *     (category, item) as below.  So the body is DOS's text of that DOS name, by this evidence, never the core's
 *     (OPEN L24's fallback rule is not needed: every core entry has its DOS item);
 *   - the waits: the core's RunPediaModalLoop waits once per page (1068:1259 for page A with the option or for a
 *     terrain, 1068:1B6C after page B, which a terrain has not), DOS once per page it shows; a terrain with page A
 *     shows DOS's page B at the first key or left press without the core (the turn, a view action), the next one
 *     ends the core's wait; page B is drawn at the core's copy of its page B (CopyPortToWindow 1068:1B49), or at the
 *     entry when there is no page A;
 *   - the end: the index drawn again after an entry of the index; after ShowCivilopediaEntry's entry the N page and
 *     its DAC as they were at ShowCivilopediaEntry's entry (DOS fills (8, 8, 304, 184) and restores the saved
 *     palette, R:1DC4:0626, O8:1655..1689, and its caller redraws: the port's choice is the snapshot); the index's end
 *     (ShowCivilopediaSection's return; DOS O8:0053) names the exit kind R:0238:1B44;
 *   - the pointer (R:01A8:0268 / 0250): hidden while page A shows (O8:063F .. R:1459:0918 shows none), shown with
 *     page B (O8:165E) and in the index's wait (O8:040C);
 *   - the surfaces: dialog 130's windows of the section and of ShowCivilopediaEntry and the pedia port's bitmap
 *     (g_pediaPort +1Ah) are claimed through the shadow owner "palace" (pdos_scn_palace.c: no owner of its own,
 *     PDOS_OWNER_MAX); every core drawing on them is absorbed.
 * Decision 10's pairing for a pick (the index's entry (c, i) -> the core's list item): the core's section id c + 1,
 * its position i - 1 for an improvement, else i, in the core's original list g_pediaItemsCopy (the section's block
 * from g_pediaSectionIds / g_pediaSectionEnds), whose text names the list box item (the first equal item; the core's
 * OnCivilopediaListSelect resolves that text to its first position again).
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; the
 * border's random numbers from pdos_fx (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_PEDIA_H
#define PDOS_SCN_PEDIA_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"
#include "pdos_rand.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosRdIn;
struct PdosShadow;
struct PdosShadowRes;
struct PdosShape;

#define PDOS_PEDIA_CATS 5            /* DOS categories 0..4 (O8:062A [bp+8]); -1 the complete index */
#define PDOS_PEDIA_ROWS 26           /* O8:03BE..03CF: 26 rows of 7 from y 16 (y > C0h starts a column) */
#define PDOS_PEDIA_PAGE 78           /* O8:0031: MORE adds 4Eh */
#define PDOS_PEDIA_TEXTS 72          /* PEDIA_TEXTS: DGROUP:3C8E..3FA2 */
#define PDOS_PEDIA_CONCEPTS 21       /* PEDIA_CONCEPTS: DGROUP:3C64 */
#define PDOS_PEDIA_NAME 32           /* a name buffer (the DOS records hold at most 23 bytes) */
#define PDOS_PEDIA_LINE 72           /* a detail line's text (the longest: an advance with "(with" another) */
#define PDOS_PEDIA_LINES 56          /* a page's detail lines (72 advances, 28 units, 45 improvements bound it) */
#define PDOS_PEDIA_BODY 2048         /* the body text (DGROUP:BA06) */
/* extension D7h2: an entry page (ShowCivilopediaEntry) replaces the whole screen in DOS while it shows (O8:062A draws
 * page 0 whole; the production list's help R:0ADE:14A6 and the research choice's come back only after it): the page
 * as an element above every element of the N canvas (the city screen's production list and the other DOS boxes) and
 * at 2x, centred, above every element of the A canvas (the research choice's box), from its page A to its end.
 * Private element ids outside the handles (as PDOS_R_COVER_ID); the boxes under it are not touched. */
#define PDOS_PEDIA_COVER_N_ID 0xFF58u
#define PDOS_PEDIA_COVER_A_ID 0xFF59u

/* ---- the DOS data of a page (the run fills it from the registry and the core; tests give their own) ------------- */
typedef struct PdosPediaData {
    const uint8_t *adv;              /* ADVANCE_NAMES: 72 records of 22 bytes (name, prerequisites at +14h, +15h) */
    uint32_t adv_len;
    const uint8_t *impr;             /* IMPR_RECORDS: items 1..45, 30 bytes (name, cost +18h, upkeep +1Ah, advance
                                        +1Ch) */
    uint32_t impr_len;
    const uint8_t *unit;             /* UNIT_RECORDS: 28 records of 34 bytes (name, move +10h, attack +14h, defence
                                        +16h, cost +18h, advance +20h) */
    uint32_t unit_len;
    const uint8_t *terr;             /* TERRAIN_RECORDS: 24 records of 19 bytes (name, move +0Ch, defence +0Dh, food
                                        +0Eh, shields +0Fh, trade +10h) */
    uint32_t terr_len;
    const uint8_t *rules;            /* TERRAIN_RULES: 12 records of 12 bytes (irrigation +0, mining +4: words) */
    uint32_t rules_len;
    const uint8_t *concept[PDOS_PEDIA_CONCEPTS];   /* PEDIA_CONCEPTS' strings */
    const uint8_t *text[PDOS_PEDIA_TEXTS];         /* PEDIA_TEXTS' strings */
    int16_t human;                   /* the core's g_humanPlayer (DOS DGROUP:D7EE) */
    int8_t source;                   /* g_advanceSource[human][item] (DOS es:[1D48 + 48h human + item]) */
    uint8_t combustion;              /* OPT-GFX-PC98-05: the human knows Combustion (25h; OVL10 1000:0A35's 1825:2508) */
    uint8_t source_name[PDOS_PEDIA_NAME];   /* g_civPluralNames[source] folded (DOS DGROUP:1992's string) */
} PdosPediaData;

/* the DOS name of (category, item) into out (cap bytes; "" when out of range): 1, or 0 */
int pdos_pedia_name(const PdosPediaData *d, int cat, int item, uint8_t *out, size_t cap);
/* R:2045:28F0: the case-blind comparison (letters folded to lower case), < 0, 0, > 0 */
int pdos_pedia_stricmp(const uint8_t *a, const uint8_t *b);

/* ---- the index (O8:0066) ------------------------------------------------------------------------------------- */
typedef struct PdosPediaIdx {
    int8_t cat;                      /* -1..4 */
    int16_t start;                   /* the first entry drawn (O8:0000's [bp-4]) */
    int16_t width;                   /* [bp-1Ah]: 150 for a category above 0, else 100 */
    int16_t n;                       /* entries drawn */
    int16_t count;                   /* [bp-58h] at the end: entries counted (start + n) */
    uint8_t more;                    /* DGROUP:6808: the columns reached x 300 */
    uint8_t p98;                     /* OPT-GFX-PC98-05: OVL10's geometry (pdos_pedia_index_build98) */
    int16_t item[PDOS_PEDIA_PAGE];   /* es:[1C80 + 2k]: the entry's item */
    int8_t icat[PDOS_PEDIA_PAGE];    /* es:[36FC + 2k]: its category */
    int16_t x[PDOS_PEDIA_PAGE], y[PDOS_PEDIA_PAGE];
    uint8_t name[PDOS_PEDIA_PAGE][PDOS_PEDIA_NAME];   /* the name before its cut to the column */
} PdosPediaIdx;
/* O8:0066's selection sort from entry `start` (pure: the names of d) */
void pdos_pedia_index_build(const PdosPediaData *d, int cat, int start, PdosPediaIdx *out);
/* OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.11): the same in the PC-98's OVL10 1000:007C geometry: rows of 8
 * (16 PC-98 pixels) from y 16, 22 a column (a row below y 187 starts the next), the same columns: 66 or 44 a page;
 * the hit test's rows and MORE's next start (start + n) follow ix->p98 */
void pdos_pedia_index_build98(const PdosPediaData *d, int cat, int start, PdosPediaIdx *out);
/* O8:0426..0492: a press at (x, y): *col, *row (-1 above y 16) and the entry 26 col + row */
int pdos_pedia_index_at(int width, int32_t x, int32_t y, int *col, int *row);
enum { PDOS_PEDIA_HIT_NONE = 0, PDOS_PEDIA_HIT_ENTRY, PDOS_PEDIA_HIT_MORE, PDOS_PEDIA_HIT_EXIT };
/* O8:05B7..0619: the press's meaning on index ix (right: the right button): ENTRY with *k the entry drawn, MORE,
 * EXIT, or NONE (a place without an entry: DOS draws the index again) */
int pdos_pedia_index_hit(const PdosPediaIdx *ix, int right, int32_t x, int32_t y, int *k);
/* O8:0000's MORE: the next start (start + 78 when more, else 0) */
int pdos_pedia_index_next(const PdosPediaIdx *ix);
/* the index on page 0 of m (font 1, the play palette in m's DAC is the caller's); ix->p98: OVL10's colours (D:1AE2 of
 * DOS's: the screen 5, the bar and the list 13, the title 6, EXIT and MORE 4) and MORE for the complete index, the
 * advances and the improvements (1000:0116) */
void pdos_pedia_index_draw(PdosMach *m, const PdosPediaData *d, const PdosPediaIdx *ix);

/* ---- decision 10's pairing (the core's lists) ------------------------------------------------------------------ */
/* the core's ShowPediaEntry category (1..5) and index as DOS's (category, item): 1, or 0 outside */
int pdos_pedia_from_core(int category, int index, int *cat, int *item);
/* the position of DOS's (cat, item) in the core's original list: section id cat + 1 in ids[0..4] (the section's block
 * from ends[]), position item - 1 for an improvement, else item; -1 when the section is not listed or the position is
 * outside its block (count: g_pediaEntryCount) */
int pdos_pedia_core_pos(int cat, int item, const int16_t ids[5], const int16_t ends[5], int count);

/* ---- the entry's rules (pure) ---------------------------------------------------------------------------------- */
/* the first cell of a lookup table (n bytes) equal to item (the bytes sign-extended, O8:16CA..16F0), -1 none */
int pdos_pedia_cell(const uint8_t *tab, uint32_t n, int item);
typedef struct PdosPediaCell {
    int file;                        /* the picture's PDOS_F_ id */
    const char *name98;              /* OPT-GFX-PC98-05: the PC-98 picture's name (pdos_pedia_cell_rect98) */
    int16_t sx, sy, w, h;            /* the source rectangle after O8:16F7's clip and centring */
    int16_t dx, dy;                  /* the destination (cx - w / 2, cy - h / 2) */
} PdosPediaCell;
/* the cell of category 0, 2 or 3 (O8:0774..07AF, 0A28..0A5C, 0B25..0B62) through O8:16F7: 1, or 0 (another category,
 * a cell of -1) */
int pdos_pedia_cell_rect(int cat, int cell, PdosPediaCell *c);
/* OPT-GFX-PC98-05: the PC-98's cell of category 0, 2 or 3 (OVL10 1000:06FA..07A0, 0A3B.., 0B2A..) through its copy
 * 1000:19FA (clipped to 639 x 399, narrowed as O8:16F7), in PC-98 pixels: ICONPG<1 + cell / 9>.PIC's 222 x 138
 * cells at +2 (220 x 136, centred at (124, 84)), ICONPG<A + cell / 6>.PIC's 320 x 122 at +4 in x (316 x 122, at
 * (176, 84)), ICONPGT<1 + cell / 6>.PIC's 214 x 174 at (+2, +10) (212 x 154, at (152, 92)); c->name98 the picture */
int pdos_pedia_cell_rect98(int cat, int cell, PdosPediaCell *c);
/* O8:16F7(sx, sy, w, h, cx, cy): the rectangle clipped to 319 x 199 and narrowed to 2 cx when cx < w / 2 */
void pdos_pedia_copy_rect(int16_t sx, int16_t sy, int16_t w, int16_t h, int16_t cx, int16_t cy, PdosPediaCell *c);
/* CITYPIX2's cell of improvement item (O8:0904..0973): 1 with its top-left for items 2..21, else 0 */
int pdos_pedia_impr_cell(int item, int16_t *sx, int16_t *sy);
/* R:0D12:7045: the page-2 source of improvement n's 18 x 10 icon: 1, or 0 for n 22..24 (none) */
int pdos_pedia_bicon_rect(int n, int16_t *sx, int16_t *sy);
/* O8:06CC..06F5: the centre x of the name, the label and the source */
int16_t pdos_pedia_centre(int cat, int item, int nopic);
/* the label's PEDIA_TEXTS index (O8:07D6, 09CC, 09D2, 0A83, 0B89, 0BAF) */
int pdos_pedia_label(int cat, int item);

/* a detail line of page B (O8:0BB5..1635): a text (transparent, colour), a centred text, a unit shape D4CE[arg] or the
 * icon of improvement arg at (x, y) */
enum { PDOS_PL_TEXT = 1, PDOS_PL_CENTRED, PDOS_PL_SHAPE, PDOS_PL_BICON };
typedef struct PdosPediaLine {
    uint8_t kind;
    uint8_t colour;
    int16_t x, y;
    int16_t arg;
    uint8_t text[PDOS_PEDIA_LINE];
} PdosPediaLine;
/* the details of (cat, item) from y (the y after the body: 76 for an advance), cx and the background bg (the "Allows:"
 * erasure): the lines (at most max) */
int pdos_pedia_details(const PdosPediaData *d, int cat, int item, int16_t y, int16_t cx, uint8_t bg,
                       PdosPediaLine *out, int max);
/* OPT-GFX-PC98-05: a detail line's colour as OVL10 draws it (1000:0E44..193A): DOS's 12 is 0 on an advance (its
 * units, in [BBF0]) and 4 elsewhere; the source's 7 is 2; a unit's moves (the PC-98's 0, white on its white ground)
 * 11, black (port choice); the others as DOS's */
uint8_t pdos_pedia_colour98(int cat, uint8_t colour);

/* ---- drawing (pure: the machine is the caller's) --------------------------------------------------------------- */
typedef struct PdosPediaPage {
    int8_t cat;
    int16_t item;
    uint8_t nopic;                   /* DGROUP:3C62 (the production list's help) */
    uint8_t option;                  /* the game option 40h */
    uint8_t has_a;                   /* page A shown (the option and the "*NAME" section) */
    uint8_t bg;                      /* the screen's colour: 253, 255 without pictures */
    int16_t cx;
    uint8_t p98;                     /* OPT-GFX-PC98-05: OVL10's page on the PC-98 driver's machine */
    uint8_t text_c;                  /* the body's colour: 1 (DOS), the category's [BBF0] (PC-98) */
    int16_t text_y;                  /* the body's y: 76 (DOS), 80, 76, 100, 86, 92 by category (PC-98) */
    uint8_t key[PDOS_PEDIA_NAME + 2];   /* "*" + the name upper-cased */
} PdosPediaPage;
/* O8:062A..0838: the page's frame (screen, border with rng, picture and palette in m's DAC, label, name) and pg;
 * iface: DGROUP:6B34 (pdos_iface_save).  OPT-GFX-PC98-05, on the PC-98 driver's machine (m->p98), OVL10 1000:0628:
 * the category's palette (ICONPG1, HILL, ICONPGA, ICONPGT1, ICONPG1 .PIC) into the DAC's 0..15, the screen in the
 * category's ground, the border 154C:2D4A (three frames in 15), the PC-98's picture (pdos_pedia_cell_rect98; an
 * improvement's sprite item - 2 of CITYPIX3.SPC with Combustion, else CITYPIX2.SPC, at PC-98 (74, 34)), always (the
 * no-picture path is dead, 1000:0661), no unit shape, the label and the name (as stored) in the category's colours;
 * page A and B's text from the category's y in its [BBF0] */
void pdos_pedia_page_base(PdosMach *m, const PdosPediaData *d, int cat, int item, int nopic, int option,
                          const uint8_t iface[48], PdosRand *rng, PdosPediaPage *pg);
/* page A (O8:0846..0878): the body; 0 when there is none (no option or no section) */
int pdos_pedia_page_a(PdosMach *m, const PdosPediaPage *pg);
/* page B (O8:087D..1655): page A's text area filled when there was one, the second body, the details.  PC-98
 * (pg->p98): an advance's own page (1000:0DA0: the play palette, (5, 5, 310, 190) in 13, the name centred at
 * (160, 20) in 0, the details from y 80 centred at 160), else the text area from the category's y erased in its
 * ground (1000:08FC); the details in pdos_pedia_colour98's colours, the improvements' icons the PC-98's */
void pdos_pedia_page_b(PdosMach *m, const PdosPediaData *d, const PdosPediaPage *pg);

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosPediaQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);          /* emulated memory: the bytes copied */
    const PdosPic *(*pic)(int file);                                  /* a DOS picture of the store */
    const uint8_t *(*tab)(int table, uint32_t *len);                  /* pdos_table */
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);      /* pdos_table_str */
    int (*section)(int file, const char *name, const uint8_t **text, uint32_t *len);   /* pdos_text_section */
    const struct PdosShape *(*shape)(int family, int index);          /* pdos_shape */
    int (*lb_count)(uint16_t lb);                                     /* w16q_lb_count */
    int (*lb_item)(uint16_t lb, int i, char *buf, int max);           /* w16q_lb_item */
    uint16_t (*active)(void);                                         /* w16q_active */
    uint16_t (*list_box)(uint16_t dlg);   /* dialog dlg's LISTBOX 103 (w16q_wnd_first / _next, w16q_wnd), 0 none */
    int (*focus_ok)(uint16_t dlg);        /* 1: the keyboard focus is dialog dlg's OK button 101 (w16q_focus) */
    int (*a_size)(int32_t *w, int32_t *h);   /* extension D7h2: the A canvas's size (w16q_screen), 1; 0 none */
} PdosPediaQ;
void pdos_pedia_set_query(const PdosPediaQ *q);   /* NULL: the default; members left NULL keep theirs */
/* the data of the run (the registry's tables, the core's human player and source of advance item: -1 none) */
int pdos_pedia_data(PdosPediaData *d, int item);

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
void pdos_pedia_reset(void);
void pdos_pedia_on_event(const struct ObsEvent *e);      /* before the shadow engine's */
void pdos_pedia_on_probe(const struct ObsProbe *p);      /* entries and exits */
enum { PDOS_PEDIA_S_OFF = 0, PDOS_PEDIA_S_INDEX, PDOS_PEDIA_S_WAIT, PDOS_PEDIA_S_PAGE, PDOS_PEDIA_S_TURN };
/* the DOS view now: OFF, INDEX (the index with the core's list dialog active), WAIT (the index without that dialog
 * active, or ShowCivilopediaEntry before its page), PAGE (an entry page in the core's wait), TURN (a terrain's page A
 * over the core's single wait); *dlg the section's list dialog or the entry's dialog 130 (0 none yet) */
int pdos_pedia_state(uint16_t *dlg);
int pdos_pedia_shown(void);
int pdos_pedia_pointer_hidden(void);
/* area C's decision (I-pedia; kind 0: a key; 1: a press, right the right button, at the N point x, y; 2: a release,
 * nothing): on the index out->act PDOS_RDV_PICK with the core's list item k, PDOS_RDV_ESCAPE (EXIT: the list dialog's
 * cancel, FCE) or PDOS_RDV_NONE (MORE drawn here, or nothing); on a page PDOS_RDV_RETURN (the core's wait ends:
 * RunPediaModalLoop's Return) or, in TURN, PDOS_RDV_NONE with page B drawn here (pdos_pedia_turn) */
void pdos_pedia_decide(int kind, unsigned vk, int right, int32_t x, int32_t y, uint64_t t_us, struct PdosRdIn *out);
/* the turn: page B of a terrain drawn (DOS's second wait without the core's) */
void pdos_pedia_turn(uint64_t t_us);
/* the section's list dialog and its list box (control 103): 1 while it exists */
int pdos_pedia_list(uint16_t *dlg, uint16_t *lb);
/* the shadow owner "palace" asks (pdos_scn_palace.c): 1 with res for dialog 130's windows (logical) and the pedia
 * port's bitmap (device resolution) while the Civilopedia runs */
int pdos_pedia_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set,
                     struct PdosShadowRes *res);
void pdos_pedia_absorb(void);
void *pdos_pedia_mark(void);
int pdos_pedia_owns(struct PdosShadow *s);
/* the step log (pdos_seq.c's timeline.log sink): "pedia_index" (arg the category), "pedia_page" (arg 100 cat + page),
 * "pedia_pick" (arg the list item), "pedia_end" (arg the exit kind) */
void pdos_pedia_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosPediaDiag {
    uint32_t indexes;                /* index pages drawn */
    uint32_t pages;                  /* entry pages drawn (base) */
    uint32_t pages_a;                /* page A shown */
    uint32_t pages_b;                /* page B drawn */
    uint32_t turns;                  /* terrain turns */
    uint32_t picks;                  /* index entries paired with a core list item */
    uint32_t pick_none;              /* an entry without its core item (no position, no list item, no list) */
    uint32_t mores;
    uint32_t exits;
    uint32_t passes;                 /* a page's Return, or Space on its focused OK, passed (the core's continue) */
    uint32_t nopic;                  /* pages without pictures (the production help) */
    uint32_t cell_none;              /* a cell lookup of -1 (no picture) */
    uint32_t pic_missing;
    uint32_t skip_a;                 /* the option without "*NAME": the core waits twice where DOS waits once */
    uint32_t restores;               /* the N page restored after ShowCivilopediaEntry */
    uint32_t ends;
    uint32_t absorbed;
    uint32_t unread;
    uint32_t covers;                 /* extension D7h2: entry pages put above every box (the N and A covers) */
    uint32_t holds;                  /* extension D7h3: entries opened over a ready N row (N frame held) */
} PdosPediaDiag;
const PdosPediaDiag *pdos_pedia_diag(void);
/* "pedia indexes .. pages .. pages_a .. pages_b .. turns .. picks .. pick_none .. mores .. exits .. passes .. nopic
 * .. cell_none .. pic_missing .. skip_a .. restores .. ends .. absorbed .. unread .. covers .. holds .." */
const char *pdos_pedia_diag_line(void);

#endif /* PDOS_SCN_PEDIA_H */
