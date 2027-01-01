/*
 * pdos_intro.h - the DOS intro, credits and logo program (extension D4b2a; design
 * docs/verify/ext-d1-draft-C.md C.6; docs/dos/TIMING.md 5.2, 5.3; docs/dos/SCENES.md 4, 5).  The C
 * transcription of O2:01CD..0BD6 at the level of its waits, run by the timeline engine (pdos_tl.h) on
 * area B's machine: the preparation of pages 1 and 2 and the palette, the two pan loops with the 24
 * credit lines of CREDITS.TXT, the shortcut read at O2:09D7, the logo wait, reveal and hold, the
 * cycles off, the dissolve and the show.  The program ends where O2:0000 returns (O2:0BD6): the next
 * DOS step is the title menu R:01A8:0486, which is D4b2b's (C.7); see PDOS_INTRO_PC_TITLE.
 *
 * Pure presentation: no emulation, no clock source, no generator (pdos_rand is never called; C.15.1
 * item 7).  Data at run time through E's store: LOGO.PIC, BIRTH0.PIC, BIRTH1.PIC (pictures and
 * palettes) and CREDITS.TXT (pdos_text_line); code immediates are the constants below with their
 * listing address.  Both paths of DGROUP:D762 are transcribed, by the machine's driver (PdosMach.vga;
 * OPT-GFX-EGA-03, docs/dos/EGA-BRANCHES.md 2): on EGA page 3 is cleared (O2:01EF..0202) and the root's
 * map applied (O2:020E), no slot is started (O2:02FC, 0A89), the credits take colours 7, 15, 15, each
 * column is composed on pages 0 and 3 in turn and shown with G#31 after a black pixel at (0, 0) of page
 * 0 (O2:03BB..03D2, 0442..0473, 06A6..06BD, 079C..07CD), and the logo's end sets the current port's
 * page to 0 instead of stopping the slots (O2:0B26..0B4E).  Portable C (DESIGN.md 1).
 *
 * OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.2): on the PC-98 driver's machine (PdosMach.p98) the program bound
 * is the PC-98 edition's own, OVL04 1000:02B4..08D0 (pdos_intro_p98_prog), in DOS pixels on the k = 2 ports: fades,
 * one pan over BIRTH0.PIC and BIRTH1.PIC with the edition's CREDITS.TXT drawn on the screen, then LOGO.PIC with a
 * gleam.  A key ends the pan only; there is no shortcut (pdos_intro_preselect is never 0..3).  The data: the PC-98
 * store (pdos_p98st.h).
 *
 * Use (the sequencer, D4b2b):
 *   pdos_intro_bind(&tl, pdos_mn(), &session, &ctx);  pdos_tl_set_log(&tl, sink, sink_ctx);
 *   pdos_intro_start(&tl, t0);           t0: CreateSequencePlayer 10B0:008A, ra 11E0:00A5 (C.6.1)
 *   pdos_tl_run / pdos_tl_key (PDOS_KEY_ANY or 'N', 'L', 'E', 'C') as C.6.4 says;
 *   pdos_tl_finish when the core leaves first (C.6.6: only the dissolve is a tail), then pdos_intro_settle;
 *   pdos_intro_at_title / pdos_intro_preselect at the hand-over.
 */
#ifndef PDOS_INTRO_H
#define PDOS_INTRO_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_shapes.h"
#include "pdos_tl.h"

/* ---- code immediates (C.5.5), each with its listing address -------------------------------------- */
#define PDOS_INTRO_COLS 320          /* O2:04D2, O2:083B: cmp [bp-48h], 140h (columns 0..319 of each loop) */
#define PDOS_INTRO_RATE_MUL 21       /* O2:047D, O2:04A7, O2:07D7, O2:080D: mov ax, 15h; imul (21/4 ticks a column) */
#define PDOS_INTRO_RATE_SHIFT 2      /* O2:048A..048D, O2:07E7..07EA: mov cx, 2; sar ax, cl (the /4) */
#define PDOS_INTRO_B_BASE 0x1A40     /* O2:07DD, O2:0813: add ax, 1A40h (6,720: loop B continues loop A) */
#define PDOS_INTRO_KEY_END 0x3E7     /* O2:04CA, O2:0833: x := 999 ends the loop */
#define PDOS_INTRO_LOGO_TICK 0x0D87  /* O2:0A1E: cmp ax, 0D87h (3,463) */
#define PDOS_INTRO_TUNE 3            /* O2:0339: S#1(3) */
#define PDOS_INTRO_STRIP_W 4         /* O2:0AC8 (width 4), O2:0AEB (add [bp-48h], 4) */
#define PDOS_INTRO_HOLD_PERIOD 5     /* O2:0AFD: wait(5) */
#define PDOS_INTRO_HOLD_COUNT 100    /* O2:0B0C: cmp [bp-48h], 64h */
#define PDOS_INTRO_DISSOLVE_SRC 1    /* O2:0B87: G#10's page 1 */
#define PDOS_INTRO_DISSOLVE_C 20     /* O2:0B83: G#10's duration 14h */
/* the cycling set-ups (O2:02F4, O2:0AA0: R:0000:0382(slot, rate, lo, hi); TIMING 5.6) */
#define PDOS_INTRO_SLOT_PAN 1        /* O2:02F0 */
#define PDOS_INTRO_SLOT_LOGO 4       /* O2:0A9C */
#define PDOS_INTRO_CYCLE_RATE 14     /* O2:02EC, O2:0A98: 0Eh */
#define PDOS_INTRO_PAN_LO 146        /* O2:02E8: 92h */
#define PDOS_INTRO_PAN_HI 152        /* O2:02E4: 98h */
#define PDOS_INTRO_LOGO_LO 224       /* O2:0A94: 0E0h */
#define PDOS_INTRO_LOGO_HI 239       /* O2:0A90: 0EFh */
/* the logo sprite [bp-4Eh]: GrabSprite G#2(1, 0, 64, 320, 80) at O2:023E (pushes O2:022B..023D) */
#define PDOS_INTRO_LOGO_Y 64
#define PDOS_INTRO_LOGO_W 320
#define PDOS_INTRO_LOGO_H 80

/* DGROUP:6B32, the title item the intro preselects (C.6.4) */
#define PDOS_INTRO_PRE_NONE (-2)     /* O2:09D7: no key read (the logo path runs) */
#define PDOS_INTRO_PRE_KEY (-1)      /* O2:09E6 (a key without a shortcut) and O2:0B20 (after the hold) */

/* The resume points (PdosTl.pc): one per wait of the listing, named after the address the program
 * resumes at.  PDOS_INTRO_PC_START is the start (T1); PDOS_INTRO_PC_TITLE marks the hand-over: the
 * program has returned (state PDOS_TL_DONE) where O2:0000 returns (O2:0BD6) and the title menu
 * R:01A8:0486 is next (D4b2b, C.7). */
enum PdosIntroPc {
    PDOS_INTRO_PC_START = 0,         /* O2:01CD: the untimed preparation, placed at t0 (C.6.1) */
    PDOS_INTRO_PC_O2_04C1,           /* after loop A's tick wait O2:04A0..04BF: the key test */
    PDOS_INTRO_PC_O2_082A,           /* after loop B's tick-or-key wait O2:07FD..0828: the key test */
    PDOS_INTRO_PC_O2_0A53,           /* after the logo wait O2:0A19..0A23: the logo set-up */
    PDOS_INTRO_PC_O2_0AE8,           /* after a reveal wait(1) (R:0182:0134 called at O2:0AE3) */
    PDOS_INTRO_PC_O2_0B1B,           /* after the hold O2:0AF6..0B19 (100 x kbhit, wait(5)): the flush */
    PDOS_INTRO_PC_O2_0B90,           /* after the dissolve G#10(1, 20) (O2:0B8B): the show */
    PDOS_INTRO_PC_TITLE              /* the hand-over to R:01A8:0486 (not a wait: the program has ended) */
};

/* What the program keeps outside the timeline (owned by the caller, pdos_seq): the logo sprite that
 * DOS keeps in the driver's sprite arena from its grab (O2:023E) to its release (R:1DC4:0523,
 * O2:0BCA).  About 25 KB; static memory in the caller. */
#define PDOS_INTRO_P98_LINES 40      /* the PC-98 CREDITS.TXT records kept (it has 31) */
typedef struct PdosIntroCtx {
    PdosShape logo;                  /* [bp-4Eh]: w, h 0 when nothing was grabbed */
    uint8_t logo_px[PDOS_INTRO_LOGO_W * PDOS_INTRO_LOGO_H];
    /* OPT-GFX-PC98-03, the PC-98 program: DGROUP:BEF6 (the palette a picture load fills), the fade's colours and
     * error terms (1000:06A6's [bp-32h], [bp-66h]) or the gleam's copy (OVL04 1000:0000), and CREDITS.TXT's records
     * (offsets into the store's bytes) */
    uint8_t p98_pal[16][3];
    uint8_t p98_cur[16][3];
    uint8_t p98_err[16][3];
    uint16_t p98_off[PDOS_INTRO_P98_LINES];
    uint8_t p98_len[PDOS_INTRO_P98_LINES];
    int32_t p98_lines;
} PdosIntroCtx;

/* OPT-GFX-PC98-03: the PC-98 program's resume points (PdosTl.pc), after PDOS_INTRO_PC_START; it ends at
 * PDOS_INTRO_PC_TITLE as the DOS program does */
enum PdosIntroP98Pc {
    PDOS_INTRO_P98_FADE_OUT1 = 32,   /* a pass of the fade out at OVL04 1000:0440 */
    PDOS_INTRO_P98_FADE_IN1,         /* a pass of the fade in at 04A3 */
    PDOS_INTRO_P98_PAN,              /* after a column's wait (0810), the key test 0818 */
    PDOS_INTRO_P98_FADE_OUT2,        /* a pass of the fade out at 0840 */
    PDOS_INTRO_P98_FADE_IN2,         /* a pass of the fade in at 0880 */
    PDOS_INTRO_P98_HOLD1,            /* after wait(120) at 088C */
    PDOS_INTRO_P98_GLEAM,            /* after a gleam step's wait(1) (OVL04 1000:0000) */
    PDOS_INTRO_P98_HOLD2             /* after wait(120) at 08AB */
};

/* where an intro is, for the adapter (C.12.1): */
enum { PDOS_INTRO_PH_PAN = 0,        /* a key now is the pan's (DOS: read at O2:09D7; PC-98: ends the pan) */
       PDOS_INTRO_PH_DISSOLVE,       /* DOS: waiting in G#10 (O2:0B8B) */
       PDOS_INTRO_PH_LATE };         /* any other point */

/* an idle intro timeline bound to its machine (pdos_mn() in the profile), session and context (NULL:
 * the module's own); then pdos_tl_set_log as for any timeline */
void pdos_intro_bind(PdosTl *tl, PdosMach *m, PdosTlSession *ses, PdosIntroCtx *ctx);
/* C.6.1 (T1): the intro from t0, the probe CreateSequencePlayer 10B0:008A with ra 11E0:00A5; the
 * preparation, the tune start S#1(3) and loop A's column 0 run at t0 (M2) */
void pdos_intro_start(PdosTl *tl, uint64_t t0_us);
/* the program (PdosProgFn), bound by pdos_intro_bind: DOS's, or (OPT-GFX-PC98-03) the PC-98 edition's on a machine
 * of the PC-98 driver */
int pdos_intro_prog(PdosTl *tl);
int pdos_intro_p98_prog(PdosTl *tl);
/* PDOS_INTRO_PH_* of a running intro (either program) */
int pdos_intro_phase(const PdosTl *tl);
/* 1 once the program has reached the hand-over (PDOS_INTRO_PC_TITLE) */
int pdos_intro_at_title(const PdosTl *tl);
/* After pdos_tl_finish or pdos_tl_abandon of an intro on EGA (a port decision, OPT-GFX-EGA-03): DOS always reaches
 * O2:0BAB..0BB6, which leaves page 0 shown and the current port on page 0; an intro stopped before them leaves
 * the toggle's page.  The shown page is copied into page 0, page 0 shown (G#31) and the port set to page 0, so
 * the next scene draws on the screen it shows.  Nothing on VGA or for another program. */
void pdos_intro_settle(PdosTl *tl);
/* DGROUP:6B32: PDOS_INTRO_PRE_NONE, PDOS_INTRO_PRE_KEY or the title item 0..3 (N, L, E, C) */
int pdos_intro_preselect(const PdosTl *tl);

#endif /* PDOS_INTRO_H */
