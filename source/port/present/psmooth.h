/*
 * psmooth.h - FILTER-65: the smoothing filters of the host presentation (the user's direction of 2026-11-20 after a
 * CivFanatics request for "optional smooth scaling / bilinear filtering"; docs/ext-FILTER65-record.md).  Portable C.
 *
 * Two filters over the finished client picture, as the "CRT scanlines" filter is (crt.h): every drawing of the client
 * (the scaler, the map layer, Modern's compositor, the popups) goes to the clean image, and a show filters the written
 * rectangle, grown by the filter's reach, into the window's picture.  So every layer is filtered alike, whatever the
 * scale it was drawn at, and no layer needs to know the filter.
 *
 *  - PRESENT_SMOOTH ("Smooth"): bilinear interpolation of the art's pixels.  An art pixel is cx x cy client pixels
 *    (the layout's scale times the frame pixels per art pixel, q: 2 for the DOS A frame, whose art is drawn at 2x).
 *    The picture scaled by nearest neighbour (or by area weights, under fit) is the art as a piecewise constant
 *    function sampled at the client pixels; bilinear interpolation is that function averaged over a box of one art
 *    pixel, cx x cy client pixels, centred on the client pixel's centre.  So the filter is a box average of width cx
 *    along the rows, then of height cy along the columns: the pixels wholly inside the box weigh 1, the two at its
 *    ends the part of them inside (the same part at both ends, as the box is centred on a pixel's centre).  At a
 *    whole scale that is bilinear interpolation exactly; a box of one client pixel or less (1:1 with the Windows
 *    graphics) changes nothing.  Sums in integers, rounded to nearest; a flat colour stays that colour exactly.
 *
 *  - PRESENT_SCALENX ("Scale2x / Scale3x"): the EPX rules (Scale2x and Scale3x, as published by their author with
 *    AdvanceMAME; the rules written here from that description), applied over the art's lattice: each art cell is
 *    divided into n x n parts (n 3 or 2), and a client pixel takes the colour the rule gives its part from the cell's
 *    four (n 2) or eight (n 3) neighbours, read at the neighbouring cells' centres.  A cell of c x c client pixels
 *    with c a multiple of 3 or 2 on both axes takes a pass at n and then further passes over the parts (Scale4x is
 *    Scale2x twice), at most PSMOOTH_NX_PASSES; other cells (and the uneven cells of a fitted picture) take one pass
 *    with parts as even as the cell allows.  No new colour is made.
 *
 * The image's border (the client outside the layout's image) is copied; samples outside the image take its edge.
 */
#ifndef CIV_PRESENT_PSMOOTH_H
#define CIV_PRESENT_PSMOOTH_H

#include <stddef.h>
#include <stdint.h>

#include "frame.h"
#include "scale.h"

#define PSMOOTH_STAGES 4
#define PSMOOTH_NX_PASSES 3
/* the widest box (client pixels, 16.16): larger scales smooth over this much of the art pixel */
#define PSMOOTH_MAX_BOX (63 * 65536)

enum { PSMOOTH_ST_NONE = 0, PSMOOTH_ST_ROWS = 1, PSMOOTH_ST_COLS = 2, PSMOOTH_ST_NX = 3 };

typedef struct PsmoothStage {
    int kind;                  /* PSMOOTH_ST_* */
    int32_t rx, ry;            /* its reach: an output pixel reads input pixels at most this far from it */
    /* the box (ROWS, COLS): pixels at 1 .. d - 1 from the centre weigh 65536, those at d weigh e, all w */
    int32_t d;
    uint32_t e, w;
    uint64_t m;                /* floor(2^40 / w) + 1 */
    /* NX: per image column (row): the neighbouring cells' centres (client coordinates) and the pixel's part */
    int n;
    int32_t *xl, *xr, *yu, *yd;
    uint8_t *u, *v;
} PsmoothStage;

/* The art's lattice over a zone of the client: art cell j of an axis is the client pixels
 * [o + ceil((j num - off) / den), o + ceil(((j + 1) num - off) / den)): num / den client pixels per art pixel, the
 * lattice moved by off / den.  The layout's image: o its origin, num q x its size, den the frame's, off 0.  The zoomed
 * map layer has its own (the art's scale differs from the frame's there): psmooth_geo_layout gives the first. */
typedef struct PsmoothGeo {
    int32_t cw, ch;            /* the client */
    PresentRect zone;          /* the filtered part of the client; samples outside it take its edge */
    int32_t ox, oy;
    int64_t numx, denx, offx;
    int64_t numy, deny, offy;
} PsmoothGeo;

typedef struct Psmooth {
    int valid;
    int mode;                  /* PRESENT_SMOOTH or PRESENT_SCALENX; any other value: no stage (a copy) */
    PsmoothGeo g;
    PresentRect img;           /* the zone within the client */
    int ns;
    PsmoothStage st[PSMOOTH_STAGES];
    int32_t rx, ry;            /* the stages' reaches summed */
    uint32_t *buf[2];          /* the pictures between the stages (cw x ch each; NULL: not needed) */
} Psmooth;

/* The stages for the filter `mode` over layout L, with q frame pixels per art pixel (at least 1).  A Psmooth starts
 * zeroed.  psmooth_same: 1 when the stages are those of (mode, L, q) already. */
void psmooth_set(Psmooth *s, int mode, const PresentLayout *L, int32_t q);
int psmooth_same(const Psmooth *s, int mode, const PresentLayout *L, int32_t q);
/* the same over any lattice (the zoomed map layer's) */
void psmooth_geo_layout(PsmoothGeo *g, const PresentLayout *L, int32_t q);
void psmooth_set_geo(Psmooth *s, int mode, const PsmoothGeo *g);
int psmooth_same_geo(const Psmooth *s, int mode, const PsmoothGeo *g);
void psmooth_free(Psmooth *s);

/* The client rectangle whose filtered pixels depend on the clean pixels of r: r grown by the reach, clipped. */
void psmooth_expand(const Psmooth *s, const PresentRect *r, PresentRect *out);

/* Filters client rectangle r of src (the clean image, cw x ch) into dst (cw x ch); only r of dst is written.  Without
 * stages: a copy.  The rows of a large rectangle are filtered on the host's pool (host.h host_par_run). */
void psmooth_apply(Psmooth *s, const uint32_t *src, uint32_t *dst, const PresentRect *r);

#endif /* CIV_PRESENT_PSMOOTH_H */
