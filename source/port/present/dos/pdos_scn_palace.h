/*
 * pdos_scn_palace.h - the DOS palace (extension D7j; docs/verify/BRIEF-d7.md unit D7j, decisions 3 and 8, rulings 3,
 * 8 and 15; docs/dos/SCENES-PLAY.md 7.8; DOS-PROFILE.md rows 104, 124 and 25, P26..P30, T7, 1.7.2 I-palace).
 *
 * The palace renderer.  The DOS overlay O17 composes the palace on page 1 (O17:07EC) and shows it; this module draws
 * the same on the N canvas (pdos_mn) while the core runs its Windows palace:
 *   - the composer O17:07EC(sad) (pdos_palace_compose): from the core's palace state (g_palaceSectionLevel 1350:00DC
 *     and g_palaceSectionVariant 1350:00C4, the DOS words DGROUP:D91E and DGROUP:B222, 12 each, read at use) the
 *     section pieces of CASTLE<L>.PIC (O17:0E95's cuts: quadrant (style & 1) * 160, (style & 2) * 50, widths 52, 24,
 *     24, 28, 27, height 99, the wide pieces 35 at (160, 101) and (196, 101); O17:0CFE's piece types) over the
 *     background CBACK.PIC or SAD.PIC (O17:089F), the strip CBACKS<n>.PIC at (0, 135) (O17:08D8) and the gardens
 *     CBRUSH<n>.PIC at (0 or 184, 94 or 105) (O17:0C2E, 0C6F), placed by the listing's x walk from 16 at y 36 with the
 *     DOS widths (DGROUP:4B2C, registry PALACE_WIDTHS) and y offsets (DGROUP:4B36, PALACE_YOFS) (O17:0E2F).  Pieces
 *     and gardens are G#32 sprites (colour 0 transparent);
 *   - the improvement RunPalaceImprovement 1158:0000 (DOS O17:0000, row 124): at its entry the palace composed, page 0
 *     black, the CBACK palette and the palace on page 0 (O17:004F..00BD); the KING text's box (the core's
 *     ShowTextDialog, a re-skinned box of row 14) over it at DOS's (20, 16) (O17:00C5..00D2: R:1D05:0018 at (14h,
 *     10h); pdos_reskin_anchor of its dialog 136 or 145, where the core's MenuZ box would be at (0, 0)); the prompt
 *     box (DGROUP:4AF0, R:1D05:0018 at (40, 16) with DGROUP:DB38 set: drawn only, O17:0122..0134) at the core's
 *     prompt; the
 *     digits and garden letters (O17:019E..01AE, 01F2..0209: R:0182:0086 colour 14) at the core's labels (CORR 11:
 *     the positions are the core's); the core's first choice (its WaitForKeyOrClick 1158:0261 returning a valid
 *     section, the listing's rule O17:0231..030C) draws the preview O17:030E..06AE (page 1 again on page 0, the panel
 *     (16, 2, 288 x 102) colour 9, "Select new section." (DGROUP:4B13) centred at (160, 3) colour 15, three boxes
 *     (100k - 80, 10, 80 x 92) colour 1 with the new level's pieces in styles 0..2 and the digits 1..3 at (100k - 44,
 *     12) colour 15); the second choice (1158:0833) shows the palace again (O17:070A..073F); the core's second
 *     OpenPalaceView (1158:08A2, the state committed) composes the new palace and starts the reveal G#10(1, 20)
 *     DissolveToScreen (O17:0780: TX on its own grid, 146 frames, timeline sequence PDOS_SEQ_FX_DISSOLVE); a garden
 *     (sections 9..11) goes from the first choice to the reveal (O17:0289 -> 0747);
 *   - the palace view (R:0403:0796 -> O17:07EC, row 104; OpenPalaceView 1158:08E7 outside the improvement and the
 *     arrival, e.g. WdwStatusProc 1218:0225): compose, page 0 black, the CBACK palette, page 1 to page 0, the pointer
 *     shown, the wait;
 *   - the end (decision 3): the palace window's destruction after the reveal (ClosePalaceView 1158:08B6) or the view's
 *     (ClosePalaceView from WdwStatusProc): the rows not ready (the A frame), the exit kind R:0238:1B44 named for the
 *     return trigger (O17:07DC; R:0403:0826);
 *   - the pointer (R:01A8:0268 hide / 0250 show): hidden from the improvement's entry (O17:0009) to the KING box
 *     (R:1D05:0135), shown through the first wait, hidden from the first choice (O17:030E) to the second wait
 *     (O17:06C3), hidden from the second choice (O17:070A) through the reveal and the last wait (R:1459:0918 shows
 *     none) to the end (O17:07E1); in the view hidden until the wait (R:0403:0796 .. 0808);
 *   - the palace window (dialog 148 of GR_DialogOpen's call 1158:09B4) and the palace port's bitmap (GR_PortOpen
 *     1158:0A27, g_palacePort 1350:0056 +1Ah; followed when OpenPalaceView replaces it, GR_PortDataToBitmap; at the
 *     device resolution, so the improvement preview's DrawTile buffers get no shadow) are claimed by the shadow owner
 *     "palace" (B 7.5); every core drawing on them is absorbed (the DOS palace is drawn here, page 0 is never the
 *     core's);
 *   - pdos_prov's T7 rule (PROF 2.3): g_palaceSprites cut by LoadPalaceSectionSprites 1158:14C6 from pictures
 *     4457..4469 (0x1169..0x1175) map to their CASTLE<L>.PIC pieces (P30), row 107.
 * Not drawn (ruling 8): picture 4446 (P27, no DOS counterpart).  The arrival's palace (OpenPalaceView 11D8:06B6, row
 * 130) is extension D7l's: it calls the composer (pdos_palace_compose with sad = 1) and the sad tail helpers below.
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * random number (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_PALACE_H
#define PDOS_SCN_PALACE_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosTl;

#define PDOS_PALACE_SECTIONS 12      /* g_palaceSectionLevel[12] / DGROUP:D91E: 0, 1..7 the sections, 8, 9..11 the
                                        gardens (9 left, 10 middle strip, 11 right) */
#define PDOS_PALACE_DISSOLVE 20      /* O17:0778: G#10(1, 14h) */
#define PDOS_PALACE_SAD_FADE_STEPS 5 /* O17:0CB5: R:0000:04D4(5, 0, 0, 0), 30 frames (M5) */

/* the core's palace state, read at use (-1: a section not built) */
typedef struct PdosPalaceState {
    int16_t level[PDOS_PALACE_SECTIONS];
    int16_t variant[PDOS_PALACE_SECTIONS];
} PdosPalaceState;

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosPalaceQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    uint16_t (*ret_ax)(void);                                  /* AX at an exit probe */
    const PdosPic *(*pic)(int file);                           /* a DOS picture of the store, NULL none */
    uint16_t (*u16)(int table, uint32_t i);                    /* the registry's tables (pdos_table_u16 / u8 / str) */
    uint8_t (*u8)(int table, uint32_t i);
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);
} PdosPalaceQ;
void pdos_palace_set_query(const PdosPalaceQ *q);   /* NULL: the default; members left NULL keep theirs */

/* ---- the listing's rules (pure) ---------------------------------------------------------------------------------- */
/* the section's shape (O17:0B1E..0B5D, O17:0D11..0D50): 2 for section 4; below 4: 1, or 0 when section s - 1 is not
 * built or s is 1; above 4: 1, or 3 when section s + 1 is not built or s is 7 */
int pdos_palace_shape(const PdosPalaceState *st, int s);
/* ComputeSlotPieces O17:0CFE(s, actual): the piece types of section s's two halves (-1: none, the listing's FFh) */
void pdos_palace_types(const PdosPalaceState *st, int s, int actual, int8_t types[2]);
/* LoadSprites O17:0E95's cut of piece type t (0..4) of quadrant `style` from CASTLE<L>.PIC: (x, y, w, h); wide: the
 * 35-wide piece of types 3 and 4 (O17:0F55..0FDC: actual with variant 1, or the preview's slot 2); 0 for another t */
int pdos_palace_cut(int t, int style, int wide, int16_t rect[4]);
/* DrawPiece O17:0E2F's y offset index 15 * level + 5 * variant + type into DGROUP:4B36 (75 bytes); -1 outside */
int pdos_palace_yofs_index(int level, int variant, int type);
/* the digit label of section k (1..7, O17:014E..0168: level < 4 and (k - 1 or k + 1 above 0, or k built)) and the
 * garden letter j (0..2, O17:01D3: garden 9 + j below 3): 1 when DOS draws it */
int pdos_palace_digit_shown(const PdosPalaceState *st, int k);
int pdos_palace_letter_shown(const PdosPalaceState *st, int j);
/* the first choice as the core makes it (1158:0261..035F, O17:0231..030C): ax the key (WaitForKeyOrClick's return),
 * clicked the mouse flag, (cx, cy) the logical click; the section 1..11 after the snapping, or -1 when the core waits
 * again (a key outside 1..11, a level 4 section, a garden at level 3).  The key is lowered as the core does
 * (1158:02AF tolower; DOS reads it through R:1D05:0AC9) */
int pdos_palace_choose_section(const PdosPalaceState *st, int ax, int clicked, int cx, int cy);
/* the second choice (1158:0833..0868, O17:06C8..0708): a click's x / 107, or the key - '1' in 0..2; -1 to wait again */
int pdos_palace_choose_style(int ax, int clicked, int cx);
/* O17:0C00, 0C40: garden 9 (right 0) or 11 (right 1) at level L: CBRUSH<2L - 2 + right>.PIC; -1 for L outside 1..3
 * (L 0: not drawn; a level of -1 names no DOS file) */
int pdos_palace_garden_file(int level, int right);
/* O17:08BE: the strip of garden 10 at level L: CBACKS<L>.PIC; -1 for L outside 1..3 */
int pdos_palace_strip_file(int level);

/* ---- drawing (pure: the machine and the state are the caller's) ------------------------------------------------- */
/* O17:07EC(sad) without its sad tail: the palace on page 1 of m.  1, or 0 when a picture is missing (counted) */
int pdos_palace_compose(PdosMach *m, const PdosPalaceState *st, int sad);
/* O17:030E..06AE after the first choice of section idx (1..7): page 1 to page 0, the panel, the heading, the three
 * preview boxes with the pieces of level clamp(level + 1, 1, 4) and their digits */
int pdos_palace_preview(PdosMach *m, const PdosPalaceState *st, int idx);
/* the prompt box (O17:0122..0134: R:1D05:0018(DGROUP:4AF0, 40, 16) drawn only, DGROUP:DB38 = 1) on page 0 */
void pdos_palace_prompt(PdosMach *m);
/* a label R:0182:0086 (colour 0 at y + 1, then colour c at y) on page 0 in DOS font 1 */
void pdos_palace_label(PdosMach *m, const uint8_t *text, int16_t x, int16_t y, uint8_t c);
/* the sad tail (O17:0C94..0CF1), for the arrival's palace (D7l): pdos_palace_sad_fades: the fade to black R:0000:04D4
 * (5 steps, 30 frames) runs (DGROUP:D762 set, the VGA driver, and DGROUP:DEBA above 7); pdos_palace_sad_finish: page 0
 * filled black (O17:0CD4) and the DAC from SAD.PIC (O17:0CE0, R:1FA1:026C; on EGA nothing: E#28 ignores M0) */
int pdos_palace_sad_fades(int vga, int deba);
void pdos_palace_sad_finish(PdosMach *m);
/* reads the core's palace state now (0 when unreadable) */
int pdos_palace_read_state(PdosPalaceState *st);

/* ---- OPT-GFX-PC98-06: the PC-98's OVL17 (docs/pc98-graphics-record.md 4.13; pure) ----
 * On the PC-98 driver's machine (PdosMach.p98) the scene draws the PC-98 release's palace in 640 x 400 in place of
 * DOS's: CBACK.PIC, the strip of CBACKS.PIC (rows 133 (L - 1).. + 132 at y 268), the castle of the human's culture
 * (D:4A82 by tribe: E, G, A, J) from <c>CASTLE1.SPC (A: the centre A[lv], the wings A[2 lv + 4], A[2 lv + 5]) and
 * <c>CASTLE2.SPC (B: the towers B[2 lv], B[2 lv + 1]) placed by 1000:040C's walk from (34, 100) with the widths D:4A28
 * and the y offsets D:4A32 [lv][culture][kind], the gardens BRUSH<n>.SPC; the palette <c>CASTLE.PIC's.  The section
 * labels at (96 k - 72, 140) and (240 j + 80, 320) in 0 widened by a copy one pixel right; the prompt framed at (200,
 * 64) in the palace's words (PDOS_P98W_PALACE).  The PC-98 has no style choice, no level 4 and no sad palace.
 * Port choices: a level above 3 is drawn as 3; the core's style choice is shown as DOS's preview in the PC-98's box
 * routine (the three boxes alike: the PC-98 has one look per culture); the KING box over the palace (as DOS's); the
 * fades around the scene are not run; the prompt moves left until it fits; the end shows the play palette at once. */
#define PDOS_PALACE_CULTURES98 4     /* E, G, A, J */
/* the culture of a tribe (D:4A82): 0 E, 1 G, 2 A, 3 J (the core's Zulus, tribe 10, take the PC-98's Japan's J); -1
 * outside 0..15 */
int pdos_palace_culture98(int tribe);
/* the culture's files ("ECASTLE1.SPC", "ECASTLE2.SPC", "ECASTLE.PIC"; 16 bytes each); 0 outside 0..3 */
int pdos_palace_files98(int culture, char spc1[16], char spc2[16], char pic[16]);
/* D:4A32[lv][culture][kind] (lv 0..3, kind 0..4); 0 outside */
int pdos_palace_yofs98(int level, int culture, int kind);
/* a garden: garden 9 (right 0) or 11 (right 1) at level L 1..3: "BRUSH<2L - 2 + right>.SPC" at (0, 170 / 170 / 200) or
 * (340, 170 / 160 / 194) (1000:09D3..0AB1); 0 outside */
int pdos_palace_brush98(int level, int right, char name[16], int16_t *x, int16_t *y);
/* the PC-98's place of a label the core draws ("1".."7": (96 k - 72, 140); "A".."C": (240 j + 80, 320)); 0 for another */
int pdos_palace_label98(const uint8_t *text, int16_t *x, int16_t *y);

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the scene and the counters; registers the shadow owner "palace" and pdos_prov's T7 rule */
void pdos_palace_reset(void);
/* before the shadow engine's (the palace window's creation and destruction) */
void pdos_palace_on_event(const struct ObsEvent *e);
/* entries after the shadow engine's and the provenance's; exits after the replay's */
void pdos_palace_on_probe(const struct ObsProbe *p);
/* every tick: the reveal's dissolve to `now` */
void pdos_palace_advance(uint64_t t_us);
/* 1 while the palace shows on page 0 (its rows ready) */
int pdos_palace_shown(void);
/* the palace window while it shows, 0 none (the I-palace rows' class W and X window, pdos_adapt.c) */
uint16_t pdos_palace_wnd(void);
/* the adapters' phase: */
enum PdosPalacePhase {
    PDOS_PALACE_NONE = 0,
    PDOS_PALACE_SELECT,              /* the improvement's prompt and its two selection waits (I-palace "ready") */
    PDOS_PALACE_BUSY,                /* between a choice and the next wait, the reveal (DOS reads no key and
                                        flushes them: R:0403:4545 at O17:06BE, 0788) */
    PDOS_PALACE_WAIT                 /* an any-key wait: after the reveal (R:1459:0918), the view's (R:0403:080D) */
};
int pdos_palace_phase(void);
/* 1 while the DOS pointer is hidden by the palace */
int pdos_palace_pointer_hidden(void);
/* the step log (the sequencer's timeline.log sink, pdos_seq.c): "palace" (arg the row: 124 the improvement, 104 the
 * view), "palace_prompt", "palace_choice" (arg the section), "palace_preview" (arg the new level), "palace_style"
 * (arg the style), "palace_reveal" (G#10, sequence PDOS_SEQ_FX_DISSOLVE, frame 0) and "palace_reveal_end" (its last
 * frame), "palace_end" (arg the exit kind) */
void pdos_palace_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosPalaceDiag {
    uint32_t improvements;           /* RunPalaceImprovement scenes shown */
    uint32_t views;                  /* palace views shown */
    uint32_t composed;               /* O17:07EC compositions */
    uint32_t pieces;                 /* pieces drawn (G#32) */
    uint32_t piece_none;             /* a piece whose type or cut names nothing (the listing's FFh) */
    uint32_t yofs_out;               /* a y offset index outside the 75 bytes (taken as 0) */
    uint32_t pic_missing;            /* a picture the store does not give */
    uint32_t king_boxes;             /* the KING text's box placed at DOS's (20, 16) */
    uint32_t prompts;
    uint32_t labels;
    uint32_t previews;
    uint32_t reveals;                /* dissolves started */
    uint32_t reveal_frames;          /* frames the last one ran */
    uint32_t ends;
    uint32_t absorbed;               /* core drawings on the claimed surfaces */
    uint32_t unread;                 /* the state unreadable at use */
    uint32_t ega_black;              /* OPT-GFX-EGA-06: the improvement's end filled page 0 black (O17:07C1, EGA) */
} PdosPalaceDiag;
const PdosPalaceDiag *pdos_palace_diag(void);
/* "palace improvements .. views .. ... " */
const char *pdos_palace_diag_line(void);

#endif /* PDOS_SCN_PALACE_H */
