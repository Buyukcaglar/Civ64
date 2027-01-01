/*
 * pdos_menu.h - the DOS game's menus in play (extension D6fS-b; docs/ext-D6fS-b-record.md; the orchestrator's rulings of
 * 2026-10-17 about 08:20 UTC: H2, M2, the ADVISORS / WORLD boundary at 184, Options open after a toggle).  Pure: the
 * DOS menu bar and the DOS menu boxes as the DOS listing builds them, from the DOS program's own data (the registry's
 * tables, read at run time) and from facts the caller reads from the core (PdosMenuFacts); no emulation read, no
 * random number, nothing the core sees (P0).  Portable C (DESIGN.md 1).
 *
 * The bar (R:0238:0FEA): the rectangle (0, 0, 320, 8) filled in colour 0 (R:0000:0BFA), the five titles of
 * DGROUP:1D6F..1D8E (the registry's MENU_TITLES) at x 8, 64, 128, 192 and 240, y 1, in colour 15 through R:0182:005C
 * (a title's 87h switches the rest to 7).  No title is ever recoloured (R:1C84 and R:1D05 draw no title highlight).
 * The menus (R:1C84:0000): the menu under a press on the bar is x / 60 clamped to 0..4 (R:1C84:0019..002E,
 * R:1DC4:007C); ruling 3 moves the ADVISORS / WORLD boundary from 180 to 184 (ADVISORS is drawn over 128..183), so a
 * title is hit wherever it is drawn (a recorded deviation).  Each menu is a menu box R:1D05:0000 (no release wait at
 * its entry) at its DOS position:
 *   GAME        R:1C84:00AD, (16, 8): DGROUP:2BD4 (+ DGROUP:2C30 " View Replay" when [4CD8] & 100h); Save Game
 *               (row 4) disabled when the turn [81D2] is 0 ([B276] = 10h); the jump table R:1C84:01C0: Tax Rate,
 *               Luxuries Rate, FindCity, Options (the Options box R:1C84:013B), Save Game, REVOLUTION!, a blank row
 *               (nothing, R:1C84:01D4), Retire, QUIT to DOS, View Replay;
 *   Options     R:1C84:013B, (24, 16) over GAME: DGROUP:2C3E ("Options:" and eight rows), the '^' marks from
 *               [19C0] (D7F2, R:1D05:0939..0951); a choice toggles its option and the box opens again with that row
 *               ([2F9A]), Escape (-1) ends GAME;
 *   ORDERS      R:1C84:01D8(civ, unit), (72, 8): no box for unit -1 or 80h; the rows built per unit and square
 *               (pdos_menu_spec);
 *   ADVISORS    R:1C84:0615, (112, 8): DGROUP:2DD6 + 2E32;
 *   WORLD       R:1C84:06E4, (144, 8): DGROUP:2E5D + 2EA5, SpaceShips (row 5) disabled when ([4CD8] & FE00h) == 0;
 *   CIVILOPEDIA R:1C84:07AF, (182, 8): DGROUP:2ED1 + 2F25.
 * Each row maps to the Windows command that does the same job (the item map; PdosRSpec.cmd): GAME 102, 103, 104, the
 * Options popup, 101, 113, none, 114, 115, none (View Replay: the core has no command for it); Options 105..112;
 * ORDERS by the row's key (' ' 301, b 302, r 303, i 304, m 305, p 306, f 307, w 308, s 309, g 310, P 311, h 312,
 * u 313, D 318; the blank row none); ADVISORS 401..406, WORLD 501..506, CIVILOPEDIA 601..606 (resources.md MENU 128).
 */
#ifndef PDOS_MENU_H
#define PDOS_MENU_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_reskin.h"

enum PdosMenu {
    PDOS_M_GAME = 0,
    PDOS_M_ORDERS,
    PDOS_M_ADVISORS,
    PDOS_M_WORLD,
    PDOS_M_PEDIA,
    PDOS_M_OPTIONS,                  /* GAME's Options box (R:1C84:013B) */
    PDOS_M_COUNT
};
#define PDOS_M_TITLES 5              /* the bar's titles (GAME .. CIVILOPEDIA) */
#define PDOS_M_BAR_H 8               /* R:0238:0FEA: the bar's rows (fill (0, 0, 320, 8)) */
#define PDOS_M_ZONE 60               /* R:1C84:0019..002E: the menu under bar x is x / 60 */
#define PDOS_M_WORLD_X 184           /* ruling 3: the ADVISORS / WORLD boundary (DOS: 180) */
#define PDOS_M_GAP 0u                /* PdosRSpec.cmd of a row with no core command (a blank row, View Replay) */
#define PDOS_M_POPUP 0x8000u         /* PdosRSpec.cmd: PDOS_M_POPUP | c, the popup item whose popup's first command is c */

/* the DOS menu under logical bar x (x / 60 clamped to 0..4, the boundary at 184) */
int pdos_menu_zone(int32_t x);
/* a title's x (R:0238:1011..1071: 8, 64, 128, 192, 240), -1 for no title */
int16_t pdos_menu_title_x(int menu);
/* a menu box's DOS position (R:1C84:00C0 .. 07C5): 1, or 0 for no such menu */
int pdos_menu_box_xy(int menu, int16_t *x, int16_t *y);
/* the DOS menu of a Windows popup by its first command (resources.md MENU 128: File 1xx GAME, its Options popup 105
 * OPTIONS, Orders 3xx ORDERS, Advisors 4xx ADVISORS, World 5xx WORLD, Civilopedia 6xx CIVILOPEDIA), -1 for a
 * Windows-only menu (Edit, City, Help) */
int pdos_menu_of(int first_cmd);
/* the hundreds of a DOS menu's commands (its Windows title group: GAME and OPTIONS 1, ORDERS 3, ...), 0 none */
int pdos_menu_group(int menu);
/* the bar drawn at the DOS resolution on s (k = 2 over a w x h bar rectangle of A pixels: ceil(w / 2) x ceil(h / 2)):
 * every row filled in colour 0 (R:0238:0FEA), the five titles at their x, y 1, in font 1 from colour 15 (pdos_text_t,
 * R:0182:005C).  0, or -1 without memory or DOS data */
int pdos_menu_bar_draw(PdosSurf *s, int32_t w, int32_t h);

/* What the DOS menus read from the game, as the core has it (the caller reads the core; DOS addresses for the DOS
 * listing's equivalents) */
typedef struct PdosMenuFacts {
    uint8_t turn0;                   /* GAME: the turn is 0 ([81D2]; the core's g_gameTurn): Save Game disabled */
    uint8_t replay;                  /* GAME: the View Replay row ([4CD8] & 100h; the core's g_spaceshipFlags) */
    uint8_t spaceships;              /* WORLD: SpaceShips enabled (([4CD8] & FE00h) != 0) */
    uint8_t options;                 /* Options: the '^' marks by row (bit i: row i; [19C0], the core's check marks) */
    uint8_t unit;                    /* ORDERS: an active unit (DOS: unit not -1 or 80h); else no box */
    uint8_t type;                    /* its type ([81D7]: 0 settlers, 0Eh, 17h, below 1Ah land and sea units) */
    uint8_t domain;                  /* its type's domain ([1138 + 22h type]: 0 land) */
    uint8_t role;                    /* its type's role ([1148 + 22h type]: 5 a transport) */
    uint8_t next;                    /* the next unit in its stack ([81DE]; FFh none) */
    uint8_t rail;                    /* advance 31h known (Railroad; R:0ADE:22B5) */
    uint8_t fortress;                /* advance 2Dh known (Construction) */
    uint8_t water;                   /* irrigation water next to the square (R:0403:3FD0) */
    uint8_t impr;                    /* the square's improvements (R:1AEA:1585: 1 city, 2 irrigation, 4 mine, 8 road,
                                        10h railroad, 40h pollution) */
    int16_t irr, mine;               /* the square's terrain's irrigation and mining effects ([044A], [044E] + 0Ch
                                        terrain): -2 (mines: <= -2) build, -1 nothing, >= 0 the map colour it becomes */
} PdosMenuFacts;

/* The facts from the core's memory through `read` (emulated memory, as pdos_scn_world.h's pdos_world_read): the turn
 * (g_gameTurn 12D8:42FE), the spaceship flags (g_spaceshipFlags 12D0:00B6) and, for unit `unit` (0..7Fh) of
 * civilization `civ` while the core's Orders menu is not grayed (g_ordersMenuGrayed 1420:2E9A: UpdateOrdersMenu
 * 1120:0023 grays it for unit -1 or 80h and above, DOS's no-box case), the unit (g_units 1420:62FC: +1 x, +2 y, +3
 * type, +0Ah next), its type (g_unitTypes 1420:1A38, 16h bytes: +2 domain, +12h role), the square's improvements
 * (GetTileImprovements 1110:199B: the map page's pixel (x, y + 100) + (pixel (x, y + 150) << 4)), its terrain's effects
 * (GetTerrainType: g_terrainByMapColor 12D8:0000 of the pixel (x, y); g_terrainImprovementRules 12B8:0000, 0Ch each: +0
 * irrigation, +4 mining) and the advances 31h and 2Dh (g_civKnownAdvances 12D8:3F0E, five words a civilization).
 * water and options are left 0 (the caller's: the core's menu items).  1, or 0 when a read failed (f then has no
 * unit) */
int pdos_menu_facts_read(PdosMenuFacts *f, uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n), int civ, int unit);

/* The DOS menu box of `menu` into s (pdos_r_spec_init'ed by the caller: its id, kind and font are kept; its position
 * set to the DOS one): the header lines and the rows from the DOS data, raw (PROF 3.4), each row's command in
 * s->cmd[] (PDOS_M_GAP, PDOS_M_POPUP | c, or the command), the disabled rows in s->disabled and the Options marks in
 * s->marks.  The rows, 0 for no box (ORDERS without a unit), -1 without DOS data (the caller keeps its own box) */
int pdos_menu_spec(int menu, const PdosMenuFacts *f, PdosRSpec *s);

#endif /* PDOS_MENU_H */
