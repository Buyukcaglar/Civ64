/* Indexed Amiga drawing surfaces. Scene geometry comes from Amiga callers;
 * neither DOS's font metrics nor DOS's 320x200 brush assumptions apply here.
 * Coordinates are logical pixels; no host scaling, clocks or game-state access. */
#ifndef CIV_PAMIGA_DRAW_H
#define CIV_PAMIGA_DRAW_H
#include "frame.h"
#include "amiga_resource.h"

typedef struct PamigaBackdrop PamigaBackdrop;
typedef struct PamigaCaptureCache PamigaCaptureCache;
typedef struct PamigaCanvas {
    uint16_t width, height;
    uint32_t capacity;
    uint8_t *pixels;
    uint8_t rgb[768];
    PresentRect dirty;
    PresentFrame frame;
    PamigaBackdrop *backdrop;
    PresentFrame composed;
    int composed_invalid;
    int16_t origin_x,origin_y;
    uint8_t *indexed_pixels;
    uint32_t indexed_capacity;
    uint8_t indexed_rgb[768];
    int indexed_dirty,indexed_ok;
    /* Display policy follows a retained startup parent through modal copies.
       Independent full-page painting discards it with the old backdrop. */
    int startup_frame;
    /* Actual map parents keep adaptive dialog placement through snapshots;
       an independent native scene starts its own fixed-coordinate page. */
    int map_frame;
    /* One private, unpainted capture page owned only by this source canvas.
       Full copies share its immutable backdrop, never this cache ownership. */
    PamigaCaptureCache *capture_cache;
} PamigaCanvas;
enum { PAMIGA_BLIT_OPAQUE = 0, PAMIGA_BLIT_MASK = 1, PAMIGA_BLIT_ZERO = 2 };
/* Fresh/freed canvas required. Snapshot/capture may also allocate at entry. */
int pamiga_canvas_init(PamigaCanvas *canvas, unsigned width, unsigned height);
/* Reinterpret a preallocated canvas, discarding its pixels and marking full
 * damage. No allocation. Decoded image bounds remain independently limited. */
int pamiga_canvas_resize(PamigaCanvas *canvas,unsigned width,unsigned height);
void pamiga_canvas_free(PamigaCanvas *canvas);
enum { PAMIGA_ANCHOR_CENTER=0, PAMIGA_ANCHOR_ROOT=1 };
/* Capture the local native page and the complete immutable parent. Full-page
 * copies propagate this context; a full fill starts a replacement page. */
int pamiga_canvas_capture(PamigaCanvas *dst,const PamigaCanvas *src,int anchor);
/* Same immutable-parent capture at a signed native-page origin. Sampling and
 * composition clip to the parent; out-of-parent samples are pen0. Origins
 * must fit the canvas's signed16 coordinate storage. */
int pamiga_canvas_capture_at(PamigaCanvas *dst,const PamigaCanvas *src,int ox,int oy);
int pamiga_canvas_snapshot(PamigaCanvas *dst,const PamigaCanvas *src);
/* Logical shown point -> native page point. Never clamps outside positions. */
int pamiga_canvas_point(const PamigaCanvas *canvas,int16_t *x,int16_t *y);
int pamiga_canvas_indexed(PamigaCanvas *canvas,const uint8_t **pixels,int32_t *w,int32_t *h,uint8_t rgb[768]);
void pamiga_canvas_palette(PamigaCanvas *canvas, const uint8_t rgb[768]);
void pamiga_canvas_fill(PamigaCanvas *canvas, int16_t x, int16_t y,
                        int16_t width, int16_t height, uint8_t colour);
void pamiga_canvas_recolour(PamigaCanvas *canvas, int16_t x, int16_t y,
                            int16_t width, int16_t height, uint8_t from, uint8_t to);
void pamiga_canvas_image(PamigaCanvas *canvas, const AmigaImage *image,
                         int16_t sx, int16_t sy, int16_t width, int16_t height,
                         int16_t dx, int16_t dy, unsigned mask);
/* Overlap-safe page copy, equivalent to the native rectangle blitter. */
void pamiga_canvas_copy(PamigaCanvas *dst, const PamigaCanvas *src,
                        int16_t sx, int16_t sy, int16_t width, int16_t height,
                        int16_t dx, int16_t dy);
/* Amiga game measure 0x22166 -> 0x102c0: sums CharSpace, ignoring high-bit
 * inline colour bytes and undefined characters. This differs from a generic
 * OS text extent for fonts with nonzero kerning. Supplied fonts have zero kern. */
int pamiga_text_width(const AmigaFont *font, const uint8_t *text, uint32_t length);
/* Top-left y, as game 0x6f5f8 (adds tf_Baseline before Move/Text). High-bit
 * bytes switch the foreground pen without consuming a character cell.
 * jam2=0: foreground only; jam2=1: also background of character cells. */
void pamiga_canvas_text(PamigaCanvas *canvas, const AmigaFont *font,
                        int16_t x, int16_t y, const uint8_t *text, uint32_t length,
                        uint8_t foreground, uint8_t background, int jam2);
/* Converts changed indexed pixels only. Taking damage does not redraw or tick. */
const PresentFrame *pamiga_canvas_frame(PamigaCanvas *canvas, PresentRect *damage);
const PresentFrame *pamiga_canvas_peek(PamigaCanvas *canvas);
#endif
