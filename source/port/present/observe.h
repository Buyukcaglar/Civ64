/*
 * observe.h - the observer's channel into the presentation (extension prompt 5.2 O1, O2, O5, O6;
 * DESIGN.md 12.5; claude/port/docs/verify/ext-d1-draft-A.md 3 and 4).  Portable C.
 *
 * Events (O1).  w16 emits an ObsEvent at each change a presentation may need (window creation,
 * showing, geometry, z-order, activation, focus, text, controls, menus, drawing, damage, bitmaps,
 * palettes, the cursor, sounds, the screen size), synchronously, after the change (a window's
 * destruction before its record goes), stamped with the virtual time.  obs_event gives it to every
 * registered listener in registration order, visible or not (O6).  The events are a channel of
 * their own: the base trace (w16_trace_fn, events.log) does not change.
 *
 * Probes (O2).  A probe is a function of the original program (OBS_PROBES[], obs_tables.c) whose
 * entry, exit or both the observer sees (vm.h vm_probe_install).  obs_probe receives the hit as an
 * ObsProbe, names its call site (OBS_CALLSITES[], by the return address), counts it and gives it to
 * the listeners.  Arguments and results are read with the w16q_* queries (w16_obs.h).
 *
 * Nothing here or in a listener may change core-visible state: listeners read through w16q_* only
 * (O3) and run inside the guard (w16_obs.h, O4).  Under CIV_OBSERVER 0 the types stay declared,
 * obs_init is empty and observe.c and obs_tables.c compile to nothing (draft A 9).
 */
#ifndef CIV_OBSERVE_H
#define CIV_OBSERVE_H

#include <stdint.h>

#include "w16_int.h"

/* ---- event types (draft A 3.2) ---------------------------------------------------------------- */
enum ObsEventType {
    OBS_WND_CREATE = 1,   /* u.create; emitted before the window is linked into the z-order, which
                             OBS_WND_ZORDER follows at once */
    OBS_DLG_CREATE,       /* u.create: a dialog from a template, its controls created, before
                             WM_INITDIALOG (tmpl: the integer id, 0 for a named template;
                             tmpl_name: CreateDialog's template argument) */
    OBS_WND_DESTROY,      /* each window of the tree, before its record is freed */
    OBS_WND_SHOW,         /* the window's own visible bit set */
    OBS_WND_HIDE,         /* the window's own visible bit cleared */
    OBS_WND_RECT,         /* u.rect: the window rectangle changed (its children move with it) */
    OBS_WND_ZORDER,       /* u.z: the window was linked after u.z.after (0: at the top) */
    OBS_WND_ACTIVATE,     /* u.act.other: the previously active window (hwnd 0: none active) */
    OBS_FOCUS,            /* u.act.other: the previous focus (hwnd 0: no focus) */
    OBS_WND_TEXT,         /* the window text changed */
    OBS_WND_ENABLE,       /* u.ctl.state: 1 enabled, 0 disabled */
    OBS_CTL_CHECK,        /* u.ctl.state: a button's check state (no w16 button keeps one) */
    OBS_CTL_PRESSED,      /* u.ctl.state: a push button pressed (1) or released (0) */
    OBS_LB,               /* u.lb: OBS_LB_* below */
    OBS_EDIT,             /* u.edit.what: OBS_EDIT_* below */
    OBS_MENU_TRACK,       /* u.menu: the menu loop starts (item 1) or ends (item 0); hmenu the bar */
    OBS_MENU_OPEN,        /* u.menu: a popup at `level` opened and drawn, r its rectangle */
    OBS_MENU_HILITE,      /* u.menu: item (-1: none) of `level` highlighted, r its rectangle */
    OBS_MENU_CLOSE,       /* u.menu: the popup at `level` closed, r the rectangle it uncovered */
    OBS_SYS_TRACK,        /* u.menu: the move/size loop starts (item 1, after the first outline)
                             or ends (item 0, after the last); r the outline's rectangle */
    OBS_DRAW,             /* u.draw */
    OBS_SCREEN_DAMAGE,    /* u.rect.new_r: the virtual screen changed there (w16_screen_dirty) */
    OBS_BITMAP,           /* u.bmp: OBS_BMP_* below */
    OBS_PAL_ANIMATE,      /* u.pal: AnimatePalette's entries (moved: physical entries changed) */
    OBS_PAL_REALIZE,      /* u.pal: RealizePalette changed `count` physical entries */
    OBS_PAL_SELECT,       /* u.pal: hpal selected into hdc */
    OBS_PAL_SET,          /* u.pal: a palette's entries set (CreatePalette) */
    OBS_CURSOR,           /* u.cursor: SetCursor changed the cursor */
    OBS_SOUND,            /* u.sound: sndPlaySound */
    OBS_BEEP,             /* MessageBeep */
    OBS_SCREEN_SIZE,      /* u.screen: the virtual screen's new size (F105, F110) */
    OBS_EVENT_TYPES       /* count + 1 */
};

/* drawing operations (ObsDraw.op) */
enum ObsDrawOp {
    OBS_OP_FILLRECT = 1,
    OBS_OP_FRAMERECT,
    OBS_OP_LINE,
    OBS_OP_POLYLINE,
    OBS_OP_POLYGON,
    OBS_OP_SETPIXEL,
    OBS_OP_BITBLT,
    OBS_OP_TEXTOUT,
    OBS_OP_DRAWTEXT,
    OBS_OP_CTL_PAINT,     /* a standard control's own drawing (hwnd in ObsEvent.hwnd) */
    OBS_OP_NC_PAINT,      /* non-client parts and the move/size outline (screen, hdc 0) */
    OBS_OP_MENU_PAINT,    /* the screen under a closed popup put back (screen, hdc 0) */
    OBS_OP_EXPOSE         /* the desktop repainted (screen, hdc 0) */
};

enum { OBS_LB_INSERT = 1, OBS_LB_DELETE, OBS_LB_RESET, OBS_LB_SELECT, OBS_LB_TOP };
enum { OBS_EDIT_TEXT = 1, OBS_EDIT_SEL };
enum { OBS_BMP_CREATE = 1, OBS_BMP_BITS, OBS_BMP_DELETE, OBS_BMP_DAMAGE };

typedef struct ObsDraw {
    uint16_t op;          /* OBS_OP_* */
    uint16_t hdc;         /* 0 for screen changes made by window management */
    uint8_t screen;       /* 1 virtual screen, 0 memory bitmap */
    uint16_t hbmp;        /* destination bitmap of a memory DC */
    W16Rect changed;      /* destination coordinates; may be empty */
    W16Rect rect;         /* the operation's rectangle or bounding box, DC coordinates */
    int16_t x, y;         /* TextOut origin, line end, pixel */
    uint16_t src_hdc, src_hbmp;
    uint8_t src_screen;
    int16_t sx, sy;
    uint32_t rop;
    uint32_t text_rgb, bk_rgb;                      /* DC state now */
    uint16_t bk_mode, align, hfont, hbrush, hpen, rop2;
    uint32_t text_vptr;   /* bytes stay readable during the callback */
    uint16_t text_len, format;
    const int16_t *pts;   /* host copy (x, y pairs), valid during the callback */
    uint16_t npts;
} ObsDraw;
/* the most points an OBS_OP_POLYLINE event copies (Polyline's own count has no limit) */
#define OBS_PTS_MAX 256

typedef struct ObsEvent {
    uint16_t type;        /* OBS_* above */
    uint16_t hwnd;        /* window concerned, or 0 */
    uint64_t t_us;        /* w16_clock_us() at emission */
    union {
        struct { uint32_t style, exstyle; uint16_t parent, id, tmpl; uint32_t tmpl_name; } create;
        struct { W16Rect old_r, new_r; uint8_t moved, sized; } rect;
        struct { uint16_t after; } z;
        struct { uint16_t other; } act;
        struct { uint16_t state; } ctl;
        struct { uint16_t op; int16_t index; } lb;
        struct { uint16_t what; } edit;
        struct { uint16_t hmenu; uint8_t level; int16_t item; W16Rect r; } menu;
        const ObsDraw *draw;
        struct { uint16_t hpal; uint16_t start, count; uint16_t hdc; uint8_t moved; } pal;
        struct { uint16_t hcur, prev; } cursor;
        struct { uint32_t name_vptr; uint16_t flags; } sound;
        struct { uint16_t hbmp; uint16_t op; int16_t w, h; uint8_t bpp; W16Rect r; uint16_t hdc; } bmp;
        struct { int32_t w, h; } screen;
    } u;
} ObsEvent;

/* ---- probes (draft A 4.2) --------------------------------------------------------------------- */
enum { OBS_ENTER = 1, OBS_EXIT = 2 };     /* the values of vm.h VM_PROBE_ENTER / VM_PROBE_EXIT */

typedef struct ObsProbe {
    uint16_t id;          /* row of OBS_PROBES[] */
    uint8_t phase;        /* OBS_ENTER or OBS_EXIT */
    uint8_t far_ret;      /* the frame's return kind */
    uint32_t addr;        /* function start, SSSS:OOOO */
    uint32_t ra;          /* return address as fr_enter stored it (offset only when far_ret is 0) */
    int16_t site;         /* the matching OBS_CALLSITES row, -1 when none matches */
    uint64_t t_us;        /* w16_clock_us() at the hook: the probe's virtual time */
    uint32_t arg_base;    /* SS:offset of the first argument word (obs_arg_base) */
} ObsProbe;

typedef struct ObsProbeRow {
    uint32_t addr;        /* the function's start, SSSS:OOOO (a FrameDesc of core/gen/civ_frames.c) */
    const char *name;
    uint8_t phases;       /* OBS_ENTER | OBS_EXIT */
    uint8_t far_ret;      /* its FrameDesc's far_ret */
} ObsProbeRow;

typedef struct ObsCallsiteRow {
    uint32_t callee;      /* a key of OBS_PROBES[] */
    uint32_t ra;          /* the return address: the instruction after the call (full SSSS:OOOO) */
    uint8_t far_ret;      /* the callee's: 0 compares the offsets only (a near callee) */
    const char *label;    /* "Callee@SSSS:OOOO" of the call instruction */
} ObsCallsiteRow;

#include "obs_tables.h"   /* OBS_NPROBES, OBS_NCALLSITES, the OBS_P_<name> row numbers */

extern const ObsProbeRow OBS_PROBES[OBS_NPROBES];          /* sorted by address */
extern const ObsCallsiteRow OBS_CALLSITES[OBS_NCALLSITES]; /* sorted by callee, then ra */

/* The marker of a consumer that acts at a key's exit, placed next to its `phase == OBS_EXIT` test
 * (draft A 6.2, RV2-1): obs_lint.py checks that the key has the exit phase.  It names the row
 * constant, so a misspelt key does not compile. */
#define OBS_AT_EXIT(key) ((void)(key))

/* ---- listeners (O6) ---------------------------------------------------------------------------- */
typedef struct ObsListener {
    void (*on_event)(void *ctx, const ObsEvent *e);    /* NULL: none */
    void (*on_probe)(void *ctx, const ObsProbe *p);    /* NULL: none */
    void *ctx;
} ObsListener;
#define OBS_LISTENERS_MAX 8   /* Four profiles, Birth/map, and diagnostic listeners; independent stores.
                              * extension BS3: 4 -> 6 (the DOS profile, the Birth synchronisation, the map
                                 * layer and, in the harness, the timeline log and the BS checks) */

#if CIV_OBSERVER
/* The run's observer state, before the core starts (civ64_main.c after w16_host_start, the
 * harness's hh_run before vm_set_step_fn; draft A 4.1): the listeners forgotten, the run's profiles
 * registered (profile.h present_profiles_init: Windows, and DOS when its store is open; they listen
 * again), the hit counts and diagnostics cleared, the guard depth 0 and the probe table installed.
 * 0, or -1 when a profile or the table is refused. */
int obs_init(void);
/* registers a listener (copied) after those registered since obs_init: 0, or -1 when full */
int obs_listen(const ObsListener *l);
/* w16 (w16_obs.c), inside the guard */
void obs_event(const ObsEvent *e);
void obs_probe(ObsProbe *p);               /* fills p->site, counts, dispatches */
void obs_tick(void);                       /* the presentation tick: present_tick (profile.h) */
/* the hits of probe row id since obs_init (observer-probes.log) */
void obs_probe_hits(uint16_t id, uint64_t *enter, uint64_t *exit);
/* events delivered since obs_init, by type (0 <= type < OBS_EVENT_TYPES) */
uint64_t obs_event_count(uint16_t type);
/* The row of (callee, ra) in OBS_CALLSITES[] with the near-callee comparison of draft A 4.2
 * (offsets only when the callee's return is near), -1 when none; and the OBS_ENTER / OBS_EXIT
 * bits of the key at addr, 0 when it is not a key.  Both read the fixed tables only, so they may
 * be called at reset and registration (RV2-1, RV2-4). */
int obs_callsite(uint32_t callee, uint32_t ra);
uint8_t obs_probe_phases(uint32_t addr);
/* obs_callsite over rows[0..n) (sorted by callee, then ra): the table-independent part, which
 * tests/test_observer.c also runs on rows of its own (a near callee) */
int obs_callsite_in(const ObsCallsiteRow *rows, int n, uint32_t callee, uint32_t ra);
#else
#define obs_init() 0
#endif

/* MODERN-44 (audit F5): the verify mode's comparisons of an observer's kept or skipped state with its fresh
 * computation (present.h present_verify_on; with the observer compiled in or out).  A listener whose exact skip would
 * apply computes afresh instead, uses the fresh result and calls obs_verify_note(kind, differs): one comparison of
 * kind (OBS_VFY_*), a disagreement when differs != 0.  obs_verify_flush writes the comparisons since its last line as
 * one pspeed X line (pspeed.h pspeed_verify) with stale 11: ndiff the disagreements, npx the comparisons, l, t, r the
 * comparisons of kinds 1, 2, 3, fx the first disagreeing kind (0: none), fy that kind's disagreements; nothing when
 * there were none.  obs_tick flushes at its next tick after a disagreement, else every OBS_VFY_TICKS ticks. */
#define OBS_VFY_CURSOR 1              /* pdos_cursor.c: the generation key said "the same image" */
#define OBS_VFY_RESKIN 2              /* pdos_reskin.c: flush's guard said "nothing to draw" */
#define OBS_VFY_WOVER 3               /* pdos_profile.c: update_wover's serial said "still 0" */
#define OBS_VFY_KINDS 4
#define OBS_VFY_TICKS 60u
void obs_verify_note(int kind, int differs);
int obs_verify_due(void);             /* a disagreement not yet written */
/* the comparisons and disagreements of kind since obs_verify_reset (the unit tests) */
void obs_verify_counts(int kind, uint64_t *compared, uint64_t *differed);
void obs_verify_flush(void);
void obs_verify_reset(void);

#endif /* CIV_OBSERVE_H */
