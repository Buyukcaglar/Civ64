/*
 * pdos_rdlg.h - the class R dialogs of extension D7f (docs/verify/BRIEF-d7.md D7f; design
 * docs/verify/ext-d1-draft-B.md 11.2..11.4 "List", "Text entry", "Production list", "Unit stack popup"; draft C
 * C.12.5, C.12.7 I-text, C.12.8 I-menu, I-stack, Find City; DOS-PROFILE.md rows 12, 15, 17, 18, 87).
 *
 * Each core dialog below is shown in the DOS graphics as the DOS game shows its counterpart, from the core's control
 * tree and state read through w16q_* (P0: no core call, no emulation write, no random number):
 *   - dialog 140, ChooseCityProduction's list (row 17, also row 86): the DOS production menu R:0ADE:0421, a menu box
 *     R:0238:0008(text, 80, 8) (SCENES-PLAY 7.12): the header DGROUP:222A + the city's name + DGROUP:2242's "?"
 *     (decision 15), one row per core item (the core's item text: the same name, turns and "ADM:" form as R:0ADE's
 *     strings, ruling 6), font 2 when 1 + entries is above 20 or the menu is paged, else font 1 (R:0ADE:1438..1449),
 *     "(HELP AVAILABLE)" (DGROUP:2FA0 = 1 at R:0ADE:144E; pdos_ui.h's help line, R:1D05:075B..0796).  1 + entries
 *     above 30 page as DOS pages them for the human player's city without the status bit 10h (R:0ADE:08DD..0949):
 *     page 1 the units and DOS's "more..." (DGROUP:225F), page 2 the improvements and wonders and "more..."
 *     (DGROUP:2268), each "more..." switching the page (R:0ADE:1474..1489).  P19 settled: the advisor boxes are not
 *     drawn (R:0ADE:13CA..1424 draws them before the menu; the builder keeps room for them: pdos_rd_prod_rows takes
 *     no advisor input).  The header has no icon: R:0ADE:0421 never sets DGROUP:2F9E (R:1D05:0613's portrait);
 *   - dialog 131, ShowFindCityDialog's list (row 12, the screen of row 32): P16 settled, the core's sorted list as a DOS
 *     menu box in the play font 1 with the core's prompt as its header (DOS has a typed-name box there, O23:0319, not
 *     shown); the rows that fit (R:1D05:057D's clamp) as a window that follows the bar (a port choice: no "more..."
 *     row DOS lacks, the user's rule of 2026-10-16);
 *   - dialog 137, RunTextEntryDialog (row 15, also row 89 and the founding prompt): the DOS city-name box O23:0000
 *     (SCENES 10.4): R:0000:0BFA(80, 80, 160, 32, 15), R:1D05:0A05 outline 11, the prompt "City Name..."
 *     (DGROUP:539E) at (88, 82) in colour 0, the field O23:0414(88, 96, 12) drawn as D5d's name field draws it
 *     (pdos_scn_setup.c: cells, the caret's cell recoloured 15 -> 11 by pdos_fx's blink), font 1 (R:0D12:56AF);
 *   - dialog 141, ShowUnitStackDialog (row 18): the DOS popup R:0866:1F69 (SCENES-PLAY 7.19): R:1D05:096C(100, 96 - 8n,
 *     120, 16n + 5, 3), per row r (y0 = top + 5 + 16 r) the unit at (106, y0) (R:1AEA:0FB3: its shape
 *     D4CE[64 + 32 civ + type] and marks), its type name (DGROUP:112A + 22h type) + " (V)" (DGROUP:2224) for a veteran
 *     at (128, y0) in colour 15 and its home city's name (DGROUP:2913 "NONE" for none) at (128, y0 + 8) in colour 14,
 *     at most 12 rows; no highlight (R:0866:2110's bar is drawn only without a mouse, DGROUP:1A3C = 0 at
 *     R:0866:20EE; the pointer is always present);
 *   - the buy question (row 87): ShowTextDialog's MenuZ box at 1030:5CCF, as the DOS menu box R:0238:0008(text, 100,
 *     80) of R:0D12:4CDF..4E37: "Cost to complete" (DGROUP:266E), the production's name, ": $" (DGROUP:2680) and the
 *     cost, "Treasury: $" (DGROUP:2684) and the treasury, "CIVIL DISORDER" (DGROUP:2693) or the rows " Yes", " No"
 *     (DGROUP:26A3, DOS's order: row 0 Yes is core item 1, row 1 No is core item 0), font 1 (R:0D12:4E21).
 *
 * The highlight (the orchestrator's ruling H2): exactly where R:1D05:0238..0332 draws it: row 0 at the opening ([2F9A]
 * is -1 for these callers), moved by Up and Down (no wrap), a hotkey (the next row whose hotkey matches on its low 5
 * bits, R:1D05:03FD..03E0) and a held button dragged over the rows; never by a hover without a button.  It is the DOS
 * view's own bar; the core's selection is set only when a row is chosen (the core's list item selected, then its OK),
 * so the core's opening selection (the current production) is never shown.
 *
 * Placement (11.3): on the N canvas over an N scene (the DOS city screen) at the DOS position, on the A canvas at 2x at
 * the Windows dialog's top-left (Choice B16), its window hidden by D6fS-a's covers.  Hit geometry: pdos_r_hit for the
 * menu-box elements; pdos_rdlg_hit for every element (the stack's rows by R:0866:21C6..21EF).
 *
 * Input (area C, pdos_adapt.c scene PDOS_AS_RLIST, decision PDOS_DEC_RLIST; I-text, PDOS_AS_TEXT, for the entry):
 * pdos_rdlg_key, pdos_rdlg_press and pdos_rdlg_choose decide; the translations' acts PDOS_A_LBPICK (pdos_rdlg_lb_pick:
 * the Windows keys and clicks that make list item k the list box's selection, from its live state, as steps that
 * pdos_adapt.c makes events of: the filter stage alone makes events, I1), PDOS_A_LBHELP (the
 * production dialog's HELP button 103) and PDOS_A_STACKROW (a click on the core's row r, UnitStackDialogSubclassProc
 * 11C0:3702: (y - 5) / 33); the predicates PDOS_PR_LB_SEL, PDOS_PR_LB_DONE and PDOS_PR_STACK_WOKEN read
 * pdos_rdlg_pend_state.
 *
 * Pure parts (tests): the production rows and font, the list window, the field layout, the stack's geometry, the buy
 * text's parts, the pick's steps.  The observer side is under CIV_OBSERVER.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_RDLG_H
#define PDOS_RDLG_H

#include <stddef.h>
#include <stdint.h>

#include "host.h"
#include "pdos_compose.h"
#include "pdos_mach.h"

struct ObsEvent;
struct ObsProbe;
struct PdosPendState;

enum PdosRdKind {
    PDOS_RL_NONE = 0,
    PDOS_RL_PROD,                    /* dialog 140 (row 17) */
    PDOS_RL_FIND,                    /* dialog 131 (row 12) */
    PDOS_RL_ENTRY,                   /* dialog 137 (row 15) */
    PDOS_RL_STACK,                   /* dialog 141 (row 18) */
    PDOS_RL_BUY,                     /* ShowTextDialog's dialog 136 at 1030:5CCF (row 87) */
    PDOS_RL_NOTE                     /* extension D7g2: dialog 135 of ShowInstantAdvice or ShowErrorNote (rows 13,
                                        117, 118) */
};

/* ---- the production menu (R:0ADE:0421) --------------------------------------------------------------------------- */
#define PDOS_RL_PAGE_LIMIT 30        /* R:0ADE:08F4: cmp [bp-0Ah], 1Eh; jle: 1 + entries above 30 page */
#define PDOS_RL_FONT2_LIMIT 20       /* R:0ADE:1438: cmp [bp-0Ah], 14h; jg: 1 + entries above 20 take font 2 */
#define PDOS_RL_STATUS_NOPAGE 0x10u  /* R:0ADE:08ED: test [city + 70F2h], 10h: no paging */
#define PDOS_RL_MORE (-2)            /* a row's item: DOS's "more..." (the other page) */
#define PDOS_RL_PROD_X 0x50          /* R:0ADE:1458: R:0238:0008's x 80 */
#define PDOS_RL_PROD_Y 0x08          /* R:0ADE:1454: its y 8 */
#define PDOS_RL_ROWS 31              /* rows of one box: 30 entries and "more..." */
/* the rows of a production menu of n core items (the first nunits of them units, the core's order: units, then
 * improvements and wonders, as R:0ADE:0421 adds them) on page `page`: 0 all (no paging), 1 the units and "more...",
 * 2 the others and "more...".  Fills items[] with each row's core item (PDOS_RL_MORE for "more...") and returns the
 * rows (at most max) */
int pdos_rd_prod_rows(int n, int nunits, int page, int16_t *items, int max);
/* the paging rule: 1 when n entries page (1 + n above 30, nopage clear: the human player's city without status bit
 * 10h) */
int pdos_rd_prod_pages(int n, int nopage);
/* the font: 2 when 1 + n is above 20 or the menu is paged, else 1 (R:0ADE:1438..1449) */
int pdos_rd_prod_font(int n, int paged);

/* ---- Find City's window (P16) ------------------------------------------------------------------------------------- */
#define PDOS_RL_FIND_X 0x40          /* port choice: the N position of the box, the x of DOS's typed-name box O23:0319 */
#define PDOS_RL_FIND_Y 0x08          /* port choice: its y, the production menu's */
#define PDOS_RL_FIND_FONT 1          /* P16: the play font 1 */
/* the first item shown so that `bar` is in view among `rows` (keeping `first` when it already is); 0..n - rows */
int pdos_rd_window(int n, int rows, int first, int bar);

/* ---- the list box pick (PDOS_A_LBPICK) ---------------------------------------------------------------------------- */
typedef struct PdosRdLb {
    int16_t n, sel, top, rows;       /* the LISTBOX's items, selection, first shown item, rows that fit (user_listbox.c) */
    int16_t item_h;                  /* the font's height: its WM_SETFONT g_civFonts[16] (1170:0696, 1098:1AF5) */
    int16_t l, t, r, b;              /* its client rectangle, screen coordinates */
    uint8_t focus;                   /* the list box has the keyboard focus */
    /* ---- extension D7h: 0 for one column; else LBS_MULTICOLUMN with columns of colw pixels (LB_SETCOLUMNWIDTH; the
     * Civilopedia's list, RunListBoxDialog 1098:1AB5..1AFF: a third of its width): user_listbox.c's multicolumn rules,
     * items down the columns, rows per column, the columns wholly in the client the visible ones (vis_cols), the first
     * shown item a multiple of rows ---- */
    int16_t colw;
} PdosRdLb;
/* one step of the pick: a key (click 0: its press and release, vk and scan; 2 events) or a click (click 1: the move to
 * x, y, the press and the release there; 3 events), as Windows events of frame 0 that pdos_adapt.c makes */
typedef struct PdosRdStep {
    uint8_t click;
    uint16_t vk, scan;
    int16_t x, y;
} PdosRdStep;
#define PDOS_RD_STEPS 16             /* the steps a pick writes at most (its loop's guard) */
/* the steps (out: PDOS_RD_STEPS) whose Windows events move the list box's selection toward item k, their events at most
 * `room`: a click on k when it is shown (at the middle of its row); else, without the focus, a click on the shown row
 * nearest to k (it takes the focus); then keys while there is room: Home or End when that shows k, else Page Down or
 * Page Up (user_listbox.c keydown: the selection +- rows - 1, then scrolled into view), and a click on k once it is
 * shown.  The predicted selection and first item after them in *psel, *ptop.  Returns the steps; 0 when k is already
 * selected; -1 for no list, k out of range or no room.  Extension D7h: with colw (multicolumn) a click on k when its
 * column is one of the visible ones (at its row's middle in its column), the nearest visible item without the focus,
 * then Home or End when that shows k, else Page Down or Page Up (the selection +- rows times the visible columns, then
 * its column scrolled into view: user_listbox.c ensure_visible), and the click on k once shown */
int pdos_rd_lb_pick(const PdosRdLb *lb, int k, PdosRdStep *out, int room, int16_t *psel, int16_t *ptop);

/* ---- the text entry's field (O23:0414; D5d's model) --------------------------------------------------------------- */
#define PDOS_RL_ENTRY_X 0x50         /* O23:001C..0020: R:0000:0BFA's x and y 80 */
#define PDOS_RL_ENTRY_Y 0x50
#define PDOS_RL_ENTRY_W 0xA0         /* O23:0018: 160 */
#define PDOS_RL_ENTRY_H 0x20         /* O23:0014: 32 */
#define PDOS_RL_ENTRY_FILL 15        /* O23:0010: the box's colour */
#define PDOS_RL_ENTRY_OUTLINE 0x0B   /* O23:002D: R:1D05:0A05's colour 11 */
#define PDOS_RL_PROMPT_X 0x58        /* O23:004D: R:0182:005C's x 88 */
#define PDOS_RL_PROMPT_Y 0x52        /* O23:0049: its y 82 */
#define PDOS_RL_FIELD_X 0x58         /* O23:0075: O23:0414's x 88 */
#define PDOS_RL_FIELD_Y 0x60         /* O23:0071: its y 96 */
#define PDOS_RL_FIELD_MAX 0x0C       /* O23:006D: its max 12 */
#define PDOS_RL_FIELD_COLOUR 15      /* O23:041B: the field's fill, the port's background */
#define PDOS_RL_CELL 8               /* O23:06DB: each cell's 8 x 8 fill */
#define PDOS_RL_CURSOR_H 0x0A        /* O23:04C5: the cursor's recolour height 10 */
#define PDOS_RL_CURSOR 0x0B          /* O23:04BD..04C1: colour 15 -> 11 */
#define PDOS_RL_ENTRY_FONT 1         /* R:0D12:56AF: the port's font 1 before O23:0000 (City > Rename) */
#define PDOS_RL_FIELD_ROOM 18        /* port choice: the most cells whose outline (8 n + 8 at x 88) stays in the box */
#define PDOS_RL_CELLS 64
typedef struct PdosRdField {
    uint8_t cell[PDOS_RL_CELLS];     /* the text folded to DOS bytes (pdos_fold_byte per core byte) */
    int16_t cells;                   /* its cells */
    int16_t caret;                   /* the caret's cell (the EDIT's moving end) */
    int16_t n;                       /* the field's capacity drawn (D5d: the DOS max, grown to cells + 1 up to the room) */
    int16_t first;                   /* the first cell shown */
} PdosRdField;
/* the core's text and caret (a byte index) as the field's cells; first kept when the caret stays in view; limit: the
 * EDIT's (0 none) */
void pdos_rd_field_layout(PdosRdField *f, const char *text, int caret, int limit);
/* the box, prompt and field on p (DOS coordinates, p's font): the cursor's x and width in *cx, *cw (O23:073B..0756) */
void pdos_rd_entry_draw(PdosPort *p, const PdosRdField *f, const uint8_t *prompt, int16_t *cx, int16_t *cw);

/* ---- the unit stack popup (R:0866:1F69) --------------------------------------------------------------------------- */
#define PDOS_RL_STACK_MAX 12         /* R:0866:1FC0: cmp [bp-28h], 0Ch */
#define PDOS_RL_STACK_X 0x64         /* R:0866:1FF8: R:1D05:096C's x 100 */
#define PDOS_RL_STACK_W 0x78         /* R:0866:1FF1: 120 */
#define PDOS_RL_STACK_COLOUR 3       /* R:0866:1FE2 */
#define PDOS_RL_STACK_SHAPE_X 0x6A   /* R:0866:201B: R:1AEA:0FB3's x 106 */
#define PDOS_RL_STACK_TEXT_X 0x80    /* R:0866:2071, 20AF: R:0182:005C's x 128 */
#define PDOS_RL_STACK_NAME 15        /* R:0866:206A: the type name's colour */
#define PDOS_RL_STACK_HOME 14        /* R:0866:20A4: the home city's colour */
#define PDOS_RL_STACK_HIT_L 0x64     /* R:0866:21C6: the mouse x above 100 */
#define PDOS_RL_STACK_HIT_R 0xDC     /* R:0866:21D0: the mouse x below 220 */
typedef struct PdosRdUnit {
    int16_t id;                      /* the unit's index (the core's) */
    uint8_t type;                    /* unit + 3 (R:0866:203F: [si - 7E29h]) */
    uint8_t veteran;                 /* unit flag 20h (R:0866:2053) */
    uint8_t name[24];                /* the type's DOS name and " (V)", DOS bytes */
    uint8_t home[24];                /* the home city's name, DOS bytes */
} PdosRdUnit;
/* the box's top: 96 - 8 n (R:0866:1FD3..1FDF) */
int16_t pdos_rd_stack_top(int n);
/* the row under the DOS point (R:0866:21C6..21EF: x in 101..219, row (y - top - 5) / 16 truncated toward zero, in
 * 0..n - 1), -1 none */
int pdos_rd_stack_row(int n, int32_t x, int32_t y);
/* the popup on p (DOS coordinates, p's machine m): the box, then per row the unit (unit(civ, id, x, y) when not NULL,
 * else its shape alone), the name and the home, in p's font */
typedef void (*PdosRdUnitFn)(PdosPort *p, int civ, int unit, int16_t x, int16_t y);
void pdos_rd_stack_draw(PdosPort *p, PdosMach *m, int civ, const PdosRdUnit *u, int n, PdosRdUnitFn unit);

/* ---- the buy question (R:0D12:4CDF..4E37) ------------------------------------------------------------------------ */
#define PDOS_RL_BUY_X 0x64           /* R:0D12:4E2A: R:0238:0008's x 100 */
#define PDOS_RL_BUY_Y 0x50           /* R:0D12:4E26: its y 80 */
#define PDOS_RL_BUY_FONT 1           /* R:0D12:4E21 */
#define PDOS_RL_BUY_RA 0x10305CD4u   /* ShowTextDialog's return address at 1030:5CCF (the buy question) */
/* the core's text (1030:5B63..5CAD: "Cost to complete " name ": $" cost "\rTreasury: $" gold "\r" and either
 * "CIVIL DISORDER\r" or the items): the name, the cost's and the gold's digits, the disorder line.  1, or 0 when the
 * text has another form (the generic box is kept) */
int pdos_rd_buy_parts(const char *text, char *name, size_t ncap, char *cost, size_t ccap, char *gold, size_t gcap,
                      int *disorder);

/* ---- area C (pdos_adapt.c) ---------------------------------------------------------------------------------------- */
enum PdosRdAct {
    PDOS_RDV_NONE = 0,               /* nothing for the core (a view action, or consumed) */
    PDOS_RDV_PICK,                   /* list item k chosen: its selection, then Return */
    PDOS_RDV_HELP,                   /* list item k's help: its selection, then the HELP button */
    PDOS_RDV_MZ,                     /* the buy box's core MenuZ item k chosen */
    PDOS_RDV_RETURN,                 /* Return now (the stack's end) */
    PDOS_RDV_STACK,                  /* the stack's row k clicked (the popup stays: more than one unit) */
    PDOS_RDV_STACK1,                 /* the stack's row k clicked, then Return (one unit: DOS's popup ends) */
    PDOS_RDV_DRAG,                   /* a press on a box: the highlight follows the held button (C.12.5) */
    PDOS_RDV_ESCAPE,                 /* the DOS -1 (a release outside the box): the dialog's own cancel (FCE) */
    PDOS_RDV_PASS                    /* extension D7h: the key itself to the core (it is the core's own continue) */
};
typedef struct PdosRdIn {
    uint8_t act;                     /* PdosRdAct */
    int16_t k;                       /* the item, row */
    uint16_t dlg;                    /* the dialog decided on */
} PdosRdIn;
/* the topmost D7f element on `canvas` (PDOS_CV_N or PDOS_CV_A): its kind (0: none), its dialog window, the core
 * ready (the dialog shown, enabled and active; the buy box: its MenuZ in its input loop; the entry: its EDIT focused) */
int pdos_rdlg_top(int canvas, uint16_t *dlg, int *ready);
/* the DOS box's meaning of a key press on the topmost element of `canvas` (alt: Alt held): a view action is applied
 * here (the bar moved, a page switched) */
void pdos_rdlg_key(int canvas, unsigned vk, unsigned ch, int alt, PdosRdIn *out);
/* a press (right 0 or 1) at a frame point (frame: PDOS_FRAME_N or PDOS_FRAME_A): the stack decides at the press
 * (R:0866:20F5..21EF); a menu box's press highlights the row under it (DRAG; R:1D05:014D..01D9) */
void pdos_rdlg_press(int frame, int right, int32_t x, int32_t y, PdosRdIn *out);
/* the release of a drag (right: the right button, DOS's help flag DGROUP:2F9C) on row `row` of element dlg (-1:
 * outside): the row chosen (a "more..." row switches the page; the production menu's help) */
void pdos_rdlg_choose(uint16_t dlg, int row, int right, PdosRdIn *out);
/* the row and core item under a frame point on element dlg: 1, or 0 (outside, a header) */
int pdos_rdlg_hit(int frame, uint16_t dlg, int32_t x, int32_t y, int *row, int *item);
/* the drag highlight (a view action): 1, or 0 for no such element */
int pdos_rdlg_view_row(uint16_t dlg, int row);
/* the translations' acts at their release (pdos_adapt_resolve): the pick's steps (out: PDOS_RD_STEPS, their events at
 * most room), the clicks' points; -1 or 0 when not possible now */
int pdos_rdlg_lb_pick(int k, PdosRdStep *out, int room);
int pdos_rdlg_help_point(int16_t *x, int16_t *y);
int pdos_rdlg_stack_point(int row, int16_t *x, int16_t *y);
/* the predicates' state (pdos_pend.c's default source): lb_sel, lb_done, stack_row and their known bits */
void pdos_rdlg_pend_state(struct PdosPendState *s);

/* ---- the profile's calls ------------------------------------------------------------------------------------------ */
void pdos_rdlg_reset(void);
void pdos_rdlg_on_event(const struct ObsEvent *e);
void pdos_rdlg_on_probe(const struct ObsProbe *p);
void pdos_rdlg_present(void);        /* every core present: the canvas and place of each element */
int pdos_rdlg_owns(uint16_t dlg);    /* 1 when the dialog is shown by this module (pdos_reskin leaves its MenuZ box) */
/* ---- extension D7g2: the notes (O4:02D3, O4:03AA; DOS-PROFILE rows 13, 117, 118; SCENES-PLAY 7.18) -------------- */
/* ShowTextNoteDialog 10E0:03A2's dialog 135 called from ShowInstantAdvice 10E0:077F (row 117) or ShowErrorNote
 * 10E0:07E8 (row 118) is shown as DOS's note: R:0000:0BFA(56, 16, 208, 6 n + 10) in the form's fill colour and
 * R:1D05:0A05 the same rectangle's outline (x .. x + w, y .. y + h inclusive) in its outline colour; the port's font 2
 * (O4:0355..0359); "--- Civilization Note ---" (NOTE_TITLE, DGROUP:34E7, read at run time) centred at (160, 19) in
 * colour 0 (R:0182:00B3, O4:035E..036D); the section's text, R:1F4D:01AD's records each followed by one space with
 * R:1F4D:0471's tokens, by R:1F4D:0088(32, 64, 25, 15) (O4:0375..0385); n is R:1F4D:01AD's record count.  The DOS
 * conditions (O4:02DA..02E9: option bit 1 and a BC year; O4:03B1..03B8: the human player's turn) are the core's
 * (ShowInstantAdvice's and ShowErrorNote's own tests).  ShowHelpNote 10E0:0000's dialog 135 (row 116: D5e's help
 * screen in Customize, the Windows dialog in play) is not a note.  On the A canvas the note's element (209 x 6 n + 11
 * DOS pixels at 2x) is centred on dialog 135's Windows window, clamped (pdos_r_place_xy; the user's direction of
 * 2026-10-18 10:57), not at DOS's (56, 16). */
enum { PDOS_RL_NOTE_NONE = 0, PDOS_RL_NOTE_ADVICE, PDOS_RL_NOTE_ERROR };
#define PDOS_RL_NOTE_RA_HELP 0x10E00048u     /* ShowTextNoteDialog's return address in ShowHelpNote (10E0:0045) */
#define PDOS_RL_NOTE_RA_ADVICE 0x10E007E1u   /* in ShowInstantAdvice (10E0:07DE) */
#define PDOS_RL_NOTE_RA_ERROR 0x10E00842u    /* in ShowErrorNote (10E0:083F) */
#define PDOS_RL_NOTE_X 0x38          /* O4:032C, O4:0349: R:0000:0BFA's and R:1D05:0A05's x 56 */
#define PDOS_RL_NOTE_Y 0x10          /* O4:0328, O4:0345: y 16 */
#define PDOS_RL_NOTE_W 0xD0          /* O4:0324, O4:0341: w 208 */
#define PDOS_RL_NOTE_LINE 6          /* O4:0314..0317: h = 6 n + 10 */
#define PDOS_RL_NOTE_PAD 0x0A        /* O4:031C */
#define PDOS_RL_NOTE_FONT 2          /* O4:0359: [port + 10h] = 2 (O4:0391 sets 1 again) */
#define PDOS_RL_NOTE_TITLE_X 0xA0    /* O4:0365: R:0182:00B3's x 160 */
#define PDOS_RL_NOTE_TITLE_Y 0x13    /* O4:0361: y 19 */
#define PDOS_RL_NOTE_TITLE_INK 0     /* O4:035E: colour 0 */
#define PDOS_RL_NOTE_COLS 0x20       /* O4:0381: R:1F4D:0088's 32 columns */
#define PDOS_RL_NOTE_TEXT_X 0x40     /* O4:037D: x 64 */
#define PDOS_RL_NOTE_TEXT_Y 0x19     /* O4:0379: y 25 */
#define PDOS_RL_NOTE_INK 0x0F        /* O4:0375: colour 15 */
/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.20): the PC-98's OVL06 1000:0374 (advice) and 0454 (error), DOS's
 * places doubled: FillRect(70h, 20h, 1A0h, 12 n + 20, fill), DrawRect over it one PC-98 pixel wide (2243:09B8), the
 * title in 0, the text in its ink; colours of the play palette (BASE.PIC's) */
#define PDOS_RL_NOTE98_ADVICE_FILL 8u     /* 1000:03CC */
#define PDOS_RL_NOTE98_ADVICE_FRAME 6u    /* 1000:03E5 */
#define PDOS_RL_NOTE98_ADVICE_INK 0x0Fu   /* 1000:041E */
#define PDOS_RL_NOTE98_ERROR_FILL 4u      /* 1000:04A4 */
#define PDOS_RL_NOTE98_ERROR_FRAME 0x0Du  /* 1000:04BD */
#define PDOS_RL_NOTE98_ERROR_INK 0x0Du    /* 1000:04F6 */
/* the note form of ShowTextNoteDialog's return address during Customize phase custom_phase (pdos_custom_phase):
 * PDOS_RL_NOTE_ADVICE, PDOS_RL_NOTE_ERROR, or PDOS_RL_NOTE_NONE (ShowHelpNote's, any other, or any call while a
 * Customize view runs: D5e's help screen alone takes PDOS_AS_HELP there) */
int pdos_rd_note_form(uint32_t ra, int custom_phase);
/* the form's fill and outline colours: advice 2 and 10 (O4:031F, O4:033C), error 4 and 12 (O4:03EE, O4:040B) */
void pdos_rd_note_colours(int form, uint8_t *fill, uint8_t *outline);
/* the box's height for n text records: 6 n + 10 (O4:0314..031C); n below 0 counts as 0 */
int16_t pdos_rd_note_h(int n);
/* the lines R:1F4D:0088 draws of buf in `font` at `columns` (pdos_wrap_draw's breaks, without its stop at y 192) */
int pdos_rd_note_lines(const uint8_t *buf, int font, int16_t columns);
/* the note on p (DOS coordinates) for n records: the box, its outline, the title (NULL: none) and the text (NULL:
 * none; writable, restored) in PDOS_RL_NOTE_FONT; p's font restored */
void pdos_rd_note_draw(PdosPort *p, int form, int n, const uint8_t *title, uint8_t *text);

void pdos_rdlg_advance(uint64_t t_us);   /* the entry's cursor blink (pdos_fx) */
/* the A canvas rectangles of the own elements (the entry, the stack; the zoom layer's z order, pdos_reskin_a_rects):
 * the count */
int pdos_rdlg_a_rects(PresentRect *out, int max);
/* "rdlg creates .. shows .. builds .. on_a .. empty .. keys .. presses .. choices .. picks .. escapes .. refused ..
 * pages .. wakes .. notes .. note_paired ..": the dialogs found, shown and built (on the A canvas; a list box with no
 * row), area C's decisions, the list picks, the DOS -1s, the translations refused, the production menu's page
 * switches, the stack's wakes, the notes drawn and those with DOS's section text, "note_ax .. note_ay .. note_w ..
 * note_h .. note_cx .. note_cy ..": the last note's A element and its Windows window's centre (extension D7g2;
 * presentation-diag.log) */
const char *pdos_rdlg_diag_line(void);
/* the unit drawing of R:1AEA:0FB3 (the map layer's, pmap_dos.c; NULL: the shape alone) */
void pdos_rdlg_set_unit(void (*fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy, const PresentRect *clip));

/* ---- the tests' queries -------------------------------------------------------------------------------------------- */
typedef struct PdosRdQ {
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);   /* pdos_table_str */
    const uint8_t *(*tab)(int table, uint32_t *len);               /* pdos_table */
    const struct PdosShape *(*shape)(int family, int index);        /* pdos_shape */
} PdosRdQ;
void pdos_rdlg_set_query(const PdosRdQ *q);   /* NULL members: the defaults */

#endif /* PDOS_RDLG_H */
