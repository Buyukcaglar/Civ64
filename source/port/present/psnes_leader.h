/*
 * psnes_leader.h - the SNES graphics' leader audiences: the core's leader screen (dialog 142, from LoadLeaderScreen
 * 1160:2A38 to CloseLeaderScreen 1160:2E03) and its speeches (ShowLeaderMessage 1160:328E, its MenuZ) as the
 * edition's diplomacy screen (OPT-GFX-SNES-05, fourth part; docs/snes-graphics-record.md 29).
 *
 * The edition's audience (D0:BF6F, A the civilization): the leader's picture in its frame (each of the 14 leaders its
 * own, with its court, side panels and colours; the leader is the civilization's block +1, 7E:7621 + 67 (civ - 1),
 * 1..14: Romans .. Indians, Russians .. Mongols), the text box below it (BG1 tile rows 17..26, columns 1..30: five
 * 16-pixel lines of 30 letters, 4-bit tiles 100h.. drawn as a bitmap, the letters colour 1, their shadow 2, the box 3)
 * and the quill (object 0, at 7E:009D/009F).  A choice's options start with the circle (code 4Eh); the chosen one's
 * lines are in palette 1 (light red letters on a lighter bar), the quill at x 128 by its first line; a speech longer
 * than the box goes on a page at a time, the quill at the box's bottom (the port puts the quill below the screen: its
 * only pointer is the mouse's torch, psnes_pointer.h).  While it waits (D0:E468) the eyes blink
 * (D0:ECD3, at intervals of the cartridge's own random numbers) and the court moves (D0:EBF6); a hostile speech turns
 * the face (D0:EB1E, a toggle: 7E:0120 FFh hostile, 0 not).
 *
 * The profile runs D0:BF6F itself on a copy of its machine taken at the edition's Birth's start, the core civ's
 * tribe's leader (psnes_leader_of_tribe), up to its first speech (D0:BFAB: the screen set up and faded in), then sends
 * the CPU to the wait loop (D0:E469), where it stays (no button is pressed): the face lives on its own.  The face is
 * turned hostile while the core's g_leaderMood is 2 (a call of D0:EB1E from the loop, back to it).  The text box and
 * the quill's place are written into the copy from the core's speech: its MenuZ text (psnes_dialog_menuz) wrapped at 30
 * letters, its options (the disabled ones left out) after the circle, the core's selection on the bar; a longer speech
 * in pages (five rows a page from the first; the last page the speech's last rows with the options, repeating rows of
 * the page before when they would not fit otherwise).  Nothing of the core is written (P0).  Portable C; the bridge
 * under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_LEADER_H
#define CIV_PSNES_LEADER_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_dialog.h"
#include "psnes_machine.h"

#define PSNES_LEADER_CALL 0x1E00u       /* the work RAM's place of the call (7E:1E00) */
#define PSNES_LEADER_READY 0xD0BFABu    /* D0:BF6F's screen set up, before its first speech (D0:E3E1) */
#define PSNES_LEADER_LOOP 0xD0E469u     /* D0:E468's wait loop (after its PHP) */
#define PSNES_LEADER_WAIT 0xD0E46Fu     /* .. after its frame's wait: where the face is turned */
#define PSNES_LEADER_ROWS 5             /* the box's lines */
#define PSNES_LEADER_COLS 30            /* their letters */
#define PSNES_LEADER_X 8                /* the box's first letter (frame pixels) */
#define PSNES_LEADER_Y 135
#define PSNES_LEADER_CIRCLE '\x01'      /* a row's circle (the font's 4Eh) */

typedef struct PsnesLeaderPage {
    int rows;                           /* the rows used, 0..5 */
    char row[PSNES_LEADER_ROWS][PSNES_LEADER_COLS + 1];
    int option[PSNES_LEADER_ROWS];      /* each row's option (the core's index), -1: the speech's text */
    int more;                           /* a page follows */
} PsnesLeaderPage;

/* the edition's leader of the core's tribe id (g_playerCivId: 1..7 Romans .. Indians, 9..15 Russians .. Mongols; 0 and
 * 8 the placeholders): 1..14, 0 for none */
int psnes_leader_of_tribe(int tribe);
/* m, a copy of the machine at the edition's Birth's start: the leader (1..14) as civilization 1's, the CPU in
 * native mode at a call of D0:BF6F (A 1) placed at 7E:1E00, which ends in a branch to itself; 0 for another leader */
int psnes_leader_setup(PsnesMachine *m, int leader);
/* m stopped at PSNES_LEADER_READY: its CPU to the wait loop, no stop */
void psnes_leader_wait(PsnesMachine *m);
/* m stopped at PSNES_LEADER_WAIT: a call of D0:EB1E (the face turned) that returns to the loop; the stop kept at
 * PSNES_LEADER_WAIT (reached again once it is done).  0 when the stack is not in the low work RAM. */
int psnes_leader_turn(PsnesMachine *m);
/* 1 when m's face is the hostile one (7E:0120) */
int psnes_leader_hostile(const PsnesMachine *m);
/* a speech's pages (t's title and options; disabled options left out): page k (clamped to the last) into out; when
 * the options alone are more than the box's lines, whole options from the first that show the selection sel; the
 * number of pages (at least 1) */
int psnes_leader_pages(const PsnesDialogModel *t, int k, int sel, PsnesLeaderPage *out);
/* page p written into m: the box's tiles (rom: the in-game font; NULL p: an empty box), the chosen option's lines
 * in palette 1, the quill below the screen (the mouse's torch is the only pointer, record 39) */
void psnes_leader_write(PsnesMachine *m, const uint8_t *rom, const PsnesLeaderPage *p, int sel);
/* what a press at the frame's (x, y) is on page p: an option's index (the core's), PSNES_LEADER_HIT_BOX elsewhere
 * in the box, PSNES_LEADER_HIT_OUT outside it */
enum { PSNES_LEADER_HIT_BOX = -1, PSNES_LEADER_HIT_OUT = -2 };
int psnes_leader_hit(const PsnesLeaderPage *p, int32_t x, int32_t y);

/* the bridge: the screen from LoadLeaderScreen's entry (the civ's tribe's leader) to CloseLeaderScreen's or
 * EndLeaderAudience's; a speech while the MenuZ of ShowLeaderMessage (1160:337D) runs, its text read at its entry */
typedef struct PsnesLeaderModel {
    int civ, leader;                    /* the core's civ, the edition's leader (1..14) */
    int speech;                         /* a speech is shown: text */
    PsnesDialogModel text;              /* its window (the leader's), title, options, disabled options */
} PsnesLeaderModel;

void psnes_leader_reset(void);
void psnes_leader_probe(const ObsProbe *p);
/* 1 while the screen is up and its window is the active one */
int psnes_leader_ready(void);
const PsnesLeaderModel *psnes_leader_model(void);
uint32_t psnes_leader_generation(void); /* changes with a new screen */
uint32_t psnes_leader_speech(void);     /* changes with a new speech */
int psnes_leader_sel(void);             /* the core's selection (g_menuSelection) while a speech is shown, else -1 */
int psnes_leader_mood(void);            /* g_leaderMood: 2 hostile */
int psnes_leader_page(void);            /* the speech's page shown */
/* 1 while a page of the speech follows the one shown: a key or a click turns it (psnes_leader_next) */
int psnes_leader_paging(void);
void psnes_leader_next(void);
/* a press on the last page: on an option, the core's click on it (on the chosen one: OK); in the box of a speech
 * without options, OK; else nothing.  The number of events in out, 0 when e is taken. */
int psnes_leader_filter(const HostEvent *e, HostEvent *out, int max);
#endif
