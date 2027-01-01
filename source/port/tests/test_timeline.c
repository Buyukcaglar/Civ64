/*
 * test_timeline.c - the DOS clock and the timeline engine of extension D4b1 (present/dos/pdos_clock.c,
 * pdos_tl.c; design docs/verify/ext-d1-draft-C.md C.4, C.5, C.15.1 items 1, 4, 6 and 8).
 *
 * The engine runs test programs (PdosProgFn) written here: frame waits, tick waits after a tune start,
 * key-or-tick waits, a key only tested and a key consumed, two fades (the session's first with its
 * extra frame), cycling slots started and stopped, a key-test hold, and a dissolve with a finish tail.
 * Their timings are checked against hand-computed frames; then the tick-independence property (random
 * tick partitions give identical step logs and identical machines at the sample times, C.5.3), abandon
 * and finish, and T2 (16,667 us ticks against 1 ms ticks).  Extension D4b2a adds the intro program
 * (present/dos/pdos_intro.c) on the real DOS files of build\dosdata read through E's store: items 2, 3,
 * 7 (intro part), and 4 and 6 on the intro (see "D4b2a" below).  Extension D4b3 adds the Birth program
 * (present/dos/pdos_birth.c) on the same store: item 5 (event frames, the schedule and its clamp, the
 * tune restart, the skip only with the world done, BUILDING only with the world running, the post-Birth
 * transition and the T4 hand-over only with the world done), 7 (Birth part), and 4 on Birth.  Extension D5d adds
 * the text-entry cursor's blink (present/dos/pdos_fx.c: 10 frames on, 10 off from each restart, C.9) and the
 * effects' instance ordinals and generators (draft B 9.3, Choice B11).
 *
 * Every vector is hand-written from the listing's contract (cited in pdos_clock.h) or from the draft's
 * C.6.3 table of frames; no DOS byte is held (prompt 2.3): the intro's pixels are compared with the
 * store's pictures at run time.  The machine pdos_mn() and a private one are drawn by area B's
 * primitives.  Usage: test_timeline <gamedata> <outdir> (the DOS copy is <gamedata>\..\dosdata)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_intro.h"
#include "../present/dos/pdos_mach.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_rand.h"
#include "../present/dos/pdos_tl.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

/* ---- a small test generator (not the DOS one; C.15.1 item 7 concerns the DOS programs) -------------- */
static uint64_t g_lcg = 0x2545F4914F6CDD1Dull;
static uint32_t rnd32(void)
{
    g_lcg = g_lcg * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(g_lcg >> 33);
}
static uint64_t rnd_below(uint64_t n)
{
    uint64_t r = ((uint64_t)rnd32() << 31) ^ rnd32();
    return n == 0u ? 0u : r % n;
}
/* log-uniform in [1, 1,000,000] us */
static uint64_t rnd_tick(void)
{
    uint32_t e = rnd32() % 6u;                 /* 10^e .. 10^(e+1) */
    uint64_t lo = 1u;
    uint32_t i;
    for (i = 0; i < e; i++) {
        lo *= 10u;
    }
    return lo + rnd_below(lo * 9u + (e == 5u ? 1u : 0u));
}

/* ---- 1. the clock (C.15.1 item 1; M1..M12) ------------------------------------------------------------ */
static void test_clock(void)
{
    PdosGrid g;
    uint32_t k;
    uint32_t bad = 0u;
    uint32_t n;
    uint32_t j;
    static const uint32_t cue_tick[] = {47u, 257u, 362u, 624u, 834u, 887u, 1622u, 1674u, 1727u, 1832u,
                                        1937u, 2010u, 2115u, 2283u, 2357u, 3197u, 3302u, 3354u, 3463u};
    static const uint32_t cue_frame[] = {54u, 299u, 422u, 727u, 972u, 1034u, 1892u, 1952u, 2014u, 2137u,
                                         2259u, 2344u, 2467u, 2663u, 2749u, 3729u, 3852u, 3912u, 4040u};

    /* M1: the two grid functions are inverse (k <= 10^7), with a non-zero origin */
    g.t0_us = 1234567u;
    for (k = 0u; k <= 10000000u; k++) {
        uint64_t u = pdos_frame_us(&g, k);
        if (pdos_frames_done(&g, u) != k || (k > 0u && pdos_frames_done(&g, u - 1u) != k - 1u)) {
            bad++;
        }
    }
    CHECK(bad == 0u, "M1: frames_done(frame_us(k)) == k and k - 1 one us earlier for k <= 10^7 (%u bad)", bad);
    g.t0_us = 0u;
    CHECK(pdos_frame_us(&g, 1u) == 14268u && pdos_frame_us(&g, 54u) == 770458u, "M1: frame 1 at 14,268 us, 54 at 770,458");
    CHECK(pdos_frame_us(&g, 4040u) == 57641634u, "M1: frame 4,040 at 57,641,634 us (C.4.2)");
    CHECK(pdos_frame_us(&g, 4766u) == 68000007u && pdos_frame_us(&g, 10000000u) == 142677311593ull,
          "M1: frame 4,766 at 68.000007 s; 10^7 at 142,677,311,593 us");
    CHECK(pdos_frames_done(&g, 0u) == 0u && pdos_frames_done(&g, 14267u) == 0u && pdos_frames_done(&g, 14268u) == 1u,
          "M1: frames done at 0, 14,267 and 14,268 us");
    g.t0_us = 5000u;
    CHECK(pdos_frames_done(&g, 10u) == 0u, "M1: nothing before t0");
    CHECK(pdos_frames_done(&g, UINT64_MAX) == pdos_frames_done(&g, 5000u + PDOS_SPAN_MAX),
          "M1: a span beyond 2^40 us saturates");
    CHECK(pdos_frame_us(&g, 0xFFFFFFFFu) == pdos_frame_us(&g, PDOS_FRAME_MAX), "M1: frames beyond 2^29 saturate");

    /* M7: the two tick functions are inverse (n <= 20,000) */
    bad = 0u;
    for (n = 1u; n <= 20000u; n++) {
        uint32_t f = pdos_tick_frame(n);
        if (pdos_ticks_after(f) != n || pdos_ticks_after(f - 1u) != n - 1u) {
            bad++;
        }
    }
    CHECK(bad == 0u, "M7: ticks_after(tick_frame(n)) == n, n - 1 a frame earlier, n <= 20,000 (%u bad)", bad);
    CHECK(pdos_tick_frame(0u) == 0u && pdos_ticks_after(0u) == 0u && pdos_tick_frame(6u) == 6u &&
              pdos_tick_frame(7u) == 8u && pdos_ticks_after(7u) == 6u,
          "M7: frames 1..6 tick, frame 7 does not (R:0000:035F..0366)");
    CHECK(pdos_tick_frame(3463u) == 4040u, "M7: tick 3,463 -> frame 4,040 (C.4.2)");
    bad = 0u;
    for (k = 0u; k < sizeof cue_tick / sizeof cue_tick[0]; k++) {
        bad += pdos_tick_frame(cue_tick[k]) != cue_frame[k];
    }
    CHECK(bad == 0u, "M7: the 19 cue ticks of C.6.3 fall on its frames (%u differ)", bad);

    /* M5: weights */
    bad = 0u;
    for (j = 1u; j <= 48u; j++) {
        uint32_t w = j * 1394u < 65535u ? j * 1394u : 65535u;
        bad += pdos_fade_weight(j, 48u) != w;
    }
    CHECK(bad == 0u, "M5: fade_weight(j, 48) = min(65,535, 1,394 j) for j = 1..48 (%u differ)", bad);
    CHECK(pdos_fade_weight(0u, 48u) == 0u && pdos_fade_weight(49u, 48u) == 65535u && pdos_fade_weight(47u, 48u) == 65518u,
          "M5: weight 0 before the first frame, saturated after the last, 65,518 at 47");
    CHECK(pdos_fade_weight(4u, 6u) == 52428u && pdos_fade_weight(5u, 6u) == 65535u && pdos_fade_weight(1u, 30u) == 2259u,
          "M5: F = 6: 13,107 a frame; F = 30: 2,259");
    CHECK(pdos_fade_frames(8) == 48u && pdos_fade_frames(5) == 30u && pdos_fade_frames(0x108) == 48u &&
              pdos_fade_frames(0) == 0u,
          "M5: F = 6 x the low byte of steps (R:0000:050C)");
    CHECK(pdos_fade_duration(8, 1) == 49u && pdos_fade_duration(8, 0) == 48u && pdos_fade_duration(5, 1) == 31u,
          "M4: the session's first fade takes one more frame");

    /* M6 */
    CHECK(pdos_cycle_rate(300) == 44u && pdos_cycle_rate(14) == 14u, "M6: rate 300 is stored as 44");
    CHECK(pdos_cycle_steps(0u, 4620u, 14u, 5000u) == 330u && pdos_cycle_steps(4040u, 4620u, 14u, 4766u) == 41u,
          "M6: slot 1 makes 330 steps, slot 4 41 (C.6.3)");
    CHECK(pdos_cycle_steps(0u, PDOS_NONE, 14u, 13u) == 0u && pdos_cycle_steps(0u, PDOS_NONE, 14u, 14u) == 1u &&
              pdos_cycle_steps(0u, PDOS_NONE, 14u, 28u) == 2u && pdos_cycle_steps(10u, 12u, 1u, 100u) == 2u,
          "M6: steps on frames start + rate i, up to the stop frame included");
    CHECK(pdos_cycle_steps(0u, PDOS_NONE, 0u, 1000u) == 0u && pdos_cycle_steps(50u, PDOS_NONE, 5u, 40u) == 0u,
          "M6: rate 0 never steps; nothing before the start");

    /* M8 */
    CHECK(pdos_wait_end(10u, 5) == 15u && pdos_wait_end(10u, 0) == 10u && pdos_wait_end(10u, -3) == 10u,
          "M8: wait(n) ends at a + n, at once for n <= 0 (R:0182:0141 signed)");
    CHECK(pdos_tick_wait_end(0u, 0u, 47) == 54u && pdos_tick_wait_end(100u, 0u, 47) == 100u &&
              pdos_tick_wait_end(7u, PDOS_NONE, 5) == PDOS_NONE && pdos_tick_wait_end(7u, PDOS_NONE, 0) == 7u &&
              pdos_tick_wait_end(20u, 10u, 6) == 20u && pdos_tick_wait_end(12u, 10u, 6) == 16u,
          "M8: S#5 polls end on tick v's frame, at once when reached, never without a tune");

    /* M10 */
    CHECK(pdos_dissolve_rate(20u) == 440u && pdos_dissolve_frames(20u) == 146u, "M10: G#10(1, 20): 440 a frame, 146 frames");
    CHECK(pdos_dissolve_rate(10000u) == 1u && pdos_dissolve_frames(10000u) == 64000u && pdos_dissolve_frames(0u) == 0u &&
              pdos_dissolve_frames(1u) == 8u,
          "M10: at least 1 pixel a frame; c = 0 no delay; c = 1: 8,800 a frame, 8 frames");

    /* M9: the intro's catch-up never fires */
    bad = 0u;
    for (k = 0u; k < 320u; k++) {
        bad += (uint32_t)pdos_catchup_fires(k, 0u) + (uint32_t)pdos_catchup_fires(k, 6720u);
    }
    CHECK(bad == 0u, "M9: no catch-up at any column of loops A and B (%u)", bad);

    /* C.4.3 */
    CHECK(PDOS_DUR_MENU_CONFIRM == 20u && PDOS_DUR_TEXT_CURSOR == 10u && PDOS_DUR_CODE == 0u &&
              PDOS_DUR_PAL_LOAD == 0u && PDOS_DUR_KEY_FLUSH == 0u,
          "C.4.3: menu confirmation 20, text cursor 10, code, loads and flush 0");
}

/* ---- the step log ------------------------------------------------------------------------------------- */
#define LOG_MAX 8192
typedef struct Log {
    PdosLogStep s[LOG_MAX];
    int n;
    int over;
} Log;

static void log_sink(void *ctx, const PdosLogStep *s)
{
    Log *l = (Log *)ctx;
    if (l->n < LOG_MAX) {
        l->s[l->n++] = *s;
    } else {
        l->over = 1;
    }
}

static const PdosLogStep *find_op(const Log *l, const char *op, int nth)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0 && nth-- == 0) {
            return &l->s[i];
        }
    }
    return NULL;
}

static int count_op(const Log *l, const char *op)
{
    int i;
    int c = 0;
    for (i = 0; i < l->n; i++) {
        c += strcmp(l->s[i].op, op) == 0;
    }
    return c;
}

static int log_equal(const Log *a, const Log *b, int *at)
{
    int i;
    if (a->n != b->n || a->over || b->over) {
        *at = a->n < b->n ? a->n : b->n;
        return 0;
    }
    for (i = 0; i < a->n; i++) {
        const PdosLogStep *x = &a->s[i];
        const PdosLogStep *y = &b->s[i];
        if (strcmp(x->op, y->op) != 0 || strcmp(x->dos, y->dos) != 0 || x->seq != y->seq || x->frame != y->frame ||
            x->us != y->us || x->arg != y->arg) {
            *at = i;
            return 0;
        }
    }
    return 1;
}

/* ---- the test program ---------------------------------------------------------------------------------- */
/* A miniature of the intro's structure (C.6.2) on hand-written numbers: loop A of NCOL columns with tick
 * waits and a key test after each; loop B with key-or-tick waits; a shortcut read; a logo tick wait; a
 * reveal of frame waits; two fades; a hold of key tests every 5 frames; a flush; slots off; a dissolve
 * marked as a tail; a show step that starts slot 3; a last frame wait; the end. */
#define NCOL 32
#define NSTRIP 10
#define LOGO_TICK 400
enum { V_X = 0, V_PICK, V_I };
enum { P_START = 0, P_A_COL, P_A_TEST, P_B_COL, P_B_TEST, P_PICK, P_LOGO, P_REVEAL, P_FADE1, P_FADE2, P_HOLD,
       P_FLUSH, P_OFF, P_SHOW, P_END };

static PdosDac g_pal;                           /* the palette the program starts with (and fades back to) */
static PdosDac g_black;

static void make_pal(void)
{
    int i;
    memset(&g_pal, 0, sizeof g_pal);
    memset(&g_black, 0, sizeof g_black);
    for (i = 0; i < 256; i++) {
        pdos_dac_set(&g_pal, i, (i * 7) & 63, (i * 13 + 5) & 63, (63 - i) & 63);
    }
}

static int test_prog(PdosTl *tl)
{
    PdosMach *m = tl->m;
    int32_t *v = tl->v.raw;
    for (;;) {
        switch (tl->pc) {
        case P_START: {
            int i;
            for (i = 0; i < 256; i++) {
                pdos_dac_set(&m->dac, i, g_pal.v[i][0], g_pal.v[i][1], g_pal.v[i][2]);
            }
            for (i = 0; i < 20; i++) {
                pdos_fill_rect(pdos_mach_port(m, 1), (int16_t)(i * 16), 0, 16, 200, (uint16_t)(40 + i));
            }
            (void)pdos_tl_cycle_setup(tl, 1, 14, 16, 23, "T:0001");
            (void)pdos_tl_cycle_setup(tl, 2, 300, 24, 27, "T:0002");    /* stored as 44 */
            pdos_tl_cycle_start(tl, 1, "T:0003");
            pdos_tl_cycle_start(tl, -2, "T:0004");
            pdos_tl_tune(tl, 3, "T:0005");
            v[V_X] = 0;
            v[V_PICK] = -1;
            tl->pc = P_A_COL;
            break;
        }
        case P_A_COL:
            pdos_fill_rect(pdos_mach_port(m, 0), (int16_t)(v[V_X] * 4), 0, 4, 40, (uint16_t)(16 + (v[V_X] & 7)));
            pdos_tl_step(tl, "col_a", "T:0010", v[V_X]);
            tl->pc = P_A_TEST;
            pdos_tl_wait_tick(tl, (21 * v[V_X]) / 4, "T:0011");
            return 1;
        case P_A_TEST:
            if (pdos_tl_kbhit(tl)) {           /* tested, not consumed */
                pdos_tl_step(tl, "key_a", "T:0012", v[V_X]);
                v[V_X] = 0;
                tl->pc = P_B_COL;
                break;
            }
            if (++v[V_X] < NCOL) {
                tl->pc = P_A_COL;
            } else {
                v[V_X] = 0;
                tl->pc = P_B_COL;
            }
            break;
        case P_B_COL:
            pdos_fill_rect(pdos_mach_port(m, 0), (int16_t)(v[V_X] * 4), 40, 4, 40, (uint16_t)(24 + (v[V_X] & 3)));
            pdos_tl_step(tl, "col_b", "T:0020", v[V_X]);
            tl->pc = P_B_TEST;
            pdos_tl_wait_tick_or_key(tl, (21 * v[V_X] + 21 * NCOL) / 4, "T:0021");
            return 1;
        case P_B_TEST:
            if (pdos_tl_kbhit(tl)) {
                tl->pc = P_PICK;
                break;
            }
            tl->pc = ++v[V_X] < NCOL ? P_B_COL : P_PICK;
            break;
        case P_PICK:
            if (pdos_tl_kbhit(tl)) {           /* the shortcut: read (consumed) */
                v[V_PICK] = pdos_tl_getkey(tl, "T:0030");
                tl->pc = P_OFF;
                break;
            }
            tl->pc = P_LOGO;
            pdos_tl_wait_tick(tl, LOGO_TICK, "T:0031");
            return 1;
        case P_LOGO:
            v[V_I] = 0;
            tl->pc = P_REVEAL;
            break;
        case P_REVEAL:
            pdos_copy_rect(pdos_mach_port(m, 1), (int16_t)(v[V_I] * 8), 100, 8, 50, pdos_mach_port(m, 0),
                           (int16_t)(v[V_I] * 8), 100);
            pdos_tl_step(tl, "strip", "T:0040", v[V_I]);
            tl->pc = ++v[V_I] < NSTRIP ? P_REVEAL : P_FADE1;
            pdos_tl_wait_frames(tl, 1, "T:0041");
            return 1;
        case P_FADE1:
            tl->pc = P_FADE2;
            pdos_tl_fade(tl, &g_black, 2, "T:0050");
            return 1;
        case P_FADE2:
            tl->pc = P_HOLD;
            pdos_tl_fade(tl, &g_pal, 1, "T:0051");
            return 1;
        case P_HOLD:
            tl->pc = P_FLUSH;
            pdos_tl_wait_key_step(tl, 5u, 20u, "T:0060");
            return 1;
        case P_FLUSH:
            pdos_tl_flush(tl, "T:0061");
            tl->pc = P_OFF;
            break;
        case P_OFF:
            pdos_tl_cycle_stop(tl, 1, "T:0070");
            pdos_tl_cycle_stop(tl, 2, "T:0071");
            pdos_clear_page(m, 1, 0u);
            pdos_fill_rect(pdos_mach_port(m, 1), 100, 60, 120, 80, 77u);
            tl->pc = P_SHOW;
            pdos_tl_dissolve(tl, 1, 20u, "T:0072");
            pdos_tl_tail(tl);
            return 1;
        case P_SHOW:
            pdos_tl_step(tl, "show", "T:0080", tl->finishing);
            pdos_fill_rect(pdos_mach_port(m, 0), 10, 10, 20, 20, 31u);
            (void)pdos_tl_cycle_setup(tl, 3, 5, 30, 33, "T:0081");
            pdos_tl_cycle_start(tl, 3, "T:0082");
            tl->pc = P_END;
            pdos_tl_wait_frames(tl, 30, "T:0083");
            return 1;
        default:                                /* P_END */
            return 0;
        }
    }
}

/* ---- an instance: a timeline on a machine, its log and page-hash cache ---------------------------------- */
typedef struct Inst {
    PdosTl tl;
    PdosTlSession ses;
    PdosMach *m;
    Log *log;
    uint32_t gen[PDOS_PAGES];
    uint64_t ph[PDOS_PAGES];
    int cached[PDOS_PAGES];
} Inst;

static uint64_t hash_bytes(uint64_t h, const uint8_t *p, size_t n)
{
    size_t i = 0u;
    for (; i + 8u <= n; i += 8u) {
        uint64_t w;
        memcpy(&w, p + i, 8u);
        h = (h ^ w) * 0x100000001B3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

/* the machine: pages 0..3 (page 0 is the shown page) and the DAC */
static uint64_t mach_hash(Inst *in)
{
    uint64_t h = 0xCBF29CE484222325ull;
    int p;
    for (p = 0; p < PDOS_PAGES; p++) {
        const PdosSurf *s = &in->m->page[p];
        if (!in->cached[p] || in->gen[p] != s->gen) {
            in->ph[p] = hash_bytes(0x84222325CBF29CE4ull + (uint64_t)p, s->px, (size_t)s->stride * (size_t)s->h);
            in->gen[p] = s->gen;
            in->cached[p] = 1;
        }
        h = (h ^ in->ph[p]) * 0x100000001B3ull;
    }
    return hash_bytes(h, &in->m->dac.v[0][0], sizeof in->m->dac.v);
}

static void inst_init(Inst *in, PdosMach *m, Log *log, int measured)
{
    memset(in->cached, 0, sizeof in->cached);
    in->m = m;
    in->log = log;
    log->n = 0;
    log->over = 0;
    pdos_mach_reset(m);
    pdos_tl_session_init(&in->ses);
    in->ses.fade_measured = (uint8_t)measured;
    pdos_tl_bind(&in->tl, test_prog, m, &in->ses, NULL);
    pdos_tl_set_log(&in->tl, log_sink, log);
}

/* ---- scenarios ------------------------------------------------------------------------------------------ */
#define T0 1234567ull
#define SPAN 15000000ull
#define NSAMPLES 1000
enum { END_NONE = 0, END_ABANDON, END_FINISH };
typedef struct Scen {
    const char *name;
    int nkeys;
    uint64_t key_t[2];
    int key_code[2];
    int end;
    uint64_t end_t;
} Scen;

/* frame instants relative to T0 */
static uint64_t fus(uint32_t k)
{
    PdosGrid g;
    g.t0_us = T0;
    return pdos_frame_us(&g, k);
}

/* the input stream: start at T0, keys, the end action, samples; ticks are added per partition */
enum { EV_TICK = 0, EV_START, EV_KEY, EV_END, EV_SAMPLE };
typedef struct Ev {
    uint64_t t;
    int kind;
    int arg;
} Ev;

static int ev_cmp(const void *a, const void *b)
{
    const Ev *x = (const Ev *)a;
    const Ev *y = (const Ev *)b;
    if (x->t != y->t) {
        return x->t < y->t ? -1 : 1;
    }
    return x->kind - y->kind;                  /* ticks, then inputs, then the sample */
}

static void apply(Inst *in, const Scen *sc, const Ev *e)
{
    switch (e->kind) {
    case EV_TICK:
        pdos_tl_run(&in->tl, e->t);
        break;
    case EV_START:
        pdos_tl_start(&in->tl, PDOS_SEQ_TEST, e->t);
        break;
    case EV_KEY:
        pdos_tl_key(&in->tl, e->t, sc->key_code[e->arg]);
        break;
    case EV_END:
        if (sc->end == END_ABANDON) {
            pdos_tl_abandon(&in->tl, e->t);
        } else {
            pdos_tl_finish(&in->tl, e->t);
        }
        break;
    default:
        pdos_tl_run(&in->tl, e->t);
        break;
    }
}

static Ev *g_ev;
static uint64_t g_samp[NSAMPLES];

static int build_events(const Scen *sc, uint64_t tick_step, int random_ticks, Ev *ev, int cap)
{
    int n = 0;
    int i;
    uint64_t t;
    ev[n].t = T0;
    ev[n].kind = EV_START;
    ev[n++].arg = 0;
    for (i = 0; i < sc->nkeys; i++) {
        ev[n].t = sc->key_t[i];
        ev[n].kind = EV_KEY;
        ev[n++].arg = i;
    }
    if (sc->end != END_NONE) {
        ev[n].t = sc->end_t;
        ev[n].kind = EV_END;
        ev[n++].arg = 0;
    }
    for (i = 0; i < NSAMPLES; i++) {
        ev[n].t = g_samp[i];
        ev[n].kind = EV_SAMPLE;
        ev[n++].arg = i;
    }
    t = 0u;
    while (n < cap) {
        t += random_ticks ? rnd_tick() : tick_step;
        if (t > SPAN) {
            break;
        }
        ev[n].t = t;
        ev[n].kind = EV_TICK;
        ev[n++].arg = 0;
    }
    qsort(ev, (size_t)n, sizeof ev[0], ev_cmp);
    return n;
}

/* sample times: spread over the span, with points on and next to frame instants and the inputs */
static void make_samples(const Scen *sc)
{
    int i;
    int n = 0;
    for (i = 0; i < sc->nkeys; i++) {
        g_samp[n++] = sc->key_t[i];
        g_samp[n++] = sc->key_t[i] + 1u;
    }
    if (sc->end != END_NONE) {
        g_samp[n++] = sc->end_t;
        g_samp[n++] = sc->end_t + 1u;
    }
    while (n < NSAMPLES / 2) {                  /* on a frame instant or one microsecond before it */
        uint64_t f = fus((uint32_t)rnd_below(800u));
        g_samp[n++] = f - (rnd32() & 1u);
    }
    while (n < NSAMPLES) {
        g_samp[n++] = rnd_below(SPAN);
    }
}

/* runs a scenario on one instance; records (or compares with) the sample hashes */
static int run_scen(Inst *in, const Scen *sc, const Ev *ev, int nev, uint64_t *hashes, int compare, int *bad_at)
{
    int i;
    int bad = 0;
    for (i = 0; i < nev; i++) {
        apply(in, sc, &ev[i]);
        if (ev[i].kind == EV_SAMPLE) {
            uint64_t h = mach_hash(in);
            if (compare) {
                if (h != hashes[ev[i].arg] && bad++ == 0) {
                    *bad_at = ev[i].arg;
                }
            } else {
                hashes[ev[i].arg] = h;
            }
        }
    }
    return bad;
}

/* the no-key run's steps, in the form of C.15.3's timeline.log lines (for the reader; not compared) */
static const char *g_outdir = ".";
static void dump_log(const Log *l, const char *name)
{
    char path[1100];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s\\%s", g_outdir, name);
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    for (i = 0; i < l->n; i++) {
        fprintf(f, "step %u %s frame %u us %llu dos %s arg %ld\n", (unsigned)l->s[i].seq, l->s[i].op,
                (unsigned)l->s[i].frame, (unsigned long long)l->s[i].us, l->s[i].dos, (long)l->s[i].arg);
    }
    fclose(f);
}

/* ---- the program's timing without and with keys (the engine's waits, M4..M10) ----------------------------- */
static Log g_log_a;
static Log g_log_b;
static uint64_t g_ref_hash[NSAMPLES];

/* the frame of the column-A test that first follows a key at `tk` */
static uint32_t loop_a_end(uint64_t tk)
{
    int x;
    for (x = 0; x < NCOL; x++) {
        uint32_t f = pdos_tick_frame((uint32_t)((21 * x) / 4));
        if (fus(f) > tk) {
            return f;
        }
    }
    return PDOS_NONE;
}

static void run_simple(Inst *in, const Scen *sc, uint64_t until)
{
    int i;
    int nev;
    Ev ev[16];
    int n = 0;
    ev[n].t = T0;
    ev[n].kind = EV_START;
    ev[n++].arg = 0;
    for (i = 0; i < sc->nkeys; i++) {
        ev[n].t = sc->key_t[i];
        ev[n].kind = EV_KEY;
        ev[n++].arg = i;
    }
    if (sc->end != END_NONE) {
        ev[n].t = sc->end_t;
        ev[n].kind = EV_END;
        ev[n++].arg = 0;
    }
    ev[n].t = until;
    ev[n].kind = EV_TICK;
    ev[n++].arg = 0;
    nev = n;
    qsort(ev, (size_t)nev, sizeof ev[0], ev_cmp);
    for (i = 0; i < nev; i++) {
        apply(in, sc, &ev[i]);
    }
}

/* ---- extension D5d: the text-entry cursor's blink and the effects' ordinals (pdos_fx.c; C.9, B 9.3) ------------ */
static void test_fx(void)
{
    PdosBlink b;
    PdosGrid g;
    PdosRand r1, r2, r3;
    uint32_t k, bad = 0u;
    int differ = 0;
    int i;
    char name[40];

    memset(&b, 0, sizeof b);
    CHECK(!pdos_blink_on(&b, 5000u) && pdos_blink_next(&b, 5000u) == PDOS_NONE,
          "D5d blink: before any restart the cursor is off and never changes");
    pdos_blink_restart(&b, 1000000u);
    g.t0_us = 1000000u;
    for (k = 0u; k < 2000u; k++) {
        uint64_t u = pdos_frame_us(&g, k);
        int want = (k % 20u) < 10u;
        if (pdos_blink_on(&b, u) != want || (u > g.t0_us && pdos_blink_on(&b, u - 1u) != ((k - 1u) % 20u < 10u))) {
            bad++;
        }
    }
    CHECK(bad == 0u, "D5d blink: on for frames 20 n .. 20 n + 9 after the restart, off for 20 n + 10 .. 20 n + 19 "
                     "(O23:04DE, O23:0514; 2000 frames, %u bad)", bad);
    CHECK(!pdos_blink_on(&b, 999999u) && pdos_blink_next(&b, 999999u) == 1000000u,
          "D5d blink: off before its restart, which is the next change");
    CHECK(pdos_blink_next(&b, 1000000u) == pdos_frame_us(&g, 10u) &&
              pdos_blink_next(&b, pdos_frame_us(&g, 10u)) == pdos_frame_us(&g, 20u) &&
              pdos_blink_next(&b, pdos_frame_us(&g, 25u)) == pdos_frame_us(&g, 30u),
          "D5d blink: the next change at frames 10, 20, 30");
    pdos_blink_restart(&b, pdos_frame_us(&g, 15u));            /* a key in the off phase: on again at once */
    CHECK(pdos_blink_on(&b, pdos_frame_us(&g, 15u)) && pdos_blink_next(&b, pdos_frame_us(&g, 15u)) >
                                                              pdos_frame_us(&g, 24u),
          "D5d blink: a restart in the off phase shows the cursor for 10 frames from there");

    pdos_fx_reset();
    CHECK(pdos_fx_count("border") == 0u && pdos_fx_start("border") == 0u && pdos_fx_start("border") == 1u &&
              pdos_fx_start("tiles") == 0u && pdos_fx_count("border") == 2u && pdos_fx_count("tiles") == 1u,
          "D5d effects: each name counts its own instances from 0");
    pdos_fx_reset();
    CHECK(pdos_fx_count("border") == 0u && pdos_fx_start("border") == 0u, "D5d effects: the reset starts over");
    memset(name, 'e', sizeof name - 1u);
    name[sizeof name - 1u] = '\0';
    CHECK(pdos_fx_start(name) == 0u && pdos_fx_start(name) == 1u && pdos_fx_count(name) == 2u,
          "D5d effects: a name longer than kept still counts as one");
    pdos_fx_reset();
    for (i = 0; i < PDOS_FX_EFFECTS; i++) {
        snprintf(name, sizeof name, "fx%d", i);
        (void)pdos_fx_start(name);
    }
    snprintf(name, sizeof name, "fx%d", PDOS_FX_EFFECTS - 1);
    k = pdos_diag_count(PDOS_DIAG_SEQ);
    CHECK(pdos_fx_start("one-more") == 1u && pdos_fx_count(name) == 2u && pdos_diag_count(PDOS_DIAG_SEQ) == k + 1u,
          "D5d effects: past %d names the last counter is shared (diagnosed)", PDOS_FX_EFFECTS);
    pdos_fx_reset();

    pdos_fx_rand(&r1, "border", 3u);
    pdos_srand(&r2, pdos_effect_seed("border", 3u));
    pdos_fx_rand(&r3, "border", 4u);
    bad = 0u;
    for (i = 0; i < 64; i++) {
        uint16_t a = pdos_rand(&r1);
        bad += a != pdos_rand(&r2);
        differ += a != pdos_rand(&r3);
    }
    CHECK(bad == 0u && differ > 0, "D5d effects: instance k's generator is pdos_srand(pdos_effect_seed(effect, k)); "
                                   "another instance draws another sequence (%d of 64 differ)", differ);
}

static const PdosLogStep *op(const Log *l, const char *name, int nth)
{
    return find_op(l, name, nth);
}

static uint32_t opf(const Log *l, const char *name, int nth)
{
    const PdosLogStep *s = op(l, name, nth);
    return s != NULL ? s->frame : PDOS_NONE;
}

static void test_program_timing(PdosMach *m)
{
    Inst in;
    Scen sc;
    uint32_t bad = 0u;
    int x;
    PdosCycle c1;
    PdosCycle c2;
    PdosDac exp;
    PdosDac start;
    const PdosLogStep *s;
    uint32_t a_end;
    uint32_t f;
    uint64_t tk;

    /* no key */
    memset(&sc, 0, sizeof sc);
    sc.name = "nokey";
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(480u));
    /* a fade-1 sample at frame 480 (j = 3 of F = 12, weight 3 * floor(65,536 / 11)) on entries no slot touches */
    memset(&start, 0, sizeof start);
    memcpy(start.v, g_pal.v, sizeof start.v);
    exp = start;
    pdos_fade_step(&exp, &start, &g_black, (uint16_t)(3u * (65536u / 11u)));
    CHECK(memcmp(m->dac.v[5], exp.v[5], 3) == 0 && memcmp(m->dac.v[100], exp.v[100], 3) == 0 &&
              memcmp(m->dac.v[255], exp.v[255], 3) == 0 && in.tl.frame == 480u,
          "M5: at frame 480 the first fade writes weight t_3 = 17,871 (its first weight frame is 478, M4)");
    pdos_tl_run(&in.tl, fus(480u) - 1u);        /* an older time: ignored */
    CHECK(in.tl.frame == 480u && in.tl.now_us == fus(480u) && memcmp(m->dac.v[5], exp.v[5], 3) == 0,
          "C.5.7: virtual time never decreases");
    /* frame 490: the second fade's first frame and slot 1's 35th step; the fade step comes first and the
     * cycling step overrides its range (TIMING 2.5 steps 2, 3) */
    pdos_tl_run(&in.tl, fus(490u));
    {
        PdosCycle c;
        PdosDac e = start;
        memset(&c, 0, sizeof c);
        (void)pdos_cycle_setup(&c, &e, 16, 23);
        pdos_cycle_advance(&c, &e, 1, 35u);
        CHECK(memcmp(m->dac.v[16], e.v[16], 8 * 3) == 0, "frame 490: slot 1's step overrides the fade's write");
    }
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    for (x = 1; x < NCOL; x++) {
        s = op(&g_log_a, "col_a", x);
        bad += s == NULL || s->frame != pdos_tick_frame((uint32_t)((21 * (x - 1)) / 4)) || s->arg != x ||
               s->us != fus(s->frame);
    }
    CHECK(bad == 0u && opf(&g_log_a, "col_a", 0) == 0u, "loop A: column x drawn on tick floor(21(x - 1)/4)'s frame (%u bad)", bad);
    CHECK(opf(&g_log_a, "col_b", 0) == 188u && opf(&g_log_a, "col_b", 31) == pdos_tick_frame((21 * 30 + 21 * 32) / 4),
          "loop B: column 0 at frame 188 (tick 162), column 31 at tick 325's frame");
    CHECK(opf(&g_log_a, "strip", 0) == 466u && opf(&g_log_a, "strip", 9) == 475u,
          "logo tick 400 at frame 466 (M7); strips at 466..475 by wait(1) (M8)");
    CHECK(opf(&g_log_a, "fade", 0) == 476u && opf(&g_log_a, "fade", 1) == 489u && opf(&g_log_a, "wait_key_step", 0) == 495u,
          "M4/M5: the first fade (2 steps) takes 12 + 1 frames, the second (1 step) 6");
    CHECK(opf(&g_log_a, "flush", 0) == 595u && op(&g_log_a, "flush", 0)->arg == 0 && opf(&g_log_a, "dissolve", 0) == 595u,
          "hold: 20 x (test, wait(5)) without a key: 100 frames; nothing to flush");
    CHECK(opf(&g_log_a, "show", 0) == 741u && opf(&g_log_a, "end", 0) == 771u && in.tl.state == PDOS_TL_DONE,
          "M10: the dissolve G#10(1, 20) takes 146 frames; the end 30 frames later");
    CHECK(memcmp(m->page[0].px + 100 * 320 + 100, m->page[1].px + 100 * 320 + 100, 120) == 0 &&
              m->page[0].px[10 * 320 + 10] == 31u,
          "the dissolve copied page 1; the show step drew after it");
    CHECK(count_op(&g_log_a, "getkey") == 0 && in.tl.v.raw[V_PICK] == -1, "no key: no shortcut");
    dump_log(&g_log_a, "timeline-test-steps.txt");
    /* slots 1 and 2 stopped at frame 595: 42 steps (rate 14) and 13 (rate 300 -> 44, direction -) */
    memset(&c1, 0, sizeof c1);
    memset(&c2, 0, sizeof c2);
    exp = start;
    (void)pdos_cycle_setup(&c1, &start, 16, 23);
    (void)pdos_cycle_setup(&c2, &start, 24, 27);
    pdos_cycle_advance(&c1, &exp, 1, 42u);
    pdos_cycle_advance(&c2, &exp, -1, 13u);
    CHECK(memcmp(m->dac.v[16], exp.v[16], 8 * 3) == 0 && memcmp(m->dac.v[24], exp.v[24], 4 * 3) == 0,
          "M6: slot 1 stopped after 42 steps, slot 2 after 13 (their last steps 588 and 572 follow the fades)");
    /* slot 3 keeps cycling after the end (the frame routine runs on): set up at 741 from the colours the
     * second fade left (its last weight 65,535 gives the target), rate 5: 251 steps by frame 2000 */
    {
        PdosCycle c3;
        PdosDac e3 = start;
        memset(&c3, 0, sizeof c3);
        (void)pdos_cycle_setup(&c3, &e3, 30, 33);
        pdos_cycle_advance(&c3, &e3, 1, pdos_cycle_steps(741u, PDOS_NONE, 5u, 2000u));
        CHECK(in.tl.frame == 2000u && memcmp(m->dac.v[30], e3.v[30], 4 * 3) == 0 &&
                  pdos_cycle_steps(741u, PDOS_NONE, 5u, 2000u) == 251u,
              "a done timeline: slot 3 keeps stepping (251 steps by frame 2000)");
    }

    /* the same with the session's first fade already made: everything after the first fade 1 earlier */
    inst_init(&in, m, &g_log_b, 1);
    run_simple(&in, &sc, fus(2000u));
    CHECK(opf(&g_log_b, "fade", 1) == 488u && opf(&g_log_b, "dissolve", 0) == 594u && opf(&g_log_b, "end", 0) == 770u,
          "M4: no extra frame when DGROUP:0066 is already set");

    /* a key in loop A: loop A ends at its next test; loop B draws column 0 and ends at once (the key was
     * only tested); the shortcut reads it; slots off and the dissolve at that frame */
    tk = fus(100u) + 5000u;
    sc.nkeys = 1;
    sc.key_t[0] = tk;
    sc.key_code[0] = 'N';
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    a_end = loop_a_end(tk);
    s = op(&g_log_a, "getkey", 0);
    CHECK(opf(&g_log_a, "key_a", 0) == a_end && opf(&g_log_a, "col_b", 0) == a_end && count_op(&g_log_a, "col_b") == 1 &&
              s != NULL && s->frame == a_end && s->arg == 'N' && in.tl.v.raw[V_PICK] == 'N',
          "key in loop A at frame 100: loop A ends at frame %u, loop B column 0 at once, the key read once", a_end);
    CHECK(count_op(&g_log_a, "fade") == 0 && count_op(&g_log_a, "flush") == 0 && opf(&g_log_a, "dissolve", 0) == a_end &&
              opf(&g_log_a, "end", 0) == a_end + 146u + 30u && in.tl.nkeys == 0u,
          "the shortcut path: no logo, fades or hold; dissolve and end follow");

    /* a key in loop B (between frames): the key-or-tick wait ends at the key's microsecond */
    tk = fus(300u) + 7000u;
    sc.key_t[0] = tk;
    sc.key_code[0] = PDOS_KEY_ANY;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    s = op(&g_log_a, "getkey", 0);
    f = opf(&g_log_a, "dissolve", 0);
    CHECK(s != NULL && s->us == tk && s->frame == 300u && f == 300u && op(&g_log_a, "dissolve", 0)->us == tk &&
              opf(&g_log_a, "end", 0) == 300u + 176u,
          "key in loop B at frame 300 + 7 ms: read at that microsecond (M8: kbhit on every poll)");

    /* a key during the logo wait: no test until the hold, whose first test sees it */
    sc.key_t[0] = fus(420u) + 3u;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    CHECK(opf(&g_log_a, "flush", 0) == 495u && op(&g_log_a, "flush", 0)->arg == 1 && count_op(&g_log_a, "getkey") == 0 &&
              opf(&g_log_a, "end", 0) == 495u + 176u && in.tl.v.raw[V_PICK] == -1,
          "key in the logo wait: the hold ends at its first test (495) and the flush reads the key");

    /* a key in the hold: the first test after it (495 + 5i) */
    sc.key_t[0] = fus(520u) + 3000u;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    CHECK(opf(&g_log_a, "flush", 0) == 525u && opf(&g_log_a, "end", 0) == 525u + 176u,
          "key in the hold at 520 + 3 ms: the hold ends at the test of frame 525");
    /* exactly at a test instant: the test came first (C.5.3), the next test sees it */
    sc.key_t[0] = fus(530u);
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(2000u));
    CHECK(opf(&g_log_a, "flush", 0) == 535u, "key at the test instant of frame 530: seen by the test of frame 535");
    /* two keys in loop A: the shortcut reads the first, the second stays pending */
    sc.nkeys = 2;
    sc.key_t[0] = fus(50u) + 10u;
    sc.key_code[0] = 'L';
    sc.key_t[1] = fus(50u) + 20u;
    sc.key_code[1] = 'C';
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, fus(150u));
    CHECK(in.tl.v.raw[V_PICK] == 'L' && in.tl.nkeys == 1u && in.tl.key_code == 'C' && in.tl.key_us == fus(50u) + 20u,
          "two keys: the earliest is read, the other stays pending");
}

/* ---- C.15.1 item 6: abandon and finish ------------------------------------------------------------------- */
static void test_abandon_finish(PdosMach *m)
{
    Inst in;
    Scen sc;
    uint64_t h;
    uint32_t steps;
    int same = 1;
    int i;
    memset(&sc, 0, sizeof sc);

    /* finish in the dissolve (595 + 50 frames + 7 ms): the tail completes at once, the show step runs */
    sc.end = END_FINISH;
    sc.end_t = fus(645u) + 7000u;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, sc.end_t);
    CHECK(in.tl.state == PDOS_TL_ABANDONED && opf(&g_log_a, "tail", 0) == 645u && opf(&g_log_a, "show", 0) == 645u &&
              op(&g_log_a, "show", 0)->arg == 1 && opf(&g_log_a, "finish", 0) == 645u,
          "finish in the dissolve: the tail completes at frame 645, the show step runs, then the stop");
    for (i = 0; i < 320 * 200; i++) {
        if (m->page[0].px[i] != m->page[1].px[i] && !(i / 320 >= 10 && i / 320 < 30 && i % 320 >= 10 && i % 320 < 30)) {
            same = 0;
        }
    }
    CHECK(same && in.tl.dis.done == 64000u, "the dissolve copied all of page 1 at once (C.5.2)");
    h = hash_bytes(0u, &m->dac.v[0][0], sizeof m->dac.v);
    steps = in.tl.nsteps;
    pdos_tl_run(&in.tl, fus(900u));
    pdos_tl_key(&in.tl, fus(901u), 'X');
    pdos_tl_wake(&in.tl, fus(902u));
    CHECK(h == hash_bytes(0u, &m->dac.v[0][0], sizeof m->dac.v) && in.tl.nsteps == steps && in.tl.frame == 645u &&
              pdos_tl_frame_at(&in.tl, fus(3000u)) == 645u,
          "after finish the slots are frozen (slot 3 started in the tail never steps) and nothing runs");

    /* abandon at the same instant: the dissolve stays half done */
    sc.end = END_ABANDON;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, sc.end_t);
    CHECK(in.tl.state == PDOS_TL_ABANDONED && in.tl.dis.done == 50u * 440u && count_op(&g_log_a, "show") == 0 &&
              opf(&g_log_a, "abandon", 0) == 645u,
          "abandon in the dissolve: 50 frames of 440 pixels copied, no tail");

    /* abandon while slots 1 and 2 cycle (loop B, frame 300): the DAC is frozen */
    sc.end_t = fus(300u) + 1u;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, sc.end_t);
    h = hash_bytes(0u, &m->dac.v[0][0], sizeof m->dac.v);
    pdos_tl_run(&in.tl, fus(400u));
    CHECK(h == hash_bytes(0u, &m->dac.v[0][0], sizeof m->dac.v) && in.tl.slot[0].running == 0u &&
              in.tl.slot[1].running == 0u,
          "abandon in loop B: the slots stop, the DAC keeps their colours (M6)");
    {
        PdosCycle c1;
        PdosDac exp;
        memset(&c1, 0, sizeof c1);
        memcpy(exp.v, g_pal.v, sizeof exp.v);
        (void)pdos_cycle_setup(&c1, &exp, 16, 23);
        pdos_cycle_advance(&c1, &exp, 1, 300u / 14u);
        CHECK(memcmp(m->dac.v[16], exp.v[16], 8 * 3) == 0, "slot 1 frozen after 21 steps (frame 294)");
    }

    /* finish while not in a tail (loop B) is a plain abandon */
    sc.end = END_FINISH;
    inst_init(&in, m, &g_log_a, 0);
    run_simple(&in, &sc, sc.end_t);
    CHECK(in.tl.state == PDOS_TL_ABANDONED && count_op(&g_log_a, "tail") == 0 && opf(&g_log_a, "finish", 0) == 300u,
          "finish outside a tail stops at once");
}

/* ---- C.15.1 item 4: tick independence -------------------------------------------------------------------- */
#define NPART 200
#define EV_CAP 8192
static void test_tick_independence(PdosMach *m, int *npart_done, double *secs)
{
    enum { NSCEN = 8 };
    Scen sc[NSCEN];
    Inst in;
    int s;
    int p;
    int bad_logs = 0;
    int bad_hash = 0;
    int partitions = 0;
    clock_t c0 = clock();
    memset(sc, 0, sizeof sc);
    /* the inputs: random instants inside each phase, fixed for all partitions of a scenario */
    sc[0].name = "nokey";
    sc[1].name = "key-a";
    sc[1].nkeys = 1;
    sc[1].key_t[0] = fus((uint32_t)rnd_below(180u)) + rnd_below(14000u);
    sc[2].name = "key-b";
    sc[2].nkeys = 1;
    sc[2].key_t[0] = fus(190u + (uint32_t)rnd_below(190u)) + rnd_below(14000u);
    sc[3].name = "key-logo";
    sc[3].nkeys = 1;
    sc[3].key_t[0] = fus(390u + (uint32_t)rnd_below(70u)) + rnd_below(14000u);
    sc[4].name = "key-hold";
    sc[4].nkeys = 2;
    sc[4].key_t[0] = fus(500u + (uint32_t)rnd_below(90u)) + rnd_below(14000u);
    sc[4].key_t[1] = sc[4].key_t[0] + rnd_below(100000u);
    sc[5].name = "finish";
    sc[5].end = END_FINISH;
    sc[5].end_t = fus(600u + (uint32_t)rnd_below(140u)) + rnd_below(14000u);
    sc[6].name = "abandon";
    sc[6].end = END_ABANDON;
    sc[6].end_t = sc[5].end_t;
    sc[7].name = "abandon-b";
    sc[7].end = END_ABANDON;
    sc[7].end_t = fus(200u + (uint32_t)rnd_below(150u)) + rnd_below(14000u);
    for (s = 0; s < NSCEN; s++) {
        int nev;
        int at = -1;
        sc[s].key_code[0] = 'E';
        sc[s].key_code[1] = PDOS_KEY_ANY;
        make_samples(&sc[s]);
        /* the reference: no tick other than the samples and the inputs */
        nev = build_events(&sc[s], SPAN + 1u, 0, g_ev, EV_CAP);
        inst_init(&in, m, &g_log_a, 0);
        (void)run_scen(&in, &sc[s], g_ev, nev, g_ref_hash, 0, &at);
        for (p = 0; p < NPART / NSCEN; p++) {
            int bad;
            nev = build_events(&sc[s], 0u, 1, g_ev, EV_CAP);
            inst_init(&in, m, &g_log_b, 0);
            bad = run_scen(&in, &sc[s], g_ev, nev, g_ref_hash, 1, &at);
            if (bad != 0 && bad_hash++ == 0) {
                printf("  %s partition %d: %d samples differ, first at sample %d (t %llu)\n", sc[s].name, p, bad, at,
                       (unsigned long long)g_samp[at]);
            }
            if (!log_equal(&g_log_a, &g_log_b, &at) && bad_logs++ == 0) {
                printf("  %s partition %d: step logs differ at step %d\n", sc[s].name, p, at);
            }
            partitions++;
        }
    }
    *npart_done = partitions;
    *secs = (double)(clock() - c0) / (double)CLOCKS_PER_SEC;
    CHECK(partitions == NPART, "C.5.3: %d random tick partitions (ticks of 1 us .. 1 s over 0..15 s) in 8 scenarios",
          partitions);
    CHECK(bad_logs == 0, "C.5.3: identical step logs in every partition (%d differ)", bad_logs);
    CHECK(bad_hash == 0, "C.5.3: identical machines (pages 0..3, DAC) at the %d sample times (%d partitions differ)",
          NSAMPLES, bad_hash);
}

/* ---- C.15.1 item 8: T2, two instances side by side --------------------------------------------------------- */
/* Instance a (pdos_mn) is ticked every 16,667 us, instance b (a machine of its own) every 1 ms; both get the
 * same start and key; at every sample (each 9,973 us) both run to the sample and are compared. */
#define T2_CAP 20000
enum { T2_BOTH = 0, T2_A, T2_B };
static void test_t2(PdosMach *mn)
{
    static Log la;
    static Log lb;
    PdosMach other;
    Inst a;
    Inst b;
    Ev *ev = (Ev *)malloc(sizeof(Ev) * T2_CAP);
    int k;
    if (ev == NULL) {
        CHECK(0, "T2: no memory");
        return;
    }
    pdos_mach_init(&other);
    for (k = 0; k < 2; k++) {
        int n = 0;
        int i;
        int bad = 0;
        int samples = 0;
        int at = 0;
        uint64_t t;
        uint64_t key_t = fus(250u) + 4321u;
        ev[n].t = T0;
        ev[n].kind = EV_START;
        ev[n++].arg = T2_BOTH;
        if (k == 1) {
            ev[n].t = key_t;
            ev[n].kind = EV_KEY;
            ev[n++].arg = T2_BOTH;
        }
        for (t = 16667u; t <= SPAN && n < T2_CAP; t += 16667u) {
            ev[n].t = t;
            ev[n].kind = EV_TICK;
            ev[n++].arg = T2_A;
        }
        for (t = 1000u; t <= SPAN && n < T2_CAP; t += 1000u) {
            ev[n].t = t;
            ev[n].kind = EV_TICK;
            ev[n++].arg = T2_B;
        }
        for (t = 9973u; t <= SPAN && n < T2_CAP; t += 9973u) {
            ev[n].t = t;
            ev[n].kind = EV_SAMPLE;
            ev[n++].arg = T2_BOTH;
        }
        qsort(ev, (size_t)n, sizeof ev[0], ev_cmp);
        inst_init(&a, mn, &la, 0);
        inst_init(&b, &other, &lb, 0);
        for (i = 0; i < n; i++) {
            switch (ev[i].kind) {
            case EV_TICK:
                pdos_tl_run(ev[i].arg == T2_A ? &a.tl : &b.tl, ev[i].t);
                break;
            case EV_START:
                pdos_tl_start(&a.tl, PDOS_SEQ_TEST, ev[i].t);
                pdos_tl_start(&b.tl, PDOS_SEQ_TEST, ev[i].t);
                break;
            case EV_KEY:
                pdos_tl_key(&a.tl, ev[i].t, 'C');
                pdos_tl_key(&b.tl, ev[i].t, 'C');
                break;
            default:
                pdos_tl_run(&a.tl, ev[i].t);
                pdos_tl_run(&b.tl, ev[i].t);
                samples++;
                if (mach_hash(&a) != mach_hash(&b) || a.tl.frame != b.tl.frame || a.tl.state != b.tl.state ||
                    la.n != lb.n) {
                    bad++;
                }
                break;
            }
        }
        CHECK(bad == 0 && log_equal(&la, &lb, &at) && a.tl.state == PDOS_TL_DONE && samples > 1000,
              "T2 (%s): 16,667 us and 1 ms ticks equal at all %d samples (%d differ)", k == 0 ? "no key" : "a key",
              samples, bad);
    }
    pdos_mach_free(&other);
    free(ev);
}

/* ---- C.5.7 limits, holds, wakes and waits not used by the main program ---------------------------------- */
static int g_mode;
static int aux_prog(PdosTl *tl)
{
    switch (g_mode) {
    case 0:                                         /* returns 1 without a wait */
        return 1;
    case 1:                                         /* a runaway: wait(0) forever */
        pdos_tl_wait_frames(tl, 0, "T:0100");
        return 1;
    case 2:                                         /* a hold, then 3 frames, then the end */
        if (tl->pc == 0) {
            tl->pc = 1;
            pdos_tl_hold(tl, "T:0110");
            return 1;
        }
        if (tl->pc == 1) {
            pdos_tl_step(tl, "woken", "T:0111", tl->why);
            tl->pc = 2;
            pdos_tl_wait_frames(tl, 3, "T:0112");
            return 1;
        }
        return 0;
    case 3:                                         /* due without a tune: never; with one: tick 90 */
        if (tl->pc == 0) {
            tl->pc = 1;
            pdos_tl_wait_due(tl, 5, "T:0120");
            pdos_tl_wakeable(tl);
            return 1;
        }
        if (tl->pc == 1) {
            pdos_tl_step(tl, "due_woken", "T:0121", tl->why);
            pdos_tl_tune(tl, 4, "T:0122");
            tl->pc = 2;
            pdos_tl_wait_due(tl, 90, "T:0123");
            return 1;
        }
        if (tl->pc == 2) {
            pdos_tl_step(tl, "due", "T:0124", (int32_t)pdos_tl_tick(tl));
            tl->pc = 3;
            pdos_tl_wait_key(tl, "T:0125");
            return 1;
        }
        pdos_tl_step(tl, "key", "T:0126", pdos_tl_getkey(tl, "T:0127"));
        return 0;
    default:                                        /* two waits in one resume */
        if (tl->pc == 0) {
            tl->pc = 1;
            pdos_tl_wait_frames(tl, 2, "T:0130");
            pdos_tl_wait_frames(tl, 4, "T:0131");
            return 1;
        }
        return 0;
    }
}

static void test_limits(PdosMach *m)
{
    PdosTl tl;
    PdosTlSession ses;
    uint32_t d0;
    pdos_tl_session_init(&ses);
    pdos_mach_reset(m);
    g_log_a.n = 0;

    g_mode = 0;
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    pdos_tl_bind(&tl, aux_prog, m, &ses, NULL);
    pdos_tl_set_log(&tl, log_sink, &g_log_a);
    pdos_tl_start(&tl, PDOS_SEQ_TEST, 1000u);
    CHECK(tl.state == PDOS_TL_DONE && pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u,
          "C.5.7: a program that sets no wait ends with PDOS_DIAG_SEQ");

    g_mode = 1;
    pdos_tl_bind(&tl, aux_prog, m, &ses, NULL);
    pdos_tl_start(&tl, PDOS_SEQ_TEST, 1000u);
    CHECK(tl.state == PDOS_TL_ABANDONED && pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 2u,
          "C.5.7: a runaway program (65,536 resumes in one run) is abandoned with PDOS_DIAG_SEQ");

    pdos_tl_wait_frames(&tl, 3, "T:0140");
    pdos_tl_cycle_stop(&tl, 1, "T:0141");
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 4u && tl.wait_kind == PDOS_W_NONE,
          "a helper called outside a program is refused and counted");

    g_mode = 2;
    g_log_a.n = 0;
    pdos_tl_bind(&tl, aux_prog, m, &ses, NULL);
    pdos_tl_set_log(&tl, log_sink, &g_log_a);
    pdos_tl_start(&tl, PDOS_SEQ_TEST, 1000u);
    pdos_tl_run(&tl, 50000000u);
    CHECK(tl.state == PDOS_TL_HOLD && tl.frame == pdos_frames_done(&tl.grid, 50000000u) && count_op(&g_log_a, "woken") == 0,
          "a hold never ends by time; the clock runs on");
    pdos_tl_key(&tl, 50000100u, 'K');
    CHECK(tl.state == PDOS_TL_HOLD, "a key does not end a hold");
    pdos_tl_run(&tl, 40000000u);
    CHECK(tl.now_us == 50000100u, "C.5.7: an older time is ignored");
    pdos_tl_wake(&tl, 60000000u);
    CHECK(op(&g_log_a, "woken", 0) != NULL && op(&g_log_a, "woken", 0)->us == 60000000u &&
              op(&g_log_a, "woken", 0)->arg == PDOS_WHY_WAKE && tl.state == PDOS_TL_RUN,
          "pdos_tl_wake ends the hold at its time");
    pdos_tl_run(&tl, 60000000u + 3u * 14268u);
    CHECK(tl.state == PDOS_TL_DONE && opf(&g_log_a, "end", 0) == pdos_frames_done(&tl.grid, 60000000u) + 3u,
          "after the wake, wait(3) and the end");

    g_mode = 3;
    g_log_a.n = 0;
    pdos_tl_bind(&tl, aux_prog, m, &ses, NULL);
    pdos_tl_set_log(&tl, log_sink, &g_log_a);
    pdos_tl_start(&tl, PDOS_SEQ_FX_FADE, 0u);
    pdos_tl_run(&tl, 100000000u);
    CHECK(tl.state == PDOS_TL_RUN && count_op(&g_log_a, "due_woken") == 0,
          "M12: a due tick without a tune never comes (the tick stays 0)");
    pdos_tl_wake(&tl, 100000000u);
    pdos_tl_run(&tl, 200000000u);
    CHECK(op(&g_log_a, "due", 0) != NULL &&
              op(&g_log_a, "due", 0)->frame == op(&g_log_a, "due_woken", 0)->frame + pdos_tick_frame(90u) &&
              op(&g_log_a, "due", 0)->arg == 90 && op(&g_log_a, "due", 0)->seq == PDOS_SEQ_FX_FADE,
          "a wakeable due wait; after a tune start the due tick 90 is 104 frames later (M7)");
    pdos_tl_key(&tl, 250000000u, 'Q');
    CHECK(op(&g_log_a, "key", 0) != NULL && op(&g_log_a, "key", 0)->arg == 'Q' && op(&g_log_a, "key", 0)->us == 250000000u &&
              tl.state == PDOS_TL_DONE,
          "a key wait ends at the key's arrival and the key is read");

    g_mode = 4;
    d0 = pdos_diag_count(PDOS_DIAG_SEQ);
    g_log_a.n = 0;
    pdos_tl_bind(&tl, aux_prog, m, &ses, NULL);
    pdos_tl_set_log(&tl, log_sink, &g_log_a);
    pdos_tl_start(&tl, PDOS_SEQ_TEST, 0u);
    pdos_tl_run(&tl, 10000000u);
    CHECK(pdos_diag_count(PDOS_DIAG_SEQ) == d0 + 1u && opf(&g_log_a, "end", 0) == 4u,
          "two waits in one resume: counted, the last one kept");
    CHECK(sizeof(PdosTl) < 2048u, "C.5.7: PdosTl is under 2 KB (%u bytes)", (unsigned)sizeof(PdosTl));
    CHECK(strcmp(pdos_diag_name(PDOS_DIAG_SEQ), "seq") == 0, "the diagnostic is named seq");
}

/* =========================================================================================================
 * Extension D4b2a: the intro, credits and logo program (present/dos/pdos_intro.c; C.6) on the real DOS
 * files of build\dosdata read through E's store.  C.15.1 item 2 (no key: every frame of C.6.3, strips
 * 4,040..4,119, slot steps 330 and 41, total 4,766, and the pixels of the pan, the credits and the logo
 * against the store's pictures), item 3 (keys at random instants in each phase, the reactions of C.6.4),
 * item 7's intro part (pdos_rand is never called), item 4 over the intro's 0..70 s and item 6's finish
 * (C.6.6).  The expected frames are the draft's C.6.3 table and the listing's column formula; the pixels
 * are compared with the pictures at run time: no DOS byte is held here.
 * ========================================================================================================= */
#define IT0 2000000ull                          /* the intro's t0 in these runs */
#define IEND 4766u                              /* C.6.3: dissolve ends, title box */
#define IOFF 4620u                              /* C.6.3: hold ends, cycles off */
#define IREV 4120u                              /* C.6.3: reveal ends, the hold's first test */
#define ILOGO 4040u                             /* C.6.3: logo wait ends, strip 0 */
#define IPAN 3912u                              /* C.6.3: loop B ends */
#define IAEND 1952u                             /* C.6.3: loop A ends */
#define IB 6720u                                /* O2:07DD: loop B's base 1A40h */

static PdosIntroCtx g_ictx;
static PdosIntroCtx g_ictx_b;
static Log g_ilog;
static Log g_ilog_b;
static uint8_t g_snap[PDOS_PAGE_BYTES];
static uint8_t g_snap_old[PDOS_PAGE_BYTES];

static uint64_t ius(uint32_t k)
{
    PdosGrid g;
    g.t0_us = IT0;
    return pdos_frame_us(&g, k);
}

static uint32_t ifr(uint64_t t)
{
    PdosGrid g;
    g.t0_us = IT0;
    return pdos_frames_done(&g, t);
}

static void intro_init(Inst *in, PdosMach *m, Log *log, PdosIntroCtx *ctx)
{
    memset(in->cached, 0, sizeof in->cached);
    in->m = m;
    in->log = log;
    log->n = 0;
    log->over = 0;
    pdos_mach_reset(m);
    pdos_tl_session_init(&in->ses);
    pdos_intro_bind(&in->tl, m, &in->ses, ctx);
    pdos_tl_set_log(&in->tl, log_sink, log);
}

/* the frame column x of loop A (b = 0) or B (b = 6,720) is drawn on without a key: the instant its
 * predecessor's wait returned, tick floor((21 (x - 1) + b) / 4) (O2:04A0, O2:07FD); loop A's column 0 at
 * frame 0, loop B's where loop A's last wait (x = 319) returned */
static uint32_t col_frame(uint32_t x, uint32_t b)
{
    if (x == 0u) {
        return b == 0u ? 0u : pdos_tick_frame((21u * 319u) / 4u);
    }
    return pdos_tick_frame((21u * (x - 1u) + b) / 4u);
}

/* the frame column x's wait returns on: the key test O2:04C1 / O2:082A */
static uint32_t wait_frame(uint32_t x, uint32_t b)
{
    return pdos_tick_frame((21u * x + b) / 4u);
}

static const PdosPic *ipic(int id)
{
    return pdos_pic(id);
}

static uint8_t pic_px(const PdosPic *p, int x, int y)
{
    return p->px[(size_t)y * PDOS_SCR_W + (size_t)x];
}

static uint8_t page_px(const PdosMach *m, int page, int x, int y)
{
    return m->page[page].px[(size_t)y * (size_t)m->page[page].stride + (size_t)x];
}

/* the DAC range lo..hi equals the logo palette after n steps of a slot set up on it (R:0000:0382,
 * R:0000:044A, direction +1) */
static int dac_rot_equal(const PdosDac *d, int lo, int hi, uint32_t n)
{
    PdosDac e;
    PdosCycle c;
    pdos_dac_clear(&e);
    pdos_dac_load_m0(&e, ipic(PDOS_F_LOGO_PIC));
    (void)pdos_cycle_setup(&c, &e, lo, hi);
    pdos_cycle_advance(&c, &e, 1, n);
    return memcmp(&d->v[lo][0], &e.v[lo][0], (size_t)(hi - lo + 1) * 3u) == 0;
}

/* pixels of page p that differ from the logo on black (rows 64..143 LOGO.PIC's, else 0) */
static uint32_t logo_screen_diff(const PdosMach *m, int p)
{
    const PdosPic *logo = ipic(PDOS_F_LOGO_PIC);
    uint32_t bad = 0u;
    int x;
    int y;
    for (y = 0; y < PDOS_SCR_H; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            uint8_t e = y >= 64 && y < 144 ? pic_px(logo, x, y) : 0u;
            bad += page_px(m, p, x, y) != e;
        }
    }
    return bad;
}

/* the screen after column x of loop A (b = 0) or B: rows 12..75 and 100..187 from the pictures (A: BIRTH0
 * columns 0..x-1 at 320-x, black left of it; B: BIRTH0 from column x at 0, BIRTH1 columns 0..x-1 at
 * 320-x), rows 0..11 and 188..199 black, rows 76..99 page 1's strip (SCENES 4.2): the differing pixels */
static uint32_t pan_diff(const PdosMach *m, int loop_b, int x)
{
    const PdosPic *b0 = ipic(PDOS_F_BIRTH0_PIC);
    const PdosPic *b1 = ipic(PDOS_F_BIRTH1_PIC);
    uint32_t bad = 0u;
    int c;
    int y;
    for (y = 0; y < PDOS_SCR_H; y++) {
        for (c = 0; c < PDOS_SCR_W; c++) {
            uint8_t e;
            if (y < 12 || y >= 188) {
                e = 0u;
            } else if (y >= 76 && y < 100) {
                e = page_px(m, 1, c, y + 100);
            } else {
                int py = y - 12;               /* screen 12..75 = picture 0..63, 100..187 = 88..175 */
                if (!loop_b) {
                    e = c >= 320 - x ? pic_px(b0, c - (320 - x), py) : 0u;
                } else {
                    e = c < 320 - x ? pic_px(b0, c + x, py) : pic_px(b1, c - (320 - x), py);
                }
            }
            bad += page_px(m, 0, c, y) != e;
        }
    }
    return bad;
}

/* page 1's strip (rows 176..199) after column x against the strip without text (A: black, BIRTH0 rows
 * 64..87 columns 0..x-1 at 320-x; B: BIRTH0 from column x, BIRTH1 columns 0..x-1 at 320-x): *diff the
 * pixels the text changed, *bad those not in the three credit colours 248, 250, 252 (O2:062F..0395) */
static void strip_diff(const PdosMach *m, int loop_b, int x, uint32_t *diff, uint32_t *bad)
{
    const PdosPic *b0 = ipic(PDOS_F_BIRTH0_PIC);
    const PdosPic *b1 = ipic(PDOS_F_BIRTH1_PIC);
    int c;
    int r;
    *diff = 0u;
    *bad = 0u;
    for (r = 0; r < 24; r++) {
        for (c = 0; c < PDOS_SCR_W; c++) {
            uint8_t e;
            uint8_t v = page_px(m, 1, c, 176 + r);
            if (!loop_b) {
                e = c >= 320 - x ? pic_px(b0, c - (320 - x), 64 + r) : 0u;
            } else {
                e = c < 320 - x ? pic_px(b0, c + x, 64 + r) : pic_px(b1, c - (320 - x), 64 + r);
            }
            if (v != e) {
                (*diff)++;
                *bad += v != 248u && v != 250u && v != 252u;
            }
        }
    }
}

/* page 1's strip after column x against one built independently on a scratch page: the strip without
 * text (as strip_diff), then record `line` (-1: none) drawn by R:0182:00B3 in font 5 three times, centred
 * on x 160: y 184 colour 252, y 182 colour 248, y 183 colour 250 (O2:0352..03AF, SCENES 4.3); returns the
 * pixels that differ */
static PdosSurf g_xs;
static uint32_t strip_exact(const PdosMach *m, int loop_b, int x, int line)
{
    const PdosPic *b0 = ipic(PDOS_F_BIRTH0_PIC);
    const PdosPic *b1 = ipic(PDOS_F_BIRTH1_PIC);
    uint32_t bad = 0u;
    int c;
    int r;
    if (g_xs.px == NULL) {
        pdos_surf_init(&g_xs, PDOS_SCR_W, PDOS_SCR_H, 1);
    }
    for (r = 0; r < 24; r++) {
        for (c = 0; c < PDOS_SCR_W; c++) {
            uint8_t e;
            if (!loop_b) {
                e = c >= 320 - x ? pic_px(b0, c - (320 - x), 64 + r) : 0u;
            } else {
                e = c < 320 - x ? pic_px(b0, c + x, 64 + r) : pic_px(b1, c - (320 - x), 64 + r);
            }
            g_xs.px[(176 + r) * PDOS_SCR_W + c] = e;
        }
    }
    if (line >= 0) {
        uint8_t buf[PDOS_TEXT_RECORD_MAX + 1u];
        uint32_t len = 0u;
        const uint8_t *rec = pdos_text_line(PDOS_F_CREDITS_TXT, (uint32_t)line, &len);
        PdosPort p;
        if (rec == NULL || len > PDOS_TEXT_RECORD_MAX) {
            return 1u;
        }
        memcpy(buf, rec, len);
        buf[len] = 0u;
        pdos_port_init(&p, &g_xs, 1);
        p.font = 5u;
        pdos_text_centred(&p, buf, 160, 184, 252u);
        pdos_text_centred(&p, buf, 160, 182, 248u);
        pdos_text_centred(&p, buf, 160, 183, 250u);
    }
    for (r = 176; r < 200; r++) {
        for (c = 0; c < PDOS_SCR_W; c++) {
            bad += g_xs.px[r * PDOS_SCR_W + c] != page_px(m, 1, c, r);
        }
    }
    return bad;
}

/* the CREDITS.TXT record is blank (spaces only): drawn without a pixel */
static int line_blank(uint32_t i)
{
    uint32_t len = 0u;
    uint32_t k;
    const uint8_t *r = pdos_text_line(PDOS_F_CREDITS_TXT, i, &len);
    for (k = 0u; r != NULL && k < len; k++) {
        if (r[k] != ' ') {
            return 0;
        }
    }
    return 1;
}

/* the record (0-based) the strip shows after column x of a loop, -1 none (the cues of SCENES 4.3) */
static int shown_line(int loop_b, int x)
{
    static const int a_col[] = {10, 70, 120, 170, 190, 210, 230, 250, 270, 290, 310};
    static const int b_col[] = {10, 30, 64, 84, 130, 150, 170, 190, 210, 230, 250, 270, 290};
    int i;
    int line = -1;
    if (!loop_b) {
        if ((x >= 50 && x < 70) || (x >= 160 && x < 170)) {
            return -1;
        }
        for (i = 0; i < 11; i++) {
            line = x >= a_col[i] ? i : line;
        }
        return line;
    }
    if ((x >= 50 && x < 64) || (x >= 116 && x < 130) || x >= 310) {
        return -1;
    }
    line = 10;                                  /* line 11 stays from loop A's last cue */
    for (i = 0; i < 13; i++) {
        line = x >= b_col[i] ? 11 + i : line;
    }
    return line;
}

/* ---- C.15.1 item 2: the intro without a key --------------------------------------------------------------- */
static void test_intro_nokey(PdosMach *m)
{
    /* C.6.3: the frames of the 24 credit lines and of the 5 clears */
    static const uint32_t line_f[24] = {54u, 422u, 727u, 1034u, 1157u, 1279u, 1402u, 1524u, 1647u, 1769u, 1892u, 2014u,
                                        2137u, 2344u, 2467u, 2749u, 2872u, 2994u, 3117u, 3239u, 3362u, 3484u, 3607u, 3729u};
    static const uint32_t clear_f[5] = {299u, 972u, 2259u, 2663u, 3852u};
    static const int samp_a[] = {1, 5, 10, 30, 49, 50, 60, 69, 70, 100, 120, 159, 160, 165, 170, 200, 250, 300, 310, 318, 319};
    static const int samp_b[] = {0, 5, 9, 10, 30, 49, 50, 60, 64, 100, 115, 116, 120, 130, 200, 290, 309, 310, 319};
    Inst in;
    PdosTl *tl = &in.tl;
    const PdosLogStep *s;
    uint32_t bad = 0u;
    uint32_t bad_pan = 0u;
    uint32_t bad_text = 0u;
    uint32_t bad_exact = 0u;
    uint32_t i;
    uint32_t x;
    uint32_t n;
    uint32_t d;
    uint32_t b;
    int k;

    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(tl, IT0);
    CHECK(tl->state == PDOS_TL_RUN && tl->seq == PDOS_SEQ_INTRO && tl->pc == PDOS_INTRO_PC_O2_04C1 &&
              tl->tune_frame == 0u && tl->tune == 3 && opf(&g_ilog, "column_a", 1) == 0u &&
              opf(&g_ilog, "column_a", 2) == PDOS_NONE,
          "C.6.1: the intro runs from t0, the tune S#1(3) at frame 0 (O2:0339); columns 0 and 1 at t0 (column 0's "
          "target is tick 0), loop A waiting for tick 5");
    CHECK(opf(&g_ilog, "prepare", 0) == 0u && opf(&g_ilog, "cycle_setup", 0) == 0u && count_op(&g_ilog, "cycle_start") == 3 &&
              tl->slot[0].running && tl->slot[0].rate == 14u && !tl->slot[1].running && !tl->slot[2].running,
          "C.6.1: the preparation at t0; slot 1 (146..152, rate 14) set up and started, slots 2, 3 started with rate 0");
    CHECK(pdos_text_count(PDOS_F_CREDITS_TXT) == 24u, "CREDITS.TXT has 24 records (FORMATS 3.5)");
    CHECK(logo_screen_diff(m, 0) != 0u && pan_diff(m, 0, 1) == 0u,
          "frame 0: the screen is black (O2:01E0, 02DC) but for column 1 of the pan");

    /* the pan: the screen and the strip after sample columns, against the pictures */
    for (k = 0; k < (int)(sizeof samp_a / sizeof samp_a[0]); k++) {
        int line = shown_line(0, samp_a[k]);
        pdos_tl_run(tl, ius(col_frame((uint32_t)samp_a[k], 0u)));
        bad_pan += pan_diff(m, 0, samp_a[k]);
        strip_diff(m, 0, samp_a[k], &d, &b);
        bad_text += b;
        bad_exact += strip_exact(m, 0, samp_a[k], line);
        if ((line < 0 && d != 0u) || (line >= 0 && d == 0u && !line_blank((uint32_t)line))) {
            bad_text++;
            printf("  loop A column %d: line %d, %u text pixels\n", samp_a[k], line + 1, d);
        }
    }
    for (k = 0; k < (int)(sizeof samp_b / sizeof samp_b[0]); k++) {
        int line = shown_line(1, samp_b[k]);
        pdos_tl_run(tl, ius(col_frame((uint32_t)samp_b[k], IB)));
        bad_pan += pan_diff(m, 1, samp_b[k]);
        strip_diff(m, 1, samp_b[k], &d, &b);
        bad_text += b;
        bad_exact += strip_exact(m, 1, samp_b[k], line);
        if ((line < 0 && d != 0u) || (line >= 0 && d == 0u && !line_blank((uint32_t)line))) {
            bad_text++;
            printf("  loop B column %d: line %d, %u text pixels\n", samp_b[k], line + 1, d);
        }
    }
    CHECK(bad_pan == 0u, "SCENES 4.2: the screen after %u sample columns of loops A and B equals BIRTH0/BIRTH1 as panned "
                         "(%u pixels differ)",
          (unsigned)(sizeof samp_a / sizeof samp_a[0] + sizeof samp_b / sizeof samp_b[0]), bad_pan);
    CHECK(bad_text == 0u, "SCENES 4.3: the strip holds the shown credit in colours 248, 250, 252 only, nothing between "
                          "the lines (%u faults)",
          bad_text);
    CHECK(bad_exact == 0u, "O2:0352..03AF: the strip equals one built on a scratch page (the line in font 5 centred on "
                           "160 at y 184/182/183 in 252/248/250) at every sample column (%u pixels differ)",
          bad_exact);
    CHECK(m->cur->font == 5u, "O2:052C: the screen port's font is 5 during the credits");

    /* the logo: the pan's last screen, then the sprite on page 1 and the reveal strip by strip */
    pdos_tl_run(tl, ius(ILOGO - 1u));
    memcpy(g_snap, m->page[0].px, PDOS_PAGE_BYTES);
    CHECK(pan_diff(m, 1, 319) == 0u, "frame 4,039: the pan's last column (B, 319) is still shown");
    pdos_tl_run(tl, ius(ILOGO));
    {
        const PdosPic *logo = ipic(PDOS_F_LOGO_PIC);
        uint32_t bp1 = 0u;
        int y;
        int c;
        for (y = 0; y < PDOS_SCR_H; y++) {
            for (c = 0; c < PDOS_SCR_W; c++) {
                uint8_t sp = y >= 64 && y < 144 ? pic_px(logo, c, y) : 0u;
                uint8_t e = sp != 0u ? sp : g_snap[y * PDOS_SCR_W + c];
                bp1 += page_px(m, 1, c, y) != e;
            }
        }
        CHECK(bp1 == 0u, "O2:0A53..0A81: page 1 = the screen with the logo sprite (LOGO.PIC rows 64..143, 0 transparent) "
                         "at (0, 64) (%u differ)",
              bp1);
    }
    pdos_tl_run(tl, ius(ILOGO + 20u));
    {
        uint32_t left = 0u;
        uint32_t right = 0u;
        int y;
        int c;
        for (y = 0; y < PDOS_SCR_H; y++) {
            for (c = 0; c < PDOS_SCR_W; c++) {
                uint8_t v = page_px(m, 0, c, y);
                if (y >= 64 && y < 144 && c < 84) {
                    left += v != page_px(m, 1, c, y);
                } else {
                    right += v != g_snap[y * PDOS_SCR_W + c];
                }
            }
        }
        CHECK(left == 0u && right == 0u, "O2:0AB9..0AD7: at frame 4,060 strips 0..20 (x 0..83, rows 64..143) are page 1's, "
                                         "the rest unchanged (%u, %u differ)",
              left, right);
    }
    pdos_tl_run(tl, ius(IREV));
    CHECK(memcmp(&m->page[0].px[64 * PDOS_SCR_W], &m->page[1].px[64 * PDOS_SCR_W], 80u * PDOS_SCR_W) == 0,
          "frame 4,120: the reveal is complete (rows 64..143 of the screen are page 1's)");

    /* slot steps: slot 1 started at 0, slot 4 at 4,040, both rate 14, stopped at 4,620 (P10) */
    pdos_tl_run(tl, ius(4613u));
    k = dac_rot_equal(&m->dac, 146, 152, 4613u / 14u) && dac_rot_equal(&m->dac, 224, 239, 40u);
    pdos_tl_run(tl, ius(4614u));
    k = k && dac_rot_equal(&m->dac, 224, 239, 41u) && dac_rot_equal(&m->dac, 146, 152, 329u);
    pdos_tl_run(tl, ius(IOFF - 1u));
    k = k && dac_rot_equal(&m->dac, 146, 152, 329u);
    memcpy(g_snap_old, m->page[0].px, PDOS_PAGE_BYTES);
    pdos_tl_run(tl, ius(IOFF));
    k = k && dac_rot_equal(&m->dac, 146, 152, 330u) && dac_rot_equal(&m->dac, 224, 239, 41u);
    CHECK(k, "P10: slot 1 makes its 330th step on frame 4,620, slot 4 its 41st on 4,614 (DAC 146..152, 224..239)");
    CHECK(logo_screen_diff(m, 1) == 0u, "O2:0B52..0B7B: page 1 = the logo on black when the dissolve starts");
    pdos_tl_run(tl, ius(IOFF + 73u));
    {
        uint32_t odd = 0u;
        uint32_t newer = 0u;
        for (i = 0u; i < PDOS_PAGE_BYTES; i++) {
            uint8_t v = m->page[0].px[i];
            odd += v != g_snap_old[i] && v != m->page[1].px[i];
            newer += v == m->page[1].px[i] && v != g_snap_old[i];
        }
        CHECK(odd == 0u && newer > 0u && logo_screen_diff(m, 0) != 0u,
              "G#10: half-way (frame 4,693) every pixel is the old screen's or page 1's, some of each (%u odd)", odd);
    }
    pdos_tl_run(tl, ius(IOFF + 140u));
    k = dac_rot_equal(&m->dac, 146, 152, 330u) && dac_rot_equal(&m->dac, 224, 239, 41u);
    pdos_tl_run(tl, ius(IEND - 1u));
    CHECK(tl->state == PDOS_TL_RUN && !pdos_intro_at_title(tl), "frame 4,765: the dissolve still runs");
    pdos_tl_run(tl, ius(IEND) + 5000000u);
    k = k && dac_rot_equal(&m->dac, 146, 152, 330u) && dac_rot_equal(&m->dac, 224, 239, 41u);
    CHECK(k, "P10: the slots stay stopped (slot 1: 330 steps, slot 4: 41) through the dissolve and after (O2:0B40)");

    /* the end: the hand-over at frame 4,766 */
    CHECK(tl->state == PDOS_TL_DONE && pdos_intro_at_title(tl) && tl->pc == PDOS_INTRO_PC_TITLE &&
              tl->v.intro.f_title == IEND && pdos_intro_preselect(tl) == PDOS_INTRO_PRE_KEY,
          "C.6.3: the intro hands over to the title menu R:01A8:0486 at frame 4,766 with DGROUP:6B32 = -1 (O2:0B20)");
    CHECK(ius(IEND) - IT0 == 68000007u && ius(54u) - IT0 == 770458u, "C.6.3: 68.000 s and 0.770 s from t0");
    CHECK(logo_screen_diff(m, 0) == 0u && memcmp(m->page[0].px, m->page[1].px, PDOS_PAGE_BYTES) == 0 && m->cur->font == 1u,
          "O2:0B93..0BC2: the screen = page 1 = the logo on black, font 1");
    CHECK(tl->v.intro.f_logo == ILOGO && tl->v.intro.f_off == IOFF, "the logo slot started at 4,040, cycles off at 4,620");

    /* the step log: C.6.3's frames */
    bad = 0u;
    for (i = 0u; i < 24u; i++) {
        s = op(&g_ilog, "line", (int)i);
        if (s == NULL || s->frame != line_f[i] || s->arg != (int32_t)(i + 1u)) {
            bad++;
            printf("  line %u: frame %u (C.6.3: %u)\n", i + 1u, s != NULL ? s->frame : 0u, line_f[i]);
        }
    }
    CHECK(bad == 0u && count_op(&g_ilog, "line") == 24, "C.6.3: the 24 credit lines on frames 54 .. 3,729 (%u differ)", bad);
    bad = 0u;
    for (i = 0u; i < 5u; i++) {
        bad += opf(&g_ilog, "clear", (int)i) != clear_f[i];
    }
    CHECK(bad == 0u && count_op(&g_ilog, "clear") == 5, "C.6.3: the clears on frames 299, 972, 2,259, 2,663, 3,852");
    CHECK(opf(&g_ilog, "font", 0) == line_f[0], "O2:052C: font 5 with line 1");
    s = op(&g_ilog, "loop_a_end", 0);
    CHECK(s != NULL && s->frame == IAEND && s->arg == 320, "C.6.3: loop A ends on frame 1,952");
    s = op(&g_ilog, "loop_b_end", 0);
    CHECK(s != NULL && s->frame == IPAN && s->arg == 320, "C.6.3: loop B ends on frame 3,912");
    bad = 0u;
    for (x = 0u; x < 320u; x++) {
        const PdosLogStep *a = op(&g_ilog, "column_a", (int)x);
        const PdosLogStep *bb = op(&g_ilog, "column_b", (int)x);
        bad += a == NULL || a->frame != col_frame(x, 0u) || a->arg != (int32_t)x;
        bad += bb == NULL || bb->frame != col_frame(x, IB) || bb->arg != (int32_t)x;
    }
    CHECK(bad == 0u && count_op(&g_ilog, "column_a") == 320 && count_op(&g_ilog, "column_b") == 320,
          "O2:04A0, O2:07FD: column x on the tick floor((21 (x - 1) + b) / 4), b = 0 and 6,720, all 640 columns (%u differ)",
          bad);
    bad = 0u;
    for (x = 0u; x < 320u; x++) {
        uint32_t tk = (4u * pdos_ticks_after(col_frame(x, 0u)) + 3u) / 21u + 1u;
        bad += x > 0u && (tk < 319u ? tk : 319u) != x;
    }
    CHECK(bad == 0u, "C.6.3: the column shown at tick S in loop A is min(319, 1 + floor((4S + 3) / 21)) (%u differ)", bad);
    CHECK(count_op(&g_ilog, "catch_up") == 0, "M9: the catch-up never fires (O2:049D, O2:07FA)");
    s = op(&g_ilog, "preselect", 0);
    CHECK(s != NULL && s->frame == IPAN && s->arg == PDOS_INTRO_PRE_NONE && count_op(&g_ilog, "getkey") == 0,
          "O2:09D7: no key at the end of the pan (DGROUP:6B32 = -2), the logo path");
    s = op(&g_ilog, "wait_tick", 320);
    CHECK(s != NULL && s->frame == IPAN && s->arg == 3463 && opf(&g_ilog, "logo", 0) == ILOGO,
          "O2:0A19: the logo wait (tick >= 3,463) from 3,912 to 4,040");
    bad = 0u;
    for (i = 0u; i < 80u; i++) {
        s = op(&g_ilog, "strip", (int)i);
        bad += s == NULL || s->frame != ILOGO + i || s->arg != (int32_t)i;
    }
    CHECK(bad == 0u && count_op(&g_ilog, "strip") == 80, "C.6.3: the 80 strips on frames 4,040 .. 4,119 (%u differ)", bad);
    s = op(&g_ilog, "flush", 0);
    CHECK(opf(&g_ilog, "wait_key_step", 0) == IREV && s != NULL && s->frame == IOFF && s->arg == 0 &&
              opf(&g_ilog, "preselect", 1) == IOFF,
          "C.6.3: the hold from 4,120 to 4,620 (100 x wait(5)), then the flush and DGROUP:6B32 = -1");
    bad = 0u;
    for (i = 0u; i < 4u; i++) {
        s = op(&g_ilog, "cycle_stop", (int)i);
        bad += s == NULL || s->frame != IOFF || s->arg != (int32_t)(i + 1u);
    }
    CHECK(bad == 0u && opf(&g_ilog, "dissolve", 0) == IOFF && opf(&g_ilog, "show", 0) == IEND &&
              opf(&g_ilog, "title", 0) == IEND && opf(&g_ilog, "end", 0) == IEND,
          "C.6.3: cycles off (slots 1..4) and G#10(1, 20) on 4,620; the show and the hand-over on 4,766");
    n = (uint32_t)(count_op(&g_ilog, "wait") + count_op(&g_ilog, "wait_tick") + count_op(&g_ilog, "wait_tick_key") +
                   count_op(&g_ilog, "wait_key_step") + count_op(&g_ilog, "dissolve"));
    CHECK(n == 723u && !g_ilog.over, "C.5.7: 723 waits in the whole intro (640 columns, logo, 80 strips, hold, dissolve)");
    dump_log(&g_ilog, "timeline-intro-steps.txt");
}

/* ---- C.15.1 item 3: keys at random instants in each phase ----------------------------------------------------- */
enum { PH_A = 0, PH_B, PH_LOGO, PH_HOLD, PH_DIS, PH_COUNT };

static int pre_of(int code)
{
    switch (code) {
    case 'N':
    case 'n':
        return 0;
    case 'L':
    case 'l':
        return 1;
    case 'E':
    case 'e':
        return 2;
    case 'C':
    case 'c':
        return 3;
    default:
        return PDOS_INTRO_PRE_KEY;
    }
}

/* one run with a key at t; returns the number of failed expectations (printed once per run) */
static int skip_run(PdosMach *m, int ph, uint64_t t, int code)
{
    Inst in;
    PdosTl *tl = &in.tl;
    const PdosLogStep *s;
    uint32_t off;
    uint32_t n4 = 0u;
    int pre = PDOS_INTRO_PRE_KEY;
    int fails = 0;
    int ca = 320;
    int cb = 320;
    int strips = 80;
    int flushed = 1;
    uint32_t x;
    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(tl, IT0);
    pdos_tl_run(tl, t - (t - IT0) / 3u);
    pdos_tl_key(tl, t, code);
    pdos_tl_run(tl, ius(IEND + 200u));
    switch (ph) {
    case PH_A:                                  /* the first key test after the key ends loop A */
        for (x = 0u; x < 320u && ius(wait_frame(x, 0u)) <= t; x++) {
        }
        off = wait_frame(x, 0u);
        ca = (int)x + 1;
        cb = 1;
        strips = 0;
        flushed = -1;
        pre = pre_of(code);
        s = op(&g_ilog, "loop_a_end", 0);
        fails += s == NULL || s->frame != off || s->arg != PDOS_INTRO_KEY_END + 1;
        s = op(&g_ilog, "loop_b_end", 0);
        fails += s == NULL || s->frame != off || s->arg != PDOS_INTRO_KEY_END + 1;
        break;
    case PH_B:                                  /* loop B's wait polls kbhit: it ends at the key */
        off = ifr(t);
        for (x = 0u; x < 319u && ius(col_frame(x + 1u, IB)) <= t; x++) {
        }
        cb = (int)x + 1;
        strips = 0;
        flushed = -1;
        pre = pre_of(code);
        s = op(&g_ilog, "loop_b_end", 0);
        fails += s == NULL || s->us != t || s->arg != PDOS_INTRO_KEY_END + 1;
        break;
    case PH_LOGO:                               /* seen by the hold's first test, frame 4,120 */
        off = IREV;
        n4 = (IREV - ILOGO) / 14u;
        break;
    case PH_HOLD:                               /* the next 5-frame test after the key, else the end */
        for (off = IREV + 5u; off < IOFF && ius(off) <= t; off += 5u) {
        }
        n4 = (off - ILOGO) / 14u;
        break;
    default:                                    /* the dissolve: no effect; the key stays pending */
        off = IOFF;
        n4 = 41u;
        flushed = 0;
        fails += !pdos_tl_kbhit(tl);
        break;
    }
    fails += count_op(&g_ilog, "column_a") != ca;
    fails += count_op(&g_ilog, "column_b") != cb;
    fails += count_op(&g_ilog, "strip") != strips;
    fails += count_op(&g_ilog, "getkey") != (flushed < 0 ? 1 : 0);
    s = op(&g_ilog, "flush", 0);
    fails += flushed < 0 ? s != NULL : (s == NULL || s->frame != off || s->arg != flushed);
    for (x = 0u; x < 4u; x++) {
        fails += opf(&g_ilog, "cycle_stop", (int)x) != off;
    }
    fails += opf(&g_ilog, "dissolve", 0) != off;
    fails += opf(&g_ilog, "title", 0) != off + 146u;
    fails += !pdos_intro_at_title(tl) || pdos_intro_preselect(tl) != pre;
    fails += tl->v.intro.f_off != off || tl->v.intro.f_title != off + 146u;
    fails += !dac_rot_equal(&m->dac, 146, 152, off / 14u) || !dac_rot_equal(&m->dac, 224, 239, n4);
    fails += logo_screen_diff(m, 0) != 0u;
    if (fails != 0) {
        printf("  skip phase %d key %d at frame %u (+%llu us): %d faults; cycles off %u (expected %u), title %u\n", ph,
               code, ifr(t), (unsigned long long)(t - ius(ifr(t))), fails, opf(&g_ilog, "cycle_stop", 0), off,
               opf(&g_ilog, "title", 0));
    }
    return fails;
}

static void test_intro_skips(PdosMach *m)
{
    static const int codes[] = {'N', 'n', 'L', 'l', 'E', 'e', 'C', 'c', PDOS_KEY_ANY, 'X', 'q'};
    /* the phases' instants: [lo, hi) */
    const uint64_t lo[PH_COUNT] = {IT0 + 1u, ius(IAEND), ius(IPAN), ius(IREV), ius(IOFF)};
    const uint64_t hi[PH_COUNT] = {ius(IAEND), ius(IPAN), ius(IREV), ius(IOFF), ius(IEND)};
    int runs[PH_COUNT];
    int bad[PH_COUNT];
    int ph;
    int r;
    int fails;
    Inst in;
    memset(runs, 0, sizeof runs);
    memset(bad, 0, sizeof bad);
    for (ph = 0; ph < PH_COUNT; ph++) {
        uint64_t edge[8];
        int ne = 0;
        /* the boundaries: each phase's first and last microsecond, and test instants */
        edge[ne++] = lo[ph];
        edge[ne++] = hi[ph] - 1u;
        if (ph == PH_A) {
            edge[ne++] = ius(wait_frame(100u, 0u));      /* exactly at a key test: the next test sees it */
            edge[ne++] = ius(wait_frame(100u, 0u)) - 1u; /* one microsecond before: this test */
        } else if (ph == PH_B) {
            edge[ne++] = ius(col_frame(200u, IB));
            edge[ne++] = ius(col_frame(200u, IB)) - 1u;
        } else if (ph == PH_HOLD) {
            edge[ne++] = ius(IREV + 5u);                 /* at test 1: seen by test 2 */
            edge[ne++] = ius(IREV + 5u) - 1u;
            edge[ne++] = ius(IOFF - 5u);                 /* at the last test (99): not seen; the hold ends at 4,620 */
        }
        for (r = 0; r < ne + 6; r++) {
            uint64_t t = r < ne ? edge[r] : lo[ph] + rnd_below(hi[ph] - lo[ph]);
            int code = codes[rnd32() % (uint32_t)(sizeof codes / sizeof codes[0])];
            fails = skip_run(m, ph, t, code);
            runs[ph]++;
            bad[ph] += fails != 0;
        }
    }
    CHECK(bad[PH_A] == 0, "C.6.4 loop A: %d keys end the loop at the next column test (O2:04C1), loop B's column 0 at once, "
                          "the shortcut read at O2:09EC, cycles off, the dissolve, the title 146 frames later (%d runs fail)",
          runs[PH_A], bad[PH_A]);
    CHECK(bad[PH_B] == 0, "C.6.4 loop B: %d keys end the loop at their own instant (O2:07FD polls kbhit), shortcut, cycles "
                          "off, dissolve (%d fail)",
          runs[PH_B], bad[PH_B]);
    CHECK(bad[PH_LOGO] == 0, "C.6.4 logo wait and reveal: %d keys end the hold at its first test (4,120), flushed, "
                             "DGROUP:6B32 = -1, cycles off with slot 4's 5 steps (%d fail)",
          runs[PH_LOGO], bad[PH_LOGO]);
    CHECK(bad[PH_HOLD] == 0, "C.6.4 hold: %d keys end it at the next 5-frame test (4,120 + 5i), flushed, cycles off (%d fail)",
          runs[PH_HOLD], bad[PH_HOLD]);
    CHECK(bad[PH_DIS] == 0, "C.6.4 dissolve: %d keys change nothing; the title at 4,766 with the key still pending (%d fail)",
          runs[PH_DIS], bad[PH_DIS]);

    /* a shortcut counts only when it arrived before the end of loop B (frame 3,912) */
    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(&in.tl, IT0);
    pdos_tl_key(&in.tl, ius(IPAN) - 1u, 'L');
    pdos_tl_run(&in.tl, ius(IEND));
    fails = pdos_intro_preselect(&in.tl) != 1 || opf(&g_ilog, "title", 0) != IPAN - 1u + 146u;
    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(&in.tl, IT0);
    pdos_tl_key(&in.tl, ius(IPAN), 'L');
    pdos_tl_run(&in.tl, ius(IEND));
    fails += pdos_intro_preselect(&in.tl) != PDOS_INTRO_PRE_KEY || opf(&g_ilog, "title", 0) != IREV + 146u ||
             count_op(&g_ilog, "getkey") != 0;
    CHECK(fails == 0, "C.6.4: 'L' one microsecond before frame 3,912 preselects item 1 (O2:0A25); at 3,912 itself it "
                      "only ends the hold (6B32 = -1)");

    /* two keys in loop A: the first is read at O2:09EC, the second stays pending through the logo-less path */
    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(&in.tl, IT0);
    pdos_tl_key(&in.tl, ius(500u), 'c');
    pdos_tl_key(&in.tl, ius(501u), 'N');
    pdos_tl_run(&in.tl, ius(IEND));
    CHECK(pdos_intro_preselect(&in.tl) == 3 && in.tl.nkeys == 1u && in.tl.keyq_code[0] == 'N' &&
              pdos_intro_at_title(&in.tl),
          "two keys in the pan: the first ('c') preselects item 3, the second stays pending for the title box");
}

/* ---- C.6.6 and C.15.1 item 6 on the intro: finish and abandon -------------------------------------------------- */
static void test_intro_finish(PdosMach *m)
{
    Inst in;
    PdosTl *tl = &in.tl;
    uint64_t t = ius(IOFF + 40u) + 1234u;
    uint32_t f;
    uint32_t g;
    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(tl, IT0);
    pdos_tl_finish(tl, t);
    CHECK(tl->state == PDOS_TL_ABANDONED && pdos_intro_at_title(tl) && logo_screen_diff(m, 0) == 0u &&
              memcmp(m->page[0].px, m->page[1].px, PDOS_PAGE_BYTES) == 0,
          "C.6.6: finish in the dissolve completes it at once; the show runs and the program hands over");
    CHECK(op(&g_ilog, "show", 0) != NULL && op(&g_ilog, "show", 0)->us == t && opf(&g_ilog, "title", 0) == IOFF + 40u &&
              count_op(&g_ilog, "tail") == 1 && count_op(&g_ilog, "finish") == 1,
          "C.6.6: the show and the hand-over at the finish instant (frame 4,660)");
    g = m->page[0].gen;
    f = m->dac.gen;
    pdos_tl_run(tl, ius(IEND + 100u));
    CHECK(m->page[0].gen == g && m->dac.gen == f && opf(&g_ilog, "title", 1) == PDOS_NONE,
          "after the finish nothing changes any more");

    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(tl, IT0);
    pdos_tl_abandon(tl, t);
    CHECK(tl->state == PDOS_TL_ABANDONED && !pdos_intro_at_title(tl) && logo_screen_diff(m, 0) != 0u &&
              op(&g_ilog, "show", 0) == NULL,
          "abandon in the dissolve stops it half-way: no show, no hand-over");

    intro_init(&in, m, &g_ilog, &g_ictx);
    pdos_intro_start(tl, IT0);
    t = ius(1000u) + 77u;
    pdos_tl_run(tl, t);
    memcpy(g_snap, m->page[0].px, PDOS_PAGE_BYTES);
    pdos_tl_finish(tl, t);
    g = m->dac.gen;
    pdos_tl_run(tl, ius(IEND + 100u));
    CHECK(tl->state == PDOS_TL_ABANDONED && !pdos_intro_at_title(tl) && count_op(&g_ilog, "tail") == 0 &&
              memcmp(g_snap, m->page[0].px, PDOS_PAGE_BYTES) == 0 && m->dac.gen == g &&
              dac_rot_equal(&m->dac, 146, 152, 1000u / 14u),
          "finish in the pan is a plain stop: the pan and slot 1 (71 steps) freeze, no tail (C.5.2: only the dissolve)");
}

/* ---- C.15.1 item 4 over the intro: random tick partitions of 0..72 s ------------------------------------------- */
#define ISAMP 400
#define IPART 12
static uint64_t g_isamp[ISAMP];
static uint64_t g_iref[ISAMP];

/* events: start, the key, the samples, and (random_ticks) ticks of 1 us .. 1 s over the span */
static int intro_events(uint64_t key_t, int random_ticks, Ev *ev, int cap)
{
    int n = 0;
    int i;
    uint64_t t = IT0;
    ev[n].t = IT0;
    ev[n].kind = EV_START;
    ev[n++].arg = 0;
    if (key_t != 0u) {
        ev[n].t = key_t;
        ev[n].kind = EV_KEY;
        ev[n++].arg = 0;
    }
    for (i = 0; i < ISAMP; i++) {
        ev[n].t = g_isamp[i];
        ev[n].kind = EV_SAMPLE;
        ev[n++].arg = i;
    }
    while (random_ticks && n < cap) {
        t += rnd_tick();
        if (t > ius(IEND + 300u)) {
            break;
        }
        ev[n].t = t;
        ev[n].kind = EV_TICK;
        ev[n++].arg = 0;
    }
    qsort(ev, (size_t)n, sizeof ev[0], ev_cmp);
    return n;
}

static int intro_run_events(Inst *in, const Ev *ev, int nev, uint64_t *hashes, int compare)
{
    int i;
    int bad = 0;
    for (i = 0; i < nev; i++) {
        switch (ev[i].kind) {
        case EV_START:
            pdos_intro_start(&in->tl, ev[i].t);
            break;
        case EV_KEY:
            pdos_tl_key(&in->tl, ev[i].t, 'E');
            break;
        default:
            pdos_tl_run(&in->tl, ev[i].t);
            break;
        }
        if (ev[i].kind == EV_SAMPLE) {
            uint64_t h = mach_hash(in);
            if (!compare) {
                hashes[ev[i].arg] = h;
            } else {
                bad += h != hashes[ev[i].arg];
            }
        }
    }
    return bad;
}

static void test_intro_partitions(PdosMach *m, double *secs)
{
    const uint64_t keys[3] = {0u, ius(800u) + rnd_below(14000u), ius(4300u) + rnd_below(14000u)};
    Inst in;
    int sc;
    int p;
    int bad_logs = 0;
    int bad_hash = 0;
    int parts = 0;
    clock_t c0 = clock();
    for (sc = 0; sc < 3; sc++) {
        int i;
        int nev;
        int at = 0;
        for (i = 0; i < ISAMP; i++) {
            if (i < ISAMP / 2) {
                g_isamp[i] = ius((uint32_t)rnd_below(IEND + 200u)) - (rnd32() & 1u);
            } else {
                g_isamp[i] = IT0 + rnd_below(ius(IEND + 200u) - IT0);
            }
        }
        if (keys[sc] != 0u) {
            g_isamp[0] = keys[sc];
            g_isamp[1] = keys[sc] + 1u;
        }
        nev = intro_events(keys[sc], 0, g_ev, EV_CAP);
        intro_init(&in, m, &g_ilog, &g_ictx);
        (void)intro_run_events(&in, g_ev, nev, g_iref, 0);
        for (p = 0; p < IPART / 3; p++) {
            nev = intro_events(keys[sc], 1, g_ev, EV_CAP);
            intro_init(&in, m, &g_ilog_b, &g_ictx_b);
            if (intro_run_events(&in, g_ev, nev, g_iref, 1) != 0) {
                bad_hash++;
            }
            if (!log_equal(&g_ilog, &g_ilog_b, &at)) {
                bad_logs++;
                printf("  intro scenario %d partition %d: step logs differ at %d\n", sc, p, at);
            }
            parts++;
        }
    }
    *secs = (double)(clock() - c0) / (double)CLOCKS_PER_SEC;
    CHECK(bad_logs == 0 && bad_hash == 0, "C.5.3 on the intro: %d random tick partitions of 0..72 s (no key, a key in "
                                          "loop A, a key in the hold): identical step logs and machines at %d samples "
                                          "(%d logs, %d hash runs differ)",
          parts, ISAMP, bad_logs, bad_hash);
}

/* ---- the whole D4b2a section -------------------------------------------------------------------------------------- */
static void test_intro(PdosMach *m, const char *dosdir, double *psecs)
{
    uint32_t r0;
    uint32_t r1;
    PdosRand rr;
    *psecs = 0.0;
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        return;
    }
    pdos_glyph_fonts(NULL);
    r0 = pdos_rand_calls();
    test_intro_nokey(m);
    test_intro_skips(m);
    test_intro_finish(m);
    test_intro_partitions(m, psecs);
    r1 = pdos_rand_calls();
    pdos_srand(&rr, 1u);
    CHECK(r1 == r0 && pdos_rand_calls() == r1 + 1u,
          "C.15.1 item 7: the intro program never calls the DOS generator in any run above (pdos_rand_calls unchanged; "
          "the counter counts)");
    if (g_xs.px != NULL) {
        pdos_surf_free(&g_xs);
    }
    pdos_mach_reset(m);
    pdos_assets_close();
}

/* ---- D4b3: Birth (C.8; C.15.1 items 5, 7, and 4 on Birth) ------------------------------------------------
 * The runs drive pdos_birth.c directly on the machine with its own session and context.  The checks read
 * the step log back (C.5.4) and compare it with the listing's contract (pdos_birth.h, C.8.2, C.8.3,
 * TIMING 5.5): every event's frames from its waits, the due value from the schedule formula on the
 * store's BIRTH_SCHEDULE and STORY.TXT (read at run time), the next event at the due tick (M7, M12). */
#define BT0 3000000ull                          /* Birth's t0 in these runs */
#define B_POST 30u                              /* R:01A8:0840: 5 fade steps x 6 frames (M5) */
#define B_END_WAIT 180u                         /* O7:1B70: wait(180) at the end of the file */
#define B_RUN 20000u                            /* frames run: the story is about 8,700 */
#define BEV_MAX 128

typedef struct BEv {
    uint32_t f;                                 /* the `event` step's frame (O7:18C4) */
    uint32_t end;                               /* the frame of its `due` or `story_end` step */
    int kind;                                   /* 1 a text line, 0 a picture line, -1 the end of the file */
    int rec;                                    /* the STORY.TXT record (0-based), -1 at the end */
    int pic;                                    /* the picture's number */
    int lines;                                  /* the lines shown before it (the `event` argument) */
    int32_t due;                                /* the `due` value */
    int dim;                                    /* the dim step ran */
    int skip;                                   /* a `skip` step ended it */
} BEv;

static PdosBirthCtx g_bc;
static Log g_blog;
static Log g_blog_b;
static BEv g_bev[BEV_MAX];
static int g_nbev;
static uint32_t g_bf_end = PDOS_NONE;          /* the story's end in the run with the world done */
static uint32_t g_btune = PDOS_NONE;
static uint64_t g_bsamp[ISAMP];

static uint64_t bus(uint32_t k)
{
    PdosGrid g;
    g.t0_us = BT0;
    return pdos_frame_us(&g, k);
}

static void birth_init(Inst *in, PdosMach *m, Log *log, int world_done, int measured)
{
    memset(in->cached, 0, sizeof in->cached);
    in->m = m;
    in->log = log;
    log->n = 0;
    log->over = 0;
    pdos_mach_reset(m);
    pdos_tl_session_init(&in->ses);
    in->ses.fade_measured = (uint8_t)measured;
    memset(&g_bc, 0, sizeof g_bc);
    g_bc.world_done = (uint8_t)world_done;
    pdos_birth_bind(&in->tl, m, &in->ses, &g_bc);
    pdos_tl_set_log(&in->tl, log_sink, log);
}

/* strlen of a STORY.TXT record as fscanf's %[^\n] leaves it in DGROUP:BA06 */
static uint32_t rec_len(uint32_t i)
{
    uint32_t len = 0u;
    uint32_t n = 0u;
    const uint8_t *r = pdos_text_line(PDOS_F_STORY_TXT, i, &len);
    while (r != NULL && n < len && n < 255u && r[n] != 0u) {
        n++;
    }
    return n;
}

/* strlen of DGROUP:BA06 after picture n: the fade target BIRTHn.PAL (6-bit DAC values) up to its first
 * zero (TIMING 3.5) */
static uint32_t pal_len(int n)
{
    PdosDac d;
    const PdosPic *p = (n >= 0 && n <= 8) ? pdos_pic(PDOS_F_BIRTH0_PAL + n) : NULL;
    const uint8_t *b = &d.v[0][0];
    uint32_t k = 0u;
    memset(&d, 0, sizeof d);
    if (p != NULL) {
        pdos_dac_from_m0(&d, p);
    }
    while (k < 255u && b[k] != 0u) {
        k++;
    }
    return k;
}

/* the events of a Birth log; *tune_f: the frame of S#1(4) (the first text line), PDOS_NONE if none */
static int birth_events(const Log *l, BEv *ev, int cap, uint32_t *tune_f)
{
    int i;
    int n = 0;
    BEv *e = NULL;
    *tune_f = PDOS_NONE;
    for (i = 0; i < l->n; i++) {
        const PdosLogStep *s = &l->s[i];
        if (strcmp(s->op, "event") == 0) {
            if (n >= cap) {
                break;
            }
            e = &ev[n++];
            memset(e, 0, sizeof *e);
            e->f = s->frame;
            e->end = PDOS_NONE;
            e->kind = -2;
            e->rec = -1;
            e->lines = (int)s->arg;
        } else if (strcmp(s->op, "tune") == 0 && s->arg == 4 && *tune_f == PDOS_NONE) {
            *tune_f = s->frame;
        } else if (e != NULL && e->end == PDOS_NONE) {
            if (strcmp(s->op, "dim") == 0) {
                e->dim = 1;
            } else if (strcmp(s->op, "line") == 0) {
                e->rec = (int)s->arg - 1;
                e->kind = s->arg == 0 ? -1 : e->kind;
            } else if (strcmp(s->op, "text_line") == 0) {
                e->kind = 1;
            } else if (strcmp(s->op, "picture") == 0) {
                e->kind = 0;
                e->pic = (int)s->arg;
            } else if (strcmp(s->op, "skip") == 0) {
                e->skip = 1;
            } else if (strcmp(s->op, "due") == 0) {
                e->end = s->frame;
                e->due = s->arg;
            } else if (strcmp(s->op, "story_end") == 0) {
                e->end = s->frame;
            }
        }
    }
    return n;
}

/* C.8.2: due = clamp(T[m], now + 45 w, 7FFFh), signed (R:1DC4:007C), for event e */
static int32_t want_due(const BEv *e, uint32_t tune_f, int *by_table)
{
    int idx = e->lines + (e->kind == 1 ? 1 : 0);              /* O7:19D4 increments before O7:1B4E */
    int32_t w = e->kind == 1 ? 2 : 0;                          /* O7:19CF; a picture leaves w = 0 */
    uint32_t len = e->kind == 1 ? rec_len((uint32_t)e->rec) : pal_len(e->pic);
    int32_t now = 0;
    int32_t lo;
    int32_t t;
    if (len > 19u) {
        w++;                                                   /* O7:1B35: more than 19 characters */
    }
    if (e->lines != 0 && tune_f != PDOS_NONE) {
        now = (int32_t)(int16_t)(uint16_t)(pdos_ticks_after(e->f - tune_f) & 0xFFFFu);   /* S#5 at the call */
    }
    lo = (int32_t)(int16_t)(uint16_t)((uint32_t)(45 * w + now) & 0xFFFFu);
    t = (int32_t)(int16_t)pdos_table_u16(PDOS_T_BIRTH_SCHEDULE, (uint32_t)idx);
    *by_table = t >= lo;
    if (t < lo) {
        t = lo;
    }
    return t > 0x7FFF ? 0x7FFF : t;
}

static uint32_t step_frame(const Log *l, const char *op, int nth)
{
    const PdosLogStep *s = find_op(l, op, nth);
    return s != NULL ? s->frame : PDOS_NONE;
}

/* item 5: the whole story with the world done (the port's normal case: the core's world creation returns
 * about 1.7 s into Birth), no key */
static void test_birth_story(PdosMach *m)
{
    Inst in;
    uint32_t nrec = pdos_text_count(PDOS_F_STORY_TXT);
    uint32_t ntext = 0u;
    uint32_t npic = 0u;
    uint32_t i;
    int k;
    int n;
    int bad_dur = 0;
    int bad_due = 0;
    int bad_next = 0;
    int bad_pic = 0;
    int by_t = 0;
    int by_lo = 0;
    int first_pic = -1;
    uint32_t f_end;
    uint32_t tune_f;
    const PdosPic *sp299 = pdos_pic(PDOS_F_SP299_PIC);
    const PdosPic *sp257 = pdos_pic(PDOS_F_SP257_PIC);
    PdosDac want;
    for (i = 0u; i < nrec; i++) {
        if (rec_len(i) > 3u) {
            ntext++;
        } else {
            npic++;
        }
    }
    birth_init(&in, m, &g_blog, 1, 0);
    pdos_birth_start(&in.tl, BT0);
    pdos_tl_run(&in.tl, bus(B_RUN));
    n = birth_events(&g_blog, g_bev, BEV_MAX, &tune_f);
    g_nbev = n;
    g_btune = tune_f;
    CHECK(!g_blog.over && n == (int)nrec + 1 && n >= 2 && g_bev[n - 1].kind == -1,
          "Birth: one event per STORY.TXT record (%u: %u text lines, %u picture lines) and the end of the file (%d events)",
          (unsigned)nrec, (unsigned)ntext, (unsigned)npic, n);
    for (k = 0; k + 1 < n; k++) {
        const BEv *e = &g_bev[k];
        uint32_t want_f = (e->dim ? 20u : 15u);
        int bt = 0;
        int32_t d;
        if (e->kind == 0) {
            want_f += 96u;                                     /* two fades of 8 steps (48 frames each, M5) */
            if (first_pic < 0) {
                first_pic = k;
                want_f += 1u;                                  /* M4: the session's first fade */
            }
        }
        if (e->dim != (e->lines < 40) || e->kind < 0 || e->end == PDOS_NONE || e->end - e->f != want_f) {
            bad_dur++;
            if (bad_dur <= 3) {
                printf("  Birth event %d (frame %u, kind %d, lines %d, dim %d): %u frames (want %u)\n", k,
                       (unsigned)e->f, e->kind, e->lines, e->dim, (unsigned)(e->end - e->f), (unsigned)want_f);
            }
        }
        d = want_due(e, tune_f, &bt);
        by_t += bt;
        by_lo += !bt;
        if (e->due != d) {
            bad_due++;
            if (bad_due <= 3) {
                printf("  Birth event %d: due %ld (want %ld)\n", k, (long)e->due, (long)d);
            }
        }
        {
            uint32_t nf;
            if (e->lines + (e->kind == 1) == 0) {
                nf = e->due <= 0 ? e->end : PDOS_NONE;          /* "now" stays 0 before the first text line */
            } else {
                nf = tune_f + pdos_tick_frame((uint32_t)(e->due > 0 ? e->due : 0));
                if (e->due <= 0 || nf < e->end) {
                    nf = e->end;
                }
            }
            if (g_bev[k + 1].f != nf) {
                bad_next++;
                if (bad_next <= 3) {
                    printf("  Birth event %d at frame %u (want %u: due %ld, tune %u)\n", k + 1, (unsigned)g_bev[k + 1].f,
                           (unsigned)nf, (long)e->due, (unsigned)tune_f);
                }
            }
        }
    }
    {
        int p = 0;
        for (k = 0; k + 1 < n; k++) {
            if (g_bev[k].kind == 0 && g_bev[k].pic != ++p) {
                bad_pic++;
            }
        }
        bad_pic += p != (int)npic;
    }
    CHECK(bad_dur == 0, "C.8.3: a text event takes 20 frames (15 without the dim, from the 40th line on), a picture "
                        "event 116 (+1 for the session's first fade, event %d) (%d differ)", first_pic, bad_dur);
    CHECK(bad_pic == 0, "the pictures are BIRTH1..%u in order (DGROUP:3B64 from 1)", (unsigned)npic);
    CHECK(bad_due == 0 && by_t > 0, "C.8.2: due = clamp(T[lines], now + 45 w, 32767) from BIRTH_SCHEDULE (%d by the table, "
                                    "%d by now + 45 w; %d differ)", by_t, by_lo, bad_due);
    CHECK(bad_next == 0, "M12: each next event at the due tick (tune frame + pdos_tick_frame(due)), or at once (%d differ)",
          bad_next);
    {
        const BEv *first = NULL;
        for (k = 0; k < n && first == NULL; k++) {
            if (g_bev[k].kind == 1) {
                first = &g_bev[k];
            }
        }
        CHECK(first != NULL && tune_f == first->end && count_op(&g_blog, "tune") == 3 &&
                  step_frame(&g_blog, "tune", 0) == tune_f && find_op(&g_blog, "tune", 0)->arg == 1 &&
                  find_op(&g_blog, "tune", 1)->arg == 4,
              "C.8.2: the first text line restarts the tune (S#1(1), S#1(4)) at its bright draw, frame %u; the end's "
              "S#1(1) is the third", (unsigned)tune_f);
    }
    f_end = step_frame(&g_blog, "story_end", 0);
    g_bf_end = f_end;
    CHECK(f_end != PDOS_NONE && f_end == g_bev[n - 1].f + (g_bev[n - 1].dim ? 5u : 0u) + B_END_WAIT &&
              count_op(&g_blog, "skip") == 0,
          "C.8.3 End: wait(180) after the end of the file; state 2 at frame %u (%.3f s after t0)", (unsigned)f_end,
          (double)(bus(f_end) - BT0) / 1e6);
    CHECK(step_frame(&g_blog, "birth_end", 0) == f_end && step_frame(&g_blog, "post", 0) == f_end &&
              step_frame(&g_blog, "post_clear", 0) == f_end + B_POST && step_frame(&g_blog, "setup", 0) == f_end + B_POST &&
              count_op(&g_blog, "building") == 0 && count_op(&g_blog, "state") == 0 && pdos_birth_at_setup(&in.tl) &&
              in.tl.state == PDOS_TL_DONE,
          "C.8.7 (T4): with the world done the step function returns 0 at state 2: O7:05A8, the 5-step fade (30 frames), "
          "the clear and the hand-over R:01A8:087C at frame %u; no BUILDING", (unsigned)(f_end + B_POST));
    memset(&want, 0, sizeof want);
    if (sp257 != NULL) {
        pdos_dac_load_m0(&want, sp257);
    }
    {
        uint32_t nz = 0u;
        uint32_t p1 = 0u;
        int x;
        int y;
        for (y = 0; y < PDOS_SCR_H; y++) {
            for (x = 0; x < PDOS_SCR_W; x++) {
                nz += page_px(m, 0, x, y) != 0u;
                p1 += sp299 == NULL || page_px(m, 1, x, y) != pic_px(sp299, x, y) ||
                      (x >= 160 && y >= 50 && page_px(m, 2, x, y) != pic_px(sp299, x, y));
            }
        }
        CHECK(sp299 != NULL && sp257 != NULL && nz == 0u && p1 == 0u &&
                  memcmp(&m->dac.v[0][0], &want.v[0][0], sizeof want.v) == 0 && m->box_texture == 1u &&
                  m->cur->s == &m->page[0] && m->cur->font == 1u,
              "R:01A8:0533..0875: page 0 black, SP257.PIC's palette, SP299.PIC in page 1 and its part (160, 50) in "
              "page 2, the box texture flag, the screen's port in font 1 (%u, %u pixels differ)", (unsigned)nz,
              (unsigned)p1);
    }
    {
        int run = 0;
        for (k = 0; k < 3; k++) {
            run += in.tl.slot[k].running;
        }
        CHECK(run == 0, "R:1DC4:05DD: the map's slots 1..3 are prepared, not started");
    }
}

/* item 5: BUILDING only with the world running, then the world's end (C.8.6) */
static void test_birth_building(PdosMach *m)
{
    Inst in;
    uint32_t fe = g_bf_end;
    uint32_t fw;
    int k;
    int ok = 1;
    if (fe == PDOS_NONE) {
        CHECK(0, "BUILDING: no story end from the story run");
        return;
    }
    birth_init(&in, m, &g_blog_b, 0, 0);
    pdos_birth_start(&in.tl, BT0);
    pdos_tl_run(&in.tl, bus(fe + 400u));
    CHECK(step_frame(&g_blog_b, "story_end", 0) == fe && count_op(&g_blog_b, "state") == 3 &&
              step_frame(&g_blog_b, "state", 0) == fe && step_frame(&g_blog_b, "state", 2) == fe &&
              find_op(&g_blog_b, "state", 2)->arg == 5 && step_frame(&g_blog_b, "building_clear", 0) == fe,
          "C.8.6: the world running at the story's end: states 3, 4, 5 at once (M12) and the clear (40, 160, 240, 8) at "
          "frame %u", (unsigned)fe);
    for (k = 0; k < 7; k++) {
        const PdosLogStep *s = find_op(&g_blog_b, "building", k);
        ok &= s != NULL && s->frame == fe + 60u * (uint32_t)k && s->arg == (k % 2 == 0 ? 15 : 3);
    }
    CHECK(ok && count_op(&g_blog_b, "building") == 7,
          "O7:1820..1847: BUILDING NEW WORLD... blinks, the frame counter (cleared at wait(180)'s start) / 60: first "
          "colour 15 at the end, then 3, 15... every 60 frames (%d draws)", count_op(&g_blog_b, "building"));
    CHECK(count_op(&g_blog_b, "post") == 0 && count_op(&g_blog_b, "setup") == 0 && !pdos_birth_at_setup(&in.tl) &&
              !pdos_birth_in_post(&in.tl) && pdos_tl_running(&in.tl),
          "C.8.7: no post-Birth steps and no hand-over while the world runs");
    fw = fe + 400u;
    g_bc.world_done = 1u;
    pdos_tl_wake(&in.tl, bus(fw) + 123u);
    {
        const PdosLogStep *b = find_op(&g_blog_b, "building", 7);
        CHECK(b != NULL && b->frame == fw && b->arg == 15 && step_frame(&g_blog_b, "birth_end", 0) == fw &&
                  step_frame(&g_blog_b, "setup", 0) == PDOS_NONE,
              "C.8.6: the world's end (67FC = 1, a wake): one more BUILDING draw (colour 15) and the O7:05A0 loop ends at "
              "frame %u", (unsigned)fw);
    }
    pdos_tl_run(&in.tl, bus(fw + 100u));
    CHECK(step_frame(&g_blog_b, "setup", 0) == fw + B_POST && pdos_birth_at_setup(&in.tl),
          "then the post-Birth steps: the hand-over 30 frames later (frame %u)", (unsigned)(fw + B_POST));
    /* a key during the blink (the frame-or-key wait, O7:17DD's kbhit at every call): the event path */
    birth_init(&in, m, &g_blog_b, 0, 0);
    pdos_birth_start(&in.tl, BT0);
    pdos_tl_run(&in.tl, bus(fe + 130u));
    pdos_tl_key(&in.tl, bus(fe + 130u) + 50u, PDOS_KEY_ANY);
    pdos_tl_run(&in.tl, bus(fe + 400u));
    CHECK(count_op(&g_blog_b, "building") == 3 && in.tl.wait_kind == PDOS_W_DUE && in.tl.state == PDOS_TL_RUN &&
              count_op(&g_blog_b, "event") == g_nbev,
          "O7:17DD: a key pending during the blink ends the frame-or-key wait at its instant; the call takes the "
          "event path (S#5 restarted by the end's tune is below the due tick): no more BUILDING, a due wait");
}

/* item 5: the skip only with the world done (O7:1912) */
static void test_birth_skip(PdosMach *m)
{
    Inst in;
    int j;
    uint64_t tk;
    uint32_t sf;
    int i;
    int same = 1;
    for (j = g_nbev / 2; j + 1 < g_nbev; j++) {
        if (g_bev[j].f > g_bev[j - 1].end + 2u) {
            break;
        }
    }
    if (j + 1 >= g_nbev) {
        CHECK(0, "skip: no event after a due wait");
        return;
    }
    tk = bus(g_bev[j - 1].end) + (bus(g_bev[j].f) - bus(g_bev[j - 1].end)) / 2u;
    sf = g_bev[j].f + (g_bev[j].dim ? 5u : 0u);
    birth_init(&in, m, &g_blog_b, 1, 0);
    pdos_birth_start(&in.tl, BT0);
    pdos_tl_key(&in.tl, tk, PDOS_KEY_ANY);
    pdos_tl_run(&in.tl, bus(sf + 200u));
    for (i = 0; i < g_blog_b.n && i < g_blog.n && g_blog_b.s[i].frame < g_bev[j].f; i++) {
        const PdosLogStep *x = &g_blog_b.s[i];
        const PdosLogStep *y = &g_blog.s[i];
        same &= strcmp(x->op, y->op) == 0 && x->frame == y->frame && x->arg == y->arg;
    }
    CHECK(same && step_frame(&g_blog_b, "skip", 0) == sf && step_frame(&g_blog_b, "story_end", 0) == sf &&
              step_frame(&g_blog_b, "birth_end", 0) == sf && step_frame(&g_blog_b, "setup", 0) == sf + B_POST &&
              count_op(&g_blog_b, "building") == 0,
          "C.8.4 (O7:1912): a key with the world done ends the story at the next event's read (frame %u, event %d), "
          "without wait(180); the post-Birth steps follow (hand-over %u)", (unsigned)sf, j, (unsigned)(sf + B_POST));
    {
        int w180 = 0;
        for (i = 0; i < g_blog_b.n; i++) {
            w180 += strcmp(g_blog_b.s[i].op, "wait") == 0 && g_blog_b.s[i].arg == (int32_t)B_END_WAIT;
        }
        CHECK(w180 == 0, "no wait(180) on the skip path");
    }
    /* the world running: the key changes nothing in the story; after it the pending key takes the event path */
    birth_init(&in, m, &g_blog_b, 0, 0);
    pdos_birth_start(&in.tl, BT0);
    pdos_tl_key(&in.tl, tk, PDOS_KEY_ANY);
    pdos_tl_run(&in.tl, bus(g_bf_end + 200u));
    CHECK(count_op(&g_blog_b, "skip") == 0 && step_frame(&g_blog_b, "story_end", 0) == g_bf_end &&
              count_op(&g_blog_b, "building") == 0 && count_op(&g_blog_b, "state") == 0 &&
              count_op(&g_blog_b, "post") == 0 && pdos_tl_running(&in.tl),
          "C.8.4: with the world running the key does not skip (story end at frame %u as without it); the pending key "
          "keeps the step function on its event path (O7:17E4, no BUILDING)", (unsigned)g_bf_end);
}

/* SCENES 7.3: EARTH's MAP.PIC with its palette at Birth's start (O7:0049) */
static void test_birth_earth(PdosMach *m)
{
    Inst in;
    const PdosPic *map = pdos_pic(PDOS_F_MAP_PIC);
    PdosDac want;
    uint32_t diff = 0u;
    int x;
    int y;
    birth_init(&in, m, &g_blog_b, 1, 0);
    g_bc.earth = 1u;
    pdos_birth_start(&in.tl, BT0);
    for (y = 0; y < PDOS_SCR_H && map != NULL; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            diff += page_px(m, 1, x, y) != pic_px(map, x, y);
        }
    }
    memset(&want, 0, sizeof want);
    if (map != NULL) {
        pdos_dac_load_m0(&want, map);
    }
    CHECK(map != NULL && diff == 0u && memcmp(&m->dac.v[0][0], &want.v[0][0], sizeof want.v) == 0 &&
              find_op(&g_blog_b, "prepare", 0) != NULL && find_op(&g_blog_b, "prepare", 0)->arg == 1,
          "O7:0049: Play on EARTH loads MAP.PIC into page 1 with its palette at t0 (%u pixels differ)", (unsigned)diff);
}

/* C.8.8: the post-Birth transition alone, after an abandoned Birth */
static void test_birth_post(PdosMach *m)
{
    Inst in;
    const PdosPic *sp299 = pdos_pic(PDOS_F_SP299_PIC);
    uint32_t bad = 0u;
    int x;
    int y;
    birth_init(&in, m, &g_blog_b, 1, 1);
    pdos_fill_rect(pdos_mach_port(m, 1), 0, 0, PDOS_SCR_W, PDOS_SCR_H, 7u);
    pdos_birth_post_start(&in.tl, BT0);
    CHECK(in.tl.seq == PDOS_SEQ_FX_FADE && step_frame(&g_blog_b, "birth_end", 0) == 0u &&
              step_frame(&g_blog_b, "post", 0) == 0u && pdos_birth_in_post(&in.tl) && !pdos_birth_at_setup(&in.tl),
          "C.8.8: the post-Birth steps alone (sequence FX_FADE) from t0: O7:05A8 at frame 0");
    pdos_tl_run(&in.tl, bus(B_POST) - 1u);
    CHECK(step_frame(&g_blog_b, "setup", 0) == PDOS_NONE && pdos_tl_running(&in.tl), "the fade runs 30 frames");
    pdos_tl_run(&in.tl, bus(B_POST));
    for (y = 0; y < PDOS_SCR_H && sp299 != NULL; y++) {
        for (x = 0; x < PDOS_SCR_W; x++) {
            int in_part = x >= 160 && y >= 50;
            bad += page_px(m, 1, x, y) != pic_px(sp299, x, y);
            bad += page_px(m, 2, x, y) != (in_part ? pic_px(sp299, x, y) : 7u);
            bad += page_px(m, 0, x, y) != 0u;
        }
    }
    CHECK(sp299 != NULL && bad == 0u && step_frame(&g_blog_b, "setup", 0) == B_POST && pdos_birth_at_setup(&in.tl),
          "O7:05C6 copies page 1 (the generation's) to page 2, SP299.PIC into page 1 and its part into page 2, page 0 "
          "cleared, the hand-over at frame 30 (%u pixels differ)", (unsigned)bad);
}

/* item 4 on Birth: random tick partitions, the world's end and a key as inputs */
enum { BEV_START = 1, BEV_KEY, BEV_WORLD };
static int birth_inputs(uint64_t world_t, uint64_t key_t, uint64_t end_t, int random_ticks, Ev *ev, int cap)
{
    int n = 0;
    int i;
    uint64_t t = BT0;
    ev[n].t = BT0;
    ev[n].kind = EV_START;
    ev[n++].arg = BEV_START;
    ev[n].t = world_t;
    ev[n].kind = EV_KEY;
    ev[n++].arg = BEV_WORLD;
    if (key_t != 0u) {
        ev[n].t = key_t;
        ev[n].kind = EV_KEY;
        ev[n++].arg = BEV_KEY;
    }
    for (i = 0; i < ISAMP; i++) {
        ev[n].t = g_bsamp[i];
        ev[n].kind = EV_SAMPLE;
        ev[n++].arg = i;
    }
    while (random_ticks && n < cap) {
        t += rnd_tick();
        if (t > end_t) {
            break;
        }
        ev[n].t = t;
        ev[n].kind = EV_TICK;
        ev[n++].arg = 0;
    }
    qsort(ev, (size_t)n, sizeof ev[0], ev_cmp);
    return n;
}

static int birth_run_inputs(Inst *in, const Ev *ev, int nev, uint64_t *hashes, int compare)
{
    int i;
    int bad = 0;
    for (i = 0; i < nev; i++) {
        if (ev[i].kind == EV_START) {
            pdos_birth_start(&in->tl, ev[i].t);
        } else if (ev[i].kind == EV_KEY && ev[i].arg == BEV_WORLD) {
            g_bc.world_done = 1u;
            pdos_tl_wake(&in->tl, ev[i].t);
        } else if (ev[i].kind == EV_KEY) {
            pdos_tl_key(&in->tl, ev[i].t, PDOS_KEY_ANY);
        } else {
            pdos_tl_run(&in->tl, ev[i].t);
        }
        if (ev[i].kind == EV_SAMPLE) {
            uint64_t h = mach_hash(in);
            if (!compare) {
                hashes[ev[i].arg] = h;
            } else {
                bad += h != hashes[ev[i].arg];
            }
        }
    }
    return bad;
}

static void test_birth_partitions(PdosMach *m, double *secs)
{
    Inst in;
    int sc;
    int p;
    int bad_logs = 0;
    int bad_hash = 0;
    int parts = 0;
    clock_t c0 = clock();
    uint32_t fe = g_bf_end != PDOS_NONE ? g_bf_end : 9000u;
    for (sc = 0; sc < 3; sc++) {
        /* the world's end 1.7 s in (no key; a key at about 70 s), or 300 frames after the story (BUILDING) */
        uint64_t world_t = sc < 2 ? BT0 + 1700000u : bus(fe + 300u) + rnd_below(17000u);
        uint64_t key_t = sc == 1 ? BT0 + 70000000u + rnd_below(1000000u) : 0u;
        uint64_t end_t = bus(fe + 500u);
        int i;
        int nev;
        int at = 0;
        for (i = 0; i < ISAMP; i++) {
            if (i < ISAMP / 2 && g_nbev > 0) {
                g_bsamp[i] = bus(g_bev[rnd_below((uint64_t)g_nbev)].f + (uint32_t)rnd_below(130u)) - (rnd32() & 1u);
            } else {
                g_bsamp[i] = BT0 + rnd_below(end_t - BT0);
            }
        }
        g_bsamp[0] = world_t;
        if (key_t != 0u) {
            g_bsamp[1] = key_t;
        }
        nev = birth_inputs(world_t, key_t, end_t, 0, g_ev, EV_CAP);
        birth_init(&in, m, &g_blog, 0, 0);
        (void)birth_run_inputs(&in, g_ev, nev, g_iref, 0);
        for (p = 0; p < 4; p++) {
            nev = birth_inputs(world_t, key_t, end_t, 1, g_ev, EV_CAP);
            birth_init(&in, m, &g_blog_b, 0, 0);
            if (birth_run_inputs(&in, g_ev, nev, g_iref, 1) != 0) {
                bad_hash++;
            }
            if (!log_equal(&g_blog, &g_blog_b, &at)) {
                bad_logs++;
                printf("  Birth scenario %d partition %d: step logs differ at %d\n", sc, p, at);
            }
            parts++;
        }
    }
    *secs = (double)(clock() - c0) / (double)CLOCKS_PER_SEC;
    CHECK(bad_logs == 0 && bad_hash == 0, "C.5.3 on Birth: %d random tick partitions of the whole story (the world done "
                                          "at 1.7 s without and with a key; the world done after the story): identical "
                                          "step logs and machines at %d samples (%d logs, %d hash runs differ)",
          parts, ISAMP, bad_logs, bad_hash);
}

static void test_birth(PdosMach *m, const char *dosdir, double *psecs)
{
    uint32_t r0;
    *psecs = 0.0;
    if (hh_set_dos_source(dosdir) != 0 || pdos_assets_open() != PDOS_OK) {
        CHECK(0, "Birth: the DOS copy %s does not open: %s", dosdir, pdos_assets_message());
        return;
    }
    pdos_glyph_fonts(NULL);
    r0 = pdos_rand_calls();
    test_birth_story(m);
    test_birth_building(m);
    test_birth_skip(m);
    test_birth_earth(m);
    test_birth_post(m);
    test_birth_partitions(m, psecs);
    CHECK(pdos_rand_calls() == r0, "C.15.1 item 7: the Birth program never calls the DOS generator (%u calls)",
          (unsigned)(pdos_rand_calls() - r0));
    pdos_mach_reset(m);
    pdos_assets_close();
}

int main(int argc, char **argv)
{
    PdosMach *m;
    int npart = 0;
    double secs = 0.0;
    double isecs = 0.0;
    double bsecs = 0.0;
    FILE *f;
    char path[1100];
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_timeline <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    make_pal();
    g_outdir = argv[2];
    g_ev = (Ev *)malloc(sizeof(Ev) * EV_CAP);
    if (g_ev == NULL) {
        printf("FAIL test_timeline: no memory\n");
        return 1;
    }
    m = pdos_mn();
    test_clock();
    test_fx();
    test_program_timing(m);
    test_abandon_finish(m);
    test_tick_independence(m, &npart, &secs);
    test_t2(m);
    test_limits(m);
    test_intro(m, dos, &isecs);
    test_birth(m, dos, &bsecs);
    pdos_mach_reset(m);
    snprintf(path, sizeof path, "%s\\timeline-partitions.txt", argv[2]);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "test_timeline tick independence: %d partitions, %d samples each, %.1f s\n", npart, NSAMPLES, secs);
        fprintf(f, "test_timeline intro partitions: %d partitions of 0..72 s, %d samples each, %.1f s\n", IPART, ISAMP,
                isecs);
        fprintf(f, "test_timeline Birth partitions: 12 partitions of the story, %d samples each, %.1f s\n", ISAMP, bsecs);
        fprintf(f, "sizeof(PdosTl) %u, sizeof(PdosTlSession) %u\n", (unsigned)sizeof(PdosTl),
                (unsigned)sizeof(PdosTlSession));
        fclose(f);
    }
    printf("tick independence: %d partitions, %d samples each, %.1f s\n", npart, NSAMPLES, secs);
    free(g_ev);
    return pdos_check_finish("test_timeline");
}
