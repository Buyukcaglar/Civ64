/*
 * pdos_prov.h - shapes and pictures by provenance (extension D6b; design docs/verify/ext-d1-draft-B.md 8.5;
 * DOS-PROFILE.md 2.2, 2.3).  The DOS counterpart of a core shape handle (a TileBlock HGLOBAL):
 *   - sheet shapes: at the exit of ExtractGameSpriteShapes 10E8:231F the handle tables of picture 200 are read
 *     once (g_mapSprites 1420:9350, g_terrainShapes 1420:972E, g_coastShapes 1420:95E2, g_roadRailShapes
 *     1420:96EC, g_riverShapes 1420:96AC, g_miniPalaceShapes 1420:9632, g_unexploredEdgeShapes 1420:962A,
 *     g_cityIconShapes 1420:933A, g_citizenShapes 1420:95D0, g_grasslandShieldShape 1420:96AA,
 *     g_improvementIcons 1420:98F4, g_statusIconShapes 1420:98E4, g_wholeTileShapes 1420:98AE,
 *     g_windowFrameShapes 1420:98C4) and each handle is mapped by PROF 2.2's rows S1..S23 to a (family, index)
 *     of E's shape store or to a page-2 rectangle of pdos_ma (the SP299 page-2 art E does not cut);
 *   - other cut shapes: TileExtract 11A8:05C7 (the cut of every ExtractScaledTile 1160:33FC and
 *     ExtractPictureTile2x 11E8:097C) gives at its exit the handle, its source port and device rectangle;
 *     GR_PicRead 10B8:079D's entry gives (port, picture id); a rule registered for the picture id
 *     (pdos_prov_rule, PROF 2.3's T1..T20, written by the D7 scene renderers) maps (picture, rectangle) to its
 *     DOS counterpart.  A cut without a rule removes the handle's entry (a new cut overwrites, 8.5).
 * A recoloured shape (ReplaceTileColor 11A8:022F) keeps its provenance (the DOS recolouring is the DOS rule).
 * TileDispose 11A8:00D1 has no probe (A's list): a disposed handle keeps its entry until a new cut or a sheet read
 * reuses it; a disposed handle is never drawn.  Picture 137 (EARTH) is never mapped (8.6).
 *
 * Reads only through the query (w16q_* under the observer, nothing without it); writes presentation memory
 * only (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_PROV_H
#define PDOS_PROV_H

#include <stdint.h>

#include "frame.h"
#include "pdos_mach.h"

struct ObsProbe;

enum { PDOS_PROV_NONE = 0, PDOS_PROV_SHAPE, PDOS_PROV_PAGE2, PDOS_PROV_FILE };
typedef struct PdosProvDos {
    uint8_t how;               /* PDOS_PROV_* */
    uint8_t family;            /* SHAPE: E's family (pdos_shapes.h PDOS_SH_*) */
    uint16_t index;            /* SHAPE: the index in that family */
    uint16_t file;             /* FILE: E's file id (pdos_registry.h PDOS_F_*) */
    int16_t x, y, w, h;        /* PAGE2 (page 2 of pdos_ma) and FILE: the rectangle */
    uint8_t row;               /* the PROF row: 1..23 for 2.2's S rows, 100 + n for 2.3's T rows; 0 none */
} PdosProvDos;

/* ---- the sheet tables (2.2) ---------------------------------------------------------------------- */
enum PdosProvTable {
    PDOS_PT_MAP_SPRITES = 0, PDOS_PT_TERRAIN, PDOS_PT_COAST, PDOS_PT_ROADRAIL, PDOS_PT_RIVER, PDOS_PT_PALACE,
    PDOS_PT_EDGE, PDOS_PT_CITY_ICON, PDOS_PT_CITIZEN, PDOS_PT_GRASS, PDOS_PT_IMPROVEMENT, PDOS_PT_STATUS,
    PDOS_PT_WHOLE, PDOS_PT_FRAME, PDOS_PT_COUNT
};
uint32_t pdos_prov_table_addr(int table);          /* the global's address (claude/src; core/gen/civ_layout.h) */
int pdos_prov_table_len(int table);                /* its handle count */
/* PROF 2.2: entry i of the table -> its counterpart (pure): 1, or 0 when the row names none (S11, S12 open;
 * entries no row lists) */
int pdos_prov_sheet(int table, int i, PdosProvDos *out);

/* ---- the cut-shape rules (2.3) ------------------------------------------------------------------- */
/* r: the device rectangle TileExtract cut from the picture's port; 1 with out set, 0: no counterpart */
typedef int (*PdosProvFn)(uint16_t pic, const PresentRect *r, PdosProvDos *out);
/* at init (the scene renderers' resets); -1 when the 16 rules are in use.  Picture 137 is never passed. */
int pdos_prov_rule(uint16_t pic_lo, uint16_t pic_hi, PdosProvFn fn);
void pdos_prov_rules_clear(void);
/* ---- extension D7a: a rule registered again (the same pictures and function) is kept once (returns 0).  PROF 2.3's
 * T1: the advisor portraits g_advisorShapes[n], cut by LoadAdvisors 10E8:31AA from picture 400 + GetCourtStyle (styles
 * 0..6) at device (538 + 105n, 161, 53 x 96), are the GOVT portraits of page 2 (160 + 40n, 140, 40 x 60) of pdos_ma
 * (SPRITES 7), row 101; pdos_scn_report.h loads them there at use.  Text-box header 3 + n is advisor n (T1, CORR 5). */
#define PDOS_PROV_T1_PIC_LO 400u
#define PDOS_PROV_T1_PIC_HI 406u
#define PDOS_PROV_T1_X0 538
#define PDOS_PROV_T1_DX 105
#define PDOS_PROV_T1_Y 161
#define PDOS_PROV_T1_W 53
#define PDOS_PROV_T1_H 96
int pdos_prov_t1(uint16_t pic, const PresentRect *r, PdosProvDos *out);
int pdos_prov_t1_header(int header);              /* advisor n of header 3 + n, -1 for another header */
/* ---- end of extension D7a ---- */

/* ---- extension D7j: PROF 2.3's T7.  g_palaceSprites, cut by LoadPalaceSectionSprites 1158:14C6 (TileExtract
 * 1158:15EB, 16AD, 1741) from picture 4457 (level 0) or 4458 + 3 (L - 1) + p (levels 1..4; p the Windows picture of
 * the variant v, 1158:152B..1568: v 0 -> 0, 1 -> 2, 2 and 3 -> 1) at device (l, 2) - (r, 160): l 0 type 0, 85 type 1,
 * 125 type 2, 165 type 3 (r 210 narrow, r 220 wide), 211 type 4 narrow, 220 type 4 wide.  The DOS piece (P30) is
 * O17:0E95's cut of that type from CASTLE<L>.PIC in quadrant v (level 0: quadrant 0, inferred: one Windows picture
 * for every variant), the wide pieces for variant 1 (pdos_scn_palace.h pdos_palace_cut), row 107 ---- */
#define PDOS_PROV_T7_PIC_LO 0x1169u
#define PDOS_PROV_T7_PIC_HI 0x1175u
int pdos_prov_t7(uint16_t pic, const PresentRect *r, PdosProvDos *out);
/* ---- end of extension D7j ---- */
/* ---- extension D7l: PROF 2.3's T18.  g_spaceshipPartTiles[k], cut by OpenSpaceshipScreen 1070:0000 (TileExtract
 * 1070:019C) from picture 5581 (15CDh, P35) at g_spaceshipPartSprites[k] 1420:12AA (device (0, top) - (width, top +
 * height): 24 x 24, 48 x 24 or 48 x 48 cells stacked from y 0; the records' masses equal DOS's), are the DOS shapes
 * of DGROUP:4BD0's records k (DOCKER.PIC, 16 x 16, 32 x 16 or 32 x 32; SCENES-PLAY 7.16; OPEN L15 compared), row
 * 118 ---- */
#define PDOS_PROV_T18_PIC 0x15CDu
int pdos_prov_t18(uint16_t pic, const PresentRect *r, PdosProvDos *out);
/* ---- end of extension D7l ---- */
/* ---- extension D7k: PROF 2.3's T2, T3 and T5 (LoadLeaderScreen 1160:2A38; SCENES-PLAY 7.9).  From picture 500 + p
 * (KING<p>.PIC, P12): the body g_leaderBodyTile, ExtractScaledTile 1160:2AC6 of (B5h, 43h, 8Bh, 85h), the device
 * rectangle (x 133 / 100, y 16 / 10 of each corner, 1160:3411..3464), is the DOS body (181, 67, 139 x 133) (T2,
 * O6:1F6A); the expressions g_leaderFaceTiles[i][0] and [1], TileExtract 1160:2B4D and 2B7A of ((k mod 5) 4Fh, (k div
 * 5) 51h + 1, 4Fh x 1Eh) and of that moved down by 1Eh and 28h high, k the cell of i, are the DOS cells (T3, O6:1FF0..
 * 2026, pdos_leader_face_rect), row 103.  From picture 400 + s (the court GOVT<g><a|m>.PIC, P11): the attendant frames
 * g_attendantFrameTiles[v][a], TileExtract 1160:2D42 of (200h + 26h (3 (v / 2) + a), 50h + 28h (v mod 2), 26h x 28h),
 * are the DOS frames (A1h + 1Dh a, 19h v + 1, 1Ch x 18h) (T5, O6:20D1..20EF), row 105.  T4's figures (ExtractScaledTile
 * 1160:2C93) are cut from a copy of the leader port that has no picture read of its own (8.5 keeps the port's KING
 * read; the T2 rule rejects the rectangle): no counterpart here, pdos_scn_leader draws the DOS figures ---- */
#define PDOS_PROV_T2_PIC_LO 500u
#define PDOS_PROV_T2_PIC_HI 513u
#define PDOS_PROV_T5_PIC_LO 400u
#define PDOS_PROV_T5_PIC_HI 406u
int pdos_prov_t2(uint16_t pic, const PresentRect *r, PdosProvDos *out);
int pdos_prov_t5(uint16_t pic, const PresentRect *r, PdosProvDos *out);
/* ---- end of extension D7k ---- */

/* ---- the queries, injectable for tests ----------------------------------------------------------- */
typedef struct PdosProvQ {
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);    /* emulated memory: the bytes copied */
    uint16_t (*ret_ax)(void);                                  /* AX at an exit probe */
} PdosProvQ;
void pdos_prov_set_query(const PdosProvQ *q);                  /* NULL: the default */

/* ---- the run ------------------------------------------------------------------------------------- */
void pdos_prov_reset(void);                        /* forgets the handles and the ports; keeps the rules */
/* GR_PicRead's entry, TileExtract's entry and exit, ExtractGameSpriteShapes's exit (draft B 2.1: entry step
 * 5, exit step 4) */
void pdos_prov_on_probe(const struct ObsProbe *p);
const PdosProvDos *pdos_prov_of(uint16_t h);       /* NULL: unknown */
void pdos_prov_note(uint16_t h, const PdosProvDos *d);   /* sets (NULL: removes) one entry; tests */
uint32_t pdos_prov_count(void);                    /* handles with an entry */
uint32_t pdos_prov_sheet_reads(void);              /* ExtractGameSpriteShapes exits read */
/* Draws the counterpart of h at (x, y) of p: SHAPE with G#6 (pdos_sprite_clipped, colour 0 transparent), PAGE2
 * and FILE as a sprite of that rectangle.  1 when h has an entry (a SHAPE the store has not cut draws nothing,
 * counted by the store), 0 for an unknown handle: nothing drawn, pdos_diag prov_unknown counted. */
int pdos_prov_draw(PdosPort *p, int16_t x, int16_t y, uint16_t h);

#endif /* PDOS_PROV_H */
