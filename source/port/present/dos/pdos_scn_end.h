/*
 * pdos_scn_end.h - the end of the game: the power graph, the replay and the rating ladder (extension D7m;
 * docs/verify/BRIEF-d7.md unit D7m; docs/dos/SCENES-PLAY.md 7.17; DOS-PROFILE.md rows 103, 106, 120, 122, 129).
 *
 * The DOS parts of the screens that pdos_scn_report.c's frame (D7a) shows for the end sequence R:0238:08A0 (the core's
 * RunEndGameSequence 1088:0B6D has the same order: the power graph, the replay unless the game was retired, the score,
 * the rating, the Hall of Fame entry):
 *   - the power graph O12:0573 (ShowPowerGraph 1188:07AD): its frame, grid, years, names and title are the core's
 *     primitives placed by pdos_scn_report.c's site table; the polylines are drawn here as O12:0733..07E8 draws them
 *     (R:0182:000A from the previous point to (2j + 4, C0h - v), v = (B4h * power) / max unsigned, the first point
 *     (4, C0h), j below turn / 4 and 96h, civilizations 1..7 alive or not above g_numAiOpponents + 1, in
 *     [1946h + 2 civ]), the scale max the largest power of the civilizations 1..8 shown, from 32h (O12:05A1,
 *     0695..06CD: no 96h limit);
 *   - the rating ladder O3:065D(rank, score) (ShowCivilizationRatingRanking 1080:06FF), drawn whole: the fill in 15
 *     (O3:06D0), R:0866:260E's ornamental border (pdos_border: the tile set from random(2), a DOS-only choice through
 *     pdos_rand), the portraits of advisors 1 and 2 from page 2 (200, 140) and (240, 140), 40 x 60, to (10, 10) and
 *     (270, 10) (O3:06F1..073B), font 7 (O3:0742), the texture (80, 4, 160, 27) (R:1DC4:03CE) and the bevel
 *     (80, 4, 159, 26, 11, 8) (R:1D05:0A66), the three centred lines at y 6, 14 and 22 in colour 15
 *     (O3:0788..08EA), the ladder names[19 - i] centred at (160, 184 - 8 i) in colour 7, the rank's in 0
 *     (O3:08F2..0955), and the rank's row
 *     recoloured 15 -> 14 over (80, 183 - 8 rank, 160, 8) (O3:0957..097C);
 *   - the replay O9:0000 (RunReplayMenu 1180:0000, PlayReplay 1180:02D3): the map O9:0113..0191 (the fill in 0, then
 *     the squares (4 x, 4 y + 4, 4, 4) of rows 1..48 in colour 1 for ocean, 8 else: fills, not tiles), the event bar
 *     O9:08A3 (the line upper-cased for the human's events, R:2045:298A; R:1F4D:04F7 to 138h; fill (0, 0, 320, 8, 15),
 *     R:0182:005C at (4, 1) in colour 0) and the territory O9:0AC8 (the squares x - 5 .. x + 4 clamped to 0..80 and
 *     y - 5 .. y + 4 clamped to 2..49, not ocean: the nearest city of O9:0A64 by R:1DC4:0289's distance, colour 8 from
 *     distance 6 or on another body (R:1AEA:1942: the map page's (x, y + 50)), the city's square 7 for civilization 1
 *     and 15 else, the others [1946h + 2 owner]).
 * Content from the core: the power history, the rank texts, the replay log, the event text and the replay's city table
 * are the core's (read through an injected function); presentation from DOS.  Pure: no emulation write, no core random
 * number (the border's draw is pdos_rand's, given).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_END_H
#define PDOS_SCN_END_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_p98.h"                          /* OPT-GFX-PC98-06 */
#include "pdos_pic.h"                          /* extension D7n */
#include "pdos_rand.h"

typedef uint32_t (*PdosEndRead)(uint32_t vptr, void *dst, uint32_t n);

/* ---- the power graph (O12:0573) ------------------------------------------------------------------------------ */
#define PDOS_GRAPH_SAMPLES 256       /* history samples read for the scale (turn / 4, at most this; the core's array
                                        holds 96h, its reads beyond it are the core's own, U5) */
#define PDOS_GRAPH_DRAWN 0x96        /* O12:07B2: j below 96h */
typedef struct PdosGraphState {
    int16_t turn;                    /* g_gameTurn 12D8:42FE (DOS DGROUP:81D2) */
    uint16_t alive;                  /* g_aliveCivsMask 12D8:42F8 (DOS DGROUP:6B8A) */
    int16_t ai;                      /* g_numAiOpponents 12D8:3B9A (DOS DGROUP:D2F4) */
    int16_t samples;                 /* turn / 4 toward 0 (O12:0698..06A7), at most PDOS_GRAPH_SAMPLES, 0 from 0 */
    uint8_t power[(PDOS_GRAPH_SAMPLES + 1) * 8];   /* g_powerHistory 12D8:3200 (DOS seg [6436h]:0000): sample j of
                                                      civilization c at 8 j + c (c 8 reads 8 (j + 1), as both do) */
    uint8_t colour[9];               /* [1946h + 2 civ] (civilization 8: 15, never shown, see pdos_graph_shown) */
} PdosGraphState;
/* the state through `read` and the colours through `colour`: 1, or 0 when a read failed */
int pdos_graph_read(PdosGraphState *st, PdosEndRead read, uint16_t (*colour)(int civ));
/* O12:06D8..06ED (and 07C2..07D7): civilization civ is shown when it is alive or not above g_numAiOpponents + 1 */
int pdos_graph_shown(const PdosGraphState *st, int civ);
/* O12:05A1, 068E..06CD: the scale (unsigned maximum from 32h over the shown civilizations 1..8 and every sample) */
uint16_t pdos_graph_max(const PdosGraphState *st);
/* O12:0733..07E8: the polylines of civilizations 1..7 into p; the segments drawn */
int pdos_graph_lines(const PdosGraphState *st, PdosPort *p);

/* ---- the rating ladder (O3:065D) ----------------------------------------------------------------------------- */
#define PDOS_RATING_TEXT 32          /* R:1DC4:0500(..., 20h): each text copied to at most 32 bytes */
/* O3:0663..06B8 (the core's 1080:0711..075F): the rank from the fallback (the caller's palace count / 2 - 1) and the
 * score: with a score, pct = score * (difficulty + 1) / 50 (16-bit, toward 0) and the last i (1..20) with i * i / 3
 * below pct, minus 1; -1 none (no screen); at most 19.  *pct the percentage (0 without a score) */
int16_t pdos_rating_rank(int16_t fallback, int16_t score, int16_t difficulty, int16_t *pct);
/* the core's texts (folded to DOS bytes before drawing): g_fameHeadingTexts 12A0:01F4 (4 x 25 bytes; DOS
 * R:26D4:01F4), g_fameRankNames 12A0:0000 (20 x 25; DOS R:26D4:0000), the percentage's tail 1420:158B (DOS
 * DGROUP:3473) and the rank line's tail 1420:159A (DOS DGROUP:3471, 3482) */
typedef struct PdosRatingText {
    char head[4][PDOS_RATING_TEXT];
    char names[20][PDOS_RATING_TEXT];
    char exceeds[PDOS_RATING_TEXT];
    char bang[8];
} PdosRatingText;
int pdos_rating_read(PdosRatingText *t, PdosEndRead read);
/* the screen into dst (page 0 of the N machine): the tiles, portraits and texture from page 2 of src (the A
 * machine's: D7a's portraits, the art of O5:1484); the border's draw from rng; rank 0..19 */
void pdos_rating_draw(PdosMach *src, PdosPort *dst, PdosRand *rng, const PdosRatingText *t, int16_t rank,
                      int16_t score, int16_t pct);

/* ---- the replay (O9:0000) ------------------------------------------------------------------------------------ */
#define PDOS_REPLAY_COLS 80
#define PDOS_REPLAY_ROWS 50
#define PDOS_REPLAY_CITIES 128
#define PDOS_REPLAY_LOG 0x1040       /* g_replayLog 1390:03AF's bytes (DOS seg [6424h]:26FC) */
#define PDOS_REPLAY_BAR_W 0x138      /* O9:0935: R:1F4D:04F7(BA06, 138h) */
#define PDOS_REPLAY_TEXT 256         /* the event line read (g_messageText 12D8:24FA; DOS BA06) */
typedef struct PdosReplayMap {
    uint8_t water[PDOS_REPLAY_ROWS][PDOS_REPLAY_COLS];   /* GetTerrainType 1110:16C0 == 0Ah (R:1AEA:134A) */
    uint8_t body[PDOS_REPLAY_ROWS][PDOS_REPLAY_COLS];    /* the map page's (x, y + 50) (R:1AEA:1942) */
} PdosReplayMap;
typedef struct PdosReplayCities {
    int16_t owner[PDOS_REPLAY_CITIES];   /* g_replayCityOwner 1390:00A0 (DOS seg [6422h]:0000), -1 none */
    int16_t y[PDOS_REPLAY_CITIES];       /* g_replayCityY 1390:01A0 (DOS +200h) */
    int16_t x[PDOS_REPLAY_CITIES];       /* g_replayCityX 1390:02A0 (DOS +100h) */
} PdosReplayCities;
typedef struct PdosReplayEvent {
    uint8_t type;                    /* the first byte's high nibble */
    uint16_t turn;                   /* its low nibble and the second byte */
    uint8_t civ, name, x, y;         /* types 1 and 9: the civilization (FFh destroyed), city name, square */
} PdosReplayEvent;
/* the map page through `read`: 1, or 0 when a read failed */
int pdos_replay_map_read(PdosReplayMap *m, PdosEndRead read);
int pdos_replay_cities_read(PdosReplayCities *c, PdosEndRead read);
/* O9:0113..0191: the fill and the squares into p; the land squares */
int pdos_replay_map_draw(const PdosReplayMap *m, PdosPort *p);
/* PlayReplay's parse (1180:051E..0DB3): the event at byte `at` of the log's n bytes; the next event's byte, -1 when
 * none is there (at at or past the end) */
int pdos_replay_event(const uint8_t *log, int n, int at, PdosReplayEvent *ev);
/* R:1DC4:0289 (with R:1DC4:0208): |dx| (wrapped above 40: 80 - |dx|) and |dy|, the larger + the smaller / 2 */
int16_t pdos_replay_dist(int16_t x1, int16_t x2, int16_t y1, int16_t y2);
/* O9:0A64: the first slot of the least distance to (x, y) among the owned ones; *dist (3E7h with none) */
int pdos_replay_nearest(const PdosReplayCities *c, int16_t x, int16_t y, int16_t *dist);
/* O9:0AC8(x, y) into p with the civilization colours colour[8]; the squares drawn */
int pdos_replay_territory(const PdosReplayMap *m, const PdosReplayCities *c, const uint8_t colour[8], int16_t x,
                          int16_t y, PdosPort *p);
/* O9:08A3 into p (its font): the core's line text, upper-cased (ASCII letters, R:2045:298A) when `upper`, folded,
 * cut to 138h; the bar and the text */
void pdos_replay_bar(PdosPort *p, const char *text, int upper);
/* the replay question (DGROUP:3FB0 against the core's 1420:389E): 1 when the DOS lines (a header, then items each
 * after one space, every line ended by a line feed) are the core's '_'-separated words, 0 otherwise */
int pdos_replay_menu_same(const char *core, const uint8_t *dos, uint32_t dos_len);

/* ---- extension D7n: the conqueror ending O9:0DDE and the conquered leader O9:0F79 (docs/verify/BRIEF-d7.md unit
 * D7n; SCENES-PLAY 7.17; DOS-PROFILE.md row 114, T6, P12, P37, E17, E23) ------------------------------------------
 * O9:0DDE (the core's ShowConquerorEnding 1180:152F): the trophies emptied (DGROUP:B1D4 = 0, the 14 bytes
 * es:[642C]:37C4 FFh), the screen filled 0, its font word 6, the replay in mode 4 (nothing drawn) calling O9:0F79
 * (victim, year) for each civilization destroyed by the human (the core's ShowConqueredCivLeader 1180:17E9, from
 * PlayReplay 1180:0D4F), then the panel (18, 150, 284, 32) in 22h and the two lines centred at x 160 by R:0182:00B3,
 * each first at y + 1 in colour 14h and then at y in 17h (VGA: DGROUP:D762 set), y 151 and 167 (O9:0E5B..0F32).
 * O9:0F79 draws one leader: SLAM1.PIC into page 1 (the head (181, 67, 139, 133) and mouths (1, 51, 59, 49) and
 * (1, 151, 59, 49) of KING<p>.PIC cut before it, here drawn from the picture itself), the fade to black, page 1 shown,
 * SLAM2.PIC (197 x 67) into page 1 at (0, 133), the trophies from its cells to the screen, the head at (90, 0), the
 * upper mouth at (x, y - 2) (x, y: pdos_leader_face_pos of LEADER_FACE_X / _Y, O9:1161..11A2), SLAM1.PAL with KING's
 * 64..143 faded in, the trophy's slot, page 1 rebuilt (SLAM1, SLAM2, every trophy copied within it), the wait, the
 * two lines, the screen's text strip (0, 133, 320, 67) to page 1, the lower mouth, the wait, the dissolve from page 1
 * and page 1 shown.  The waits and effects are the caller's (pdos_scn_report.c's timeline).  OPEN P27: SLAM2's rows
 * are drawn 197 pixels wide (the 198th byte is stale DOS memory); they never show (page 1's rows 133..199 are the
 * screen's strip again before the dissolve shows page 1).  OPT-GFX-EGA-06 (DGROUP:D762 clear, EGA-BRANCHES.md 10): the
 * caller gives KINK00/KINK03 for portraits 0 and 3 (O9:0FBB..0FCE) and SLAG2 for SLAM2 (O9:10B1..10B8); the rows and
 * cuts go through their pictures' E0 tables, the lines' top layer and the final lines are 0Fh, the panel 7 (O9:0E67);
 * no fade and no palette (O9:1069, 11F1: the caller's). */
#define PDOS_CONQ_SLOTS 14           /* O9:0DF9..0E12: es:[642C]:37C4 + i, i below 0Eh */
#define PDOS_CONQ_FONT 6             /* O9:0E2F..0E33: the screen port's font word 6 */
#define PDOS_CONQ_FADE_OUT 5         /* O9:1070..1079: R:0000:04D4(5, 0, 0, 0) (VGA) */
#define PDOS_CONQ_FADE_IN 8          /* O9:1244..124C: R:0000:04AA(8, BDEE) (VGA) */
#define PDOS_CONQ_WAIT 0xF0          /* O9:129E, 135A..1367: the frame counter reset, then until it is F0h */
#define PDOS_CONQ_WAIT2 0x3C         /* O9:14E5..14E9: wait(3Ch) (R:0182:0134) */
#define PDOS_CONQ_DISSOLVE 0x1E      /* O9:1510..1518: G#10(1, 1Eh) */
#define PDOS_CONQ_STRIP_Y 0x85       /* SLAM2's row in page 1 and the text strip's top (O9:10C3, 1490..14AE) */
typedef struct PdosConq {
    int8_t slot[PDOS_CONQ_SLOTS];    /* the trophy of each place: a portrait 0..13, -1 (FFh) none */
    int8_t count;                    /* DGROUP:B1D4, a signed byte */
} PdosConq;
/* O9:0DF4..0E12 */
void pdos_conq_reset(PdosConq *c);
/* O9:1254..1299: the place of the next trophy from the count (n = count mod 7 (IDIV): odd n -> 6 - (n - 1) / 2,
 * even n -> n / 2, plus 7 when the count was 7 or more, signed), the count incremented (a byte), the place set to
 * the portrait; returns the place */
int pdos_conq_add(PdosConq *c, int portrait);
/* trophy cell of portrait k in page 1's SLAM2 (28 (k mod 7) + 1, 34 (k div 7) + 133, 27, 33); place i's position on
 * the screen (46 (i mod 7) + 8, 49 - 42 (i div 7)) (O9:10DB..1155, 12D2..134C) */
void pdos_conq_cell(int k, int16_t r[4]);
void pdos_conq_place(int i, int16_t *x, int16_t *y);
/* the pictures of one leader (pdos_prov's store: KING<p> by pdos_leader_king_files, SLAM1, SLAM2, SLAM1.PAL) */
typedef struct PdosConqPics {
    const PdosPic *king, *king_pal, *slam1, *slam2, *slam1_pal;
} PdosConqPics;
/* every picture given and of its size (KING and SLAM1 320 x 200, SLAM2 at most 320 x 67, the palettes) */
int pdos_conq_pics_ok(const PdosConqPics *pp);
/* O9:1059..1066: SLAM1.PIC's rows into page 1 (R:1FA1:0254: no palette) */
void pdos_conq_slam1(PdosMach *m, const PdosConqPics *pp);
/* O9:1081..1155 and 11A5..11D0: page 1 to page 0 (G#20), SLAM2 into page 1 at (0, 133) (R:1FA1:01A2), each trophy
 * from page 1 to its place on page 0, the head at (90, 0) and the upper mouth at (x, y - 2) on page 0 (G#32, colour 0
 * transparent); returns the trophies drawn */
int pdos_conq_show(PdosMach *m, const PdosConqPics *pp, const PdosConq *c, int16_t x, int16_t y);
/* O9:11F8..1242: SLAM1.PAL with KING's entries 64..143 (pdos_recipe_king), the fade-in's target */
void pdos_conq_palette(PdosDac *out, const PdosConqPics *pp);
/* O9:12A3..134C: page 1 rebuilt: SLAM1, SLAM2 at (0, 133), every trophy copied within page 1; returns the trophies */
int pdos_conq_rebuild(PdosMach *m, const PdosConqPics *pp, const PdosConq *c);
/* R:0182:00B3 twice for each of two lines (O9:13E3..148D, 0E87..0F32): line 1 at (160, 152) in 14h, then (160, 151)
 * in 17h; line 2 at (160, 168) and (160, 167); the core's texts folded, in font 6, on page 0 */
void pdos_conq_lines(PdosMach *m, const char *line1, const char *line2);
/* O9:1490..14CB: the screen's strip (0, 133, 320, 67) to page 1 (0, 133), the lower mouth at (x, y - 2) on page 0 */
void pdos_conq_strip(PdosMach *m, const PdosConqPics *pp, int16_t x, int16_t y);
/* O9:1520..1543: page 1 to page 0 whole (G#20; G#31 shows page 0) */
void pdos_conq_page1_shown(PdosMach *m);
/* O9:0E5B..0F32: the panel (18, 150, 284, 32) in 22h and the two lines (pdos_conq_lines) on page 0 */
void pdos_conq_final(PdosMach *m, const char *line1, const char *line2);

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.19): the conqueror ending OVL11 1000:0FAE and the conquered leader
 * 1000:1160 on the PC-98 driver's machine (pages 640 x 400, PC-98 pixels).  The leader: a fade out; SLAM1.PIC into
 * page 2 the first time (its palette, entry 15 white, the fade-in's target: 11C9..11D3); page 2 to page 0 and a fade
 * in; DOS's trophy place (pdos_conq_add); the wait; the panel (36, 300, 568, 64) in 7 and the lines; the strip (0,
 * 266, 640, 134) of page 0 to page 2 and the trophy, SLAM2.SPC's sprite for the portrait, at (D:40C8[victim], 96) on
 * page 2; the wait; page 2 to page 0 (no dissolve).  No KING picture, no mouths, no palette splice.  The final: the
 * panel and the lines over page 0. */
#define PDOS_CONQ98_SPRITES 14       /* SLAM2.SPC's (sprite 13 never drawn: 1000:1241..1280) */
#define PDOS_CONQ98_PAGE 2           /* [1ACC] */
#define PDOS_CONQ98_PANEL_X 0x24     /* 1000:1376, 0FAE's 104A: FillRect(24h, 12Ch, 238h, 40h, 7) */
#define PDOS_CONQ98_PANEL_Y 0x12C
#define PDOS_CONQ98_PANEL_W 0x238
#define PDOS_CONQ98_PANEL_H 0x40
#define PDOS_CONQ98_PANEL_COLOUR 7u  /* [BEF0] 0: never 22h */
#define PDOS_CONQ98_TEXT 0x0Fu       /* 1000:141E, 1480; 1086, 10E8 */
#define PDOS_CONQ98_SHADOW 0x14u     /* 1000:13FA, 145B: 14h (a page keeps 4) */
#define PDOS_CONQ98_SHADOW_FINAL 0x28u   /* 1000:1062, 10C4: 28h (8) */
#define PDOS_CONQ98_LINE1_Y 0x12E    /* the leader's top layers 12Eh, 151h, the shadows 12Fh, 152h (1000:13FE..1484) */
#define PDOS_CONQ98_LINE2_Y 0x151
#define PDOS_CONQ98_FINAL1_Y 0x12F   /* the final's top layers 12Fh, 14Fh, the shadows 130h, 150h (1000:1066..10EC) */
#define PDOS_CONQ98_FINAL2_Y 0x14F
#define PDOS_CONQ98_STRIP_Y 0x10A    /* 1000:1498..14B6: CopyRect(P, 0, 10Ah, 280h, 86h, page 2, 0, 10Ah) */
#define PDOS_CONQ98_TROPHY_Y 0x60    /* 1000:14C6 */
/* 1000:1241..1280: the sprite of portrait 0..13 (portraits 2 and 3 share sprite 2), -1 another */
int pdos_conq98_sprite(int portrait);
/* D:40C8[victim]: {14, 566, 106, 474, 198, 382, 290} for victims 0..6; -1 for another (victim 7 reads the string bytes
 * after the table: not drawn) */
int pdos_conq98_x(int victim);
/* 1000:11A0..11D3: SLAM1.PIC's pixels into page 2; pal its palette with entry 15 white (the fade-in's target);
 * 0 (nothing drawn) without the picture */
int pdos_conq98_slam1(PdosMach *m, const PdosP98Pic *slam1, uint8_t pal[16][3]);
/* 1000:11D8..11F0 and 1511..1537: page 2 to page 0 whole */
void pdos_conq98_bg(PdosMach *m);
/* final 0, 1000:1356..1490: the panel, then line 1 at (320, 303) in 14h and (320, 302) in 0Fh, line 2 at (320, 338)
 * and (320, 337); final 1, 0FAE's 102A..10F8: the panel, line 1 at (320, 304) in 28h and (320, 303) in 0Fh, line 2
 * at (320, 336) and (320, 335); centred, font 6, the core's texts folded, on page 0 */
void pdos_conq98_lines(PdosMach *m, const char *line1, const char *line2, int final);
/* 1000:1498..14D2: page 0's strip (0, 266, 640, 134) to page 2, then the portrait's sprite at (D:40C8[victim], 96) on
 * page 2 (none when either is out of range); returns 1 when the sprite was drawn */
int pdos_conq98_strip(PdosMach *m, const PdosP98Spc *slam2, int portrait, int victim);
/* ---- end of extension D7n ---- */

#endif /* PDOS_SCN_END_H */
