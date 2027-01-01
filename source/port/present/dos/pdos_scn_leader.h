/*
 * pdos_scn_leader.h - the DOS leader screen (extension D7k; docs/verify/BRIEF-d7.md unit D7k, decisions 9 and 17;
 * docs/dos/SCENES-PLAY.md 7.9; DOS-PROFILE.md rows 19 and 100, P11, P12, T2..T5, F9, F10, F17, E15, E21, 1.7.2
 * I-menu).
 *
 * The leader renderer.  The DOS overlay O6 composes the throne room on page 1 and shows it (O6:1D2B, O6:21AC); this
 * module draws the same on the N canvas (pdos_mn) while the core runs its Windows leader screen:
 *   - the screen (RequestLeaderAudience 1160:20C0 -> LoadLeaderScreen 1160:2A38, DOS O6:16CD -> O6:1D2B): the court
 *     style s of GetCourtStyle 1160:3487 (0..2 government / 2, 3 Communism, 4..6 government / 2 + 4 with advance 14h;
 *     the DOS rule O6:1E53..1E8C, the same state: government / 2, '3' for government 3, 'm' with advance 14h) names
 *     GOVT<g><a|m>.PIC and BACK<g><a|m>.PIC/.PAL (P11); the portrait p = LEADER_PORTRAIT[tribe] (DGROUP:3938, tribe =
 *     the core's g_playerCivId[civ], DOS DGROUP:D7F4) names KING<p>.PIC/.PAL (P12; the VGA name, O6:1F2D);
 *     O6:21AC: BACK<g><a|m>.PIC on page 1, the attendant figures (GOVT (80v + 1, 101, 78 x 99), T4) of the slots
 *     s < (rank + 1) / 2 at (LEADER_SLOT_X[s], 34) with v = (s + civ) & 3, the body (KING (181, 67, 139 x 133), T2)
 *     at (90, 0), page 0 black, the palette pdos_recipe_king (BACK with KING's entries 64..143, E21) without a fade
 *     and page 1 to page 0 (G#20);
 *   - the idle animation O6:1B33 -> O6:2362 at the core's idle frames: each core DrawLeaderAnimationFrame 1160:2EE0
 *     (AnimateLeaderPortrait 1160:26EF from the box wait, every 10 ticks: the core's decisions) draws DOS's frame:
 *     the attendants' frame a (GOVT (161 + 29a, 25v + 1, 28 x 24), T5) of every slot when a is not -1 nor the last
 *     one drawn (DGROUP:67E8), placed by the throne-room table LEADER_ATTEND_X / LEADER_ATTEND_Y of the animation
 *     style (O6:2380..23AF: s 0..2 -> s, 3 -> 6, 4..6 -> s - 1), then the upper and lower expressions u, l (KING
 *     cells ((k mod 5) 60 + 1, (k div 5) 50 + 1 or + 21, 59 x 20 or 29), k the expression's cell with cells 8, 9,
 *     13 and 14 skipped, T3) at the place of LEADER_FACE_X / LEADER_FACE_Y (O6:2485..2512).  The frames are read at
 *     the core's CopyPortToWindow calls of DrawLeaderAnimationFrame (1160:305C, 317A, 3241) from its arguments (the
 *     copy's rectangle is the frame's local at bp - 16h: the arguments at bp + 6, 8, 0Ah);
 *   - the text strip O6:251D(text, 14h, 8Bh) -> R:0238:0008(text, 24h, 8Bh): the core's leader message (MenuZ 1220:0156
 *     on the leader window, ShowLeaderMessage 1160:328E's) is a re-skinned frameless box at (36, 139) (pdos_reskin,
 *     extension D7k: laid out there with DOS's line clamp, gone at its MenuZ's return as O6:2572..259A restores the
 *     strip), in the leader font with 8-pixel lines (R:1D05:00A8..00AF: DGROUP:3936 not FFFFh); every MenuZ box of the
 *     audience takes that font and line height (the port font DGROUP:67EC from O6:1833 to O6:16B4; the core's
 *     counterpart g_leaderMood 1358:000A not -1, the MenuZ line height 1220:01B5); the message boxes keep font 1;
 *   - the end O6:16AC: the leader window's destruction (CloseLeaderScreen 1160:2E03 -> GR_DialogClose): the rows not
 *     ready, the exit kind R:0238:1B44;
 *   - the pointer (R:01A8:0268 / 0250): hidden from LoadLeaderScreen's entry (O6:17D1) until the screen shows
 *     (O6:2332);
 *   - the leader window (dialog 142 of GR_DialogOpen's call 1160:2251) and the leader port's bitmap (g_leaderPort
 *     1378:0014 +1Ah, followed as GR_PortDataToBitmap replaces it) are claimed through the shadow owner "palace"
 *     (pdos_scn_palace.c: no owner of its own, PDOS_OWNER_MAX); every core drawing on them is absorbed;
 *   - pdos_prov's T2, T3 and T5 rules (PROF 2.3): the body and expression tiles cut from pictures 500..513 and the
 *     attendant frames cut from pictures 400..406 map to their KING and GOVT rectangles.
 * Not drawn here: the text-only screen (O6:1D49..1E29: DOS's path without the picture disk; the store has the
 * pictures), the conquered leader (D7n).
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * random number (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_LEADER_H
#define PDOS_SCN_LEADER_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosShadow;
struct PdosShadowRes;

#define PDOS_LEADER_EXPRESSIONS 14   /* g_leaderFaceTiles[14][2]; O6:1FB3..2036 (i 0..13) */
#define PDOS_LEADER_PORTRAITS 14     /* KING00..13; LEADER_FACE_X / _Y pairs */
#define PDOS_LEADER_TRIBES 16        /* LEADER_PORTRAIT, LEADER_FONT: by tribe id 0..15 */
#define PDOS_LEADER_STYLES 7         /* GetCourtStyle 0..6; the animation styles 0..6 (O6:2380..23AF) */
#define PDOS_LEADER_VARIANTS 4       /* the attendant variants (figures, (s + civ) & 3) */
#define PDOS_LEADER_FRAMES 3         /* the attendant frames of a variant (g_attendantFrameTiles[4][3]) */
#define PDOS_LEADER_SLOTS 4          /* LEADER_SLOT_X (DGROUP:3AFE) */
#define PDOS_LEADER_BOX_X 0x24       /* O6:254E..2554: R:0238:0008 at x 24h when the caller's is 14h */
#define PDOS_LEADER_BOX_Y 0x8B

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosLeaderQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    const PdosPic *(*pic)(int file);                           /* a DOS picture of the store, NULL none */
    uint16_t (*u16)(int table, uint32_t i);                    /* the registry's tables (pdos_table_u16 / u8) */
    uint8_t (*u8)(int table, uint32_t i);
} PdosLeaderQ;
void pdos_leader_set_query(const PdosLeaderQ *q);   /* NULL: the default; members left NULL keep theirs */

/* ---- the listing's rules (pure) ---------------------------------------------------------------------------------- */
/* the KING grid cell of expression i (O6:1FB3..1FBF: k += 2 before i 8 and 11): 0..7, 10..12, 15..17; -1 outside */
int pdos_leader_cell(int i);
/* G#2's rectangle (x, y, w, h) of expression i's upper (lower 0) or lower (1) half in KING<p>.PIC (O6:1FC3..2026:
 * ((k mod 5) 3Ch + 1, (k div 5) 32h + 1, 3Bh, 14h), lower at + 15h, height 1Dh); 0 for i outside 0..13 */
int pdos_leader_face_rect(int i, int lower, int16_t r[4]);
/* the body (O6:1F56..1F6A: G#2(1, B5h, 43h, 8Bh, 85h)), the figure of variant v (O6:1EA5..1EBD: (50h v + 1, 65h,
 * 4Eh, 63h)) and frame a of variant v (O6:20D1..20EF: (1Dh a + A1h, 19h v + 1, 1Ch, 18h)); 0 outside the ranges */
void pdos_leader_body_rect(int16_t r[4]);
int pdos_leader_figure_rect(int v, int16_t r[4]);
int pdos_leader_frame_rect(int v, int a, int16_t r[4]);
/* the court style's files (O6:1E43..1E8C, 2076..20B1, 21C2..21FD, 2275..2282): GOVT<g><a|m>.PIC, BACK<g><a|m>.PIC and
 * .PAL; 0 for s outside 0..6 */
int pdos_leader_court_files(int style, int *govt_pic, int *back_pic, int *back_pal);
/* KING<p>.PIC and .PAL (O6:1F08..1F2A, 2285..22A7); 0 for p outside 0..13.  On EGA the scene draws KINK00.PIC and
 * KINK03.PIC for p 0 and 3 instead (O6:1F2D..1F42, OPT-GFX-EGA-05) */
int pdos_leader_king_files(int p, int *king_pic, int *king_pal);
/* the animation style of court style s (O6:2380..23AF: (government / 2) mod 3, 6 for government 3, + 3 with advance
 * 14h): s for 0..2, 6 for 3, s - 1 for 4..6; -1 outside */
int pdos_leader_anim_style(int style);
/* the attendant slots of a civ of rank `rank` (O6:2244..2256: (rank + 1) / 2, C division), at most 4 */
int pdos_leader_slots(int rank);
/* the frame's places (O6:23D5..2451, O6:2485..24C2): the attendant frame of slot s (x at slot_x) in animation style
 * as, variant v; the expressions of portrait p (upper at y - 2, lower at y + 12h).  Pure: the table words are given */
void pdos_leader_attend_pos(int16_t slot_x, int v, uint16_t ax0, uint16_t ax1, uint16_t ay0, uint16_t ay1,
                            int16_t *x, int16_t *y);
void pdos_leader_face_pos(uint16_t fx0, uint16_t fx1, uint16_t fy0, uint16_t fy1, int16_t *x, int16_t *y);

/* ---- OPT-GFX-PC98-05: the PC-98's OVL08 (docs/pc98-graphics-record.md 4.12; pure) ----
 * On the PC-98 driver's machine (PdosMach.p98) the scene draws the PC-98 release's throne room from its own files, in
 * 640 x 400, in place of DOS's:
 *   - the court v by portrait (FAR 25D1:0010[p], not by government): BACK<v / 2><a|m>.PIC and GOVT<v / 2><a|m>.SPC
 *     ('m' for an odd v), KING<p>.SPC (the body: sprite 0) and KING<p>A.SPC (expression k: sprite 2k the upper half,
 *     2k + 1 the lower); p 3 loads KING00 (1000:22D5..22EE, the leftover of DOS's EGA KINK rule);
 *   - BACK on page 1, the figures GOVT[12 + ((s + civ) & 3)] at (2 SLOT_X[s], 69), the body at (180, 12), page 0
 *     black, page 1 to page 0, BACK's 16 colours (1000:2210..23F2);
 *   - an idle frame (1000:2424): attendant frame a of slot s, GOVT[3 var + a], at (2 SLOT_X[s] + DX[v][var], 69 +
 *     DY[v][var]) (D:3AB2 / D:3AF2), the expressions at (D:3A76[p], D:3A94[p] - 4) and (.., + 36; + 22 for p 14);
 *   - the text strip's colour words by court (1000:2664: [C330] / [7BE2]; [BBF0] 15, [9CF2] 7): PDOS_P98W_COURT(v).
 * Port choices: tribe 10 (the core's Zulus) takes the PC-98's portrait of that tribe, 14 (the PC-98 has no Shaka:
 * KING03 is not shipped); BACK's palette at once (the PC-98's 16-pass fades around the setup, 1000:06A6, are not run:
 * the screen has no timeline of its own, as DOS's G#28); at the end the play palette at once (1358:1E78, as the
 * PC-98: no fade from black). */
#define PDOS_LEADER_PORTRAITS98 15   /* KING00..14 (no KING03) */
#define PDOS_LEADER_COURTS98 8       /* v 0..7 (v 1, "0M", is never used and has no file) */
/* the PC-98's portrait of a tribe (D:38FA): DOS's LEADER_PORTRAIT[tribe], but 14 for tribe 10 */
int pdos_leader_portrait98(int tribe, int dos_portrait);
/* the court v of portrait p (FAR 25D1:0010[p]); -1 outside 0..14 */
int pdos_leader_court98(int p);
/* the files of portrait p: "GOVT1M.SPC", "BACK1M.PIC", "KING12.SPC", "KING12A.SPC" (16 bytes each); 0 outside 0..14 */
int pdos_leader_files98(int p, char govt[16], char back[16], char king[16], char kinga[16]);
/* the place of portrait p's expression halves (lower 0: the upper at y - 4; 1: the lower at y + 36, + 22 for p 14), and
 * of the attendant frame of variant var in court v at the slot of DOS x slot_x; 0 outside the tables */
int pdos_leader_face98(int p, int lower, int16_t *x, int16_t *y);
int pdos_leader_attend98(int v, int var, int16_t slot_x, int16_t *x, int16_t *y);
/* the leader text strip's colour words on the PC-98 driver while the screen shows (PDOS_P98W_COURT(v)), else 0 */
int pdos_leader_words98(void);

/* ---- drawing (pure: the machine and the scene are the caller's) ------------------------------------------------- */
typedef struct PdosLeaderScene {
    int16_t civ;                     /* the audience's civ (LoadLeaderScreen's argument; DOS O6:1D2B's) */
    int16_t tribe;                   /* g_playerCivId[civ] (DOS DGROUP:D7F4[civ]) */
    int16_t portrait;                /* LEADER_PORTRAIT[tribe] (DGROUP:67F8) */
    int16_t style;                   /* GetCourtStyle's 0..6 */
    int16_t rank;                    /* g_civRank[civ] (DOS DGROUP:803C[civ]) */
} PdosLeaderScene;
/* O6:1D2B's picture path with O6:21AC: the throne room on page 1, page 0 black, the DAC of pdos_recipe_king without a
 * fade, page 1 to page 0.  1, or 0 when a picture or a table is missing (counted; nothing drawn then).
 * OPT-GFX-EGA-05: on EGA the pictures through their E0 tables, EGA colour 0 transparent, and the DAC the play
 * palette's (the M0 block given to G#28 does nothing) */
int pdos_leader_compose(PdosMach *m, const PdosLeaderScene *sc);
/* OPT-GFX-PC98-05: on the PC-98 driver's machine both draw the PC-98's screen (above); compose keeps the sprite files
 * for the frames, which draw nothing before it (counted pic_missing) */
/* O6:2362(upper, lower, attendant) on page 0; *last is DGROUP:67E8 (the attendant frame drawn last, -1 none) */
void pdos_leader_frame(PdosMach *m, const PdosLeaderScene *sc, int upper, int lower, int attendant, int *last);

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the scene and the counters; sets the font map's leader table (LEADER_FONT) and pdos_prov's T2, T3, T5 */
void pdos_leader_reset(void);
/* before the shadow engine's (the leader window's creation, show and destruction) */
void pdos_leader_on_event(const struct ObsEvent *e);
/* entries after the shadow engine's and the provenance's */
void pdos_leader_on_probe(const struct ObsProbe *p);
int pdos_leader_shown(void);         /* 1 while the leader screen shows on page 0 (rows 19 and 100 ready) */
uint16_t pdos_leader_wnd(void);      /* the leader window while it exists, 0 none */
int pdos_leader_pointer_hidden(void);
/* the boxes of the audience (pdos_reskin): 1 while the DOS port font is the leader font (DGROUP:3936 not FFFFh; the
 * core's g_leaderMood not -1, read now) with that DOS font (8 + LEADER_FONT[g_playerCivId[g_leaderCiv]], 10 -> 3):
 * the boxes then have 8-pixel lines (R:1D05:0031); 0 otherwise */
int pdos_leader_box_font(int *font);
/* the place of a MenuZ box on the leader window (the leader message, ShowLeaderMessage 1160:328E's MenuZ): 1 with
 * DOS's (36, 139) for hwnd the leader window, else 0 */
int pdos_leader_box_place(uint16_t hwnd, int16_t *x, int16_t *y);
/* the shadow owner "palace" asks for the leader's surfaces (pdos_scn_palace.c): 1 with res for the leader window
 * (logical) and the leader port's bitmap (device resolution) from LoadLeaderScreen's entry (RequestLeaderAudience's
 * call) while the screen loads or shows, 0: not the leader's (a dialog 142 window outside it is row 19's N window) */
int pdos_leader_claim(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set,
                      struct PdosShadowRes *res);
void pdos_leader_absorb(void);       /* a core drawing or copy on a claimed surface: absorbed (counted) */
/* the claimed shadows' context (the owner "palace" gives it as their sctx) and the test for a leader screen's shadow
 * (pdos_replay.c decide: nothing is replayed there, as on the city screen's) */
void *pdos_leader_mark(void);
int pdos_leader_owns(struct PdosShadow *s);
/* the leader message's box as pdos_reskin set it (its layout: x, y, the line of item 0, the rows, the line height, the
 * DOS font), kept for the diag line: the first box with two rows or more (the audience's first choice), until one
 * comes the one with the most rows */
void pdos_leader_note_box(int16_t x, int16_t y, int16_t first, int16_t rows, int16_t h, int font);
/* the step log (pdos_seq.c's timeline.log sink): "leader" (arg the civ), "leader_end" (arg the exit kind) */
void pdos_leader_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosLeaderDiag {
    uint32_t screens;                /* leader screens shown */
    uint32_t composed;               /* O6:21AC compositions */
    uint32_t figures;                /* attendant figures drawn (G#32) */
    uint32_t idle;                   /* core idle frames followed (DrawLeaderAnimationFrame's copies) */
    uint32_t faces;                  /* expressions drawn */
    uint32_t attendants;             /* attendant frames drawn */
    uint32_t frame_bad;              /* an expression or attendant frame outside the tables (nothing drawn) */
    uint32_t pic_missing;            /* a picture the store does not give */
    uint32_t table_bad;              /* a portrait, style or table outside its range */
    uint32_t portrait_differs;       /* DOS's portrait (LEADER_PORTRAIT) is not the core's picture - 500 */
    uint32_t ends;
    uint32_t absorbed;               /* core drawings on the claimed surfaces */
    uint32_t unread;                 /* the core's state unreadable at use */
    uint32_t boxes;                  /* leader message boxes set (pdos_leader_note_box) */
    int16_t box_x, box_y, box_first, box_rows, box_h, box_font;   /* the first choice (pdos_leader_note_box) */
} PdosLeaderDiag;
const PdosLeaderDiag *pdos_leader_diag(void);
/* "leader screens .. composed .. ... unread .. boxes .. box_x .. box_y .. box_first .. box_rows .. box_h .." */
const char *pdos_leader_diag_line(void);

#endif /* PDOS_SCN_LEADER_H */
