/*
 * pdos_scn_space.h - the DOS spaceship screen and arrival (extensions D7l and D7l2; docs/verify/BRIEF-d7.md unit D7l,
 * decisions 3 and 7, ruling 4, and the D7l2 ruling; docs/dos/SCENES-PLAY.md 7.16; DOS-PROFILE.md rows 78, 102 and 130,
 * P32..P35, T17, T18, E12, 1.7.2 I-space and I-wait).
 *
 * The spaceship renderer.  The DOS overlay O18 opens the screen (O18:0000), draws a civilization's ship (O18:0259),
 * moves its stars (O18:0C49) and closes it (O18:016D); this module draws the same on the N canvas (pdos_mn) while the
 * core runs its Windows screen (OpenSpaceshipScreen 1070:0000, EvaluateAndShowSpaceship 1070:0327,
 * AnimateSpaceshipStarfield 1070:12B5, CloseSpaceshipScreen 1070:02B5):
 *   - the open: the spaceship window (dialog 148 of GR_DialogOpen's call 1070:0047) created and the core's
 *     GR_DialogOpen returned (the core opens it only for the human player's ship or with game option 20h, as DOS
 *     draws only then, O18:0266..0283): DOCKER.PIC's palette (all 256 entries, R:1FA1:04C0(docker.pic, 1)) over the
 *     play palette, page 0 black (O18:0025..0038), the five cycling slots set up from that DAC and started
 *     (O18:00D0..0166, R:0000:0382 and R:0000:03FA: slot 1 rate 30 D0h..DFh, slot 2 rate 11 C0h..CFh, slot 3 rate 20
 *     E0h..EFh, slot 4 rate 8 90h..9Fh, slot 5 rate 150 80h..81h; started with DGROUP:D762 set, the VGA driver) on a
 *     timeline of their own (TX, sequence PDOS_SEQ_FX_FADE, frame 0 at the open); rows 102 and 78, and dialog 148's
 *     row 25, are ready from there (the N frame); a ProcessCity (row 97) on the scene stack below (the turn's
 *     HumanPlaceSpaceshipPart 1070:1952 and LaunchSpaceship 1070:2015 run inside ProcessCity 1030:0000) is held ready
 *     while the screen is open, so the core's "Type?" and "No further" boxes between two EvaluateAndShowSpaceship
 *     calls show over the spaceship as DOS's do (O18:0FDE..1036, 1223..1275);
 *   - the window (dialog 148) and the spaceship port's bitmap (GR_PortOpen's call 1070:00C7, g_spaceshipPort
 *     1290:00D2 +1Ah) are claimed by the shadow owner "space" (B 7.5) at the logical resolution: the replay (D6b) draws
 *     EvaluateAndShowSpaceship's logical primitives into the port's shadow in DOS form, which are DOS's own (the core's
 *     logical positions are O18:0259's: the black screen, the title bar (0, 0, 320, 8) with the title centred at
 *     (160, 1) in colour 0, the panel (240, 8, 80, 192), the lines (0, 8)..(0, 199) and (0, 199)..(240, 199), the stats
 *     from (242, 16) 8 and 16 apart); the place hook gives the title bar, the panel and the lines the DOS colour
 *     [1946h + 2 civ] where the core passes civ + 10h (O18:02A6, 0543..058A);
 *   - the parts: each DrawTile of a part (1070:0559, device (24 col - 24, 24 row + 20)) draws DOS shape k (P35, T18:
 *     the k-th 26-byte record of DGROUP:4BD0, its rectangle cut from DOCKER.PIC; the core's tile k is
 *     g_spaceshipPartTiles[k]) with G#32 (colour 0 transparent) at (16 col - 16, 16 row + 8) (O18:038F..03AF); the
 *     mass shape (record 5) at (152, 88) for the core's DrawTile at 1070:0711 (O18:051C..052C, total mass 80 and
 *     more); an unconnected part's FrameRectDoubleDevice (1070:0685) is R:1D05:0A05(16 col - 16, 16 row + 8,
 *     16 w - 1, 16 h - 1, 12) (O18:0480..04A6), not the replay's frame (the place hook); the bitmaps a DrawTile makes
 *     are declined (no shadow) and its copies into the port dropped;
 *   - the LAUNCH label: when the core creates its Launch button (control 999, CreateWindow 1070:0D6F: the human's
 *     ship in the wait for a key (frames < 0) with the launch allowed: O18:0A94..0AA6's condition; neither checks
 *     that the ship is still on the ground there) DOS's "LAUNCH" (DGROUP:4D8E) is drawn at (256, 190) in colour 0
 *     with R:1D05:0A05(242, 188, 76, 9, 0) (O18:0AA8..0AD2); the button's own Windows drawing is not on the N canvas,
 *     and the core's erase of the button's place after the wait (FillRect 1070:0EE7 in the civ's light colour) is
 *     dropped (DOS keeps the label until the screen closes);
 *   - the stars (TC): at each copy of the port to the window that follows AnimateSpaceshipStarfield (CopyPortToWindow
 *     1070:0DBD and 1070:0E88) the stars drawn before are put back to 0 and each of the core's 20 stars is drawn at
 *     its DOS point (L(x), L(y)), L(d) = floor((10 d + 9) / 16) (the core's 384 x 320 field to DOS's 240 x 200), in
 *     DOS's colour of its class (O18:0C49: i mod 4 = 0 colour 7, 1 colour 3, 2 and 3 colour 8; the core's classes
 *     pair with DOS's by i mod 4, inferred), only where that DOS pixel is 0 (O18:0CA4..0CC6); the core's own pixels
 *     (SetPortPixelIndex 1070:124E) are dropped;
 *   - the stars where the core's stand (extension D7l2): DOS's wait loop O18:0AF3..0B38 moves its stars (O18:0C49)
 *     every 4 frames before the launch and every 2 after it (O18:0B01..0B18: the civ's bit of DGROUP:4CD8) in the
 *     wait for a key and in a timed showing alike, while the core moves its stars in its wait only after the launch
 *     (1070:0E59..0E88) and never in a timed showing (1070:0E29: DelayTimerTicks); so from the showing's first copy
 *     (1070:0DBD) in the wait before the launch, and in a timed showing, DOS's motion runs on the screen's own
 *     timeline (TX: 4 or 2 frames a step) from the stars as shown: per star its erase, its class's step (+2, +1, or +1
 *     on an odd count), the wrap at x F0h to x 1 with a new row random(C0h) + 8 (R:1DC4:005D: pdos_random of the
 *     effect "space_stars", never the core's generator) and its point where page 0 is 0 (O18:0C49..0D4E), drawn on
 *     page 0, the window's and the port's shadows alike; it stops at the core's next star frame, the launch, the
 *     showing's return or the end;
 *   - the copy of the port to the window (CopyPortToWindow) copies the port's shadow to the window's and to page 0;
 *   - the end: the window's destruction (CloseSpaceshipScreen's GR_DialogClose): the slots stopped (O18:018A..01A1),
 *     the rows not ready (the A frame), row 97 back as it was, the exit kind R:0238:1B44 named for the return trigger
 *     (O18:0250; decision 3: the fade-in from black only).
 * Input (I-space, pdos_adapt.c): DOS waits for a key or a button of either kind (O18:0AF3..0B4C: kbhit
 * R:2045:2098, [DB3A]); with the LAUNCH label drawn, a button with the pointer at x > F2h and y >= BEh or the key 'l'
 * (6Ch only) goes to the launch question (O18:0B6C..0BE9), anything else ends the screen (O18:0BFC).  The core ends
 * its wait (1070:0E38..0E59, PumpSpaceshipWindowMessage) on a character (WM_CHAR, result 1), a left click in the
 * window (result 1) or its Launch button (WM_COMMAND 999, result 2: the launch question).  While the core is in that
 * wait (pdos_space_waiting) the adapter turns DOS's launch actions into a click on the Launch button
 * (pdos_space_launch_wnd) and every other key or button into a click in the window; elsewhere (the drawing, a timed
 * showing with frames > 0, which DOS ends at a key and the core does not) input is consumed.
 * Not drawn here: the launch's black screen with its two centred lines (O18:15D8..1686; the core shows its own text
 * box, a re-skinned R box).
 *
 * The arrival (extension D7l2; row 130; DOS O2:0BD7(civ), pdos_scn_arrive.h; the orchestrator's D7l2 ruling: TC over
 * the core's ShowSpaceshipArrival 11D8:0000, no core change, no core random number):
 *   - its window (dialog 148 of GR_DialogOpen's call 11D8:0092) and, for another civilization's ship, the palace
 *     window of OpenPalaceView(1) 11D8:06B6 (dialog 148 of 1158:09B4) are claimed by "space" at the logical
 *     resolution; every core drawing and copy on them is absorbed (page 0 is the DOS arrival) and the replay draws
 *     nothing on them (the place hook); the bitmaps of the arrival's ports (made in LoadPictureToPortBitmap 11D8:00F6
 *     and 05C8, GR_PortOpen 11D8:035E and OpenPalaceView(1)) are declined: no shadow, their drawing not followed;
 *   - the set-up at GR_DialogOpen's return (11D8:0097): the play palette, PLANET1's over it, pages 0 and 1 as
 *     O2:0BD7..0ED5 leaves them, rows 130 and 25 ready (the N frame), the DOS pointer hidden (R:0238:073B);
 *   - the pan (TC): the core's first loop takes 153 steps of 12 ticks (11D8:03A8..0542), each ending with its copy
 *     CopyPortToWindow 11D8:0517; step s covers DOS's columns floor(320 s / 153) .. floor(320 (s + 1) / 153) - 1,
 *     spread evenly over the step's 12 ticks (200 ms) from its copy and never past them, each drawn as O2:10D7..10C8
 *     (the chunk text from KING.TXT's section with the core's five token strings g_textSubstParams 13C8:0000, the
 *     planet's next cut, the bands, the ship's dot); the loop's end (SetGameCursor 11D8:0546) draws the remaining
 *     columns at once and takes the rest of the text (O2:119F..11DC);
 *   - the human's ship: at the core's sound 1 (PlaySoundEffect 11D8:05A8) SPACEST.PIC into page 1 and the fade to
 *     black (5 steps, 30 frames), then page 0 black, SPACEST's palette, page 1 to page 0 and the six cycling slots
 *     (TX: the arrival's own timeline, PDOS_SEQ_FX_FADE); another civilization's: at OpenPalaceView(1) the sad palace
 *     composed (pdos_palace_compose with sad 1, the core's palace state), its fade (5 steps, DGROUP:D762 set and
 *     DGROUP:DEBA 8 inferred: every disk's file present), page 0 black, SAD.PIC's palette, page 1 to page 0, and the
 *     palace view's row 104 ready;
 *   - the rest's chunks (TC): the core's second loop takes up to 480 steps of 5 ticks with a caption every 40
 *     (PollMouseClick 11D8:07DB each step); its step n shows the rest's chunk n / 40 (O2:137E..142D), the dot on for
 *     the first 20 steps of the 40 and off for the last 20 (O2:1418..1457: 80 frames each); a chunk past the rest's
 *     last is DOS's key wait (O2:146C); the core's wait (WaitForKeyOrClick 11D8:081C) turns the dot off;
 *   - the end at ShowSpaceshipArrival's return: the slots stopped (O2:1480..149B), page 0 black (O2:1500..1513), the
 *     rows back, the exit kind R:0238:1B44 named (the caller's R:0238:0792; decision 3).
 * Input: the I-wait rows (pdos_adapt.c, PDOS_AS_WAIT with the arrival's window or the palace window): a key passes,
 * a left press passes at the window (class X), the right button and a modifier alone are consumed.
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * core random number (P0: the stars' positions at the core's frames are the core's; DOS's own motion uses pdos_rand).
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_SPACE_H
#define PDOS_SCN_SPACE_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"
#include "pdos_rand.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;

#define PDOS_SPACE_PARTS 10          /* DGROUP:4BD0: ten 26-byte records (name 16, mass, x, y, w, h) */
#define PDOS_SPACE_REC 26
#define PDOS_SPACE_STARS 20          /* O18:0090..00C9; g_starX/Y[20] */
#define PDOS_SPACE_SLOTS 5           /* O18:00D0..0140 */
#define PDOS_SPACE_MASS_PART 5       /* O18:051C: [682Ah + 2 * 5] */

/* one cycling slot of O18:0000: R:0000:0382(slot, rate, lo, hi) */
typedef struct PdosSpaceSlot {
    uint8_t slot, rate, lo, hi;
} PdosSpaceSlot;
extern const PdosSpaceSlot pdos_space_slots[PDOS_SPACE_SLOTS];

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosSpaceQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    const PdosPic *(*pic)(int file);                           /* a DOS picture of the store, NULL none */
    uint16_t (*u16)(int table, uint32_t i);                    /* the registry's tables (pdos_table_u16 / u8 / str) */
    uint8_t (*u8)(int table, uint32_t i);
    const uint8_t *(*str)(int table, uint32_t i, uint32_t *len);
    /* extension D7l2: a text file's section (pdos_text_section: the records joined, each followed by one space; the
     * records' number, -1 when not found) */
    int (*text)(int file, const char *name, const uint8_t **t, uint32_t *len);
} PdosSpaceQ;
void pdos_space_set_query(const PdosSpaceQ *q);   /* NULL: the default; members left NULL keep theirs */

/* ---- the listing's rules (pure) ---------------------------------------------------------------------------------- */
/* record k's rectangle in DOCKER.PIC (x, y, w, h: DGROUP:4BE2 + 26k ..) and its mass (DGROUP:4BE0 + 26k); 0 outside
 * 0..9 or an unreadable table */
int pdos_space_part_rect(int k, int16_t rect[4]);
int pdos_space_part_mass(int k);
/* the core's part position (device (24 col - 24, 24 row + 20), 1070:052D..0559) as the grid cell: 1 when exact */
int pdos_space_cell(int16_t dev_x, int16_t dev_y, int *col, int *row);
/* DOS's position of the cell (O18:038F..03A7): (16 col - 16, 16 row + 8) */
void pdos_space_cell_xy(int col, int row, int16_t *x, int16_t *y);
/* a part's size in cells (O18:03B7..03EC, 1070:0561..0587): w 2 for types 3 and 6..9, h 2 for 6..9, else 1 */
void pdos_space_part_cells(int type, int *w, int *h);
/* a core star's DOS point: (L(x), L(y)), L(d) = floor((10 d + 9) / 16) */
void pdos_space_star_xy(int16_t dev_x, int16_t dev_y, int16_t *x, int16_t *y);
/* DOS's colour of star i (O18:0C57..0CF1): i mod 4 = 0: 7, 1: 3, 2 and 3: 8 */
uint8_t pdos_space_star_colour(int i);
/* the DOS colour of the core's colour argument: civ + 10h (10h..17h) as [1946h + 2 civ], another stays */
uint8_t pdos_space_civ_colour(int16_t c);
/* extension D7l2: DOS's star field (O18:0C49; bytes x DGROUP:683E, y 6852, drawn 6866, the count 687A) */
typedef struct PdosSpaceStars {
    uint8_t x[PDOS_SPACE_STARS];
    uint8_t y[PDOS_SPACE_STARS];
    uint8_t drawn[PDOS_SPACE_STARS];
    uint16_t count;                  /* DGROUP:687A (its start is not set by O18: the count of this motion, from 0) */
} PdosSpaceStars;
#define PDOS_SPACE_STAR_WRAP 0xF0     /* O18:0C67: x F0h and above wraps to x 1 (O18:0C6E) */
#define PDOS_SPACE_STAR_ROWS 0xC0     /* O18:0C73: the new row random(C0h) + 8 (O18:0C7F) */
#define PDOS_SPACE_STAR_WAIT 4       /* O18:0B14: wait(4) before the launch */
#define PDOS_SPACE_STAR_WAIT_LAUNCHED 2   /* O18:0B0F: wait(2) after it (the civ's bit of DGROUP:4CD8) */
/* one star frame O18:0C49 on p (page 0): for each star i its erase (O18:0D05..0D27, when drawn), its step by i mod 4
 * (0: x + 2, colour 7; 1: x + 1, colour 3; 2, 3: x + 1 when the count is odd, colour 8), the wrap (x >= F0h: x 1, y
 * random(C0h) + 8 from r, not drawn), then its point when G#14 reads 0 there (drawn), else not drawn; the count + 1 */
void pdos_space_stars_step(PdosSpaceStars *s, PdosPort *p, PdosRand *r);

/* ---- drawing (pure: the port is the caller's) -------------------------------------------------------------------- */
/* G#32 of DOCKER.PIC's record k at (x, y), colour 0 transparent (clipped to the port's surface); 1, or 0 when the
 * picture or the record is missing */
int pdos_space_shape(PdosPort *p, int k, int16_t x, int16_t y);
/* R:1D05:0A05 of an unconnected part (O18:0480..04A6) at the cell, w x h cells */
void pdos_space_frame(PdosPort *p, int col, int row, int w, int h);
/* the LAUNCH label (O18:0AA8..0AD2) */
void pdos_space_launch_label(PdosPort *p);

/* ---- OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.17): the PC-98's spaceship screen (OVL18) ----
 * On the PC-98 driver's machine (PdosMach.p98) the window's and the port's shadows have two pixels a DOS pixel
 * (PdosShadowRes.unit 2) and the replay draws DOS's layout on them doubled (OVL18 0196 is DOS's O18:0259 doubled):
 *   - the open: D:4B5C's 16 colours into the DAC's entries 0..15 (OVL18 0000's SetPalette; DOCKER.PIC is not used),
 *     no cycling (the slots are set up but never started: [BEF0] 0); the close: the play palette at once (OVL18 0150,
 *     PDOS_EXIT_NONE);
 *   - the title bar, the panel and the lines in D:1A2A[civ] (raw 0..15), the lines one PC-98 pixel wide ((0, 16) ..
 *     (0, 399), (0, 399) .. (480, 399));
 *   - the parts and the mass: DOCKER.SPC's sprites (colour 0 transparent) at DOS's place doubled;
 *   - an unconnected part's frame DrawRect(32 col - 32, 32 row + 16, 32 w - 1, 32 h - 1, 12), one pixel wide;
 *   - LAUNCH: DOS's English label at DOS's place and DrawRect(484, 376, 152, 18, 0);
 *   - the stars: DOS's motion, each star the one PC-98 pixel (2x, 2y) (OVL18 0BBE), tested on that pixel;
 *   - the boxes over the screen in PDOS_P98W_SPACE's words (OVL18 0F40's [7BE2] 13; port choice: every box there).
 * Port choices: DOS's centred English title (the PC-98 left-aligns its Japanese one at (200, 1)); the launched line
 * at DOS's x doubled (the PC-98's 242 lands over the ship). */
/* D:4B5C's entry i (0..15) as rgb4, 0 0 0 outside */
void pdos_space_pal98(int i, uint8_t rgb4[3]);
/* D:1A2A[civ] (0..15) for civ 0..7, 0 outside */
uint8_t pdos_space_civ_colour98(int civ);
/* a star at DOS's (x, y): its PC-98 pixel (2x, 2y) */
void pdos_space_star_px98(int16_t x, int16_t y, int32_t *px, int32_t *py);
/* DOCKER.SPC's sprite k (the PC-98 store) with its top-left at PC-98 pixel (2x, 2y) of p (k 2); 1, or 0 when the
 * file or the sprite is missing or p is not of k 2 (counted as pic_missing) */
int pdos_space_shape98(PdosPort *p, int k, int16_t x, int16_t y);
/* an unconnected part's frame at the cell, w x h cells, one PC-98 pixel wide in 12 */
void pdos_space_frame98(PdosPort *p, int col, int row, int w, int h);
/* the LAUNCH label: DOS's text, then DrawRect(484, 376, 152, 18, 0) */
void pdos_space_launch_label98(PdosPort *p);
/* the colour words for a box now: PDOS_P98W_SPACE while the screen shows on the PC-98 driver, else 0 */
int pdos_space_words98(void);
/* OPT-GFX-PC98-06 (4.18): the arrival on the PC-98 driver.  The PC-98 has no PLANET pictures and no SPACEST.PIC (its
 * human arrival, OVL04 08D2, loads a file its disks lack): DOS's EGA arrival (D7l2) runs on a machine of the module's
 * own (320 x 200, the EGA driver, the root's palette map), its shown page doubled onto page 0 after each drawing and
 * its 16 colours in the DAC's entries 0..15 (port choice: DOS's pictures where the PC-98 has none).  Another
 * civilization's ship: the PC-98's normal palace (OVL17:040C(0); pdos_palace_compose on the N machine) with the
 * rest's captions over it.  The end: page 0 black, the play palette at once (PDOS_EXIT_NONE). */

/* ---- input (pure; I-space, pdos_adapt.c) ------------------------------------------------------------------------- */
#define PDOS_SPACE_LAUNCH_X 0xF2     /* O18:0B73: a button's pointer x above F2h ([DB3C], jle skips) */
#define PDOS_SPACE_LAUNCH_Y 0xBE     /* O18:0B7B: and y from BEh ([DB3E], jge launches) */
#define PDOS_SPACE_LAUNCH_KEY 0x6C   /* O18:0B83: the key 'l' (lower case only) */
/* 1 when a button with DOS's pointer at (x, y) is DOS's launch action (O18:0B6C..0B81) */
int pdos_space_launch_hit(int32_t x, int32_t y);
/* 1 when the key's character (-1 none) is DOS's launch key (O18:0B83) */
int pdos_space_launch_key(int ch);

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the screen and the counters; registers the shadow owner "space", pdos_prov's T18 rule and the replay's
 * place hook (chained to the one registered before, the report's) */
void pdos_space_reset(void);
/* before the shadow engine's (the window's creation and destruction, the Launch button, the DrawTile bitmaps) */
void pdos_space_on_event(const struct ObsEvent *e);
/* entries after the shadow engine's and the provenance's; exits after the replay's */
void pdos_space_on_probe(const struct ObsProbe *p);
/* every tick: the cycling slots to t_us */
void pdos_space_advance(uint64_t t_us);
/* 1 while the spaceship screen shows on page 0 (its rows ready) */
int pdos_space_shown(void);
/* the spaceship window while it shows, 0 none (the window of the I-space rows' click, pdos_adapt.c) */
uint16_t pdos_space_wnd(void);
/* 1 while the screen shows and the core waits for a key or a click (EvaluateAndShowSpaceship with frames < 0, from
 * its first copy of the port to the window, 1070:0DBD, to its return or the launch) */
int pdos_space_waiting(void);
/* the core's Launch button while pdos_space_waiting, 0 none */
uint16_t pdos_space_launch_wnd(void);
/* extension D7l2: 1 while the DOS arrival shows on page 0 (row 130 ready) */
int pdos_space_arrive_shown(void);
/* the arrival's window then (the arrival's dialog 148, or the palace window for another civilization's ship), 0
 * none (the I-wait rows' class-X window, pdos_adapt.c) */
uint16_t pdos_space_arrive_wnd(void);
/* 1 while the DOS pointer is hidden by the arrival (R:0238:073B before O2:0BD7; nothing shows it there) */
int pdos_space_pointer_hidden(void);
/* the step log (the sequencer's timeline.log sink, pdos_seq.c): "space" (arg the opener's row: 78 from World >
 * Spaceships, else 102; dos O18:0000), "space_launch_label" (O18:0AA8), "space_end" (arg the exit kind, O18:016D);
 * the slots' cycle_setup, cycle_start and cycle_stop steps on the screen's own timeline (sequence 3); extension D7l2:
 * "space_stars" (arg the frames per step, O18:0AF3: DOS's star motion starts), "arrive" (arg the arriving civ,
 * O2:0BD7), "arrive_pan" (O2:10D7, the pan's first step), "arrive_rest" (arg the columns drawn, O2:119F),
 * "arrive_spacest" (O2:11FF) or "arrive_sad" (O2:1356), "arrive_shown" (O2:1277 or O2:1376), "arrive_chunk"
 * (arg the chunk, O2:13BE), "arrive_wait" (O2:146C), "arrive_end" (arg the exit kind, R:0238:0792); the fades
 * and the six slots' steps on the arrival's own timeline (sequence 3) */
void pdos_space_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosSpaceDiag {
    uint32_t opens;                  /* spaceship screens shown */
    uint32_t ends;
    uint32_t parts;                  /* part shapes drawn */
    uint32_t masses;                 /* mass shapes drawn */
    uint32_t frames;                 /* unconnected-part frames drawn */
    uint32_t tile_unknown;           /* a DrawTile on the port that names no part */
    uint32_t labels;                 /* LAUNCH labels drawn */
    uint32_t erases;                 /* the core's erase of its Launch button's place dropped */
    uint32_t star_frames;            /* star updates (copies after AnimateSpaceshipStarfield) */
    uint32_t stars;                  /* stars drawn */
    uint32_t stars_hidden;           /* stars not drawn (their DOS pixel not 0) */
    uint32_t copies;                 /* port-to-window copies shown on page 0 */
    uint32_t holds97;                /* a ProcessCity row held ready while the screen was open */
    uint32_t absorbed;               /* core drawings on the claimed surfaces dropped (pixels, tile bits) */
    uint32_t pic_missing;            /* DOCKER.PIC or a record not available */
    uint32_t unread;                 /* the core's state unreadable at use */
    /* extension D7l2 */
    uint32_t star_moves;             /* DOS star frames of the motion where the core's stars stand */
    uint32_t arrivals;               /* DOS arrivals shown */
    uint32_t arrive_ends;
    uint32_t pan_steps;              /* pan columns drawn */
    uint32_t core_steps;             /* the core's first-loop steps seen (CopyPortToWindow 11D8:0517) */
    uint32_t chunks;                 /* text chunks drawn (the pan's and the rest's) */
    uint32_t polls;                  /* the core's second-loop steps seen (PollMouseClick 11D8:07DB) */
    uint32_t arrive_absorbed;        /* core drawings and copies on the arrival's windows dropped */
    uint32_t arrive_missing;         /* a picture or the text section not available */
    uint32_t arrive_bitmaps;         /* the arrival's port bitmaps declined (no shadow) */
    uint32_t ega_slots;              /* OPT-GFX-EGA-06: a screen's or the human arrival's slots left out (EGA) */
    uint32_t lines98;                /* OPT-GFX-PC98-06: the PC-98's one-pixel lines drawn */
} PdosSpaceDiag;
const PdosSpaceDiag *pdos_space_diag(void);
/* "space opens .. ends .. ..." */
const char *pdos_space_diag_line(void);

#endif /* PDOS_SCN_SPACE_H */
