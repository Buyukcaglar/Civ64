/*
 * crt.h - the "CRT scanlines" filter of the host presentation (extension CRT, the user's request of 2026-10-17,
 * docs/verify/BRIEF-extras.md; docs/ext-CRT-record.md; extension CRT2, the user's report of 2026-10-18 about 23:50
 * UTC, docs/ext-CRT2-record.md).
 *
 * The user's choice is one fixed filter: DOSBox Pure Unleashed's CRT filter with "Only Scanlines", scanline intensity
 * "Normal gaps", blur/sharpness "Sharpest", the phosphor mask strength "Default" (no mask is drawn in the scanlines
 * mode, so it has no effect), no curvature, no rounded corners, no overscan border, and the aspect of civ64's 4:3
 * items.  The math follows that filter's fragment shader (fragment_shader_crt_src in DOSBox Pure Unleashed's
 * main.cpp, (C) Bernhard Schelling, GPL-2.0-or-later), reimplemented in civ64's own portable C; no code is copied.
 * With the settings above (ScanlineThinness T = 0.5 + 3 * 0.05 = 0.65, ShadowMask 1, Curvature 0, Corner 0) the
 * shader's scan weights of a row at distance a (0 .. 0.5 source rows) from its own source row's centre are
 *   own = cos(min(0.5, a * T) * 2 pi) / 2 + 1/2 and neighbour = cos(min(0.5, (1 - a) * T) * 2 pi) / 2 + 1/2,
 * and its tonal curve is midOut = 0.18 / (1.5 - T), pMidIn = 0.18, ty = (midOut - pMidIn) / ((1 - pMidIn) * midOut),
 * tz = (pMidIn - pMidIn * midOut) / (midOut - pMidIn * midOut); p = max(2^-24, max channel); out = colour * f(p) / p
 * with f(p) = p / (p * ty + tz), in linear light (the shader's sRGB pair: ((c + 0.055) / 1.055)^2.4 and its inverse).
 *
 * Extension CRT2 (the user's report: the CRT unit smoothed the picture and slowed civ64 down): civ64 applies no
 * resampling.  Each image pixel keeps the clean (scaled) pixel itself, as with the filter off, and is multiplied by its
 * image row's scan weight w = own + neighbour (the shader's weight sum, which is what a uniform area gets there, so
 * the gaps are as dark as the shader's), then the tonal curve.  The shader's horizontal taps (2^(-7 d^2), which blend
 * two source columns at their boundary) and its blend of two source rows between their centres are left out: at
 * DOSBox's many screen pixels per source pixel they are invisible, at civ64's 2..5 they were a visible blur.  A pixel
 * is three table reads for the decoded channels, one table read for the factor of (w, the brightest channel) and three
 * for the encoded channels; a run of equal pixels in a row reuses the last result.  Portable C (DESIGN.md 1).
 */
#ifndef CIV_PRESENT_CRT_H
#define CIV_PRESENT_CRT_H

#include <stdint.h>

#include "frame.h"
#include "scale.h"

#define PRESENT_CRT_LEVELS 256     /* the scan weight's steps (w = level / 255) */

typedef struct PresentCrt {
    int valid;
    PresentLayout L;       /* the layout the tables belong to */
    int32_t gw, gh;        /* the source grid (the frame's pixels; the DOS A frame's DOS pixels) */
    uint8_t *lvl;          /* per image row: its scan weight's level (sh entries) */
    int grid;              /* extension CRT5: the scanlines on the two-row output grid (present_crt_grid_rule) */
    int32_t ph;            /* extension CRT5b: the output rows the gh scanlines are spaced over (L.sh: the image) */
} PresentCrt;

/* The tables of the filter for layout L and a gw x gh source grid over the frame (each at least 1).  A crt starts
 * zeroed. */
void present_crt_set(PresentCrt *c, const PresentLayout *L, int32_t gw, int32_t gh);
void present_crt_free(PresentCrt *c);

/* The client rectangle whose output depends on the client rectangle r of the clean image: r itself (CRT2: a pixel
 * depends on its own clean pixel only), clipped to the client; r empty: empty. */
void present_crt_expand(const PresentCrt *c, const PresentRect *r, PresentRect *out);

/* Filters the image pixels of the client rectangle r (clipped to the image) from the clean client image src into
 * dst (both L.cw x L.ch XRGB, top-down); the border outside the image is copied unchanged. */
void present_crt_apply(const PresentCrt *c, const uint32_t *src, uint32_t *dst, const PresentRect *r);

/* The scan weight's level of image row e of c (tests). */
int present_crt_level(const PresentCrt *c, int32_t e);

/* Extension CRT3 (the user's report of 2026-10-20: DOSBox Pure Unleashed's "Aspect Ratio Correction: On (double-scan
 * when applicable)", docs/ext-WL4CRT3-record.md): the scanlines of a source of `rows` rows shown in a display mode of
 * mode_lines lines.  With that setting DOSBox Pure double-scans the modes VGA scans twice (render.src.dblh: the 200-
 * and 240-line modes, every mode below 350 lines): each source line is output twice (dosbox_pure_libretro.cpp
 * GFX_StartUpdate / GFX_EndUpdate), and the CRT shader's scanlines follow the output lines (its InputSize is the
 * core's frame), so such a mode has two scanlines per source row.  Extension CRT4 (the user's direction of
 * 2026-10-20 about 22:00 UTC, docs/ext-CRT4-record.md): double-scan everywhere when the option is on, regardless of
 * the graphics and the resolution (the Windows graphics' 480-line screen too: 960): the scanlines of a source of
 * `rows` rows are always 2 * rows. */
int32_t present_crt_scanlines(int32_t rows);

/* Extension CRT5 (the user's report of 2026-10-21 about 00:00 UTC: the scanlines not applied properly to the Windows
 * graphics; docs/ext-CRT5-record.md).  Each image row takes the weight at its centre, so `lines` scanlines over sh
 * output rows show only when the period P = sh / lines lets the rows' centres fall at different distances from the
 * scanlines' centres: at P = 1 every row lies on a centre and at P = 2 every row a quarter scanline off one, so all
 * rows had the same weight and no gap showed (the Windows screen's 960 at 2x and 4x, 1280 x 960 and 2560 x 1920, the
 * game screen at the same factors; a DOS frame at P = 2), and just above 1 or 2 the rows drift through those phases
 * slowly (faint bands: the Windows screen at fit on a 1080-line screen, P = 1.125).  The rule: the scanlines follow
 * the source rows as before (CRT4: two a row) where every source row keeps a clear gap, P >= 2.25 or 1.4 <= P < 1.75
 * (each row's darkest weight at most 0.81 of its brightest: measured for every P, 2 per row of a 200-, 480- and
 * 540-row source); elsewhere they lie on the output rows: one scanline every two output rows, its centre on the
 * image's even rows (weight 1), its gap on the odd rows (the darkest weight, 0.546) - the finest regular scanlines a
 * screen of that size can show (at 2x one a source row, at 4x exactly two).  1: the two-row grid for sh and lines. */
int present_crt_grid_rule(int32_t sh, int32_t lines);

/* Extension CRT5b (the user's addition of 2026-10-21 about 00:30 UTC: in a window the filter was scaled down with
 * the picture; it shall look the same at every resolution): as present_crt_set, but the gh scanlines are spaced as
 * over ph output rows (the image rows the same frame has full screen on the window's monitor), so a window's image
 * rows get the weights of the full-screen picture's first rows: the same period, darkness and grid rule in screen
 * pixels at every window size.  ph < 1: L.sh (present_crt_set). */
void present_crt_set_period(PresentCrt *c, const PresentLayout *L, int32_t gw, int32_t gh, int32_t ph);

#endif /* CIV_PRESENT_CRT_H */
