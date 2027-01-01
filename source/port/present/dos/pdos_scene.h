/*
 * pdos_scene.h - the scene table in code and the scene stack (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 9.1, 9.2; DOS-PROFILE.md 1).  An entry probe that matches a row (key
 * and call site) pushes the row; the matching exit pops it; a row bound to a dialog template also
 * pops when its window is destroyed.  The top row decides the frame kind (pdos_compose); area C
 * reads the stack for its timelines and adapters through pdos_scene_top / _at / _listen.
 *
 * Keys are OBS_P_* row numbers of the observer's probe table (obs_tables.h), not addresses: a static
 * initialiser cannot read OBS_PROBES[] (deviation from the draft's "uint32_t" keys, recorded in
 * ext-D4a-record.md).  The call-site filters are full SSSS:OOOO return addresses.
 *
 * The module follows the observer by value only: ObsEvent and ObsProbe arrive from pdos_profile.c.
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SCENE_H
#define PDOS_SCENE_H

#include <stdint.h>

struct ObsEvent;
struct ObsProbe;

#define PDOS_NO_KEY 0xFFFFu            /* no probe key (OBS_P__ErrorMessage is row 0) */
#define PDOS_SCENE_ROWS 141            /* DOS-PROFILE.md 1.8: rows 1..141 */
#define PDOS_SCENE_DEPTH 16            /* 9.2: at most 16 levels */

enum PdosSceneClass { PDOS_N = 1, PDOS_R, PDOS_A, PDOS_W };            /* DOS-PROFILE.md 0.1 */
enum PdosRenderer {                    /* who draws the row's scene */
    PDOS_RD_NONE = 0,                  /* class W: shown as the Windows profile shows it */
    PDOS_RD_SCRIPT,                    /* an area C timeline (intro, title, Birth) */
    PDOS_RD_REPLAY,                    /* logical replay (pdos_replay) and the scene's renderer */
    PDOS_RD_RESKIN,                    /* a class R element from the control tree (pdos_reskin) */
    PDOS_RD_PLAY                       /* class A art in the Windows layout (pdos_play) */
};
enum PdosPalRecipe {                   /* the scene's palette recipe (pdos_pal.h; PALETTE.md 5) */
    PDOS_PAL_KEEP = 0,                 /* no palette of its own */
    PDOS_PAL_LOGO,                     /* LOGO.PIC (intro, logo, title menu) */
    PDOS_PAL_CUSTOM,                   /* CUSTOM.PIC */
    PDOS_PAL_BIRTH,                    /* BIRTHn.PAL, faded in */
    PDOS_PAL_DIFFS,                    /* DIFFS.PIC */
    PDOS_PAL_MAP,                      /* MAP.PIC's palette (Play on EARTH) */
    PDOS_PAL_PLAY,                     /* SP256.PAL 0..127 + back<g><a|m>.pal 128..255 */
    PDOS_PAL_ICONPG,                   /* iconpg1.pal / iconpga.pal / hill.pal through R:1DC4:047D */
    PDOS_PAL_HILL,                     /* HILL.PAL */
    PDOS_PAL_NUKE,                     /* NUKE1.PIC */
    PDOS_PAL_DISCOVERY                 /* the discovery scene's palette */
};
enum PdosTimeline { PDOS_TL_TD = 1, PDOS_TL_TC = 2, PDOS_TL_TX = 4, PDOS_TL_TS = 8 };   /* 0.2 */
enum PdosAdapter {                     /* DOS-PROFILE.md 0.3: the first one a row names */
    PDOS_AD_UNSET = 0,                 /* "-" or "per scene" */
    PDOS_AD_INTRO, PDOS_AD_TITLE, PDOS_AD_BIRTH, PDOS_AD_SETUP, PDOS_AD_CUSTOM, PDOS_AD_TEXT,
    PDOS_AD_MENU, PDOS_AD_STACK, PDOS_AD_WAIT, PDOS_AD_CITY, PDOS_AD_REPORT, PDOS_AD_PEDIA,
    PDOS_AD_PALACE, PDOS_AD_SPACE, PDOS_AD_PLAY, PDOS_AD_MENUBAR, PDOS_AD_PASS,
    PDOS_AD_NONE                       /* I-none */
};
enum { PDOS_AT_ENTER = 1, PDOS_AT_EXIT = 2 };   /* the values of OBS_ENTER and OBS_EXIT */

typedef struct PdosColourMap PdosColourMap;     /* Windows index -> DOS index (8.4; D5 and later) */

typedef struct PdosSceneRow {
    uint16_t row;           /* DOS-PROFILE.md row number */
    uint8_t cls;            /* PDOS_N, PDOS_R, PDOS_A, PDOS_W */
    uint16_t entry;         /* OBS_P_* of the entry probe's function (its OBS_ENTER pushes the row);
                               PDOS_NO_KEY: a row with no probe of its own (never pushed) */
    uint32_t ra;            /* call-site filter on the entry: the return address, 0 = any; resolved
                               once with obs_callsite in pdos_scene_reset and matched through
                               ObsProbe.site (an unresolved pair is a configuration error) */
    uint16_t exit;          /* OBS_P_* whose probe pops the row, in phase exit_at and with the filter
                               exit_ra; PDOS_NO_KEY: the exit of the entry function (so the entry
                               key needs the X phase; A 6.2 lint, RV2-1) */
    uint32_t exit_ra;
    uint8_t exit_at;        /* PDOS_AT_ENTER or PDOS_AT_EXIT (with exit != PDOS_NO_KEY) */
    uint16_t dlg;           /* dialog template the scene window is created from, 0 = none: the row
                               is bound to the window and also pops when it is destroyed */
    uint8_t renderer;       /* PDOS_RD_* */
    uint8_t pal;            /* PDOS_PAL_* */
    uint8_t timeline;       /* PDOS_TL_* bits (area C) */
    uint8_t adapter;        /* PDOS_AD_* (area C) */
    const PdosColourMap *colours;   /* NULL = none */
} PdosSceneRow;

extern const PdosSceneRow pdos_scene_rows[PDOS_SCENE_ROWS];   /* pdos_scene_tab.c */

/* ---- the stack ------------------------------------------------------------------------------------ */
/* Forgets the stack, the renderer-ready flags, the counters and resolves the table against the
 * observer's tables (obs_callsite, obs_probe_phases): a row whose ra names no OBS_CALLSITES row, whose
 * exit-0 entry key lacks the X phase, or whose exit key lacks its phase is a configuration error:
 * counted in pdos_diag scene_config and the row is never pushed.  Listeners are kept. */
void pdos_scene_reset(void);
/* the number of configuration errors found by the last reset */
int pdos_scene_config_errors(void);

/* OBS_WND_DESTROY pops the rows bound to the window, OBS_DLG_CREATE binds the pending row (and
 * re-targets it to the row of the same entry and call site whose template matches, 9.2) */
void pdos_scene_on_event(const struct ObsEvent *e);
/* entry: push; exit: pop (and every row above it); other keys' pops */
void pdos_scene_on_probe(const struct ObsProbe *p);

const PdosSceneRow *pdos_scene_top(void);
int pdos_scene_depth(void);
const PdosSceneRow *pdos_scene_at(int level);           /* 0 = the bottom; NULL beyond the depth */
uint16_t pdos_scene_hwnd_at(int level);                 /* the bound window, 0: none or pending */
uint32_t pdos_scene_serial(void);                       /* bumped by every push, pop and rebind */
/* one listener of area C: entered 1 on a push, 0 on a pop; t_us the event's time.  NULL: none. */
void pdos_scene_listen(void (*fn)(const PdosSceneRow *r, int entered, uint64_t t_us));

/* The kind of frame the stack asks for (6.3 item 2): the topmost row that is not class R is class N
 * and has a ready renderer.  A row whose renderer is not ready yields the A frame (nothing of the DOS
 * N scene exists yet to show). */
void pdos_scene_set_ready(uint16_t row, int ready);     /* a renderer registers itself (area C, D5..) */
int pdos_scene_is_ready(uint16_t row);
const PdosSceneRow *pdos_scene_top_non_r(void);         /* NULL: no such row */
int pdos_scene_wants_n(void);                           /* 1: a ready N row is the topmost non-R row */
int pdos_scene_row_index(const PdosSceneRow *r);        /* 0-based index in the table, -1: not a row */

#endif /* PDOS_SCENE_H */
