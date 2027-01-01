/*
 * pdos_scn_arrive.h - the DOS spaceship arrival O2:0BD7(civ) (extension D7l2; docs/verify/BRIEF-d7.md decision 7 and
 * the orchestrator's D7l2 ruling; docs/dos/SCENES-PLAY.md 7.16; docs/dos/TIMING.md 5.7; DOS-PROFILE.md row 130,
 * P32..P34, T17, E12; DOS listing build/dos/disasm/ovl02.lst O2:0BD7..1529).
 *
 * The listing's drawing of the arrival, pure: the machine (pdos_mn() in the profile), the pictures and the text are the
 * caller's; no emulation, no clock, no random number.  The run glue (the core's flow, the pace, the rows, the shadows)
 * is pdos_scn_space.c's (the shadow owner "space").  DGROUP:D762 set (the VGA driver, the DOS profile's path):
 *   - the set-up (O2:0BD7..0ED5): PLANET2.PIC's 24 cuts 49 x 49 at (50 (i mod 6) + 1, 50 (i div 6) + 1) (O2:0C06..0C54,
 *     G#2), the background colour ECh (O2:0C60..0C6E), page 0 filled with it (O2:0C72..0C83), PLANET1.PIC with its
 *     palette into page 1 (O2:0C8B..0C98, R:1FA1:0220), page 1 (0, 24, 320, 176) to (0, 0) and (0, 32, 320, 24) to
 *     (0, 176) (O2:0C9B..0CE1, G#20), page 0 filled again (O2:0D17..0D4F), font 6 (O2:0E8E), the dot's x -10
 *     (O2:0E97, [bp-242h]), the chunk positions -1 (O2:0EA3..0EAA);
 *   - the text (O2:0D52..0ECA): the KING.TXT section "*SPACE" for the human's ship or "*SPACE2" (R:1F4D:01AD into
 *     DGROUP:BA06; the names from the registry, OFFSETS.md SPACE_SECTION, SPACE2_SECTION), its five tokens replaced
 *     (R:1F4D:0471), its length (O2:0EAE..0EBA, [bp-240h]), then its first byte set to 0 (O2:0ECA): the pan's chunks
 *     are read from DGROUP:BA06 from offset 0 (O2:1158), so the first chunk (the text up to the section's second '^')
 *     is drawn as an empty string;
 *   - one pan step, column k = 0..319 (O2:10D7..10C8 without its waits): page 1's band rows 176..199 refilled
 *     (O2:10DC..1136: (0, 176, 320 - k, 24) in the background colour, then page 1 (0, 20, k, 24) to (320 - k, 176)); at
 *     k mod 22 = 0 the next '^'-chunk (O2:1139..1172, the '^' replaced by 0); while the chunk lies inside the text
 *     (O2:1174..117E) the chunk centred at (160, 184) in colour 38h and at (160, 183) in colour 3Ch on page 1
 *     (O2:1181..1199, 0EDB..0F14, R:0182:00B3, the port's page word 1); the planet: the next of PLANET2's first 23
 *     cuts (O2:0F26..0F31) with G#32 into page 1 at (135, 51) (O2:0F37..0F4D); page 0: (0, 12, 319, 20) filled, page 1
 *     (0, 0, k, 20) to (320 - k, 12), page 1 (0, 176, 320, 24) to (0, 32), (0, 56, 320 - k, 132) filled, page 1
 *     (0, 44, k, 132) to (320 - k, 56) (O2:0F6E..1044); on odd k the ship's dot, PutPixel([bp-242h] + 1 - k, 92, 15)
 *     (O2:1047..106C), [bp-242h] + 1 or + 2 (O2:104E, 106F);
 *   - the pan's end (O2:119F..11DC): the rest of the text after the last chunk taken (R:2045:1E62 into [bp-200h]);
 *   - the human's ship (O2:11ED..134E): SPACEST.PIC into page 1 (O2:11FF..120C), the fade to black, 5 steps
 *     (O2:1222..1230, R:0000:04D4; the caller's timeline), page 0 filled 0 (O2:1233..1246), SPACEST's palette
 *     (O2:124E..1252, R:1FA1:026C), page 1 to page 0 (O2:1277..128F), the six cycling slots (O2:12A1..134C: slot 1 rate
 *     15 10h..1Fh, 2 rate 100 20h..22h, 3 rate 42 23h..28h, 4 rate 300 29h..2Fh, 5 rate 60 30h..35h, 6 rate 37
 *     36h..3Fh; the caller's timeline); another civilization's (O2:1350..137B): the sad palace O17:07EC(1)
 *     (pdos_scn_palace.h), page 1 to page 0;
 *   - each further chunk of the rest (O2:137E..145C): page 1 (0, 0, 320, 32) to page 0 (0, 0), the chunk centred at
 *     (160, 5) in colour 11 and at (160, 4) in colour 15, PutPixel(280, 32, 15), wait(80), PutPixel(280, 32, 0),
 *     wait(80) (the waits: the caller's); the last chunk (with no '^' after it) is not drawn (O2:13B1..13BB);
 *   - the end (O2:146C..1520): the key wait (R:1459:0918), the slots stopped, font 1, page 0 filled 0, R:0238:1BEB
 *     and the caller's R:0238:1B44 (R:0238:0792).
 * DGROUP:D762 clear (the EGA driver, OPT-GFX-EGA-06; EGA-BRANCHES.md 9): the background 0 (O2:0C6C), page 3 filled 0
 * (O2:0CF5..0D0F), the pictures' rows through their E0 tables (E#19) and the planet's cuts as page 1 holds them, no M0
 * palette (E#28 ignores it), the pan's text in 7 and 15 (O2:118F, 0EF4); each pan step's screen part on the port's
 * page toggled between 0 and 3 (O2:0F55..0F6C), then a black pixel at (0, 0) of page 0 and ShowPage(page)
 * (O2:1073..10A1); after the pan the page word 0 and ShowPage(0) (O2:11AB..11B6, both paths); no fade (O2:121B) and
 * no slots (O2:1297, 1479: the caller's); at the end SPRITES.PIC back into page 3 (O2:14C6..14E7) before the fill.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_ARRIVE_H
#define PDOS_SCN_ARRIVE_H

#include <stdint.h>

#include "pdos_glyph.h"
#include "pdos_mach.h"
#include "pdos_pic.h"

#define PDOS_ARRIVE_COLS 320         /* O2:10CC: the pan's columns, k < 140h */
#define PDOS_ARRIVE_CHUNK_COLS 22    /* O2:1139..1145: a new chunk at k mod 16h = 0 */
#define PDOS_ARRIVE_SHAPES 24        /* O2:0C4F: 18h cuts of PLANET2.PIC */
#define PDOS_ARRIVE_SHAPE_CYCLE 23   /* O2:0F2A..0F31: the index back to 0 at 17h */
#define PDOS_ARRIVE_SHAPE_SIZE 49    /* O2:0C0C: G#2(1, x, y, 31h, 31h) */
#define PDOS_ARRIVE_SHAPE_STEP 50    /* O2:0C1B, 0C2E: 32h (i div 6), 32h (i mod 6), + 1 */
#define PDOS_ARRIVE_PLANET_X 135     /* O2:0F45: 87h */
#define PDOS_ARRIVE_PLANET_Y 51      /* O2:0F41: 33h */
#define PDOS_ARRIVE_BG 0xECu         /* O2:0C67: the background colour with DGROUP:D762 set */
#define PDOS_ARRIVE_BG_EGA 0u        /* O2:0C6C: clear (OPT-GFX-EGA-06) */
#define PDOS_ARRIVE_EGA_PAGE 3       /* O2:0F69: the page the EGA pan alternates with page 0 */
#define PDOS_ARRIVE_FONT 6           /* O2:0E8E: [[AAh] + 10h] = 6 */
#define PDOS_ARRIVE_TEXT_MAX 512     /* [bp-200h]: 200h bytes (the rest; DGROUP:BA06 holds the section) */
#define PDOS_ARRIVE_DOT_Y 92         /* O2:0E9D: [bp-244h] = 5Ch */
#define PDOS_ARRIVE_DOT_X0 (-10)     /* O2:0E97: [bp-242h] = FFF6h */
#define PDOS_ARRIVE_CHUNK_WAIT 80    /* O2:1430, 1453: wait(50h) with the dot on, then off */
#define PDOS_ARRIVE_FADE_STEPS 5     /* O2:1225..122B: R:0000:04D4(5, 0, 0, 0), 30 frames (M5) */
#define PDOS_ARRIVE_SLOTS 6          /* O2:12A1..1329 */

/* a cycling slot of R:0000:0382(slot, rate, lo, hi) (O2:12A1..1329); the rate as passed (R:0000:03E9 keeps its low
 * byte: 300 is stored as 2Ch) */
typedef struct PdosArriveSlot {
    uint8_t slot;
    uint16_t rate;
    uint8_t lo, hi;
} PdosArriveSlot;
extern const PdosArriveSlot pdos_arrive_slots[PDOS_ARRIVE_SLOTS];

/* O2:0BD7's locals and DGROUP:BA06 */
typedef struct PdosArrive {
    uint8_t text[PDOS_ARRIVE_TEXT_MAX + 32];   /* DGROUP:BA06 during the pan, [bp-200h] after it; zero beyond the
                                                  text (the listing's bytes there are stale: never drawn) */
    int16_t len;                     /* [bp-240h] */
    int16_t pos;                     /* [bp-204h]: the end of the last chunk */
    int16_t start;                   /* [bp-23Ch]: the chunk drawn */
    int16_t k;                       /* [bp-23Eh]: the next pan column (PDOS_ARRIVE_COLS after the pan) */
    int16_t shape;                   /* [bp-208h]: the planet's last cut (-1 before the first: an unset stack word in
                                        the listing, unknown) */
    int16_t dot;                     /* [bp-242h] */
    uint8_t bg;                      /* [bp-246h]: PDOS_ARRIVE_BG, or PDOS_ARRIVE_BG_EGA on EGA */
    uint8_t ega;                     /* the machine on the EGA driver at the set-up (OPT-GFX-EGA-06) */
    int8_t page;                     /* the screen port's page word [[AAh]] (EGA: 0 or 3 during the pan) */
    const PdosPic *planet2;          /* the cuts' picture (NULL: no planet drawn) */
    uint32_t steps;                  /* pan steps drawn */
    uint32_t chunks;                 /* chunks drawn (the pan's and the rest's) */
} PdosArrive;

/* the text (O2:0E5B..0ECA): `sec` (n bytes; NULL or 0: none) as R:1F4D:01AD leaves it in DGROUP:BA06 (cut to
 * PDOS_ARRIVE_TEXT_MAX - 1 bytes), the tokens replaced by `vals` (R:1F4D:0471, pdos_tokens), the length taken
 * (O2:0EAE), then the first byte set to 0 (O2:0ECA) */
void pdos_arrive_text(PdosArrive *a, const uint8_t *sec, uint32_t n, const char *const vals[PDOS_TOKENS]);
/* the set-up's drawing (O2:0C06..0EAA; the text not touched): page 0 filled ECh, page 1 from PLANET1 with the two
 * moves, PLANET1's palette into m->dac (its m0 range), page 0 filled again, the locals.  1, or 0 when PLANET1 is
 * missing (page 0 is filled, page 1 and the DAC are left) */
int pdos_arrive_begin(PdosArrive *a, PdosMach *m, const PdosPic *planet1, const PdosPic *planet2);
/* the pan step at column a->k (O2:10D7..10C8 without the waits); 0 when the pan has ended (a->k >= 320) */
int pdos_arrive_step(PdosArrive *a, PdosMach *m);
/* the pan's end (O2:11BE..11DC): the rest of the text after the last chunk, its length, the position -1 */
void pdos_arrive_rest(PdosArrive *a);
/* O2:11AB..11B6: the page word 0 and G#31(0) (on EGA page 0 shown again; on VGA nothing) */
void pdos_arrive_page0(PdosArrive *a, PdosMach *m);
/* the next chunk of the rest (O2:137E..13BB): 1 when it is drawn (a->start; its '^' replaced by 0), 0 at the end */
int pdos_arrive_next(PdosArrive *a);
/* the chunk's drawing (O2:13BE..142D): page 1's top band (0, 0, 320, 32) to page 0, the chunk at (160, 5) colour 11
 * and (160, 4) colour 15 in font 6, the dot (280, 32) in colour 15 */
void pdos_arrive_chunk(PdosArrive *a, PdosMach *m);
/* the rest's dot (O2:1418..142D on, O2:143C..1450 off): PutPixel(280, 32, 15 or 0) on page 0 */
void pdos_arrive_dot(PdosMach *m, int on);
/* a picture into page 1 without its palette (R:1FA1:0254(1, name): SPACEST.PIC, O2:11FF..120C); 0 when missing */
int pdos_arrive_page1(PdosMach *m, const PdosPic *pic);
/* page 0 filled 0 (O2:1233..1246), the DAC from `pal` (R:1FA1:026C; NULL or EGA: left), page 1 to page 0
 * (O2:1277..128F) */
void pdos_arrive_show(PdosMach *m, const PdosPic *pal);
/* page 1 to page 0 (G#20 (0, 0, 320, 200); O2:1376 after the sad palace) */
void pdos_arrive_copy1(PdosMach *m);
/* the end's fill (O2:1500..1513): page 0 filled 0; on EGA first `sprites` back into page 3 (O2:14C6..14E7,
 * R:1FA1:0254(3, "sprites.pic"); NULL: left) */
void pdos_arrive_clear(PdosMach *m, const PdosPic *sprites);

#endif /* PDOS_SCN_ARRIVE_H */
