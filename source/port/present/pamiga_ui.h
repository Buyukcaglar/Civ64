/* Native menu geometry from0x5a05c/0x5a588, shared by rendering and hit testing.
 * These are presentation descriptions only; no core input is posted here. */
#ifndef CIV_PAMIGA_UI_H
#define CIV_PAMIGA_UI_H
#include "pamiga_draw.h"

#define PAMIGA_MENU_LINES 32
#define PAMIGA_MENU_TEXT 2048
typedef struct PamigaMenuLine { uint16_t offset, length; int16_t item; } PamigaMenuLine;
typedef struct PamigaMenu {
    const AmigaFont *font;
    int16_t x, y, width, height, row_height;
    uint16_t lines, items;
    uint32_t disabled;
    int textured; /* caller already filled the even-y frame and its texture */
    int external_frame; /* extended advisor frame drawn by caller */
    PamigaMenuLine line[PAMIGA_MENU_LINES];
    uint8_t text[PAMIGA_MENU_TEXT];
} PamigaMenu;
/* Only complete LF-terminated lines are admitted, as original0x5a588. Odd y:
 * frameless form. Font height9 has an8-pixel row cadence (native special case). */
int pamiga_menu_build(PamigaMenu *menu, const AmigaFont *font, const uint8_t *text,
                      uint32_t length, int16_t x, int16_t y);
/* Draw a complete menu. A frameless menu requires its pristine background to
 * be restored first, including on selection changes (otherwise old highlight
 * pixels remain). Scene owners repaint from their retained source image. */
void pamiga_menu_draw(PamigaCanvas *canvas, const PamigaMenu *menu, int selection);
void pamiga_menu_frame(PamigaCanvas *canvas,int16_t x,int16_t y,int16_t width,int16_t height,int fill);
/* -1 outside an item. Points are unscaled native canvas coordinates. */
int pamiga_menu_hit(const PamigaMenu *menu, int32_t x, int32_t y);
#endif
