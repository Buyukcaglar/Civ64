/*
 * pspeed.c - MODERN-23: the speed log (pspeed.h; docs/modern-performance.md 11).  Portable C (stdio).
 *
 * The inputs' latency: each press handed to the game (pspeed_input, the back end's poll) waits for the next
 * presentation tick (pspeed_tick_begin): a sync point first presents what the game drew before it could read the
 * input, then ticks, then returns to the game (w16 queue.c, clock.c), so the generation at that tick is the last one
 * drawn without it.  The first core frame with damage after it (pspeed_core_frame) is the game's response, and the
 * first show that puts that generation on the window (pspeed_shown) ends the input's latency.  A press without a
 * drawn and shown response within PSP_IN_GIVEUP_US (10 s) is written as such: "none" when the game drew nothing,
 * "unshown" when it drew but its frame was not shown in time.
 *
 * MODERN-44 (F12, docs/modern-performance-audit-20261108.md): additive.  The back end gives each press its queue delay
 * unclamped and the host's paused time at its arrival (pspeed_input_aged): qd= and the origin on the raw clock (qorg=,
 * the host clock plus the paused spans: QPC on Win32).  A response first shown while the map layer holds an incomplete
 * picture (pspeed_map_held) is written at the first show without the hold (done=), or at the give-up with done=?.  A
 * press never goes unwritten: "lost" without a tracker slot, "dropped" by the back end, "open" at the log's close.
 * The pool's synchronous runs (pspeed_par) and the main thread's input-queue gaps (pspeed_pump) are summed in the H
 * line each second.
 */
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "pmod.h"
#include "profile.h"
#include "pspeed.h"

#define PSP_IN_MAX 64
#define PSP_IN_GIVEUP_US 10000000u
#define PSP_LONG_US 16000u               /* a tick longer than a display period: input waited behind it (L lines) */
#define PSP_LONG_LINES 10u               /* at most this many L lines a second (all are counted) */

int pspeed_on;

static FILE *g_f;
static uint64_t g_t0;                    /* host time at the open */
static uint64_t g_sec_at;                /* the current second's start */
static uint64_t g_cpu_at;                /* the main thread's processor time at it */
static uint64_t g_acc[PSP_KINDS];
static uint32_t g_cnt[PSP_KINDS];
static uint64_t g_max[PSP_KINDS];
static uint64_t g_waited;
static uint32_t g_in_n;                  /* inputs ended this second */
static uint64_t g_in_max;
static uint32_t g_gen;                   /* the newest core generation seen */
static uint64_t g_show_at;               /* the last show's start */
static uint64_t g_gap_max;               /* the longest time from a show to the next this second */
static uint64_t g_px;                    /* the client pixels Modern's composes were asked for this second */
static uint64_t g_tick_acc0[PSP_KINDS];  /* the kinds' sums when the tick in progress began */
static uint32_t g_long_n;                /* the ticks over PSP_LONG_US this second */
static uint32_t g_wlong_n;               /* MODERN-26: the waits for the pool over PSP_LONG_US this second */

typedef struct PspIn {
    uint8_t used;
    uint8_t kind;
    uint8_t armed;                       /* a tick began after its post */
    uint32_t gen0;                       /* the generation at that tick */
    uint32_t resp;                       /* its response's generation (0: none yet) */
    uint64_t t_gen, t_arr, t_post, t_core;
    uint64_t t_part;                     /* its first pixels shown (a pass's slices in an interaction), 0 none */
    /* MODERN-44 (F12) */
    uint8_t shown;                       /* its response's first show (t_show) seen */
    uint64_t t_show;
    uint64_t age;                        /* its queue delay unclamped (PSP_AGE_UNKNOWN) */
    uint64_t p_arr;                      /* the host's paused time at its arrival */
    uint64_t r_org, r_core, r_show;      /* raw clock: its origin (0: unknown), its response's core frame, first show */
} PspIn;
static PspIn g_in[PSP_IN_MAX];

/* ---- MODERN-44 (F12; F10, F1): the H and PW lines, the held map, the raw clock ---- */
static uint64_t (*g_paused_fn)(void);    /* the host's paused time so far (pspeed_host_clock), NULL none */
static uint32_t (*g_pauses_fn)(void);
static int g_map_held;                   /* pspeed_map_held */
static uint32_t g_par_runs;              /* this second: the pool's synchronous runs with threads woken */
static uint32_t g_par_solo;              /* runs on the caller alone */
static uint32_t g_par_joins;             /* joins of a start's calls (host_par_wait) */
static uint64_t g_par_take;              /* the caller's own calls (us) */
static uint64_t g_par_wait;              /* the caller's waits in runs (us) */
static uint64_t g_par_join;              /* its waits in joins (us) */
static uint64_t g_par_wmax;              /* the longest wait (us) */
static int g_par_wk;                     /* the most threads woken for a run */
static int g_par_cpus;                   /* the processors the process may run on (the last run's) */
static uint32_t g_pw_n;                  /* the PW lines' waits this second */
static uint64_t g_pump_at;               /* the main thread's last look at its input queue (or a wait's end) */
static uint64_t g_pgap_max;              /* the longest time between two looks this second, waits left out */

/* ---- PERF-68: the P line's counters (this second's) ---- */
static uint32_t g_polls;                 /* the game's input syncs (pspeed_polled) */
static uint32_t g_pumps;                 /* the back end's looks at its queue (pspeed_pump without a wait) */
static uint32_t g_sleeps;                /* its waits (pspeed_waited) */
static uint32_t g_dmg_n;                 /* the shows with a client part (pspeed_damaged) */
static uint64_t g_dmg_px;                /* their client pixels */
static uint64_t g_cpy_px;                /* the pixels the back end copied for them (pspeed_copied) */
static int g_cpy_said;                   /* a back end has said (else cpy=?) */
static uint32_t g_wl_reads;              /* the reads of the windowless scene (pspeed_wl_read) */

static double ms(uint64_t us)
{
    return (double)us / 1000.0;
}

static uint64_t paused_now(void)
{
    return g_paused_fn != NULL ? g_paused_fn() : 0u;
}

/* a raw clock time in seconds, or "?" (0: unknown) */
static const char *qs(char *b, size_t n, uint64_t raw)
{
    if (raw == 0u) {
        return "?";
    }
    (void)snprintf(b, n, "%.6f", (double)raw / 1e6);
    return b;
}

/* a time in ms, or "?" */
static const char *msq(char *b, size_t n, uint64_t us, int known)
{
    if (!known) {
        return "?";
    }
    (void)snprintf(b, n, "%.1f", ms(us));
    return b;
}

int pspeed_open(FILE *f, const char *about)
{
    pspeed_close();
    if (f == NULL) {
        return -1;
    }
    g_f = f;
    memset(g_acc, 0, sizeof g_acc);
    memset(g_cnt, 0, sizeof g_cnt);
    memset(g_max, 0, sizeof g_max);
    memset(g_in, 0, sizeof g_in);
    g_waited = 0u;
    g_in_n = 0u;
    g_in_max = 0u;
    g_t0 = host_now_us();
    g_sec_at = 0u;
    g_map_held = 0;                         /* MODERN-44 */
    g_par_runs = g_par_solo = g_par_joins = g_pw_n = 0u;
    g_par_take = g_par_wait = g_par_join = g_par_wmax = 0u;
    g_par_wk = g_par_cpus = 0;
    g_pump_at = g_pgap_max = 0u;
    g_polls = g_pumps = g_sleeps = g_dmg_n = g_wl_reads = 0u;   /* PERF-68 */
    g_dmg_px = g_cpy_px = 0u;
    g_cpy_said = 0;
    fprintf(g_f, "# %s\n", about != NULL ? about : "civ64 speed log");
    fprintf(g_f, "# t = 0 at %.6f s on the host clock\n", (double)g_t0 / 1e6);
    fprintf(g_f, "# S: t (s since the start), graphics, client size, main thread processor %% and not-waiting %%,"
                 " ticks (count, longest ms), shows (count, ms, longest ms), gap (the longest ms from a show to the"
                 " next), then ms (count) of: core frames, scale, compose (and cpx: the millions of client pixels its"
                 " composes were asked for), anim (Modern's terrain steps), jobs (palette"
                 " passes), startup (Modern's startup screens), overlay (Modern's style overlays, ring and map layer);"
                 " in = presses ended, in_max = the longest press-to-show ms, long = the ticks over 16 ms\n");
    fprintf(g_f, "# IN: t, key or click, total ms from the press to the show of the first frame the game drew after"
                 " taking it (complete) = os (Windows' queue, 16 ms resolution) + poll (until the game's next poll) +"
                 " game (until it drew) + present (until shown); first = ms to its first pixels on the window (Modern's"
                 " pass shows its slices as they are composed while the player acts); 'none' when nothing was drawn"
                 " within 10 s, 'unshown' when it was drawn but not shown within 10 s\n");
    fprintf(g_f, "# V: t, the screen shown from then (Modern's startup screens by name; 'game' otherwise)\n");
    fprintf(g_f, "# L: t, a presentation tick longer than 16 ms (input waited behind it): its ms, then its ms of"
                 " scale, compose, anim, jobs, startup, overlay, show and the rest; at most 10 a second (S long= counts"
                 " all)\n");
    fprintf(g_f, "# W: t, the main thread outside a tick waiting longer than 16 ms for a Modern compose's bands on the"
                 " pool to end (a core frame, probe or event needing what they compose): its ms; at most 10 a"
                 " second\n");
    fprintf(g_f, "# F: t, Modern forgot every composed pixel (the next composes compose everything they cover): the"
                 " cause (MODERN-27); at most 10 a second\n");
    fprintf(g_f, "# X (the verify mode only, CIV64_MODERN_VERIFY): t, the pixels of a pass's view that differ from a"
                 " compose without the memo, the pixels compared, their client rectangle l t r b, the first that"
                 " differs x y (-1: none), stale (1: the mirror changed since the pass began)\n");
    fprintf(g_f, "# IN, MODERN-44 (added at the end): qd = ms in Windows' queue unclamped (os stops at 1 s), done = ms"
                 " to the first show while the map layer holds no incomplete picture (= total without a hold; ? none"
                 " within 10 s), pause = ms of host pauses in it (host times leave them out), qorg qcore qshown qfin ="
                 " the origin, the response's core frame, its first show and the done show on the raw clock (QPC s);"
                 " ? unknown; outcomes also 'lost' (no tracker slot), 'dropped' (the back end's ring full), 'open'"
                 " (pending at the log's close)\n");
    fprintf(g_f, "# H (MODERN-44, after each S): t, paused = ms of host pauses so far, pauses (count), runs = the"
                 " pool's synchronous runs with threads woken, solo = runs on the caller alone, take = ms of the"
                 " caller's own calls, wait = ms it waited for the pool's threads, joins/join = waits for a start's"
                 " calls (count/ms),"
                 " wmax = the longest wait ms, wk = the most threads woken, cpus = processors the process may run on,"
                 " pgap = the longest ms the main thread did not look at its input queue (its waits left out)\n");
    fprintf(g_f, "# PW (MODERN-44): t, a synchronous pool run or join whose caller waited longer than 16 ms: its wait"
                 " ms, take = the caller's own calls ms, n = calls, w = threads woken, of = run or join; at most 10 a"
                 " second\n");
    fprintf(g_f, "# C (MODERN-45): t, the zoom layer's clip changed with its picture kept (a window over the map came,"
                 " went or moved): rects = the clip's rectangles before > after, given = the logical rectangle given"
                 " back to the frame under it, drawn = the host rectangle the layer draws anew (l,t,r,b; 0,0,0,0:"
                 " none); a change it cannot keep is an F line 'zoom layer clip'; at most 10 a second\n");
    fprintf(g_f, "# P (PERF-68, after each H): t, polls = the game's input syncs (each asks the back end for its"
                 " events), pumps = the back end's looks at its queue, sleeps = its waits, shows = the shows with a"
                 " client part, dmg = their client pixels and cpy = the pixels the back end copied to the window's"
                 " surface for them, in millions (? while the back end never said), reads = the reads of the"
                 " windowless scene\n");
    fflush(g_f);
    pspeed_on = 1;
    return 0;
}

/* MODERN-27: the F lines (whole forgets) and the X lines (the verify mode's comparisons) */
static uint32_t g_flong_n;
static uint64_t g_fsec;

void pspeed_forget(const char *why)
{
    uint64_t now;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    if ((now - g_t0) / 1000000u != g_fsec) {
        g_fsec = (now - g_t0) / 1000000u;
        g_flong_n = 0u;
    }
    if (++g_flong_n <= PSP_LONG_LINES) {
        fprintf(g_f, "F %.3f %s\n", (double)(now - g_t0) / 1e6, why != NULL ? why : "?");
        fflush(g_f);
    }
}

void pspeed_clip(int no, int nn, const int32_t given[4], const int32_t drawn[4])
{
    static uint64_t sec = UINT64_MAX;
    static unsigned n;
    uint64_t now;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    if ((now - g_t0) / 1000000u != sec) {
        sec = (now - g_t0) / 1000000u;
        n = 0u;
    }
    if (++n <= PSP_LONG_LINES) {
        fprintf(g_f, "C %.3f rects=%d>%d given=%ld,%ld,%ld,%ld drawn=%ld,%ld,%ld,%ld\n", (double)(now - g_t0) / 1e6, no,
                nn, (long)given[0], (long)given[1], (long)given[2], (long)given[3], (long)drawn[0], (long)drawn[1],
                (long)drawn[2], (long)drawn[3]);
        fflush(g_f);
    }
}

/* MODERN-47 (the popup layer, ppop.h): a "POP" line at each change of the transform: the factor in effect (1: off),
 * the popups counted, the 1:1 rectangle and its magnified place (l, t, r, b) */
void pspeed_pop(int n, int npop, const int32_t src[4], const int32_t dst[4])
{
    if (!pspeed_on) {
        return;
    }
    fprintf(g_f, "POP %.3f n=%d pops=%d src=%ld,%ld,%ld,%ld dst=%ld,%ld,%ld,%ld\n", (double)(host_now_us() - g_t0) / 1e6, n,
            npop, (long)src[0], (long)src[1], (long)src[2], (long)src[3], (long)dst[0], (long)dst[1], (long)dst[2],
            (long)dst[3]);
    fflush(g_f);
}

void pspeed_verify(uint64_t ndiff, uint64_t npx, int32_t l, int32_t t, int32_t r, int32_t b, int32_t fx, int32_t fy,
                   int stale)
{
    uint64_t now;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    fprintf(g_f, "X %.3f %llu %llu %d %d %d %d %d %d %d\n", (double)(now - g_t0) / 1e6, (unsigned long long)ndiff,
            (unsigned long long)npx, (int)l, (int)t, (int)r, (int)b, (int)fx, (int)fy, stale >= 2 ? stale : stale != 0);
    fflush(g_f);
}

static void in_end(PspIn *p, uint64_t now, int how);

void pspeed_close(void)
{
    if (pspeed_on && g_f != NULL) {
        uint64_t now = host_now_us();
        int i;
        for (i = 0; i < PSP_IN_MAX; i++) {
            if (g_in[i].used) {
                in_end(&g_in[i], now, 2);       /* MODERN-44: pending at the close: "open" */
            }
        }
    }
    pspeed_on = 0;
    if (g_f != NULL) {
        fclose(g_f);
        g_f = NULL;
    }
}

void pspeed_add(int kind, uint64_t t0)
{
    uint64_t d;
    uint64_t now;
    if (!pspeed_on || kind < 0 || kind >= PSP_KINDS) {
        return;
    }
    now = host_now_us();
    d = now > t0 ? now - t0 : 0u;
    g_acc[kind] += d;
    g_cnt[kind]++;
    if (d > g_max[kind]) {
        g_max[kind] = d;
    }
    if (kind == PSP_TICK && d > PSP_LONG_US) {
        g_long_n++;
        if (g_long_n <= PSP_LONG_LINES) {
            /* the tick's own work by kind: the sums' growth since it began (a second's reset inside it: the sum) */
            double k[PSP_KINDS];
            double rest = ms(d);
            int i;
            for (i = 0; i < PSP_KINDS; i++) {
                k[i] = ms(g_acc[i] >= g_tick_acc0[i] ? g_acc[i] - g_tick_acc0[i] : g_acc[i]);
                if (i != PSP_TICK && i != PSP_CORE) {
                    rest -= k[i];
                }
            }
            fprintf(g_f, "L %.3f %.1f scale=%.1f compose=%.1f anim=%.1f jobs=%.1f startup=%.1f overlay=%.1f show=%.1f"
                         " rest=%.1f\n",
                    (double)(now - g_t0) / 1e6, ms(d), k[PSP_SCALE], k[PSP_COMPOSE], k[PSP_ANIM], k[PSP_JOBS],
                    k[PSP_STARTUP], k[PSP_OVERLAY], k[PSP_SHOW], rest > 0.0 ? rest : 0.0);
            fflush(g_f);
        }
    }
    if (kind == PSP_SHOW) {
        if (g_show_at != 0u && t0 > g_show_at && t0 - g_show_at > g_gap_max) {
            g_gap_max = t0 - g_show_at;
        }
        g_show_at = t0;
    }
}

void pspeed_pool_wait(uint64_t t0)
{
    uint64_t now;
    uint64_t d;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    d = now > t0 ? now - t0 : 0u;
    if (d > PSP_LONG_US) {
        g_wlong_n++;
        if (g_wlong_n <= PSP_LONG_LINES) {
            fprintf(g_f, "W %.3f %.1f\n", (double)(now - g_t0) / 1e6, ms(d));
            fflush(g_f);
        }
    }
}

void pspeed_px(uint64_t n)
{
    if (pspeed_on) {
        g_px += n;
    }
}

void pspeed_waited(uint64_t us)
{
    if (pspeed_on) {
        g_waited += us;
        g_sleeps++;                             /* PERF-68: the P line's sleeps= */
    }
}

/* ---- PERF-68: the P line's counters ---- */
void pspeed_polled(void)
{
    if (pspeed_on) {
        g_polls++;
    }
}

void pspeed_damaged(uint64_t px)
{
    if (pspeed_on) {
        g_dmg_n++;
        g_dmg_px += px;
    }
}

void pspeed_copied(uint64_t px)
{
    if (pspeed_on) {
        g_cpy_px += px;
        g_cpy_said = 1;
    }
}

void pspeed_wl_read(void)
{
    if (pspeed_on) {
        g_wl_reads++;
    }
}

void pspeed_input(int kind, uint64_t t_gen, uint64_t t_arr, uint64_t t_post)
{
    pspeed_input_aged(kind, t_gen, t_arr, t_post, t_arr >= t_gen ? t_arr - t_gen : 0u, paused_now());
}

static const char *kind_name(int kind)
{
    return kind == PSP_IN_KEY ? "key" : "click";
}

void pspeed_input_aged(int kind, uint64_t t_gen, uint64_t t_arr, uint64_t t_post, uint64_t age_us,
                       uint64_t paused_arr)
{
    int i;
    char b[24];
    if (!pspeed_on) {
        return;
    }
    for (i = 0; i < PSP_IN_MAX; i++) {
        if (!g_in[i].used) {
            PspIn *p = &g_in[i];
            memset(p, 0, sizeof *p);
            p->used = 1u;
            p->kind = (uint8_t)kind;
            p->t_gen = t_gen <= t_arr ? t_gen : t_arr;
            p->t_arr = t_arr <= t_post ? t_arr : t_post;
            p->t_post = t_post;
            /* MODERN-44 (F12): the origin on the raw clock: the arrival's raw time (host time plus the paused time
             * then) less the queue delay */
            p->age = age_us;
            p->p_arr = paused_arr;
            p->r_org = age_us != PSP_AGE_UNKNOWN && p->t_arr + paused_arr > age_us ? p->t_arr + paused_arr - age_us
                                                                                   : 0u;
            /* PERF-68 (outside item 2): armed at once, on the core's frame of the moment (g_gen), not at the next
             * tick's start: a tick within present.c's PRESENT_POLL_GAP_US of the last does not start, and the core's
             * answer drawn before the next one that does was taken for the frame before it (its game= and present=
             * then held the next frame's time).  The same as before when a tick starts at every poll */
            p->armed = 1u;
            p->gen0 = g_gen;
            return;
        }
    }
    /* MODERN-44 (F12): no tracker slot: written, not lost silently */
    fprintf(g_f, "IN %.3f %s lost qd=%s\n", (double)(t_gen - g_t0) / 1e6, kind_name(kind),
            msq(b, sizeof b, age_us, age_us != PSP_AGE_UNKNOWN));
    fflush(g_f);
}

void pspeed_input_dropped(int kind, uint64_t t_gen)
{
    if (!pspeed_on) {
        return;
    }
    fprintf(g_f, "IN %.3f %s dropped\n", (double)(t_gen - g_t0) / 1e6, kind_name(kind));
    fflush(g_f);
}

void pspeed_host_clock(uint64_t (*paused_us)(void), uint32_t (*pauses)(void))
{
    g_paused_fn = paused_us;
    g_pauses_fn = pauses;
}

void pspeed_map_held(int held)
{
    if (pspeed_on) {
        g_map_held = held != 0;
    }
}

void pspeed_par(uint64_t take_us, uint64_t wait_us, int n, int w, int cpus)
{
    if (!pspeed_on) {
        return;
    }
    if (w < 0) {
        g_par_joins++;
        g_par_join += wait_us;
    } else {
        if (w == 0) {
            g_par_solo++;
        } else {
            g_par_runs++;
        }
        g_par_take += take_us;
        g_par_wait += wait_us;
        g_par_wk = w > g_par_wk ? w : g_par_wk;
    }
    g_par_wmax = wait_us > g_par_wmax ? wait_us : g_par_wmax;
    g_par_cpus = cpus > 0 ? cpus : g_par_cpus;
    if (wait_us > PSP_LONG_US && ++g_pw_n <= PSP_LONG_LINES) {
        fprintf(g_f, "PW %.3f %.1f take=%.1f n=%d w=%d of=%s\n", (double)(host_now_us() - g_t0) / 1e6, ms(wait_us),
                ms(take_us), n, w > 0 ? w : 0, w < 0 ? "join" : "run");
        fflush(g_f);
    }
}

void pspeed_pump(uint64_t now, int waited)
{
    if (!pspeed_on) {
        return;
    }
    if (!waited && g_pump_at != 0u && now > g_pump_at && now - g_pump_at > g_pgap_max) {
        g_pgap_max = now - g_pump_at;
    }
    if (!waited) {
        g_pumps++;                              /* PERF-68: the P line's pumps= */
    }
    g_pump_at = now;
}

void pspeed_tick_begin(uint32_t gen)
{
    int i;
    if (!pspeed_on) {
        return;
    }
    for (i = 0; i < PSP_IN_MAX; i++) {
        if (g_in[i].used && !g_in[i].armed) {
            g_in[i].armed = 1u;
            g_in[i].gen0 = gen;
        }
    }
    memcpy(g_tick_acc0, g_acc, sizeof g_acc);  /* the long tick's breakdown (pspeed_add) */
}

void pspeed_core_frame(uint32_t gen)
{
    int i;
    uint64_t now;
    if (!pspeed_on) {
        return;
    }
    g_gen = gen;
    now = host_now_us();
    for (i = 0; i < PSP_IN_MAX; i++) {
        if (g_in[i].used && g_in[i].armed && g_in[i].resp == 0u && gen != g_in[i].gen0) {
            g_in[i].resp = gen;
            g_in[i].t_core = now;
            g_in[i].r_core = now + paused_now();   /* MODERN-44: the raw clock */
        }
    }
}

/* the press's IN line: how 1 at its response's complete show (now), 0 at the give-up, 2 at the log's close
 * (MODERN-44: a response shown but not complete then: done=?; never shown at the close: "open") */
static void in_end(PspIn *p, uint64_t now, int how)
{
    char b1[24], b2[24], b3[24], b4[24], b5[24], b6[24];
    double t = (double)(p->t_gen - g_t0) / 1e6;
    const char *kd = kind_name(p->kind);
    int aged = p->age != PSP_AGE_UNKNOWN;
    uint64_t pz = paused_now();
    pz = pz > p->p_arr ? pz - p->p_arr : 0u;    /* MODERN-44: the host's pauses since its arrival */
    if (p->shown) {
        double total = ms(p->t_show - p->t_gen);
        fprintf(g_f, "IN %.3f %s total=%.1f first=%.1f os=%.1f poll=%.1f game=%.1f present=%.1f qd=%s done=%s"
                     " pause=%.1f qorg=%s qcore=%s qshown=%s qfin=%s\n",
                t, kd, total, p->t_part != 0u ? ms(p->t_part - p->t_gen) : total, ms(p->t_arr - p->t_gen),
                ms(p->t_post - p->t_arr), ms(p->t_core - p->t_post), ms(p->t_show - p->t_core),
                msq(b1, sizeof b1, p->age, aged), msq(b2, sizeof b2, now - p->t_gen, how == 1), ms(pz),
                qs(b3, sizeof b3, p->r_org), qs(b4, sizeof b4, p->r_core), qs(b5, sizeof b5, p->r_show),
                how == 1 ? qs(b6, sizeof b6, now + paused_now()) : "?");
        g_in_n++;
        if (p->t_show - p->t_gen > g_in_max) {
            g_in_max = p->t_show - p->t_gen;
        }
    } else if (how == 2) {
        fprintf(g_f, "IN %.3f %s open qd=%s qorg=%s\n", t, kd, msq(b1, sizeof b1, p->age, aged),
                qs(b3, sizeof b3, p->r_org));
    } else if (p->resp != 0u) {
        fprintf(g_f, "IN %.3f %s unshown game=%.1f qd=%s pause=%.1f qorg=%s qcore=%s\n", t, kd,
                ms(p->t_core - p->t_post), msq(b1, sizeof b1, p->age, aged), ms(pz), qs(b3, sizeof b3, p->r_org),
                qs(b4, sizeof b4, p->r_core));
    } else {
        fprintf(g_f, "IN %.3f %s none qd=%s pause=%.1f qorg=%s\n", t, kd, msq(b1, sizeof b1, p->age, aged), ms(pz),
                qs(b3, sizeof b3, p->r_org));
    }
    fflush(g_f);
    p->used = 0u;
}

void pspeed_shown(uint32_t gen)
{
    int i;
    uint64_t now;
    uint64_t raw = 0u;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    for (i = 0; i < PSP_IN_MAX; i++) {
        /* generations count up (wrap after 2^32 frames: compared as a distance) */
        if (g_in[i].used && g_in[i].resp != 0u && (int32_t)(gen - g_in[i].resp) >= 0) {
            if (!g_in[i].shown) {
                if (raw == 0u) {
                    raw = now + paused_now();
                }
                g_in[i].shown = 1u;
                g_in[i].t_show = now;
                g_in[i].r_show = raw;
            }
            if (!g_map_held) {
                in_end(&g_in[i], now, 1);       /* MODERN-44: complete (F1: not while the layer holds) */
            }
        }
    }
}

void pspeed_view(const char *name)
{
    static const char *last;
    if (!pspeed_on || name == last || name == NULL) {
        return;
    }
    last = name;
    fprintf(g_f, "V %.3f %s\n", (double)(host_now_us() - g_t0) / 1e6, name);
    fflush(g_f);
}

void pspeed_menu(const char *what)
{
    if (!pspeed_on || what == NULL) {
        return;
    }
    fprintf(g_f, "M %.3f %s\n", (double)(host_now_us() - g_t0) / 1e6, what);
    fflush(g_f);
}

void pspeed_part(uint32_t gen)
{
    int i;
    uint64_t now;
    if (!pspeed_on) {
        return;
    }
    now = host_now_us();
    for (i = 0; i < PSP_IN_MAX; i++) {
        if (g_in[i].used && g_in[i].resp != 0u && g_in[i].t_part == 0u && (int32_t)(gen - g_in[i].resp) >= 0) {
            g_in[i].t_part = now;
        }
    }
}

static const char *graphics_name(void)
{
    int v = present_profile_visible();
    return v == PRESENT_PROFILE_WINDOWS && present_modern_active() ? "modern" : present_profile_name(v);
}

void pspeed_poll(uint64_t now, uint64_t thread_cpu_us, int32_t cw, int32_t ch)
{
    uint64_t wall;
    int i;
    if (!pspeed_on) {
        return;
    }
    if (g_sec_at == 0u) {
        g_sec_at = now;
        g_cpu_at = thread_cpu_us;
        return;
    }
    if (now < g_sec_at + 1000000u) {
        return;
    }
    for (i = 0; i < PSP_IN_MAX; i++) {
        if (g_in[i].used && now - g_in[i].t_post > PSP_IN_GIVEUP_US) {
            in_end(&g_in[i], now, 0);
        }
    }
    wall = now - g_sec_at;
    fprintf(g_f,
            "S %.1f %s %dx%d cpu=%.0f%% busy=%.0f%% ticks=%u/%.1f shows=%u/%.1f/%.1f gap=%.1f core=%.1f(%u)"
            " scale=%.1f(%u) compose=%.1f(%u) cpx=%.2f anim=%.1f(%u) jobs=%.1f(%u) startup=%.1f(%u)"
            " overlay=%.1f(%u) in=%u in_max=%.1f long=%u\n",
            (double)(now - g_t0) / 1e6, graphics_name(), (int)cw, (int)ch,
            100.0 * (double)(thread_cpu_us - g_cpu_at) / (double)wall,
            100.0 * (double)(wall > g_waited ? wall - g_waited : 0u) / (double)wall, g_cnt[PSP_TICK],
            ms(g_max[PSP_TICK]), g_cnt[PSP_SHOW], ms(g_acc[PSP_SHOW]), ms(g_max[PSP_SHOW]), ms(g_gap_max),
            ms(g_acc[PSP_CORE]), g_cnt[PSP_CORE], ms(g_acc[PSP_SCALE]), g_cnt[PSP_SCALE], ms(g_acc[PSP_COMPOSE]),
            g_cnt[PSP_COMPOSE], (double)g_px / 1e6, ms(g_acc[PSP_ANIM]), g_cnt[PSP_ANIM], ms(g_acc[PSP_JOBS]),
            g_cnt[PSP_JOBS], ms(g_acc[PSP_STARTUP]), g_cnt[PSP_STARTUP], ms(g_acc[PSP_OVERLAY]), g_cnt[PSP_OVERLAY],
            g_in_n, ms(g_in_max), g_long_n);
    /* MODERN-44 (F12, F10): the host's pauses, the pool's synchronous runs, the main thread's input-queue gaps */
    fprintf(g_f,
            "H %.1f paused=%.1f pauses=%u runs=%u solo=%u take=%.1f wait=%.1f joins=%u join=%.1f wmax=%.1f wk=%d"
            " cpus=%d pgap=%.1f\n",
            (double)(now - g_t0) / 1e6, ms(paused_now()), g_pauses_fn != NULL ? g_pauses_fn() : 0u, g_par_runs,
            g_par_solo, ms(g_par_take), ms(g_par_wait), g_par_joins, ms(g_par_join), ms(g_par_wmax), g_par_wk,
            g_par_cpus, ms(g_pgap_max));
    /* PERF-68: the polls, pumps and sleeps, the shows' damage and the back end's copies */
    if (g_cpy_said) {
        fprintf(g_f, "P %.1f polls=%u pumps=%u sleeps=%u shows=%u dmg=%.2f cpy=%.2f reads=%u\n",
                (double)(now - g_t0) / 1e6, g_polls, g_pumps, g_sleeps, g_dmg_n, (double)g_dmg_px / 1e6,
                (double)g_cpy_px / 1e6, g_wl_reads);
    } else {
        fprintf(g_f, "P %.1f polls=%u pumps=%u sleeps=%u shows=%u dmg=%.2f cpy=? reads=%u\n",
                (double)(now - g_t0) / 1e6, g_polls, g_pumps, g_sleeps, g_dmg_n, (double)g_dmg_px / 1e6, g_wl_reads);
    }
    fflush(g_f);
    g_polls = g_pumps = g_sleeps = g_dmg_n = g_wl_reads = 0u;
    g_dmg_px = g_cpy_px = 0u;
    g_par_runs = g_par_solo = g_par_joins = g_pw_n = 0u;
    g_par_take = g_par_wait = g_par_join = g_par_wmax = 0u;
    g_par_wk = 0;
    g_pgap_max = 0u;
    memset(g_acc, 0, sizeof g_acc);
    memset(g_cnt, 0, sizeof g_cnt);
    memset(g_max, 0, sizeof g_max);
    g_waited = 0u;
    g_in_n = 0u;
    g_in_max = 0u;
    g_gap_max = 0u;
    g_px = 0u;
    g_long_n = 0u;
    g_wlong_n = 0u;
    memset(g_tick_acc0, 0, sizeof g_tick_acc0);  /* (a tick in progress: its kinds' sums from zero) */
    g_sec_at = now;
    g_cpu_at = thread_cpu_us;
}

/* ---- PERF-68: the damage check (pspeed.h) ---- */
#define PSC_BAD_LINES 20u                /* at most this many BAD lines a second (all are counted) */

int pspeed_check_on;

static FILE *g_cf;
static uint64_t g_ct0;                   /* host time at the open */
static uint64_t g_csec;                  /* the second of the last C line */
static uint64_t g_cbad_sec;              /* the second of the BAD lines counted in g_cbad_n */
static uint32_t g_cbad_n;
static int g_cnew;                       /* comparisons or skips since the last C line */
static uint64_t g_cn[PSC_STAGES];        /* since the open: the comparisons, */
static uint64_t g_cbad[PSC_STAGES];      /* those that differed, */
static uint64_t g_cpx[PSC_STAGES];       /* their differing pixels, */
static uint64_t g_cskip[PSC_STAGES];     /* and the comparisons left out */
static uint64_t g_cat[PSC_STAGES];       /* the stage's last comparison or skip (host time + 1; 0: none) */

static const char *const g_cname[PSC_STAGES] = {"win", "dosA", "dosN", "canvas", "scale", "view", "surf"};

static void check_sum(uint64_t now, int force)
{
    uint64_t sec = (now - g_ct0) / 1000000u;
    int i;
    if (!g_cnew || (!force && sec == g_csec)) {
        return;
    }
    g_csec = sec;
    g_cnew = 0;
    fprintf(g_cf, "C %.3f", (double)(now - g_ct0) / 1e6);
    for (i = 0; i < PSC_STAGES; i++) {
        fprintf(g_cf, " %s=%llu/%llu/%llu/%llu", g_cname[i], (unsigned long long)g_cn[i],
                (unsigned long long)g_cbad[i], (unsigned long long)g_cpx[i], (unsigned long long)g_cskip[i]);
    }
    fprintf(g_cf, "\n");
    fflush(g_cf);
}

int pspeed_check_open(FILE *f, const char *about)
{
    pspeed_check_close();
    if (f == NULL) {
        return -1;
    }
    g_cf = f;
    g_ct0 = host_now_us();
    g_csec = 0u;
    g_cbad_sec = 0u;
    g_cbad_n = 0u;
    g_cnew = 0;
    memset(g_cn, 0, sizeof g_cn);
    memset(g_cbad, 0, sizeof g_cbad);
    memset(g_cpx, 0, sizeof g_cpx);
    memset(g_cskip, 0, sizeof g_cskip);
    memset(g_cat, 0, sizeof g_cat);
    fprintf(g_cf, "# %s\n", about != NULL ? about : "civ64 damage check");
    fprintf(g_cf, "# t = 0 at %.6f s on the host clock\n", (double)g_ct0 / 1e6);
    fprintf(g_cf, "# each stage's kept picture compared with the stage computed whole from its input (PERF-68): win ="
                  " the Windows frame against the virtual screen converted whole; dosA, dosN = the DOS A composition"
                  " and N frame against all their elements composed whole; canvas = the windowless canvas against its"
                  " definition; scale = the drawing against the visible frame scaled whole (outside the map layer);"
                  " view = the window's picture against the drawing through the chosen filters; surf = the surface"
                  " shown against the window's picture\n");
    fprintf(g_cf, "# BAD: t, stage, the pixels that differ, the pixels compared, the differing pixels' bounding"
                  " rectangle l t r b in the stage's pixels; at most 20 lines a second (C counts all)\n");
    fprintf(g_cf, "# C: t, then for each stage comparisons/those that differed/their differing pixels/comparisons left"
                  " out, since the start; once a second while comparisons run\n");
    fflush(g_cf);
    pspeed_check_on = 1;
    return 0;
}

void pspeed_check_close(void)
{
    if (pspeed_check_on && g_cf != NULL) {
        check_sum(host_now_us(), 1);
    }
    pspeed_check_on = 0;
    if (g_cf != NULL) {
        fclose(g_cf);
        g_cf = NULL;
    }
}

void pspeed_check(int stage, uint64_t ndiff, uint64_t npx, int32_t l, int32_t t, int32_t r, int32_t b)
{
    uint64_t now;
    if (!pspeed_check_on || stage < 0 || stage >= PSC_STAGES) {
        return;
    }
    now = host_now_us();
    g_cn[stage]++;
    g_cat[stage] = now + 1u;
    g_cnew = 1;
    if (ndiff > 0u) {
        uint64_t sec = (now - g_ct0) / 1000000u;
        g_cbad[stage]++;
        g_cpx[stage] += ndiff;
        if (sec != g_cbad_sec) {
            g_cbad_sec = sec;
            g_cbad_n = 0u;
        }
        if (++g_cbad_n <= PSC_BAD_LINES) {
            fprintf(g_cf, "BAD %.3f %s %llu %llu %d %d %d %d\n", (double)(now - g_ct0) / 1e6, g_cname[stage],
                    (unsigned long long)ndiff, (unsigned long long)npx, (int)l, (int)t, (int)r, (int)b);
            fflush(g_cf);
        }
    }
    check_sum(now, 0);
}

void pspeed_check_skip(int stage)
{
    uint64_t now;
    if (!pspeed_check_on || stage < 0 || stage >= PSC_STAGES) {
        return;
    }
    now = host_now_us();
    g_cskip[stage]++;
    g_cat[stage] = now + 1u;
    g_cnew = 1;
    check_sum(now, 0);
}

int pspeed_check_due(int stage, uint64_t us)
{
    uint64_t now;
    if (!pspeed_check_on || stage < 0 || stage >= PSC_STAGES) {
        return 0;
    }
    now = host_now_us() + 1u;
    return g_cat[stage] == 0u || now < g_cat[stage] || now - g_cat[stage] >= us;
}
