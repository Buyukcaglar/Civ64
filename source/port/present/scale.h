/*
 * scale.h - host scaling of logical frames (extension prompt 5.7; DESIGN.md 12).
 *
 * A layout places a W x H logical frame with pixel aspect a = an/ad in a CW x CH client:
 *  - integer: factors kx, ky >= 1 with W*kx <= CW and H*ky <= CH; square pixels (a = 1):
 *    kx = ky = min(CW/W, CH/H); a = 6/5: of the pairs within 5 % of ky/kx = 6/5, the one with the
 *    largest kx*ky, ties broken by the smaller aspect error; no pair: square pixels.  Every logical
 *    pixel becomes an exact kx x ky block.  A client narrower or lower than the frame (a game
 *    screen larger than the client, FIDELITY F105) has no whole factor: the layout is fit's, with
 *    the filter, and its policy is recorded as fit.
 *  - fit: one real factor s = min(CW/W, CH/(H*a)); the image is SW x SH = floor(W*s) x
 *    floor(H*a*s), computed in exact integers.
 * The image is placed at (floor((CW-SW)/2), floor((CH-SH)/2)); the rest of the client is black.
 * (stretch, which filled the client with independent factors, was removed in phase G at the user's
 * direction of 2026-10-10: the game screen fills the client instead, FIDELITY F105.)
 * Filters (fit; integer ignores them):
 *  - nearest: image pixel (x, y) takes source pixel (floor(x*W/SW), floor(y*H/SH));
 *  - sharp: area weights in fixed point.  Image pixel (x, y) covers the source rectangle
 *    [x*W/SW, (x+1)*W/SW) x [y*H/SH, (y+1)*H/SH); each source pixel contributes its overlap.  The
 *    overlaps of an axis are exact integers (those of [x*W, (x+1)*W) with [i*SW, (i+1)*SW), summing
 *    to W); each becomes a weight round(o * 65536 / W), and the first largest weight of the pixel
 *    takes the rest so that they sum to exactly 65536 (likewise the rows with H).  A channel is
 *    (sum of wx*wy*c + 2^31) >> 32, computed separably (rows first); a pixel inside one source
 *    pixel is that pixel exactly.  This is the prompt's "upscale by nearest neighbour with the
 *    integer factors ceil(s), ceil(s*a), then average the areas down to SW x SH in fixed point":
 *    the integer upscale does not change which source pixel covers which part of the image.
 * Mouse: a client point (hx, hy) maps to the logical point (floor((hx-ox)*W/SW),
 * floor((hy-oy)*H/SH)) for every policy; outside the image the result is clamped to the nearest
 * image pixel.  Portable C (prompt 1).
 */
#ifndef CIV_PRESENT_SCALE_H
#define CIV_PRESENT_SCALE_H

#include <stdint.h>

#include "frame.h"

/* PRESENT_ONE (experimental, branch experimental/one-to-one-pixels; the user's request of 2026-10-25): every logical
 * pixel one host pixel, square, centred; a frame larger than the client is laid out by fit.  The layout it gives is
 * recorded as an integer layout with kx = ky = 1 (or fit), so that every reader of a layout sees one of the two. */
enum PresentPolicy { PRESENT_INTEGER = 0, PRESENT_FIT = 1, PRESENT_ONE = 2 };
/* FILTER-65 (psmooth.h): PRESENT_SMOOTH and PRESENT_SCALENX are filters of the presentation's option
 * (present_set_options), applied over the finished client picture; a layout's filter is one of the first two
 * (PRESENT_SMOOTH scales with PRESENT_SHARP's area weights, PRESENT_SCALENX with PRESENT_NEAREST). */
enum PresentFilter { PRESENT_NEAREST = 0, PRESENT_SHARP = 1, PRESENT_SMOOTH = 2, PRESENT_SCALENX = 3 };
/* The aspect is a bit set (extension A43, the user's request of 2026-10-17, docs/verify/BRIEF-extras.md):
 * PRESENT_ASPECT_4_3 gives a 320x200 frame the pixel aspect 6/5 ("4:3 aspect ratio for 320 x 200 DOS intro
 * screens"); PRESENT_ASPECT_PLAY gives a frame of any size 6/5 ("4:3 aspect ratio for 320 x 200 DOS gameplay": the
 * DOS gameplay's A frame is DOS art at 2x on the Windows layout, so its pixels are the DOS screen's shape too), and
 * under the integer policy a frame without a whole 6/5 pair is laid out by fit (with the filter), rather than
 * square.  present.c chooses which bit a frame is laid out with (present_layout_aspect). */
enum PresentAspect { PRESENT_SQUARE = 0, PRESENT_ASPECT_4_3 = 1, PRESENT_ASPECT_PLAY = 2 };

/* the 5 % aspect tolerance of the integer policy's 6/5 pairs: |ky/kx - a| <= a / 20 */
#define PRESENT_ASPECT_TOLERANCE_DIV 20
/* the sharp filter's weights of one axis sum to this */
#define PRESENT_SHARP_ONE 65536

typedef struct PresentLayout {
    int32_t cw, ch;        /* client */
    int32_t w, h;          /* logical frame */
    int32_t an, ad;        /* pixel aspect an/ad: 1/1, or 6/5 (a 320x200 frame with 4:3) */
    int32_t sw, sh;        /* the scaled image, at least 1 x 1 */
    int32_t ox, oy;        /* its place in the client (negative when it is larger) */
    int32_t kx, ky;        /* integer policy: the factors; 0 otherwise */
    int policy, filter;
    uint32_t border;       /* the client outside the image (0x00RRGGBB; 0 black; MODERN-17: Modern's startup screens
                              Civ1RE's ink 0D1012) */
} PresentLayout;

/* the taps of one axis for the sharp filter: destination d takes the sources idx[off[d]..off[d+1])
 * with the weights wt[...] (they sum to PRESENT_SHARP_ONE) */
typedef struct PresentTaps {
    int32_t n;
    int32_t *off;
    int32_t *idx;
    uint32_t *wt;
} PresentTaps;

typedef struct PresentScaler {
    PresentLayout L;
    int valid;
    int32_t *col;          /* nearest: the source column of each image column (sw entries) */
    int32_t *row;          /* nearest: the source row of each image row (sh entries) */
    PresentTaps tx, ty;    /* sharp */
    uint32_t *acc;         /* sharp: one row's per-column channel sums (3 x w) */
    int32_t *pair;         /* sharp, every image column with at most two taps (MODERN-17): its source columns
                              (2 x sw: the second the first's when one), NULL otherwise */
    uint32_t *pair_wt;     /* the second column's weight (0 for one tap), the first's 2^16 minus it */
    uint32_t *line;        /* PERF-68: one client row (cw pixels): present_scale_changed's scaled row before it is
                              compared with the destination's */
    int32_t *xinv;         /* PERF-68 (main2): integer and nearest layouts, the image's first column whose source column
                              is a or more, for a = 0 .. w (w + 1 entries, ox added; sw + ox: none); NULL otherwise */
    int32_t *yinv;         /* likewise the first image row (h + 1 entries, oy added) */
    PresentSpan *runs;     /* present_scale_source's runs of one frame row (w + 1) */
} PresentScaler;

/* The layout of a w x h frame in a cw x ch client (each at least 1).  The 4:3 aspect applies to a
 * 320x200 frame only; 640x480 frames always have square pixels.  Extension A43: aspect with the bit
 * PRESENT_ASPECT_PLAY: 6/5 whatever the frame's size, and fit where integer has no whole 6/5 pair. */
void present_layout_compute(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h,
                            int policy, int filter, int aspect);
int present_layout_equal(const PresentLayout *a, const PresentLayout *b);
/* 1:1 pixels at the whole step k (the user's threshold of 2026-10-25, present.c one_k): the PRESENT_ONE layout with
 * kx = ky = the largest factor up to k at which the frame fits the client (at least 1); a frame larger than the client
 * by fit, as PRESENT_ONE. */
void present_layout_compute_k(PresentLayout *L, int32_t cw, int32_t ch, int32_t w, int32_t h, int filter, int32_t k);

/* Prepares the scaler's tables for L (host_alloc); a scaler starts zeroed. */
void present_scaler_set(PresentScaler *s, const PresentLayout *L);
void present_scaler_free(PresentScaler *s);

/* The client rectangle that shows the logical rectangle r: for the filtered policies every image
 * pixel whose source area meets r; clipped to the image and the client. */
void present_host_rect(const PresentLayout *L, const PresentRect *r, PresentRect *out);

/* The client rectangle of the image pixels that show only the logical rectangle r (extension M,
 * ext-d1-draft-D.md 5.2, B-3): integer, the exact blocks; fit with nearest, the pixels whose source
 * pixel lies in r; fit with sharp, the pixels whose whole source area lies in r (so that pixels
 * blending r with its surroundings stay out).  Clipped to the image and the client. */
void present_host_rect_inner(const PresentLayout *L, const PresentRect *r, PresentRect *out);

/* The area weights of one axis (extension M, ext-d1-draft-D.md 5.4, B-3): destination d of n
 * (absolute number first + d) covers the source interval [(first + d) * num / den,
 * (first + d + 1) * num / den); idx are source numbers.  The scaler's own taps are
 * present_axis_taps(t, w, sw, 0, sw).  present_taps_free releases them. */
void present_axis_taps(PresentTaps *t, int64_t num, int64_t den, int32_t first, int32_t n);
/* unit ZF: the same from any start: destination d covers [first + d * num, first + (d + 1) * num) / den */
void present_axis_taps_at(PresentTaps *t, int64_t num, int64_t den, int64_t first, int32_t n);
void present_taps_free(PresentTaps *t);

/* Scales the frame src (L.w x L.h) into dst (L.cw x L.ch XRGB, top-down).  damage NULL: the whole
 * client, black borders included; otherwise the client rectangle of the logical damage only.  The
 * client rectangle written goes to *out (may be NULL). */
void present_scale(const PresentScaler *s, const uint32_t *src, uint32_t *dst,
                   const PresentRect *damage, PresentRect *out);
/* MODERN-27: client rows [y0, y1), columns [l, r) of the image (inside present_host_rect's rectangles), as
 * present_scale writes them; any thread, with acc NULL (the scaler's) on one thread at a time, or each thread's
 * own 3 x L.w words (the sharp filter's sums).  No borders, no speed log */
void present_scale_rows(const PresentScaler *s, const uint32_t *src, uint32_t *dst, int32_t l, int32_t r,
                        int32_t y0, int32_t y1, uint32_t *acc);

/* PERF-68: present_scale of a damage rectangle (not NULL) into a destination that already holds a picture: each
 * client row of the rectangle is scaled into the scaler's line and only the pieces that differ from dst are written.
 * dst then holds exactly what present_scale leaves.  *out as present_scale's; *changed: box *out, its spans every
 * pixel written (rows 0 when it gave up: rows mostly changed, or too many spans).  within (NULL, or rows 0: all of
 * *out; never `changed` itself): only its spans are compared and written; the caller guarantees no pixel outside
 * them needs a change.  One thread at a time for a scaler (its line, its sums) */
void present_scale_changed(const PresentScaler *s, const uint32_t *src, uint32_t *dst, const PresentRect *damage,
                           const PresentRegion *within, PresentRegion *changed, PresentRect *out);

/* PERF-68 (main2): the scale compared at the frame's resolution.  1 when the layout shows each frame pixel as a block
 * of whole client pixels that no other frame pixel reaches (integer factors, or fit with the nearest filter) and is not
 * one client pixel a frame pixel (1:1: present_scale_changed compares the source itself there) */
int present_scale_by_source(const PresentScaler *s);
/* present_scale_changed for such a layout, comparing frames instead of client pixels: `shadow` (L.w x L.h) holds the
 * frame whose picture dst holds at every image pixel (the caller's guarantee).  The frame rows of the damage rectangle
 * (within: NULL, or rows 0, every pixel of it; else only its spans, frame coordinates, which the caller guarantees
 * hold every pixel of src that differs from shadow there) are compared with shadow, eight pixels at a time; the pieces
 * that differ are copied into shadow and their client blocks scaled into dst (runs of them closer than eight pixels as
 * one).  dst then holds exactly what present_scale leaves, shadow is src over the damage.  *out present_scale's;
 * *changed: box *out, its spans every client pixel written.  Not such a layout: present_scale_changed's behaviour
 * without `within` (shadow untouched).  One thread at a time for a scaler */
void present_scale_source(const PresentScaler *s, const uint32_t *src, uint32_t *shadow, uint32_t *dst,
                          const PresentRect *damage, const PresentRegion *within, PresentRegion *changed,
                          PresentRect *out);

/* Maps a client point to a logical point; 1 when it lies on the image, 0 when it was clamped. */
int present_map_point(const PresentLayout *L, int32_t hx, int32_t hy, int32_t *lx, int32_t *ly);

/* The cursor factors of a layout (extension 5.7 "Cursor", DESIGN.md 12.2): per axis the whole
 * number nearest to the image's scale, sw / w and sh / h (a half rounded up), clamped to 1..16.  The
 * Win32 back end makes the game's cursor at the factors of the visible frame's layout. */
void present_cursor_factors_of(const PresentLayout *L, int *kx, int *ky);

/* The factors of a profile's own pointer, whose argb pixels are the DOS pointer's own (one per DOS
 * pixel), for the visible frame's layout v and the layout w of the Windows frame in the same client
 * with the same options; each DOS pointer pixel is a block of whole host pixels, never filtered.
 * Extension UX1 (the user's direction of 2026-10-15 about 14:03 UTC: the DOS pointer about the size
 * of the Windows game cursor, scaled down by a whole number without losing its fidelity) gave
 *   ux = the Windows game cursor's horizontal factor, present_cursor_factors_of(w);
 *   uy = the whole number nearest to kyW * a, kyW the Windows cursor's vertical factor and
 *        a = (v->sh * v->w) / (v->h * v->sw) the visible image's pixel aspect (exactly 1 for every
 *        frame except a 320x200 frame shown at 4:3, 1.17..1.25 there), a half going to kyW.
 * Extension UX1b (the user's correction of 2026-10-15 after testing UX1: UX1's pointer is too small,
 * its size shall lie between the one before UX1 and UX1's) takes per axis the mean of UX1's factor
 * and the factor before UX1, a half rounded up:
 *   kx = (bx + ux + 1) div 2,  ky = (by + uy + 1) div 2,  both clamped to 1..16,
 * where (bx, by) is the factor before UX1: on a 320x200 frame (the N frame) that frame's own cursor
 * factors, present_cursor_factors_of(v) (the 1x image at the visible layout's factors); on any other
 * frame (the A frame, the Windows layout) twice the Windows cursor's, 2 x present_cursor_factors_of(w)
 * (the old 2x image).  Without a valid v: the Windows cursor's factors. */
void present_pointer_factors_of(const PresentLayout *v, const PresentLayout *w, int *kx, int *ky);

#endif /* CIV_PRESENT_SCALE_H */
