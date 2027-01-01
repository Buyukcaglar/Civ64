/*
 * psnes_city.h - the SNES graphics' city screen (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md 18..21).
 *
 * The user's rule 4 (D-SNES-GFX-USER-20261030) keeps the SNES edition's city screens.  While the core's city window
 * (ProcessCity 1030:0000, dialog template 148) is the active window and its complete draw has been seen, the profile
 * shows one of the edition's own full-screen pages instead of the core's frame (psnes_city_page.c): the Production
 * Display, the City Display, the Armed Forces Display or the happiness page, the pages the edition's City Menu leads
 * to (the menu over the page: the edition's B), 256 x 224, drawn as the cartridge draws them from the cartridge's
 * art (record 18, 19, 20):
 * its boxes of the status bar's frame entries (C4:1B34), the city sheet (C8:409B, "change" C8:6FDB), the citizens
 * (D2:0B30), the in-game font (D2:0000), the building icons (D3:0000 with the palettes D3:23E0.. and the tables
 * D3:2440, D3:2458), the units as the map's objects and the city's squares as the map's squares (psnes_map.h).  The
 * content is the core's (the city's record, the totals and square yields the core computed for its draw, its
 * squares, routes and units), read at that draw; nothing of the core is written.  The pages' controls are mapped
 * to the core's own keys and clicks (psnes_city_filter): the input stays the core's.  Portable C; the observer parts
 * under CIV_OBSERVER only.  The build list (record 21) is the edition's production change page over the core's
 * production list (ChooseCityProduction 1170:05CA), drawn from the same art; its bridge is psnes_production.c.
 */
#ifndef CIV_PSNES_CITY_H
#define CIV_PSNES_CITY_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_map.h"

#define PSNES_CITY_UNITS 14             /* the lower left box: two rows of seven */
#define PSNES_CITY_BUILDINGS 45         /* 24 improvements, 21 wonders */
#define PSNES_CITY_ROWS 5               /* the buildings shown at a time */
#define PSNES_CITY_CELLS 20             /* the shield box: four rows of five */
#define PSNES_CITY_NAME 24
#define PSNES_CITY_FOOD_CELLS 14        /* the food box: four cells a row, 4 + 4 + 4 + 2 */
#define PSNES_CITY_SQUARES 21           /* the core's city radius (its index 20 the centre) */
#define PSNES_CITY_PRESENT 32           /* the units present the model keeps */
#define PSNES_CITY_LINES 8              /* the Armed Forces Display's lines */
#define PSNES_CITY_MENU_ITEMS 6         /* City, Production, Armed forces, View, Happy, Rename */
#define PSNES_CITY_STAGES 5             /* the core's happiness stages */

enum { PSNES_CITY_PAGE_PRODUCTION = 0, PSNES_CITY_PAGE_CITY, PSNES_CITY_PAGE_UNITS, PSNES_CITY_PAGE_HAPPY };
/* the happiness stages: the base, after the luxuries, the buildings, the military, the wonders */
enum { PSNES_CITY_STAGE_BASE = 0, PSNES_CITY_STAGE_LUXURY, PSNES_CITY_STAGE_BUILDINGS, PSNES_CITY_STAGE_MILITARY,
       PSNES_CITY_STAGE_WONDERS };
/* the core's questions over the Production Display (record 22) */
enum { PSNES_CITY_Q_NONE = 0, PSNES_CITY_Q_BUY, PSNES_CITY_Q_SELL };

typedef struct PsnesCityArt {
    int ok;                             /* the image large enough */
    const uint8_t *rom;
    uint32_t bg[8][16];                 /* BG palettes 0..7 (CGRAM rows 0..7) as XRGB */
    uint32_t obj[3][16];                /* OBJ palettes 4..6 (the building icons) */
    uint32_t hbg[8][16];                /* the happiness page's BG palettes 0..7 */
} PsnesCityArt;

typedef struct PsnesCityUnit {
    uint8_t type, flags;                /* the record's type and its flags byte */
    char home[PSNES_CITY_NAME];         /* its home city's name (empty: none) */
} PsnesCityUnit;

typedef struct PsnesCityModel {
    int page;                           /* PSNES_CITY_PAGE_* */
    int menu_open, menu_sel;            /* the City Menu over the page, its chosen entry 0..5 */
    int owner;                          /* the core's civilization 0..7 */
    int year;                           /* the core's game year (negative: BC) */
    char name[PSNES_CITY_NAME];         /* the core's city name, folded to 20h..7Eh */
    int size;                           /* the citizens */
    int happy, unhappy, specialists;
    uint16_t specialist_types;          /* 2 bits each: 1 entertainer, 2 taxman, 3 scientist */
    int production;                     /* >= 0: a unit type; < 0: -id (1..24 improvement, 25..45 wonder) */
    int stored, box, surplus;           /* the shields stored, the production box (cost x multiplier), a turn's */
    int nbuild;
    uint8_t build[PSNES_CITY_BUILDINGS];        /* ids 1..45 in the list's order: improvements, then wonders */
    int nunits;
    uint8_t unit[PSNES_CITY_UNITS];     /* the types of the units the city supports */
    int top;                            /* the first building shown */
    /* the City Display */
    int food, food_box;                 /* the food stored, the box ((size + 1) x the multiplier) */
    int food_yield, consumption, shield_yield, support, trade_yield, corruption;
    int luxury, tax, science;
    int8_t dx[PSNES_CITY_SQUARES], dy[PSNES_CITY_SQUARES];   /* the core's radius: square k's offset */
    uint32_t worked;                    /* bit k: square k worked (the centre always) */
    int8_t yields[PSNES_CITY_SQUARES][3];   /* a worked square's food, shields, trade (-1: not read) */
    PsnesSq sq[PSNES_CITY_SQUARES];     /* the squares as the human sees them */
    int nroutes;
    char route[3][PSNES_CITY_NAME];     /* the trade routes' cities */
    /* the Armed Forces Display */
    int npresent, utop;                 /* the units in the city, the first shown */
    PsnesCityUnit present[PSNES_CITY_PRESENT];
    int panel;                          /* the core's info panel mode (0: its units present, 1: happiness) */
    /* the happiness page */
    int stages_ok;                      /* the core's five stages read for this draw */
    int stage[PSNES_CITY_STAGES][2];    /* each stage's happy and unhappy citizens */
    uint32_t buildings;                 /* the improvements' bits (bit i: improvement i + 1) */
    int nhappy_units;
    uint8_t happy_unit[3];              /* the types of the units keeping order (martial law) */
    /* the core's buy or sell question over the Production Display */
    int question;                       /* PSNES_CITY_Q_* */
    int q_options;                      /* the core's choices: 2 (No, Yes) or 0 (a message) */
    int q_yes;                          /* Yes chosen (red), else No */
    int q_disorder;                     /* the core's "CIVIL DISORDER" */
    int q_building;                     /* the building sold (id 1..45; 0: q_name) */
    long q_cost, q_gold;                /* the price, the treasury (buy) */
    char q_name[PSNES_CITY_NAME];       /* the core's name of the item, folded */
} PsnesCityModel;

enum {
    PSNES_CITY_HIT_NONE = 0,
    PSNES_CITY_HIT_CHANGE,              /* "change" */
    PSNES_CITY_HIT_BUY,                 /* "buy" */
    PSNES_CITY_HIT_SELL,                /* a building's money bag; *arg: its index in build[] */
    PSNES_CITY_HIT_UP,                  /* the list's scroll marks */
    PSNES_CITY_HIT_DOWN,
    PSNES_CITY_HIT_CITIZEN,             /* *arg: the citizen's ordinal 0.. */
    PSNES_CITY_HIT_SQUARE,              /* the City Display's square; *arg: its index k */
    PSNES_CITY_HIT_UNIT,                /* the Armed Forces Display's line; *arg: the unit's index in present[] */
    PSNES_CITY_HIT_MENU,                /* the City Menu's entry; *arg: 0..5 */
    PSNES_CITY_HIT_YES,                 /* the question's "Yes", "No" */
    PSNES_CITY_HIT_NO
};

/* Reads the art's palettes from the cartridge image (size bytes, no copier header): 1, or 0 when too small. */
int psnes_city_art_init(PsnesCityArt *a, const uint8_t *rom, uint32_t size);
/* The page's BG1 entries (as the cartridge's map 5800h: tile | palette << 10 | 4000h h-flip | 8000h v-flip) for m
 * (NULL: the Production Display's frame): the boxes, labels, digits, citizens, money bags and the stores, the
 * resource rows; the squares, the text and the objects are drawn over them */
void psnes_city_map(uint16_t map[28][32], const PsnesCityModel *m);
/* The City Display's BG2 entries (map 4800h): the worked squares' icon blocks (cleared on the other pages) */
void psnes_city_map2(uint16_t map[28][32], const PsnesCityModel *m, const PsnesCityArt *a);
/* The happiness page's stages shown (PSNES_CITY_STAGE_*, in order) into rows: their count (one, the final
 * citizens, without the core's stages) */
int psnes_city_happy_rows(const PsnesCityModel *m, int rows[PSNES_CITY_STAGES]);
/* The happiness page's BG2 entries (as the cartridge's map 5800h of that page, its own tile numbers: 000h.. the
 * citizens' sheet D2:0B30, 100h.. the box's C4:1B34): the year, the box and the stages' citizens */
void psnes_city_happy_map(uint16_t map[28][32], const PsnesCityModel *m);
/* The core's question text of kind (PSNES_CITY_Q_BUY: "Cost to complete <name>: $<cost>\rTreasury: $<gold>\r" and
 * "_No_Yes", "CIVIL DISORDER\r" or nothing; _SELL: "Do you want to sell your <name> for <n>$?_No_Yes") into m's
 * q_options, q_disorder, q_cost, q_gold and q_name: 1, or 0 when the text does not read so. */
int psnes_city_question_parse(int kind, const char *text, PsnesCityModel *m);
/* The question's BG2 entries (as the dump's map 4800h: the box over the improvement list, columns 1..19 of rows
 * 11..20, the price and the treasury in the big digits with the coin, "Yes" and "No"); cleared without one */
void psnes_city_question_map(uint16_t map[28][32], const PsnesCityModel *m);
/* The page (256 x 224 XRGB) for m. */
void psnes_city_draw(uint32_t *px, const PsnesCityModel *m, const PsnesCityArt *a, const PsnesMapArt *ma);
/* What the page's point (x, y) is (PSNES_CITY_HIT_*), *arg its index where it has one. */
int psnes_city_hit(const PsnesCityModel *m, int x, int y, int *arg);

/* the build list: the core's production list (ChooseCityProduction 1170:05CA, its list control 104) as the edition's
 * production change page (record 21) */
#define PSNES_BUILD_MAX 72              /* the core's items (units, improvements, wonders) */
#define PSNES_BUILD_LINES 11            /* the lines shown at a time */

typedef struct PsnesBuildItem {
    int16_t code;                       /* the core's: a unit type 0..27, or minus a building id 1..45 */
    int16_t turns;                      /* the core's turns to build it (-1: none read) */
    int8_t adm[3];                      /* a unit's attack, defence and moves (-1: none) */
    uint8_t obsolete;                   /* the core's leading '*' (an obsolete wonder) */
} PsnesBuildItem;

typedef struct PsnesBuildList {
    int owner;                          /* the city's civilization 0..7 (the units' colours) */
    int count, top, sel;                /* the items, the first line's item, the chosen item (its name red) */
    PsnesBuildItem item[PSNES_BUILD_MAX];
} PsnesBuildList;

enum {
    PSNES_BUILD_HIT_NONE = 0,
    PSNES_BUILD_HIT_ITEM,               /* a line; *arg: its item */
    PSNES_BUILD_HIT_HELP,               /* a line's "H"; *arg: its item */
    PSNES_BUILD_HIT_UP,                 /* the scroll marks */
    PSNES_BUILD_HIT_DOWN,
    PSNES_BUILD_HIT_ADVICE              /* "Advice" */
};

/* An item's turns and attack/defence/moves from the core's list label ("Name (N turns, ADM:a/d/m)", "Name (N turn)",
 * a leading '*'; code left as it is): 1, or 0 when no turns were read (the fields not read -1). */
int psnes_build_parse(const char *label, PsnesBuildItem *item);
/* The page's BG2 entries (as the cartridge's map 4800h of that page, the city sheet's tile numbers) for l (NULL: the
 * frame): the box, "Advice", the A, D, M heads, the scroll marks and each line's numbers, "turns" and "H" */
void psnes_build_map(uint16_t map[28][32], const PsnesBuildList *l);
/* The page (256 x 224 XRGB) for l: the map, each line's icon and name (the chosen item's red). */
void psnes_build_draw(uint32_t *px, const PsnesBuildList *l, const PsnesCityArt *a, const PsnesMapArt *ma);
/* What the page's point (x, y) is (PSNES_BUILD_HIT_*), *arg the item where it has one. */
int psnes_build_hit(const PsnesBuildList *l, int x, int y, int *arg);
/* Building id's icon (1..24 the improvements, 25..45 the wonders; 24 x 16) into a 256 x 224 page at (x, y) */
void psnes_city_icon(uint32_t *px, const PsnesCityArt *a, int id, int x, int y);

/* the observer bridge (CIV_OBSERVER; else nothing, never ready) */
void psnes_city_reset(void);
void psnes_city_event(const ObsEvent *e);
void psnes_city_probe(const ObsProbe *p);
/* 1 while the core's city window is the active window with a model read at its complete draw */
int psnes_city_ready(void);
const PsnesCityModel *psnes_city_model(void);
/* changes whenever the model or its list position changes */
uint32_t psnes_city_generation(void);
/* the page's input (PI_FRAME_SNES points) as the core's keys and clicks; returns events, never posts them */
int psnes_city_filter(const HostEvent *e, HostEvent *out, int max);
/* a deferred sale's next step (the core's list scrolled to the building, then its row clicked) */
int psnes_city_release(HostEvent *out, int max);
#endif
