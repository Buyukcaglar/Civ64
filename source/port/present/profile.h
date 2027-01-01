/*
 * profile.h - graphics profiles, the presentation tick and profile switching (extension prompt 5.2
 * O6, O7, 5.5 T2, 5.7, 5.11, D-2, D-3; DESIGN.md 12.5; claude/port/docs/verify/ext-d1-draft-A.md 7.2,
 * 8).  Portable C (prompt 1).
 *
 * A profile renders the game in one style (8.1): the Windows profile (profile_win.c) shows the RGB
 * conversion of the virtual screen at every core present; the DOS profile (present/dos/
 * pdos_profile.c) keeps a frame of its own current from the observer's events and probes, the core
 * presents and the presentation tick, and shows it through the tick.  The profiles of a run are
 * registered once, before the core starts (present_profiles_init, from obs_init): the Windows profile
 * always, the DOS profile when its asset store is open (pdos_assets_status() == PDOS_OK); an
 * unregistered profile receives nothing and is never shown (8.2).  Every registered profile receives
 * every event, probe and core present and advances at every tick, visible or not (O6, T2).
 *
 * The tick (O7, 7.2) runs at w16's pumps and clock queries (W16_TICK, through obs_tick), inside the
 * observer's guard: it applies a pending switch, advances the profiles, re-issues a changed pointer,
 * calls the sample hook, re-lays out when the visible frame changed its size and shows the visible
 * frame's damage at most once per tick period.  A switch (D-2) happens at the next tick: the layout
 * for the new frame, the whole client drawn again, the cursor issued again; the host window is never
 * resized.  Nothing here changes core-visible state, the emulated clock, w16_present's state or the
 * base trace (P0, draft A 1).
 */
#ifndef CIV_PRESENT_PROFILE_H
#define CIV_PRESENT_PROFILE_H

#include <stdint.h>

#include "frame.h"

struct ObsEvent;   /* observe.h */
struct ObsProbe;

enum PresentProfileId { PRESENT_PROFILE_WINDOWS = 0, PRESENT_PROFILE_DOS = 1,
                        PRESENT_PROFILE_AMIGA = 2, PRESENT_PROFILE_ATARI_ST = 3,
                        PRESENT_PROFILE_SNES = 4,   /* OPT-GFX-SNES-02 (present/psnes_profile.h) */
                        PRESENT_PROFILES = 5 };
/* MODERN-03c (D3, D7): the Modern graphics are the Windows profile with present_modern_enable(1) (pmod.h); this id
 * is a player-facing style beside the profiles, never a registered slot (PRESENT_PROFILES stays 5).  The player's
 * functions below take it: present_player_profile(PRESENT_PROFILE_MODERN) and present_start_profile(...) (both
 * refuse it while no pack is loaded with the provenance on), present_profile_name(...) "modern", and
 * present_profile_to_come() names it while the Windows profile is to come with Modern on. */
#define PRESENT_PROFILE_MODERN 5
/* why host_show is being called (present_show_reason; 7.3) */
enum PresentShowReason {
    PRESENT_SHOW_NONE = 0,
    PRESENT_SHOW_CORE,    /* a core present while the visible profile shows the core frame */
    PRESENT_SHOW_TICK,    /* the visible frame's damage at a tick */
    PRESENT_SHOW_VIEW     /* the whole client: a view, options, a switch, a frame-size change */
};
/* the tick's throttle clock (7.2): the virtual clock (headless, the default), or host_now_us() at
 * the host display's period (Win32); extension D6fS-a: PRESENT_TICK_EVERY, the virtual clock without the throttle
 * (every tick with damage shows: the harness's --tick-period-us 0, for the checks of every presented frame) */
enum PresentTickClock { PRESENT_TICK_VIRTUAL = 0, PRESENT_TICK_HOST = 1, PRESENT_TICK_EVERY = 2 };
#define PRESENT_TICK_PERIOD_US 16667u   /* the virtual clock's period: 60 Hz */
/* MODERN-28: in play under the host clock a hidden profile advances at most every PRESENT_HIDDEN_PLAY_US (and not in
 * an interaction under Modern); a profile made visible advances at that tick (present.c tick_at_body step 2).  Its
 * draws at 1:1 (the Amiga's and the Atari's map at the window's size, at each blink and palette step) were a quarter
 * of the main thread's busy time; every half second still 12 % of it at 1:1 idle (the SNES's play update about 14 ms,
 * the Atari's and the Amiga's draws), so every 2 s */
#define PRESENT_HIDDEN_PLAY_US 2000000u

/* A pointer of a profile's own (8.5): w x h pixels 0xAARRGGBB, top-down, alpha 0 or 255, hot spot
 * (hx, hy); argb NULL hides the cursor.  Since extension UX1 the pixels are the pointer's own (the
 * DOS pointer: one per DOS pixel, on the N and the A frame alike), and the back end draws each as a
 * kx x ky block at present_pointer_factors (scale.h present_pointer_factors_of: UX1, UX1b). */
typedef struct PresentCursor {
    const uint32_t *argb;
    int32_t w, h, hx, hy;
} PresentCursor;

/* The renderer interface (draft A 8.1).  A NULL event, probe, core-present or advance callback does
 * nothing; the others are required (indexed may be NULL: never). */
typedef struct PresentProfile {
    const char *name;                              /* "windows", "dos" */
    int (*available)(const char **reason);         /* 1, or 0 with a sentence why not */
    void (*reset)(void);                           /* at registration (the run's start) */
    void (*on_event)(const struct ObsEvent *e);    /* every event, always (O6) */
    void (*on_probe)(const struct ObsProbe *p);    /* every probe, always (O6) */
    /* each core present: the w x h virtual screen, its palette and the changed rectangle (after the
     * Windows frame was updated: present_core_xrgb is current); copies what it keeps */
    void (*on_core_present)(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768,
                            PresentRect r);
    void (*advance)(uint64_t now_us);              /* at every tick; deterministic in (events, ticks) */
    int (*shows_core_frame)(void);                 /* 1: the visible frame changes only at core presents */
    const PresentFrame *(*frame)(PresentRect *damage);  /* the current frame and its damage since the
                                                           last take (taken) */
    const PresentFrame *(*peek)(void);             /* the same frame, its damage kept (samples) */
    /* 1: show these pixels (argb NULL: hide), *changed 1 when they differ from the last ones the
     * profile reported; 0: the game's cursor */
    int (*cursor)(PresentCursor *out, int *changed);
    /* 1: the current frame as 8-bit indices with their 256-entry table (dumps, A-B8); 0: none */
    int (*indexed)(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768]);
    uint8_t (*input_frame)(void);                  /* HostEvent.frame of arrival (10.1): 0 Windows,
                                                      1 an N frame, 2 an A frame */
    /* ---- extension UX3 (the user's direction of 2026-10-16 about 10:21) ----
     * 1: the current frame keeps square pixels whatever the 4:3 option (present.c lays a 320x200 frame
     * out at 4:3 only when the option is on and this gives 0); NULL: never (the option applies).  Read
     * at every layout and at every tick (a change re-lays out like a new frame size); reads
     * presentation state only (P0).  The DOS profile: its Birth (pdos_seq.h pdos_seq_square_scene;
     * extension UX5: the DOS intro and title menu follow the option, as UX3 had them square). */
    int (*square_only)(void);
    /* ---- extension A43 (the user's request of 2026-10-17, docs/verify/BRIEF-extras.md) ----
     * 1: the current frame is the gameplay's (present.c lays every frame out at 4:3 while the "4:3 aspect ratio
     * for 320 x 200 DOS gameplay" item is on and this gives 1, the 320x200 frames by that item instead of the intro
     * item); NULL: never.  Read like square_only (every layout and tick; presentation state only, P0).  The DOS
     * profile: from the end of the setup to the run's end (pdos_seq.h PDOS_CS_PLAY); the Windows profile: NULL. */
    int (*in_play)(void);
} PresentProfile;

extern const PresentProfile present_profile_windows;   /* profile_win.c */
extern const PresentProfile pdos_profile;              /* present/dos/pdos_profile.c */

/* ---- registration and switching (8.2) ------------------------------------------------------------ */
/* The run's profiles (obs_init, before the core starts): the Windows profile, and the DOS profile
 * when available(); each reset and, when it has an event or probe callback, listening to the
 * observer (observe.h obs_listen).  The Windows profile is visible, no request pending.  0, or -1
 * when a listener cannot be added.  (Under CIV_OBSERVER 0 nothing calls it: only the Windows
 * profile exists.) */
int present_profiles_init(void);
/* Tests: profile slot `id` becomes p (NULL: unregistered; the Windows slot cannot be emptied),
 * reset, and not listening to the observer. */
void present_profile_register(int id, const PresentProfile *p);
const PresentProfile *present_profile(int id);         /* NULL when not registered */
const char *present_profile_name(int id);              /* "windows", "dos", "?" */
/* A request for profile p, applied at the next tick (replacing a pending one): 0; or -1 with the
 * reason when p is not registered (the DOS store's message, or "not in this build" under
 * CIV_OBSERVER 0).  Callers: --switch-every and the `profile` command (harness); from D3b2 the chord
 * and the system menu. */
int present_request_profile(int p, const char **reason);
/* The start profile (--graphics, the settings key), before the core runs: visible at once, the
 * whole client drawn when there is a view; 0, or -1 with the reason as present_request_profile. */
int present_start_profile(int p, const char **reason);
int present_profile_visible(void);
int present_profile_pending(void);                     /* the pending request, -1: none */
/* MODERN-03c: the style to come: the pending request's, else the visible profile, as PRESENT_PROFILE_MODERN when it
 * is the Windows profile with Modern on (or switched on with the request) */
int present_profile_to_come(void);
/* MODERN-52: the DOS profile's driver, VGA 0, EGA 1, the PC-98's 2 (each an instance of the DOS profile, all running
 * from the run's start; present/dosx/pdosx_api.h).  request: d shown from the next tick (whether the DOS profile is
 * visible or not; with it visible, the whole client is redrawn as at a switch): 0, or -1 when d is not in use;
 * to_come: the pending one, else the one shown; shown: the one shown (selected) now; ready: 1 when d is in use */
int present_request_dos_driver(int d);
int present_dos_driver_to_come(void);
int present_dos_driver_shown(void);
int present_dos_driver_ready(int d);
int present_visible_shows_core(void);                  /* the visible profile's shows_core_frame() */
/* The visible profile's input frame (its input_frame(), HostEvent.frame; draft A 10.1): the
 * arrival stage stamps every event with it (input.h). */
uint8_t present_input_frame(void);
/* The player's switch (the chord Ctrl+Shift+Backspace and the system menu's profile items; draft A
 * 10.2, 11): profile p, or PRESENT_PROFILE_TOGGLE for the other one than the profile to come (the
 * pending request's, else the visible one).
 *  0: requested (applied at the next tick), or a pending request withdrawn when p is the visible
 *     profile; the back end's settings hook then records the profile to come (the key `graphics`);
 *  1: p is already the profile to come, nothing changed;
 * -1: refused.  The run's first refusal shows one host_message: the DOS store's message
 *     (pdos_assets_message) and the hint to use "Locate DOS files..." (under CIV_OBSERVER 0: "The
 *     DOS graphics are not in this build."); later refusals in the run only beep (host_beep; RV1-8).
 *     Extension HM: the hint names the window menu's Graphics submenu; after
 *     present_set_dos_located(1) it says to restart civ64 instead.
 * present_reset starts a new run's cadence. */
#define PRESENT_PROFILE_TOGGLE (-1)
int present_player_profile(int p);
uint32_t present_player_refusals(void);                /* the player's refusals in this run */
/* Extension HM: located 1 when "Locate DOS files..." recorded the DOS files in this run (civ64); they are
 * taken at the next start.  Not cleared by present_reset (a fact of the process); 0 clears it (tests). */
void present_set_dos_located(int located);
/* The refusal's hint when the DOS files were not located in this run: hint (static, Windows-1252, starting
 * with a space), or NULL for the default, the window menu's "Graphics > Locate DOS files..." (the macOS back
 * end and the tests).  The Windows back end locates them in its Options dialog instead.  Not cleared by
 * present_reset. */
void present_set_locate_hint(const char *hint);

/* ---- extension BS3: the Birth synchronisation (BRIEF-bs.md D6, D7, D9; present/bs/pbs_view.h) ------
 * present_birth_sync(on): the setting, kept across runs (civ64: on; the harness: --birth-sync).  On,
 * after present_profiles_init (obs_init) and before the core starts, it opens the Windows Birth's store
 * (pbs_assets_open: CivData0..4.rsc through host_data_read) when the DOS profile is registered: 0, or -1
 * with the reason (no DOS profile: the Windows Birth plays natively; the store's message).  While a
 * Birth is synchronised (from the first view frame after the core's Birth start to the first tick after
 * the core's Birth end) the Windows profile's frame is the view's: shows_core_frame 0, shown by the
 * tick, the whole client drawn at the change in and out; g_win stays the RGB conversion of the virtual
 * screen at every core present (present_core_xrgb, D9).  present_birth_sync_active: 1 while a Birth is
 * being synchronised (started and not ended; D7 reads it through pdos_profile.c's bridge). */
int present_birth_sync(int on, const char **reason);
int present_birth_sync_active(void);

/* ---- the tick (7.2) ------------------------------------------------------------------------------ */
void present_tick(void);                               /* obs_tick, inside the observer's guard */
/* the throttle clock: PRESENT_TICK_VIRTUAL (period 16,667 us; present_reset) or PRESENT_TICK_HOST
 * with the host display's period (the Win32 back end); extension D6fS-a: PRESENT_TICK_EVERY (no throttle; the
 * period is kept for present_get_tick_clock only) */
void present_set_tick_clock(int clock, uint32_t period_us);
/* ---- extension SL (begin) ---- */
/* present_tick_at(now) without the throttle (step 6): the tick of the DOS slot screen's modal loop in the back
 * ends' host_choose_file (present/slots.h), inside the observer's guard */
void present_tick_flush(uint64_t now);
/* ---- extension SL (end) ---- */
void present_get_tick_clock(int *clock, uint32_t *period_us);
/* ---- MODERN-18 (docs/modern-performance.md): the presentation's budget ----
 * Under PRESENT_TICK_HOST the presentation drops frames rather than slow the core: after each tick's show the next
 * one waits at least the period and twice the show's cost (four times while the core had no time to spare: it did
 * not sleep that long since the last show).  present_show_due: 1 when this tick may show (always 1 under the other
 * clocks); a profile draws its next frame only then.  Modern's core frames are not composed inside the core's
 * present (present_core_frame mirrors them and keeps their damage): the tick composes them in passes of rows and
 * of the palette's pixels (pmod_pal_jobs), each slice within a few milliseconds, and shows the pass when it is done.
 * present_set_modern_defer(1) takes that path under the virtual clock too (the harness's --modern-defer 1; each
 * pass whole in one tick); present_flush_modern ends a pass and the deferred damage at once (the harness before
 * each provdump). */
int present_show_due(void);
void present_set_modern_defer(int on);
void present_flush_modern(void);
/* MODERN-23 (docs/modern-performance.md 11): the player first.  present_note_input: an event the filter stage passed
 * (input.c, every event): a key or a button (not a pointer's move) begins an interaction.  It lasts
 * PRESENT_INTERACT_US, and after that while the damage drawn since is pending or in a pass, up to
 * PRESENT_INTERACT_MAX_US after the last such event (present_interaction_rule: the time since it, UINT64_MAX none, and
 * whether such damage waits).  Meanwhile no animation step is due (pmod_anim_hold) and Modern's pass composes a slice of
 * at most PRESENT_INTERACT_SLICE_US at every tick, without the budget's gap while the core has time to spare, each
 * slice shown as it is composed (the response at once, filled in by the next slices); present_interacting: 1 while
 * it does (the last tick's).  Presentation only: what the core sees, its clocks and its input are unchanged. */
#define PRESENT_INTERACT_US 400000u
#define PRESENT_INTERACT_MAX_US 4000000u
#define PRESENT_INTERACT_SLICE_US 8000u
struct HostEvent;
void present_note_input(const struct HostEvent *e);
int present_interacting(void);
int present_interaction_rule(uint64_t since_us, int pending);
/* MODERN-23: the response first: a pass begun in an interaction while the press's response waits puts its jobs over
 * `r` (the damage) before the others, each group in its order (in place); the count of the first group when others
 * follow (the pass shows them by themselves before the rest), else 0 (none over r, or all) */
int present_jobs_response_first(PresentRect *jobs, int n, const PresentRect *r);
/* the reason of the host_show in progress (the back ends and the harness tell the shows apart) */
int present_show_reason(void);

/* The harness's records (profiles.log, 12.2; reset by present_reset).  on_switch: each switch at a
 * tick (from, to: PRESENT_PROFILE_*).  on_sample: at the first tick at or after every multiple k of
 * sample_every_us (0: none), called once per tick with the largest such k.  Both run inside the
 * tick: they may only read (the profiles' peek frames). */
typedef struct PresentHooks {
    void (*on_switch)(uint64_t t_us, int from, int to);
    void (*on_sample)(uint64_t k, uint64_t t_us);
    uint64_t sample_every_us;
} PresentHooks;
void present_set_hooks(const PresentHooks *h);         /* NULL: none */

/* ---- the Windows profile's frame (profile_win.c; present.c only) --------------------------------- */
/* S1's frame g_win: the RGB conversion of the virtual screen, 640x480 or the game screen's size */
PresentFrame *pwin_frame(void);
void pwin_reset(void);
/* the core present's rectangle *r converted into g_win (its damage grows); a new size makes a new
 * frame wholly converted, *r becoming the whole frame: then 1, else 0 */
int pwin_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r);
/* PERF-68 (main2): pwin_core of a palette step's present: the n rectangles parts hold every screen pixel drawn since
 * the last present (gdi_pal.c's dirty parts), and the other pixels of *r took only other colours.  When g_win holds the
 * whole screen in the last palette converted (profile_win.c g_win_pal), the parts are converted and of the rest only
 * the pixels whose entry changed colour (frame.h present_frame_from_palette_step: those into `changed`, NULL: not
 * kept), *stepped 1: g_win's pixels are pwin_core's; else pwin_core, *stepped 0.  pwin_core's return */
int pwin_core_step(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r,
                   const PresentRect *parts, int n, PresentRegion *changed, int *stepped);

#endif /* CIV_PRESENT_PROFILE_H */
