/*
 * profile_win.c - the Windows graphics profile (profile.h; extension prompt 5.3; draft A 8.1, 8.3).
 * Its frame is S1's g_win: the RGB conversion of the virtual screen through the system palette,
 * 640x480 until the game screen (FIDELITY F105), then the screen's size.  present_core converts each
 * core present's rectangle into it before any profile's on_core_present (A-B5), whatever profile is
 * visible, so present_core_xrgb is always current; the profile shows it at the core presents
 * (shows_core_frame 1) and uses the game's cursor.  Extension BS3: while a Birth is synchronised
 * (pbs_view_shown) the profile's frame is the Birth synchronisation's view instead (present/bs/pbs_view.h),
 * shown by the tick (shows_core_frame 0); g_win is still converted at every core present (D9).
 * MODERN-16: likewise, while Modern's own startup screens are shown (pmst_shown, present/modern/pmst.h), their frame,
 * cursor and input frame are the profile's.
 * Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bs/pbs_view.h"
#include "input.h"
#include "modern/pmst.h"
#include "profile.h"

#define CORE_W 640                    /* the virtual screen until the game screen (F105) */
#define CORE_H 480

static PresentFrame g_win;            /* the Windows profile's frame */
static int g_win_ready;
/* PERF-68 (main2): the palette every pixel of g_win was last converted with (but those other writers patched:
 * pmap_names.c, pmap_smrect.c, which write theirs again at each present that meets them), when g_win_pal_ok: a whole
 * conversion makes it so, a present of a part of the screen under another palette (whose other pixels then keep
 * their old colours) loses it, a palette step's conversion (pwin_core_step) keeps it */
static uint8_t g_win_pal[768];
static int g_win_pal_ok;

PresentFrame *pwin_frame(void)
{
    if (!g_win_ready) {
        present_frame_init(&g_win, CORE_W, CORE_H);
        g_win_ready = 1;
    }
    return &g_win;
}

void pwin_reset(void)
{
    if (g_win_ready) {
        present_frame_free(&g_win);
    }
    g_win_ready = 0;
    g_win_pal_ok = 0;                 /* PERF-68 (main2) */
}

int pwin_core(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r)
{
    PresentFrame *f = pwin_frame();
    int whole = 0;
    if (w >= 1 && h >= 1 && (w != f->w || h != f->h)) {
        /* the game screen (FIDELITY F105): a new frame of the screen's size, wholly damaged; the
         * whole screen is converted below */
        present_frame_free(&g_win);
        present_frame_init(&g_win, w, h);
        r->l = 0;
        r->t = 0;
        r->r = w;
        r->b = h;
        whole = 1;
    }
    present_frame_from_indexed(f, screen, f->w, rgb768, *r);
    if (r->l <= 0 && r->t <= 0 && r->r >= f->w && r->b >= f->h) {
        memcpy(g_win_pal, rgb768, sizeof g_win_pal);   /* PERF-68 (main2): every pixel converted now */
        g_win_pal_ok = 1;
    } else if (g_win_pal_ok && memcmp(g_win_pal, rgb768, sizeof g_win_pal) != 0) {
        g_win_pal_ok = 0;             /* (the pixels outside r kept the old colours) */
    }
    return whole;
}

/* PERF-68 (main2): profile.h */
int pwin_core_step(const uint8_t *screen, int32_t w, int32_t h, const uint8_t *rgb768, PresentRect *r,
                   const PresentRect *parts, int n, PresentRegion *changed, int *stepped)
{
    PresentFrame *f = pwin_frame();
    int i;
    *stepped = 0;
    if (!g_win_pal_ok || n < 0 || (parts == NULL && n > 0) || w != f->w || h != f->h) {
        return pwin_core(screen, w, h, rgb768, r);
    }
    *stepped = 1;
    (void)present_frame_from_palette_step(f, screen, f->w, g_win_pal, rgb768, *r, changed);
    for (i = 0; i < n; i++) {
        present_frame_from_indexed(f, screen, f->w, rgb768, parts[i]);   /* (the pixels drawn: their indices too) */
    }
    memcpy(g_win_pal, rgb768, sizeof g_win_pal);
    return 0;
}

/* ---- the profile's callbacks (8.1) ------------------------------------------------------------- */
static int win_available(const char **reason)
{
    (void)reason;
    return 1;
}

static void win_reset(void)
{
    /* the frame belongs to present_reset (the view may already show it: civ64 registers after the
     * window exists) */
}

static int win_shows_core_frame(void)
{
    return !pbs_view_shown() && !pmst_shown();    /* extension BS3, MODERN-16: the view is shown by the tick */
}

static const PresentFrame *win_frame(PresentRect *damage)
{
    PresentFrame *f;
    if (pmst_shown()) {
        return pmst_frame(damage);        /* MODERN-16 */
    }
    if (pbs_view_shown()) {
        return pbs_view_frame(damage);    /* extension BS3 */
    }
    f = pwin_frame();
    *damage = f->damage;
    memset(&f->damage, 0, sizeof f->damage);
    return f;
}

static const PresentFrame *win_peek(void)
{
    if (pmst_shown()) {
        return pmst_peek();               /* MODERN-16 */
    }
    return pbs_view_shown() ? pbs_view_peek() : pwin_frame();    /* extension BS3 */
}

static int win_cursor(PresentCursor *out, int *changed)
{
    return pmst_cursor(out, changed); /* the game's cursor (RT_CURSOR); MODERN-16: none in the Intro and Birth */
}

static uint8_t win_input_frame(void)
{
    return pmst_shown() ? (uint8_t)PI_FRAME_MODERN : 0u;  /* the Windows virtual screen (10.1); MODERN-16 */
}

const PresentProfile present_profile_windows = {
    "windows",
    win_available,
    win_reset,
    NULL,                             /* events: the frame follows the core presents only */
    NULL,
    NULL,                             /* the conversion is present_core's (pwin_core), always */
    NULL,
    win_shows_core_frame,
    win_frame,
    win_peek,
    win_cursor,
    NULL,                             /* never indexed: the dumps are 24-bit (7.3) */
    win_input_frame,
    NULL,                             /* extension UX3: no 320x200 frame, the 4:3 option never acts */
    NULL,                             /* extension A43: never in DOS gameplay, the 4:3 gameplay item never acts */
};
