/*
 * ppop.h - MODERN-47: the popup layer's transform (the user's request of 2026-11-09 about 15:10 UTC: Options >
 * Display > Scaling > "Original pixel density (1:1)" > "Draw popup content at: 1x, 2x, 3x"; docs/ext-POPUP-record.md).
 *
 * While 1:1 applies in play and the option is n > 1, the windows the game opens over the map (the popups) are shown
 * n times larger; the map, its zoom layer and the play screen's own tool windows stay 1:1.  present.c draws every
 * picture into its own buffer (the 1:1 picture, untouched by this layer) and copies it into the back end's picture
 * at each show; the popup layer is that copy: outside the magnified rectangle `dst` the pixel itself, inside it the
 * 1:1 picture's popup rectangle `src` (the popups' bounding box in client pixels) by nearest neighbour, n x n client
 * pixels per pixel.  One transform for every popup shown at a time (their stacking and relative places exact).
 *
 * The anchor is a pixel of src (the bottom-most popup's centre: a message box over a dialog leaves it in place): src
 * is scaled about it, then moved the least that keeps the magnified rectangle inside the client; n is the largest
 * factor up to the option's at which it fits (1: the layer is off).  dst then contains src (ppop_fit's note), so no
 * 1:1 popup pixel shows beside its magnified copy.  Pure functions, no state.  Portable C (DESIGN.md 1).
 */
#ifndef CIV_PRESENT_PPOP_H
#define CIV_PRESENT_PPOP_H

#include <stdint.h>

#include "frame.h"

#define PPOP_SCALE_MAX 3                 /* the option's largest factor */

typedef struct PpopXf {
    int n;                               /* the factor in effect: 1 none (dst is src) */
    PresentRect src;                     /* the popups' rectangle in the 1:1 picture (client pixels) */
    PresentRect dst;                     /* its magnified place: n * src's size, inside the client */
} PpopXf;

/* The transform of src rectangle b (clipped to the cw x ch client here) about anchor pixel (ax, ay) (clamped into b)
 * at the largest factor k <= n whose k * b fits the client: dst.l = ax - (k - 1) / 2 - k * (ax - b.l), the like for
 * the rows, then moved the least into the client.  Every pixel of b lies in dst (the anchor in b: dst's left edge is
 * at most b.l and its right at least b.r; a shift into the client keeps that).  k 1, or b empty: xf->n 1, dst = src. */
void ppop_fit(PpopXf *xf, const PresentRect *b, int32_t ax, int32_t ay, int32_t cw, int32_t ch, int n);
/* 1 when the transforms differ (n, src or dst); any two with n <= 1 (the identity, also a cleared one) are equal */
int ppop_differ(const PpopXf *a, const PpopXf *b);
/* client point (hx, hy) inside dst to the 1:1 picture's point it shows (*sx, *sy): 1; elsewhere 0 (unchanged).  With
 * always, every point maps (outside dst to the point it would show: a press latched on a popup).  xf->n 1: 0. */
int ppop_inv(const PpopXf *xf, int32_t hx, int32_t hy, int32_t *sx, int32_t *sy, int always);
/* the client rectangle where r's part in src is shown magnified (empty when r misses src) */
void ppop_fwd_rect(const PpopXf *xf, const PresentRect *r, PresentRect *out);
/* the src pixels whose magnified blocks meet q (empty when q misses dst) */
void ppop_inv_rect(const PpopXf *xf, const PresentRect *q, PresentRect *out);
/* A view rectangle of the 1:1 picture: its magnified place when it lies in src (a popup's body: the OS native
 * windows' host window shows it there), else unchanged.  1 when it was moved. */
int ppop_view_rect(const PpopXf *xf, PresentRect *v);

/* The copy into the back end's picture: every pixel of the client rectangle e (clipped) of view from work (both cw x ch,
 * rows cw apart): outside dst, and inside the exclusions ex[0..nex) (shown 1:1 above the popups: the menu loop's
 * drop-downs), the pixel itself; inside dst the src pixel it magnifies.  A pixel whose source lies in hold (a pass's
 * pixels in progress; NULL or empty: none) is left as it was.  xf->n 1: the identity copy. */
void ppop_copy(const PpopXf *xf, const PresentRect *ex, int nex, const uint32_t *work, uint32_t *view, int32_t cw,
               int32_t ch, const PresentRect *e, const PresentRect *hold);
/* The client rectangles to copy again after rectangle o of the 1:1 picture changed: o less dst (up to 4 pieces, the
 * pixels shown themselves), o within the exclusions inside dst, and o's part of src magnified; into out (room for
 * 5 + nex), the count. */
int ppop_damage(const PpopXf *xf, const PresentRect *ex, int nex, const PresentRect *o, PresentRect *out);

/* ---- MODERN-48 (the user's request of 2026-11-12: Modern's popups at 2x and 3x not pixelated) ----
 * In the Modern graphics the magnified rectangle's popups are composed again at n times the 1:1 scale (present.c
 * pop_sharp): the layout of the frame that shows src at dst, n times L's scale.  Pure. */
struct PresentLayout;
/* *out: L (the 1:1 layout of the frame in the client) magnified by the transform: the image n times L's size, placed
 * so that every client pixel of dst shows the frame point its src pixel showed (a client pixel of src at x is the n
 * pixels from dst.l + n (x - src.l)); integer factors n times L's (kx, ky; 0 stays 0).  xf->n 1: *out = *L. */
void ppop_layout(const PpopXf *xf, const struct PresentLayout *L, struct PresentLayout *out);
/* the frame rectangle (clipped to the frame) whose pixels the client rectangle c shows under layout L: the frame
 * columns floor((c.l - ox) w / sw) .. ceil((c.r - ox) w / sw), the rows alike; 0 when empty */
int ppop_frame_rect(const struct PresentLayout *L, const PresentRect *c, PresentRect *fr);
/* every pixel of client rectangle q (clipped to cw x ch) from `from` into view (both cw x ch, rows cw apart), but those
 * in the exclusions ex[0..nex) */
void ppop_copy_less(const uint32_t *from, uint32_t *view, int32_t cw, int32_t ch, const PresentRect *q,
                    const PresentRect *ex, int nex);

/* ---- MODERN-56 (the user's request of 2026-11-14: Options > Scaling > "Draw World Map and Status Windows at: 1x, 2x,
 * 3x" under "Draw popup content at:"; docs/ext-POPUP-record.md MODERN-56) ----
 * The play screen's two tool windows (src[0] the World Map, src[1] the Status window; client rectangles, empty: not
 * shown) shown k times larger, each from its corner nearest the client's like corner (that corner kept: a window at
 * the client's left and top grows right and down), moved the least into the client; the Status window, when it stands
 * above or below the World Map in the same column and its magnified place meets the World Map's, is moved to stand
 * beside it as at 1:1 (below: its top at the World Map's magnified bottom plus their 1:1 gap, which the OS native
 * windows' frames fill).  The Status window taller than the client below its magnified top is cut there: src and dst
 * the rows that fit (at least PPOP_TOOL_MIN_ROWS of src; its rows below lie under the magnified ones).  One factor k
 * for both: the largest up to n at which both fit; else the World Map alone at its largest (the Status window 1:1).  xf[i].n 1: that
 * window 1:1 (its src kept).  Pure. */
#define PPOP_TOOL_MIN_ROWS 100
void ppop_fit_tools(PpopXf xf[2], const PresentRect src[2], int32_t cw, int32_t ch, int n);

#endif /* CIV_PRESENT_PPOP_H */
