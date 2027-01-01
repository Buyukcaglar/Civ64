/*
 * pdos_scn_cityview.h - the DOS city view, the founding scene and the city animations (extension D7e;
 * docs/verify/BRIEF-d7.md unit D7e, decisions 3 and 9, ruling 6; docs/dos/SCENES-PLAY.md 7.2, 7.3, 7.4;
 * DOS-PROFILE.md rows 88, 97, 109, 111..113 and 25, P16..P25, T8..T15, E19, E20, 1.7.2 I-wait).
 *
 * The renderer of three DOS scenes, drawn on the N canvas (pdos_mn) from the core's state while the core runs its
 * Windows counterparts (read through the query only; no core call, no random number, presentation memory only: P0):
 *   - the city view O19:0000(city, mode) (SCENES-PLAY 7.2; ShowCityView 11B0:0000, rows 88, 97 and 25).  The core
 *     generates the layout as O19:0000 does (the 19 x 12 grid, index 12 gx + gy, seeded by the name's sum: the DOS
 *     generator reseeds the shared C stream; the core's draws are the core's and are not repeated here), so the grid
 *     is read from ShowCityView's frame ([bp-110h], the frame's BP the entry probe's arg_base - 6) at the core's copy
 *     into the view's window (CopyPortToWindow 11B0:10F9), and drawn with the DOS cells:
 *       HILL.PIC on page 1 (O19:0913), the big wonders 1, 3, 7 and 15 (O19:0923..09DC: the far table [DGROUP:6444],
 *       registry WONDER_RECTS, decision 9), the walls (O19:09DF..0A2D), every grid cell in rows of gx (O19:0AFA..0C9A:
 *       roads with the DOS road mask from the direction steps DGROUP:1882 / 18E4, registry DIR_DX / DIR_DY; houses
 *       of CITYPIX1.PIC; buildings of CITYPIX2/3.PIC; wonders of WONDERS/WONDERS2.PIC), the coast (O19:0CAA..0D0C),
 *       the 1000h improvement (O19:0D0F..0D64), the name and year in font 6 (O19:0D7A..0DEC) or the pending message
 *       box (O19:0DF1..0E0B), all with the core's strings (ruling 6);
 *     then page 0 black, the HILL.PIC palette (not for mode -3), page 1 to page 0 (O19:0E47..0E91); mode -3: the
 *     HILL.PAL fade-in R:0000:04AA(15) (O19:0EB9, 90 frames, TX); the cycling slot 4 (40h..4Fh, rate 15, O19:0ED8,
 *     TX); mode -1: the citizens O19:111F(city, 18h, 8Ch, 100h) on page 0; mode >= 0 (the new improvement left out of
 *     the first pass): 60 frames (O19:0F3D), then page 1 again with it and G#10 DissolveToScreen(1, 10) (O19:0E3C,
 *     TX); mode -2 (before an animation): the cycling stopped at once (O19:0FE6), no wait.  The end (decision 3):
 *     the view's window destroyed (GR_DialogClose 11B0:114B, or the animation's): page 0 black (O19:0FC7), then
 *     R:0238:1BEB (O19:0FCF): to the play frame the exit kind 1BEB (the play palette faded in from the DAC the view
 *     left, which the N machine keeps); back to the DOS city screen (the view entered over it: row 97 ready below
 *     row 88, past the city window's row 25) the fade's end at once (inferred: the fade runs over the black page 0
 *     before the screen is drawn again), the play palette in the N DAC, and no exit kind (the city screen's own end
 *     gives it, pdos_scn_city);
 *   - the founding scene O22:0EAF(city) (SCENES-PLAY 7.4; ShowCityFoundedAnimation 11B8:14E5, row 109): at the
 *     core's first copy (11B8:16D7) page 0 black, the HILL.PIC palette, HILL.PIC on page 0, the core's caption
 *     centred at (160, 4) in font 6 colour 0 (O22:0FC9), the strip (0, 120, 320 x 40) saved; at the core's k-th
 *     step copy (11B8:1818) the step x = 50h + k - 1 (the core's DI, O22:1007..100E's x): the strip restored, the
 *     four SETTLERS.PIC cells (k + x) & 3 at (x + 13k, 120 + (10k & 15)) (O22:1042..107F), the strip to page 0; the
 *     core's window closed (11B8:18A2): the fade to black R:0000:04D4(10) (O22:10FC, 60 frames, TX); then the city
 *     view (-3) fades in after it (one timeline), or, when the core shows no view (a key was pending, O22:1109),
 *     the founding's end: the fade cut short at its end (black), page 0 black and R:0238:1BEB (O22:1123..113E);
 *   - the animations O19:167B (invaders), O19:18C1 (riot), O19:1AE1 (celebration) (SCENES-PLAY 7.3; rows 111..113)
 *     over the view (-2) the core showed before them: the lower half of page 0 saved (O19:17C7), each core frame
 *     (its CopyPortToWindow 11B0:1EEF, 22BF, 2615; TC: the core's pace) the half restored, the figures drawn with
 *     G#6 at the DOS places and cells, the half to page 0.  The DOS counter (x) follows the core's position
 *     (DI * 10 / 16: the core's DI is the DOS counter in the core's 16/10 coordinates); the figures, their spacing,
 *     cells, y and visibility test are the listing's.  The picture is the core's (its GR_PicRead id, P22..P24); DAC
 *     FDh = (3, 3, 3) for the invaders (O19:1698, E20).  The end: the core's own exit, the exit kind R:0238:1B44.
 *   - the shadow owner "cityview" (B 7.5) claims the scenes' dialog-148 windows and their ports' bitmaps (the view
 *     port g_cityViewPort, the animations' and the founding's work ports; at the device resolution, so that the
 *     tiles cut from them get no shadow): every core drawing and copy on them is absorbed (the DOS scenes are drawn
 *     here); pdos_replay draws nothing there (pdos_cityview_owns);
 *   - the rows: 88 and 25 ready from the view's first draw (from its entry when an N scene shows below it, so that
 *     page 0 keeps what it shows until the view is drawn, as DOS's screen does), 109 from the founding's first
 *     draw, 111..113 from the animation's entry; each restored at its end.
 * The pointer: hidden through the founding (O22:0ED2 .. O22:1143, the view after it included) and through an
 * animation (O19:16A5 .. 18A2, 18CD .. 1AC7, 1B74 .. 1C89); the view alone does not hide it.
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory only; no
 * random number (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_CITYVIEW_H
#define PDOS_SCN_CITYVIEW_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_pic.h"

struct ObsEvent;
struct ObsProbe;
struct PdosLogStep;
struct PdosShadow;

#define PDOS_CV_GX 19                /* the grid: 19 columns (gx) */
#define PDOS_CV_GY 12                /* 12 rows (gy); cell (gx, gy) at 12 gx + gy (O19:0A57, 11B0's [bp-110h]) */
#define PDOS_CV_CELLS (PDOS_CV_GX * PDOS_CV_GY)
#define PDOS_CV_WONDERS 22           /* the far table's entries (0 unused): O19:1606 converts 1..21 */
#define PDOS_CV_DIRS 9               /* DGROUP:1882 / 18E4: the readers here use 1..8 */
#define PDOS_CV_BUILT_WAIT 60        /* O19:0F39: R:0182:0134(3Ch) */
#define PDOS_CV_DISSOLVE 10          /* O19:0E34: G#10(1, 0Ah) */
#define PDOS_CV_FADE_IN 15           /* O19:0EB5: R:0000:04AA(0Fh, BDEE) */
#define PDOS_CV_FOUND_FADE 10        /* O22:10F8: R:0000:04D4(0Ah, 0, 0, 0) */

/* ---- the queries, injectable for tests ------------------------------------------------------------------------- */
typedef struct PdosCityviewQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    const PdosPic *(*pic)(int file);                           /* a DOS picture of the store, NULL none */
    uint16_t (*u16)(int table, uint32_t i);                    /* the registry's tables (pdos_table_u16) */
} PdosCityviewQ;
void pdos_cityview_set_query(const PdosCityviewQ *q);  /* NULL: the default; members left NULL keep theirs */

/* ---- the listing's rules (pure) ---------------------------------------------------------------------------------- */
/* a cut of a DOS picture: the file (PDOS_F_*) and the rectangle G#2 grabs from it */
typedef struct PdosCvCut {
    int file;                        /* -1: none */
    int16_t x, y, w, h;
} PdosCvCut;
/* O19:1606: the far table's rectangle of wonder w (1..21) as (x, y, w, h): t[] the 88 words of [DGROUP:6444] as the
 * file holds them; when entry 1's third word is above 300 (es:[0Ch] > 12Ch, signed) every entry 1..21 holds
 * (x1, y1, x2, y2) and becomes (x1, y1, x2 - x1 + 1, y2 - y1 + 1).  0 outside 1..21 */
int pdos_cityview_wonder_rect(const uint16_t t[4 * PDOS_CV_WONDERS], int w, int16_t r[4]);
/* the wonder's picture (O19:1563..15C2): WONDERS2.PIC when bit w of 808Ah is set (wonders 1, 3, 7, 15), else
 * WONDERS.PIC */
int pdos_cityview_wonder_file(int w);
/* O19:0977..09CF: the place of big wonder w (its bit in 808Ah) from its rectangle r: x = r.x + (r.x < 10 ? -1 : 2)
 * + (w == 3 ? 50h : 0), y = 0 for w <= 7, else r.y - 6 */
void pdos_cityview_big_wonder_pos(const int16_t r[4], int w, int16_t *x, int16_t *y);
/* O19:137F's cuts: house slot (b, a) = DGROUP:817A + 8b + 2a (O19:102E): CITYPIX1.PIC (64b + 1 + 32 (a & 1),
 * 1 + 32 (a >> 1), 31, 31) for 4b + a < 20; the slots after them are the building slots (DGROUP:81A2 + 2i,
 * i = 4b + a - 20) */
int pdos_cityview_house_cut(int b, int a, int pix3, PdosCvCut *c);
/* building slot i (0..22; DGROUP:81A2 + 2i): CITYPIX2.PIC, or CITYPIX3.PIC when the owner knows advance 25h (pix3),
 * (50 (i / 4) + 1, 50 (i & 3) + 1, 49, 49) (O19:14FB..1536); 0 for another i (no slot is loaded there) */
int pdos_cityview_building_cut(int i, int pix3, PdosCvCut *c);
/* road slot i (0..15; DGROUP:6880 + 2i): CITYPIX1.PIC (24 (i & 7), base + 8 (i / 8), 24, 8), base 51h when the owner
 * knows advance 3Ah (alt), else 41h (O19:1430..1494) */
int pdos_cityview_road_cut(int i, int alt, PdosCvCut *c);
/* O19:0B0D..0B88: the road mask of cell (gx, gy): for the directions 1..8 (dx, dy the DOS steps) the neighbour at
 * column gx + dx[d] + (even gy: dy[d] > 0 ? -1 : 0; odd gy: dy[d] < 0 ? 1 : 0) and row gy + dy[d]; at every odd d
 * the mask is shifted right once and takes 8 when that neighbour is a road (-2).  The neighbour is the byte at the
 * linear index 12 column + row (O19:0B37..0B46, unbounded: a row past 0..11 reads the next column's cell, as DOS
 * does); an index outside the grid is taken as -1 (DOS reads the frame's neighbouring bytes there; inferred: no
 * layout places a road at the edge) */
int pdos_cityview_road_mask(const int8_t grid[PDOS_CV_CELLS], int gx, int gy, const int16_t dx[PDOS_CV_DIRS],
                            const int16_t dy[PDOS_CV_DIRS]);
/* one grid cell's drawing (O19:0BA9..0C93), in the order of the listing */
enum PdosCvKind {
    PDOS_CV_NONE = 0,                /* nothing (-1, 0Fh, the improvement left out, a value with no slot) */
    PDOS_CV_ROAD,                    /* G#32 road slot `slot` (the mask) at (x, y) */
    PDOS_CV_HOUSE,                   /* G#32 house slot (b, a): `slot` = 4b + a */
    PDOS_CV_BUILDING,                /* G#6 building slot `slot` */
    PDOS_CV_WONDER                   /* G#32 wonder `slot` */
};
typedef struct PdosCvCell {
    uint8_t kind;                    /* PdosCvKind */
    int16_t slot;
    int16_t x, y;                    /* the DOS place on page 1 */
    uint8_t bad;                     /* 1: a value the listing would draw from no slot (counted, not drawn) */
} PdosCvCell;
/* the cell at (gx, gy) of `grid` for the view of `city` with `mode` (the improvement left out when mode >= 0:
 * a building value mode + 0Eh or a wonder value mode + 28h, O19:0C61..0C7C); rects[w] the wonders' rectangles
 * (pdos_cityview_wonder_rect, NULL rows skipped: h 0) for the wonder's y (O19:10E2..10FA).  Places: house
 * (16 gx + 8 (gy & 1), 8 gy + 1Ah) (O19:102E); road (16 gx + 8 (gy & 1) - 5, 8 gy + 32h) (O19:0FF4); building
 * (clamp(16 gx + 8 (gy & 1) - 9, 0, 999), 8 gy + 10h) (O19:106C); wonder (the same x, 8 gy - h + 4Ch - 0Ah)
 * (O19:10B9..10FA).  A stub road (mask 0) precedes a -1 cell when gx > 2, the cell to its left is not -1 and
 * gx + gy is odd (O19:0BC1..0BEC): `stub` gets it (NULL allowed) */
void pdos_cityview_cell(const int8_t grid[PDOS_CV_CELLS], int gx, int gy, int city, int mode,
                        const int16_t dx[PDOS_CV_DIRS], const int16_t dy[PDOS_CV_DIRS],
                        const int16_t rects[PDOS_CV_WONDERS][4], PdosCvCell *out, PdosCvCell *stub);
/* O19:111F's citizens: the cells (POP.PIC, 34 x 50 at (35 i + 1, 1 or 52): 1 when the human player knows advance
 * 23h) and their x from x0 with the pitch (width / size when 12 size > width, else 12): happy 0 + (i & 1), a gap
 * of 8 after them when any, content 2 + (i & 1), a gap of 8 when any, unhappy 4 + (i & 1), always a gap of 12, the
 * specialists 5 + their type (R:0D12:6DA1: two bits each from the city's +14h, 1 from the ninth).  happy and
 * unhappy are clamped to 0..size and both lowered by one until their sum fits size - specialists (O19:11C0..124A).
 * Returns the count written (at most `max`) */
typedef struct PdosCvCitizen {
    int8_t cell;                     /* 0..8 */
    int16_t x;
} PdosCvCitizen;
int pdos_cityview_citizens(int size, int happy, int unhappy, int spec, uint16_t spec_types, int x0, int width,
                           PdosCvCitizen *out, int max);
/* the founding's step x (50h..77h): figure k (0..3) cell (k + x) & 3 at (x + 13k, 120 + (10k & 15)) (O22:1042..107F) */
void pdos_cityview_found_figure(int x, int k, int16_t *fx, int16_t *fy, int *cel);
/* the animations (O19:167B, 18C1, 1AE1) */
enum PdosCvAnim { PDOS_CV_ANIM_NONE = 0, PDOS_CV_ANIM_INVADERS, PDOS_CV_ANIM_RIOT, PDOS_CV_ANIM_LOVE };
/* the core's picture id (GR_PicRead in 11B0:1B63, 1FAC, 237C; P22..P24): its DOS cut i (0..9), 0 for another id:
 * INVADERS.PIC (D10h) and INVADER2.PIC (D11h) 78 x 60 at (79 (i % 4), 61 (i / 4) + 2), INVADER3.PIC (D12h) 78 x 65
 * at (79 (i % 4) + 1, 66 (i / 4) + 1); RIOT.PIC (D0Eh) 78 x 63 at (79 (i % 4) + 1, 64 (i / 4) + 1), RIOT2.PIC (D0Fh)
 * 74 x 65 at (75 (i % 4) + 1, 66 (i / 4) + 1); LOVE1.PIC (D0Ch) and LOVE2.PIC (D0Dh) 78 x 65 at
 * (79 (i % 4) + 1, 66 (i / 4) + 1) */
int pdos_cityview_anim_cut(int pic_id, int i, PdosCvCut *c);
/* the DOS counter of core frame f (0-based) of animation `kind`: the core's DI (capture -80 + 8f, disorder
 * -76 + 8f, celebration 2A0h - 8f) * 10 / 16 */
int pdos_cityview_anim_counter(int kind, int f);
/* figure k of the animation at counter c and frame f: 1 when drawn (-48 < x < 320), its place and cell.  Invaders:
 * k 0..7 at (c - 48k, 84h), cell f % 10 (O19:1811..1855); riot: k 0..3 at (c + dx[k], dy[k] + 84h), cell
 * (f + 3k) % 10 (O19:1A23..1A7A); celebration: (c + 3 dx[k] / 2, dy[k] + 84h), the same cell (O19:1BDD..1C3C); dx, dy
 * DGROUP:4F42 / 4F4A (registry CITY_ANIM_DX / DY) */
int pdos_cityview_anim_figure(int kind, int c, int f, int k, const int16_t dx[4], const int16_t dy[4], int16_t *x,
                              int16_t *y, int *cel);
int pdos_cityview_anim_figures(int kind);                      /* 8 for the invaders, else 4 */

/* ---- OPT-GFX-PC98-04: the PC-98 edition's scenes (docs/pc98-graphics-record.md 4.6), PC-98 pixels ---------------- */
/* On the PC-98 driver's machine (PdosMach.p98) the three scenes draw the PC-98 program's (OVL19 1000:0000, 1622, 1816,
 * 1A08; OVL22 1000:0FB6): HILL.PIC at 640 x 400 with its palette (no HILL.PAL, no cycling, no grey FDh), every DOS
 * cut replaced by the whole sprite of the SPC file of the same name (WONDERS.PIC: WONDERS1.SPC; LOVE1/2.PIC: two
 * files of five), the fade root 1000:06A6 out and in around the view's first copy and in at the founding's start, no
 * 60-frame wait before the second pass, and no black page or R:0238:1BEB at the view's end (as DOS's EGA). */
typedef struct PdosCv98Spr {
    const char *file;                /* the sprite file ("CITYPIX1.SPC"); NULL: nothing */
    int16_t index;                   /* the sprite */
    int16_t x, y;                    /* its top-left corner, PC-98 pixels */
} PdosCv98Spr;
/* a DOS cell's sprite (pdos_cityview_cell; OVL19 1000:0DCD..126A): road CITYPIX1[slot + (alt ? 24h : 14h)], house
 * CITYPIX1[slot] (a slot of 20 and more is building slot - 20: the handle table D:9C98 runs on into D:9CC0, as
 * DOS's), building CITYPIX2/3[slot] (CITYPIX3 with pix3; slots 0..22), wonder w WONDERS1[w] (1..7) or WONDERS2[w - 8]
 * (8..21); at the DOS place doubled, 10 pixels lower (roads, houses, buildings) or 2 lower (wonders: 8Eh - 0Ah -
 * 2 (y2 - y1) against DOS's doubled 2 (4Ch - 0Ah - h)).  0 (file NULL) for no cell or a bad one */
int pdos_cv98_cell(const PdosCvCell *c, int pix3, int road_alt, PdosCv98Spr *out);
/* wonder w's sprite (as above) at (0, 0); 0 outside 1..21 */
int pdos_cv98_wonder(int w, PdosCv98Spr *out);
/* big wonder w (OVL19 1000:0000) at its place from DOS's rectangle r, the PC-98's far table [750E] taken as DOS's
 * doubled (inferred: it gives the listing's places w1 (264, 0), w3 (338, 0), w7 (1, 0), w15 (1, 22)): with R = 2 r,
 * x = R.x + (R.x < 10 ? -1 : 2) + (w == 3 ? A0h : 0), y = 0 for w <= 7, else R.y - 6 */
int pdos_cv98_big_wonder(const int16_t r[4], int w, PdosCv98Spr *out);
/* building slot i (0..22) of CITYPIX2/3.SPC at (x, y): the walls, the coast and pier, the 1000h row */
int pdos_cv98_slot(int i, int pix3, int32_t x, int32_t y, PdosCv98Spr *out);
/* OVL19 1000:1384(city, 30h, 118h, 100h): pdos_cityview_citizens' rules at the PC-98's numbers: x from 30h, the pitch
 * 256 / size when 24 size > 256 (the width 100h is not doubled), else 24, the gaps 16, 16 and 24.  A cell c is
 * POP.SPC[c] when the human player knows advance 23h, else POP.SPC[c + 9] */
int pdos_cv98_citizens(int size, int happy, int unhappy, int spec, uint16_t spec_types, PdosCvCitizen *out, int max);
/* the founding's step x (OVL22 1000:0FB6; x from 50h as DOS's, not doubled): figure k (0..3) SETTLERS.SPC[(x + k) & 3]
 * at (x + {0, 80, 40, 120}[k], 240 + {6, 0, 26, 20}[k]) */
void pdos_cv98_found_figure(int x, int k, int16_t *fx, int16_t *fy, int *cel);
/* the core's picture id's sprite for cel 0..9 (OVL19 1622, 1816, 1A08): INVADERS / INVADER2 / INVADER3 / RIOT /
 * RIOT2.SPC[cel]; LOVE1 / LOVE2.SPC[cel] for 0..4 and LOVE1B / LOVE2B.SPC[cel - 5] for 5..9; 0 for another id or cel */
int pdos_cv98_anim_sprite(int pic_id, int cel, PdosCv98Spr *out);
/* the PC-98 counter of the DOS counter c (pdos_cityview_anim_counter): invaders and riot 2c (the PC-98's 6f and
 * -60h + 6f against DOS's 3f and -30h + 3f), celebration 2c - 1A4h (1A4h - 6f against 1A4h - 3f: its range is not
 * doubled) */
int pdos_cv98_anim_counter(int kind, int c);
/* 1 when the PC-98's loop has ended at its counter c (invaders c >= 294h, riot c >= 334h, celebration c <= -30h: the
 * ends are not doubled): the screen keeps the last frame */
int pdos_cv98_anim_done(int kind, int c);
/* figure k at the PC-98 counter c and frame f: 1 when drawn (-60h < x < 280h); invaders k 0..7 at (c - 96k, 108h),
 * riot (c + dx[k], dy[k] + 108h), celebration (c + 3 dx[k] / 2, dy[k] + 108h), dx and dy DOS's (not doubled); the
 * cel as DOS's */
int pdos_cv98_anim_figure(int kind, int c, int f, int k, const int16_t dx[4], const int16_t dy[4], int16_t *x,
                          int16_t *y, int *cel);

/* ---- the run (pdos_profile.c) ---------------------------------------------------------------------------------- */
/* forgets the scenes and the counters; registers the shadow owner "cityview" */
void pdos_cityview_reset(void);
/* before the shadow engine's (the windows' creation and destruction) */
void pdos_cityview_on_event(const struct ObsEvent *e);
/* entries after the scene stack's push and the shadow engine's; exits after the replay's, before the pop */
void pdos_cityview_on_probe(const struct ObsProbe *p);
/* every tick: the timeline (the founding's fade, the view's fade-in, cycling, the 60 frames and the dissolve) */
void pdos_cityview_advance(uint64_t t_us);
/* 1 while one of the scenes runs (the founding, the view, an animation): the I-wait rows (pdos_adapt.c) */
int pdos_cityview_shown(void);
/* the scene's dialog-148 window while it exists, 0 none (I-wait's class X window) */
uint16_t pdos_cityview_wnd(void);
/* 1 while the DOS pointer is hidden (the founding, an animation) */
int pdos_cityview_pointer_hidden(void);
/* 1 for a shadow of the owner "cityview" (the replay draws nothing there: pdos_replay.c decide) */
int pdos_cityview_owns(struct PdosShadow *s);
/* the step log (the sequencer's timeline.log sink, pdos_seq.c): "cityview" (arg the mode; O19:0000),
 * "cityview_draw" (arg the pass; O19:0E47), "cityview_end" (arg the exit kind; O19:0FCF), "found" (arg the city;
 * O22:0EAF), "found_end" (arg the exit kind), "anim" (arg the kind; O19:167B, 18C1, 1AE1), "anim_end" (arg the frames
 * drawn); the timeline's own steps: "cityview_fade_in" (O19:0EB9), "cityview_cycle" (O19:0ED8), "cityview_built"
 * (O19:0F3D), "cityview_dissolve" (O19:0E3C), "found_fade" (O22:10FC) */
void pdos_cityview_set_log(void (*fn)(void *ctx, const struct PdosLogStep *s), void *ctx);

typedef struct PdosCityviewDiag {
    uint32_t views;                  /* ShowCityView sessions */
    uint32_t renders;                /* view passes composed on page 1 */
    uint32_t houses, roads, buildings, wonders;   /* cells drawn (big wonders, walls and coast included) */
    uint32_t cell_bad;               /* values the listing would draw from no slot (not drawn) */
    uint32_t citizens;               /* citizen cells drawn */
    uint32_t texts;                  /* the core's strings taken (name, year, message, caption) */
    uint32_t founds;                 /* founding scenes */
    uint32_t found_steps;            /* founding steps drawn */
    uint32_t anims;                  /* animations shown */
    uint32_t anim_frames;            /* animation frames drawn */
    uint32_t fades;                  /* fades started (the founding's, the view's) */
    uint32_t dissolves;
    uint32_t ends;                   /* scenes ended */
    uint32_t back_to_city;           /* views ended back to the DOS city screen (the play palette at once) */
    uint32_t absorbed;               /* core drawings and copies on the claimed surfaces */
    uint32_t pic_missing;            /* a picture or table the store does not give */
    uint32_t unread;                 /* the state unreadable at use */
} PdosCityviewDiag;
const PdosCityviewDiag *pdos_cityview_diag(void);
/* "cityview views .. renders .. ..." */
const char *pdos_cityview_diag_line(void);

#endif /* PDOS_SCN_CITYVIEW_H */
