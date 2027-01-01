/*
 * psnes_menu.h - the SNES graphics' menu bar and menus (OPT-GFX-SNES-04; docs/snes-graphics-record.md 14).
 *
 * The user's rule 4 (D-SNES-GFX-USER-20261030): the SNES edition's vertical menus become top menus like the other
 * editions', with their titles and items (the core's: the SNES edition has no titles to group its entries under),
 * drawn in the edition's in-game font (D2:0000) and its menu box (the frame of the unit and game menus: BG1 tiles
 * 10h..12h of the play screen in palette 0; the chosen entry's letters in palette 1's red).  Each element is drawn in
 * place over the core's: the bar over the map window's bar, a popup inside the core popup's frame, an item on its row,
 * so every point keeps the core's meaning (the input stays the core's) and the windowless canvas (wl.c) moves them as
 * it moves the core's.  Portable C; the model is read under the observer only.
 */
#ifndef CIV_PSNES_MENU_H
#define CIV_PSNES_MENU_H
#include <stdint.h>

#include "frame.h"

#define PSNES_MENU_TITLES 16
#define PSNES_MENU_ITEMS 48
#define PSNES_MENU_POPUPS 7             /* the menu loop's levels after the bar (W16Q_MENU_LEVELS - 1) */
#define PSNES_MENU_TEXT 64
#define PSNES_MENU_BARVIS 16            /* the bar's visible parts */

#define PSNES_MF_GRAYED 0x0003u         /* the core's MF_GRAYED | MF_DISABLED */
#define PSNES_MF_CHECKED 0x0008u
#define PSNES_MF_POPUP 0x0010u
#define PSNES_MF_SEPARATOR 0x0800u

/* the box's colours (palette 0 of the play screen: 3 the fill, 1 the letters' stroke, 2 their shadow) */
#define PSNES_MENU_FILL 0x009C9CACu
#define PSNES_MENU_INK 0x00202931u
#define PSNES_MENU_SHADOW 0x00E6E6E6u
#define PSNES_MENU_GRAY 0x00837B8Bu     /* 4: a grayed entry's stroke */
#define PSNES_MENU_DARK 0x00625A6Au     /* 5 */
#define PSNES_MENU_DARKER 0x0041314Au   /* 6 */
#define PSNES_MENU_RED 0x009C0829u      /* palette 1's 1: the chosen entry's stroke */

typedef struct PsnesMenuItem {
    uint16_t flags;                     /* the core's MF_ bits */
    int16_t mnemonic;                   /* the underlined letter's index in text, -1: none */
    char text[PSNES_MENU_TEXT];         /* what the core shows ('&' removed, cut at the tab) */
    char accel[PSNES_MENU_TEXT];        /* the part after the tab (empty: none) */
    PresentRect r;                      /* the title's or the row's rectangle (frame) */
} PsnesMenuItem;

typedef struct PsnesMenuPopup {
    PresentRect frame;                  /* the core popup's rectangle, without its shadow */
    int n, sel;                         /* items; the highlighted one, -1: none */
    PsnesMenuItem item[PSNES_MENU_ITEMS];
} PsnesMenuPopup;

typedef struct PsnesMenuModel {
    PresentRect bar;                    /* the map window's menu bar (empty: none) */
    int nbarvis;                        /* the parts of it the window shows (another window may cover the rest) */
    PresentRect barvis[PSNES_MENU_BARVIS];
    int ntitles, sel;                   /* sel: the highlighted title, -1: none */
    PsnesMenuItem title[PSNES_MENU_TITLES];
    int npop;                           /* the open popups (the system menu's are left to the core) */
    PsnesMenuPopup pop[PSNES_MENU_POPUPS];
} PsnesMenuModel;

/* the menu of window hwnd as the core shows it now (cleared first): 1 with a bar, else 0 (always 0 without the
 * observer) */
int psnes_menu_read(PsnesMenuModel *m, uint16_t hwnd);
/* the bar and the popups of m over f in the SNES style; rom: the cartridge image (the font) */
void psnes_menu_draw(PresentFrame *f, const uint8_t *rom, const PsnesMenuModel *m);
/* the rectangles m covers (the bar first, then the popups) into out[0..max), their count */
int psnes_menu_rects(const PsnesMenuModel *m, PresentRect *out, int max);
/* the edition's menu box over r in f: its five rows of frame, the bolts in the corners, the fill inside */
void psnes_menu_box(PresentFrame *f, const PresentRect *r);
/* the same, drawn only inside clip (NULL: everywhere) */
void psnes_menu_box_in(PresentFrame *f, const PresentRect *r, const PresentRect *clip);
/* the in-game font's glyph `code` (psnes_font_code), its pixel (col 0..7, row 0..15): 0 blank, 1 stroke, 2 shadow */
unsigned psnes_glyph_px(const uint8_t *rom, unsigned code, unsigned col, unsigned row);
#endif
