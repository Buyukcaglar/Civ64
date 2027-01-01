/*
 * pdos_tl.h - the timeline engine of area C (extension D4b1; design docs/verify/ext-d1-draft-C.md
 * C.5).  A DOS sequence is a C transcription of the listing's control flow at the level of its waits
 * (a PdosProgFn); the engine runs it on virtual time with the clock model of pdos_clock.h and draws
 * through area B's machine (pdos_draw, pdos_pal) on the machine it is bound to (pdos_mn() in the
 * profile).  The programs themselves are pdos_intro.c (intro, credits, logo; D4b2a), the title box
 * (D4b2b) and Birth (D4b3).
 *
 * Pure: no emulation, no clock source.  Inputs are the virtual times the caller passes (C.5.1), DOS
 * keys (pdos_tl_key) and wakes (pdos_tl_wake); the output is area B's machine and the step log.
 *
 * Event-time ordering (C.5.3).  pdos_tl_run(t) runs every DOS step whose instant is <= t, and before
 * each step the frame routine's effects of every frame passed (fade step, then cycling steps; TIMING 2.5
 * steps 2 and 3), in frame order; the wait ends are computed in closed form, never by a loop over
 * frames.  pdos_tl_key and pdos_tl_wake first run to their time, so a step and an event at the same
 * microsecond take the step first.  Virtual time never decreases: an older time is ignored (a key is
 * then taken at the timeline's current time).  The state at any time therefore depends only on the
 * inputs up to that time, never on how the caller's ticks partition time.
 *
 * Writing a program.  The engine calls prog(tl) at the instant tl->now_us (frame tl->frame, the last
 * frame boundary at or before it; tl->why says why).  The program performs the DOS steps of the listing
 * up to its next wait (drawing with area B's primitives on tl->m, logging them with pdos_tl_step),
 * selects its resume label in tl->pc, calls exactly one wait helper and returns 1; or returns 0 when
 * the sequence has ended (state PDOS_TL_DONE; running cycling slots keep stepping, as DOS's frame
 * routine keeps running, until the timeline is abandoned).  A wait that is already over resumes the
 * program at once at the same instant.
 */
#ifndef PDOS_TL_H
#define PDOS_TL_H

#include <stdint.h>

#include "pdos_clock.h"
#include "pdos_draw.h"
#include "pdos_mach.h"
#include "pdos_pal.h"

/* sequences (PdosTl.seq; the step log's sequence) */
enum PdosSeq {
    PDOS_SEQ_NONE = 0,
    PDOS_SEQ_INTRO,                  /* C.6, C.7 (D4b2) */
    PDOS_SEQ_BIRTH,                  /* C.8 (D4b3) */
    PDOS_SEQ_FX_FADE,                /* C.9 TX effects */
    PDOS_SEQ_FX_DISSOLVE,
    PDOS_SEQ_BLINK,                  /* the text-entry cursor (O23:04B9..0518) */
    PDOS_SEQ_TEST,                   /* test programs (tests/test_timeline.c) */
    PDOS_SEQ_COUNT
};

enum PdosTlState {
    PDOS_TL_IDLE = 0,                /* never started */
    PDOS_TL_RUN,                     /* in a timed or key wait */
    PDOS_TL_HOLD,                    /* in a PDOS_W_HOLD wait: until pdos_tl_wake (T4 holds) */
    PDOS_TL_DONE,                    /* the program returned 0; cycling slots keep stepping */
    PDOS_TL_ABANDONED                /* stopped: slots frozen, nothing changes any more */
};

enum PdosWait {
    PDOS_W_NONE = 0,
    PDOS_W_FRAMES,                   /* wait(n) R:0182:0134 (M8), or an absolute frame */
    PDOS_W_TICK,                     /* S#5 poll until tick >= v, no key test (M7, M8) */
    PDOS_W_TICK_OR_KEY,              /* the same with kbhit on every poll: a pending key ends it */
    PDOS_W_KEY_STEP,                 /* up to `count` x (kbhit, wait(period)): ends at the first test after a key */
    PDOS_W_DUE,                      /* Birth's step function called at every instant until tick >= due (M12) */
    PDOS_W_DISSOLVE,                 /* G#10 (M10) */
    PDOS_W_FADE,                     /* R:0000:04AA / 04D4 busy-wait (M4, M5) */
    PDOS_W_KEY,                      /* until a key is pending */
    PDOS_W_HOLD,                     /* until pdos_tl_wake */
    PDOS_W_FRAMES_OR_KEY             /* to an absolute frame, or until a key is pending (D4b3: Birth's
                                        BUILDING calls, O7:17E4 kbhit at every instant, M12) */
};

enum PdosWhy {                       /* PdosTl.why: why the program was resumed */
    PDOS_WHY_START = 0,              /* pdos_tl_start */
    PDOS_WHY_TIME,                   /* the wait's time end (frames, tick, count) */
    PDOS_WHY_KEY,                    /* a key ended a key-testing wait */
    PDOS_WHY_WAKE,                   /* pdos_tl_wake ended a hold or a wakeable wait */
    PDOS_WHY_FINISH                  /* pdos_tl_finish completed a tail wait at once */
};

/* wait flags (PdosTl.wait_flags) */
#define PDOS_WF_TAIL 0x01u           /* part of a non-interactive tail: completed at once by pdos_tl_finish */
#define PDOS_WF_WAKE 0x02u           /* pdos_tl_wake ends it (always for PDOS_W_HOLD) */

/* DOS keys (C.6.4): the DOS meaning of a pending key */
#define PDOS_KEY_NONE (-1)           /* pdos_tl_getkey with no key pending */
#define PDOS_KEY_ANY 0               /* a key with no meaning beyond "a key" (the core's skip, P25) */
#define PDOS_TL_KEYS 8               /* pending keys kept (model choice); more are dropped */

#define PDOS_TL_SLOTS 8              /* the eight records of R:25CF (TIMING 3.6) */
/* C.5.7: resumes of one pdos_tl_run / finish beyond this are a runaway program: PDOS_DIAG_SEQ and the
 * timeline is abandoned (the whole intro needs about 724 after a pause) */
#define PDOS_TL_RESUME_MAX 65536u

/* M6: a cycling slot.  B's PdosCycle holds the colours and the position (the record's +0..+6, +9);
 * C holds the rate (+7), the running flag (countdown non-zero, +8) and the start frame. */
typedef struct PdosCycleSlot {
    PdosCycle c;
    uint8_t rate;                    /* the stored byte (R:0000:03E9) */
    uint8_t running;                 /* started with a non-zero rate and not stopped */
    int8_t dir;                      /* +1 / -1 of the last R:0000:03FA */
    uint32_t start;                  /* frame of the last R:0000:03FA */
} PdosCycleSlot;

/* M4, M5: the fade in progress (the colours are the session's: DGROUP:BD06 start, DGROUP:BA06 target) */
typedef struct PdosFade {
    uint8_t active;
    uint32_t first;                  /* frame that writes weight t_1 */
    uint32_t frames;                 /* F */
} PdosFade;

/* One DOS program run (the DOS session): what DOS keeps once per run across its sequences.  The fade
 * buffers are DGROUP:BD06 (the DAC snapshot of R:0000:0554) and DGROUP:BA06 (the target copied by
 * R:0000:04AA / 04D4); DOS runs one fade at a time.  fade_measured is DGROUP:0066 non-zero (M4). */
typedef struct PdosTlSession {
    uint8_t fade_measured;
    PdosDac fade_start;
    PdosDac fade_target;
} PdosTlSession;

/* C.5.4: one program step of the step log (timeline.log in the headless harness, D4b2) */
typedef struct PdosLogStep {
    const char *op;                  /* the step's name (static) */
    const char *dos;                 /* its DOS address ("O2:04C1"), or "-" (static) */
    uint8_t seq;                     /* PdosSeq */
    uint32_t frame;                  /* the timeline frame of the instant */
    uint64_t us;                     /* the instant, virtual microseconds */
    int32_t arg;                     /* the step's argument (a column, a key, a frame...) */
} PdosLogStep;
typedef void (*PdosLogFn)(void *ctx, const PdosLogStep *s);

typedef struct PdosTl PdosTl;
/* runs DOS code from tl->pc until the next wait; returns 0 when the sequence has ended */
typedef int (*PdosProgFn)(PdosTl *tl);

/* The listing's locals of each program (the union PdosTl.v); `raw` bounds the union.  Placeholder: the
 * TX effects' PdosFxVars. */
/* The intro's (pdos_intro.c, C.6; extension D4b2a): what O2:0000 keeps across its waits */
typedef struct PdosIntroVars {
    int32_t x;                       /* [bp-48h]: the pan column (loops A, B), then the reveal's x */
    int32_t line;                    /* the stream DGROUP:D768 (O2:0331): CREDITS.TXT records read so far */
    int32_t text;                    /* DGROUP:BA06: the record it holds (0-based); -1 empty (byte 0 is 0) */
    int32_t pre;                     /* DGROUP:6B32: -2 no key read, -1 no shortcut, 0..3 the title item */
    uint32_t f_logo;                 /* frame of slot 4's start (O2:0AAC); PDOS_NONE when the logo is skipped */
    uint32_t f_off;                  /* frame of the cycles off (O2:0B26); PDOS_NONE before */
    uint32_t f_title;                /* frame of the hand-over to R:01A8:0486; PDOS_NONE before */
    int32_t at_title;                /* 1 once the program has handed over */
    int32_t step;                    /* OPT-GFX-PC98-03, the PC-98 program: a fade's pass, or the gleam's step */
} PdosIntroVars;
/* Birth's (pdos_birth.c, C.8; extension D4b3): the DGROUP words of the step function O7:17CF and what
 * the program keeps across its waits */
typedef struct PdosBirthVars {
    int32_t state;                   /* DGROUP:3B62: 0 not started, 1 running, 2..5 the story ended */
    int32_t pic;                     /* DGROUP:3B64: the next picture number */
    int32_t cyc;                     /* DGROUP:3B66: the offset into BIRTH_CYCLE */
    int32_t slots;                   /* DGROUP:3B68: the cycling slots in use */
    int32_t now;                     /* DGROUP:6800: "now" (the sound tick, or the BUILDING quotient) */
    int32_t lines;                   /* DGROUP:6802: the text lines shown */
    int32_t stream;                  /* DGROUP:6804: the next STORY.TXT record; -1 closed (or not open) */
    int32_t due;                     /* DGROUP:6806: the due tick (the weight w while an event runs) */
    int32_t text;                    /* DGROUP:BA06: a STORY.TXT record (0-based), or PDOS_BIRTH_TEXT_* */
    int32_t rd;                      /* [bp-18h]: fscanf's result (1, or -1 at the end of the file) */
    uint32_t fc;                     /* the frame of the last frame-counter clear (R:0000:033E) */
    int32_t ret;                     /* AX of the step function's last return (0, 1) */
    int32_t bld;                     /* 1: the last call drew BUILDING NEW WORLD... (O7:1820..1847) */
    int32_t picno;                   /* the picture of the event in progress (the .PAL's number) */
    int32_t post;                    /* 1 once the program is past the O7:05A0 loop (the post-Birth steps) */
    uint32_t f_end;                  /* the frame of the story's end (state 2, O7:1BB8); PDOS_NONE before */
    uint32_t f_setup;                /* the frame of the hand-over to R:01A8:087C; PDOS_NONE before */
    /* extension BS3: the sync mark of the Birth synchronisation (pdos_bsync.h) */
    int32_t bs_phase;                /* PdosBsPhase */
    int32_t bs_k;                    /* its picture (FADE_OUT, FADE_IN, PIC) or text line (TEXT, CLEAR) */
    uint32_t bs_start;               /* the frame it was set at */
    uint32_t bs_len;                 /* a fade's length in frames (FADE_OUT, FADE_IN, POST_FADE), else 0 */
    /* extension UX5b: 1 once O7:1A59 copied a Birth picture to page 0 (pdos_birth_pictured) */
    int32_t shown;
} PdosBirthVars;

/* OPT-GFX-PC98-03: the PC-98 Birth program's locals (pdos_birth98.c, docs/pc98-graphics-record.md 4.4): DOS's words
 * first (the step function's shared state, the sync marks; v.birth reads them), then the PC-98's own */
#define PDOS_BIRTH98_ES 22           /* [74C8]:006C..0097, words */
typedef struct PdosBirth98Vars {
    PdosBirthVars b;
    int32_t a_tick;                  /* DGROUP:3BB6: the tick of the animation's last step */
    int32_t a_index;                 /* DGROUP:3BB8: its index into the record */
    int32_t a_sub;                   /* DGROUP:3BBA: its sub-step */
    uint32_t a_frame;                /* the frame of its last step (port choice: one a frame at most), PDOS_NONE */
    int32_t a_page;                  /* [3BCE]'s page word: the animation's port A */
    int16_t es[PDOS_BIRTH98_ES];     /* [74C8]:006C..0097, the scenes' positions and flags */
    uint8_t rec[40];                 /* DGROUP:8A8E: SPDATA.DAT's record of the scene: 20 delays, 20 sprites */
    uint8_t pal[16][3];              /* DGROUP:BEF6: the palette the fades work on */
    uint8_t cur[16][3];              /* the fade's colours (root 1000:06A6) */
    uint8_t err[16][3];              /* its error terms */
    int32_t fade;                    /* the fade in progress: 1 out, 0 in */
    int32_t pass;                    /* its passes done */
    PdosP98Spc spc;                  /* DGROUP:BCC8:BCCA: BIRTHn.SPC of the scene (the store's bytes) */
    uint32_t seed;                   /* scene 5's rand: the private generator (port rule) */
} PdosBirth98Vars;
typedef struct PdosFxVars { int32_t w[8]; } PdosFxVars;
#define PDOS_TL_VARS_WORDS 32

struct PdosTl {
    uint8_t seq;                     /* PdosSeq */
    uint8_t state;                   /* PdosTlState */
    uint8_t why;                     /* PdosWhy of the current resume */
    uint8_t finishing;               /* 1 while pdos_tl_finish runs the tail */
    uint8_t in_prog;                 /* 1 while the program runs (the helpers below are refused otherwise) */
    uint16_t pc;                   /* resume point: one label per wait of the transcribed listing */
    PdosGrid grid;                   /* M1: anchored at the start event t0 */
    uint64_t now_us;                 /* virtual time the timeline has run to (never decreases) */
    uint32_t frame;                  /* frames run so far: pdos_frames_done(grid, now_us) */
    uint32_t tune_frame;             /* frame of the last S#1 (M7), or PDOS_NONE */
    int32_t tune;                    /* its tune number */
    uint8_t wait_kind;               /* PdosWait */
    uint8_t wait_flags;              /* PDOS_WF_* */
    uint32_t wait_until;             /* frame at which the wait ends without a key (PDOS_NONE: never) */
    uint32_t wait_from;              /* frame at which it was set */
    uint64_t wait_from_us;           /* instant at which it was set */
    uint32_t wait_period;            /* PDOS_W_KEY_STEP: frames between key tests */
    uint32_t wait_count;             /* PDOS_W_KEY_STEP: key tests */
    uint64_t key_us;                 /* arrival of the earliest pending DOS key, or UINT64_MAX (M8) */
    int16_t key_code;                /* its DOS meaning (PDOS_KEY_ANY, a letter, ...), PDOS_KEY_NONE */
    uint8_t nkeys;
    uint64_t keyq_us[PDOS_TL_KEYS];  /* pending keys, earliest first (keyq[0] is key_us / key_code) */
    int16_t keyq_code[PDOS_TL_KEYS];
    PdosCycleSlot slot[PDOS_TL_SLOTS];   /* M6, slots 1..8 at index 0..7 */
    PdosFade fade;                   /* M4, M5 */
    PdosDissolve dis;                /* M10: B's state, stepped once per DOS frame */
    uint8_t dis_active;
    uint32_t dis_start;              /* frame of the G#10 call; frames dis_start + 1 .. dis_end copy */
    uint32_t dis_end;
    PdosProgFn prog;                 /* bound: pdos_tl_bind */
    PdosMach *m;
    PdosTlSession *ses;
    void *ctx;                       /* the program's inputs owned by the caller (pdos_seq) */
    PdosLogFn log;
    void *log_ctx;
    uint32_t nsteps;                 /* steps logged */
    union {
        PdosIntroVars intro;
        PdosBirthVars birth;
        PdosBirth98Vars birth98;     /* OPT-GFX-PC98-03: begins with PdosBirthVars */
        PdosFxVars fx;
        int32_t raw[PDOS_TL_VARS_WORDS];
    } v;                             /* the listing's locals */
};

/* ---- set-up --------------------------------------------------------------------------------------- */
void pdos_tl_session_init(PdosTlSession *s);
/* an idle timeline bound to its program, machine and session (kept by pdos_tl_start) */
void pdos_tl_bind(PdosTl *tl, PdosProgFn prog, PdosMach *m, PdosTlSession *ses, void *ctx);
/* the step log sink (NULL: no log) */
void pdos_tl_set_log(PdosTl *tl, PdosLogFn fn, void *log_ctx);

/* ---- the engine (C.5.2) ----------------------------------------------------------------------------- */
/* A new run from t0: the grid is anchored at t0, the program runs its first steps at t0 (M2) */
void pdos_tl_start(PdosTl *tl, int seq, uint64_t t0_us);
/* run every DOS step with instant <= t_us, with the frame effects of every frame up to t_us */
void pdos_tl_run(PdosTl *tl, uint64_t t_us);
/* a DOS key becomes pending at t_us (C.5.1 inputs 1 or 3); the program consumes it where the listing
 * reads it (pdos_tl_getkey, pdos_tl_flush) and leaves it where it only tests (pdos_tl_kbhit) */
void pdos_tl_key(PdosTl *tl, uint64_t t_us, int code);
/* an input of the program's context changed at t_us: a hold or a wakeable wait ends there */
void pdos_tl_wake(PdosTl *tl, uint64_t t_us);
/* the core left: stop at the last step with instant <= t_us; running slots stop (the DAC stays) */
void pdos_tl_abandon(PdosTl *tl, uint64_t t_us);
/* abandon, but a non-interactive tail in progress (waits marked PDOS_WF_TAIL) completes at once */
void pdos_tl_finish(PdosTl *tl, uint64_t t_us);
/* the timeline frame a tick at t_us renders (the abandon frame once abandoned) */
uint32_t pdos_tl_frame_at(const PdosTl *tl, uint64_t t_us);
/* RUN or HOLD: the program still runs */
int pdos_tl_running(const PdosTl *tl);

/* ---- for programs (called from a PdosProgFn during a resume) ------------------------------------------ */
/* logs one DOS step at the current instant */
void pdos_tl_step(PdosTl *tl, const char *op, const char *dos, int32_t arg);
/* S#1(n) (R:01A8:046C): the tick counter and the 7-frame divider restart (M7, P29) */
void pdos_tl_tune(PdosTl *tl, int n, const char *dos);
/* S#5: the tick now (0 without a tune) */
uint32_t pdos_tl_tick(const PdosTl *tl);
/* kbhit (R:2045:2098): a key is pending (it is not consumed) */
int pdos_tl_kbhit(const PdosTl *tl);
/* reads (consumes) the earliest pending key: its code, or PDOS_KEY_NONE */
int pdos_tl_getkey(PdosTl *tl, const char *dos);
/* R:0403:4545: every pending key read and discarded (M11: no time) */
void pdos_tl_flush(PdosTl *tl, const char *dos);
/* R:0000:0382 (slot 1..8, else nothing): count = min(hi - lo + 1, 16) entries captured from the DAC
 * now, the rate's low byte stored, the slot stopped; hi <= lo: nothing (0 returned) */
int pdos_tl_cycle_setup(PdosTl *tl, int slot, int rate, int lo, int hi, const char *dos);
/* R:0000:03FA(s): slot |s| started with direction sign(s) at this frame (rate 0 leaves it stopped) */
void pdos_tl_cycle_start(PdosTl *tl, int s, const char *dos);
/* R:0000:042B: the slot stopped; the DAC keeps its colours */
void pdos_tl_cycle_stop(PdosTl *tl, int slot, const char *dos);

/* the waits (exactly one per resume that returns 1) */
void pdos_tl_wait_frames(PdosTl *tl, int32_t n, const char *dos);         /* wait(n), M8 */
void pdos_tl_wait_until_frame(PdosTl *tl, uint32_t f, const char *dos);   /* to an absolute frame */
void pdos_tl_wait_tick(PdosTl *tl, int32_t v, const char *dos);           /* S#5 >= v, no key test */
void pdos_tl_wait_tick_or_key(PdosTl *tl, int32_t v, const char *dos);    /* with kbhit on every poll */
void pdos_tl_wait_due(PdosTl *tl, int32_t due, const char *dos);          /* M12 */
void pdos_tl_wait_key_step(PdosTl *tl, uint32_t period, uint32_t count, const char *dos);
void pdos_tl_wait_key(PdosTl *tl, const char *dos);
/* to the absolute frame f (PDOS_NONE: never) or a pending key, whichever comes first (a key pending
 * when the wait is set ends it at once) */
void pdos_tl_wait_frame_or_key(PdosTl *tl, uint32_t f, const char *dos);
void pdos_tl_hold(PdosTl *tl, const char *dos);
/* R:0000:04AA / 04D4 (steps): the fade from the DAC now to `target`, then the busy-wait to its end
 * (M4: one more frame for the session's first fade; M5 weights) */
void pdos_tl_fade(PdosTl *tl, const PdosDac *target, int steps, const char *dos);
/* G#10(src_page, c): the dissolve to page 0 and its wait (M10); c = 0 or page 0 completes at once */
void pdos_tl_dissolve(PdosTl *tl, int src_page, uint16_t c, const char *dos);
/* flags for the wait just set */
void pdos_tl_tail(PdosTl *tl);       /* PDOS_WF_TAIL */
void pdos_tl_wakeable(PdosTl *tl);   /* PDOS_WF_WAKE */

#endif /* PDOS_TL_H */
