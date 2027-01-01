/*
 * psnes_name.h - the SNES graphics' city name page (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md 23).
 *
 * The core asks for a city's name with PromptCityName (10F0:0000; from 1040:00FF for a new city, from 1030:5F7F for
 * the City Menu's Rename): the text entry dialog of template 137 (RunTextEntryDialog 10F0:0066: its EDIT 103 with
 * the city's name wholly selected, at most 31 characters; Enter or its OK 101 takes a text that is not empty, an
 * empty one beeps; Escape or its Cancel 102 keeps the city's name, and for a new city founds none: 1040:0107).
 * While that dialog is the active window the profile shows the edition's name page instead, the page the cartridge
 * shows for both: the city's name and the year on top, the name box and the letter grid (C2:4574), drawn over the
 * setup's NAME template (record 11).  The text and the caret are the core's EDIT's; the page's keys and grid send
 * the core's own characters and buttons.  Nothing of the core is written.
 * Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_NAME_H
#define CIV_PSNES_NAME_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_ppu.h"

#define PSNES_NAME_TEXT 64
#define PSNES_NAME_COLS 12              /* the letter grid: 12 cells of 16 x 16 a row, 6 rows from (32, 96) */
#define PSNES_NAME_ROWS 6
#define PSNES_NAME_KEEP_CELL 70         /* the cell of the edition's cursor at the start: the keep arrow */

enum { PSNES_NAME_NONE = 0, PSNES_NAME_FOUND, PSNES_NAME_RENAME };
/* the grid's cells beyond the characters: the edition's codes FDh (back), FEh (keep the name), FFh (enter) */
enum { PSNES_NAME_BACK = 0x100, PSNES_NAME_KEEP, PSNES_NAME_ENTER };

typedef struct PsnesNameModel {
    int kind;                           /* PSNES_NAME_*: none, a new city's name, a city's new name */
    char heading[PSNES_NAME_TEXT];      /* the city's name as the core holds it (kept by Escape), folded */
    char edit[PSNES_NAME_TEXT];         /* the core's EDIT text, folded */
    int caret;                          /* the caret in edit */
    int focus;                          /* the EDIT has the focus: its caret shows */
    int year;                           /* the core's game year (negative: BC) */
    int cell;                           /* the bracket's grid cell (row * 12 + column) */
} PsnesNameModel;

/* p (a copy of the setup's NAME template) made the page of m: the city's name in tiles 120h..129h from column 4 of
 * BG1's rows 2, 3 (the template's heading place cleared), the year's digits (020h + d over 030h + d, palette 2)
 * right-aligned to column 23 and the era at row 3 columns 25, 26, the edit text and the caret (text_draw), the
 * quill (object 0) hidden and the bracket (objects 1..4) at m->cell.  rom: the image without its copier header. */
void psnes_name_compose(PsnesPpu *p, const uint8_t *rom, uint32_t size, const PsnesNameModel *m, int caret_on);
/* the name box of the NAME template's state p: the last 10 characters of edit up to caret in BG1 tiles 100h..109h,
 * head's first 10 in tiles 120h..129h (each a glyph of the in-game font D2:0000 over two tiles 10h apart), the
 * caret objects 5 and 6 at the caret (hidden unless caret_on) */
void psnes_name_text(PsnesPpu *p, const uint8_t *rom, uint32_t size, const char *edit, int caret, const char *head,
                     int caret_on);
/* the grid's cell at the page's point (x, y) (PI_FRAME_SNES: the frame's line y shows the page's row y + 1), -1 */
int psnes_name_cell(int x, int y);
/* 1 when an EDIT text of len characters is wholly selected (anchor, caret): the name the core proposes, which the
 * page shows as the edition's empty box */
int psnes_name_proposal(int len, int anchor, int caret);
/* the cell's key: its character (the edition's middle dot as a space), PSNES_NAME_BACK, _KEEP or _ENTER; 0: none */
int psnes_name_key(int cell);

void psnes_name_reset(void);
void psnes_name_event(const ObsEvent *e);
void psnes_name_probe(const ObsProbe *p);
/* 1 while the core's city name dialog is the active window with its EDIT read */
int psnes_name_ready(void);
const PsnesNameModel *psnes_name_model(void);
/* changes whenever the model changes */
uint32_t psnes_name_generation(void);
/* the core's EDIT (0: none), the window the passed keys go to */
uint16_t psnes_name_edit(void);
/* the page's input other than the keys passed to the core's EDIT (PI_FRAME_SNES points): Escape the core's Cancel;
 * the pointer moves the bracket; a click on a cell types its character (the core's own WM_CHAR), "back" or the
 * right button (the edition's B) a backspace, "enter" the core's OK, "keep" the name at the top: for Rename the
 * core's Cancel, for a new city its OK with the proposed name (typed back first when changed); returns the events */
int psnes_name_filter(const HostEvent *e, HostEvent *out, int max);
/* a queued button's click once the dialog is still the page's */
int psnes_name_release(HostEvent *out, int max);
#endif
