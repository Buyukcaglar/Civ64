/*
 * pdos_reskin.h - class R re-skins on the N canvas (extension D5b; design docs/verify/ext-d1-draft-B.md
 * 11.1..11.4, 6.1, 6.4 Choice B4).  An R element is a DOS menu box (the 4.4 model of pdos_ui.h: one
 * layout, drawing and row query for re-skins and for C-drawn boxes) drawn at DOS resolution into its own
 * surface, which is composed over page 0 of pdos_mn as an opaque N element at frame time (6.1, Choice B2).
 * It draws only: input reaches the core through area C's adapters, which read pdos_r_hit (11.4).
 *
 * D5b's elements (11.2):
 *   - the menu box of a core MenuZ 1220:0156 whose dialog is bound to a class R scene row (ShowTextDialog
 *     1220:00D2's dialogs 136 and 145, rows 14 and 22): the header lines from the MenuZ text's first
 *     segment (the part SplitMenuText 1220:0000 takes as the title), one row per RanDoMRadio item control
 *     (ids 500 + k: its text and enabled state), the highlighted row the core's selection g_menuSelection
 *     12B0:009C as MenuZ's key polls read it (pdos_seq_core()->mz_sel; deviation D5b-1: W16qBtn has no
 *     checked state).  No row for the dialog's Go Back (id 102) or Cancel (id 2) button: the user's rule of
 *     2026-10-16 (verify/BRIEF-d5.md "no added Go Back / Cancel rows", dos/OPEN.md P17) replaces D5b's extra
 *     last row; Escape passes to the core's MenuZ (I-menu/return-escape: DOS's -1, R:1D05:0200 -> 0392), the
 *     key form provisional per screen (a D6/D7 renderer checks the listing: where DOS's Escape on that screen
 *     does something else, Escape takes the DOS meaning and the core's button is Windows-only);
 *   - the message box: a shown `#MsgBox` read with w16q_msgbox (draft A 5.2) at its OBS_WND_SHOW and kept
 *     until its OBS_WND_DESTROY (Choice B4, 6.4: pdos_reskin_is_elem keeps it out of the windows over the
 *     N scene): the laid-out lines as header lines, one row per button except IDCANCEL (2; the same rule:
 *     Escape reaches the core's message box, provisional per screen as above; the "OK in an outline" form is
 *     not modelled, deviation D5b-2), the default button highlighted (none when it is the Cancel button) and
 *     then the focused one, no caption.
 * Placement (11.3, the N canvas at scale 1): a MenuZ box at its logical (x, y) arguments; a message box at
 * L(d) of its window's top-left from the N canvas's reference (the 512 x 320 device rectangle centred on
 * the desktop: page 0's coordinates, extension D5a S4); pdos_reskin_anchor overrides both.  The box is
 * clamped inside the 320 x 200 canvas, moved left or up, keeping y's parity (the model's framed or
 * frameless form, R:1D05:05E4).
 * Text (10.4): the core's text folded (pdos_fold) before it is measured, wrapped or drawn; a builder's
 * rows may carry the DOS program's static text raw (PROF 3.4).  Header lines are split at line feeds and
 * wrapped by R:1F4D:0088's rule at PDOS_R_WRAP columns (Choice D5b-3); extension D6fSc: the MenuZ boxes and the
 * message boxes take DOS's line rule and, for the named boxes, DOS's own text (pdos_r_spec_dos_lines, below).
 * Font (10.1): DOS font 1 (Choice D5b-4: the play font) unless a builder sets another.
 * Pure C over portable state: the w16 reads (the control tree, the MenuZ arguments, the message box) are
 * under CIV_OBSERVER only; tests drive the builder (pdos_r_set) and pdos_r_spec_msgbox directly.
 *
 * Extension D6f (design ext-d1-draft-B.md 11.2 menu bar and drop-downs, 11.3 the A canvas, 11.4 frame 2; BRIEF-d6
 * decision 1 and rulings 1, 2; ext-D4a C1):
 *   - the A canvas (11.3, Choice B16): while the frame presented is A (pdos_compose_kind) the generic boxes of the
 *     MenuZ dialogs 136 and 145 (rows 14, 22) and every `#MsgBox` are A elements at 2x anchored at their Windows
 *     window's top-left (device pixels), clamped inside the canvas, the windows above them excluded (6.2); framed
 *     (laid out at y 0: on A no page 0 lies under a box), textured as DOS draws in play (DGROUP:2F98 = 1 from
 *     R:01A8:0815 on New Game and Load, before any play state), on the play palette.  A box is on one canvas at a
 *     time with its own surface (C1); a change of the frame kind moves it at the next core present.  The other
 *     MenuZ dialogs bound to class R rows (17 production list, 18 unit stack, ...) stay on the N canvas: their
 *     scene-specific forms are D7's;
 *   - the drop-down menus (11.2, OPEN OB5, L19, L25): each popup of the w16 menu loop but the system menu (W7) is a
 *     DOS menu box in font 1 on the A canvas at 2x from the Windows popup's top-left, as large as its content
 *     (extension D6fS-a: Choice D6f-2's least size, the popup with its shadow, reversed; the popup is covered by the
 *     underlay instead, see the covers below); one row per Windows item
 *     (w16q_menu_item: separators as empty disabled rows, grayed rows in colour 3, checked rows with the DOS mark
 *     '^', R:1D05:0939..0951), the highlighted item as the box's highlight; the row text DOS's where the item pairs
 *     by role (ruling 2: GAME DGROUP:2BD4, its Options DGROUP:2C3E with the header "Options:", ADVISORS
 *     DGROUP:2DD6/2E32, WORLD DGROUP:2E5D/2EA5, CIVILOPEDIA DGROUP:2ED1/2F25: R:1C84:00C0..07C5), else the core's
 *     display text with its accelerator after a space in colour 15 (8Fh), as DOS's ORDERS rows show their keys
 *     (DGROUP:2CA9..2DA7; Choice D6f-3); ORDERS is built per square at run time (R:1C84:01D8, OPEN L25): unpaired;
 *   - the menu bar (11.2 P24, Choices B14, B15): the shown top-level window with a menu as an A element at scale 1
 *     over the bar rectangle: fill 0 (R:0238:0FEA), font 1, each title at its Windows title rectangle's left + 8
 *     (MENU_PAD) vertically centred: GAME, ORDERS, ADVISORS, WORLD, CIVILOPEDIA from DGROUP:1D6F..1D8E (raw, drawn
 *     in 15 as R:0238:1005..1075, the 87h switch giving the rest 7) for File, Orders, Advisors, World and
 *     Civilopedia; Edit, City and Help in capitals with the mnemonic letter in 15 and the rest in 7; the highlighted
 *     title (menu tracking) recoloured 0 -> 11 over its rectangle; clipped to the window's visible region.
 */
#ifndef PDOS_RESKIN_H
#define PDOS_RESKIN_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_compose.h"
#include "pdos_mach.h"
#include "pdos_ui.h"
#include "w16_obs.h"

struct ObsEvent;
struct ObsProbe;
struct HostEvent;

#define PDOS_R_BOXES 8               /* R elements at once (a box over a box; 14: elem_full beyond); extension D6f:
                                        4 boxes and the drop-downs of up to 3 popup levels and a spare */
#define PDOS_R_LINES 32              /* lines of one box: header lines, then rows */
#define PDOS_R_ROWS 31               /* rows: MenuZ's 24 items (SplitMenuText 1220:0085) and the extra row;
                                        extension D7f: the production menu's 30 entries and "more..." */
#define PDOS_R_LINE 96               /* bytes of one line with its NUL */
#define PDOS_R_WRAP 34               /* the columns a header line is wrapped at (Choice D5b-3) */
#define PDOS_R_FONT 1                /* the font of the generic re-skins (Choice D5b-4) */
#define PDOS_R_NOANCHOR (-32768)     /* pdos_reskin_anchor: no DOS position of a renderer's */

enum PdosRKind {
    PDOS_RK_MENU = 1,                /* a core MenuZ's box */
    PDOS_RK_MSGBOX,                  /* a #MsgBox */
    PDOS_RK_BUILT,                   /* a renderer's box (D5c..D7) */
    PDOS_RK_DROP                     /* extension D6f: a drop-down menu of the w16 menu loop (A canvas) */
};
/* extension D6f: private element ids, outside the window and menu handles (2000h..2FFEh, handles.h) */
#define PDOS_R_BAR_ID 0xFF01u        /* the menu bar */
#define PDOS_R_DROP_ID 0xFF10u       /* + the popup's level 1..7 */
#define PDOS_R_BAR_TITLES 12         /* titles of the bar model */
#define PDOS_R_MENU_SHADOW 2         /* w16's popup shadow (user_menutrack.c MT_SHADOW): covered by a drop-down */

/* A box's content in DOS terms: what pdos_r_set lays out and draws. */
typedef struct PdosRSpec {
    uint16_t id;                     /* the element's key: its window (the MenuZ dialog, the #MsgBox) */
    uint8_t kind;                    /* PdosRKind */
    uint8_t font;                    /* the DOS font of every line, 1..9 */
    int16_t x, y;                    /* the DOS position (11.3) before the clamp */
    int16_t nhdr, nrows;             /* the header lines, then the rows (nhdr + nrows <= PDOS_R_LINES) */
    uint8_t line[PDOS_R_LINES][PDOS_R_LINE];   /* DOS bytes: the header lines, then each row as ' ' + text */
    uint16_t ctl[PDOS_R_ROWS];       /* the w16 child behind each row, 0 none */
    W16Rect ctl_rect[PDOS_R_ROWS];   /* its window rectangle, screen coordinates */
    int16_t item[PDOS_R_ROWS];       /* the core's item index of each row (MenuZ item k), -1 none */
    uint32_t disabled;               /* bits by row: drawn in colour 3; a hit keeps the previous row */
    int8_t sel;                      /* the highlighted row, -1 none */
    /* extension D6f */
    uint32_t marks;                  /* bits by row: the DOS check mark '^' (R:1D05:0939..0951; rows 0..15);
                                        extension D6fS-a: the least size min_w x min_h (Choice D6f-2) removed */
    /* extension D6fS-b */
    uint16_t cmd[PDOS_R_ROWS];       /* a drop-down row's Windows command (pdos_menu.h: PDOS_M_GAP none, PDOS_M_POPUP |
                                        c a popup item; | PDOS_R_CMD_GRAYED: its Windows item is grayed), 0 for the
                                        other boxes */
    /* extension D7k */
    uint8_t h8;                      /* DGROUP:3936 not FFFFh: 8-pixel lines (R:1D05:00A8..00AF; the PdosMenuBox h8) */
    uint8_t at_place;                /* laid out at (x, y) itself with DOS's line clamp (R:1D05:057D..059A), not moved
                                        inside the canvas (the leader message at DOS's (36, 139)) */
    uint8_t help;                    /* extension D7f: DGROUP:2FA0, the help line (PdosMenuBox.help) */
    /* extension D7g */
    uint8_t header;                  /* PdosMenuBox.header: DGROUP:2F9E + 1, 0 none (the header variant) */
    /* extension D7g3 */
    int16_t fix_w;                   /* on the A canvas: the box's width in DOS pixels (its lines wrapped by
                                        R:1F4D:0088's rule to fit it), 0: its content's (the recommendation at the
                                        Status window) */
} PdosRSpec;
#define PDOS_R_CMD_GRAYED 0x4000u    /* extension D6fS-b: PdosRSpec.cmd of a row whose Windows item the core grays (the
                                        row does nothing when chosen) */

/* extension D6f: an element's place on the A canvas (B 11.3): the anchor, the canvas and the windows above */
typedef struct PdosRPlace {
    int32_t x, y;                    /* the Windows window's top-left (device = A canvas pixels) */
    int32_t cw, ch;                  /* the A canvas (the core frame) */
    int nexcl;                       /* the windows above the box's window (6.2): not covered */
    PresentRect excl[PDOS_EXCL_MAX];
    PresentRect win;                 /* the box's Windows window (A canvas pixels; the diagnostics); extension
                                        D6fS-a: no longer a least size (Choice D6f-6 reversed: the covers hide it) */
    uint8_t centre;                  /* extension D7g2: 1: the box's centre at (cx, cy) (pdos_r_place_xy) */
    int32_t cx, cy;                  /* extension D7g2: its Windows window's centre (A canvas pixels) */
    uint8_t bottom;                  /* extension D7g3: 1: y is the box's bottom edge (x its left), not centred */
} PdosRPlace;
/* extension D7g2 (the user's direction of 2026-10-18 about 10:57 UTC, the orchestrator's ruling of 10:58 and 11:10):
 * every DOS box on the A canvas stands where the Windows game shows its window: the box's centre at its Windows
 * window's centre (PdosRPlace.centre; the canvas's centre when the window is centred, as the core's dialogs are),
 * then inside the canvas (11.3's clamp).  This replaces D6fSd's DOS places on A (the DOS map view's origin at the map
 * window's client origin, 2x) and D7g's header offset (-42, -8); the N canvases keep DOS's places, the menu bar's
 * drop-downs stay under the bar.  One exception: the recommendation (PDOS_R_PAIR_ADVICE), which stays on the screen
 * with the centred research choice in DOS's flow (D7g); extension D7g3 (the user's direction of 2026-10-18 about
 * 23:20 UTC): its left and bottom sides on the Status window's (its window rectangle; in windowless play the client
 * the canvas shows, pdos_reskin_set_windowless), its width the Status window's (PdosRSpec.fix_w, even A pixels: the DOS width at 2x), followed
 * as that rectangle changes (moved, zoomed, full screen, windowless play), held or not.  pdos_r_place_xy: the
 * top-left (*ax, *ay) of a w2 x h2 element at pl */
void pdos_r_place_xy(const PdosRPlace *pl, int32_t w2, int32_t h2, int32_t *ax, int32_t *ay);

/* extension D6f: the menu bar's model (B 11.2 P24); extension D6fS-b: the DOS bar is drawn at 2x over the Windows bar
 * rectangle (pdos_menu_bar_draw), the Windows titles are kept for the item map (the DOS menu of each) */
typedef struct PdosRBar {
    W16Rect bar;                     /* the bar rectangle (screen = A canvas) */
    int16_t n;                       /* Windows titles */
    struct {
        W16Rect r;                   /* the title rectangle */
        int8_t menu;                 /* its popup's DOS menu (pdos_menu_of; PDOS_M_GAME .. PDOS_M_PEDIA), -1 none */
    } t[PDOS_R_BAR_TITLES];
} PdosRBar;

/* ---- the builder (B 11.1; D5c, D5e and the tests use it for their own boxes) ------------------------- */
void pdos_r_spec_init(PdosRSpec *s, uint16_t id, int kind, int16_t x, int16_t y);
/* header text (n bytes; NUL ends it earlier): folded when `fold` (the core's text), else raw DOS bytes;
 * split at line feeds ('\r' dropped), each line wrapped at PDOS_R_WRAP columns (R:1F4D:0088's rule: before
 * a word that would pass columns x 8 pixels in the box's font), its leading spaces and '_' dropped (a line
 * starting so would be an item, R:1D05:04EF).  Headers precede every row.  Returns the lines added. */
int pdos_r_spec_header(PdosRSpec *s, const uint8_t *text, size_t n, int fold);
/* one row: ' ' + the text (folded when `fold`; '&' marks removed, "&&" kept as '&'), its control, its
 * rectangle (NULL: none), the core's item index (-1: none), disabled.  Returns the row, -1 when full. */
int pdos_r_spec_row(PdosRSpec *s, const uint8_t *text, size_t n, int fold, uint16_t ctl, const W16Rect *r,
                    int item, int disabled);
#if CIV_OBSERVER
/* the message box's spec (B 11.2): mb's lines as headers (the core's text: folded and wrapped), one row
 * per button (its label, its window, btn_rect[k] when not NULL), the default button highlighted, at (x, y);
 * extension D6fSc: the lines' Windows breaks (w16's 400-pixel wrap and the text's own, placed for Windows's width)
 * re-flowed: the lines join into paragraphs, an empty line or a line starting with a space keeping its break, and the
 * paragraphs take the line rule (pdos_r_spec_dos_lines) */
void pdos_r_spec_msgbox(PdosRSpec *s, const W16qMsgBox *mb, const W16Rect *btn_rect, int16_t x, int16_t y);
#endif

/* ---- the elements (6.1, 11.3) ------------------------------------------------------------------------ */
/* Lays the box out in s's font (pdos_menubox_layout; the bar colours of a frameless box read the composed
 * page 0 under it, pdos_compose_n_read), clamps it inside the canvas, draws it into its own surface over
 * that composed copy (pdos_menubox_draw), highlights s->sel (pdos_menubox_select) and sets it as an opaque
 * N element.  The same id replaces the element in its z place: when only sel changed the highlight moves
 * by the model's recolouring on the drawn box (R:1D05:0238, the DOS order: OPEN L28's 3 -> 22 effect of a
 * highlight leaving a disabled row shows as DOS shows it).  0, or -1 (no box free, no memory, the element
 * refused: nothing is shown). */
int pdos_r_set(const PdosRSpec *s);
/* the highlight alone moved to `row` (-1: none), a view action (area C's drag highlight, C.12.5): 1, or 0
 * for no element with that id */
int pdos_r_select(uint16_t id, int row);
void pdos_r_remove(uint16_t id);
int pdos_r_count(void);
/* the element's last layout (B's 4.4 record, canvas coordinates) and spec; NULL when no element has id */
const PdosMenuBox *pdos_r_box(uint16_t id);
const PdosRSpec *pdos_r_spec(uint16_t id);
const PdosSurf *pdos_r_surface(uint16_t id, int32_t *x, int32_t *y);   /* the element's surface and place */
/* the topmost element: its id (0: none) and kind */
uint16_t pdos_r_top(int *kind);
/* ---- extension D6f: the A canvas (B 11.3, Choice B16) ---- */
/* pdos_r_set with the element's canvas: pl NULL keeps an existing element's canvas (a new one: N), else the A canvas
 * at 2x placed by pl: framed (laid out at y 0), textured (DGROUP:2F98 = 1, R:01A8:0815), the play palette; the anchor
 * clamped inside pl's canvas (moved left or up), pl's rectangles excluded.  0, or -1 as pdos_r_set */
int pdos_r_set_at(const PdosRSpec *s, const PdosRPlace *pl);
/* moves an existing element to the A canvas at pl, or back to the N canvas (pl NULL): 0, or -1 (no such element,
 * or the element refused) */
int pdos_r_place(uint16_t id, const PdosRPlace *pl);
int pdos_r_canvas(uint16_t id);      /* PDOS_CV_N, PDOS_CV_A, or 0 for no such element */
/* the topmost element on a canvas: its id (0: none) and kind */
uint16_t pdos_r_top_on(int canvas, int *kind);
/* extension D7f: the A place of a box replacing window hwnd while the frame presented is A (11.3: its window's
 * top-left, the canvas, the shown top-level windows above it; extension D7g2: centred on that window,
 * PdosRPlace.centre); 0 for the N canvas (pdos_rdlg.c's elements, the notes too; defined under CIV_OBSERVER only) */
int pdos_reskin_a_place(uint16_t hwnd, PdosRPlace *pl);
/* extension D7g2: on the N canvas a MenuZ box of a ShowTextDialog call with DOS's x, y and no renderer's anchor stands
 * at DOS's (x, y) (before, MenuZ's own (0, 0)): the city screen's sale question at (128, 80) as R:0D12:5834's box. */
/* extension D6fS-b: D6f's 1x bar model drawing, its Windows-only title form, the title of a popup and ruling 2's
 * paired texts are replaced by the DOS menus (pdos_menu.h) */
/* ---- end of extension D6f ---- */

/* ---- hit geometry for area C (11.4) -------------------------------------------------------------------- */
typedef struct PdosRHit {
    uint16_t hwnd;                   /* the R element's window */
    int16_t row;                     /* the box's row from pdos_menubox_row (4.4), -1 = none (frame, header) */
    uint8_t disabled;                /* the row is disabled (DOS keeps the previous row) */
    uint16_t ctl;                    /* the w16 child for that row (radio, button), 0 none */
    int16_t item;                    /* the core's item index, -1 = none */
    W16Rect ctl_rect;                /* the child's rectangle in screen coordinates */
} PdosRHit;
/* frame_kind is HostEvent.frame: 1 (N points, canvas coordinates) for the N canvas's elements; 2 (A points,
 * virtual-screen pixels; extension D6f) for the A canvas's, mapped back to the element's DOS resolution by its
 * place and scale 2 (11.4), a point in an excluded rectangle (a window above) on no element.  Pure: it reads the
 * last layouts, never w16.  1 on an R element (topmost first). */
int pdos_r_hit(int frame_kind, int32_t x, int32_t y, PdosRHit *out);

/* ---- the profile's calls (B 2.1: on_event step 4; the probes with the scene renderers) ----------------- */
void pdos_reskin_reset(void);        /* every element removed and freed, anchors and MenuZ calls forgotten */
void pdos_reskin_on_event(const struct ObsEvent *e);
void pdos_reskin_on_probe(const struct ObsProbe *p);
/* 6.4 Choice B4: 1 when the window is shown as an R element (the profile's windows over the N scene leave
 * it out) */
int pdos_reskin_is_elem(uint16_t hwnd);
/* 11.3: a scene renderer's DOS position for the window's box (PDOS_R_NOANCHOR clears it); taken at the
 * box's next build, forgotten at the window's destruction */
void pdos_reskin_anchor(uint16_t hwnd, int16_t x, int16_t y);
/* extension D7i: the MenuZ call returning to `ra` (0: none) shows its items only: the core's header lines go (the quiz,
 * AskCivilizationQuizQuestion: DOS draws the question as screen text, O16:016B..0185, and its answers box has no title
 * line, O16:0442); each item through row(core text, its bytes, out, cap): its DOS bytes and their count, 0 to keep
 * the core's text (row NULL: the core's).  The call's box is the re-skinned box of the dialog it runs in (the quiz's
 * own dialog 149, of an N row: no class R row binds it), placed by that dialog's anchor, without a header picture */
void pdos_reskin_rows_only(uint32_t ra, size_t (*row)(const char *core, size_t n, uint8_t *out, size_t cap));
/* area C (C.12.5): the topmost element of the N canvas when it is a core MenuZ's box: its layout and window; NULL
 * else (extension D6f: the N canvas's only; pdos_reskin_menu_on for the A canvas) */
const PdosMenuBox *pdos_reskin_menu(uint16_t *hwnd);
const PdosMenuBox *pdos_reskin_menu_on(int canvas, uint16_t *hwnd);
/* the drag highlight on that box (a view action, C.12.5): 1, or 0 for no such box (extension D6f: a re-skinned
 * message box's too) */
int pdos_reskin_view_row(uint16_t hwnd, int row);

/* ---- extension D6f: the profile's and area C's calls for the A canvas ------------------------------------- */
/* every core present (B 2.1, on_core_present): the bar, the boxes' canvas and place (a box moves between the
 * canvases when the frame kind changes) */
void pdos_reskin_present(void);
/* extension D7g3: windowless play shows its canvas now (pdos_profile.c, present_windowless_showing): the recommendation
 * then stands on the Status window's client, the part the canvas shows (pdos_r_place_xy) */
void pdos_reskin_set_windowless(int shown);
int pdos_reskin_drops(void);         /* the drop-downs shown (the w16 menu loop's DOS popups) */
int pdos_reskin_bar_shown(uint16_t *hwnd);   /* 1 with the bar's window while the bar element is set */
/* I-menubar (C.12.8; extension D6fS-b: the orchestrator's rulings M2 and H2): an A mouse event (type PDOS_R_MM_*,
 * held: the left button is down) as the w16 menu loop is to get it, and the DOS highlight it moves.
 *   On a drop-down: only the deepest is the DOS box in its loop (DOS has one box at a time: a press or release on a
 *   lower one is outside the box); on the deepest, a press and a move with the button held put the highlight on
 *   the row under the point (a disabled row keeps the last one, the header and the frame none; R:1D05:016A..01C8),
 *   and are given to the loop at the Windows popup's top-left (2: on no item, so the loop selects nothing); a release
 *   on an enabled row with a command goes to the centre of its Windows item (1: the loop chooses it; for an Options
 *   row also *reopen the command, whose popup the adapter opens again), on a row without a command (a blank row,
 *   View Replay) to a corner off the menus (3: the loop ends, as DOS's choice of that row does nothing), elsewhere to
 *   the popup's top-left (2).  A point of a lower drop-down: press and release 3, a move 2.
 *   On the bar (the DOS zones, pdos_menu_zone; out of the menu loop a press only): a press, a release and a held move
 *   go to the centre of the zone's Windows title (1); a move without a button to a corner off the menus (2: the loop
 *   does nothing, no title opens under a hover, H2); the ORDERS zone without an active unit (pdos_reskin_bar_zone
 *   -2) and a zone without a Windows title to a corner off the menus (a press or a release 3, a move 2).
 *   On a hidden popup outside every drop-down: a corner off the menus (a press or a release 3, a move 2; extension
 *   D6fS-a).  Elsewhere 0 (the point unchanged).  A press or a held move anywhere off the deepest drop-down takes
 *   its highlight off (DOS: the pointer outside the box). */
enum { PDOS_R_MM_MOVE = 0, PDOS_R_MM_PRESS, PDOS_R_MM_RELEASE };
int pdos_reskin_menu_mouse(int type, int held, int32_t x, int32_t y, int16_t *mx, int16_t *my, int *reopen);
/* extension D6fS-b: the DOS menu zone under an A point on the bar: PDOS_M_GAME .. PDOS_M_PEDIA, -2 for ORDERS without
 * an active unit (R:1C84:01E0..01F0: no box), -1 off the bar (or no bar) */
int pdos_reskin_bar_zone(int32_t x, int32_t y);
/* extension D6fS-b: 1 when the ORDERS menu has a box (an active unit: the core's blink of a unit below 80h and its
 * Orders menu not grayed; R:1C84:01E0..01F0), else 0 (Alt+O and the ORDERS zone do nothing) */
int pdos_reskin_orders_box(void);
/* extension D6fS-b: Return or Space on the deepest drop-down (R:1D05:01EB..0208, 0337): PDOS_R_MC_ITEM with the centre
 * of the highlighted row's Windows item (and *reopen as above), PDOS_R_MC_END when the menu ends without a command (no
 * row highlighted: -1; a row without a command or whose command the Windows popup lacks), PDOS_R_MC_NONE for nothing
 * (a disabled row: R:1D05:0377; a row whose Windows item is grayed) */
enum { PDOS_R_MC_NONE = 0, PDOS_R_MC_ITEM, PDOS_R_MC_END };
int pdos_reskin_menu_choice(int16_t *x, int16_t *y, int *reopen);
/* extension D6fS-b: the deepest drop-down (its id PDOS_R_DROP_ID + level; 0 none) and its layout */
const PdosMenuBox *pdos_reskin_drop_top(uint16_t *id);
/* extension D6fS-b (ruling 4): the adapter has queued the keys that open the Options popup again after a toggle (*reopen
 * of pdos_reskin_menu_mouse or pdos_reskin_menu_choice): the drop-downs and their highlights are kept until it is
 * open again (the DOS Options loop R:1C84:013B..0199 draws its box again with the row chosen, [2F9A]), or a window
 * shows, or 1 s of virtual time passes */
void pdos_reskin_reopen_hold(void);
/* the control of row `row` of the element `box` (a message box's button), 0 none */
uint16_t pdos_reskin_row_ctl(uint16_t box, int row);
/* the Help button (id 102) of a MenuZ box of dialog 145 (row 22), enabled and shown: its window, else 0 */
uint16_t pdos_reskin_help_wnd(uint16_t box);
/* I-play's menu paths (C.12.8): the mnemonic letters ('a'..'z') that reach command `cmd` (>= 100) from the menu
 * bar of the shown top-level window with a menu, or open its bar menu of title group `cmd` (1..9: the hundreds of
 * its first command): the title's letter first, then each popup item's on the way and the command's own.  The
 * count (at most max), 0 when there is no such path, a letter is not the only one of its menu (the w16 menu loop
 * would only select), or the command is grayed */
int pdos_reskin_menu_path(int cmd, uint8_t *letters, int max);
/* the bar's last model and element (tests) */
const PdosRBar *pdos_reskin_bar(int32_t *x, int32_t *y, const PdosSurf **s);
/* the harness's calibration line (present.c's presentation-diag): "preskin" and name/value pairs of the bar's,
 * the last drop-down's and the last A message box's places (extension D7g: and the recommendation's flow counters
 * adv_shown, adv_posted, adv_held, adv_ended, -1 without the observer); a static buffer */
const char *pdos_reskin_diag(void);
/* extension D6fSd: the second line, "preskin2" with the last generic A box's id and its D6fSd places: abox_src (the
 * 31-bit FNV-1a hash of the section name it shows, 0 none), abox_dos (1 at DOS's place), abox_dx, abox_dy (DOS's x, y),
 * abox_mcx, abox_mcy (the map window's client origin they were mapped from), abox_cw, abox_ch (the canvas the clamp
 * keeps it inside), then the last MenuZ box built on either
 * canvas: mz_id (its dialog), mz_pair (PDOS_R_PAIR_*), mz_src (its section's hash, 0 none); then the MenuZ calls ended
 * with a box showing a noted section: mz_sect (paired by it), mz_fall (not paired), mz_miss (the paired texts' bytes
 * their fonts do not draw), mz_s0..mz_s9 (the first ten paired calls' section hashes, in order, 0 unused), mz_f0..mz_f3
 * (the first four unpaired calls'); extension D7g2: nbox_id, nbox_x, nbox_y, nbox_dos, nbox_anchor (the last generic
 * MenuZ box built on the N canvas: its dialog, its box's x, y, its call's DOS place flag, 1 when a renderer's anchor
 * placed it), nbox_n (the boxes the N place rule placed), held_ax, held_ay, held_w, held_h (the held recommendation's
 * A element); extension D7g3: st_l, st_t, st_r, st_b (the Status rectangle the recommendation last stood on, A
 * pixels; 0 none), st_moves (its re-placings after that rectangle changed); a static buffer */
const char *pdos_reskin_diag2(void);
/* the zoom layer's z order (the orchestrator's direction of 2026-10-16): the A canvas rectangles of the shown re-skins
 * (the MenuZ and message boxes, the drop-downs, the menu bar), which the map layer leaves to the A frame
 * (pmap_dos_cover).  The count, at most max */
int pdos_reskin_a_rects(PresentRect *out, int max);
/* extension WL2: the same rectangles with drop[i] 1 for a drop-down of the menu bar (windowless play keeps them with the
 * bar), else 0 */
int pdos_reskin_a_rects_drop(PresentRect *out, uint8_t *drop, int max);
/* O1 (the orchestrator's direction of 2026-10-16): Escape on a re-skinned MenuZ box.  The kind of the box's caller
 * (ShowTextDialog's call site): PDOS_R_ESC_RATE for the tax and luxuries rate menus (the core keeps the rates when the
 * row selected at the opening, the current rate, is chosen: 11F0:3CDA and 11F0:3E15 set it; DOS's -1 changes nothing,
 * R:0403:3696, R:0403:378A), PDOS_R_ESC_NOT1 for the revolution question, the quit question (command 115's,
 * 1048:0278) and the key 0x171's question (Retire's, 11F0:401A): only item 1 acts, in the core and in DOS (R:0403:3567,
 * R:0403:38DA); PDOS_R_ESC_NONE for every other box (no equivalence proven: Escape passes) */
enum { PDOS_R_ESC_NONE = 0, PDOS_R_ESC_RATE, PDOS_R_ESC_NOT1, PDOS_R_ESC_FIRST };
/* the pure rule: the core item Escape chooses for a box of that kind whose MenuZ selected open_sel when it opened (its
 * first key poll): RATE that row (-1 when unknown), NOT1 that row unless it is item 1 or unknown, then item 0; -1 for
 * NONE.  Extension D7g: FIRST, the research choice (ShowTextDialog's call 1170:29EC): item 0, the first advance listed
 * (DOS's -1 becomes 0, R:0ADE:1C8A..1C90, then the advance of row 0) */
int pdos_r_escape_item(int kind, int open_sel);
/* the item for the MenuZ box of dialog window dlg (its innermost call, bound at its first key poll), -1 none */
int pdos_reskin_escape_item(uint16_t dlg);
/* ---- end of extension D6f ---- */

/* ---- extension D6fS-a (docs/ext-D6fS-a-record.md; the user's revision item 6 and report of 2026-10-17): the covers ----
 * Every Windows popup or window that a DOS box replaces on the A canvas (a drop-down's popup, the window of a MenuZ box
 * of dialogs 136 and 145, a message box) is hidden from its appearance until the virtual screen under it has been
 * repainted after it went.  Its rectangle is covered by the underlay: the screen pixels that lay under it when it
 * appeared (a popup's saved pixels, w16q_menu_saved; a window's at its OBS_WND_SHOW, before its first drawing) as w16
 * indices, composed with the core's palette directly over the base, below every A element (the element
 * PDOS_R_COVER_ID, pdos_compose_elem_set_under), so the A consumers' DOS art (drawn there: their visible regions leave
 * the hidden windows out, pdos_reskin_hidden_wnds) and the DOS boxes show over it and no pixel of the Windows window
 * does.  A pixel already under an earlier cover keeps that cover's value.  A window hidden or destroyed, a popup
 * closed: its cover is closing and stays until a core present (pdos_reskin_present) finds no update region pending
 * over it (w16q_upd_pending), and while it is closing the A frame holds its rectangle (pdos_compose_hold): the DOS
 * picture of the moment it closed, the box gone, so the frames between show no stale Windows pixel (the user's report:
 * "DOS game popup windows ... display Windows counterparts while closing themselves") and no stage of the repainting
 * beneath.  The box itself goes at once (DOS closes its box at once); a MenuZ box of dialog 136 or 145 goes at the
 * first destruction of one of its item controls (ids 500..520), before its dialog is hidden, so no frame shows it
 * without its rows.  The DOS boxes and drop-downs are as large as their content (Choices D6f-2 and D6f-6 reversed). */
#define PDOS_R_COVER_ID 0xFF20u      /* the underlay's element (A canvas, below every element) */
#define PDOS_R_COVERS 12             /* covers at once: 7 popup levels, 4 boxes' windows and a spare */
/* the pure covers (tests drive them; the observer side calls them).  Open: popup 1 for a popup (key its level, hmenu
 * its menu), 0 for a window (key its handle); r its rectangle (clipped to the sw x sh screen); src the pixels lying
 * under it (rows `stride` bytes apart, src_rect their screen rectangle; NULL: index 0).  0, or -1 (empty, no memory,
 * PDOS_R_COVERS in use).  A new screen size drops every cover first.  Close: the open cover so keyed (hmenu 0: any)
 * becomes closing.  Release: every closing cover over which pending() (NULL: nothing pending) reports no repaint to
 * come goes; the count. */
int pdos_r_cover_open(int popup, uint16_t key, uint16_t hmenu, const W16Rect *r, const uint8_t *src, int32_t stride,
                      const W16Rect *src_rect, int32_t sw, int32_t sh);
void pdos_r_cover_close(int popup, uint16_t key, uint16_t hmenu);
int pdos_r_cover_release(int (*pending)(const W16Rect *r));
void pdos_r_cover_palette(const uint8_t *rgb768);   /* the core palette (8-bit RGB) the underlay is composed with */
/* the covers in use (closing 1: the closing ones only, 0: the open ones only, -1: all): their rectangles, the count */
int pdos_r_covers(PresentRect *out, int max, int closing);
/* a number that changes whenever the closing covers may have changed (the zoom layer's M_dos takes the map window's
 * pixels again: pmap_dos.c md_fill takes P_dos's under a closing cover, where the window is being repainted) */
uint32_t pdos_r_cover_gen(void);
/* the windows hidden now (the open window covers): the A consumers leave them out of their visible regions
 * (w16q_wnd_vis_skip); the count, at most max */
int pdos_reskin_hidden_wnds(uint16_t *out, int max);
/* 1 when popup level `level` (1..) of the running menu loop is hidden (its drop-down replaces it): the consumers keep
 * the other popups (the system menu) out of their elements themselves (their regions ignore every popup) */
int pdos_reskin_popup_hidden(int level);
/* the open popups that are not hidden (the system menu's): for each its three rectangles (the frame and the two shadow
 * strips, the overlays user_menutrack.c takes out of every window's visible region), the count, at most max (whole
 * popups only).  An A element whose region leaves the popups in (w16q_wnd_vis_skip) excludes these */
int pdos_reskin_popups_shown(PresentRect *excl, int max);
/* ---- end of extension D6fS-a ---- */

/* ---- extension D6fSc (docs/ext-D6fSc-record.md; the user's report of 2026-10-17 about 18:28 UTC): DOS's line breaks
 * and texts in the boxes ----
 * DOS breaks its box texts by hand: the menu box R:1D05:0475 makes one line of each line feed and wraps nothing; the
 * texts carry their breaks (DGROUP's strings their line feeds, the section files their '^', which R:1F4D:0000(80) turns
 * into line feeds at R:1F4D:044F).  The line rule (the shared function; unit D7g reuses it for the research choice):
 *   - a text holding a line feed or a '^' (DOS's forced break; R:1F4D:0000 turns the byte after '^' into the line feed:
 *     a space there is the joining space and goes) is hand-broken, DOS's own: its lines are kept as they are, a line
 *     wider than PDOS_R_WRAP x 8 pixels (D5b's limit, wider than any DOS box line) still wrapped;
 *   - any other text is the core's: a '\r' ("\r\n" too) ends a line (the core's forced break, as CompleteResearch's
 *     "\r   - ") and each line wraps by R:1F4D:0088's rule (before the word that would pass the width, at its space; a
 *     word longer than the line cut where it passes) at PDOS_R_DOS_WRAP x 8 pixels in the box's font: the width that
 *     reproduces DOS's hand breaks best (fitted to KING.TXT's and ERROR.TXT's box texts, recorded);
 *   - a line's leading spaces and '_' go (R:1D05:04EF would take the line for an item), its trailing spaces too; an
 *     empty line between two breaks stays a line; a break that ends the text adds none. */
#define PDOS_R_DOS_WRAP 25           /* the fitted columns (200 pixels) a line of the core's text wraps at */
/* The lines of text (n bytes; a NUL ends it earlier; DOS bytes) by the line rule in `font`, written NUL-terminated into
 * lines[0..max) (at most PDOS_R_LINE - 1 bytes each).  Returns the lines written. */
int pdos_r_dos_wrap(const uint8_t *text, size_t n, int font, uint8_t (*lines)[PDOS_R_LINE], int max);
/* Adds text as header lines of s by the line rule in s's font (folded first when `fold`: the core's text; its '\r'
 * and '\n' kept).  Headers precede every row.  Returns the lines added. */
int pdos_r_spec_dos_lines(PdosRSpec *s, const uint8_t *text, size_t n, int fold);

/* The named boxes whose ShowTextDialog caller the listings pair with the DOS game's own string (the brief's pairing;
 * the call sites as PDOS_R_ESC_*): the quit question of command 115 (1048:0278) and of key 0x171 (Retire, 11F0:401A)
 * with R:0403:38B6's (BOX_QUIT; DOS's GAME > QUIT, Retire and Alt+Q), the revolution question (11F0:3B85) with
 * R:0403:3547's KING.TXT section (BOX_REV_SECTION), the tax and luxuries rate menus (11F0:3CFC, 11F0:3E4A) with
 * R:0403:35CE's and 36B9's (BOX_RATES). */
enum { PDOS_R_PAIR_NONE = 0, PDOS_R_PAIR_QUIT, PDOS_R_PAIR_REV, PDOS_R_PAIR_TAX, PDOS_R_PAIR_LUX };
#define PDOS_R_PAIR_HDR 512          /* bytes of a paired header with its NUL (extension D6fSd: 192 -> 512 for the
                                        section texts) */
typedef struct PdosRPair {
    uint8_t hdr[PDOS_R_PAIR_HDR];    /* the header text: DOS's lines, each ended by a line feed (hand-broken) */
    uint32_t nhdr;
    int nrows;                       /* the rows: as many as the core's */
    uint8_t row[PDOS_R_ROWS][PDOS_R_LINE];   /* each row's text, NUL-terminated, without the item's leading space */
} PdosRPair;
/* DOS's text of a paired box for the core's nrows row texts (core_row[k], NUL-terminated), read through the store:
 * QUIT and REV DOS's header and rows (row k for the core's row k); TAX and LUX DOS's header and, for each core row,
 * R:0403:35FE..366D's (R:0403:36EA..3758's) row with the core row's two numbers (its first two runs of digits) in
 * DOS's two number slots.  1 with *out filled; 0 when unpaired: pair NONE, a DOS text missing, DOS's row count not the
 * core's, a core row without two numbers, a text too long (the box keeps the core's text). */
int pdos_r_pair_text(int pair, const char *const *core_row, int nrows, PdosRPair *out);
/* ---- end of extension D6fSc ---- */

/* ---- extension D7k (docs/ext-D7k-record.md; pdos_scn_leader.h): the leader audience's boxes ----
 * While the core's g_leaderMood is not -1 (DOS: DGROUP:3936 not FFFFh, the port font the leader font, O6:181E..16B4)
 * every MenuZ box is laid out in the leader font (8 + LEADER_FONT[tribe], 10 -> 3: pdos_leader_box_font) with 8-pixel
 * lines (R:1D05:00A8..00AF), its lines wrapped in that font.  The leader message (a MenuZ on the leader window while the
 * leader screen shows; dialog 142's row 19 is class N) is a box on the N canvas too: at DOS's (36, 139) (O6:251D ->
 * R:0238:0008(text, 24h, 8Bh): frameless at y 8Bh, R:1D05:00BF..00C6), laid out there with DOS's line clamp; it goes at
 * its MenuZ's return (O6:2572..259A puts page 1's strip back on page 0), the leader window staying for the next speech.
 * The message boxes keep font 1 (none is seen in an audience). */
#define PDOS_R_TMPL_LEADER 142u     /* the leader window's dialog template (its MzCall's) */
/* ---- end of extension D7k ---- */

/* ---- extension D6fSd (docs/ext-D6fSd-record.md; the brief verify/BRIEF-d6fsd.md): the DOS game's own section texts and
 * places for the remaining boxes ----
 * The section texts.  The core loads its texts by name: LoadTextResource 11D0:00E4 (prefix, name) clears g_messageText
 * 12D8:24FA and appends the TEXT resource prefix + "_" + name (AppendTextResource 11D0:0115; LoadKingText 11D0:01F7
 * calls it with "KNG"), and SubstituteTextTokens 11D0:022D replaces the five tokens ($US, $THEM, $BUCKS, $RPLC1,
 * $RPLC2, g_textSubstTokens 1420:42F6) by g_textSubstParams 13C8:0000 (char[5][32]).  The Windows resources pair with the
 * DOS section files by name (DOS-PROFILE 3.4, CORR finding 8): KNG_<name> with KING.TXT's *<name>, ERR_ with ERROR.TXT,
 * HLP_ with HELP.TXT, MAK_ with PRODUCE.TXT.  The probes LoadTextResource (entry: the prefix and the name) and
 * SubstituteTextTokens (exit: the core's text and its token values) note the last text loaded (PdosRSrc); a MenuZ box
 * whose text starts with that text (ShowTextDialog passes g_messageText or a copy) shows the DOS section of the same name
 * with R:1F4D:0471's tokens filled from the core's values (pdos_tokens), broken by R:1F4D:0000(80) as R:1F4D:044F does,
 * its header lines and '_' items as R:1D05:0475 takes them; what the core appends after the loaded text (D4's "Citizens
 * demand GRANARY.") follows on its own line, as DOS's strcat after R:1F4D:0000's line feed.  A section the DOS file
 * lacks, a DOS item count other than the core's or a text too long keeps D6fSc's fallback (the core's text by the line
 * rule).  The DOS places.  ShowTextDialog 1220:00D2 ignores its x and y; the core passes the DOS box's place there
 * (verified at the call sites the record lists).  On the A canvas a MenuZ box of a ShowTextDialog call with (x, y) other
 * than (0, 0), and the quit question with its pairing's (100, 80) (R:0403:38C6..38D2), stands at DOS's place: the DOS map
 * view's origin (80, 8) (R:1AEA:0008) at the map window's client origin, 2x (pdos_r_dos_place), then 11.3's clamp; the
 * other boxes keep Choice B16's anchor.  Extension D7g2: on the A canvas every box is centred on its Windows window
 * instead (PdosRPlace.centre; the user's direction of 2026-10-18 10:57); DOS's x, y stay the place on the N canvas. */
enum { PDOS_R_PAIR_SECTION = 5 };   /* the pairing of a box that shows a section text by its name */
#define PDOS_R_SRC_NAME 24           /* bytes of a section name with its NUL */
#define PDOS_R_SRC_TOKENS 5          /* the core's tokens ($US, $THEM, $BUCKS, $RPLC1, $RPLC2: R:1F4D:0471's five) */
#define PDOS_R_SRC_PAR 32            /* bytes of one token value (g_textSubstParams' char[32]) */
typedef struct PdosRSrc {
    uint8_t state;                   /* 0 none; 1 a text loaded (its name known); 2 its tokens substituted (the core's
                                        values known: the text can be paired) */
    int16_t file;                    /* the DOS section file (PDOS_F_KING_TXT, ...) of the prefix; -1 none pairs */
    char name[PDOS_R_SRC_NAME];      /* the section name (the resource's name after "<prefix>_") */
    char par[PDOS_R_SRC_TOKENS][PDOS_R_SRC_PAR];   /* the core's token values, NUL-terminated, Windows-1252 */
} PdosRSrc;
/* the DOS section file of a resource prefix ("KNG", "ERR", "HLP", "MAK"): its PDOS_F_*_TXT id, -1 for any other */
int pdos_r_src_file(const char *prefix);
/* LoadTextResource's entry: s notes the text (state 1, its file and name; a name too long or an unpaired prefix:
 * file -1) */
void pdos_r_src_load(PdosRSrc *s, const char *prefix, const char *name);
/* SubstituteTextTokens's exit after a load: the core's five token values par[k * 32 ..] (each NUL-terminated within its
 * 32 bytes; a value without a NUL is cut) and state 2; nothing when s holds no load (state 0) */
void pdos_r_src_tokens(PdosRSrc *s, const uint8_t par[PDOS_R_SRC_TOKENS * PDOS_R_SRC_PAR]);
/* The DOS text of s for a box with nrows rows (the core's item controls): the section read through the store, the tokens
 * filled from s's values (folded), R:1F4D:0000(80), then the core's suffix (nsuffix bytes, folded: what the core
 * appended after the loaded text) on its own line; split into header lines and items.  1 with *out filled; 0 when
 * unpaired (s not in state 2 or its file -1, no such section, a text too long, DOS's item count not nrows). */
int pdos_r_pair_section(const PdosRSrc *s, const uint8_t *suffix, size_t nsuffix, int nrows, PdosRPair *out);
/* extension D7g2: the DOS section of s as R:1F4D:01AD leaves it in DGROUP:BA06 (its records, each followed by one
 * space) with R:1F4D:0471's tokens filled from s's values (folded), NUL-terminated in out (cap bytes): R:1F4D:01AD's
 * record count, or -1 when unpaired (s not in state 2 or its file -1, no such section, a text too long; out empty) */
int pdos_r_section_text(const PdosRSrc *s, uint8_t *out, size_t cap);

#define PDOS_R_MAP_X 80              /* the DOS map view (80, 8, 240, 192) (R:1AEA:0008, SCENES-PLAY 0.1) */
#define PDOS_R_MAP_Y 8
#define PDOS_R_QUIT_X 100            /* the quit question's DOS place (R:0403:38C6..38D2) */
#define PDOS_R_QUIT_Y 80
/* the A canvas point of DOS screen point (dx, dy) in play: the DOS map view's origin at the map window's client origin
 * (mcx, mcy), scale 2 (before 11.3's clamp); extension D7g2: no longer the boxes' place (kept for the tests and the
 * diagnostics) */
void pdos_r_dos_place(int16_t dx, int16_t dy, int32_t mcx, int32_t mcy, int32_t *ax, int32_t *ay);
/* The leader messages (D7k's boxes, template 142) take the same section rule in the leader font.  The bytes of the
 * text (len bytes, or up to its NUL) that DOS font `font` does not draw (line feeds and carriage returns skipped): no
 * advance (G#4), or no ink in the glyph's own columns (the space excepted); 0 for every byte drawn */
int pdos_r_glyph_missing(const uint8_t *text, size_t len, int font);
/* ---- end of extension D6fSd ---- */

/* ---- extension D7g (docs/ext-D7g-record.md; the user's reports of 2026-10-17 about 15:37 and 15:41 and the
 * orchestrator's ruling of 15:46): the science advisor's boxes in the DOS flow ----
 * The research choice (ShowTextDialog's call 1170:29EC, dialog 145) and the recommendation before it (the call
 * 1170:286F, dialog 136, with g_adviceBoxFlag 1) are DOS's R:0ADE:1B3D..1C70 and R:0ADE:1A18..1B31 on the A canvas:
 *   - the research choice: DOS's text (SCIENCE_TEXTS: "Which discovery should our", the core's word for its wise men
 *     found in DOS's two, DOS's last two lines; the core's advances as rows, each by its DOS name), font 1, the
 *     Science Advisor header (DGROUP:2F9E = 6, R:0ADE:1C52; any MenuZ box of dialogs 136 and 145 takes the core's
 *     g_messagePicture as its header, the two numberings being shared, SCENES-PLAY 0.2), the help line when its
 *     dialog's Help button is enabled (DGROUP:2FA0 = 1, R:0ADE:1C5E), at DOS's place (80, 64) (R:0ADE:1C64..1C70; on
 *     the A canvas by D6fSd's rule from the call's x, y, the header frame 42 left of and 8 above it; extension D7g2:
 *     centred on its Windows window instead, the header frame included);
 *     Escape chooses the first advance (PDOS_R_ESC_FIRST);
 *   - the recommendation: DOS's text ("Science Advisor:" and DOS's breaks and words; the core's advance by its DOS
 *     name, the core's units and improvements), font 2 (R:0ADE:1B0C), no header (DOS's 2F9E is -1 there), at DOS's
 *     place (8, 168 - 8 n) for n names (R:0ADE:1B17..1B2C).  DOS draws it and goes on (DGROUP:DB38 = 1: R:1D05:013A
 *     returns at once), so while the DOS graphics are visible the presentation gives the core's box the dismissal a
 *     Windows player gives it, Return (pressed and released), once, at an input-taking sync once its MenuZ waits,
 *     and holds the box's picture (the held element PDOS_R_HELD_ID: not hit, no menu) until the next ShowTextDialog
 *     after it returns (the research choice), so one choice ends both.  The core gets only the Windows dismissal: no
 *     core change, no random draw, no time dependence. */
enum { PDOS_R_PAIR_SCIENCE = 16, PDOS_R_PAIR_ADVICE };   /* the research choice, the recommendation */
#define PDOS_R_HELD_ID 0xFF50u       /* the held recommendation's element (outside the handles, as PDOS_R_BAR_ID;
                                        extension D7g2: 0xFF30 -> 0xFF50, D7n's PDOS_APLAY_NUKE_ID is 0xFF30) */
#define PDOS_R_SCIENCE_X 80          /* R:0ADE:1C64..1C6B: the research choice at (50h, 40h) */
#define PDOS_R_SCIENCE_Y 64
#define PDOS_R_ADVICE_X 8            /* R:0ADE:1B17..1B27: the recommendation at (8, 0A8h - 8 n) */
#define PDOS_R_ADVICE_Y 168
#define PDOS_R_ADVICE_FONT 2         /* R:0ADE:1B0C: mov word ptr [bx + 10h], 2 */
/* DOS's research choice for the core's title (tn bytes) and its nrows advance rows: the header DOS's three lines
 * (the word the core's title holds: SCIENCE_TEXTS' "scientists" or "wise men"), each row the DOS name of the core's
 * advance (pdos_r_dos_advance).  1 with *out filled; 0 when unpaired (no DOS data, neither word, no row) */
int pdos_r_science_text(const char *title, size_t tn, const char *const *core_row, int nrows, PdosRPair *out);
/* DOS's recommendation for the core's text (n bytes: "I recommend we develop " + the advance + " so we can build:" +
 * "\r   - " + each name, or + "."): R:0ADE:1A18..1AFE's text with the advance's DOS name and the core's names, the
 * text after its last line feed dropped (R:1D05:0475 draws only the lines its line feeds end, 0569).  1 with out->hdr
 * and *nnames (the names: DOS's n of its place); 0 when unpaired (no DOS data, a core text of another form) */
int pdos_r_advice_text(const char *text, size_t n, PdosRPair *out, int *nnames);
/* extension D7g2: the city screen's sale question (ShowTextDialog 1030:628C, return address 1030:6291; DOS
 * R:0D12:57A5..5834): DOS's text, SALE_TEXTS' "...sell" line, then "your " + the building + " for " + the price + "$?"
 * and the rows No. and Yes. (DOS's row k the core's row k: 0 keeps the building, 1 sells it, R:0D12:5839), with the
 * core's building name (folded) and price (the core's text 1030:61F1..626E: DSTR 0520h + name + DSTR 053Ah + price
 * + DSTR 0540h); its place DOS's (128, 80), the call's x, y (pdos_reskin.h's N place rule) */
enum { PDOS_R_PAIR_SALE = 18 };
#define PDOS_R_SALE_RA 0x10306291u   /* ShowTextDialog's return address at 1030:628C */
/* DOS's sale question for the core's title (tn bytes: "Do you want to sell your " name " for " digits "$?...") and its
 * two rows.  1 with *out filled; 0 when unpaired (no DOS data, a title of another form, nrows not 2) */
int pdos_r_sale_text(const char *title, size_t tn, const char *const *core_row, int nrows, PdosRPair *out);
/* the DOS name of the core's advance name (folded DOS bytes, n bytes) from ADVANCE_NAMES: the equal name, else the
 * longest that the core's ends with after a space (the core's "The Monarchy" for DOS's "Monarchy"); NULL when none */
const uint8_t *pdos_r_dos_advance(const uint8_t *name, size_t n, size_t *dn);
/* the recommendation's flow (pure: the observer side feeds it, the tests drive it) */
enum { PDOS_R_ADV_IDLE = 0, PDOS_R_ADV_SHOWN, PDOS_R_ADV_POSTED, PDOS_R_ADV_HELD };
typedef struct PdosRAdvice {
    uint8_t state;                   /* PDOS_R_ADV_* */
    uint8_t armed;                   /* HELD: the recommendation's own ShowTextDialog has returned */
    uint16_t dlg;                    /* SHOWN, POSTED: the box's dialog */
    uint32_t shown, posted, held, ended;   /* counters since the reset */
} PdosRAdvice;
void pdos_r_advice_reset(PdosRAdvice *a);
/* the recommendation's box shown for dialog dlg (its MenuZ bound at its first key poll): SHOWN */
void pdos_r_advice_shown(PdosRAdvice *a, uint16_t dlg);
/* the dismissal at a sync: Return down and up into out when SHOWN, the DOS graphics visible, the core's MenuZ in its
 * input loop on dlg (ready, mz_dlg) and max >= 2: 2 (POSTED), else 0 */
int pdos_r_advice_post(PdosRAdvice *a, int visible, int ready, uint16_t mz_dlg, struct HostEvent *out, int max);
/* window hwnd hidden or destroyed: for the box's dialog 1 when its picture is held (the dismissal posted, or the DOS
 * graphics visible at the close), 0 when it goes (IDLE); 0 for another window */
int pdos_r_advice_closed(PdosRAdvice *a, uint16_t hwnd, int visible);
/* a ShowTextDialog returned: 1 when the held picture is to go now (the first return after the recommendation's own) */
int pdos_r_advice_std_exit(PdosRAdvice *a);
/* the observer side: the filter stage's pending release calls it after D4b4's (pdos_pend_release): the dismissal's
 * events (0 or 2) */
int pdos_reskin_advice_release(struct HostEvent *out, int max, uint64_t now_us);
/* 1 when the box of window hwnd is the recommendation's before its dismissal (area C's I-menu/advice) */
int pdos_reskin_advice_box(uint16_t hwnd);
/* the flow's state (tests, diagnostics) */
const PdosRAdvice *pdos_reskin_advice(void);
/* ---- end of extension D7g ---- */

/* unit MACB1 (wl.c, PwlScene.dos): the DOS bar's canvas pixel right of the map window's bar, in the play palette: 1,
 * or 0 without a DOS bar */
int pdos_reskin_bar_ext(int32_t fx, int32_t fy, uint32_t *xrgb);

#endif /* PDOS_RESKIN_H */
