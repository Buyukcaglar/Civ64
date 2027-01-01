/*
 * psnes_dialog.h - the SNES graphics' message and choice boxes: the core's text dialogs (ShowTextDialog 1220:00D2,
 * its MenuZ 1220:0156) drawn in place as the edition's message box (OPT-GFX-SNES-05, first part;
 * docs/snes-graphics-record.md 26).
 *
 * The edition shows its messages in the menu box of the play screen (BG1 entries 10h corner, 11h edge, 12h side,
 * 13h fill) with the text in the in-game font, two 16-pixel lines a page from 8 pixels inside the frame (the viewer:
 * the state pt_city's tip at rows 21..26); a choice's entries are its menu's, the chosen one in palette 1's red.  It
 * has no pictures in its boxes.  The core's box: dialog 136 (or 145 with Help), a picture at its left (a report's
 * slice or an advisor's portrait, g_messagePicture, with its caption "Spies report:" ...), the text before the first
 * '_' wrapped as its title, each further segment an option (a RanDoMRadio control 500 + i, the selection
 * g_menuSelection; g_messageUnderscoreAsList: plain lines), OK (101) and Help (102) at the bottom.
 *
 * The box is drawn over the core's dialog window (its visible parts): the frame, the caption, the title wrapped at the
 * edition's 8-pixel advance (the letters closed up when it would not fit), the options in rows (one or two columns),
 * the core's buttons at their own places with their labels.  The input stays the core's: keys go to MenuZ, a press
 * on an option's row is a click on its control, the buttons are the core's own, the rest of the box takes no click.
 *
 * The edition has no newspaper: its news (a famine, a wonder, a government fallen) comes in the message box.  While
 * the core's ShowNewspaper (1138:0000) shows its page (dialog 148), its headline (g_messageText) is the box's text;
 * the box is fitted to it (at most the edition's 32 tiles) in the middle of the core's window, the rest of that
 * window shows the map below (psnes_play.c, where the map covers it; else the box fills the window).  The input is
 * the core's: its WaitForKeyOrClick takes any key or click.  A discovery (CompleteResearch's picture page, dialog 146
 * or 147) is shown the same way, its text g_messageText at that dialog's creation: the edition tells a discovery in
 * its message box too ("...'s scientists" / "The secret of ... has been discovered!", messages 3Bh and 3Ch, C0:E910).
 *
 * The core's other boxes over the map are drawn the same way over their windows: an active message box (#MsgBox: its
 * caption, lines and up to three buttons), a note (ShowTextNoteDialog, dialog 135: Instant Advice, the errors, help;
 * its title as the caption, the text, OK), Find City (131: its prompt, the rows its list shows, the chosen one red,
 * a click on a row the core's click on it) and the unit stack (141: a row a unit with its icon as on the map, the
 * cartridge's name, (V) for a veteran and its home city; a click on a row the core's click on that row).
 * Portable C; the model is read under the observer only.
 */
#ifndef CIV_PSNES_DIALOG_H
#define CIV_PSNES_DIALOG_H
#include <stdint.h>

#include "frame.h"
#include "host.h"
#include "observe.h"
#include "psnes_map.h"

#define PSNES_DLG_OPTIONS 24            /* SplitMenuText's most */
#define PSNES_DLG_OPTION 64
#define PSNES_DLG_TITLE 640
#define PSNES_DLG_CAPTION 32
#define PSNES_DLG_VIS 16
#define PSNES_DLG_BUTTONS 3             /* OK and Help; a message box's three */
#define PSNES_DLG_LINES 32
#define PSNES_DLG_INSET 8               /* the text from the box's edges (the edition's: one tile) */
#define PSNES_DLG_LINE 16               /* a line's height (the font's) */

/* the spaceship's launch in the edition's words (psnes_dialog_launch) */
enum { PSNES_DLG_SAY = 1, PSNES_DLG_ASK };
/* the box's source */
enum { PSNES_DLG_MENU = 0, PSNES_DLG_NEWS, PSNES_DLG_MSGBOX, PSNES_DLG_NOTE, PSNES_DLG_LIST, PSNES_DLG_STACK };

typedef struct PsnesDialogButton {
    PresentRect r;                      /* the core button's rectangle */
    char text[16];                      /* its label ('&' removed) */
    int pressed;
} PsnesDialogButton;

typedef struct PsnesDialogModel {
    uint16_t hwnd;                      /* the core's dialog, 0: none */
    PresentRect box;                    /* its window's rectangle */
    int nvis;                           /* the parts of it shown */
    PresentRect vis[PSNES_DLG_VIS];
    char caption[PSNES_DLG_CAPTION];    /* the picture's caption, empty: none */
    char title[PSNES_DLG_TITLE];        /* folded to 20h..7Eh, '\n' a line break */
    int n, cols, list, sel;             /* options; their columns; plain lines; the core's selection */
    uint32_t disabled;                  /* bit i: option i disabled */
    char option[PSNES_DLG_OPTIONS][PSNES_DLG_OPTION];
    int nbut;
    PsnesDialogButton but[PSNES_DLG_BUTTONS];
    int kind;                           /* PSNES_DLG_*; NEWS: the headline the title, the input the core's */
    int indent;                         /* the options' letters after this many pixels (STACK: the icon) */
    int backdrop;                       /* 1: the edition's black screen around the box (the launch) */
    PresentRect area;                   /* LIST: the core list's place, the rows in it (empty: below the text) */
    int16_t icon[PSNES_DLG_OPTIONS];    /* STACK: each row's unit, civ << 8 | type */
    int16_t px[PSNES_DLG_OPTIONS];      /* LIST, STACK: each row's click point in the core's window */
    int16_t py[PSNES_DLG_OPTIONS];
} PsnesDialogModel;

typedef struct PsnesDialogLine {
    int start, len;                     /* the title's characters */
    int32_t y;
} PsnesDialogLine;

typedef struct PsnesDialogLayout {
    int prop;                           /* the letters closed up */
    int fits;                           /* everything above the buttons */
    int32_t x, right, bottom;           /* the text's left and right edges, the content's limit */
    int32_t cap_y;                      /* the caption's line, -1: none */
    int nlines;
    PsnesDialogLine line[PSNES_DLG_LINES];
    PresentRect opt[PSNES_DLG_OPTIONS]; /* each option's row */
} PsnesDialogLayout;

/* the title text t (the core's bytes up to n, or its NUL) folded into out (cap bytes with the NUL): '\r' and '\n'
 * a line break, the rest pdos_fold's; the length */
size_t psnes_dialog_fold(const char *t, size_t n, char *out, size_t cap);
/* m's text laid out in its box (rom: the font); 1 when it fits above the buttons */
int psnes_dialog_layout(const uint8_t *rom, const PsnesDialogModel *m, PsnesDialogLayout *l);
/* m drawn over f in its visible parts (a: the map's art for the stack's icons, NULL: none) */
void psnes_dialog_draw(PresentFrame *f, const uint8_t *rom, const PsnesDialogModel *m, const PsnesMapArt *a);
/* the newspaper's box: m with its box fitted to the title (lines of at most PSNES_DLG_FIT pixels, or the window's
 * width, the letters closed up when the lines would not fit its height) in the middle of m's box, its visible parts
 * cut to it, into out */
#define PSNES_DLG_FIT 240               /* the edition's message box: 30 letters inside its 32 tiles */
void psnes_dialog_fit(const uint8_t *rom, const PsnesDialogModel *m, PsnesDialogModel *out);
/* what a press at (x, y) means: an option's index (0..), PSNES_DLG_HIT_BUTTON on a core button,
 * PSNES_DLG_HIT_BOX elsewhere in the box (no click), PSNES_DLG_HIT_OUT outside it */
enum { PSNES_DLG_HIT_BUTTON = -1, PSNES_DLG_HIT_BOX = -2, PSNES_DLG_HIT_OUT = -3 };
int psnes_dialog_hit(const uint8_t *rom, const PsnesDialogModel *m, int32_t x, int32_t y);

/* the bridge: MenuZ's text read at its entry from ShowTextDialog, the box shown while that MenuZ runs; the
 * newspaper's headline read at ShowNewspaper's entry, its window (dialog 148) from its creation; a discovery's window
 * (146, 147) and text from its creation; the note's, Find City's and the unit stack's windows (135, 131, 141) from
 * their creation while their routines run */
void psnes_dialog_reset(void);
void psnes_dialog_event(const ObsEvent *e);
void psnes_dialog_probe(const ObsProbe *p);
/* the box as the core shows it now (cleared first; rom: the cartridge's unit names): 1 when one is shown, else 0
 * (always 0 without the observer) */
int psnes_dialog_read(const uint8_t *rom, PsnesDialogModel *m);
/* the launch's box in the edition's words from the cartridge's texts (rom; C4:0A3E, the countries C8:0000):
 * PSNES_DLG_SAY, LaunchSpaceship's message (C2:6A12): m's title "<country of tribe 1..14> LAUNCH spaceship" /
 * " Estimate arrival in <value> AD"; PSNES_DLG_ASK, EvaluateAndShowSpaceship's question (C2:5CC7): the title
 * "Confirm spaceship launch" / "<value>% chance of success", its two options "No launch" and "Launch CONFIRMED!"
 * (m needs the core's two); 1 when written, 0 (m untouched) when not */
int psnes_dialog_launch(const uint8_t *rom, PsnesDialogModel *m, int which, int tribe, int value);
/* MenuZ's text at its entry (p its ENTER probe: the dialog's port, whose first word is the window, and the text;
 * the one-shot options): m's hwnd, caption, title, options, columns, plain lines and disabled options, the rest of
 * m untouched; 1 when read (0 without the observer) */
int psnes_dialog_menuz(const ObsProbe *p, PsnesDialogModel *m);
/* 1 when e is the box's: a press in it off the core's buttons, or the release of such a press (the profile claims
 * these from the core's input; never the newspaper's) */
int psnes_dialog_owns(const uint8_t *rom, const HostEvent *e);
/* a press on an option becomes a click on its control (its release taken), a press elsewhere in the box nothing:
 * the number of events in out, -1 when e is taken, 0 when it is not the box's (it goes on to the core) */
int psnes_dialog_filter(const uint8_t *rom, const HostEvent *e, HostEvent *out, int max);
#endif
