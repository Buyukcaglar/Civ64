/*
 * pbs_view.h - the Windows view of the Birth synchronisation BS (extension BS3; docs/verify/BRIEF-bs.md D1,
 * D5, D6, D8, D9, 3.2 items 4 and 5, 3.6, 4).  Portable C.
 *
 * While BS is active the Windows profile shows, instead of the RGB conversion of the virtual screen, the
 * Windows Birth as it looks at the Windows movie frame f = W(t) that corresponds to the DOS Birth's scene of
 * the moment: a replica of the movie (pbs_movie.h, proved by BS2's shadow mirror) started from the core's
 * state at the Birth's start (pbs_core.h) and run forward to f, composed with the live virtual screen.
 *
 * The warp W (3.6), from the script read at the start (validated: the eight SwapAndShow frames SW[k], each
 * with its FadeIn, the FadeOuts FO[k] between them and the final one FO[8], the 44 texts TS[j]..TE[j] of
 * STR# 139 in start order, every fade reaching its full level, item types within {2, 3, 4, 5, 6, 7, 9}),
 * and DOS Birth's sync mark (pdos_bsync.h; n = DOS frames since the mark, N its fade's length):
 *   PRE           SW[1] (picture 1 swapped in, its FadeIn at level 0: black)
 *   FADE_IN(k)    SW[k] + tps * floor(steps * n / N)        (the FadeIn's level floor(steps n / N))
 *   PIC(k)        the FadeIn's end - 1 (SW[k] + 99: the picture, no text yet)
 *   TEXT(j)       TS[j]                                     CLEAR(j)  TE[j]
 *   FADE_OUT(k)   FO[k - 1] + tps * floor(steps * n / N)    (black at n = N)
 *   BUILDING      TE[44]
 *   POST_FADE     FO[8] + tps * floor(steps * n / N)
 *   SETUP         the movie's end (the last item's end + 1: 11501, black)
 *   ABANDONED, NONE, a mark outside the table: f unchanged (hold)
 * f never decreases (the replica runs forward only, every frame in between in item order).
 *
 * The view (CIV_OBSERVER): the setting (pbs_view_set_enabled: civ64 on, the harness's --birth-sync) is
 * kept across resets.  At the core's Birth start (SeekSequence 10B0:005B entry, ra 11E0:01AA) with the
 * setting on and the store open (pbs_assets.h) the replica and the table are made, or BS stays off for
 * this Birth (a log line says why).  At every presentation tick (present.c step 2b, after the profiles
 * advanced: DOS Birth's state is the tick's) pbs_view_advance computes f, runs the replica and composes
 * the frame (at once when none of its inputs changed: note 4 of the brief's Rulings): the live screen's
 * indices with the movie window's visible client replaced by the replica's
 * client, through the live system palette whose entries of god 0..223 (and 224..225 once the first text
 * ran) are the replica's; damage: the core's changed rectangles, the client when the replica's pixels
 * changed, the whole frame when the palette or the window's region changed.  The first frame makes the
 * view shown (the Windows profile's frame, profile_win.c); the core's skip (SetGameCursor 1098:096C entry,
 * ra 11E0:094E) holds f; the core's Birth end (DestroySequencePlayer entry, ra 11E0:01E8) hands back to the
 * virtual screen at the next tick; a replica error hands back at once (a log line).  g_win is never
 * touched (D9).  P0: w16q_* reads only, presentation memory only, no random number, no input.
 */
#ifndef PBS_VIEW_H
#define PBS_VIEW_H

#include <stdint.h>

#include "bs/pbs_assets.h"
#include "bs/pbs_movie.h"
#include "dos/pdos_bsync.h"
#include "frame.h"

struct ObsProbe;

/* ---- the warp (portable; test_pbs_view.c) -------------------------------------------------------- */
typedef struct PbsWarpFade {
    int32_t start, end;                   /* the fade item's frames */
    int32_t steps, tps;                   /* p1, (end - start) / p1 */
} PbsWarpFade;

typedef struct PbsWarp {
    int32_t sw[PBS_PICS + 1];             /* 1..8: the SwapAndShow frames */
    PbsWarpFade in[PBS_PICS + 1];         /* 1..8: the FadeIn starting at sw[k] */
    PbsWarpFade out[PBS_PICS + 1];        /* 1..8: the FadeOuts in start order (out[8]: the final one) */
    int32_t ts[PBS_TEXTS + 1];            /* 1..44: text j's first and last frames */
    int32_t te[PBS_TEXTS + 1];
    int32_t end;                          /* the movie's end: the last item's end + 1 */
} PbsWarp;

/* the table of the script (items[0..n-1]): 0, or -1 with *why (a sentence) */
int pbs_warp_table(const PbsItem *items, int n, PbsWarp *w, const char **why);
/* W for DOS Birth's sync mark s, never below cur (the replica's frame): the frame f to run to */
int32_t pbs_warp_frame(const PbsWarp *w, const PdosBsync *s, int32_t cur);

/* ---- the view ---------------------------------------------------------------------------------------- */
/* the setting (kept across pbs_view_reset): civ64 1 (D6), the harness's --birth-sync */
void pbs_view_set_enabled(int on);
int pbs_view_enabled(void);
/* a new run (present_profiles_init, present_reset): nothing started, not shown, the replica freed */
void pbs_view_reset(void);
/* the observer's probes (present.c's listener, registered with the DOS profile) */
void pbs_view_on_probe(const struct ObsProbe *p);
/* each core present's changed rectangle (present_core_frame) */
void pbs_view_core_damage(PresentRect r);
/* present.c step 2b at every tick, visible or not (O6, T2) */
void pbs_view_advance(uint64_t now_us);
/* 1 once after the view became shown or stopped being shown (present.c redraws the whole client) */
int pbs_view_take_switch(void);
int pbs_view_shown(void);                 /* the Windows profile shows the view's frame */
int pbs_view_active(void);                /* a Birth is being synchronised (started, not ended): D7 */
const PresentFrame *pbs_view_frame(PresentRect *damage);   /* taken damage; NULL when not shown */
const PresentFrame *pbs_view_peek(void);
/* the log (the harness's timeline.log; NULL: none); lines without a newline */
void pbs_view_set_log(void (*fn)(void *ctx, const char *line), void *ctx);
/* presentation-diag.log's line (without "presentation-diag ") */
const char *pbs_view_diag(void);

#endif /* PBS_VIEW_H */
