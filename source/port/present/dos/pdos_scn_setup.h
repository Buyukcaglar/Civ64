/*
 * pdos_scn_setup.h - the DOS setup pages (extension D5c; SCENES 9, 9.1..9.3; design docs/verify/ext-d1-draft-B.md
 * 11.5, Choice B21; ext-d1-draft-C.md C.8.7, C.8.8, C.12.7; DOS-PROFILE.md row 21).  The DOS program's setup
 * R:01A8:087C -> O5:0000 drawn on page 0 of the N machine pdos_mn() from DOS static content and the core's flow
 * (pdos_seq.h's PdosCore, read only):
 *
 *   - preparation (R:01A8:08A8, O5:0000..0035): DIFFS.PIC with its palette into page 1 (R:1FA1:0220), page 1 copied
 *     to page 0 (O5:0024, G#20), font 7 (O5:0035);
 *   - the difficulty page (O5:003A..005B): the frameless menu box at (160, 35) (R:0238:0008; y odd, R:1D05:05E4)
 *     with the registry string SETUP_DIFFICULTY (DGROUP:3526); its result screen (O5:00A8..0129): the left part
 *     black (O5:00C0: R:0000:0BFA(0, 0, 150, 200, 0)), the chosen level's portrait from page 1 (x = 80 for an odd
 *     level, else 21; y = 35 d + 6; 53 x 47; O5:00D4..00FB) at (20, 100), page 1's (150, 0, 160, 200) copied back
 *     (O5:0121);
 *   - the competition page (O5:012E..0188): SETUP_COMPETITION + for k = 7 down to 3 the number k (itoa) +
 *     SETUP_CIVS; its result screen (O5:0198..021B): comp = clamp(6 - result, 2, 6), the portrait copied at
 *     (20 + 2 k, 100 + 3 k) for k = comp down to 0 (O5:01CE..021B), the box left as it is;
 *   - the tribe page (O5:0309..03D3): page 1's (150, 0, 160, 200) copied back (O5:03BA), then SETUP_TRIBE + for
 *     i = 1..comp + 1 the name of tribe record i (TRIBE_RECORDS + 3Ah i + 20h) + SETUP_TRIBE_SEP1, then for
 *     i = 1..comp + 1 the name of record i + 8 + SETUP_TRIBE_SEP2; its result screen (O5:04B7..0587, O5:062A..0645):
 *     row r is record r + 1 (r <= comp) or r - comp + 8; its plural (record + 10h; empty: the name + SETUP_PLURAL,
 *     O5:052E..0558) centred at (46, 92) in colour 15 (O5:0587, R:0182:00B3), then R:0000:0BFA(150, 0, 170, 200, 0).
 *
 * A page's text is cut into lines at its line feeds (R:1D05:0475: a last segment without one is dropped; a line
 * starting with a space is an item).  The box holds DOS's rows only (D5cR, the user's direction of 2026-10-16: no
 * added Go Back row on any page and no "Custom." row on the tribe page, superseding P17/B21's Go Back row and
 * orchestrator ruling 4's "Custom." row); the tribe page's DOS row k is the core's item k + 1, and the core's
 * "Custom." (item 0) has no row: it is reached as DOS reaches its -1, by Escape or a release outside the box
 * (pdos_adapt's I-setup rows).  While the core's selection is item 0 (its preselection) the bar stays where it is,
 * on row 0 when the page is new (R:1D05:0031).  The box is the menu-box model of pdos_ui.h (R:1D05:0031 / 0475; the
 * T4 setup page of B 11.5).
 *
 * The flow (draft C C.8.7, C.8.8, C.11.4):
 *   - pdos_setup_handover at the post-Birth steps' hand-over R:01A8:087C (pdos_birth_at_setup), the core at its
 *     Birth or setup: the difficulty page, the highlight on row 0 (T4, C.8.7) or on the core's selection;
 *   - pdos_setup_sync at every sequencer step: the core's setup MenuZ (kind PDOS_MZ_SETUP) ready at step s draws
 *     page s with the core's selection (B 11.5 "takeover without a redraw": an equal page moves only the highlight;
 *     D5cR: the core's Go Back and Custom. texts are not drawn, PDOS_DIAG_SETUP_TEXT stays 0); its exit with a choice
 *     (result >= 0, PdosCore.setup_mz_exits) draws that step's result screen; Go Back or Escape (result -1) leaves
 *     the page until the next MenuZ; the tribe page's "Custom." (item 0) has no DOS result screen (D5d's name
 *     pages follow).  Every page is drawn by replaying the DOS screens before it from page 1 (the results so far),
 *     so a page after Go Back looks as DOS draws it on the way forward;
 *   - the view is shown (scene rows 21 and those of the Birth view ready, pdos_seq.c) from the hand-over until the
 *     core's play, dialog 151 (pdos_scn_init.h) or an unexpected order (C.11.6).
 *
 * The name pages (extension D5d; SCENES 9.4, 9.5, 10.4; draft B 11.2 "Text entry"; C.9, C.11.4): while the core's
 * RunTextInputDialog runs (PdosCore.text_active) at setup step 3 (the tribe name, only after "Custom.") or 4 (the
 * leader name), the view is the DOS name box over the screen DOS shows there: step 3 over the tribe page as the
 * DOS -1 left it (O5:049E -> O23:0173; D5cR: the bar where it was when the core's Custom. ended the page, row 0
 * when the DOS view did not show that page, e.g. Custom. chosen in the Windows profile); step 4 over the tribe's result screen (O5:0587, O5:0645 -> O23:00D6), whose
 * plural is the tribe name typed at step 3 on the "Custom." path (O23:0208: the typed text is the plural).  The box
 * (O23:00DB..0126, O23:017E..01C9): R:0000:0BFA(158, 88, 160, 32, 15), R:1D05:0A05(158, 88, 160, 32, 11), the
 * prompt (NAME_LEADER, NAME_TRIBE) through R:0182:005C at (166, 90) in colour 0; the field O23:0414(166, 104, max):
 * R:0000:0BFA(x, y, 7 max, 11, 15), R:1D05:0A05(x, y - 1, 8 max + 8, 13, 0), the port's background 15, and the
 * cells O23:06C1: from (x + 2, y + 2) each an 8 x 8 fill in colour 15 and its character through R:0182:002A in
 * colour 0, advancing by its G#4 width.  The field's text and caret are the core's EDIT control 450 (w16q_edit at
 * the probe and event steps, or the test query), folded per byte (pdos_fold, B 10.4); its capacity (B 11.2) is the
 * DOS max (13, 11; O23:0144, O23:01E7) or the EDIT limit when smaller, grown to the text's cells + 1 up to
 * PDOS_NAME_ROOM (the box's room), the cells then scrolled so the caret's cell is shown (a port choice: the core
 * accepts every character, prompt 5.10).  The cursor cell (the caret's cell, [68D0] / [68CE] at O23:073B..0756) is
 * recoloured 15 -> 11 over (x_c, y + 1, w_c, 10) while pdos_fx's blink is on (O23:04B9..0518; C.9: restarted at
 * each OBS_FOCUS / OBS_EDIT event of the EDIT, and at the page's first draw), checked at every sequencer step
 * (advance included), so the blink never depends on visibility.  After the core's text page returns the box stays
 * as it is (cursor off, as DOS leaves it) until the next page, dialog 151 or the core's MenuZ after Go Back.
 *
 * The core's drawing into its dialog 144 stays out of the DOS view: the shadow owner "setup" (draft B 7.5) claims
 * every window created from template 144 and handles its drawing and the copies into it (nothing drawn, nothing
 * unexplained); an owned shadow is never attached to page 0 (pdos_shadow.h).  This replaces B 7.3's scene-level
 * DROP macros: the core also draws into dialog 144 outside every probed function (the record).  Extension D5d: the
 * same owner claims the windows of template 151 (dialog 151, whose DOS view is pdos_scn_init's).  Extension D5f:
 * and the DOS view's picture windows: the intro movie's dialog 148 (created inside the GR_DialogOpen of call site
 * 11E0:003F, pdos_seq_movie_opening) and ShowHallOfFame's dialog 148 (pdos_scn_fame's); their drawing is handled
 * until the core's play (the Hall of Fame's also in play while its screen shows), then it is the engine's.
 *
 * Pure presentation: no emulation writes, no clock, no generator in this file (P0; pdos_rand is never called here;
 * dialog 151's border generator is pdos_scn_init's, reached through pdos_setup_sync).  The core's control texts
 * and its EDIT control are read with w16q_* (under CIV_OBSERVER, at the sequencer's probe and event steps only,
 * inside the observer's guard) or through injected queries (tests).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_SETUP_H
#define PDOS_SCN_SETUP_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_ui.h"

struct ObsEvent;
struct PdosCore;

/* ---- code immediates (C.5.5), each with its listing address ------------------------------------------------- */
#define PDOS_SETUP_X 0xA0            /* O5:004E, 0180, 03CC: mov ax, 0A0h (R:0238:0008's x) */
#define PDOS_SETUP_Y 0x23            /* O5:004A, 017C, 03C8: mov ax, 23h (odd: the frameless form) */
#define PDOS_SETUP_FONT 7            /* O5:0035: mov word ptr [bx+10h], 7 */
#define PDOS_SETUP_PORTRAIT_W 0x35   /* O5:00D8, 0202: 53 */
#define PDOS_SETUP_PORTRAIT_H 0x2F   /* O5:00D4, 01FE: 47 */
#define PDOS_SETUP_PORTRAIT_X 0x14   /* O5:00CC, 01F6: 20 (+ 2 k on the competition's result) */
#define PDOS_SETUP_PORTRAIT_Y 0x64   /* O5:00C8, 01ED: 100 (+ 3 k) */
#define PDOS_SETUP_RESTORE_X 0x96    /* O5:0106..0119, 039F..03B2: (150, 0, 160, 200) from page 1 */
#define PDOS_SETUP_MOUSE_X 0x87      /* O5:0074: cmp [DB3C], 87h; jge: a click left of x 135 picks a portrait */
#define PDOS_SETUP_NAME_X 0x2E       /* O5:0579: the plural's centre x 46 */
#define PDOS_SETUP_NAME_Y 0x5C       /* O5:0575: its y 92 */
#define PDOS_SETUP_NAME_COLOUR 15    /* O5:0587's colour (SCENES 9.3) */
#define PDOS_SETUP_RECORD 0x3A       /* TRIBE_RECORDS: 58 bytes a record */

/* extension D5d: the name pages (O23:00D6 leader, O23:0173 tribe; the field O23:0414, its cells O23:06C1) */
#define PDOS_NAME_BOX_X 0x9E         /* O23:00EB, O23:018E: R:0000:0BFA's and R:1D05:0A05's x 158 */
#define PDOS_NAME_BOX_Y 0x58         /* O23:00E7, O23:018A: y 88 */
#define PDOS_NAME_BOX_W 0xA0         /* O23:00E3, O23:0186: 160 */
#define PDOS_NAME_BOX_H 0x20         /* O23:00DF, O23:0182: 32 */
#define PDOS_NAME_BOX_COLOUR 15      /* O23:00DB, O23:017E: the fill's colour */
#define PDOS_NAME_OUTLINE 0x0B       /* O23:00FB, O23:019E: the outline's colour 11 */
#define PDOS_NAME_PROMPT_X 0xA6      /* O23:011E, O23:01C1: 166 */
#define PDOS_NAME_PROMPT_Y 0x5A      /* O23:011A, O23:01BD: 90 */
#define PDOS_NAME_FIELD_X 0xA6       /* O23:014C, O23:01EF: O23:0414's x 166 */
#define PDOS_NAME_FIELD_Y 0x68       /* O23:0148, O23:01EB: its y 104 */
#define PDOS_NAME_LEADER_MAX 0x0D    /* O23:0144: the leader name's max 13 */
#define PDOS_NAME_TRIBE_MAX 0x0B     /* O23:01E7: the tribe name's max 11 */
#define PDOS_NAME_FIELD_COLOUR 15    /* O23:041B: R:0000:0BFA(x, y, 7 max, 11, 15); the port's background (O23:0462) */
#define PDOS_NAME_CELL 8             /* O23:06DB: each cell's 8 x 8 fill */
#define PDOS_NAME_CURSOR_H 0x0A      /* O23:04C5: the cursor's recolour height 10 (at y + 1, O23:04B9..04BC) */
#define PDOS_NAME_CURSOR 0x0B        /* O23:04BD..04C1: colour 15 -> 11 (back at O23:04EA..04EE) */
#define PDOS_NAME_ROOM 17            /* port choice (D5d): the most cells whose outline (8 n + 8 wide at x 166) stays
                                        inside the box's outline (x 158..317) */
#define PDOS_NAME_TEXT 256           /* the core's EDIT text kept (W16qEdit.text) */

/* OPT-GFX-PC98-03: the PC-98's name pages (OVL07 08B8 leader, 0974 tribe; the field OVL23 020A, its cells 06D8;
 * docs/pc98-graphics-record.md 4.3), drawn on the PC-98 driver's machine instead of DOS's; DOS pixels unless PC-98
 * pixels are said.  The PC-98 rectangles' lines are one PC-98 pixel wide (pdos_p98_frame). */
#define PDOS_NAME98_BOX_X 0x6C       /* OVL07 08D6: FillRect's x D8h of PC-98 (216, 126, 284, 60): 108 */
#define PDOS_NAME98_BOX_Y 0x3F       /* 08D2: 7Eh: 63 */
#define PDOS_NAME98_BOX_W 0x8E       /* 08CE: 11Ch: 142 */
#define PDOS_NAME98_BOX_H 0x1E       /* 08CA: 3Ch: 30 */
#define PDOS_NAME98_BOX_COLOUR 13    /* 08C6: [C330], 0Dh since OVL07 0033 */
#define PDOS_NAME98_OUTLINE 12       /* 08E2..08F6: DrawRect 2243:09B8 over the same PC-98 rectangle in [9CF2], 0Ch (0039) */
#define PDOS_NAME98_PROMPT_X 0x71    /* 0906: DrawText's x E2h: 113 */
#define PDOS_NAME98_PROMPT_Y 0x41    /* 0902: 82h: 65 */
#define PDOS_NAME98_FIELD_X 0x71     /* 0934: OVL23 020A's x E2h: 113 */
#define PDOS_NAME98_FIELD_Y 0x4E     /* 0930: 9Ch: 78 */
#define PDOS_NAME98_MAX 0x0F         /* 092C, 09EC: both names' max 15 */
#define PDOS_NAME98_FIELD_COLOUR 13  /* OVL23 0217..022C: FillRect(x, y, 11h max, 16h, [C330]) in PC-98 pixels; the
                                        port's background (025D) and the cells' (07B6) */
#define PDOS_NAME98_FIELD_OUTLINE 12 /* OVL23 0234..0251: DrawRect(x, y - 2, 10h max + 10h, 1Ah, [9CF2]) in PC-98 pixels */
#define PDOS_NAME98_CURSOR 8         /* OVL23 02C5..0313: [C330] -> [7BE2] (8 since OVL07 003F) over (x_c - 1, y + 2, w_c,
                                        14h) in PC-98 pixels, then back */
#define PDOS_NAME98_ROOM 16          /* port choice: the most cells whose outline stays inside the box's (PC-98 x 216..500) */
#define PDOS_SETUP98_COPY_Y 100      /* OVL07 03D9..0400: with 7 civilizations ([BCE2] > 5) page 2's PC-98 (300, 200, 320, */
#define PDOS_SETUP98_COPY_H 80       /*   160) to (300, 230) after the tribe page's restore: DOS (150, 100, 160, 80) to */
#define PDOS_SETUP98_COPY_TO 115     /*   (150, 115) */

#define PDOS_SETUP_LINES 20          /* a page's lines: the header and 14 tribe rows (D5cR: no added row) */
#define PDOS_SETUP_TEXT 32           /* the core's control text kept (folded), NUL included */
#define PDOS_SETUP_GOBACK (-2)       /* D5c's added Go Back row's item; D5cR: no row maps to it */

/* the Go Back text of the Windows dialog template 144 (pdos_scene_tab.c; Choice B21); D5cR: kept, not drawn */
extern const char pdos_setup_goback_text[];
/* the core's "Custom." (claude/docs/platform.md: step 2's MenuZ text "Pick your tribe..._Custom."); D5cR: kept, not
 * drawn */
extern const char pdos_setup_custom_text[];

/* ---- B 11.5's interface ---------------------------------------------------------------------------------------- */
enum { PDOS_BOX_SETUP = 1 };
/* SCENES 9 preparation and the page of `step` (0..2) with the highlight on `row` (the sequencer calls it on pdos_mn
 * at the hand-over: step 0, row 0), from DOS static content and the results drawn so far (DOS's rows only, D5cR) */
void pdos_setup_page(PdosMach *m, int step, int row);
/* PDOS_BOX_SETUP: the setup page's box model while a page with its box is shown, else NULL */
const PdosMenuBox *pdos_ui_box(int id);

/* ---- the profile (pdos_profile.c) ----------------------------------------------------------------------------- */
/* the profile's reset (after pdos_shadow_reset): the view idle, no dialog-144 window known, the shadow owner
 * "setup" registered; extension D5d: dialog 151's view reset (pdos_init_reset) and the effect ordinals of pdos_fx
 * back to 0 (pdos_fx_reset: this is the profile's reset, pdos_profile.c dos_reset) */
void pdos_setup_reset(void);
/* every observer event, before pdos_shadow_on_event: the windows of template 144 and (D5d) 151 (OBS_DLG_CREATE),
 * forgotten at OBS_WND_CREATE (a recycled handle) and OBS_WND_DESTROY */
void pdos_setup_on_event(const struct ObsEvent *e);
/* 1 when hwnd is a window of template 144 or 151 */
int pdos_setup_is_dialog(uint16_t hwnd);

/* ---- the sequencer (pdos_seq.c) ------------------------------------------------------------------------------ */
/* step lines for the timeline log: op ("setup_page", "setup_row", "setup_result"; D5c's "setup_goback" none since
 * D5cR; D5d:
 * "setup_name", "setup_field" and pdos_scn_init's "init_text"), the DOS address, the argument (page: step * 256 +
 * row; row: the row; result: step * 256 + the DOS result; goback: the row; name: step * 256 + 1 after "Custom.";
 * field: the caret's cell; init_text: the border instance's ordinal), at t_us.  NULL: none.  Kept across resets. */
typedef void (*PdosSetupLogFn)(const char *op, const char *dos, int32_t arg, uint64_t t_us);
void pdos_setup_set_log(PdosSetupLogFn fn);
/* the hand-over R:01A8:087C (C.8.7, C.8.8): the view starts with the difficulty page when the core is at its Birth
 * or its setup (nothing otherwise) */
void pdos_setup_handover(const struct PdosCore *c, uint64_t t_us);
/* the view follows the core (above); core_point 1 at a probe or event step (the control texts may be read).
 * Extension D5d: first dialog 151's view (pdos_init_sync); while it is shown the setup view is idle */
void pdos_setup_sync(const struct PdosCore *c, uint64_t t_us, int core_point);
/* the view ends (C.11.6, a new Birth, the sequencer's reset): nothing is drawn; dialog 151's view ends too (D5d) */
void pdos_setup_abandon(void);
/* 1 while the view is shown: scene row 21 ready (and the Birth view's rows, so the page stays up until the core's
 * dialog 144 is open) */
int pdos_setup_shown(void);

/* extension D5d: page 1 holds DIFFS.PIC and the DAC its palette, as R:01A8:08A8 left them (dialog 151's portrait,
 * pdos_scn_init.c): loaded here when the setup view has not loaded them since the reset */
void pdos_setup_diffs(PdosMach *m);

/* ---- the adapters (pdos_adapt.c; C.12.7) ---------------------------------------------------------------------- */
enum { PDOS_SP_NONE = 0, PDOS_SP_PAGE, PDOS_SP_RESULT, PDOS_SP_TEXT };
int pdos_setup_phase(void);           /* PDOS_SP_*: NONE while the view is not shown; TEXT: a name page (D5d) */
int pdos_setup_step(void);            /* the page's (or result screen's) step 0..2; a name page's 3 or 4 */
/* the core's item of each row of the page's box: row -> item (D5cR: DOS's rows only, no PDOS_SETUP_GOBACK); *n rows
 * (the box's items); the core MenuZ's item count in *ncore (the tribe page's: its rows + 1, Custom.).  NULL when no
 * page is shown. */
const int8_t *pdos_setup_row_items(int *n, int *ncore);
/* the box's own row (T4, C.8.7, C.12.7; and before the core's MenuZ is ready): an item row only; 1 when moved.  The
 * core's selection rules once its setup MenuZ is ready at the page's step. */
int pdos_setup_view_row(int row, uint64_t t_us);
/* the Go Back control (id 102) of the core's setup MenuZ dialog, 0 unknown (D5cR: no adapter row clicks it) */
uint16_t pdos_setup_goback_wnd(void);

/* ---- tests ------------------------------------------------------------------------------------------------------ */
/* the core's controls of a MenuZ dialog: Go Back (102) and the first item (500), their texts as the windows hold
 * them; 1 when read */
typedef struct PdosSetupCtl {
    uint16_t goback;                  /* its window, 0 none */
    uint8_t goback_enabled;
    char goback_text[PDOS_SETUP_TEXT];
    char item0_text[PDOS_SETUP_TEXT]; /* radio 500's text, "" none */
} PdosSetupCtl;
typedef int (*PdosSetupQ)(uint16_t dlg, PdosSetupCtl *out);
void pdos_setup_set_query(PdosSetupQ q);  /* NULL: the default (w16q_wnd_first / _next / w16q_wnd) */
/* extension D5d: the core's EDIT control 450 as the name page reads it (w16q_edit's fields) */
typedef struct PdosSetupEdit {
    uint16_t caret;                   /* the selection's moving end (the DOS caret) */
    uint16_t limit;                   /* EM_LIMITTEXT's limit, 0 none */
    uint16_t len;
    char text[PDOS_NAME_TEXT];        /* NUL-terminated */
} PdosSetupEdit;
typedef int (*PdosSetupEditQ)(uint16_t edit, PdosSetupEdit *out);
void pdos_setup_set_edit_query(PdosSetupEditQ q);   /* NULL: the default (w16q_edit) */
/* the name page's field as drawn: its cells (n), the first cell shown, the caret's cell, the cursor's rectangle
 * (x, w; y is PDOS_NAME_FIELD_Y + 1) and whether it is recoloured; 0 when no name page is shown */
typedef struct PdosNameField {
    int16_t n, first, caret, cells;
    int16_t cur_x, cur_w;
    uint8_t cur_on;
} PdosNameField;
int pdos_setup_name_field(PdosNameField *out);
uint32_t pdos_setup_text_diffs(void);     /* D5c's Go Back row redraws for a differing text; D5cR: always 0 */

#endif /* PDOS_SCN_SETUP_H */
