/*
 * pspeed.h - MODERN-23: the speed log (docs/modern-performance.md 11).  Off unless the back end opens it (civ64.exe:
 * the environment variable CIV64_SPEED_LOG names the file; Run-with-speed-log.cmd sets it).  Portable C (stdio).
 *
 * What it writes, plain text, one line each:
 *  - "S" once a second: the visible graphics, the client's size, the main thread's processor time and its time not
 *    waiting, the presentation ticks and the longest, the shows to the window (count, cost, longest) and the
 *    presentation's work by kind (the core's frames taken in, the classic picture scaled, Modern's composes, its
 *    animated terrain steps, its palette passes' job searches, its startup screens, its overlays), the inputs and
 *    their longest latency, the ticks longer than 16 ms (input waits behind a tick);
 *  - "L" for such a long tick (at most 10 a second): its time and its work by kind;
 *  - "IN" for each press (a key down, a mouse button down): the time from the press to the show of the first frame the
 *    game drew after taking it, in four parts: in Windows' queue (the message's time, about 16 ms resolution), in the
 *    back end's ring until the game's next poll, the game until it drew, the presentation until that frame was shown;
 *    and the time to its first pixels on the window (Modern shows its pass's slices as composed while the player acts);
 *  - "V" when the screen shown changes (Modern's startup screens by name, "game" otherwise): a skip's time;
 *  - "W" (MODERN-26) when the main thread waited outside a tick for more than 16 ms for a Modern compose's bands on
 *    the pool (input waited behind it, as behind an L line's tick);
 *  - "F" (MODERN-27) when Modern forgot every composed pixel, and its cause; "X" (MODERN-27, only with the verify mode,
 *    CIV64_MODERN_VERIFY) a pass's view compared with a compose without the memo and caches.
 * MODERN-44 (F12 of docs/modern-performance-audit-20261108.md: the measurement's blind spots), additive: every line
 * above keeps its fields, their order and meaning (os= the queue's time under a second, total= to the response's first
 * show); new fields only at the end of IN lines, and new lines:
 *  - IN: qd= the queue's time unclamped (os= drops a time of a second or more; for a key os= keeps its old reading, the
 *    time of the key's character message, about 0: qd= is the key's own), done= to the first show of the response
 *    while the map layer holds no incomplete picture (pspeed_map_held; = total without a hold), pause= the host's
 *    pauses in the press's time (host times leave them out), qorg= qcore= qshown= qfin= the origin, the response's
 *    core frame, its first show and the done show on the raw clock (QPC seconds: a driver's time.perf_counter); "?"
 *    unknown.  New
 *    outcomes: "lost" (no tracker slot), "dropped" (the back end's ring full), "open" (pending at the log's close);
 *  - "H" once a second after S: the host's pauses so far, the pool's synchronous runs (the caller's own calls and its
 *    waits for the pool's threads, which W leaves out), the processors the process may run on, and the longest time the
 *    main thread did not look at its input queue;
 *  - "PW" a synchronous pool run or join whose caller waited longer than 16 ms (at most 10 a second).
 * PERF-68 (the players' reports of high processor use in play, worst full screen on large displays), additive as
 * MODERN-44's: a new line, every line above as it was:
 *  - "P" once a second after S and H: polls = the game's input syncs (each asks the back end for its events:
 *    pspeed_polled, input.c), pumps = the back end's looks at its queue (pspeed_pump without a wait), sleeps = its
 *    waits (pspeed_waited's calls), shows = the shows with a client part, dmg = their client pixels (pspeed_damaged,
 *    present.c show: the pixels changed where the show knew them, else its rectangle's; PERF-68 step 1) and cpy =
 *    the pixels the back end copied to the window's surface for them (pspeed_copied; "?"
 *    while the back end never said: host_win32.c's blit copies the damage), both in millions of pixels; reads = the
 *    ticks' reads of the windowless scene (pspeed_wl_read, present.c wl_read: at most one a tick).
 * Timings only: no key, position, map or game data.  It only observes: nothing it does changes what is drawn, when, or
 * what the game sees (a run with it equals one without, apart from the file).
 *
 * PERF-68, the damage check (a test aid of its own file, pspeed_check_open: CIV64_VERIFY=<file> in the environment,
 * read by the presentation layer for every back end, present.c env_once; off otherwise, every hook then returns at
 * once): the presentation narrows what it converts, composes, scales and
 * copies to the damage, and a damage given too small leaves pixels of an older picture.  With the check on, each
 * stage's kept picture is compared with the same stage computed whole from its input as it is now (PSC_*, below), so
 * a pixel that a whole recomputation would give differently is counted where it first goes wrong.  It only observes
 * (its own buffers; nothing shown or kept changes), but it costs a whole recomputation at each show.  Its file:
 *  - "BAD t stage ndiff npx l t r b": a comparison that differs: the pixels that differ, those compared and the
 *    differing pixels' bounding rectangle in the stage's own pixels (at most 20 lines a second; all are counted);
 *  - "C t stage=checks/bad/badpx/skipped ..." once a second while comparisons run, the sums since the open: the
 *    comparisons, those that differed, their differing pixels, and the comparisons left out (a state the check does
 *    not model: a popup magnified, Modern's own composite, a layout hold).
 */
#ifndef CIV_PRESENT_PSPEED_H
#define CIV_PRESENT_PSPEED_H

#include <stdint.h>
#include <stdio.h>

enum {
    PSP_TICK,      /* a presentation tick, whole */
    PSP_CORE,      /* the core's frames taken in (present_core_frame) */
    PSP_SCALE,     /* the classic picture scaled into the view */
    PSP_COMPOSE,   /* Modern's composes (damage, palette jobs, the animated assets' steps) */
    PSP_ANIM,      /* Modern's animated terrain steps */
    PSP_JOBS,      /* Modern's palette passes: the job search */
    PSP_STARTUP,   /* Modern's startup screens (pmst_advance) */
    PSP_SHOW,      /* the shows to the window (the back end's copy) */
    PSP_OVERLAY,   /* Modern's overlays over its composes: the style overlays, the active unit's ring, the map layer */
    PSP_KINDS
};

enum { PSP_IN_KEY = 1, PSP_IN_CLICK = 2 };

extern int pspeed_on;                   /* 1 while the log is open: every hook returns at once otherwise */

/* starts the log on `f`, a file the back end opened for writing (the log owns it from now: pspeed_close closes it);
 * `about` the first line's text after "# "; 0, or -1 when f is NULL */
int pspeed_open(FILE *f, const char *about);
void pspeed_close(void);

/* work of a kind that began at t0 (host_now_us) and ends now */
void pspeed_add(int kind, uint64_t t0);
/* MODERN-26: the main thread, outside a tick, waited from t0 (host_now_us) until now for a Modern compose's bands on
 * the pool (present.c mpass_absorb): a "W" line when it was longer than 16 ms */
void pspeed_pool_wait(uint64_t t0);
/* MODERN-27: Modern forgot every composed pixel, for cause `why` (a constant string): an "F" line (at most 10 a
 * second) */
void pspeed_forget(const char *why);
/* MODERN-27: the verify mode (present.c, CIV64_MODERN_VERIFY): a pass's view compared over client rectangle l, t, r, b
 * with a compose without the memo and caches: ndiff of npx pixels differ, the first at fx, fy (an "X" line); stale:
 * the mirror changed since the pass began (its composes from an older frame); 2: the zoom layer's kept Modern pixels
 * copied by an overlay, compared with a put afresh (MODERN-41, pmap_layer.c); 3: the windowless canvas's compose at a
 * core frame (MODERN-41, the memo across the palette's steps; present.c verify_wl).  MODERN-55 (the list kept with
 * the callers; docs/modern-performance.md 21..27 describe each): 4 the windowless canvas against its definition
 * composed whole (MODERN-42, present.c); 5 and 6 the terrain step's marked pixels and its table (MODERN-43,
 * pmod_comp.c); 7 the cover order's under lists (MODERN-43, pmod_comp.c); 8 a scroll shift's or the windowless
 * canvas's rectangles under the layer (present.c); 9 the per-piece view against the whole one (MODERN-44, present.c
 * verify_whole); 10 the claims after a partial scan (MODERN-44: pmod_comp.c, pmsk.c); 12 the kept layer compared
 * afresh without a redraw (MODERN-44); 13 the layer's complete-generation publication (MODERN-44, pmap_layer.c);
 * 14 a local clip change of the layer (MODERN-45); 15 a pass's pixels outside the layer's cover (MODERN-45,
 * present.c verify_rect); 16 the whole windowless canvas outside the layer (MODERN-45); 17 a skipped client's check
 * (MODERN-45, verify_skip_client); 18 the 1:1 popup copied at the popup scale (MODERN-47/48, present.c).  A line with
 * stale 1 may differ (an older frame); a difference on any other line is a defect */
void pspeed_verify(uint64_t ndiff, uint64_t npx, int32_t l, int32_t t, int32_t r, int32_t b, int32_t fx, int32_t fy,
                   int stale);
/* the client pixels a Modern compose was asked for */
void pspeed_px(uint64_t n);
/* the host's time waiting for input or the clock (host_sleep_until_us) */
void pspeed_waited(uint64_t us);

/* the presentation's view of frames: a core frame with damage made generation `gen`; a show put every generation up
 * to `gen` on the window; a tick began (the inputs taken before it are now the game's) */
void pspeed_core_frame(uint32_t gen);
void pspeed_shown(uint32_t gen);
/* a part of every generation up to `gen` shown (Modern's pass slices in an interaction): the inputs' first pixels */
void pspeed_part(uint32_t gen);
void pspeed_tick_begin(uint32_t gen);

/* the screen a show put on the window, by name (a constant string: compared by address); a change writes a V line */
void pspeed_view(const char *name);

/* MODERN-28: the OS native menu's loop (host_win32.c), a step of it by name (a constant string): an "M" line (the
 * loop's start in the game, its popup's making, its first idle with the popup up, its end) */
void pspeed_menu(const char *what);

/* MODERN-45: the zoom layer's clip changed with its picture kept (pmap_layer.c clip_local): a "C" line with the clip's
 * rectangle counts before and after, the logical rectangle given back and the host rectangle drawn anew (l, t, r, b;
 * all 0: none); at most 10 a second */
void pspeed_clip(int no, int nn, const int32_t given[4], const int32_t drawn[4]);

/* MODERN-47 (the popup layer): a "POP" line at each change of its transform (factor, popups, 1:1 and magnified
 * rectangles) */
void pspeed_pop(int n, int npop, const int32_t src[4], const int32_t dst[4]);

/* a press handed to the game at t_post; it reached the back end at t_arr and was made at t_gen (host_now_us) */
void pspeed_input(int kind, uint64_t t_gen, uint64_t t_arr, uint64_t t_post);

/* ---- MODERN-44 (F12; F10, F1): the measurement's blind spots ---- */
#define PSP_AGE_UNKNOWN UINT64_MAX
/* pspeed_input with the press's queue delay unclamped, age_us (PSP_AGE_UNKNOWN: the message's time unusable; t_gen
 * keeps the os= rule: the message's time when under a second old, else t_arr), and the host's paused time when it
 * arrived (paused_arr, pspeed_host_clock's): the IN line's qd=, qorg= and pause= */
void pspeed_input_aged(int kind, uint64_t t_gen, uint64_t t_arr, uint64_t t_post, uint64_t age_us,
                       uint64_t paused_arr);
/* a press made at t_gen (host_now_us) that the back end dropped (its event ring full): an "IN t kind dropped" line */
void pspeed_input_dropped(int kind, uint64_t t_gen);
/* the host's clock facts: paused_us() its pauses so far (extension PAU1: the raw clock minus host_now_us), pauses()
 * their count (NULL: none).  The raw times (IN qorg ... qfin, H paused) are host_now_us plus the paused time */
void pspeed_host_clock(uint64_t (*paused_us)(void), uint32_t (*pauses)(void));
/* F1 (the map layer, pmap_layer.c): held 1 while what the layer puts keeps the last complete map picture (its new
 * source generation is not complete yet), 0 when it is complete; until the next call.  A response first shown while
 * held is complete (IN done=) at the first show while not held; 10 s without one: done=? */
void pspeed_map_held(int held);
/* F10 (host_par.inc, the main thread): a synchronous pool run of n calls with w of the pool's threads woken (0: the
 * calls ran on the caller alone), the caller's own calls taking take_us and its waits (for a start's calls, the last
 * run's threads, then the pool's calls) wait_us; w -1: a join of a start's calls (host_par_wait).  cpus: the
 * processors the process may run on.  Summed in the H line; a wait over 16 ms also a PW line */
void pspeed_par(uint64_t take_us, uint64_t wait_us, int n, int w, int cpus);
/* the main thread looks at its input queue at `now` (host_now_us; the back end's pump); waited 1: it waited on the
 * queue until now (input would have ended the wait: not counted).  The H line's pgap= */
void pspeed_pump(uint64_t now, int waited);

/* once a second at most (cheap otherwise): the "S" line; thread_cpu_us the main thread's processor time so far */
void pspeed_poll(uint64_t now, uint64_t thread_cpu_us, int32_t cw, int32_t ch);

/* ---- PERF-68: the P line's counters ---- */
/* the game's input sync (present_input_release, once at each): it has asked the back end for its events */
void pspeed_polled(void);
/* a show with a client part of px pixels (present.c show: the pixels changed where the show knew them) */
void pspeed_damaged(uint64_t px);
/* the pixels the back end copied to the window's surface for a show (its stale part: more than the show's damage on
 * a ring of surfaces) */
void pspeed_copied(uint64_t px);
/* a read of the windowless scene (present.c wl_read: a tick's, a core present's, an option's) */
void pspeed_wl_read(void);

/* ---- PERF-68: the damage check (above) ----
 * The stages, each compared in its own pixels:
 *  PSC_WIN     the Windows frame (g_win) against the virtual screen converted whole through the system palette, but
 *              for the pixels the map layer's patch and the city names own (pmap_smrect_owns); at each core frame;
 *  PSC_DOS_A   the DOS A composition against the core frame and every A element composed whole, outside the held
 *              rectangles and what a surface resized in place has left, which both keep older pixels by intent
 *              (pdos_compose.c g_hold, g_vac); at a frame taken with damage, and twice a second otherwise;
 *  PSC_DOS_N   the DOS N frame against the shown page and every N element composed whole; as PSC_DOS_A;
 *  PSC_CANVAS  the windowless canvas against its definition composed whole (wl.c pwl_check); at each show;
 *  PSC_SCALE   the drawing (the scaler's target) against the visible frame scaled whole, outside the map layer's
 *              rectangles (pmap_layer_covers: the layer's own pixels lie over it there); at each show;
 *  PSC_VIEW    the window's picture (the back end's buffer) against the drawing, through the chosen filters (the
 *              smoothing filter, "CRT scanlines") applied whole; at each show;
 *  PSC_SURF    the surface the window shows against the window's picture (the macOS back end's ring); at each show. */
enum { PSC_WIN, PSC_DOS_A, PSC_DOS_N, PSC_CANVAS, PSC_SCALE, PSC_VIEW, PSC_SURF, PSC_STAGES };

extern int pspeed_check_on;             /* 1 while the check's file is open */

/* starts the check on `f`, a file opened for writing (present.c env_once; the check owns it from now); `about` the
 * first line's text after "# "; 0, or -1 when f is NULL */
int pspeed_check_open(FILE *f, const char *about);
void pspeed_check_close(void);
/* a comparison of a stage: ndiff of npx pixels differ, inside l, t, r, b (the stage's pixels; ndiff 0: unused) */
void pspeed_check(int stage, uint64_t ndiff, uint64_t npx, int32_t l, int32_t t, int32_t r, int32_t b);
/* a comparison of a stage left out (a state it does not model) */
void pspeed_check_skip(int stage);
/* 1 when the stage's last comparison (or skip) is at least us microseconds old (or it has had none) */
int pspeed_check_due(int stage, uint64_t us);

#endif
