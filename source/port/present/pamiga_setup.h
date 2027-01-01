/* Native Amiga setup composition, from0x75000 and0xb50e2..0xb588c.
 * Read-only view model: the game still owns choices, names and actions. */
#ifndef CIV_PAMIGA_SETUP_H
#define CIV_PAMIGA_SETUP_H
#include "pamiga_assets.h"
#include "pamiga_ui.h"

enum { PAMIGA_SETUP_DIFFICULTY = 0, PAMIGA_SETUP_COMPETITION,
       PAMIGA_SETUP_TRIBE, PAMIGA_SETUP_TRIBE_NAME, PAMIGA_SETUP_LEADER_NAME };
typedef struct PamigaSetupView {
    int step, selection;
    int difficulty;                 /*0..4; -1 before the choice*/
    int competition;                /*menu row0..4 =7..3 civilizations*/
    int tribe;                     /*source record1..7 or9..15;0 custom*/
    uint8_t tribe_name[256];        /*display bytes folded to the Amiga font*/
    uint8_t edit_text[256];         /*never raw Win16 high-bit text/pen escapes*/
    uint16_t caret, selection_start, selection_end;
    int caret_visible;
} PamigaSetupView;
typedef struct PamigaSetup {
    const PamigaAssets *assets;
    const AmigaImage *diffs, *palette;
    PamigaCanvas canvas;
    PamigaMenu menu;
    int menu_active;
    uint16_t edit_first;
} PamigaSetup;
int pamiga_setup_init(PamigaSetup *setup, const PamigaAssets *assets);
void pamiga_setup_free(PamigaSetup *setup);
/* Rebuilds from pristine DIFFS, including previous choices, then draws the
 * current menu or name field. Returns0 if a required source span is unavailable. */
int pamiga_setup_draw(PamigaSetup *setup, const PamigaSetupView *view);
#endif
