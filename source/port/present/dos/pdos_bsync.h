/*
 * pdos_bsync.h - DOS Birth's sync marks for the Birth synchronisation BS (extension BS3; docs/verify/
 * BRIEF-bs.md 3.6 "The DOS side", D11).  The one narrow accessor through which present/bs reads the DOS
 * Birth (gen/dos/registry.py's include rule: present/bs includes no other present/dos header).
 *
 * pdos_birth's program (pdos_birth.c) sets one mark as it passes each of these points, on its own frame grid
 * (frames from its t0, the SeekSequence probe; pdos_tl.h):
 *   PRE        t0 (O7:0012), and the fade to black before picture 1 (no Windows counterpart: SW[1] black)
 *   FADE_OUT   O7:1A39 the fade to black before BIRTHk.PIC, k >= 2: start frame, length (the fade's wait)
 *   FADE_IN    O7:1A59 show_picture, then O7:1A93 the fade to BIRTHk.PAL: start frame, length
 *   PIC        O7:1A9B the fade-in's end (the cycling on)
 *   TEXT       O7:196B the first draw of text line j (a STORY.TXT line longer than 3 characters; the
 *              dim step and the end's wait(180) stay inside it)
 *   CLEAR      O7:194A the strip clear of the next event, after text line j
 *   BUILDING   O7:17DD..1847 a call after the story with the world still running (C.8.6)
 *   POST_FADE  R:01A8:0840 the post-Birth fade after the story: start frame, length
 *   SETUP      R:01A8:087C the hand-over (pdos_birth_at_setup)
 * and the accessor adds ABANDONED: the Birth timeline abandoned (the core's Birth end before the post-Birth
 * steps, C.8.8, or an unexpected order).  Pure presentation; reads presentation memory only.  Portable C.
 */
#ifndef PDOS_BSYNC_H
#define PDOS_BSYNC_H

#include <stdint.h>

enum PdosBsPhase {
    PDOS_BS_NONE = 0,                /* no DOS Birth since the profile's reset (or not this program) */
    PDOS_BS_PRE,
    PDOS_BS_FADE_OUT,
    PDOS_BS_FADE_IN,
    PDOS_BS_PIC,
    PDOS_BS_TEXT,
    PDOS_BS_CLEAR,
    PDOS_BS_BUILDING,
    PDOS_BS_POST_FADE,
    PDOS_BS_SETUP,
    PDOS_BS_ABANDONED,
    PDOS_BS_PHASES
};

typedef struct PdosBsync {
    int phase;                       /* PdosBsPhase */
    int k;                           /* the picture 1..8 (FADE_OUT, FADE_IN, PIC) or the line 1..44 (TEXT, CLEAR) */
    uint32_t start;                  /* the frame of the mark (frames from t0) */
    uint32_t len;                    /* a fade's length in frames, else 0 */
    uint32_t frame;                  /* the frames DOS Birth has run (its timeline's frame now) */
    uint64_t t0_us;                  /* its t0 */
} PdosBsync;

struct PdosTl;
/* the marks of a Birth timeline and of the post-Birth timeline of C.8.8 (either may be NULL) */
void pdos_bsync_of(const struct PdosTl *birth, const struct PdosTl *post, PdosBsync *out);
/* the sequencer's DOS Birth now (pdos_seq_birth, pdos_seq_birth_post): its phase (PDOS_BS_NONE when none) */
int pdos_bsync(PdosBsync *out);
const char *pdos_bsync_name(int phase);   /* "pre", "fade_out", ... ("?" for another value) */

#endif /* PDOS_BSYNC_H */
