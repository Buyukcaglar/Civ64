/*
 * pbs_core.h - the replica of the Windows Birth movie started from the core's state (extension BS3; docs/
 * verify/BRIEF-bs.md 3.2 items 2 and 3, D3, D4, 3.5).  Shared by the shadow mirror (pbs_check.c, BS2) and
 * the Windows view (pbs_view.c, BS3); moved here from BS2's mirror unchanged.
 *
 * At the Birth's start (SeekSequence 10B0:005B entry from 11E0:01A5, ra 11E0:01AA; before any of the
 * movie's frames runs) pbs_core_start reads, through w16q_* only (P0, O4): the 256-colour path's three
 * flags (g_noPaletteDevice 1420:17A6, g_is16ColorDisplay 1420:17A8, g_monochromeMode 12D8:28FC: all 0, else
 * refused), the movie's items (Movie.items, itemCount), frameRect, displayOffset, Movie.hPalette's block,
 * the god log palette's 236 entries (g_hGodLogPalette 1420:9964, entries at +4), the god palette object
 * (g_hGodPalette 1420:9966: its entries and realization map), the system palette, g_staticSystemColors
 * 12D0:0066, the three CLUTs (12B0:005A, 0082, 006E), g_civFonts 1420:5484 and g_currentFontIndex
 * 12D8:0024, the movie window (WindowPort.hwnd, fontHeight) and its client pixels from the screen, and
 * starts pbs_movie (pbs_movie.h) with text operations on w16q_draw_on: GetTextExtent's width and tmHeight
 * of the core's HFONT (W16Q_OP_TEXTOUT on a 1 x 1 surface, w16q_font), the colour of an explicit RGB in
 * the window DC's palette (W16Q_OP_COLOR with g_hGodPalette) and TextOut on the replica's client.
 * Under CIV_OBSERVER 0 nothing is declared.  Portable C.
 */
#ifndef PBS_CORE_H
#define PBS_CORE_H

#include <stdint.h>

#include "bs/pbs_movie.h"
#include "w16_obs.h"                       /* vptr_t, W16qRgn and CIV_OBSERVER (vm.h) */

#if CIV_OBSERVER

#define PBS_RA_BIRTH_SEEK 0x11E001AAu       /* SeekSequence@11E0:01A5: the Birth's start (T1) */

typedef struct PbsCore {
    PbsMovie *mv;                           /* the replica (pbs_core_free) */
    vptr_t movie, items_va;                 /* the core's Movie and its items */
    int nitems;
    uint16_t hwnd, god_hpal;                /* the movie window, g_hGodPalette (the text colours) */
    int32_t cw, ch;                         /* the client's size (frameRect) */
    uint16_t god_n;                         /* the god palette's entries and their system indices */
    uint8_t god_map[256];
    int god_realized;
} PbsCore;

/* The replica of `movie` (SeekSequence's entry: Movie.frame becomes `frame`) into *c, which must stay
 * where it is while the replica lives (its text operations use it): 0, or -1 with *why (a sentence;
 * nothing kept). */
int pbs_core_start(PbsCore *c, vptr_t movie, int32_t frame, const char **why);
void pbs_core_free(PbsCore *c);
/* the movie window's visible client region now and its screen origin: 0, or -1 (no such window) */
int pbs_core_client_vis(const PbsCore *c, int32_t *cx, int32_t *cy, W16qRgn *rgn);
#endif /* CIV_OBSERVER */

#endif /* PBS_CORE_H */
