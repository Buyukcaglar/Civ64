/*
 * ptrace.h - MODERN-25 (docs/modern-rendering-audit-20261105.md 2, A1 and A3): the present trace.  Off unless the
 * back end opens it (civ64.exe: the environment variable CIV64_PRESENT_TRACE names the file).  Portable C (stdio).
 *
 * The presentation's own account of what reaches the window, per frame pixel of the core's screen:
 *  - the generation of each pixel's content: a core frame with damage is a generation (present.c g_core_gen); a pixel
 *    whose palette index changed in it has that generation as its change (`dg`); the classic picture scaled over it or
 *    Modern's compose of it puts the content of that change into the back buffer (`cg`, dg then), and a show or a
 *    paint of the window puts the back buffer's on the window (`fg`);
 *  - whether the back buffer holds the classic picture where Modern has not yet composed over it (`cls`), and the
 *    window likewise after a show.
 * After each show or paint one line: the rectangle, its source and the layout, and the window's counts:
 *  - cls: window pixels showing the classic picture under Modern (MR-01);
 *  - stale: window pixels whose content is older than the frame's (fg < dg): a change not yet shown;
 *  - mixed: of those, the ones whose change is no newer than content shown elsewhere on the window (dg <= the newest
 *    fg): the window shows a frame in part (MR-03, MR-04, MR-05, MR-06, MR-07, MR-09);
 *  - maxfg, the newest generation on the window, and sb, the frame rectangle (l,t,r,b) of the stale pixels.
 * Plain text; timings and counts only, no game data.  It only observes: a run with it draws what one without draws.
 */
#ifndef CIV_PRESENT_PTRACE_H
#define CIV_PRESENT_PTRACE_H

#include <stdint.h>
#include <stdio.h>

#include "scale.h"

extern int ptrace_on;                   /* 1 while the trace is open: every hook returns at once otherwise */

/* the source of a show's pixels (the line's src=) */
enum {
    PTR_SRC_CORE = 1,   /* the core's frame shown as it came (present_core_frame) */
    PTR_SRC_VIEW,       /* the whole view drawn again (show_all) */
    PTR_SRC_PASS,       /* Modern's pass at its end */
    PTR_SRC_PART,       /* Modern's pass's slices in an interaction (mpart_show) */
    PTR_SRC_RESP,       /* Modern's pass: the jobs over the press's damage, shown by themselves */
    PTR_SRC_TICK,       /* a tick's own show (the animation's step, the cursor, the startup screens) */
    PTR_SRC_PAINT       /* the window's paint (WM_PAINT) from the back buffer */
};

/* starts the trace on `f` (owned from now: ptrace_close closes it); 0, or -1 when f is NULL */
int ptrace_open(FILE *f);
void ptrace_close(void);

/* a core frame of generation gen: screen's (w x h indices) pixels in dmg whose index changed get it as their change */
void ptrace_core(uint32_t gen, const uint8_t *screen, int32_t w, int32_t h, const PresentRect *dmg);
/* the classic picture scaled into the back buffer over frame rectangle fr (NULL: the whole frame) at generation gen;
 * modern: Modern composes over it (the pixels are classic until it does) */
void ptrace_scaled(const PresentLayout *L, const PresentRect *fr, uint32_t gen, int modern);
/* Modern composed client rectangle c of layout L into the back buffer at generation gen */
void ptrace_composed(const PresentLayout *L, const PresentRect *c, uint32_t gen);
/* the back buffer's client rectangle c copied into the window's picture (MODERN-25 F1: present.c front_copy) */
void ptrace_front(const PresentLayout *L, const PresentRect *c);
/* the window's client rectangle c shown or painted from its picture (src a PTR_SRC_), layout L: the trace's line */
void ptrace_show(const PresentLayout *L, const PresentRect *c, int src, int modern, uint32_t gen);
/* a free line ("E t text"): a pass's begin and end, a layout, the profile */
void ptrace_note(const char *text, int32_t a, int32_t b, int32_t c, int32_t d);

#endif
