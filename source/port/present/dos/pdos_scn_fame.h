/*
 * pdos_scn_fame.h - the DOS Hall of Fame screen (extension D5f; SCENES 7.5, SCENES-PLAY 7.17; DOS-PROFILE rows 7 and
 * 105; BRIEF-d5.md ruling 6).  The core's ShowHallOfFame 1080:0119 (from the title: call site 11E0:0842, argument
 * -1, row 7; at the end of a game: call site 1080:06E2, argument the new entry's slot, row 105) is shown as the DOS
 * program's O3:00D7(slot), drawn on page 0 of the N machine pdos_mn() from DOS static content and the core's Hall
 * of Fame entries (g_hallOfFame, six entries of 4Eh bytes, LoadHallOfFame 1080:0023 has read them; the DOS
 * program's own read O3:002B of FAME.DTA is the core's):
 *
 *   - the screen filled with colour 15 (O3:00DF: R:0000:0BFA(0, 0, 320, 200, 15)); FAME_TEXT's "CIVILIZATION" and
 *     "HALL OF FAME" (DGROUP:33BE, 33CB) centred at (160, 16) and (160, 24) in colour 0 (O3:00FB, 0112:
 *     R:0182:00B3); the line (80, 32)..(240, 32) in colour 14 (O3:0129: R:0182:000A);
 *   - the entries from y 40, 26 rows apart (O3:0145, 0219, 04B7), in the port's current font, entries 0..4 (the
 *     loop O3:0151..0172 draws entry 5 only for slot 5, and then not entry 4): an entry with a score of 0 or less
 *     is " ---" at (8, y) in colour 0 (O3:01EF..021D); otherwise three lines 8 rows apart:
 *       1. rank + ". " + the leader's name + ", " + FAME_RANKS[difficulty] + " of the " + the civilization's name +
 *          " to " + |year| + " BC." or " AD." at (8, y) in colour 0; when x + its width reaches 320 the text ends
 *          after the civilization's name (O3:0220..037C);
 *       2. "Population: " + the population (R:1DC4:0337: p / 100 "," [0] p % 100 "0,000", or p % 100 "0,000"
 *          below 100) + ", Score: " + the score + the difficulty's " (Chieftan)" .. " (Emperor)" at (20, y) in
 *          colour 7 (O3:0384..0438);
 *       3. "    --- CIVILIZATION RATING: " + (difficulty + 1) * score / 50 (16-bit product, O3:0468..0477) +
 *          "% ---" at (20, y) in colour 12 (O3:0440..04AB);
 *     the new entry (row 105's slot) recoloured 15 -> 14 over (4, y - 2, 296, 26) (O3:04C6: G#3);
 *   - the names are the DOS records' 16 bytes (R:1DC4:0500 copies 16): the core's names to their end, at most 16
 *     characters; the "Clear" button of a slot (O3:0174..01AA, ruling P18) is omitted, as the Windows program has
 *     none.
 *
 * The screen is drawn at ShowHallOfFame's entry (a probe step) and stays on page 0 after its exit (the title box is
 * drawn over it again, R:01A8:0807, pdos_seq.c).  From the title the pointer is hidden while it shows
 * (R:01A8:07EF R:01A8:0268 .. R:01A8:0804 R:01A8:0250).  The core's dialog 148 of ShowHallOfFame (the
 * OBS_DLG_CREATE while the screen shows) is the view's window: the owner of pdos_scn_setup claims it.  The core's
 * entries are read with w16q_read (under CIV_OBSERVER, at the probe step only) or through the test query.  No
 * emulation writes, no clock, no generator, never g_randSeed (P0).  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCN_FAME_H
#define PDOS_SCN_FAME_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_tl.h"

struct ObsEvent;
struct ObsProbe;
struct PdosPort;

/* ---- code immediates (C.5.5), each with its listing address ------------------------------------------------- */
#define PDOS_FAME_ENTRIES 6          /* O3:0000: six records of 2Eh bytes (O3:000B) */
#define PDOS_FAME_SHOWN_ROWS 5       /* O3:016E: entry 5 only for slot 5 */
#define PDOS_FAME_NAME 16            /* O3:025F, 02BF: R:1DC4:0500(..., 10h) */
#define PDOS_FAME_SCREEN 15          /* O3:00DF */
#define PDOS_FAME_HEAD_X 0xA0        /* O3:0102, 0119 */
#define PDOS_FAME_HEAD_Y0 0x10       /* O3:00FE */
#define PDOS_FAME_HEAD_Y1 0x18       /* O3:0115 */
#define PDOS_FAME_RULE_X0 0x50       /* O3:0139: R:0182:000A(80, 32, 240, 32, 14) */
#define PDOS_FAME_RULE_X1 0xF0
#define PDOS_FAME_RULE_Y 0x20
#define PDOS_FAME_RULE_COLOUR 14
#define PDOS_FAME_Y0 0x28            /* O3:0145 */
#define PDOS_FAME_DY 0x1A            /* O3:0219: an empty entry; 8 + 8 + 8 + 2 for a full one */
#define PDOS_FAME_X 8                /* O3:01D1 */
#define PDOS_FAME_X2 0x14            /* O3:0429: x + 12 */
#define PDOS_FAME_LINE_DY 8
#define PDOS_FAME_WIDTH 0x140        /* O3:0362: the first line's limit */
#define PDOS_FAME_C1 0               /* O3:036F */
#define PDOS_FAME_C2 7               /* O3:042C */
#define PDOS_FAME_C3 12              /* O3:049F */
#define PDOS_FAME_NEW_OLD 15         /* O3:04CA..04E3: G#3(x - 4, y - 28, 296, 26, 15, 14) */
#define PDOS_FAME_NEW_NEW 14
#define PDOS_FAME_NEW_W 0x128
#define PDOS_FAME_NEW_H 0x1A
#define PDOS_FAME_TEXT 128           /* DGROUP:BA06's use here (the longest line fits) */
/* the core's g_hallOfFame (HallOfFameEntry, core/gen): score +0, difficulty +2, year +6, population +0Ch, the
   leader's name +0Eh and the civilization's plural +2Eh (32 bytes each) */
#define PDOS_FAME_VA 0x142052A8u
#define PDOS_FAME_REC 0x4Eu

/* FAME_TEXT's strings (DGROUP:33BE, 18 in a row) */
enum {
    PDOS_FT_TITLE = 0, PDOS_FT_HEADING, PDOS_FT_EMPTY, PDOS_FT_DOT, PDOS_FT_COMMA, PDOS_FT_OF, PDOS_FT_TO,
    PDOS_FT_BC, PDOS_FT_AD, PDOS_FT_POP, PDOS_FT_SCORE, PDOS_FT_LEVEL, /* five: " (Chieftan)" .. " (Emperor)" */
    PDOS_FT_RATING = PDOS_FT_LEVEL + 5, PDOS_FT_PERCENT, PDOS_FT_COUNT
};

typedef struct PdosFameEntry {
    int16_t score;
    int16_t difficulty;
    int16_t year;
    int16_t population;
    uint8_t leader[PDOS_FAME_NAME + 1];
    uint8_t civ[PDOS_FAME_NAME + 1];
} PdosFameEntry;

/* the profile's reset: no screen (bound to the step log) */
void pdos_fame_reset(void);
void pdos_fame_set_log(PdosLogFn fn, void *ctx);
/* ShowHallOfFame's entry: the entries read, the screen drawn (slot: the argument, -1 from the title); title: 1 for
   the title's call (row 7: the pointer hidden while it shows) */
void pdos_fame_open(int16_t slot, int title, uint64_t t_us);
/* its exit: the screen stays, the view ends */
void pdos_fame_close(uint64_t t_us);
void pdos_fame_on_event(const struct ObsEvent *e);
int pdos_fame_shown(void);           /* between ShowHallOfFame's entry and its exit */
int pdos_fame_slot(void);
int pdos_fame_title(void);           /* shown from the title (row 7) */
uint16_t pdos_fame_wnd(void);        /* ShowHallOfFame's dialog 148 while the screen shows, 0 none */
int pdos_fame_pointer_hidden(void);  /* R:01A8:0268 .. 0250 around O3:00D7 (from the title) */
const PdosFameEntry *pdos_fame_entries(void);   /* as last read */

/* the layout (pure, on a port's font): line 0..2 of the entry e at rank (1..6) into buf (NUL-terminated within cap;
   the first line already cut at the width limit); an empty entry's line 0 is " ---".  Returns the length. */
size_t pdos_fame_line(const struct PdosPort *p, const PdosFameEntry *e, int rank, int line, uint8_t *buf,
                      size_t cap);
/* O3:00D7(slot) on the port */
void pdos_fame_draw(struct PdosPort *p, const PdosFameEntry e[PDOS_FAME_ENTRIES], int slot);
/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.19): OVL05 1000:00EA(slot) on a port of k 2 (the PC-98 driver's
 * page 0), at PC-98 pixels: the screen filled in [C330] and the headings centred at (320, 32) and (320, 48) in [BBF0],
 * the colour words the title's (title 1: from the title, OVL07 27B0) or play's (1358:1E78); the rule (160, 64)..(480,
 * 64) in 14, one pixel; DOS's entries (pdos_fame_line, its first line cut where its width + 8 reaches 640) from y 80:
 * an empty one at (8, y) in 0 and 52 down, a full one at (8, y) in 0, (32, y + 16) in 7, (20, y + 32) in 12 and 52
 * down; the new entry recoloured 15 -> 14 over (0, y - 56, 592, 52) after it; no Clear label (P18, as DOS's) */
#define PDOS_FAME98_X 8              /* 1000:01F2.. [bp-4] */
#define PDOS_FAME98_X2 0x20          /* 1000:04DB: x + 18h */
#define PDOS_FAME98_X3 0x14          /* 1000:0554: x + 0Ch */
#define PDOS_FAME98_Y0 0x50          /* 1000:015B */
#define PDOS_FAME98_DY_EMPTY 0x34    /* 1000:023A */
#define PDOS_FAME98_DY 0x10          /* 1000:0431, 04EE, 0567 */
#define PDOS_FAME98_DY_LAST 4        /* 1000:056B */
#define PDOS_FAME98_RULE_X0 0xA0     /* 1000:0153: DrawLine(A0h, 40h, 1E0h, 40h, 0Eh) */
#define PDOS_FAME98_RULE_X1 0x1E0
#define PDOS_FAME98_RULE_Y 0x40
#define PDOS_FAME98_NEW_DX 8         /* 1000:059C: 0000:5450(P, x - 8, y - 38h, 250h, 34h, 15, 14) */
#define PDOS_FAME98_NEW_DY 0x38
#define PDOS_FAME98_NEW_W 0x250
#define PDOS_FAME98_NEW_H 0x34
#define PDOS_FAME98_WIDTH 0x280      /* 1000:040F: cmp ax, 280h */
void pdos_fame_draw98(struct PdosPort *p, const PdosFameEntry e[PDOS_FAME_ENTRIES], int slot, int title);

/* the test query (NULL: the default, w16q_read of g_hallOfFame) */
typedef int (*PdosFameQ)(PdosFameEntry out[PDOS_FAME_ENTRIES]);
void pdos_fame_set_query(PdosFameQ q);
/* ShowHallOfFame's argument (newEntrySlot) at its entry probe: w16q_arg16 (under CIV_OBSERVER) or the test's */
typedef int16_t (*PdosFameSlotQ)(const struct ObsProbe *p);
void pdos_fame_set_slot_query(PdosFameSlotQ q);
int16_t pdos_fame_arg_slot(const struct ObsProbe *p);

#endif /* PDOS_SCN_FAME_H */
