/*
 * pdos_compose.h - the N and A canvases and the frame the DOS profile presents (extension D4a;
 * design docs/verify/ext-d1-draft-B.md 6).  The N canvas is page 0 of the N machine (320 x 200
 * DOS indices with the machine's DAC); the A canvas is the Windows layout: the core's XRGB frame as
 * the base, with element surfaces (art in DOS resolution) composed over it.  Which of the two is
 * presented follows 6.3: nothing drawn yet -> N; a ready N scene on top of the scene stack -> N,
 * unless a window shows over it (6.4); else A.  Until a DOS renderer registers itself as ready the
 * profile therefore presents the A frame, which is the core frame (no copy) while no element is
 * set.
 *
 * Pure: the core frame arrives as a parameter, nothing here reads an emulation.  frame() and peek()
 * are compositions of what the callbacks drew and never start an effect (7.4).  Portable C
 * (DESIGN.md 1).
 */
#ifndef PDOS_COMPOSE_H
#define PDOS_COMPOSE_H

#include <stdint.h>

#include "frame.h"
#include "pdos_mach.h"
#include "pdos_pal.h"

#define PDOS_N_W 320
#define PDOS_N_H 200
#define PDOS_ELEM_MAX 16               /* 14: more than 16 element surfaces are refused (elem_full) */
#define PDOS_CLIP_MAX 32
#define PDOS_EXCL_MAX 12               /* extension D6c: the 7 popups of 8 menu levels and an outline's 4 strips */

enum PdosFrameKind { PDOS_FRAME_N = 1, PDOS_FRAME_A = 2 };     /* HostEvent.frame (10.1) */
enum PdosCanvas { PDOS_CV_N = 1, PDOS_CV_A = 2 };

/* An element: a DOS-resolution surface composed over a canvas (6.1 R overlays, 6.2 A and R
 * elements).  `s` stays the caller's; its damage is taken at every composition. */
typedef struct PdosElem {
    uint16_t id;                       /* the caller's key (a window handle, or a private id) */
    uint8_t canvas;                    /* PDOS_CV_N or PDOS_CV_A */
    PdosSurf *s;
    int32_t x, y;                      /* canvas position of the surface's (0, 0) */
    uint8_t k;                         /* compose scale: 1 or 2 (canvas units a DOS pixel; OPT-GFX-PC98-05: a surface
                                        * of k 2 has two pixels a DOS pixel, so each of them is k / 2) */
    uint8_t opaque;                    /* 1: index 0 is a colour; 0: index 0 is transparent */
    uint8_t visible;
    const uint8_t *rgb8;               /* 768-byte table of the element's palette; NULL: the canvas's */
    uint32_t rgb_gen;                  /* its generation (a change damages the element) */
    int nclip;                         /* 0: unclipped */
    PresentRect clip[PDOS_CLIP_MAX];   /* the visible region, canvas pixels */
    /* ---- extension D6c (draft D 6.2; B 6.2): what is drawn on the screen over the windows (an open menu's popups,
     * the move or size outline) is not covered: canvas pixels inside any of the first `nexcl` rectangles are left to
     * the canvas below (0: none; a zeroed element has none) ---- */
    int nexcl;
    PresentRect excl[PDOS_EXCL_MAX];
    /* ---- end of extension D6c ---- */
} PdosElem;

void pdos_compose_reset(void);        /* machines black, no element, nothing drawn, no window over N */
PdosMach *pdos_mn(void);              /* the N machine: page 0 is the N canvas */
PdosMach *pdos_ma(void);              /* the A machine: its DAC is the play palette (5.5) */
PdosPlay *pdos_play(void);            /* the play palette's cycling slots and 8-bit table */

/* ---- elements (6.2) ------------------------------------------------------------------------------ */
/* Adds the element, or replaces the one with the same id and canvas (keeping its z position).  Returns
 * 0, or -1 when PDOS_ELEM_MAX are in use (pdos_diag elem_full).  A change damages the old and the new
 * area. */
int pdos_compose_elem_set(const PdosElem *e);
/* extension D6fS-a: as pdos_compose_elem_set, but a new element goes below every element of its canvas (the first
 * composed after the base); an existing one keeps its z position */
int pdos_compose_elem_set_under(const PdosElem *e);
void pdos_compose_elem_remove(uint16_t id, int canvas);
/* extension D6fS-a: the A frame's held rectangles r[0..n) (A canvas pixels; at most PDOS_HOLD_MAX, n 0: none).  A
 * held pixel keeps what the private A composition shows there while its rectangle is held: what changes under it (the
 * core frame, an element) is composed when the rectangle is no longer held.  A new set first composes what changed
 * so far, so the held pixels are those of that moment, whether the DOS graphics are shown or not (the frames sampled
 * while they are hidden equal those shown, 7.4): with the core frame of the last frame composed, or, when none was
 * composed yet, with the one pdos_compose_set_core named (NULL: nothing composed then).  The covers of the windows and
 * popups the DOS graphics hide (pdos_reskin.h) hold the DOS picture of a box's closing, the box gone, until the screen
 * beneath has been repainted.  A private A composition made anew (the first, a new size) composes its held
 * rectangles too: it has no earlier picture to keep. */
#define PDOS_HOLD_MAX 12
void pdos_compose_hold(const PresentRect *r, int n);
/* extension D6fS-a: the core frame the A frame is composed with (the profile names present_core_xrgb at each core
 * present; pdos_compose_reset forgets it): pdos_compose_hold's while no frame was composed */
void pdos_compose_set_core(const PresentFrame *core);
int pdos_compose_elem_count(int canvas);
/* a rectangle of the element's surface (surface pixels) changed outside the surface's own damage */
void pdos_compose_elem_damage(uint16_t id, int canvas, PresentRect r);
/* extension D5b (draft B 6.1, 11.2: a frameless R box sampling the composed page 0): the N canvas's indices
 * in r (canvas pixels) as the frame composes them below the N element `below`: page 0 with the visible N
 * elements under it in z order composed over it (all of them when no N element has that id, so an element
 * not set yet sees everything set).  Written row by row into dst (pitch bytes a row, dst's (0, 0) at r's
 * top-left); the part of r outside the canvas is left as dst has it.  Reads only: nothing is damaged. */
void pdos_compose_n_read(PresentRect r, uint16_t below, uint8_t *dst, int32_t pitch);
/* OPT-GFX-PC98-05: the same at the PC-98's resolution, when the shown N page is of k 2 (else nothing): dst gets 2 x 2
 * pixels a canvas pixel of r (dst's (0, 0) at 2 r.l, 2 r.t), the page's own and each element's at its resolution */
void pdos_compose_n_read2(PresentRect r, uint16_t below, uint8_t *dst, int32_t pitch);

/* ---- the frame (6.3, 6.5) ------------------------------------------------------------------------- */
/* the presentation of a core present: the core frame's rectangle r changed (profile.h on_core_present
 * after present_core_xrgb is current); the first one ends "nothing drawn yet" */
void pdos_compose_core_present(PresentRect r);
/* area C's / a renderer's drawing on the N canvas ends "nothing drawn yet" */
void pdos_compose_note_n_drawn(void);
/* 6.4: windows over the N scene (the profile counts the visible top-level windows above it that are
 * not R elements): n > 0 presents the A frame while an N scene would show; the first case of a run of
 * them is counted (pdos_diag w_over_n) */
void pdos_compose_set_wover(int n);
int pdos_compose_wover(void);
/* Inert native transition page, admitted by the profile's guarded observer
 * callbacks only; scene/ready state remains authoritative and unchanged. */
void pdos_compose_set_handoff_n(int on);
/* the kind presented now: PDOS_FRAME_N or PDOS_FRAME_A */
int pdos_compose_kind(void);
/* the frame of the kind presented, with its damage since the last take (taken).  `core` is the core's
 * XRGB frame (present_core_xrgb), the base of the A frame */
const PresentFrame *pdos_compose_frame(const PresentFrame *core, PresentRect *damage);
/* the same frame, the damage kept */
const PresentFrame *pdos_compose_peek(const PresentFrame *core);
/* PERF-68 (step 3): the rectangles of the frame last taken that were composed since the take before (every pixel it
 * changed lies in one of them; frame.h PRESENT_PARTS_MAX at most): their number, copied into out; -1 when not known
 * (the N frame, the core frame itself, nothing taken) or more than max */
int pdos_compose_frame_parts(PresentRect *out, int max);
/* PERF-68 (step 3): 1 (the default): the A composition composes only what is not under an opaque element and what
 * changed in the elements (the same frame); 0: every rectangle whole, as before (present.h present_regions_on) */
void pdos_compose_set_fine(int on);
/* PARITY-WM (the user's decision of 2026-11-25, "fix": the black block beside the DOS GAME menu in windowless play;
 * wl.h D7g3).  A DOS box or drop-down is an A element drawn into the A frame; windowless play shows it as a float at
 * its anchor's place, and where a piece moved otherwise would show it a second time it showed black.  The "under"
 * pixels are what the A frame holds there without the boxes: the base and every A element but those whose area is one
 * of the wanted rectangles (the map, the World Map and Status art that are really there).
 *  - pdos_compose_under_want: the boxes' rectangles (A canvas pixels; at most PDOS_UNDER_MAX, n 0: none), given with
 *    the scene (wl.c read_scene).  A different list composes their under pixels whole at the next composition;
 *    afterwards each composition of the A frame composes them where its damage box reaches them, so the under pixels
 *    change only with the A frame (the damage returned holds every change of them).
 *  - pdos_compose_under: frame `a` (the frame last returned) and a wanted rectangle box: the under pixels (box's
 *    top-left at *px, rows *pitch pixels apart) when box was wanted, matched an A element's area exactly and has been
 *    composed for this frame; NULL otherwise (the caller keeps the box's place black, as before). */
#define PDOS_UNDER_MAX 32
void pdos_compose_under_want(const PresentRect *r, int n);
const uint32_t *pdos_compose_under(const PresentFrame *a, const PresentRect *box, int32_t *pitch);
/* 1 for the N frame: page 0 with the N overlays as 8-bit indices and the 768-byte table through
 * pdos_v8 (the dumps, A-B8); 0 for the A frame */
int pdos_compose_indexed(const uint8_t **px, int32_t *w, int32_t *h, uint8_t rgb768[768]);
uint8_t pdos_compose_input_frame(void);

/* generation numbers for the pointer and tests: the N machine's DAC and the play palette's table */
uint32_t pdos_compose_n_dac_gen(void);
/* OPT-GFX-PC98-03: N frame pixels per DOS pixel, 2 when the N machine has the PC-98 driver's pages (the N frame is then
 * 640 x 400, and its points are halved into DOS pixels where they enter the DOS profile), else 1 */
int pdos_compose_n_scale(void);

#endif /* PDOS_COMPOSE_H */
