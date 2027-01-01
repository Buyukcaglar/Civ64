/*
 * pdos_birth.h - the DOS Birth program (extension D4b3; design docs/verify/ext-d1-draft-C.md C.8;
 * docs/dos/TIMING.md 5.5, 5.4; docs/dos/SCENES.md 7.1, 7.3, 8, 1 steps 7..10).  The C transcription of
 * the step function O7:17CF..1BE2 (C.8.3: exactly, Open C-5) at the level of its waits, of the parts of
 * its caller O7:0012 that are presentation (O7:002C..0055 before the first call, O7:05A0..05D3 after
 * the generation) and of the post-Birth transition R:01A8:0533..0875, run by the timeline engine
 * (pdos_tl.h) on area B's machine.
 *
 * The step function on the model (M12, C.8.1, C.8.5): DOS calls O7:17CF from the generation's loops and,
 * once DGROUP:67FC = 1, from the loop O7:05A0..05A6 until it returns 0.  The DOS world generation is the
 * core's: the calls happen at every instant from t0, and 67FC follows the core (PdosBirthCtx.world_done,
 * BeginWorldCreation's exit).  A call that only compares (not due) changes nothing, so the program waits
 * for the due tick (PDOS_W_DUE); after the story (state >= 2) with the world still running, the calls
 * that change the screen are those at the BUILDING blink's quotient changes, a key or the world flag
 * (a wakeable frame-or-key wait); a call that returns 0 with the world done ends Birth, and the program
 * continues with O7:05A8 and the post-Birth steps (C.8.7's T4 next screen, held at R:01A8:087C).
 *
 * Both paths of DGROUP:D762 are transcribed, by the machine's driver (PdosMach.vga; OPT-GFX-EGA-03,
 * docs/dos/EGA-BRANCHES.md 3): on EGA a picture event stops no slot (O7:19FA), loads the picture through its E0
 * table, shows it without the fade out (O7:1A2E) and goes to the schedule without the palette, fade in and slots
 * (O7:1A66 -> 1B29), so BA06 keeps the decoder's dictionary (PDOS_BIRTH_TEXT_DICT); the story's end stops no slot
 * (O7:1B99), and the post-Birth transition has no fade (R:01A8:081B).
 * Not modelled: the generation's own drawing into page 1 (O7:006B, O7:058E and its stages; C.8.1 "the DOS
 * world generation is replaced by the core's"), R:01A8:02A4 (O7:0024, R:01A8:0588; no visible output),
 * O5:1455 (shapes cut, no visible output, SCENES 1 step 8), the sound (S#1's tunes only restart the
 * counter, M7).
 *
 * Pure presentation: no emulation, no clock source, no generator (pdos_rand is never called; C.15.1
 * item 7).  Data at run time through E's store: STORY.TXT (pdos_text_line), BIRTH1..8.PIC/.PAL, SP299.PIC,
 * SP257.PIC and MAP.PIC, the registry tables BIRTH_CYCLE and BIRTH_SCHEDULE, and two DGROUP ranges read
 * with local descriptors (pdos_table_resolve): the initial words DGROUP:3B62..3B69 and the string
 * DGROUP:3B28 (no registry row; see the record).  Portable C (DESIGN.md 1).
 *
 * Use (the sequencer, pdos_seq.c):
 *   pdos_birth_bind(&tl, pdos_mn(), &session, &ctx);  pdos_tl_set_log(&tl, sink, sink_ctx);
 *   pdos_birth_start(&tl, t0);           t0: SeekSequence 10B0:005B entry, ra 11E0:01AA (C.8.1)
 *   pdos_tl_run / pdos_tl_key(PDOS_KEY_ANY) at the core's Birth skip (SetGameCursor ra 11E0:094E);
 *   ctx.world_done := 1 at BeginWorldCreation's exit, then pdos_tl_wake (C.8.6);
 *   the core's DestroySequencePlayer (ra 11E0:01E8) before pdos_birth_in_post: pdos_tl_abandon, then the
 *   post-Birth transition on a second timeline: pdos_birth_bind + pdos_birth_post_start (C.8.8).
 */
#ifndef PDOS_BIRTH_H
#define PDOS_BIRTH_H

#include <stdint.h>

#include "pdos_mach.h"
#include "pdos_tl.h"

/* ---- code immediates (C.5.5), each with its listing address -------------------------------------- */
/* O7:183E, 18D6, 1962, 1983: mov ax, 0A0h pushed twice, R:0182:00B3's centre x and its y */
#define PDOS_BIRTH_TEXT_CX 0xA0
#define PDOS_BIRTH_TEXT_Y 0xA0
#define PDOS_BIRTH_FONT 7            /* O7:1896: mov word ptr [bx+10h], 7 */
#define PDOS_BIRTH_DIM 3             /* O7:18D2, 195E: the colour of the dim and of the first text draw */
#define PDOS_BIRTH_BRIGHT 0x0B       /* O7:197F: the second text draw */
#define PDOS_BIRTH_DIM_LINES 0x28    /* O7:18CB: the dim step while fewer than 40 lines were shown */
#define PDOS_BIRTH_W_DIM 5           /* O7:18E7: wait(5) after the dim */
#define PDOS_BIRTH_W_PAUSE 0x0A      /* O7:1952: wait(10) */
#define PDOS_BIRTH_W_TEXT 5          /* O7:1973: wait(5) between the two text draws */
#define PDOS_BIRTH_W_END 0xB4        /* O7:1B70: wait(180) at the end of the file */
#define PDOS_BIRTH_MARKER_MAX 3      /* O7:19A6: cmp ax, 3; jle: a line of at most 3 characters is a picture */
#define PDOS_BIRTH_LONG 0x13         /* O7:1B35: a text line of more than 19 characters: w + 1 */
#define PDOS_BIRTH_W_TEXT_LINE 2     /* O7:19CF: add [6806h], 2 */
#define PDOS_BIRTH_DUE_MUL 0x2D      /* O7:1B42: mov ax, 2Dh; imul [6806h] (45 w) */
#define PDOS_BIRTH_DUE_MAX 0x7FFF    /* O7:1B3E: R:1DC4:007C's upper bound */
#define PDOS_BIRTH_TUNE_OFF 1        /* O7:19B7, 1B88: S#1(1) (R:01A8:046C) */
#define PDOS_BIRTH_TUNE 4            /* O7:19C3: S#1(4) */
#define PDOS_BIRTH_FADE_STEPS 8      /* O7:1A35 (to black), O7:1A8F (to BIRTHn.PAL) */
#define PDOS_BIRTH_CYCLE_NUM 0x12C   /* O7:1AD8: 300 / speed (div, unsigned) */
#define PDOS_BIRTH_STRIP_Y 0xA0      /* O7:193F, 192C: the strip's rows 160.. */
#define PDOS_BIRTH_STRIP_H 8         /* O7:1937 */
#define PDOS_BIRTH_LAST_STATE 5      /* O7:17ED, 17F8: the state advances to 5 */
#define PDOS_BIRTH_CLEAR_X 0x28      /* O7:180E: FillRect(40, 160, 240, 8, 0) */
#define PDOS_BIRTH_CLEAR_W 0xF0      /* O7:1806 */
#define PDOS_BIRTH_BLINK 0x3C        /* O7:1826: the frame counter divided by 60 */
#define PDOS_BIRTH_BLINK_ON 0x0F     /* O7:1835: an odd quotient: colour 15, else 3 (O7:183A) */
#define PDOS_BIRTH_POST_FONT 1       /* O7:05AC: mov word ptr [bx+10h], 1 */
#define PDOS_BIRTH_POST_FADE 5       /* R:01A8:083C: R:0000:04D4(5, 0, 0, 0) */

/* DGROUP:BA06 as a text (PdosBirthVars.text): a record of STORY.TXT (0-based), or one of these */
#define PDOS_BIRTH_TEXT_EMPTY (-1)   /* O7:188A: strcpy(BA06h, DGROUP:3B4B), an empty string */
#define PDOS_BIRTH_TEXT_FADE (-2)    /* the last fade's target, 768 bytes copied there by R:0000:04AA / 04D4
                                        (TIMING 3.5): read as a string up to its first zero byte */
#define PDOS_BIRTH_TEXT_DICT (-3)    /* EGA: the picture decoder's dictionary, entry 0 FFFFh 00h (R:0000:1282..12A3)
                                        after a load with no fade: the string FFh FFh (EGA-BRANCHES 3) */

/* The resume points (PdosTl.pc), one per wait, named after the address the program resumes at */
enum PdosBirthPc {
    PDOS_BIRTH_PC_START = 0,         /* O7:0012 at t0 (the post-Birth start for a PDOS_SEQ_FX_FADE timeline) */
    PDOS_BIRTH_PC_O7_17CF,           /* the next call that does anything: at the due tick (O7:18B0, M12) */
    PDOS_BIRTH_PC_O7_17E4,           /* the next BUILDING call: a quotient change, a key or the world flag */
    PDOS_BIRTH_PC_O7_18F3,           /* after the dim's wait(5) (O7:18EB) */
    PDOS_BIRTH_PC_O7_195E,           /* after the pause wait(10) (O7:1956) */
    PDOS_BIRTH_PC_O7_197F,           /* after the text's wait(5) (O7:1977) */
    PDOS_BIRTH_PC_O7_1A41,           /* after the fade to black (O7:1A39) */
    PDOS_BIRTH_PC_O7_1A9B,           /* after the fade to BIRTHn.PAL (O7:1A93) */
    PDOS_BIRTH_PC_O7_1B7C,           /* after the end's wait(180) (O7:1B74) */
    PDOS_BIRTH_PC_R_01A8_0848,       /* after the post-Birth fade to black (R:01A8:0840) */
    PDOS_BIRTH_PC_SETUP,             /* the hand-over to the setup R:01A8:087C (not a wait: the program ended) */
    /* OPT-GFX-PC98-03: the PC-98 program's (pdos_birth98.c), named after OVL09's addresses */
    PDOS_BIRTH98_PC_CALL,            /* the next call that does anything: the due tick, an animation step, a key */
    PDOS_BIRTH98_PC_BUILDING,        /* the next BUILDING call: a quotient change or the world flag */
    PDOS_BIRTH98_PC_195A,            /* after wait(5) (1952) */
    PDOS_BIRTH98_PC_19C5,            /* after wait(10) (19BD) */
    PDOS_BIRTH98_PC_1ADC,            /* in the fade out of a picture event (1AD7) */
    PDOS_BIRTH98_PC_1BD9,            /* in its fade in (1BD4) */
    PDOS_BIRTH98_PC_1CE8,            /* after the end's wait(120) (1CE0) */
    PDOS_BIRTH98_PC_0588             /* in the fade out after Birth (0583) */
};

/* The program's inputs owned by the caller (pdos_seq) */
typedef struct PdosBirthCtx {
    uint8_t world_done;              /* DGROUP:67FC: the core's world creation returned (C.8.1) */
    uint8_t earth;                   /* DGROUP:D76A: Play on EARTH (the core's title choice 2; SCENES 7.3) */
} PdosBirthCtx;

/* an idle Birth timeline bound to its machine, session and context (NULL: the module's own) */
void pdos_birth_bind(PdosTl *tl, PdosMach *m, PdosTlSession *ses, PdosBirthCtx *ctx);
/* C.8.1 (T1): O7:0012 from t0; the first call of the step function runs at t0 (M2) */
void pdos_birth_start(PdosTl *tl, uint64_t t0_us);
/* C.8.8: the post-Birth transition alone from t0 (sequence PDOS_SEQ_FX_FADE), after an abandoned Birth:
 * the abandoned call is taken as returned ([[00AA]] := 1, O7:1BC9), then O7:05A8..05D3 and
 * R:01A8:0533..0875 */
void pdos_birth_post_start(PdosTl *tl, uint64_t t0_us);
/* the program (PdosProgFn), bound by pdos_birth_bind */
int pdos_birth_prog(PdosTl *tl);
/* OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.4): the PC-98 edition's program (pdos_birth98.c), which
 * pdos_birth_bind binds for a machine of the PC-98 driver (PdosMach.p98); its locals are v.birth98, whose first member
 * is the PdosBirthVars the functions below read */
int pdos_birth_p98_prog(PdosTl *tl);
/* the string DGROUP:3B28 that O7:1843 draws (BUILDING NEW WORLD...), from the program image; NULL (PDOS_DIAG_TABLE)
 * when the image does not give it.  The PC-98 program draws DOS's English string (the record's 6). */
const uint8_t *pdos_birth_building(uint32_t *len);
/* 1 once the program is past the O7:05A0 loop (the post-Birth steps run or ran); these accessors take either program */
int pdos_birth_in_post(const PdosTl *tl);
/* 1 once the program reached the setup R:01A8:087C (C.8.7's T4 next screen is up) */
int pdos_birth_at_setup(const PdosTl *tl);
/* extension UX5b (the user's revision of 2026-10-17, item 3): 1 once this Birth timeline (PDOS_SEQ_BIRTH, started,
 * possibly abandoned since) copied its first picture to page 0 (O7:1A59, after the fade of the shown screen to black
 * O7:1A39; the DAC is black there, the picture fades in at O7:1A93).  0 before: page 0 still shows the screen Birth
 * started over (the title menu, Customize World's screen), and for the post-Birth timeline of C.8.8 */
int pdos_birth_pictured(const PdosTl *tl);

#endif /* PDOS_BIRTH_H */
