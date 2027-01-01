/*
 * pdos_pend.h - the DOS profile's pending translations (extension D4c2; prompt 5.6 I1, I4; design
 * docs/verify/ext-d1-draft-C.md C.13, OPEN.md P22).  The filter stage (pdos_adapt.h) decides a user action
 * at its sync; when its translation has steps that must wait for a core state (the core's title MenuZ in its
 * input loop, a selection, later a dialog, the focus, a cursor or a stack wake), those steps are kept here,
 * one translation at a time, and released one step per input-taking sync when the step's predicate holds on
 * the scene machine's state (pdos_seq_core, C.13.3).
 *
 * Release (C.13.2).  present_input_release (input.c) calls pdos_pend_release once per input-taking sync,
 * after all of that sync's host events have been through the filter and the note, so a new user action of the
 * same sync has already cancelled (C.13.4) and the released events are posted after the user's own events.
 * At most one step per sync: a translation started at this sync (its first step released by the filter, or
 * none) releases nothing before the next sync, and after a release the next step is armed (armed_us = now).
 * A step is resolved into Windows-form events (frame 0) at its release by pdos_adapt_resolve, so an item's
 * control point and letter are read at that instant.  pdos_pend_release then calls D4b4's Birth auto-continue
 * (pdos_seq_autocontinue_release) with the room left, once per call: input.c has one pending release; extension D7g:
 * then the science advisor's recommendation's dismissal (pdos_reskin_advice_release, the orchestrator's ruling of
 * 2026-10-17 15:46: Return once while the DOS graphics show DOS's no-wait box), the second exception to I1 below.
 *
 * Cancellation (C.13.4).  Another user action (a key press that is not a repeat, a character, a button press)
 * cancels the active translation before the new action is decided, on any frame (pdos_adapt_filter and
 * pdos_adapt_note call pdos_pend_cancel(PDOS_PC_ACTION)); the predicate's scene ending cancels
 * (PDOS_PC_STATE: the title MenuZ left before the step, the core out of the title or setup flow); a step
 * waiting more than PDOS_PEND_LIMIT_US of virtual time since it was armed is cancelled (PDOS_PC_TIMEOUT; P22's
 * choice, 10 s); a step that resolves into more than PDOS_PEND_EVENTS events is cancelled (PDOS_PC_OVERFLOW).
 * A cancellation never produces input (I1: the timeout only cancels).  A translation the structure cannot hold
 * (more than PDOS_PEND_STEPS steps, more than PDOS_STEP_ACTS acts in a step, an act that is not a produced key
 * or click, or a predicate the state source cannot tell) is refused at its start: the filter then consumes the
 * whole action with PDOS_DIAG_PEND, never part of it.
 *
 * I1 (C.13.5).  Every produced event is one a user can produce on the Windows profile (pdos_adapt_resolve:
 * keys with their characters, left presses and releases and moves at device points of the core's own
 * windows); a translation exists only because of one user action (the filter starts it while deciding that
 * action); nothing time-driven creates or releases one.
 *
 * P0: reads only the sequencer's state (or the test hook), writes its own memory, posts nothing (input.c
 * returns the events to host_sync.c), never reads g_randSeed.  Portable C (DESIGN.md 1).
 *
 * Review fixes (extension D4cF; docs/verify/ext-d4c-review.md R1, R4, R6):
 *   - R1: every cancellation calls the sequencer's pdos_seq_pend_cancelled (a DOS intro shortcut's
 *     preselection is void once its translation can no longer give the core its choice);
 *   - R4: an MZ_SEL step follows a click (its move, press and release); MenuZ's key poll (IsKeyPending,
 *     1220:0AA0) takes key messages before its loop retrieves the click's (one input message per loop
 *     iteration, PeekMessage PM_REMOVE at 1220:0ACE), so a Return released at the first poll that reads
 *     the selection k could overtake a click whose control already was k's selection.  The click's
 *     release reaches the item control (RandomRadioProc 1058:0789: WM_COMMAND to MenuZSubclassWndProc,
 *     which sets g_menuSelection at 1220:1516..152B) at the latest in the third loop iteration after the
 *     sync that armed the step, so the step is released only once the core has polled its keys
 *     PDOS_PEND_SEL_POLLS times since it was armed (the arming sync may fall anywhere in an iteration) and
 *     the selection is k at that poll.  A state source that does not count polls (PDOS_PK_POLLS clear: a
 *     test's) keeps the selection rule alone;
 *   - R6: a step whose events press a key the core holds down from the user (pdos_adapt_held_press) waits,
 *     as for no room, until the user's release has been posted: a produced press never meets the user's
 *     own held key (its previous-state bit, a second release).
 */
#ifndef PDOS_PEND_H
#define PDOS_PEND_H

#include <stdint.h>

#include "host.h"
#include "pdos_adapt.h"

#define PDOS_PEND_LIMIT_US 10000000u /* P22's choice, per step (C.13.4): virtual microseconds */
#define PDOS_PEND_SEL_POLLS 4u       /* D4cF (R4): an MZ_SEL step's key polls since it was armed: the click's 3
                                        messages, one per MenuZ loop iteration, and one for the arming's place */

/* the active translation (C.13.1; the steps are pdos_adapt.h's symbolic PdosStep) */
typedef struct PdosPend {
    uint8_t active;                  /* a translation is waiting */
    uint8_t n;                       /* its queued steps */
    uint8_t cur;                     /* the step armed now */
    uint8_t fresh;                   /* started at this sync: nothing released before the next (C.13.2) */
    uint32_t action;                 /* the ordinal of the user action that created it (pdos_adapt_actions) */
    uint64_t armed_us;               /* when the current step began to wait */
    uint16_t row;                    /* the adapter row (index into pdos_adapt_rows; logs) */
    PdosStep step[PDOS_PEND_STEPS];
    uint32_t armed_polls;            /* D4cF (R4): the state's mz_polls when the current step was armed */
} PdosPend;

/* the queue's entries (pdos_adapt.h's PdosPendOps; pdos_adapt.c's default) */
int pdos_pend_start(const PdosStep *s, int n, uint16_t row, uint64_t now_us);
void pdos_pend_cancel(int why, uint64_t now_us);
const PdosPendOps *pdos_pend_ops(void);
/* present_input_release's (input.c's default PiDispatch.pend_release): 0..max events (frame 0) */
int pdos_pend_release(HostEvent *out, int max, uint64_t now_us);
/* forgets the active translation and the counters (pdos_seq_reset); the state hook and the log stay */
void pdos_pend_reset(void);

/* ---- the predicates (C.13.3): read only the scene machine's state; none reads time ------------------------ */
typedef struct PdosPendState {
    uint32_t known;                  /* 1u << PDOS_PR_*: the predicates this source can tell */
    uint8_t scene;                   /* the core's scene (PdosCoreScene) */
    uint8_t mz_active, mz_ready;     /* MenuZ entered; its input loop waiting (IsKeyPending ra 1220:0AA5) */
    uint8_t mz_kind;                 /* PDOS_MZ_* */
    int8_t mz_sel;                   /* its selection, -1 none */
    uint8_t setup_step;              /* the setup step (D5) */
    int16_t dlg;                     /* the dialog open, enabled and not being destroyed, -1 none (D5..D7) */
    uint8_t edit_focus;              /* the EDIT control 450 has the focus (D5) */
    int16_t cursor;                  /* the core's cursor id, -1 unknown (D5) */
    int16_t stack_row;               /* the row of the last DrawUnitStackList wake from ra 11C0:334F, -1 none (D6) */
    int16_t lb_sel;                  /* extension D7f: the active dialog's list box's selection, -1 none */
    uint8_t lb_done;                 /* extension D7f: its selection and first item are the last pick's prediction */
    uint8_t lb_open;                 /* extension D7f: a list dialog of pdos_rdlg is active */
    uint32_t mz_polls;               /* D4cF (R4): MenuZ's key polls so far (PdosCore.mz_polls), with PDOS_PK_POLLS */
} PdosPendState;
/* PdosPendState.known: the source counts MenuZ's key polls (mz_polls; D4cF, R4); the default source does */
#define PDOS_PK_POLLS 0x80000000u
/* the state source: NULL restores the default, the sequencer (pdos_seq_core), which tells NONE, MZ_READY and
 * MZ_SEL in D4 (the other predicates' state comes with D5..D7; extension D7f: and pdos_rdlg_pend_state's LB_SEL,
 * LB_DONE and STACK_WOKEN); kept across resets */
typedef void (*PdosPendStateFn)(PdosPendState *s);
void pdos_pend_set_state(PdosPendStateFn fn);
/* 1 when step s may be released on st, 0 not yet (the state alone: the release adds MZ_SEL's key polls since
 * the arming, D4cF R4) */
int pdos_pend_holds(const PdosStep *s, const PdosPendState *st);
/* 1 when s's scene has ended on st (PDOS_PC_STATE): MZ_READY of the title while the core is outside its intro
 * and title, of the setup outside Birth and the setup; MZ_SEL once its MenuZ has exited */
int pdos_pend_lost(const PdosStep *s, const PdosPendState *st);

/* ---- logs and counters (the headless adapt.log, C.13.4, C.15.4; tests) ------------------------------------ */
enum { PDOS_PL_START = 1, PDOS_PL_RELEASE, PDOS_PL_DONE, PDOS_PL_CANCEL, PDOS_PL_REFUSE };
typedef struct PdosPendLog {
    int kind;                        /* PDOS_PL_* */
    uint16_t row;                    /* the adapter row (index into pdos_adapt_rows) */
    uint8_t step;                    /* RELEASE, CANCEL: the step (0-based in the queue); START: 0 */
    uint8_t nsteps;                  /* the queued steps */
    uint8_t pred;                    /* the step's predicate (PDOS_PR_*; START, REFUSE: the first step's) */
    int16_t arg;                     /* and its argument */
    int why;                         /* CANCEL: PDOS_PC_*; REFUSE: the reason (PDOS_PF_*) */
    uint32_t action;                 /* the user action's ordinal */
    uint64_t us;                     /* the instant (the sync's virtual time) */
    int n;                           /* RELEASE: the events */
    const HostEvent *ev;             /* RELEASE: the events (valid during the call only) */
} PdosPendLog;
/* the reasons of a refused start */
enum { PDOS_PF_STEPS = 1, PDOS_PF_ACTS, PDOS_PF_PRED, PDOS_PF_ACT };
typedef void (*PdosPendLogFn)(void *ctx, const PdosPendLog *l);
void pdos_pend_set_log(PdosPendLogFn fn, void *ctx);   /* NULL: none; kept across resets */

typedef struct PdosPendStats {
    uint32_t starts, refused, releases, done;
    uint32_t cancels[PDOS_PC_OVERFLOW + 1];   /* by PDOS_PC_* (index 0 unused) */
    uint32_t events;                          /* events released */
} PdosPendStats;
void pdos_pend_stats(PdosPendStats *s);
/* the active translation (tests) */
const PdosPend *pdos_pend_active(void);

#endif /* PDOS_PEND_H */
