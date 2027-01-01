/*
 * pbs_movie.h - the replica of the Windows Birth movie for the Birth synchronisation BS (extension BS2,
 * docs/verify/BRIEF-bs.md D1, 3.1, 3.2 items 2 and 3).  Portable C (DESIGN.md 1).
 *
 * The movie's state after frame f is a pure function of f (BRIEF-bs.md 3.1): AdvanceMovie runs every
 * frame in order, its fades are frame-based and no item of the Birth draws a random number.  The replica
 * runs the same items over the same inputs, forward only, frame by frame and item by item in list order,
 * as AdvanceMovie's catch-up does, so it can be stepped to any frame ahead of the core (BS3) and, stepped
 * to the core's own progress, must equal the core's screen (the shadow mirror, pbs_check.h).
 *
 * The item semantics are transcribed from the translated core (claude/port/core, read-only):
 *   AdvanceMovie 10B0:0461 (seg023_10B0_p1.c): the item range test, the rectangle (the item's, or the
 *     frame rectangle when its right or bottom is 0; the 320-row clamp), and the types
 *     2 LoadClut   the movie palette's entries p2.. from g_clut129/130/133Colors (p1 0x81/0x82/0x85),
 *     3, 4 fades   CreatePaletteFade 10A8:0000 at the start (steps p1, ticks per step (end - start) / p1,
 *                  a copy of the movie palette, entries p2.., p3 of them); StepPaletteFadeIn/Out
 *                  10A8:00FC/018E on the later frames, DestroyPaletteFade at the end;
 *                  ApplyPaletteFadeLevel 10A8:0228 (16-bit products) into SetGodPaletteFromHandle,
 *     5 SetFont    TextFont 1100:0A3B -> SetCivFont 11E8:0B40 (font ids 3 and 8 only: g_civFonts index
 *                  17, line height 18; BRIEF-bs.md D3's single transcribed constant),
 *     6 LoadPicture GR_PicRead 10B8:079D into the back port (pbs_assets.h) and GR_PortDataToBitmap,
 *     7 text      at its first frame (or each frame with 0x400): 0x100 AnimatePortPalette 1200:00A8
 *                  (entries p4, p4 + 1 of the movie palette into the god palette); GetIndString(p1, p2)
 *                  and DrawTextInRect 1098:0ED1 (colour p4 + 10, flags p3) on the window; at its last
 *                  frame the front port re-blitted over its rectangle offset by displayOffset,
 *     9 SwapAndShow the ports swapped; the front colour table's entries p1.. (p2 of them) into the movie
 *                  palette (CopyPaletteEntries 1098:201D, the 236 limits); p3 == 1 SetGodPaletteFromHandle;
 *                  displayOffset (p3, p4); CopyPortToWindow 10D0:0861 of the front bounds offset by it;
 *   SetGodPaletteEntries 1090:0376 (the 236 clamp, flags 1) and w16's AnimatePalette (gdi_pal.c: the
 *   PC_RESERVED entries of the realized god palette into the system palette through its map);
 *   GetColorIndexRGB 1098:0215 and SetForeColor 1098:0E0B for the text colours (an explicit RGB);
 *   CopyPortToWindow's BitBlt (gdi_draw.c: indices copied, source pixels outside the bitmap skipped).
 * The 256-colour path only (g_noPaletteDevice, g_is16ColorDisplay and g_monochromeMode 0: BRIEF-bs.md
 * 3.5).  Anything else (another item type, a picture or colour base the store does not hold, a font id
 * other than 3 or 8, the version string, out-of-range palette entries) is refused at the start, or
 * stops the replica with an error when met: BS stays off then (D6, 4.4).
 *
 * Positions.  A position (frame, item, phase) says: every frame before `frame` has run; in `frame`, the
 * items before `item` have run, and `item` has run up to and including its palette animation when phase
 * is 1 (phase 0: not at all).  An item with a palette animation (an "op": a fade step that applies a
 * level, a text start with 0x100, a SwapAndShow with p3 == 1) has the phase 1 between its op and the
 * rest of its work (the text's drawing, the SwapAndShow's blit).  The core presents the screen inside
 * each op (w16's forced present), which is why the mirror needs it.
 *
 * Text drawing goes through PbsTextOps (the mirror and BS3: w16q_draw_on with the core's HFONT; the unit
 * test: a model), so this file needs no w16 header.
 */
#ifndef PBS_MOVIE_H
#define PBS_MOVIE_H

#include <stdint.h>

#define PBS_ITEMS_MAX 128
#define PBS_GOD_ENTRIES 236
#define PBS_FONTS 30                      /* g_civFonts */
#define PBS_CLUTS 3                       /* g_clut129Colors, g_clut130Colors, g_clut133Colors */
#define PBS_CLUT_BYTES 256u
#define PBS_CLIENT_MAX 0x400000u          /* a larger client is refused */

typedef struct PbsItem {                  /* a MovieItem (30 bytes, civ_layout.h) */
    int16_t type;
    int16_t l, t, r, b;                   /* its RECT */
    int32_t start, end;
    int16_t p1, p2, p3, p4;
} PbsItem;

typedef struct PbsPos {
    int32_t frame;
    int16_t item;
    uint8_t phase;
} PbsPos;

typedef struct PbsTextOps {
    void *ctx;
    /* GetTextExtent's width (its low word) and tmHeight of text in font hfont: 0, or -1 */
    int (*measure)(void *ctx, uint16_t hfont, const uint8_t *text, int len, int16_t *width, int16_t *height);
    /* the physical index an explicit-RGB colorref gets in the window's DC (the god palette selected) */
    int (*color)(void *ctx, uint32_t colorref);
    /* TextOut on the client surface (rows w bytes apart): reference point (x, y), TA_LEFT | TA_TOP,
     * transparent, value fg, clipped to the surface: 0, or -1 */
    int (*draw)(void *ctx, uint8_t *surf, int32_t w, int32_t h, uint16_t hfont, int32_t x, int32_t y,
                const uint8_t *text, int len, uint8_t fg);
} PbsTextOps;

/* What the replica starts from: the core's state at the Birth's start (the mirror and BS3 read it at the
 * SeekSequence probe, before any of the movie's frames runs).  Copied by pbs_movie_init. */
typedef struct PbsMovieStart {
    const PbsItem *items;                 /* the script, nitems of them */
    int nitems;
    int16_t frame_l, frame_t, frame_r, frame_b;   /* Movie.frameRect (GetClientRect) */
    int32_t frame;                        /* Movie.frame: the next frame to run */
    int16_t display_x, display_y;         /* Movie.displayOffsetX, Y */
    const uint8_t *movie_pal;             /* Movie.hPalette's block, movie_pal_size bytes */
    uint32_t movie_pal_size;
    const uint8_t *god;                   /* the god log palette's 236 entries (r, g, b, flags) */
    const uint8_t *god_obj;               /* the god palette object's entries (4 bytes each), god_n */
    const uint8_t *god_map;               /* its realization map (god_n), when realized */
    uint16_t god_n;
    int god_realized;
    const uint8_t *sys;                   /* the system palette, 256 x (r, g, b) */
    const uint8_t *client;                /* the window's client pixels (indices), w x h of frameRect */
    const uint8_t *static_colors;         /* g_staticSystemColors: 20 x (r, g, b, flags) */
    const uint8_t *clut[PBS_CLUTS];       /* g_clut129Colors, g_clut130Colors, g_clut133Colors */
    uint32_t clut_len[PBS_CLUTS];
    uint16_t fonts[PBS_FONTS];            /* g_civFonts */
    int16_t font_index;                   /* g_currentFontIndex */
    int16_t window_font_height;           /* the movie window's WindowPort.fontHeight */
    PbsTextOps text;
} PbsMovieStart;

typedef struct PbsMovie PbsMovie;

/* A replica at the start position (start->frame, 0, 0): 0, or -1 with pbs_movie_message (a refused
 * script or input; nothing kept).  Needs the store open (pbs_assets.h). */
int pbs_movie_init(PbsMovie **out, const PbsMovieStart *start);
const char *pbs_movie_init_message(void);   /* why the last pbs_movie_init refused ("" after a start) */
void pbs_movie_free(PbsMovie *m);
/* Runs forward to `to`: 0; 1 when `to` is behind the replica (nothing changes); -1 on an error (the
 * replica stops; pbs_movie_message says why). */
int pbs_movie_run_to(PbsMovie *m, PbsPos to);
PbsPos pbs_movie_pos(const PbsMovie *m);
const char *pbs_movie_message(const PbsMovie *m);
int pbs_movie_failed(const PbsMovie *m);

/* positions (no state changes) */
int pbs_pos_cmp(PbsPos a, PbsPos b);
/* the first position of frame f, and its end (f + 1, 0, 0) */
PbsPos pbs_pos_frame(int32_t f);
/* From `from` (inside frame from.frame), the position right after the next op of that frame: 0 with
 * *out, -1 when the frame has no further op. */
int pbs_movie_next_op(const PbsMovie *m, PbsPos from, PbsPos *out);
/* From `from`, the next item of from.frame that does work of `type` at that frame (6: a LoadPicture of
 * picture `id`; 7: a text drawn at that frame; 3 or 4: a fade starting at that frame (id: -1) or the
 * fade item whose index is `id`): 0 with *out = (frame, item, phase 0), -1 when none. */
int pbs_movie_find(const PbsMovie *m, PbsPos from, int type, int id, PbsPos *out);
/* 1 when the rest of from.frame from `from` on changes neither the client nor the palette (so the
 * screen at `from` and at the frame's end look the same), else 0 */
int pbs_movie_inert_rest(const PbsMovie *m, PbsPos from);
int pbs_movie_item_count(const PbsMovie *m);
const PbsItem *pbs_movie_item(const PbsMovie *m, int i);

/* the replica's outputs */
const uint8_t *pbs_movie_client(const PbsMovie *m, int32_t *w, int32_t *h);  /* indices, rows w apart */
const uint8_t *pbs_movie_sys(const PbsMovie *m);                            /* 256 x (r, g, b) */
const uint8_t *pbs_movie_god(const PbsMovie *m);                            /* 236 x 4 */
/* what the replica's window shows (coverage): the front picture id (0: none), the text being shown
 * (the STR# index, 0: none), and for the last op the fade item index and level (-1: none) */
int16_t pbs_movie_front_pic(const PbsMovie *m);
int16_t pbs_movie_text_shown(const PbsMovie *m);
void pbs_movie_last_fade(const PbsMovie *m, int *item, int *level);
/* the number of ops run so far, client and palette changes (versions for a view's damage) */
uint32_t pbs_movie_ops(const PbsMovie *m);
uint32_t pbs_movie_client_version(const PbsMovie *m);
uint32_t pbs_movie_palette_version(const PbsMovie *m);

#endif /* PBS_MOVIE_H */
