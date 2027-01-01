/*
 * pdos_pend.c - the DOS profile's pending translations (pdos_pend.h; extension D4c2; design
 * docs/verify/ext-d1-draft-C.md C.13, OPEN.md P22).  One translation at a time: the steps of a user action's
 * translation that wait for a core state, released one per input-taking sync when their predicate holds on the
 * scene machine's state, cancelled by another user action, a lost state, the timeout or an overflow.  The
 * review fixes of extension D4cF (pdos_pend.h: R1 the sequencer told of each cancellation, R4 MZ_SEL's key
 * polls, R6 a held key's produced press waits) are marked "D4cF".
 * Portable C; P0: no emulation access of its own (the sequencer's state and pdos_adapt_resolve's reads), no
 * post, no g_randSeed.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_adapt.h"
#include "pdos_common.h"
#include "pdos_pend.h"
#include "pdos_rdlg.h"                    /* extension D7f */
#include "pdos_reskin.h"                  /* extension D7g */
#include "pdos_seq.h"

static PdosPend g_p;
static PdosPendStats g_st;
static PdosPendStateFn g_state_fn;
static PdosPendLogFn g_log;
static void *g_log_ctx;

static const PdosPendOps g_ops = {pdos_pend_start, pdos_pend_cancel};

/* a step resolves into at most PDOS_STEP_ACTS acts of at most 3 events (a click: move, press, release) */
#define PEND_RESOLVE_MAX (PDOS_STEP_ACTS * 3)

const PdosPendOps *pdos_pend_ops(void)
{
    return &g_ops;
}

/* ---- the state the predicates read (C.13.3) ------------------------------------------------------------- */
/* D4: the sequencer's core state (C.11.1) tells NONE, MZ_READY and MZ_SEL; the dialog, focus, cursor and stack
 * states are D5..D7's (their predicates are refused at a start until a source tells them) */
static void def_state(PdosPendState *s)
{
    const PdosCore *c = pdos_seq_core();
    s->known = (1u << PDOS_PR_NONE) | (1u << PDOS_PR_MZ_READY) | (1u << PDOS_PR_MZ_SEL) | PDOS_PK_POLLS;
    s->mz_polls = c->mz_polls;                      /* D4cF (R4) */
    s->scene = c->scene;
    s->mz_active = c->mz_active;
    s->mz_ready = c->mz_ready;
    s->mz_kind = c->mz_kind;
    s->mz_sel = c->mz_sel;
    s->setup_step = c->setup_step;
    pdos_rdlg_pend_state(s);                        /* extension D7f: the list boxes and the unit stack */
}

static void read_state(PdosPendState *s)
{
    memset(s, 0, sizeof *s);
    s->mz_sel = -1;
    s->dlg = -1;
    s->cursor = -1;
    s->stack_row = -1;
    s->lb_sel = -1;                                 /* extension D7f */
    if (g_state_fn != NULL) {
        g_state_fn(s);
    } else {
        def_state(s);
    }
    s->known |= 1u << PDOS_PR_NONE;
}

void pdos_pend_set_state(PdosPendStateFn fn)
{
    g_state_fn = fn;
}

int pdos_pend_holds(const PdosStep *s, const PdosPendState *st)
{
    if (s->pred >= PDOS_PR_COUNT || (st->known & (1u << s->pred)) == 0u) {
        return 0;
    }
    switch (s->pred) {
    case PDOS_PR_NONE:
        return 1;
    case PDOS_PR_MZ_READY:                      /* IsKeyPending ra 1220:0AA5 after MenuZ's entry of that kind */
        return st->mz_active && st->mz_ready && st->mz_kind == s->arg && st->mz_sel >= 0 &&
               (s->arg != PDOS_MZ_SETUP || st->setup_step == s->arg2);
    case PDOS_PR_MZ_SEL:                        /* the selection read at MenuZ's key poll */
        return st->mz_active && st->mz_ready && st->mz_sel >= 0 && st->mz_sel == s->arg;
    case PDOS_PR_DLG_OPEN:
        return st->dlg >= 0 && st->dlg == s->arg;
    case PDOS_PR_EDIT_FOCUS:
        return st->edit_focus != 0u;
    case PDOS_PR_CURSOR:
        return st->cursor >= 0 && st->cursor == s->arg;
    case PDOS_PR_STACK_WOKEN:
        return st->stack_row >= 0 && st->stack_row == s->arg;
    case PDOS_PR_LB_SEL:                        /* extension D7f */
        return st->lb_open && st->lb_sel >= 0 && st->lb_sel == s->arg;
    case PDOS_PR_LB_DONE:
        return st->lb_open && st->lb_done != 0u;
    default:
        return 0;
    }
}

int pdos_pend_lost(const PdosStep *s, const PdosPendState *st)
{
    if (s->pred >= PDOS_PR_COUNT || (st->known & (1u << s->pred)) == 0u) {
        return 0;
    }
    switch (s->pred) {
    case PDOS_PR_MZ_READY:
        if (s->arg == PDOS_MZ_TITLE) {          /* the title MenuZ comes only in the intro-and-title flow */
            return !(st->scene == PDOS_CS_BOOT || st->scene == PDOS_CS_INTRO || st->scene == PDOS_CS_TITLE);
        }
        if (s->arg == PDOS_MZ_SETUP) {          /* the setup MenuZ comes only after Birth's start (D5) */
            return !(st->scene == PDOS_CS_BIRTH || st->scene == PDOS_CS_SETUP);
        }
        return 0;
    case PDOS_PR_MZ_SEL:                        /* the MenuZ whose selection is awaited has exited */
        return !st->mz_active;
    case PDOS_PR_LB_SEL:                        /* extension D7f: the list dialog has gone */
    case PDOS_PR_LB_DONE:
        return !st->lb_open;
    default:
        return 0;                               /* D5..D7 bring the other scenes' ends; the timeout bounds them */
    }
}

/* ---- logs ------------------------------------------------------------------------------------------------ */
static void log_it(int kind, int step, int why, int n, const HostEvent *ev, uint64_t us)
{
    PdosPendLog l;
    if (g_log == NULL) {
        return;
    }
    memset(&l, 0, sizeof l);
    l.kind = kind;
    l.row = g_p.row;
    l.step = (uint8_t)step;
    l.nsteps = g_p.n;
    if (step >= 0 && step < (int)g_p.n && step < PDOS_PEND_STEPS) {
        l.pred = g_p.step[step].pred;
        l.arg = g_p.step[step].arg;
    }
    l.why = why;
    l.action = g_p.action;
    l.us = us;
    l.n = n;
    l.ev = ev;
    g_log(g_log_ctx, &l);
}

void pdos_pend_set_log(PdosPendLogFn fn, void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

void pdos_pend_stats(PdosPendStats *s)
{
    *s = g_st;
}

const PdosPend *pdos_pend_active(void)
{
    return &g_p;
}

void pdos_pend_reset(void)
{
    memset(&g_p, 0, sizeof g_p);
    memset(&g_st, 0, sizeof g_st);
}

/* ---- start and cancellation (C.13.1, C.13.4) ----------------------------------------------------------- */
static int act_ok(uint8_t kind)
{
    /* produced acts only: OWN is the filter's first step (released at once), never queued */
    return kind == PDOS_A_RETURN || kind == PDOS_A_LETTER || kind == PDOS_A_CLICK || kind == PDOS_A_MOVIE ||
           kind == PDOS_A_LBPICK || kind == PDOS_A_LBHELP;  /* extension D7f */
}

int pdos_pend_start(const PdosStep *s, int n, uint16_t row, uint64_t now_us)
{
    PdosPendState st;
    int why = 0;
    int i;
    int j;
    if (g_p.active) {
        pdos_pend_cancel(PDOS_PC_ACTION, now_us);   /* the filter cancels first (C.13.4); defensive */
    }
    read_state(&st);
    if (s == NULL || n < 1 || n > PDOS_PEND_STEPS) {
        why = PDOS_PF_STEPS;
    }
    for (i = 0; why == 0 && i < n; i++) {
        if (s[i].n < 1u || s[i].n > PDOS_STEP_ACTS) {
            why = PDOS_PF_ACTS;
        } else if (s[i].pred >= PDOS_PR_COUNT || (st.known & (1u << s[i].pred)) == 0u) {
            why = PDOS_PF_PRED;                     /* a state this source cannot tell (D5..D7) */
        } else {
            for (j = 0; j < s[i].n; j++) {
                if (!act_ok(s[i].act[j].kind)) {
                    why = PDOS_PF_ACT;
                    break;
                }
            }
        }
    }
    if (why != 0) {
        g_st.refused++;
        g_p.row = row;
        g_p.n = (uint8_t)(n < 0 ? 0 : (n > 255 ? 255 : n));
        if (s != NULL && n >= 1) {
            g_p.step[0] = s[0];
        }
        g_p.action = pdos_adapt_actions();
        log_it(PDOS_PL_REFUSE, 0, why, 0, NULL, now_us);
        memset(&g_p, 0, sizeof g_p);
        return 0;                                   /* the filter consumes the whole action (PDOS_DIAG_PEND) */
    }
    memset(&g_p, 0, sizeof g_p);
    memcpy(g_p.step, s, sizeof g_p.step[0] * (size_t)n);
    g_p.active = 1u;
    g_p.n = (uint8_t)n;
    g_p.cur = 0u;
    g_p.fresh = 1u;                                 /* C.13.2: nothing more at this sync */
    g_p.action = pdos_adapt_actions();
    g_p.armed_us = now_us;
    g_p.armed_polls = st.mz_polls;                  /* D4cF (R4) */
    g_p.row = row;
    g_st.starts++;
    log_it(PDOS_PL_START, 0, 0, 0, NULL, now_us);
    return 1;
}

void pdos_pend_cancel(int why, uint64_t now_us)
{
    if (!g_p.active) {
        return;
    }
    if (why >= PDOS_PC_ACTION && why <= PDOS_PC_OVERFLOW) {
        g_st.cancels[why]++;
    }
    if (why != PDOS_PC_ACTION) {
        pdos_diag_note(PDOS_DIAG_PEND_CANCEL);      /* the translation's rest is never produced */
    }
    log_it(PDOS_PL_CANCEL, g_p.cur, why, 0, NULL, now_us);
    memset(&g_p, 0, sizeof g_p);
    pdos_seq_pend_cancelled(now_us);                /* D4cF (R1): a preselection without its choice is void */
}

/* ---- release (C.13.2) ------------------------------------------------------------------------------------ */
static int step_release(HostEvent *out, int max, uint64_t now_us)
{
    PdosPendState st;
    HostEvent buf[PEND_RESOLVE_MAX];
    const PdosStep *s;
    int n;
    int i;
    if (!g_p.active) {
        return 0;
    }
    if (g_p.fresh) {
        g_p.fresh = 0u;                             /* started at this sync: its first step was this sync's */
        return 0;
    }
    s = &g_p.step[g_p.cur];
    read_state(&st);
    if (pdos_pend_lost(s, &st)) {
        pdos_pend_cancel(PDOS_PC_STATE, now_us);
        return 0;
    }
    if (now_us > g_p.armed_us && now_us - g_p.armed_us > PDOS_PEND_LIMIT_US) {
        pdos_pend_cancel(PDOS_PC_TIMEOUT, now_us);  /* P22: it never produces input */
        return 0;
    }
    if (!pdos_pend_holds(s, &st)) {
        return 0;
    }
    if (s->pred == PDOS_PR_MZ_SEL && (st.known & PDOS_PK_POLLS) != 0u &&
        st.mz_polls - g_p.armed_polls < PDOS_PEND_SEL_POLLS) {
        return 0;                                   /* D4cF (R4): the click may still be queued */
    }
    n = pdos_adapt_resolve(s, buf, PEND_RESOLVE_MAX);
    if (n < 0) {
        pdos_pend_cancel(PDOS_PC_STATE, now_us);    /* no item, window or point now; another item's letter */
        return 0;
    }
    if (n > PDOS_PEND_EVENTS) {
        pdos_pend_cancel(PDOS_PC_OVERFLOW, now_us);
        return 0;
    }
    if (pdos_adapt_held_press(buf, n)) {
        return 0;                                   /* D4cF (R6): the user still holds that key at the core */
    }
    if (n > max) {
        return 0;                                   /* no room at this sync: the step waits, nothing partial */
    }
    for (i = 0; i < n; i++) {
        out[i] = buf[i];
    }
    g_st.releases++;
    g_st.events += (uint32_t)n;
    log_it(PDOS_PL_RELEASE, g_p.cur, 0, n, out, now_us);
    g_p.cur++;
    g_p.armed_us = now_us;
    g_p.armed_polls = st.mz_polls;                  /* D4cF (R4) */
    if (g_p.cur >= g_p.n) {
        g_st.done++;
        log_it(PDOS_PL_DONE, g_p.cur, 0, 0, NULL, now_us);
        memset(&g_p, 0, sizeof g_p);
    }
    return n;
}

int pdos_pend_release(HostEvent *out, int max, uint64_t now_us)
{
    int n;
    int a;
    if (out == NULL || max < 1) {
        return 0;
    }
    n = step_release(out, max, now_us);
    /* D4b4's Birth auto-continue: once per call, with the room left (it holds its skip without room for 2) */
    a = pdos_seq_autocontinue_release(out + n, max - n, now_us);
    n += a > 0 ? a : 0;
    /* extension D7g: the recommendation's dismissal (the orchestrator's ruling of 2026-10-17 15:46), with the room left */
    a = pdos_reskin_advice_release(out + n, max - n, now_us);
    return n + (a > 0 ? a : 0);
}
