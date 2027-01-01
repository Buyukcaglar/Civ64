/*
 * pdos_tl.c - the timeline engine (extension D4b1; design docs/verify/ext-d1-draft-C.md C.5; the clock
 * model C.4 in pdos_clock.c).  See pdos_tl.h for the contract.  Pure: no emulation, no clock source.
 * Portable C (DESIGN.md 1).
 */
#include <stdint.h>
#include <string.h>

#include "pdos_common.h"
#include "pdos_tl.h"

#define US_NEVER UINT64_MAX
#define WF_KEY_AT_SET 0x80u          /* internal: a key was pending when a PDOS_W_KEY_STEP was set (test 0) */

/* used when a timeline is bound without a session */
static PdosTlSession g_default_session;

/* ---- helpers ---------------------------------------------------------------------------------------- */
static void emit(PdosTl *tl, const char *op, const char *dos, int32_t arg)
{
    PdosLogStep s;
    tl->nsteps++;
    if (tl->log == NULL) {
        return;
    }
    s.op = op;
    s.dos = dos != NULL ? dos : "-";
    s.seq = tl->seq;
    s.frame = tl->frame;
    s.us = tl->now_us;
    s.arg = arg;
    tl->log(tl->log_ctx, &s);
}

static uint64_t us_of(const PdosTl *tl, uint32_t f)
{
    return f == PDOS_NONE ? US_NEVER : pdos_frame_us(&tl->grid, f);
}

static uint32_t add_frames(uint32_t a, uint64_t n)
{
    uint64_t e = (uint64_t)a + n;
    return e > PDOS_FRAME_MAX ? PDOS_FRAME_MAX : (uint32_t)e;
}

static void sync_key_head(PdosTl *tl)
{
    if (tl->nkeys > 0u) {
        tl->key_us = tl->keyq_us[0];
        tl->key_code = tl->keyq_code[0];
    } else {
        tl->key_us = US_NEVER;
        tl->key_code = (int16_t)PDOS_KEY_NONE;
    }
}

int pdos_tl_running(const PdosTl *tl)
{
    return tl->state == PDOS_TL_RUN || tl->state == PDOS_TL_HOLD;
}

/* ---- per-frame effects (C.5.4) ------------------------------------------------------------------------ */
typedef struct FrameOp {
    uint32_t frame;                  /* the frame of the op's last write */
    uint32_t prio;                   /* 0 the fade (R:0000:0631), 1 + i slot i (R:0000:044A, record order) */
    uint32_t n;                      /* the fade's weight, or the slot's steps */
} FrameOp;

/* The frame routine's palette work for frames f0 + 1 .. f1 with the shortcuts of C.5.4: a fade frame
 * writes the whole DAC from the same start and target, so only its last frame g matters; a slot's n
 * steps are n mod count steps written once.  What stays visible is the last write of each entry: the
 * writes are ordered by the frame of their last write, and within one frame the fade before the slots
 * and slot 1 before slot 8 (TIMING 2.5 steps 2, 3; R:0000:0452..0464 walks the records in order). */
static void advance(PdosTl *tl, uint32_t f1)
{
    FrameOp ops[1 + PDOS_TL_SLOTS];
    uint32_t f0 = tl->frame;
    int nops = 0;
    int i;
    int j;
    if (f1 <= f0) {
        return;
    }
    if (tl->fade.active) {
        uint32_t first = tl->fade.first;
        uint32_t last = first + tl->fade.frames - 1u;
        if (f1 >= first) {
            uint32_t g = f1 < last ? f1 : last;
            if (g > f0) {
                ops[nops].frame = g;
                ops[nops].prio = 0u;
                ops[nops].n = pdos_fade_weight(g - first + 1u, tl->fade.frames);
                nops++;
            }
            if (f1 >= last) {
                tl->fade.active = 0u;
            }
        }
    }
    for (i = 0; i < PDOS_TL_SLOTS; i++) {
        PdosCycleSlot *s = &tl->slot[i];
        uint32_t a;
        uint32_t b;
        if (!s->running || s->rate == 0u) {
            continue;
        }
        a = pdos_cycle_steps(s->start, PDOS_NONE, s->rate, f0);
        b = pdos_cycle_steps(s->start, PDOS_NONE, s->rate, f1);
        if (b > a) {
            ops[nops].frame = s->start + s->rate * b;
            ops[nops].prio = 1u + (uint32_t)i;
            ops[nops].n = b - a;
            nops++;
        }
    }
    for (i = 1; i < nops; i++) {                /* insertion sort by (frame, prio) */
        FrameOp k = ops[i];
        for (j = i - 1; j >= 0 && (ops[j].frame > k.frame || (ops[j].frame == k.frame && ops[j].prio > k.prio));
             j--) {
            ops[j + 1] = ops[j];
        }
        ops[j + 1] = k;
    }
    for (i = 0; i < nops; i++) {
        if (ops[i].prio == 0u) {
            pdos_fade_step(&tl->m->dac, &tl->ses->fade_start, &tl->ses->fade_target, (uint16_t)ops[i].n);
        } else {
            PdosCycleSlot *s = &tl->slot[ops[i].prio - 1u];
            pdos_cycle_advance(&s->c, &tl->m->dac, s->dir, ops[i].n);
        }
    }
    if (tl->dis_active) {                       /* G#10's copy: n pixels in each frame after the call */
        uint32_t k0 = f0 > tl->dis_start ? f0 : tl->dis_start;
        uint32_t k1 = f1 < tl->dis_end ? f1 : tl->dis_end;
        uint32_t k;
        for (k = k0; k < k1; k++) {
            (void)pdos_dissolve_frame(&tl->dis, tl->m);
        }
        if (f1 >= tl->dis_end) {
            tl->dis_active = 0u;
        }
    }
    tl->frame = f1;
}

/* ---- the current wait's end (closed form; M7, M8, M10) ---------------------------------------------------- */
static uint64_t wait_end(const PdosTl *tl, uint8_t *why)
{
    uint64_t e = US_NEVER;
    *why = PDOS_WHY_TIME;
    switch (tl->wait_kind) {
    case PDOS_W_FRAMES:
    case PDOS_W_TICK:
    case PDOS_W_DUE:
    case PDOS_W_DISSOLVE:
    case PDOS_W_FADE:
        e = us_of(tl, tl->wait_until);
        break;
    case PDOS_W_TICK_OR_KEY:                    /* kbhit on every poll: the poll sees a key when it arrives */
    case PDOS_W_FRAMES_OR_KEY:
        e = us_of(tl, tl->wait_until);
        if (tl->nkeys > 0u) {
            uint64_t k = tl->keyq_us[0] > tl->wait_from_us ? tl->keyq_us[0] : tl->wait_from_us;
            if (k < e) {
                e = k;
                *why = PDOS_WHY_KEY;
            }
        }
        break;
    case PDOS_W_KEY:
        if (tl->nkeys > 0u) {
            e = tl->keyq_us[0] > tl->wait_from_us ? tl->keyq_us[0] : tl->wait_from_us;
            *why = PDOS_WHY_KEY;
        }
        break;
    case PDOS_W_KEY_STEP:
        e = us_of(tl, tl->wait_until);
        if ((tl->wait_flags & WF_KEY_AT_SET) != 0u) {
            e = tl->wait_from_us;               /* test 0, at the instant the loop began */
            *why = PDOS_WHY_KEY;
        } else if (tl->nkeys > 0u && tl->wait_period > 0u) {
            /* test i >= 1 runs at the instant of frame from + period * i; a key arriving at that very
             * microsecond came after the step (C.5.3), so the first test that sees a key arriving at
             * `a` is the first whose frame is after frames_done(a) */
            uint32_t kf = pdos_frames_done(&tl->grid, tl->keyq_us[0]);
            uint64_t over = (uint64_t)kf + 1u - tl->wait_from;     /* kf >= wait_from */
            uint64_t i = (over + tl->wait_period - 1u) / tl->wait_period;
            if (i < 1u) {
                i = 1u;
            }
            if (i < tl->wait_count) {
                e = us_of(tl, add_frames(tl->wait_from, i * tl->wait_period));
                *why = PDOS_WHY_KEY;
            }
        }
        break;
    default:                                    /* PDOS_W_HOLD, PDOS_W_NONE */
        break;
    }
    if (e != US_NEVER && e < tl->wait_from_us) {
        e = tl->wait_from_us;
    }
    return e;
}

static void clear_wait(PdosTl *tl)
{
    tl->wait_kind = (uint8_t)PDOS_W_NONE;
    tl->wait_flags = 0u;
    tl->wait_until = PDOS_NONE;
    tl->wait_period = 0u;
    tl->wait_count = 0u;
}

/* the program runs from tl->pc at tl->now_us */
static void resume(PdosTl *tl, uint8_t why)
{
    int r;
    tl->why = why;
    clear_wait(tl);
    tl->state = (uint8_t)PDOS_TL_RUN;
    tl->in_prog = 1u;
    r = tl->prog != NULL ? tl->prog(tl) : 0;
    tl->in_prog = 0u;
    if (r == 0) {
        clear_wait(tl);
        tl->state = (uint8_t)PDOS_TL_DONE;
        emit(tl, "end", NULL, 0);
        return;
    }
    if (tl->wait_kind == PDOS_W_NONE) {         /* a program must wait or end */
        pdos_diag_note(PDOS_DIAG_SEQ);
        tl->state = (uint8_t)PDOS_TL_DONE;
        emit(tl, "end", NULL, -1);
        return;
    }
    if (tl->wait_kind == PDOS_W_HOLD) {
        tl->state = (uint8_t)PDOS_TL_HOLD;
    }
}

/* stop now: slots frozen (the DAC keeps their colours), the fade and the dissolve stay where they are */
static void stop(PdosTl *tl, const char *op)
{
    int i;
    for (i = 0; i < PDOS_TL_SLOTS; i++) {
        tl->slot[i].running = 0u;
    }
    tl->fade.active = 0u;
    tl->dis_active = 0u;
    clear_wait(tl);
    tl->nkeys = 0u;
    sync_key_head(tl);
    tl->state = (uint8_t)PDOS_TL_ABANDONED;
    emit(tl, op, NULL, 0);
}

/* ---- set-up ----------------------------------------------------------------------------------------- */
void pdos_tl_session_init(PdosTlSession *s)
{
    memset(s, 0, sizeof *s);
}

void pdos_tl_bind(PdosTl *tl, PdosProgFn prog, PdosMach *m, PdosTlSession *ses, void *ctx)
{
    memset(tl, 0, sizeof *tl);
    tl->prog = prog;
    tl->m = m;
    tl->ses = ses != NULL ? ses : &g_default_session;
    tl->ctx = ctx;
    tl->state = (uint8_t)PDOS_TL_IDLE;
    tl->tune_frame = PDOS_NONE;
    tl->wait_until = PDOS_NONE;
    sync_key_head(tl);
}

void pdos_tl_set_log(PdosTl *tl, PdosLogFn fn, void *log_ctx)
{
    tl->log = fn;
    tl->log_ctx = log_ctx;
}

/* ---- the engine --------------------------------------------------------------------------------------- */
void pdos_tl_start(PdosTl *tl, int seq, uint64_t t0_us)
{
    PdosProgFn prog = tl->prog;
    PdosMach *m = tl->m;
    PdosTlSession *ses = tl->ses;
    void *ctx = tl->ctx;
    PdosLogFn log = tl->log;
    void *log_ctx = tl->log_ctx;
    pdos_tl_bind(tl, prog, m, ses, ctx);
    tl->log = log;
    tl->log_ctx = log_ctx;
    tl->seq = (uint8_t)seq;
    tl->grid.t0_us = t0_us;
    tl->now_us = t0_us;
    tl->frame = 0u;
    tl->state = (uint8_t)PDOS_TL_RUN;
    emit(tl, "start", NULL, seq);
    if (tl->m == NULL) {                        /* nothing to draw on */
        pdos_diag_note(PDOS_DIAG_SEQ);
        stop(tl, "abandon");
        return;
    }
    resume(tl, PDOS_WHY_START);
    pdos_tl_run(tl, t0_us);
}

void pdos_tl_run(PdosTl *tl, uint64_t t_us)
{
    uint32_t n = 0u;
    if (tl->state != PDOS_TL_RUN && tl->state != PDOS_TL_HOLD && tl->state != PDOS_TL_DONE) {
        return;
    }
    if (t_us < tl->now_us) {                    /* C.5.7: virtual time never decreases */
        return;
    }
    while (pdos_tl_running(tl)) {
        uint8_t why;
        uint64_t e = wait_end(tl, &why);
        if (e > t_us) {
            break;
        }
        if (++n > PDOS_TL_RESUME_MAX) {         /* a runaway program */
            pdos_diag_note(PDOS_DIAG_SEQ);
            stop(tl, "abandon");
            return;
        }
        advance(tl, pdos_frames_done(&tl->grid, e));
        tl->now_us = e;
        resume(tl, why);
    }
    advance(tl, pdos_frames_done(&tl->grid, t_us));
    tl->now_us = t_us;
}

void pdos_tl_key(PdosTl *tl, uint64_t t_us, int code)
{
    if (!pdos_tl_running(tl)) {
        return;
    }
    if (t_us < tl->now_us) {
        t_us = tl->now_us;                      /* an older time is ignored: the key arrives now */
    }
    pdos_tl_run(tl, t_us);                      /* the steps at t_us come first (C.5.3) */
    if (!pdos_tl_running(tl)) {
        return;
    }
    if (tl->nkeys < PDOS_TL_KEYS) {
        tl->keyq_us[tl->nkeys] = t_us;
        tl->keyq_code[tl->nkeys] = (int16_t)code;
        tl->nkeys++;
        sync_key_head(tl);
    }
    pdos_tl_run(tl, t_us);                      /* a key-testing wait may end at t_us */
}

void pdos_tl_wake(PdosTl *tl, uint64_t t_us)
{
    if (!pdos_tl_running(tl)) {
        return;
    }
    if (t_us < tl->now_us) {
        t_us = tl->now_us;
    }
    pdos_tl_run(tl, t_us);
    if (pdos_tl_running(tl) && (tl->wait_kind == PDOS_W_HOLD || (tl->wait_flags & PDOS_WF_WAKE) != 0u)) {
        resume(tl, PDOS_WHY_WAKE);
        pdos_tl_run(tl, t_us);
    }
}

void pdos_tl_abandon(PdosTl *tl, uint64_t t_us)
{
    if (tl->state == PDOS_TL_IDLE || tl->state == PDOS_TL_ABANDONED) {
        return;
    }
    pdos_tl_run(tl, t_us);
    stop(tl, "abandon");
}

void pdos_tl_finish(PdosTl *tl, uint64_t t_us)
{
    uint32_t n = 0u;
    if (tl->state == PDOS_TL_IDLE || tl->state == PDOS_TL_ABANDONED) {
        return;
    }
    pdos_tl_run(tl, t_us);
    tl->finishing = 1u;
    while (pdos_tl_running(tl) && (tl->wait_flags & PDOS_WF_TAIL) != 0u) {
        if (++n > PDOS_TL_RESUME_MAX) {
            pdos_diag_note(PDOS_DIAG_SEQ);
            break;
        }
        if (tl->wait_kind == PDOS_W_DISSOLVE && tl->dis_active) {
            pdos_dissolve_finish(&tl->dis, tl->m);   /* at most 146 frames' copies (C.5.2) */
            tl->dis_active = 0u;
        } else if (tl->wait_kind == PDOS_W_FADE && tl->fade.active) {
            pdos_fade_step(&tl->m->dac, &tl->ses->fade_start, &tl->ses->fade_target,
                           pdos_fade_weight(tl->fade.frames, tl->fade.frames));
            tl->fade.active = 0u;
        }
        emit(tl, "tail", NULL, tl->wait_kind);
        resume(tl, PDOS_WHY_FINISH);
    }
    tl->finishing = 0u;
    stop(tl, "finish");
}

uint32_t pdos_tl_frame_at(const PdosTl *tl, uint64_t t_us)
{
    if (tl->state == PDOS_TL_ABANDONED || tl->state == PDOS_TL_IDLE) {
        return tl->frame;
    }
    return pdos_frames_done(&tl->grid, t_us);
}

/* ---- for programs ------------------------------------------------------------------------------------- */
static int in_program(PdosTl *tl)
{
    if (!tl->in_prog) {
        pdos_diag_note(PDOS_DIAG_SEQ);
        return 0;
    }
    return 1;
}

void pdos_tl_step(PdosTl *tl, const char *op, const char *dos, int32_t arg)
{
    emit(tl, op, dos, arg);
}

void pdos_tl_tune(PdosTl *tl, int n, const char *dos)
{
    if (!in_program(tl)) {
        return;
    }
    tl->tune_frame = tl->frame;                 /* S#1 clears the counter; P29: the divider restarts */
    tl->tune = n;
    emit(tl, "tune", dos, n);
}

uint32_t pdos_tl_tick(const PdosTl *tl)
{
    if (tl->tune_frame == PDOS_NONE || tl->frame < tl->tune_frame) {
        return 0u;
    }
    return pdos_ticks_after(tl->frame - tl->tune_frame);
}

int pdos_tl_kbhit(const PdosTl *tl)
{
    return tl->nkeys > 0u;                      /* every pending key arrived at or before now */
}

int pdos_tl_getkey(PdosTl *tl, const char *dos)
{
    int code;
    if (!in_program(tl) || tl->nkeys == 0u) {
        return PDOS_KEY_NONE;
    }
    code = tl->keyq_code[0];
    memmove(&tl->keyq_us[0], &tl->keyq_us[1], (size_t)(tl->nkeys - 1u) * sizeof tl->keyq_us[0]);
    memmove(&tl->keyq_code[0], &tl->keyq_code[1], (size_t)(tl->nkeys - 1u) * sizeof tl->keyq_code[0]);
    tl->nkeys--;
    sync_key_head(tl);
    emit(tl, "getkey", dos, code);
    return code;
}

void pdos_tl_flush(PdosTl *tl, const char *dos)
{
    int32_t n = tl->nkeys;
    if (!in_program(tl)) {
        return;
    }
    tl->nkeys = 0u;
    sync_key_head(tl);
    emit(tl, "flush", dos, n);
}

int pdos_tl_cycle_setup(PdosTl *tl, int slot, int rate, int lo, int hi, const char *dos)
{
    PdosCycleSlot *s;
    if (!in_program(tl)) {
        return 0;
    }
    if (slot < 1 || slot > PDOS_TL_SLOTS) {     /* R:0000:039A..039E: dec bx; cmp bx, 8; jae */
        return 0;
    }
    s = &tl->slot[slot - 1];
    if (!pdos_cycle_setup(&s->c, &tl->m->dac, lo, hi)) {    /* R:0000:03AC..03AE: hi <= lo */
        return 0;
    }
    s->rate = pdos_cycle_rate(rate);            /* R:0000:03E6..03E9 */
    s->running = 0u;                            /* R:0000:03EC: countdown := 0 */
    emit(tl, "cycle_setup", dos, slot);
    return 1;
}

void pdos_tl_cycle_start(PdosTl *tl, int s, const char *dos)
{
    int k = s < 0 ? -s : s;                     /* R:0000:0403..040B: |s| - 1 */
    PdosCycleSlot *c;
    if (!in_program(tl) || k < 1 || k > PDOS_TL_SLOTS) {
        return;
    }
    c = &tl->slot[k - 1];
    c->dir = (int8_t)(s < 0 ? -1 : 1);          /* R:0000:0419..0420: +3 / -3 */
    c->c.dir = c->dir;
    c->start = tl->frame;
    c->running = (uint8_t)(c->rate != 0u);  /* R:0000:0422..0425: countdown := rate */
    emit(tl, "cycle_start", dos, s);
}

void pdos_tl_cycle_stop(PdosTl *tl, int slot, const char *dos)
{
    if (!in_program(tl) || slot < 1 || slot > PDOS_TL_SLOTS) {
        return;
    }
    tl->slot[slot - 1].running = 0u;            /* R:0000:0443: countdown := 0 */
    emit(tl, "cycle_stop", dos, slot);
}

static int set_wait(PdosTl *tl, int kind, uint32_t until, const char *op, const char *dos, int32_t arg)
{
    if (!in_program(tl)) {
        return 0;
    }
    if (tl->wait_kind != PDOS_W_NONE) {         /* two waits in one resume: the last one is kept */
        pdos_diag_note(PDOS_DIAG_SEQ);
    }
    tl->wait_kind = (uint8_t)kind;
    tl->wait_flags = 0u;
    tl->wait_until = until;
    tl->wait_from = tl->frame;
    tl->wait_from_us = tl->now_us;
    tl->wait_period = 0u;
    tl->wait_count = 0u;
    emit(tl, op, dos, arg);
    return 1;
}

void pdos_tl_wait_frames(PdosTl *tl, int32_t n, const char *dos)
{
    (void)set_wait(tl, PDOS_W_FRAMES, pdos_wait_end(tl->frame, n), "wait", dos, n);
}

void pdos_tl_wait_until_frame(PdosTl *tl, uint32_t f, const char *dos)
{
    (void)set_wait(tl, PDOS_W_FRAMES, f > tl->frame ? f : tl->frame, "wait_until", dos, (int32_t)f);
}

void pdos_tl_wait_tick(PdosTl *tl, int32_t v, const char *dos)
{
    (void)set_wait(tl, PDOS_W_TICK, pdos_tick_wait_end(tl->frame, tl->tune_frame, v), "wait_tick", dos, v);
}

void pdos_tl_wait_tick_or_key(PdosTl *tl, int32_t v, const char *dos)
{
    (void)set_wait(tl, PDOS_W_TICK_OR_KEY, pdos_tick_wait_end(tl->frame, tl->tune_frame, v), "wait_tick_key",
                   dos, v);
}

void pdos_tl_wait_due(PdosTl *tl, int32_t due, const char *dos)
{
    (void)set_wait(tl, PDOS_W_DUE, pdos_tick_wait_end(tl->frame, tl->tune_frame, due), "wait_due", dos, due);
}

void pdos_tl_wait_key_step(PdosTl *tl, uint32_t period, uint32_t count, const char *dos)
{
    uint32_t until = period == 0u || count == 0u ? tl->frame : add_frames(tl->frame, (uint64_t)period * count);
    if (!set_wait(tl, PDOS_W_KEY_STEP, until, "wait_key_step", dos, (int32_t)count)) {
        return;
    }
    tl->wait_period = period;
    tl->wait_count = count;
    if (count > 0u && tl->nkeys > 0u) {
        tl->wait_flags |= WF_KEY_AT_SET;        /* test 0 sees the pending key */
    }
}

void pdos_tl_wait_key(PdosTl *tl, const char *dos)
{
    (void)set_wait(tl, PDOS_W_KEY, PDOS_NONE, "wait_key", dos, 0);
}

void pdos_tl_wait_frame_or_key(PdosTl *tl, uint32_t f, const char *dos)
{
    uint32_t until = f == PDOS_NONE ? PDOS_NONE : (f > tl->frame ? f : tl->frame);
    (void)set_wait(tl, PDOS_W_FRAMES_OR_KEY, until, "wait_frame_key", dos, (int32_t)until);
}

void pdos_tl_hold(PdosTl *tl, const char *dos)
{
    if (set_wait(tl, PDOS_W_HOLD, PDOS_NONE, "hold", dos, 0)) {
        tl->wait_flags |= PDOS_WF_WAKE;
    }
}

void pdos_tl_fade(PdosTl *tl, const PdosDac *target, int steps, const char *dos)
{
    PdosTlSession *ses = tl->ses;
    uint32_t extra;
    uint32_t frames;
    if (!in_program(tl)) {
        return;
    }
    extra = ses->fade_measured ? 0u : 1u;       /* M4: R:0000:0512..051C on the first fade only */
    ses->fade_measured = 1u;
    frames = pdos_fade_frames(steps);           /* M5: R:0000:050C */
    ses->fade_target = *target;                 /* R:0000:04B1..04BE / 04E4..04F6: DGROUP:BA06 */
    ses->fade_start = tl->m->dac;               /* R:0000:0554: DGROUP:BD06 */
    tl->fade.active = (uint8_t)(frames > 0u);
    tl->fade.first = add_frames(tl->frame, 1u + extra);
    tl->fade.frames = frames;
    (void)set_wait(tl, PDOS_W_FADE, add_frames(tl->frame, (uint64_t)extra + frames), "fade", dos, steps);
}

void pdos_tl_dissolve(PdosTl *tl, int src_page, uint16_t c, const char *dos)
{
    uint32_t frames;
    if (!in_program(tl)) {
        return;
    }
    /* G:0000:06D3: page 0 returns at once; G:0000:06ED: c = 0 copies without delay (M2) */
    frames = src_page <= 0 || src_page >= PDOS_PAGES ? 0u : pdos_dissolve_frames(c);
    pdos_dissolve_start(&tl->dis, src_page, c);
    if (frames == 0u) {
        pdos_dissolve_finish(&tl->dis, tl->m);
        tl->dis_active = 0u;
    } else {
        tl->dis_active = 1u;
        tl->dis_start = tl->frame;
        tl->dis_end = add_frames(tl->frame, frames);
    }
    (void)set_wait(tl, PDOS_W_DISSOLVE, add_frames(tl->frame, frames), "dissolve", dos, c);
}

void pdos_tl_tail(PdosTl *tl)
{
    if (in_program(tl) && tl->wait_kind != PDOS_W_NONE) {
        tl->wait_flags |= PDOS_WF_TAIL;
    }
}

void pdos_tl_wakeable(PdosTl *tl)
{
    if (in_program(tl) && tl->wait_kind != PDOS_W_NONE) {
        tl->wait_flags |= PDOS_WF_WAKE;
    }
}
