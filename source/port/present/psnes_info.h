/*
 * psnes_info.h - the SNES graphics' World reports (OPT-GFX-SNES-05, sixth part; docs/snes-graphics-record.md 31).
 *
 * The user's rule 4 (D-SNES-GFX-USER-20261030) keeps the SNES edition's screens.  While one of the core's World
 * reports has its report window (dialog template 148) active and a page complete (its CopyPortToWindow of
 * g_reportPort), the profile shows the edition's page for it instead of the core's frame, 256 x 224, drawn as the
 * cartridge draws its Information pages (the viewer's dumps, build/snes-analysis/emu): the logo pattern behind
 * (psnes_report.h's art), the boxes, bold digits and citizens of the advisor sheet, the in-game font, the building
 * icons (psnes_city.h's art) and the pages' own tiles:
 *   - Top Five Cities (ShowTopFiveCities 1080:099B; the edition's C3:4FCA): the title "Best 5 cities in the world"
 *     (C4 text 44), a box with each city's line, its citizens and its wonders' icons;
 *   - the Civilization Score (ShowCivilizationScore 1040:1137 shown; C3:4570): a box with "CIVILIZATION SCORE" in
 *     the score sheet's capitals (D2:1880, 2 bits a pixel), the citizens' points with each kind's pair and count,
 *     "Achievements:" and the items that score, "TotalScore" (the labels C4 text 11);
 *   - Demographics (ShowDemographicsReport 1188:123A; C3:55DF): the title, the page buttons (D2:1580), two pages of
 *     the edition's labels (C4 text 41) with the values in the large digits (D2:0F30) and their units, the rank with
 *     its suffix (the units sheet D2:12D0, 2 bits a pixel);
 *   - the Wonders of the World (ShowWondersOfTheWorld 1188:0B3E; C3:4B45): the title (C4 text 36), the scroll
 *     buttons, each wonder's icon and its two lines;
 *   - the historian (ShowHistorianReport 1188:0DB8; C3:5376): two pages as the edition's, the core's first heading
 *     alone, then its second with the ranked lines made short ("3. The Fine Romans.");
 *   - the World Map (ShowWorldMap 1188:013F; C2:EF7C): the edition's screen (its BG2 D2:7916 with the tiles D2:9116:
 *     the plate "THE WORLD MAP", the frame, the pad) with the world's squares in its window as the World Map window's
 *     (psnes_world.h), 56 x 40 of the core's 80 x 50, opening on the main map's view (framed) and scrolled by the
 *     arrows and the pad's buttons;
 *   - the Hall of Fame (ShowHallOfFame 1080:0119, from the title and at a game's end; the edition has none, section
 *     37): the title "Hall of Fame" and the core's five entries (g_hallOfFame, read when its page is complete) in
 *     Top Five's box, each the rank, the leader, the civilization and the year, then the score and the rating, the
 *     new entry (the core's argument) in red.
 * The words are the core's (its lines, its title, its values; the edition's labels where the page has them), read
 * while the report runs; nothing of the core is written.  The Demographics' pages and the Wonders' list turn on the
 * page (Left / Right, Up / Down, the buttons), the World Map scrolls (the arrows, the pad); any other key or click is
 * the core's key (Escape) to its next page or out.  Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_INFO_H
#define CIV_PSNES_INFO_H
#include <stddef.h>
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_city.h"
#include "psnes_report.h"
#include "psnes_world.h"

#define PSNES_INFO_TEXT 80
#define PSNES_INFO_CITIES 5
#define PSNES_INFO_NWONDERS 21
#define PSNES_INFO_DEMO_ROWS 13         /* the Demographics' rows: seven on the first page, six on the second */
#define PSNES_INFO_DEMO_FIRST 7
#define PSNES_INFO_LINES 8              /* the historian's lines */
#define PSNES_INFO_SHOWN 4              /* the wonders shown at a time */
#define PSNES_INFO_DIGITS 12            /* a Demographics value's characters */
#define PSNES_INFO_WCOLS 56             /* the World Map's window: 56 x 40 squares of 4 x 4 pixels from (16, 24) */
#define PSNES_INFO_WROWS 40
#define PSNES_INFO_WSTEP 4              /* an arrow's scroll (squares) */
#define PSNES_INFO_FAME_SHOWN 5         /* the Hall of Fame's entries shown (the core's five, 1080:01C3) */
#define PSNES_INFO_FAME_COLS 28         /* a Hall of Fame row's characters (Top Five's box) */
#define PSNES_INFO_FAME_NAME 32         /* a Hall of Fame name's bytes (HallOfFameEntry +0Eh, +2Eh) */

enum { PSNES_INFO_NONE = 0, PSNES_INFO_TOP5, PSNES_INFO_SCORE, PSNES_INFO_DEMO, PSNES_INFO_WONDERS,
       PSNES_INFO_HISTORY, PSNES_INFO_WORLD, PSNES_INFO_FAME };
/* psnes_info_hit's answers */
enum { PSNES_INFO_HIT_PAGE = 0, PSNES_INFO_HIT_PREV, PSNES_INFO_HIT_NEXT, PSNES_INFO_HIT_UP, PSNES_INFO_HIT_DOWN,
       PSNES_INFO_HIT_OUT };
/* a Demographics value's unit (the units sheet's words) */
enum { PSNES_INFO_UNIT_NONE = 0, PSNES_INFO_UNIT_PERCENT, PSNES_INFO_UNIT_MILLION, PSNES_INFO_UNIT_MTONS,
       PSNES_INFO_UNIT_SQMILES, PSNES_INFO_UNIT_TONS_YEAR, PSNES_INFO_UNIT_YEARS, PSNES_INFO_UNIT_CHILDREN,
       PSNES_INFO_UNIT_PER_CAPITA };

typedef struct PsnesInfoArt {
    int ok;                             /* the image large enough */
    const uint8_t *rom;
    uint32_t pal[4][16];                /* the pages' own palettes (psnes_info_page.c's k_pal) as XRGB */
    int world_ok;                       /* the image holds the World Map screen (D2:7916, D2:9116) */
    const PsnesWorldArt *world;         /* the World Map's squares and colours (psnes_map.h's art; NULL: none) */
} PsnesInfoArt;

typedef struct PsnesInfoCity {
    char line[PSNES_INFO_TEXT];         /* the core's line ("1. Rome (Roman)"), folded to 20h..7Eh */
    int size, happy, unhappy, specialists;      /* the record's size, ProcessCity's counts */
    uint16_t specialist_types;          /* 2 bits each: 1 entertainer, 2 taxman, 3 scientist */
    int nwonders;
    uint8_t wonder[PSNES_INFO_NWONDERS]; /* the city's wonders, 1..21 */
} PsnesInfoCity;

typedef struct PsnesInfoValue {
    int n;                              /* the characters: '0'..'9', '.', '-' */
    char c[PSNES_INFO_DIGITS];
    int unit;                           /* PSNES_INFO_UNIT_* */
} PsnesInfoValue;

typedef struct PsnesInfoFame {
    int score;                          /* 0 or less: the core's " Empty" */
    int difficulty;                     /* 0..4 (the rating's factor) */
    int year;                           /* negative: BC */
    char leader[PSNES_INFO_FAME_NAME];  /* folded to 20h..7Eh */
    char civ[PSNES_INFO_FAME_NAME];
} PsnesInfoFame;

typedef struct PsnesInfoModel {
    int kind;                           /* PSNES_INFO_* (NONE: nothing to show) */
    int page;                           /* Demographics, the historian: 0, 1 */
    int top;                            /* Wonders: the first wonder shown */
    char title[PSNES_INFO_TEXT];        /* Demographics: the core's title; Wonders without wonders, the historian:
                                         * the core's first heading */
    char heading[PSNES_INFO_TEXT];      /* the core's second heading (Wonders without wonders, the historian) */
    int ncities;                        /* Top Five */
    PsnesInfoCity city[PSNES_INFO_CITIES];
    int citizens, people[4];            /* Score: the citizens' points; happy, content, unhappy, specialists */
    int wonders, spaceship, spaceship_shown, pollution, peace, future, total;
    int possible;                       /* Score: the spaceship's points not yet arrived (the core's " possible") */
    int bonus;                          /* Score: the total is the conquest's bonus (the core's "Bonus Score") */
    int ndemo;                          /* Demographics: the rows given, their values and ranks (0: none) */
    PsnesInfoValue value[PSNES_INFO_DEMO_ROWS];
    int rank[PSNES_INFO_DEMO_ROWS];
    int nwonders;                       /* Wonders: the core's page's wonders (1..21) and lines */
    uint8_t wonder[PSNES_INFO_NWONDERS];
    char wonder_line[PSNES_INFO_NWONDERS][PSNES_INFO_TEXT];
    int nlines;                         /* the historian's ranked lines */
    char line[PSNES_INFO_LINES][PSNES_INFO_TEXT];
    int wx, wy;                         /* the World Map: the window's first column (the world wraps) and row */
    int view[4];                        /* the main map's view: left, top, columns, rows (squares; columns 0: none) */
    uint8_t sq[PSNES_WORLD_H][PSNES_WORLD_W];   /* each square's entry (psnes_world.h) */
    int nfame;                          /* the Hall of Fame: its entries (0: none read), the new one (-1: none) */
    int fame_new;
    PsnesInfoFame fame[PSNES_INFO_FAME_SHOWN];
} PsnesInfoModel;

/* ---- the pages (psnes_info_page.c) ------------------------------------------------------------------------ */
/* The pages' palettes from the image (rom without its copier header): 1, or 0 when it is too small. */
int psnes_info_art_init(PsnesInfoArt *a, const uint8_t *rom, uint32_t size);
/* A Demographics value of the core's ("80,560,000", "6223 million $", "2.0 children", "-19%") as the page's
 * characters and unit: 1, or 0 when it has no digit */
int psnes_info_value(const char *s, PsnesInfoValue *v);
/* The leading number of s ("5th": 5; "(+12)": 12; "-30": -30), 0 when it has none */
int psnes_info_number(const char *s);
/* A wonder's line split for its two rows (cap each): the first up to and with " of" / " in" when it fits, else at
 * the last blank that fits in `width` characters (a longer word at the letter) */
void psnes_info_split(const char *s, int width, char *first, char *second, size_t cap);
/* The historian's ranked line for the page's one row: the core's line without its " Civilization of the" ("3. The
 * Fine Civilization of the Romans.": "3. The Fine Romans.") */
void psnes_info_short(const char *s, char *out, size_t cap);
/* A Hall of Fame entry's two rows (cap each, at least PSNES_INFO_FAME_COLS + 1): the first the rank, the leader's
 * and the civilization's names and the year at its right end ("1. Caesar, Romans          1950 AD", the names cut
 * to keep the year), the second the score and the rating ("Score: 456  Rating: 45%"); an empty entry "Empty" under
 * the names and no second row */
void psnes_info_fame_rows(const PsnesInfoFame *f, int rank, char *first, char *second, size_t cap);
/* m's top and page clamped to their ranges */
void psnes_info_clamp(PsnesInfoModel *m);
/* The page's BG map (entries as psnes_info_page.c numbers its tiles: 000h..0FFh the advisor sheet, 100h.. the score
 * sheet, 140h.. the units sheet, 180h.. the large digits, 1A0h.. the buttons; palette << 10, the flips 4000h /
 * 8000h; 0000h nothing), without the text and the icons */
void psnes_info_map(uint16_t map[28][32], const PsnesInfoModel *m);
/* The page into px (256 x 224 XRGB): the logo, the map, the text, the icons (ca NULL or not ok: no icons) */
void psnes_info_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesReportArt *ra,
                     const PsnesCityArt *ca);
/* The control at the page's pixel (x, y) (PSNES_INFO_HIT_*; the World Map's pad: PREV left, NEXT right) */
int psnes_info_hit(const PsnesInfoModel *m, int x, int y);
/* 1 when a's art draws m's page (the World Map: with the world's art and screen), else 0 */
int psnes_info_drawable(const PsnesInfoModel *m, const PsnesInfoArt *a);

/* ---- the observer bridge (psnes_info.c) ------------------------------------------------------------------- */
void psnes_info_reset(void);
void psnes_info_event(const ObsEvent *e);
void psnes_info_probe(const ObsProbe *p);
/* 1 while the page is to be shown: a complete page of a World report and its window active */
int psnes_info_ready(void);
/* 1 while a report runs (its page complete or not) */
int psnes_info_active(void);
const PsnesInfoModel *psnes_info_model(void);
uint32_t psnes_info_generation(void);
struct PsnesMapArt;
/* The World Map's squares into the model from the map snapshot as the play frame's (its kind only): the active unit
 * of civ (-1: none) its cross */
void psnes_info_world(const struct PsnesMapArt *a, int civ, int unit);
/* The page's input: the events for the core (count), 0 none */
int psnes_info_filter(const HostEvent *e, HostEvent *out, int max);

#endif
