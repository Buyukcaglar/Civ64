/*
 * pnative_zoom.h - unit ZF (docs/ext-ZF-record.md): the zoomed map of the Amiga and Atari ST play pages at the host's
 * resolution.  Portable C.
 *
 * Those pages are composed in their own art pixels (pamiga_play.c), the zoomed map too: at a level whose factor is not
 * whole an art pixel is one or two page pixels wide, so uneven, and at a level out some are left out.  After the page
 * is scaled into the view, its map pixels are drawn again from the unscaled art with area weights (scale.h's sharp
 * rule), so every art pixel has the same size there.  What lies over the map (a menu, a dialog, another scene) is
 * known by comparison: only a page pixel that shows the zoomed map's own pixel, as do the eight around it, is drawn
 * again; every other stays as the scaler left it.  The page itself, its input and its state are unchanged.
 */
#ifndef CIV_PRESENT_PNATIVE_ZOOM_H
#define CIV_PRESENT_PNATIVE_ZOOM_H

#include <stdint.h>

#include "frame.h"
#include "scale.h"

typedef struct PNativeZoom {
    const uint8_t *field;      /* the unscaled map's indices, field_w x field_h */
    int32_t field_w, field_h;
    const uint8_t *page;       /* the page without popups, page_w x page_h indices; its map from (map_x, map_y) on */
    int32_t page_w, page_h;
    int32_t map_x, map_y;
    int32_t x0, y0;            /* the field pixel at (map_x, map_y) */
    int32_t zp, zq;            /* page pixels per field pixel: zp / zq */
    uint32_t pal[256];         /* XRGB */
} PNativeZoom;

/* The map's pixels in client rectangle r of view (L.cw x L.ch, just scaled from f with L) drawn again.  A frame of
 * another size than the page: nothing. */
void pnative_zoom_draw(const PNativeZoom *z, const PresentFrame *f, const PresentLayout *L, uint32_t *view,
                       const PresentRect *r);

#endif /* CIV_PRESENT_PNATIVE_ZOOM_H */
