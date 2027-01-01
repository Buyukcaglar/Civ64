/*
 * psnes_brief.h - the SNES graphics' briefing (OPT-GFX-SNES-05; docs/snes-graphics-record.md 35).
 *
 * The edition has no briefing: after its setup the Birth names the player. The core's (RunNewGameSetup's dialog 151,
 * 10E8:10B9: the king's picture of the difficulty level and its text, the wait at 10E8:1251) is shown as a page of the
 * edition's setup: its tribe page (a portrait over the stack of cards, the large box) with the heading cleared, the
 * portrait of the core's level taken from its difficulty page (the five 3 x 3 blocks of 16 x 16 objects, palettes 1
 * to 5; both pages hold all five in the same tiles and colours), the quill hidden and the core's text in the box in
 * the in-game font, seven lines a page. Nothing of the core is written. Portable C; the reading under CIV_OBSERVER.
 */
#ifndef CIV_PSNES_BRIEF_H
#define CIV_PSNES_BRIEF_H
#include <stdint.h>

#include "psnes_ppu.h"

#define PSNES_BRIEF_COLS 24             /* the box's letters a line (its columns 4..27) */
#define PSNES_BRIEF_ROWS 7              /* its lines (rows 12..25, 16 pixels each) */
#define PSNES_BRIEF_LINES 28            /* the most lines kept */

typedef struct PsnesBriefModel {
    int level;                          /* the core's difficulty level 0..4 */
    int nlines, first;                  /* the lines, the page's first */
    char line[PSNES_BRIEF_LINES][PSNES_BRIEF_COLS + 1];
} PsnesBriefModel;

/* text (20h..7Eh, blanks) wrapped into m's lines at PSNES_BRIEF_COLS letters (after the last blank that fits, a
 * longer word at the letter), m->first 0; the count */
int psnes_brief_wrap(const char *text, PsnesBriefModel *m);
/* the tribe page's copy p made the briefing page: BG1's heading rows 1, 2 cleared, the box's inside (rows 12..25,
 * columns 4..27) its fill, the quill (object 0) hidden, and the portrait objects (7..9, 12..14, 17..19) given the
 * tiles and palette of level's block on the difficulty page diff (its objects 7 + 25 level + 5 r + c). 1 with that
 * portrait; 0 when either page's objects are not as expected (the tribe page's own portrait kept) */
int psnes_brief_page(PsnesPpu *p, const PsnesPpu *diff, int level);
/* m's page in the box over the frame px (256 x 224; page row y on frame row y - 1) in the in-game font, in p's BG
 * palette 1 (stroke colour 1, shadow colour 2); rom: the cartridge image */
void psnes_brief_text(uint32_t *px, const uint8_t *rom, const PsnesPpu *p, const PsnesBriefModel *m);

void psnes_brief_reset(void);
/* the core's briefing text (g_messageText) and level read for its window hwnd, once a window: 1 with lines */
int psnes_brief_read(uint16_t hwnd);
const PsnesBriefModel *psnes_brief_model(void);
uint32_t psnes_brief_generation(void);
/* 1 while lines follow the page */
int psnes_brief_more(void);
/* the next page (nothing after the last) */
void psnes_brief_next(void);
#endif
