/*
 * psnes_pedia.h - the SNES graphics' Civilopedia (OPT-GFX-SNES-05; docs/snes-graphics-record.md 33).
 *
 * The edition has no Civilopedia; its advance page (C1:EFBE: the advance's picture in the gold frame, its name in a
 * box between the bulbs, the lower box with the panel the A button turns between "unit/build/wonder" and "New
 * Techno / Needed") is the model.  While the core's Civilopedia runs, the profile shows instead of the core's
 * dialog 130:
 * - the index (ShowCivilopediaSection 1068:0295, its list): the core's items in the edition's box, each with its
 *   picture from the edition's art (a unit's figure, a building's icon, a terrain's square), the chosen one red;
 * - an entry (ShowPediaEntry 1068:06AF, while RunPediaModalLoop 1068:2728 waits): an advance as the edition's advance
 *   page (page B its panels from the core's rules, and a third panel "Needed" with the advance's own requirements),
 *   the other entries in the same frame with the edition's art; the core's text (TextBoxSetup's) and the core's
 *   detail lines in the lower box, six lines at a time.
 * The choice is made in the core's own list and confirmed with its own buttons (psnes_production.c's steps); a page
 * ends with the core's Return.  The quiz (AskCivilizationQuizQuestion 1178:0022, dialog 149) is shown in the same
 * layout (psnes_quiz.h).  Nothing of the core is written.  Portable C; the observer parts under CIV_OBSERVER.
 */
#ifndef CIV_PSNES_PEDIA_H
#define CIV_PSNES_PEDIA_H
#include <stddef.h>
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_city.h"
#include "psnes_map.h"
#include "psnes_report.h"

#define PSNES_PEDIA_ITEMS 200           /* the index's items (Complete has 172) */
#define PSNES_PEDIA_NAME 40
#define PSNES_PEDIA_SHOWN 10            /* the index's lines on the page */
#define PSNES_PEDIA_COLS 25             /* the letters of a line in the lower box (a gap, the buttons right) */
#define PSNES_PEDIA_ROWS 6              /* its lines */
#define PSNES_PEDIA_LINES 96            /* an entry's lines (the text and the details) */
#define PSNES_PEDIA_PANEL 8             /* the items of a panel */
#define PSNES_PEDIA_ADVANCES 67         /* the advances with a picture (the core's 0..66, the edition's 1..67) */
#define PSNES_PEDIA_PICTURE 0xA00u      /* an advance's picture: at most 80 tiles of 4 bits a pixel */
#define PSNES_QUIZ_OPTIONS 12           /* the quiz's answers (AskCivilizationQuizQuestion's most) */

enum { PSNES_PEDIA_NONE, PSNES_PEDIA_INDEX, PSNES_PEDIA_ENTRY };
/* the core's categories (ShowPediaEntry's category - 1) */
enum { PSNES_PEDIA_ADVANCE, PSNES_PEDIA_IMPROVEMENT, PSNES_PEDIA_UNIT, PSNES_PEDIA_TERRAIN, PSNES_PEDIA_CONCEPT };
/* an advance's panels on page B, in their turn: the edition's first, the port's "Needed", the edition's last */
enum { PSNES_PEDIA_ALLOWS, PSNES_PEDIA_NEEDS, PSNES_PEDIA_LEADS, PSNES_PEDIA_PANELS };
enum { PSNES_PEDIA_HIT_NONE, PSNES_PEDIA_HIT_LINE, PSNES_PEDIA_HIT_UP, PSNES_PEDIA_HIT_DOWN, PSNES_PEDIA_HIT_TURN,
       PSNES_PEDIA_HIT_PAGE };

typedef struct PsnesPediaItem {
    char name[PSNES_PEDIA_NAME];
    int8_t cat;                         /* PSNES_PEDIA_ADVANCE .. (-1: not known) */
    int16_t id;                         /* the advance, the improvement (1..45), the unit type, the terrain, the
                                           concept */
} PsnesPediaItem;

typedef struct PsnesPediaModel {
    int kind;
    int civ;                            /* the human's civilization (the units' colours) */
    /* the index */
    char title[PSNES_PEDIA_NAME];
    int count, sel, top;
    PsnesPediaItem item[PSNES_PEDIA_ITEMS];
    /* an entry */
    PsnesPediaItem entry;
    int page;                           /* 0 page A (the core's text), 1 page B (its details) */
    int nlines, first;                  /* the lower box's lines, the first one shown */
    char line[PSNES_PEDIA_LINES][PSNES_PEDIA_COLS + 1];
    int panel;                          /* an advance's page B: PSNES_PEDIA_ALLOWS .. */
    int nallows, nleads, nneeds;
    int16_t allows[PSNES_PEDIA_PANEL];  /* a unit type, or minus an improvement id */
    int8_t leads[PSNES_PEDIA_PANEL][2]; /* an advance it leads to, the other one that needs (-1: none) */
    int8_t needs[2];
} PsnesPediaModel;

/* the quiz: its stages (the text, then the answers while the core's MenuZ runs) and a line's ink */
enum { PSNES_QUIZ_TEXT, PSNES_QUIZ_ANSWERS };
enum { PSNES_QUIZ_DARK, PSNES_QUIZ_RED, PSNES_QUIZ_BLUE };

typedef struct PsnesQuizModel {
    int shown;                          /* 0: no page */
    int advance;                        /* the advance pictured (the core's 0..), -1: none */
    char title[PSNES_PEDIA_NAME];       /* the core's "CIVILIZATION QUIZ" */
    char pages[PSNES_PEDIA_NAME];       /* the core's "Pages .." */
    int stage;
    int nlines, first;                  /* the lower box's text, its first line shown */
    char line[PSNES_PEDIA_LINES][PSNES_PEDIA_COLS + 1];
    uint8_t ink[PSNES_PEDIA_LINES];
    int n, sel, top;                    /* the answers, the core's choice, the first one shown */
    int8_t pair[PSNES_QUIZ_OPTIONS][2]; /* each answer's two advances (-1: not known, its text shown) */
    char option[PSNES_QUIZ_OPTIONS][2 * PSNES_PEDIA_NAME];
} PsnesQuizModel;

typedef struct PsnesPediaArt {
    int ok;
    const uint8_t *rom;
    uint32_t size;
    uint8_t sheet[0x200];               /* C9:0000 (C6:00B8): tiles 060h..06Fh, the boxes, the gold frame, the bulbs */
    uint8_t obj[0x200];                 /* CA:06E3 (C6:00B8): the objects; the turn button's tiles 1, 2 */
    uint32_t pal[2][16];                /* C9:0958: palettes 4 (the frame, the dark letters) and 5 (the boxes, blue) */
    uint32_t objpal[2][16];             /* CA:07C5: the object palettes 1 and 2 */
    uint32_t button[2][16];             /* C3:6462, C3:64C2: the Information pages' buttons, normal, not available */
    uint32_t red[16];                   /* the chosen line: the menus' red over palette 4's shadow */
} PsnesPediaArt;

/* C6:00B8's decompression of the stream at ROM offset src (a prefix code read low bit first) into out: its length,
 * or 0 when the stream is broken or longer than cap. */
size_t psnes_pedia_unpack(const uint8_t *rom, uint32_t size, uint32_t src, uint8_t *out, size_t cap);
/* Reads the art from the cartridge image: 1, or 0 when it is too small or a stream is broken. */
int psnes_pedia_art_init(PsnesPediaArt *a, const uint8_t *rom, uint32_t size);
/* The core's advance 0..66 as the edition's picture: its tiles (32 to 80, the rest 0), its 10 x 8 map (entries with
 * palette 7), its colours; 0 when there is none. */
int psnes_pedia_picture(const PsnesPediaArt *a, int advance, uint8_t tiles[PSNES_PEDIA_PICTURE], uint16_t map[80],
                        uint32_t pal[16]);
/* The core's text (paragraphs ended by CR) into lines of the lower box from line `at`: the next free line. */
int psnes_pedia_wrap(const char *text, char line[][PSNES_PEDIA_COLS + 1], int at, int max);
/* An advance's panels from the core's rules: the advances' two requirements (-1 none), the units' and the
 * improvements' (1..45) required advance. */
void psnes_pedia_rules(PsnesPediaModel *m, const int8_t prereq[][2], int nadv, const int16_t unit_req[28],
                       const int16_t impr_req[46]);
/* The index's chosen item and first line, an entry's first line within their bounds. */
void psnes_pedia_clamp(PsnesPediaModel *m);
/* The page into a 256 x 224 frame (nothing without the art). */
void psnes_pedia_draw(uint32_t *px, const PsnesPediaModel *m, const PsnesPediaArt *a, const PsnesReportArt *ra,
                      const PsnesCityArt *ca, const PsnesMapArt *ma);
/* What the page's point (x, y) is (PSNES_PEDIA_HIT_*), *arg the index's item where it has one. */
int psnes_pedia_hit(const PsnesPediaModel *m, int x, int y, int *arg);
/* The quiz's first line, answers, choice and first answer shown within their bounds. */
void psnes_quiz_clamp(PsnesQuizModel *m);
/* The quiz's page into a 256 x 224 frame in the advance page's layout (nothing without the art). */
void psnes_quiz_draw(uint32_t *px, const PsnesQuizModel *m, const PsnesPediaArt *a, const PsnesReportArt *ra);
/* What the quiz page's point (x, y) is (PSNES_PEDIA_HIT_*: LINE an answer, *arg its index). */
int psnes_quiz_hit(const PsnesQuizModel *m, int x, int y, int *arg);

/* the observer bridge (CIV_OBSERVER; else nothing, never ready) */
void psnes_pedia_reset(void);
void psnes_pedia_event(const ObsEvent *e);
void psnes_pedia_probe(const ObsProbe *p);
/* 1 while the index's list dialog or an entry's wait is the core's active window with the page read */
int psnes_pedia_ready(void);
const PsnesPediaModel *psnes_pedia_model(void);
uint32_t psnes_pedia_generation(void);
/* the page's input (PI_FRAME_SNES points): the index: Up, Down, Page Up, Page Down, Home and End choose, Enter, Space
 * or a click on a line open it, Escape, Backspace or the right button the core's Exit; an entry: Left and Right (or
 * the turn button) turn an advance's panels, the arrow buttons and Up, Down, Page Up, Page Down move the lines, any
 * other key or click the next lines or, after the last, the core's Return.  The events produced, if any. */
int psnes_pedia_filter(const HostEvent *e, HostEvent *out, int max);
/* the index's queued choice: the core's list focused, its selection moved to the item, its button clicked */
int psnes_pedia_release(HostEvent *out, int max);
#endif
