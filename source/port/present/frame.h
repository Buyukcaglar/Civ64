/*
 * frame.h - logical frames of the presentation layer (extension prompt 5.3; DESIGN.md 12).
 *
 * A logical frame is the picture a graphics profile shows, before any host scaling: W x H XRGB
 * pixels (0x00RRGGBB, top-down rows), 640x480 for the Windows profile and the DOS class A
 * composition, 320x200 for DOS class N scenes.  It carries the rectangle that changed since it was
 * last shown (damage), so that the scaler converts only what changed.  Portable C (prompt 1).
 */
#ifndef CIV_PRESENT_FRAME_H
#define CIV_PRESENT_FRAME_H

#include <stddef.h>                             /* PERF-68 (step 3): size_t */
#include <stdint.h>

/* a half-open rectangle [l, r) x [t, b); empty when r <= l or b <= t */
typedef struct PresentRect {
    int32_t l, t, r, b;
} PresentRect;

typedef struct PresentFrame {
    int32_t w, h;          /* logical size */
    uint32_t *px;          /* w * h XRGB pixels, owned (host_alloc), zero (black) at first */
    PresentRect damage;    /* changed since the frame was last shown; empty: nothing */
} PresentFrame;

int present_rect_empty(const PresentRect *r);
/* r := r united with a (an empty a leaves r; an empty r becomes a) */
void present_rect_union(PresentRect *r, const PresentRect *a);
/* r := r clipped to [0, w) x [0, h) */
void present_rect_clip(PresentRect *r, int32_t w, int32_t h);
/* MODERN-28: *u := the bounding box of a's pixels that none of the n rectangles cov holds (empty when they hold all of
 * a); 1, or 0 when memory was short (*u is a then) */
int present_rect_uncovered(const PresentRect *a, const PresentRect *cov, int32_t n, PresentRect *u);

/* PERF-68: columns [l, r) of one row */
typedef struct PresentSpan {
    int32_t l, r;
} PresentSpan;

/* PERF-68: which pixels of a rectangle changed, row by row.  box is the rectangle every stage carried before (never
 * trimmed); rows 0: the region is its box whole (every producer without spans, every overflow); rows 1: row y of
 * [box.t, box.b) holds sp[row[y - box.t]] .. sp[row[y - box.t + 1] - 1], ascending, apart, inside [box.l, box.r) */
typedef struct PresentRegion {
    PresentRect box;
    int rows;
    int over;              /* the builder's: more than PRESENT_REGION_SPANS (present_region_end: the box whole) */
    int32_t n;             /* spans in use */
    int32_t at;            /* the builder's: rows begun so far (row[0 .. at - 1] set) */
    int32_t cap, rcap;     /* room in sp, in row */
    int32_t *row;
    PresentSpan *sp;
} PresentRegion;           /* starts zeroed; host_alloc / host_free (grow: allocate, copy, free) */

#define PRESENT_REGION_SPANS 262144
void present_region_free(PresentRegion *g);
void present_region_whole(PresentRegion *g, const PresentRect *box);   /* rows 0; an empty box: no pixel */
void present_region_begin(PresentRegion *g, const PresentRect *box);   /* rows 1, no span yet */
/* rows ascending, spans ascending in a row; one that touches or overlaps the row's last joins it; outside the box:
 * clipped; over the cap (or out of that order): over = 1 and nothing stored */
void present_region_span(PresentRegion *g, int32_t y, int32_t l, int32_t r);
void present_region_end(PresentRegion *g);                             /* closes the rows left; over: the box whole */
void present_region_copy(PresentRegion *g, const PresentRegion *a);
/* row y's spans: their count; rows 0: the box's columns through *one (1, or 0 outside the box's rows) */
int32_t present_region_row(const PresentRegion *g, int32_t y, const PresentSpan **sp, PresentSpan *one);
int64_t present_region_area(const PresentRegion *g);                   /* its pixels */

/* PERF-68 (step 2): a list of rectangles that hold every pixel a stage changed inside its damage rectangle (the
 * frame's parts: present.h present_frame_parts); a list is never larger than this */
#define PRESENT_PARTS_MAX 256
/* r added to list l (n rectangles, room for max, at least 1): an empty r, or r inside one of them: nothing; room:
 * appended; full: united with the one whose area grows least (the list a superset of what it held and r: never
 * less).  The new count */
int present_parts_add(PresentRect *l, int n, int max, const PresentRect *r);
/* the region of the n rectangles r (any order, may overlap; n 0: none), each cut to box: rows 1, or the box whole
 * when memory was short or the spans too many */
void present_region_of_rects(PresentRegion *g, const PresentRect *box, const PresentRect *r, int n);
/* PERF-68 (main2): a region as at most max rectangles (max at least 1) whose union holds every pixel of it: per band of
 * bandh rows, the columns its spans touch, in cells of at least cellw pixels (more on a wide region: at most 1024 cells
 * a band), as runs of touched cells, each a rectangle of the band's rows holding spans (present_parts_add: united when
 * there is no room).  rows 0: its box.  The count (0: no pixel) */
int present_region_rects(const PresentRegion *g, int32_t bandh, int32_t cellw, PresentRect *out, int max);
/* PERF-68 (step 3): 0 when no byte of p[0 .. n) lies in [lo, hi] (lo > hi: none does); 1 when one may (eight bytes at
 * a time: never 0 when one does) */
int present_bytes_in_range(const uint8_t *p, size_t n, uint8_t lo, uint8_t hi);

/* a frame of w x h black pixels, wholly damaged; w and h at least 1 */
void present_frame_init(PresentFrame *f, int32_t w, int32_t h);
void present_frame_free(PresentFrame *f);
/* adds r (clipped) to the frame's damage */
void present_frame_damage(PresentFrame *f, PresentRect r);
/* The rectangle r (clipped) of an indexed picture of the frame's size, `stride` bytes per row,
 * converted through a 256-entry palette of R, G, B bytes (768 bytes) into the frame; r becomes
 * damaged.  This is the Windows profile's frame: the RGB conversion of the virtual screen.
 * PERF-68: all 768 bytes are read (a table of the 256 colours) when r holds PRESENT_INDEXED_TABLE_PX
 * pixels or more. */
#define PRESENT_INDEXED_TABLE_PX 1024
void present_frame_from_indexed(PresentFrame *f, const uint8_t *idx, int32_t stride,
                                const uint8_t *rgb768, PresentRect r);
/* PERF-68 (main2): a palette step's conversion.  The frame holds rectangle r of the indexed picture converted through
 * the palette `was` (768 bytes); only the pixels of r whose index has another colour in rgb768 are converted (the
 * others already hold their colour), found eight indices at a time; r becomes damaged.  changed (NULL: none): the
 * pixels converted, as a region of box r (rows ascending; its own builder's caps).  The pixels converted */
int64_t present_frame_from_palette_step(PresentFrame *f, const uint8_t *idx, int32_t stride, const uint8_t *was,
                                        const uint8_t *rgb768, PresentRect r, PresentRegion *changed);

#endif /* CIV_PRESENT_FRAME_H */
