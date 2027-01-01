/*
 * psnes_slots.h - the SNES graphics' load and save pages (OPT-GFX-SNES-05, eleventh part;
 * docs/snes-graphics-record.md 36).
 *
 * The edition keeps one game in its battery memory: Save in its play menu asks "Save Game?" (Yes, No) in its message
 * box, then shows a bar and "Saved"; its title then offers CONTINUE beside START, which resumes that game (the
 * viewer).  The core's two game choosers (present/slots.h: Load a Saved Game, LoadGameFromFileDialog's call at
 * 11E0:0802, row 4; Save Game, SaveGameAsDialog's ShowSaveFileDialog at 1198:0178, row 29) are shown as the
 * edition's message box holding the other ports' ten slots (the ten newest .SAV files, newest first, each described
 * from its own header, pdos_scn_slots.h): Save over the play map, Load on the title menu's backdrop.  The core
 * still reads and writes the files; the replay's chooser stays the host's.
 *
 * A row: the leader's and the civilization's names, the year at the row's right end ("Caesar, Romans    4000 BC"),
 * a file whose header the core would reject its name, an empty slot "(Empty)".  The chosen row is red, as the
 * edition's message box shows its choices.  Input: Up and Down (Page Up, Page Down, Home and End to the ends),
 * Return or Space chooses, Escape cancels, a letter or a digit moves to the next row starting with it; a press on a
 * row selects it, the selection follows the pointer while a button is held, the release on a row chooses it, a press
 * and release outside the box cancels.  Load: an empty slot cancels.  Save: an empty slot gives the first free
 * CIVILn.SAV; a used one its file, replaced without a question (as on the other ports' slot screens).  Save starts
 * on the slot of the file last chosen on a slot page of this run.
 *
 * The pure part works on a PsnesSlots; the bridge (under the observer) keeps one, opened by present/slots.c inside
 * the core's chooser.  Portable C.
 */
#ifndef CIV_PSNES_SLOTS_H
#define CIV_PSNES_SLOTS_H
#include <stdint.h>

#include "dos/pdos_scn_slots.h"
#include "frame.h"
#include "host.h"
#include "observe.h"
#include "psnes_dialog.h"

#define PSNES_SLOTS_ROW 27              /* a row's letters: the box's 224 pixels less the options' indent, at 8 */
#define PSNES_SLOTS_W 240               /* the box: the edition's message box (30 letters inside 32 tiles) */
#define PSNES_SLOTS_H (2 * PSNES_DLG_INSET + (PDOS_SLOTS_N + 1) * PSNES_DLG_LINE + PSNES_SLOTS_GAP)
#define PSNES_SLOTS_GAP 4               /* psnes_dialog.c's gap between the title and the options */
#define PSNES_SLOTS_HWND 0xFFFFu        /* the box's model is no core window's */

enum { PSNES_SLOTS_NONE = 0, PSNES_SLOTS_LOAD = 1, PSNES_SLOTS_SAVE = 2 };
/* psnes_slots_hit's results besides a row (0..9) */
enum { PSNES_SLOTS_IN_BOX = -1, PSNES_SLOTS_OUT = -2, PSNES_SLOTS_ELSEWHERE = -3 };

typedef struct PsnesSlots {
    int save;                           /* 1: Save, 0: Load */
    int sel;                            /* the chosen row */
    char row[PDOS_SLOTS_N][PSNES_SLOTS_ROW + 1];
    char file[PDOS_SLOTS_N][13];        /* each slot's file, "" for an empty slot */
    char free_name[13];                 /* Save: the empty slots' file, "" when there is none */
    int mouse, press;                   /* the buttons down (1 left, 2 right); where the press was (psnes_slots_hit) */
    int placed;                         /* the box has a place */
    uint8_t frame;                      /* the input frame of that place (PI_FRAME_SNES or PI_FRAME_WINDOWS) */
    PresentRect box;
    uint8_t keys[256];                  /* taken keys, until their release */
    uint32_t generation;                /* changes when the page looks different */
} PsnesSlots;

/* a slot's row into out (PSNES_SLOTS_ROW + 1 bytes): h's leader and civilization (folded, cut to leave the year)
 * and its year at the right end; with h NULL the file's name, or "(Empty)" with no name either */
void psnes_slots_describe(const PdosSlotHeader *h, const char *file, char *out);
/* s's box centred in a w x h frame whose points come in the input frame `frame` */
void psnes_slots_place(PsnesSlots *s, uint8_t frame, int32_t w, int32_t h);
/* the box as psnes_dialog_draw draws it: the title, the ten rows as options, the selection red */
void psnes_slots_dialog(const PsnesSlots *s, PsnesDialogModel *d);
/* the row (0..9) at e's point, PSNES_SLOTS_IN_BOX elsewhere in the box, PSNES_SLOTS_OUT outside it, or
 * PSNES_SLOTS_ELSEWHERE for a point of another frame (or no place yet) */
int psnes_slots_hit(const PsnesSlots *s, const HostEvent *e);
/* one host event: 1 chosen (name: the file), -1 cancelled, 0 going on */
int psnes_slots_step(PsnesSlots *s, const HostEvent *e, char name[13]);

/* ---- the bridge (present/slots.c's back end 4; the profile draws) ----------------------------------------------- */
void psnes_slots_reset(void);
void psnes_slots_probe(const ObsProbe *p);
/* the chooser being entered: PSNES_SLOTS_LOAD, _SAVE or _NONE */
int psnes_slots_pending(void);
/* the files listed and the page made: 1, or 0 (the host's chooser) */
int psnes_slots_open(void);
/* present_slots_event's results (PRESENT_SLOTS_GOING, _CHOSEN with name, _CANCELLED) */
int psnes_slots_input(const HostEvent *e, char name[13]);
/* the keys the page took keep being taken until their release, after it closes */
int psnes_slots_key_filter(const HostEvent *e);
void psnes_slots_close(void);
int psnes_slots_live(void);
/* the open page (valid while live) */
PsnesSlots *psnes_slots_page(void);
/* the profile: 1 while the save page is drawn over the play frame (psnes_play.c draws the box) */
void psnes_slots_on_play(int on);
/* the box over the play frame (w x h) when the save page is shown there: 1 with d */
int psnes_slots_play(int32_t w, int32_t h, PsnesDialogModel *d);
#endif
