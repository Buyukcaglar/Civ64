/*
 * psnes_report.h - the SNES graphics' advisor pages (OPT-GFX-SNES-05, second part; docs/snes-graphics-record.md 27).
 *
 * The user's rule 4 (D-SNES-GFX-USER-20261030) keeps the SNES edition's screens.  While one of the core's six
 * advisors (City Status 1018:208F, Military 1018:067B with its casualty page 1018:09CC, Intelligence 1018:1221,
 * Attitude 1018:1D5B, Trade 1018:0BE0, Science 1018:03F0) has its report window (dialog template 148) active and a
 * page complete (its CopyPortToWindow of g_reportPort), the profile shows the edition's page for that advisor
 * instead of the core's frame, 256 x 224, drawn as the cartridge draws its advisor screens: the logo pattern behind
 * (BG3: map D2:71F6, tiles D2:388D, colours D2:78F6), the boxes and labels of the advisor sheet (C4:0B60 through the
 * C6:0000 decompression, then C4:1B34) in the palettes C8:7E9B, C8:7EBB, C8:7EDB, C8:7EFB, CB:00A0, CB:0120, the
 * title and the year as the edition's, the text in the in-game font (D2:0000), the cartridge's names (units C8:0E20,
 * advances C8:0EFB, governments C8:117C, improvements C8:0D43, the labels D2:70D9..), the units as the map's objects.
 * The content is the core's (its cities as ProcessCity left them for the report, its unit, treasury and research
 * tables, its totals), read while the report runs; nothing of the core is written.  The edition's lists scroll on
 * the page (Up, Down, the scroll marks); the Intelligence page chooses its civ on the page and the Trade page its
 * Income / Cost tab; any other key or click is the core's key (Escape) to its next page or out.  A civ's dossier
 * (ShowCivDossier 1018:1739: "Check Intelligence" in an audience, an embassy established) is the Intelligence page
 * with that civ chosen (its panel shown as with an embassy).  Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_REPORT_H
#define CIV_PSNES_REPORT_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_map.h"

#define PSNES_REPORT_CITIES 128
#define PSNES_REPORT_UNITS 28
#define PSNES_REPORT_CIVS 8
#define PSNES_REPORT_ADVANCES 72
#define PSNES_REPORT_MAINT 24           /* the improvements with upkeep: building bits 1..23 */
#define PSNES_REPORT_NAME 24
#define PSNES_REPORT_SHEET 0x2000u      /* the sheet's 256 tiles of 4 bits a pixel */

enum { PSNES_REPORT_NONE = 0, PSNES_REPORT_SCIENCE, PSNES_REPORT_MILITARY, PSNES_REPORT_TRADE, PSNES_REPORT_ATTITUDE,
       PSNES_REPORT_STATUS, PSNES_REPORT_INTELLIGENCE, PSNES_REPORT_LOSSES };
/* psnes_report_hit's answers */
enum { PSNES_REPORT_HIT_PAGE = 0, PSNES_REPORT_HIT_UP, PSNES_REPORT_HIT_DOWN, PSNES_REPORT_HIT_LINE,
       PSNES_REPORT_HIT_TAB, PSNES_REPORT_HIT_OUT };

typedef struct PsnesReportArt {
    int ok;                             /* the image large enough and the sheet decompressed */
    const uint8_t *rom;
    uint8_t sheet[PSNES_REPORT_SHEET];  /* tiles 000h..0CFh C4:0B60 (decompressed), 0D0h..0FFh C4:1B34 */
    uint32_t bg[8][16];                 /* BG palettes 0..7 as XRGB (row 0: the logo's four colours) */
} PsnesReportArt;

typedef struct PsnesReportCity {
    char name[PSNES_REPORT_NAME];       /* folded to 20h..7Eh */
    int size, food, shields, trade;     /* the record's size, ProcessCity's g_cityYields[0], shields, trade */
    int happy, unhappy, specialists;    /* ProcessCity's counts */
    int luxury, tax, science, disorder; /* its luxuries, taxes, science; the record's disorder bit */
    uint16_t specialist_types;          /* 2 bits each: 1 entertainer, 2 taxman, 3 scientist */
    uint32_t buildings;                 /* the record's building bits */
} PsnesReportCity;

typedef struct PsnesReportUnit {
    int type, active, production, lost; /* g_activeUnits, g_unitsInProduction, g_unitsLost of the report's civ */
    int attack, defense, moves;         /* g_unitTypes' */
} PsnesReportUnit;

typedef struct PsnesReportCiv {
    int civ, embassy, units, treasury, government;  /* government: the core's 0 Anarchy .. 5 Democracy */
    int traits[3];                      /* g_civAttributes' aggression, expansion, civilized (-1, 0, 1) */
    char adjective[PSNES_REPORT_NAME], leader[PSNES_REPORT_NAME], capital[PSNES_REPORT_NAME];
} PsnesReportCiv;

typedef struct PsnesReportMaint {
    int id, count, cost;                /* the improvement (1..), the cities paying, the gold a turn */
} PsnesReportMaint;

typedef struct PsnesReportModel {
    int kind;                           /* PSNES_REPORT_* (NONE: nothing to show) */
    int year, civ;                      /* the game year (negative: BC), the report's civ */
    int top;                            /* the list's first line shown */
    int sel;                            /* Intelligence: the chosen civ's line; Trade: 0 Income, 1 Cost */
    int show_units;                     /* Intelligence: the units shown (the core's difficulty rule) */
    int ncities;
    PsnesReportCity city[PSNES_REPORT_CITIES];
    int nunits;
    PsnesReportUnit unit[PSNES_REPORT_UNITS];
    int ncivs;
    PsnesReportCiv civs[PSNES_REPORT_CIVS];
    int target, progress, cost;         /* Science: the target (-1 none), the bulbs, the advance's cost */
    int nadv;
    uint8_t adv[PSNES_REPORT_ADVANCES]; /* the advances known, in the core's order */
    int income, costs, turns;           /* Trade: the core's totals (-1: not given yet) */
    int nmaint;
    PsnesReportMaint maint[PSNES_REPORT_MAINT];
    long population;                    /* Attitude: the civ's population (the sum of the cities' triangles) */
    int happy, content, unhappy;        /* Attitude: the cities' citizens */
} PsnesReportModel;

/* ---- the pages (psnes_report_page.c) ----------------------------------------------------------------------- */
/* The art from the image (rom without its copier header): 1, or 0 when it is too small or the sheet will not
 * decompress (the core's report window is then shown). */
int psnes_report_art_init(PsnesReportArt *a, const uint8_t *rom, uint32_t size);
/* The list's lines and the lines shown at a time for m's page (the scroll's range: 0 .. lines - shown) */
int psnes_report_lines(const PsnesReportModel *m);
int psnes_report_shown(const PsnesReportModel *m);
/* m's top clamped to its range */
void psnes_report_clamp(PsnesReportModel *m);
/* The page's two BG maps (bg1 the boxes, bg2 the content over them; entries as the console's: tile, palette << 10,
 * the flips 4000h / 8000h; 0000h nothing), without the text and the units */
void psnes_report_maps(uint16_t bg1[28][32], uint16_t bg2[28][32], const PsnesReportModel *m);
/* Attitude's gauge entry i (0..12) for the happy and unhappy shares (percent): blue from the left, red from the
 * right */
unsigned psnes_report_gauge(int i, int happy, int unhappy);
/* The pages' backdrop into px (256 x 224 XRGB): the backdrop colour, the logo pattern (a not ok: the colour only) */
void psnes_report_backdrop(uint32_t *px, const PsnesReportArt *a);
/* The page into px (256 x 224 XRGB): the logo, the maps, the text, the units (ma NULL: none) */
void psnes_report_draw(uint32_t *px, const PsnesReportModel *m, const PsnesReportArt *a, const PsnesMapArt *ma);
/* The control at the page's pixel (x, y) (PSNES_REPORT_HIT_*; arg: the line or the tab) */
int psnes_report_hit(const PsnesReportModel *m, int x, int y, int *arg);

/* ---- the observer bridge (psnes_report.c) ------------------------------------------------------------------ */
void psnes_report_reset(void);
void psnes_report_event(const ObsEvent *e);
void psnes_report_probe(const ObsProbe *p);
/* 1 while the page is to be shown: a complete page of an advisor and its window active */
int psnes_report_ready(void);
const PsnesReportModel *psnes_report_model(void);
uint32_t psnes_report_generation(void);
/* The page's input: the events for the core (count), 0 none */
int psnes_report_filter(const HostEvent *e, HostEvent *out, int max);
/* The core's second wait after its Intelligence loop answered as already asked: the events for the core, 0 none */
int psnes_report_release(HostEvent *out, int max);

#endif
