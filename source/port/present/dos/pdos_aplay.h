/*
 * pdos_aplay.h - the class A elements of the play screen: the small map, the Status window with its unit panel
 * (extension D6e; design docs/verify/ext-d1-draft-B.md 12.1..12.4, B 2's `pdos_play.c`).  The module is named
 * pdos_aplay ("A-canvas play") because pdos_pal.h already uses the pdos_play_* names for the play palette; its
 * public names are pdos_aplay_*.  Both elements keep the Windows windows and positions and draw DOS art, the DOS
 * font and the play palette (PROF rows 132, 136, 138, 139) on the A canvas (pdos_compose.h), clipped to their
 * window's visible client region; the captions, frames and scroll bars stay Windows (12.4, class W).
 *
 * The small map (12.2, row 139).  The macros DrawSmTiles 1210:09B4, RedrawSmMap 1210:073F and PlotSmMapSquare
 * 1210:07AE (owner "aplay", DROP, the DOS rule set) bracket the core's drawing to the small-map client.  At the
 * exit of DrawSmTiles the module reads the core's state that DrawSmTiles itself just read (g_tileVisibility
 * 13E8:000A with g_mapViewerCivMask 1408:00CC, GetTerrainType 1110:16C0's terrain through g_lpScreenBuffer
 * 1420:B394 and g_terrainByMapColor 12D8:0000, g_cities 1420:54FC, g_humanPlayer 12D8:4300, g_smMapScale
 * 1410:0000, g_smMapViewFrame 1420:B3CC, g_mapViewLeft/Top 1330:4010/400E) and draws, one DOS pixel per square at
 * the core's scale and geometry (the image positioned so the view origin lies at the frame origin, its wrap copy):
 * never seen colour 0, ocean colour 1, land colour 2 (OB6, R:0866:034C..0376); a city of the core's set (status not
 * FFh, a known size or the human's) in its owner's main colour DGROUP:1946 (R:1AEA:17FF); the bevel
 * R:1D05:0A66(0, 0, w - 1, h - 1, 15, 8) at the client's edges; the view frame (D's P9: the core's columns and rows)
 * as a colour-15 outline R:1D05:0A05 one DOS pixel outside the core's frame (at map zoom -1 and +1 outside the
 * area the main map window shows, with its east-west wrap copies, as the Windows World Map's: extension MZW);
 * colour 0 outside the image.
 * PlotSmMapSquare's exit plots one square in the DOS colour of the core's (EGA 6 land 2, EGA 1 ocean 1, EGA 15 15).
 *
 * The Status window (12.3, rows 136 and 138).  The macros RedrawStatusWindow 1218:0801, DrawStatusCivPanels
 * 1088:13D5, DrawMiniPalace 1088:1A82 and DrawUnitInfoPanel 11F0:468C (DROP, the DOS rule set) bracket the core's
 * drawing; what the core draws into g_statusBackPort 12D8:4580 is captured: the texts of its TEXTOUTs (the
 * population, year, treasury and rates lines; the unit panel's lines), the mini palace's DrawTile 11A8:0CB1 handles
 * by slot and the status icons' handles.  At the exit of each of the three panel functions the captured model is
 * committed and the element drawn in the DOS layout of Choice B18 at 2x from the client's top-left: the status panel
 * DOS (0, 58, 80, 39) at (0, 0), the unit panel DOS (0, 97, 80, 103) at (0, 39) extended to the bottom, the texture
 * elsewhere; lines and icons by provenance (pdos_prov), the DOS static words from DGROUP (OFFSETS.md
 * UNIT_VETERAN, UNIT_END_TURN).  The stack shapes follow the core's stack ring (rule 1) in the DOS geometry
 * (R:0403:43D2..44F4).
 *
 * The return to the map (draft B 5.5 item 2, decision 5): at the entry of RestoreMapAfterDialog 1208:14D5 the play
 * palette becomes SP256.PAL with entries 128..255 from back<g><a|m>.pal (R:0238:1BEB; OB1: g from the human's
 * g_government 12D8:3B8A as GetCourtStyle 1160:3487 selects it, `m` after advance 14h), keeping the slots' cycling
 * positions (R:1DC4:0626 restarts them without a capture, the D6c review's R3; pdos_pal.h pdos_play_back).
 *
 * Extension D7n (row 110, BRIEF-d7 decision 11; SCENES-PLAY 7.5; DOS-PROFILE P8, T16, E16): the nuclear explosion
 * AnimateNuclearExplosion 11B8:0C3D (DOS O22:0967).  Each core frame (its DrawTile at 11B8:0E73) shown at its
 * CopyPortToWindow to the map window (11B8:0E91) is NUKE1.PIC's cell (O22:099F..09E1: 44 x 44 at (45 (i mod 7) + 1,
 * 45 (i div 7) + 1)), n below 28 else 21 + n mod 7, at 2x with index 0 transparent at that call's rectangle in the
 * map client: an element of the A canvas (PDOS_APLAY_NUKE_ID, over the map element).  The first frame shown applies
 * NUKE1's palette to the play palette (G#28, the whole A frame); at the exit the element goes and the play palette
 * returns as R:0238:1BEB (pdos_fx.h PDOS_EXIT_1BEB: faded in from the scene's DAC).  Two DROP macros (the DOS rule
 * set) on the function bracket the scratch port's bitmap S and the map window Wn: the core's frames and copies reach
 * no DOS map shadow (the DOS screen's rectangle is restored after each frame, O22:0A9A..0AB3).  P8 (the core's
 * picture 90h) is never shown.
 *
 * P0: reads only through the query (w16q_* under the observer, nothing without it), writes presentation memory
 * only, draws no random number.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_APLAY_H
#define PDOS_APLAY_H

#include <stdint.h>

#include "frame.h"
#include "pdos_compose.h"
#include "pdos_mach.h"

struct ObsEvent;
struct ObsProbe;

/* ---- the queries, injectable for tests ------------------------------------------------------------- */
typedef struct PdosAplayWnd {
    uint8_t shown, iconic;             /* the window and its ancestors visible; minimised */
    int32_t cx, cy, cw, ch;            /* the client's screen origin and size */
    int nvis;                          /* the client's visible region, screen coordinates; -1: too many */
    PresentRect vis[PDOS_CLIP_MAX];
    int nexcl;                         /* drawn on the screen over the windows (menus' popups, the outline) */
    PresentRect excl[PDOS_EXCL_MAX];
} PdosAplayWnd;
typedef struct PdosAplayQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    int (*wnd)(uint16_t hwnd, PdosAplayWnd *out);              /* 1, or 0 for no such window */
    /* a global block by handle: 1 with its base and size, or 0 */
    int (*block)(uint16_t h, uint32_t *base, uint32_t *size);
    /* extension DBL: 1 while a modal loop of the host holds the core's loop (a menu tracked: w16q_menu_state; a window
     * moved or sized: w16q_sys_track) */
    int (*modal)(void);
} PdosAplayQ;
void pdos_aplay_set_query(const PdosAplayQ *q);       /* NULL: the default; members left NULL keep theirs */

/* ---- the run ------------------------------------------------------------------------------------- */
/* Registers the macros (owner "aplay"), forgets the models and removes the elements.  Called by the profile's
 * reset after the shadow engine's and the composition's resets. */
void pdos_aplay_reset(void);
/* R:0238:1BEB (OB1): the play palette, SP256.PAL with the government's BACK<g><a|m>.PAL over entries 128..255, unless
 * the play palette already shows it (the return trigger; unit MACB1: also at the first play state after a load) */
void pdos_aplay_palette_back(void);
/* draft B 2.1 step 4: the TEXTOUTs into the Status back port inside the panel functions */
void pdos_aplay_on_event(const struct ObsEvent *e);
/* entry (step 6, after the shadow engine): the captures; exit (step 3, after the engine's leaves): the models
 * committed and the elements drawn; RestoreMapAfterDialog's entry: the play palette's return */
void pdos_aplay_on_probe(const struct ObsProbe *p);
/* every core present: the elements placed at their windows' clients, clipped to the visible regions */
void pdos_aplay_present(void);
/* Cached placement readiness for the expected visible HUD pieces (bit0 small
 * map, bit1 Status). No query or drawing occurs here. */
int pdos_aplay_ready(unsigned expected);
/* extension DBL (pdos_ublink.h): every presentation tick (the profile's advance, visible or not): the blink's phase on
 * the DOS game's own clock at now_us; a change draws the small-map pixel or "End of Turn".  BlinkActiveUnitUntilInput's
 * entry starts the clock with phase A (pdos_aplay_on_probe), its exit or its exit's DrawUnit 11C0:11DA ends it with
 * phase B; the core's own blink drawing (PlotSmMapSquare at 11C0:100F and 11C0:1140, the TEXTOUTs at 11C0:1049 and
 * 11C0:117A) is ignored meanwhile. */
void pdos_aplay_advance(uint64_t now_us);
/* extension MZW (rebase): the map side's zoom area (pmap_smrect.c, the same geometry as the Windows World Map's
 * rectangle): on, the area [l, r) x [t, b) on the small map's client that the main map window shows at -1 or +1,
 * outlined instead of the core's frame; off (level 0, no World Map drawn): the core's frame.  A change redraws the
 * element (the next frame shows it). */
void pdos_aplay_set_zoom_area(int on, int32_t l, int32_t t, int32_t r, int32_t b);

/* ---- the models and their drawing (pure; tests) ---------------------------------------------------- */
#define PDOS_APLAY_SM_W 80
#define PDOS_APLAY_SM_H 50
typedef struct PdosAplaySm {
    uint8_t valid;
    uint8_t img[PDOS_APLAY_SM_H][PDOS_APLAY_SM_W];   /* DOS colours, one per square */
    int16_t scale;                             /* g_smMapScale: 1 or 2 */
    int16_t fl, ft, fr, fb;                    /* g_smMapViewFrame (client pixels) */
    int16_t view_left, view_top;               /* g_mapViewLeft, g_mapViewTop */
    /* ---- extension MZW (rebase): at map zoom -1 and +1 the frame outlines the map window's area instead ---- */
    uint8_t zoomed;
    int16_t zl, zt, zr, zb;                    /* that area on the client, [zl, zr) x [zt, zb) (pmap_smrect.c) */
    /* ---- end of extension MZW ---- */
    /* OPT-GFX-PC98-05: the PC-98 driver's World Map (docs/pc98-graphics-record.md 4.7): a DOS colour v drawn as
     * BASE.PIC's D:1AE2[v] (PDOS_P98_MAP_DAC + it), a value from 16 (a city's D:1A2A[owner]) as it is; the bevel
     * 2243:0A20(14, 15) and the view frame 2243:09B8 in colour 14, one pixel wide */
    uint8_t p98;
} PdosAplaySm;
/* The small map's client (dst: cw x ch device pixels, DOS indices) drawn whole from the model */
void pdos_aplay_sm_render(PdosSurf *dst, const PdosAplaySm *m);
/* PlotSmMapSquare's square (x, y) in DOS colour c on dst, at the model's geometry (1210:0834..08E9) */
void pdos_aplay_sm_plot(PdosSurf *dst, const PdosAplaySm *m, int16_t x, int16_t y, uint8_t c);
/* the DOS colour of a core small-map colour: ega is the EGA index whose system colour the core passed (-1: none);
 * ocean the square's terrain is ocean (the fallback) */
uint8_t pdos_aplay_sm_colour(int ega, int ocean);

#define PDOS_APLAY_LINES 12
#define PDOS_APLAY_TEXT 64
#define PDOS_APLAY_STACK 128
typedef struct PdosAplayStatus {
    uint8_t valid;
    int16_t peace;                             /* g_peaceTurns 12D8:38F0 */
    uint8_t nlines;                            /* the TEXTOUTs in order: (population,) year, treasury */
    char line[3][PDOS_APLAY_TEXT];
    uint16_t palace[9];                        /* the DrawTile handle of each slot, 0: none */
    uint16_t research, warming;                /* the status icons' handles, 0: none */
    uint8_t research_k, warming_k;             /* OPT-GFX-PC98-05: their places in g_statusIconShapes [0..3], [4..7] */
} PdosAplayStatus;
typedef struct PdosAplayUnitIcon {
    int8_t type;
    uint8_t flags;                             /* the unit record's +0 */
    uint8_t goto_x;                            /* +6, FFh: no GoTo */
    uint8_t domain;                            /* g_unitTypes[type].domain (+2) */
} PdosAplayUnitIcon;
typedef struct PdosAplayUnit {
    uint8_t valid;
    int16_t civ, unit;                         /* DrawUnitInfoPanel's arguments; civ -1: blank */
    int16_t human;
    uint8_t veteran;                           /* the unit's flag 20h */
    uint8_t nlines;                            /* the core's lines, in order */
    char line[PDOS_APLAY_LINES][PDOS_APLAY_TEXT];
    uint8_t ngarrison;                         /* the city's stored units first (fortified dummies) */
    PdosAplayUnitIcon garrison[2];
    uint16_t nstack;                           /* the other units of the stack ring, in the core's order */
    PdosAplayUnitIcon stack[PDOS_APLAY_STACK];
    uint8_t eot_colour;                        /* "End of Turn"'s colour: 0, or 7 in the blink's phase A (DBL) */
} PdosAplayUnit;
/* The DOS column (dst: DOS resolution, at least 80 wide) drawn whole from the two models; m: the machine whose
 * page 2 the texture copies (pdos_ma).  OPT-GFX-PC98-05: a surface of k 2 (the PC-98 driver's column, twice DOS's
 * size) gets the PC-98 program's column instead (docs/pc98-graphics-record.md 4.7): flat colour 2 panels with the
 * bevel 2243:0A20(2, 15), the PC-98's colours, palace slots 1..8, the bulb and the disc of BASE2.SPC, the unit marks
 * of 2016:0F12; m unused there */
void pdos_aplay_status_render(PdosSurf *dst, PdosMach *m, const PdosAplayStatus *st, const PdosAplayUnit *u);

/* ---- diagnostics and test seams ---------------------------------------------------------------------- */
typedef struct PdosAplayDiag {
    uint32_t sm_draws, sm_plots, sm_hidden;    /* DrawSmTiles exits drawn, PlotSmMapSquare exits, hidden skipped */
    uint32_t status_draws;                     /* status element drawn (panel function exits) */
    uint32_t texts, texts_dropped;             /* TEXTOUTs captured; past a model's room */
    uint32_t tiles_palace, tiles_icon;         /* DrawTile entries captured */
    uint32_t blinks;                           /* "End of Turn" blink TEXTOUTs outside the brackets */
    uint32_t pal_back, pal_same, pal_none;     /* palette returns applied, unchanged, no file */
    uint32_t pal_ega;                          /* OPT-GFX-EGA-04: returns on EGA (R:0238:1C93: nothing) */
    uint32_t bad_read;                         /* reads that failed */
    uint32_t elem_sets, elem_removes;
    uint32_t zoom_sets;                        /* extension MZW: zoom areas set (pdos_aplay_set_zoom_area) */
    /* ---- extension DBL ---- */
    uint32_t blink_starts;                     /* BlinkActiveUnitUntilInput entries that started the DOS clock */
    uint32_t blink_phases;                     /* phases drawn (the start's A, each change, the end's B) */
    uint32_t blink_core;                       /* the core's own blink plots and TEXTOUTs ignored */
    /* ---- extension D7n ---- */
    uint32_t nukes;                            /* AnimateNuclearExplosion entries */
    uint32_t nuke_frames;                      /* frames shown (the cells drawn) */
    uint32_t nuke_palettes;                    /* NUKE1's palette applied */
    uint32_t nuke_returns;                     /* the play palette's returns at the exits (R:0238:1BEB) */
    uint32_t nuke_pic_missing;                 /* a frame not shown: NUKE1.PIC not in the store */
    uint32_t nuke_unread;                      /* a frame not shown: its rectangle unreadable */
} PdosAplayDiag;
const PdosAplayDiag *pdos_aplay_diag(void);
const PdosAplaySm *pdos_aplay_sm(void);
const PdosAplayStatus *pdos_aplay_status(void);
const PdosAplayUnit *pdos_aplay_unit(void);
const PdosSurf *pdos_aplay_sm_surf(void);              /* NULL before the first drawing */
const PdosSurf *pdos_aplay_status_surf(void);
/* extension D7n: the explosion's element (a private id, outside the window and menu handles: pdos_reskin.h's) and its
 * surface (one cell, DOS resolution; NULL before the first frame) */
#define PDOS_APLAY_NUKE_ID 0xFF30u
const PdosSurf *pdos_aplay_nuke_surf(void);
/* extension D7n: the counters as one line "aplay sm_draws N .. nuke_unread N" (the harness's presentation-diag.log) */
const char *pdos_aplay_diag_line(void);
/* the back<g><a|m>.pal file id (pdos_registry.h PDOS_F_BACK*_PAL) for a government and the modern variant, -1 when
 * the DOS data has no such file */
int pdos_aplay_back_file(int government, int modern);

#endif /* PDOS_APLAY_H */
