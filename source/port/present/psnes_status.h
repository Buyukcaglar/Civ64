/*
 * psnes_status.h - the SNES graphics' Status window (OPT-GFX-SNES-04; docs/snes-graphics-record.md 16).
 *
 * The core's Status window keeps its place, its size and its three panels (GetStatusPalaceRect 1218:0956,
 * GetStatusInfoRect 1218:0A06, GetStatusUnitRect 1218:0ABF: their rectangles from the client's size); its client is
 * drawn again in the edition's style, so that every point keeps the core's meaning (the input stays the core's): the
 * play screen's dark surround of the map, each panel in the edition's menu box (psnes_menu.h) round the core's sunken
 * panel, the core's texts at the core's places in the in-game font (D2:0000), with the status bar's own entries
 * (C4:1B34, BG1 entries 10h..3Fh of the play screen) for the digits, the era (BC, AD), the decimal point between
 * digits, the population ('#' of the core's font) and the gold ('$') signs, the edition's research bulb where the core
 * draws its research sign, and the unit panel's units as the edition's objects (psnes_map.h, each pixel 2 x 2 as on the
 * map).  The palace panel (the edition has none) and the warming sign keep the core's pixels.  The content is what
 * the core drew last (DrawStatusCivPanels 1088:13D5, DrawUnitInfoPanel 11F0:468C), observed (their texts, signs and
 * units), never read from pixels.  Portable C; the content and the window are read under the observer only.
 */
#ifndef CIV_PSNES_STATUS_H
#define CIV_PSNES_STATUS_H
#include <stdint.h>

#include "frame.h"
#include "observe.h"
#include "psnes_map.h"

#define PSNES_STATUS_TEXT 48            /* a line's characters, NUL included */
#define PSNES_STATUS_CIV_LINES 4        /* the info panel: population, year, gold and rates */
#define PSNES_STATUS_UNIT_LINES 16
#define PSNES_STATUS_ICONS 32

typedef struct PsnesStatusLine {
    int16_t x, y;                       /* the core's text origin (client; TextOut's top left) */
    char s[PSNES_STATUS_TEXT];          /* folded to 20h..7Eh (dos/pdos_charmap.h) */
} PsnesStatusLine;

typedef struct PsnesStatusIcon {
    int16_t x, y;                       /* DrawUnitAt's place (client): the unit's 32 x 32 */
    uint8_t civ, type, flags;           /* its civilization, the record's type and flags */
} PsnesStatusIcon;

typedef struct PsnesStatusModel {
    struct {
        int valid;                      /* DrawStatusCivPanels seen to its exit */
        int n;
        PsnesStatusLine line[PSNES_STATUS_CIV_LINES];
        int research;                   /* the research sign's step 0..3 (g_statusIconShapes), -1: none */
        int16_t rx, ry;
        int warming;                    /* the warming sign's step 0..3, -1: none */
        int16_t wx, wy;
    } civ;
    struct {
        int valid;                      /* DrawUnitInfoPanel seen to its exit */
        int n, nicon;
        PsnesStatusLine line[PSNES_STATUS_UNIT_LINES];
        PsnesStatusIcon icon[PSNES_STATUS_ICONS];
    } unit;
} PsnesStatusModel;

/* the panels of a cw x ch client as the core places them (each the rectangle given to DrawSunkenPanel: filled
 * [l, r) x [t, b), its border lines at l, t, r and b) */
void psnes_status_rects(int32_t cw, int32_t ch, PresentRect *palace, PresentRect *info, PresentRect *unit);
/* the client (cw x ch XRGB pixels into px) for m: core, the core's client pixels of the same size (the palace
 * panel's, the warming sign's, and a panel's whole while m has no content for it); rom: the cartridge image */
void psnes_status_draw(uint32_t *px, int32_t cw, int32_t ch, const PsnesStatusModel *m, const PsnesMapArt *a,
                       const uint8_t *rom, const uint32_t *core);

void psnes_status_clear(void);          /* the observed content forgotten (a new run) */
void psnes_status_force(void);          /* the window drawn again at the next update */
void psnes_status_free(void);
void psnes_status_event(const ObsEvent *e);
void psnes_status_probe(const ObsProbe *p);
/* The Status window's visible client drawn again over f (the play frame: the core's coordinates), less what is
 * drawn over the windows (the open menus' popups, the move or size outline), when anything it shows changed or the
 * core's damage dmg meets it; core: the core's frame.  1 when drawn (always 0 without the observer). */
int psnes_status_update(PresentFrame *f, const PsnesMapArt *a, const uint8_t *rom, const PresentFrame *core,
                        const PresentRect *dmg);
#endif
