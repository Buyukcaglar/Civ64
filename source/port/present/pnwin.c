/*
 * pnwin.c - the OS native windows subtype's portable part (pnwin.h; OPT-DISPLAY-NATIVE-WINDOWS-01..03,
 * docs/native-windows-record.md).  The snapshot is read through w16q_* inside the observer's guard; the rest is pure.
 * P0: only this module's memory is written.  Portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "input.h"
#include "pamiga_play.h"                       /* NW-10: the panels' pens and title font */
#include "patari.h"
#include "pnwin.h"
#include "present.h"
#include "profile.h"
#include "w16_obs.h"

/* ---- admission ---- */
/* NW-09 (the user's direction of 2026-11-03: OS Native under every graphics style): the visible frame is laid out on
 * the core's screen, so that a Win16 window's body is the same rectangle in it as in the core's frame (the host windows
 * show those pixels in the profile's own art):
 *  - the Windows graphics (and the Modern graphics, which are they with the pack composited, and Custom with a CivWin
 *    mod) while they show the core's frame (not the Birth view, not Modern's startup screens);
 *  - the DOS graphics (and PC-98, a DOS edition, and Custom with a CivDOS mod) on their A canvas, the play screen: DOS
 *    art drawn at the Windows windows' places over the core's screen (DOS-PROFILE row 96: the map window, the World
 *    Map, the Status window), input in virtual-screen points;
 *  - the SNES graphics' play view: the core's screen with the map and the World Map in the edition's squares;
 * each with a frame of the core screen's size. Their own pages (an N canvas: the DOS intro, city screen, reports; the
 * SNES pages; the Amiga and Atari ST pages with their own layout) are screens of their own (PNWIN_WHY_FRAME): the
 * native windows retire and the profile shows its full-window picture, as for the Windows Birth view. */
#if CIV_OBSERVER
static int frame_on_core(void)
{
    int prof = present_profile_visible();
    uint8_t in = present_input_frame();
    const PresentFrame *f;
    const PresentFrame *core;
    if (prof == PRESENT_PROFILE_WINDOWS) {
        return present_visible_shows_core() && in == (uint8_t)PI_FRAME_WINDOWS;
    }
    if (prof != PRESENT_PROFILE_DOS && prof != PRESENT_PROFILE_SNES) {
        return 0;                      /* the Amiga and Atari ST graphics lay their play page out on their own */
    }
    if (in != (uint8_t)PI_FRAME_A && in != (uint8_t)PI_FRAME_WINDOWS) {
        return 0;
    }
    f = present_shown_frame();
    core = pwin_frame();
    return f != NULL && core != NULL && f->w == core->w && f->h == core->h && f->w > 0 && f->h > 0;
}
#endif

int pnwin_admit(void)
{
#if !CIV_OBSERVER
    return PNWIN_WHY_OBSERVER;
#else
    int prof = present_profile_visible();
    if (prof == PRESENT_PROFILE_AMIGA || prof == PRESENT_PROFILE_ATARI_ST) {
        /* NW-10 (docs/native-windows-record.md 16): their play page laid out for its panels (present.c), its map part
           the stage's; their other screens keep the full-window look */
        if (!present_panels_active()) {
            return PNWIN_WHY_FRAME;
        }
    } else if (!frame_on_core()) {
        return PNWIN_WHY_FRAME;
    }
    if (present_windowless_showing()) {
        return PNWIN_WHY_WINDOWLESS;
    }
    if (present_view_layout() == NULL) {
        return PNWIN_WHY_VIEW;
    }
    return PNWIN_ADMITTED;
#endif
}

const char *pnwin_why_text(int why)
{
    switch (why) {
    case PNWIN_ADMITTED:
        return "";
    case PNWIN_WHY_OBSERVER:
        return "not in this build (no observer)";
    case PNWIN_WHY_PROFILE:
        return "the graphics lay their play screen out on their own";
    case PNWIN_WHY_FRAME:
        return "the graphics show a screen of their own";
    case PNWIN_WHY_WINDOWLESS:
        return "windowless play shows";
    case PNWIN_WHY_VIEW:
        return "no view";
    default:
        return "?";
    }
}

/* FORUM-63 (pnwin.h) */
int pnwin_pause(int why, int core_like, uint16_t stage_main, uint16_t map_now)
{
    return why == PNWIN_WHY_FRAME && core_like && stage_main != 0u && map_now == stage_main;
}

/* ---- the pure rules ---- */
int pnwin_chrome(uint32_t style, uint32_t exstyle)
{
    if ((style & PNWIN_WS_CAPTION) == PNWIN_WS_CAPTION) {
        return PNWIN_CHROME_CAPTION;
    }
    if ((style & PNWIN_WS_DLGFRAME) != 0u || (exstyle & PNWIN_WS_EX_DLGMODALFRAME) != 0u) {
        return PNWIN_CHROME_DIALOG;
    }
    if ((style & (PNWIN_WS_BORDER | PNWIN_WS_THICKFRAME)) != 0u) {
        return PNWIN_CHROME_BORDER;
    }
    return PNWIN_CHROME_NONE;
}

static int key_is(const PNWinKey *k, const PNWinEntry *e)
{
    return k->used && k->kind == e->kind && k->h16 == e->h16 && k->serial == e->serial;
}

int pnwin_plan(const PNWinKey *slots, int nslots, const PNWinSnap *s, PNWinPlan *p)
{
    int taken[PNWIN_MAX];
    int i;
    int j;
    int nfree = 0;
    memset(p, 0, sizeof *p);
    if (nslots < 0 || nslots > PNWIN_MAX || s->n < 0 || s->n > PNWIN_MAX) {
        return -1;
    }
    for (j = 0; j < nslots; j++) {
        taken[j] = 0;
    }
    for (i = 0; i < s->n; i++) {
        p->slot_of[i] = -1;
        for (j = 0; j < nslots; j++) {
            if (!taken[j] && key_is(&slots[j], &s->e[i]) && slots[j].chrome == s->e[i].chrome) {
                p->slot_of[i] = j;
                taken[j] = 1;
                break;
            }
        }
    }
    for (j = 0; j < nslots; j++) {
        if (!slots[j].used) {
            nfree++;
        } else if (!taken[j]) {
            p->destroy[p->ndestroy++] = j;
            nfree++;
        }
    }
    for (i = 0; i < s->n; i++) {
        if (p->slot_of[i] < 0) {
            p->create[p->ncreate++] = i;
        }
    }
    p->free_after = nfree;
    return p->ncreate <= nfree ? 0 : -1;
}

void pnwin_view_rect(const PresentLayout *L, const PresentRect *r, PresentRect *out)
{
    present_host_rect_inner(L, r, out);
}

void pnwin_view_cover(const PresentLayout *L, const PresentRect *r, PresentRect *out)
{
    present_host_rect(L, r, out);
}

int pnwin_point(const PresentLayout *L, const PresentRect *v, int32_t cx, int32_t cy, int32_t *lx, int32_t *ly)
{
    return present_map_point(L, v->l + cx, v->t + cy, lx, ly);
}

static PresentRect mk(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect x;
    x.l = l;
    x.t = t;
    x.r = r;
    x.b = b;
    return x;
}

static int rect_meets(const PresentRect *a, const PresentRect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-04/05 ---- */
void pnwin_parts(const PresentRect *wr, const PresentRect *inner, const PresentRect *cap, const PresentRect *sys,
                 const PresentRect *min, const PresentRect *max, int sizable, PresentRect out[PNWIN_PARTS])
{
    int i;
    for (i = 0; i < PNWIN_PARTS; i++) {
        out[i] = mk(0, 0, 0, 0);
    }
    out[PNWIN_PART_CAPTION] = *cap;
    out[PNWIN_PART_SYSMENU] = *sys;
    out[PNWIN_PART_MINIMIZE] = *min;
    out[PNWIN_PART_MAXIMIZE] = *max;
    if (sizable) {
        /* w16's hit test: above inner the top band (left / right in the first / last SM_CXSIZE columns), below it the
           bottom band, beside it the side bands (top / bottom in the first / last SM_CYSIZE rows) */
        int32_t cl = wr->l + PNWIN_SM_SIZE;
        int32_t cr = wr->r - PNWIN_SM_SIZE;
        int32_t ct = wr->t + PNWIN_SM_SIZE;
        int32_t cb = wr->b - PNWIN_SM_SIZE;
        out[PNWIN_PART_TOPLEFT] = mk(wr->l, wr->t, cl, inner->t);
        out[PNWIN_PART_TOP] = mk(cl, wr->t, cr, inner->t);
        out[PNWIN_PART_TOPRIGHT] = mk(cr, wr->t, wr->r, inner->t);
        out[PNWIN_PART_BOTTOMLEFT] = mk(wr->l, inner->b, cl, wr->b);
        out[PNWIN_PART_BOTTOM] = mk(cl, inner->b, cr, wr->b);
        out[PNWIN_PART_BOTTOMRIGHT] = mk(cr, inner->b, wr->r, wr->b);
        out[PNWIN_PART_LEFT] = mk(wr->l, ct > inner->t ? ct : inner->t, inner->l, cb < inner->b ? cb : inner->b);
        out[PNWIN_PART_RIGHT] = mk(inner->r, ct > inner->t ? ct : inner->t, wr->r, cb < inner->b ? cb : inner->b);
    }
    for (i = 0; i < PNWIN_PARTS; i++) {
        if (present_rect_empty(&out[i])) {
            out[i] = mk(0, 0, 0, 0);
        }
    }
}

int pnwin_anchor(const PresentRect *part, const PresentRect *vis, int nvis, int all_visible, int32_t *x, int32_t *y)
{
    PresentRect best = mk(0, 0, 0, 0);
    int64_t area = 0;
    int i;
    if (present_rect_empty(part)) {
        return 0;
    }
    if (all_visible) {
        best = *part;
        area = 1;
    }
    for (i = 0; !all_visible && i < nvis; i++) {
        PresentRect c = *part;
        int64_t a;
        if (c.l < vis[i].l) {
            c.l = vis[i].l;
        }
        if (c.t < vis[i].t) {
            c.t = vis[i].t;
        }
        if (c.r > vis[i].r) {
            c.r = vis[i].r;
        }
        if (c.b > vis[i].b) {
            c.b = vis[i].b;
        }
        if (c.l >= c.r || c.t >= c.b) {
            continue;
        }
        a = (int64_t)(c.r - c.l) * (int64_t)(c.b - c.t);
        if (a > area) {
            area = a;
            best = c;
        }
    }
    if (area == 0) {
        return 0;
    }
    *x = best.l + (best.r - best.l) / 2;
    *y = best.t + (best.b - best.t) / 2;
    return 1;
}

int pnwin_part_of_hit(int ht)
{
    switch (ht) {
    case 2:
        return PNWIN_PART_CAPTION;
    case 3:
        return PNWIN_PART_SYSMENU;
    case 8:
        return PNWIN_PART_MINIMIZE;
    case 9:
        return PNWIN_PART_MAXIMIZE;
    case 10:
        return PNWIN_PART_LEFT;
    case 11:
        return PNWIN_PART_RIGHT;
    case 12:
        return PNWIN_PART_TOP;
    case 13:
        return PNWIN_PART_TOPLEFT;
    case 14:
        return PNWIN_PART_TOPRIGHT;
    case 15:
        return PNWIN_PART_BOTTOM;
    case 16:
        return PNWIN_PART_BOTTOMLEFT;
    case 17:
        return PNWIN_PART_BOTTOMRIGHT;
    default:
        return -1;
    }
}

int pnwin_view_point(const PresentLayout *L, int32_t fx, int32_t fy, int32_t *vx, int32_t *vy)
{
    PresentRect f = mk(fx, fy, fx + 1, fy + 1);
    PresentRect c;
    int32_t x;
    int32_t y;
    int32_t lx;
    int32_t ly;
    present_host_rect(L, &f, &c);
    if (present_rect_empty(&c)) {
        return 0;
    }
    *vx = c.l + (c.r - c.l) / 2;
    *vy = c.t + (c.b - c.t) / 2;
    if (present_map_point(L, *vx, *vy, &lx, &ly) && lx == fx && ly == fy) {
        return 1;
    }
    for (y = c.t; y < c.b; y++) {
        for (x = c.l; x < c.r; x++) {
            if (present_map_point(L, x, y, &lx, &ly) && lx == fx && ly == fy) {
                *vx = x;
                *vy = y;
                return 1;
            }
        }
    }
    return 2;
}

int pnwin_covered(const PNWinEntry *e, PresentRect *out, int max)
{
    /* the body less each visible part, piece by piece (each subtraction leaves at most four pieces) */
    PresentRect cur[64];
    PresentRect nxt[64];
    int n = 0;
    int i;
    if (e->vis_all || present_rect_empty(&e->body)) {
        return 0;
    }
    cur[n++] = e->body;
    for (i = 0; i < e->nvis && n > 0; i++) {
        const PresentRect *v = &e->vis[i];
        int m = 0;
        int k;
        for (k = 0; k < n; k++) {
            PresentRect c = cur[k];
            if (!rect_meets(&c, v)) {
                if (m == 64) {
                    return -1;
                }
                nxt[m++] = c;
                continue;
            }
            if (m + 4 > 64) {
                return -1;
            }
            if (c.t < v->t) {                  /* above */
                nxt[m++] = mk(c.l, c.t, c.r, v->t);
                c.t = v->t;
            }
            if (c.b > v->b) {                  /* below */
                nxt[m++] = mk(c.l, v->b, c.r, c.b);
                c.b = v->b;
            }
            if (c.l < v->l) {                  /* left, in the band */
                nxt[m++] = mk(c.l, c.t, v->l, c.b);
            }
            if (c.r > v->r) {                  /* right, in the band */
                nxt[m++] = mk(v->r, c.t, c.r, c.b);
            }
        }
        memcpy(cur, nxt, (size_t)m * sizeof cur[0]);
        n = m;
    }
    if (n > max) {
        return -1;
    }
    memcpy(out, cur, (size_t)n * sizeof cur[0]);
    return n;
}

/* ---- OPT-DISPLAY-NATIVE-WINDOWS-08: the map window as the host's own ---- */
int pnwin_main(const PNWinSnap *s)
{
    int i;
    for (i = 0; i < s->n; i++) {
        const PNWinEntry *e = &s->e[i];
        if (e->kind == PNWIN_KIND_WINDOW && e->shown && !e->minimized && strcmp(e->cls, "CIV") == 0) {
            return i;
        }
    }
    return -1;
}

/* a band piece clipped to the image; kept when not empty */
static int band_put(PNWinBand *out, int n, PresentRect r, int vert, int32_t src, int32_t vw, int32_t vh)
{
    if (r.l < 0) {
        r.l = 0;
    }
    if (r.t < 0) {
        r.t = 0;
    }
    if (r.r > vw) {
        r.r = vw;
    }
    if (r.b > vh) {
        r.b = vh;
    }
    if (r.l >= r.r || r.t >= r.b) {
        return n;
    }
    out[n].r = r;
    out[n].vert = vert;
    out[n].src = src;
    return n + 1;
}

int pnwin_bands(const PresentRect *cover, const PresentRect *v, int32_t vw, int32_t vh, PNWinBand out[4])
{
    int n = 0;
    PresentRect c = *cover;
    if (present_rect_empty(v) || present_rect_empty(&c) || vw <= 0 || vh <= 0) {
        return 0;
    }
    /* the cover holds the body (the view rectangle is inside the window's cover by construction; clamped anyway) */
    if (c.l > v->l) {
        c.l = v->l;
    }
    if (c.t > v->t) {
        c.t = v->t;
    }
    if (c.r < v->r) {
        c.r = v->r;
    }
    if (c.b < v->b) {
        c.b = v->b;
    }
    {
        /* a row or column whose outside line is off the image falls back on the body's own edge line, which at the
         * corners crosses the Win16 frame's border: such a corner goes to the side piece whose outside line is on the
         * image (the top-left window's top-right corner: the picture to its right, not the border's light column) */
        int tf = c.t - 1 < 0;
        int bf = c.b >= vh;
        int lf = c.l - 1 < 0;
        int rf = c.r >= vw;
        n = band_put(out, n, mk(tf && !lf ? v->l : c.l, c.t, tf && !rf ? v->r : c.r, v->t), 1,
                     tf ? v->t : c.t - 1, vw, vh);                                                    /* top */
        n = band_put(out, n, mk(bf && !lf ? v->l : c.l, v->b, bf && !rf ? v->r : c.r, c.b), 1,
                     bf ? v->b - 1 : c.b, vw, vh);                                                    /* bottom */
        n = band_put(out, n, mk(c.l, tf && !lf ? c.t : v->t, v->l, bf && !lf ? c.b : v->b), 0,
                     lf ? v->l : c.l - 1, vw, vh);                                                    /* left */
        n = band_put(out, n, mk(v->r, tf && !rf ? c.t : v->t, c.r, bf && !rf ? c.b : v->b), 0,
                     rf ? v->r - 1 : c.r, vw, vh);                                                    /* right */
    }
    return n;
}

int pnwin_sb_part(int32_t at, int32_t len, int32_t arrow, int32_t thumb_t, int32_t thumb_b)
{
    if (at < 0 || at >= len || len <= 0) {
        return -1;
    }
    if (arrow > len / 2) {
        arrow = len / 2;                       /* a bar shorter than its arrows: they share it */
    }
    if (at < arrow) {
        return PNWIN_SB_LINEUP;
    }
    if (at >= len - arrow) {
        return PNWIN_SB_LINEDOWN;
    }
    if (thumb_b <= thumb_t) {
        return -1;                             /* no thumb: the track takes no click (the bar is disabled) */
    }
    if (at < thumb_t) {
        return PNWIN_SB_PAGEUP;
    }
    if (at >= thumb_b) {
        return PNWIN_SB_PAGEDOWN;
    }
    return PNWIN_SB_THUMBTRACK;
}

int32_t pnwin_sb_thumb_pos(int32_t top, int32_t len, int32_t arrow, int32_t thumb, int32_t min, int32_t max)
{
    int32_t room = len - 2 * arrow - thumb;   /* the thumb's travel */
    int64_t at = (int64_t)top - arrow;
    int64_t p;
    if (max <= min || room <= 0) {
        return min;
    }
    if (at < 0) {
        at = 0;
    }
    if (at > room) {
        at = room;
    }
    p = (int64_t)min + (at * ((int64_t)max - min) + room / 2) / room;
    return (int32_t)(p > max ? max : p);
}

/* ---- NW-09: magnetic edges ---- */
/* the distance between the ranges [a0, a1) and [b0, b1) (0 when they overlap) */
static int32_t range_gap(int32_t a0, int32_t a1, int32_t b0, int32_t b1)
{
    if (a1 <= b0) {
        return b0 - a1;
    }
    if (b1 <= a0) {
        return a0 - b1;
    }
    return 0;
}

/* one axis: the moving low edge lo / high edge hi (each when `mlo` / `mhi`), the other axis' range o0..o1, against the
 * targets' ranges along this axis (t0..t1) and the other (u0..u1). The best offset into *best (|best| <= thr), the edge
 * that meets (1 low, 2 high) as the result, 0 none */
static int snap_axis(int32_t lo, int32_t hi, int mlo, int mhi, int32_t o0, int32_t o1, const PNWinSnapTarget *t, int n,
                     int vert, int32_t thr, int32_t *best)
{
    int which = 0;
    int i;
    int32_t bd = thr + 1;
    for (i = 0; i < n; i++) {
        int32_t t0 = vert ? t[i].r.t : t[i].r.l;
        int32_t t1 = vert ? t[i].r.b : t[i].r.r;
        int32_t u0 = vert ? t[i].r.l : t[i].r.t;
        int32_t u1 = vert ? t[i].r.r : t[i].r.b;
        int32_t cand[4];
        int edge[4];
        int nc = 0;
        int k;
        if (t[i].r.l >= t[i].r.r || t[i].r.t >= t[i].r.b) {
            continue;
        }
        if (t[i].kind == PNWIN_SNAP_INSIDE) {
            if (mlo) {
                cand[nc] = t0 - lo;
                edge[nc++] = 1;
            }
            if (mhi) {
                cand[nc] = t1 - hi;
                edge[nc++] = 2;
            }
        } else {
            int32_t gap = range_gap(o0, o1, u0, u1);
            if (gap > thr) {
                continue;              /* not beside it along the other axis */
            }
            if (mlo) {
                cand[nc] = t1 - lo;    /* outside: my low edge on its high edge */
                edge[nc++] = 1;
            }
            if (mhi) {
                cand[nc] = t0 - hi;    /* outside: my high edge on its low edge */
                edge[nc++] = 2;
            }
            /* aligned: the same edges, when the two lie next to each other along the other axis (a column or a row) */
            if ((o0 - u1 <= thr && u1 - o0 <= thr) || (u0 - o1 <= thr && o1 - u0 <= thr)) {
                if (mlo) {
                    cand[nc] = t0 - lo;
                    edge[nc++] = 1;
                }
                if (mhi) {
                    cand[nc] = t1 - hi;
                    edge[nc++] = 2;
                }
            }
        }
        for (k = 0; k < nc; k++) {
            int32_t a = cand[k] < 0 ? -cand[k] : cand[k];
            if (a <= thr && a < (bd < 0 ? -bd : bd)) {
                bd = cand[k];
                which = edge[k];
            }
        }
    }
    if (which != 0) {
        *best = bd;
    }
    return which;
}

int pnwin_snap(const PresentRect *m, int edges, const PNWinSnapTarget *t, int n, int32_t thr, int32_t *dx,
               int32_t *dy)
{
    int32_t bx = 0;
    int32_t by = 0;
    int wx;
    int wy;
    int out = 0;
    *dx = 0;
    *dy = 0;
    if (m == NULL || t == NULL || n <= 0 || thr < 0 || (edges & PNWIN_EDGE_ALL) == 0) {
        return 0;
    }
    wx = snap_axis(m->l, m->r, (edges & PNWIN_EDGE_L) != 0, (edges & PNWIN_EDGE_R) != 0, m->t, m->b, t, n, 0, thr, &bx);
    wy = snap_axis(m->t, m->b, (edges & PNWIN_EDGE_T) != 0, (edges & PNWIN_EDGE_B) != 0, m->l, m->r, t, n, 1, thr, &by);
    if (wx != 0) {
        *dx = bx;
        out |= wx == 1 ? PNWIN_EDGE_L : PNWIN_EDGE_R;
    }
    if (wy != 0) {
        *dy = by;
        out |= wy == 1 ? PNWIN_EDGE_T : PNWIN_EDGE_B;
    }
    return out;
}

int pnwin_part_edges(int part)
{
    switch (part) {
    case PNWIN_PART_CAPTION:
        return PNWIN_EDGE_ALL;
    case PNWIN_PART_LEFT:
        return PNWIN_EDGE_L;
    case PNWIN_PART_RIGHT:
        return PNWIN_EDGE_R;
    case PNWIN_PART_TOP:
        return PNWIN_EDGE_T;
    case PNWIN_PART_BOTTOM:
        return PNWIN_EDGE_B;
    case PNWIN_PART_TOPLEFT:
        return PNWIN_EDGE_T | PNWIN_EDGE_L;
    case PNWIN_PART_TOPRIGHT:
        return PNWIN_EDGE_T | PNWIN_EDGE_R;
    case PNWIN_PART_BOTTOMLEFT:
        return PNWIN_EDGE_B | PNWIN_EDGE_L;
    case PNWIN_PART_BOTTOMRIGHT:
        return PNWIN_EDGE_B | PNWIN_EDGE_R;
    default:
        return 0;
    }
}

int32_t pnwin_title_x(int32_t l, int32_t r, int32_t buttons, int32_t tw, int32_t margin, int32_t *w)
{
    int32_t lo = l + margin;
    int32_t hi = (buttons < r ? buttons : r) - margin;   /* the text ends before the buttons */
    int32_t x;
    if (hi - lo < 0) {
        *w = 0;
        return lo;
    }
    x = l + ((r - l) - tw) / 2;
    if (x + tw > hi) {
        x = hi - tw;
    }
    if (x < lo) {
        x = lo;
    }
    *w = tw < hi - x ? tw : hi - x;
    return x;
}

/* ---- NW-10 (docs/native-windows-record.md 16): the Amiga and Atari ST panels ---- */
int pnwin_panel_entry(int which, int look, const uint32_t *pens, PNWinEntry *out)
{
    static const uint32_t neutral[PNWIN_PENS] = {0xFFFFFFu, 0x555555u, 0x000000u, 0xAAAAAAu};
    const char *text = which == PNWIN_PANEL_MAP ? "World Map" : "Status";
    if (out == NULL || (which != PNWIN_PANEL_MAP && which != PNWIN_PANEL_STATUS)) {
        return -1;
    }
    memset(out, 0, sizeof *out);
    out->kind = PNWIN_KIND_PANEL;
    out->chrome = PNWIN_CHROME_CAPTION;
    out->shown = 1;
    out->enabled = 1;
    out->vis_all = 1;
    out->serial = (uint32_t)which;
    out->style = PNWIN_WS_POPUP | PNWIN_WS_CAPTION;   /* no system menu (no close), no sizing frame */
    out->body.l = 0;
    out->body.t = which == PNWIN_PANEL_MAP ? PNWIN_PAGE_TOP : 58;
    out->body.r = PNWIN_PAGE_LEFT;
    out->body.b = which == PNWIN_PANEL_MAP ? 58 : 200;
    out->wr = out->body;
    memcpy(out->text, text, strlen(text) + 1u);
    out->look = (uint8_t)look;
    memcpy(out->pens, pens != NULL ? pens : neutral, sizeof out->pens);
    return 0;
}

int pnwin_panels(PNWinSnap *s)
{
    int prof = present_profile_visible();
    int look = prof == PRESENT_PROFILE_ATARI_ST ? PNWIN_LOOK_GEM : PNWIN_LOOK_WORKBENCH;
    uint32_t pens[PNWIN_PENS];
    int have;
    if (s == NULL || !present_panels_active() ||
        (prof != PRESENT_PROFILE_AMIGA && prof != PRESENT_PROFILE_ATARI_ST)) {
        return -1;
    }
    have = prof == PRESENT_PROFILE_ATARI_ST ? patari_play_pens(pens) : pamiga_play_pens(pens);
    s->n = 2;
    s->overflow = 0;
    s->active = 0u;
    (void)pnwin_panel_entry(PNWIN_PANEL_MAP, look, have ? pens : NULL, &s->e[0]);
    (void)pnwin_panel_entry(PNWIN_PANEL_STATUS, look, have ? pens : NULL, &s->e[1]);
    return 0;
}

void pnwin_panel_view(const PresentLayout *L, const PresentRect *r, PresentRect *out)
{
    PresentLayout I = *L;              /* the image as the client: nothing clipped */
    I.cw = L->sw;
    I.ch = L->sh;
    I.ox = 0;
    I.oy = 0;
    present_host_rect_inner(&I, r, out);
    if (!present_rect_empty(out)) {
        out->l += L->ox;
        out->r += L->ox;
        out->t += L->oy;
        out->b += L->oy;
    }
}

int pnwin_panel_title(int look, const char *text, uint32_t ink, uint32_t paper, uint32_t *dst, int32_t w, int32_t h,
                      int32_t *tw)
{
    if (look == PNWIN_LOOK_GEM) {
        return patari_play_title(text, ink, paper, dst, w, h, tw);
    }
    if (look == PNWIN_LOOK_WORKBENCH) {
        return pamiga_play_title(text, ink, paper, dst, w, h, tw);
    }
    return 0;
}

/* ---- the snapshot ---- */
#if CIV_OBSERVER
static W16qRgn g_rgn;                   /* one window's visible region (large: kept here, not on the stack) */

static PresentRect prect(const W16Rect *r)
{
    PresentRect p;
    p.l = r->l;
    p.t = r->t;
    p.r = r->r;
    p.b = r->b;
    return p;
}

static void entry_text(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(src);
    if (n > cap - 1u) {
        n = cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* the body's visible parts: the window's visible region as if no menu popup were open (the popups are floats of
 * their own), clipped to the body */
static void entry_vis(PNWinEntry *e)
{
    int k;
    e->nvis = 0;
    e->vis_all = 1;
    if (w16q_wnd_vis_skip(e->h16, NULL, 0, &g_rgn) != 0) {
        e->vis_all = 0;                    /* not readable: nothing counts as visible */
        return;
    }
    for (k = 0; k < g_rgn.n; k++) {
        PresentRect r = prect(&g_rgn.r[k]);
        if (r.l < e->body.l) {
            r.l = e->body.l;
        }
        if (r.t < e->body.t) {
            r.t = e->body.t;
        }
        if (r.r > e->body.r) {
            r.r = e->body.r;
        }
        if (r.b > e->body.b) {
            r.b = e->body.b;
        }
        if (r.l >= r.r || r.t >= r.b) {
            continue;
        }
        if (e->nvis == PNWIN_VIS_MAX) {
            e->nvis = 0;                       /* more parts than kept: the body counts as all visible */
            e->vis_all = 1;
            return;
        }
        e->vis[e->nvis++] = r;
    }
    e->vis_all = 0;
    if (e->nvis == 1 && e->vis[0].l == e->body.l && e->vis[0].t == e->body.t && e->vis[0].r == e->body.r &&
        e->vis[0].b == e->body.b) {
        e->nvis = 0;                           /* the whole body */
        e->vis_all = 1;
    }
}

/* OPT-DISPLAY-NATIVE-WINDOWS-05: the frame parts and a visible point of each (the whole window's visible region, the
 * menu popups skipped as for the body) */
static PresentRect g_wvis[W16_RGN_MAX];

static void entry_parts(PNWinEntry *e, const W16qWnd *w)
{
    PresentRect parts[PNWIN_PARTS];
    PresentRect wr = prect(&w->wr);
    PresentRect inner = prect(&w->inner);
    PresentRect cap = prect(&w->cap);
    PresentRect sys = prect(&w->sys);
    PresentRect mn = prect(&w->min);
    PresentRect mx = prect(&w->max);
    int n = 0;
    int k;
    e->sizable = (uint8_t)((w->style & PNWIN_WS_THICKFRAME) != 0u && e->chrome != PNWIN_CHROME_DIALOG &&
                           (w->style & (PNWIN_WS_MINIMIZE | PNWIN_WS_MAXIMIZE)) == 0u);
    e->parts = 0u;
    if (w16q_wnd_vis_skip(e->h16, NULL, 0, &g_rgn) != 0) {
        return;
    }
    for (k = 0; k < g_rgn.n && k < W16_RGN_MAX; k++) {
        g_wvis[n++] = prect(&g_rgn.r[k]);
    }
    pnwin_parts(&wr, &inner, &cap, &sys, &mn, &mx, e->sizable, parts);
    for (k = 0; k < PNWIN_PARTS; k++) {
        int32_t x;
        int32_t y;
        if (pnwin_anchor(&parts[k], g_wvis, n, 0, &x, &y)) {
            e->parts |= (uint16_t)(1u << k);
            e->ax[k] = (int16_t)x;
            e->ay[k] = (int16_t)y;
        }
    }
}

int pnwin_read(PNWinSnap *s)
{
    uint16_t desk;
    uint16_t h;
    W16qMenu m;
    if (!w16q_obs_inside()) {
        return -1;
    }
    s->n = 0;
    s->overflow = 0;
    s->active = w16q_active();
    /* the floats first: w16's menu loop's open popups, above every window (level 1 the bar's popup) */
    if (w16q_menu_state(&m)) {
        int lv;
        for (lv = m.depth; lv >= 1; lv--) {
            PNWinEntry *e;
            W16Rect r;
            const uint8_t *px;
            if (lv >= W16Q_MENU_LEVELS) {
                continue;
            }
            if (s->n == PNWIN_MAX) {
                s->overflow = 1;
                break;
            }
            if (!w16q_menu_saved(lv, &r, &px)) {
                r = m.lv[lv].frame;             /* nothing saved: the popup's own rectangle */
            }
            if (r.l >= r.r || r.t >= r.b) {
                continue;
            }
            e = &s->e[s->n++];
            memset(e, 0, sizeof *e);
            e->kind = PNWIN_KIND_MENU;
            e->chrome = PNWIN_CHROME_NONE;
            e->shown = 1;
            e->enabled = 1;
            e->vis_all = 1;
            e->serial = ((uint32_t)m.lv[lv].hmenu << 8) | (uint32_t)lv;
            e->wr = prect(&r);
            e->body = e->wr;
        }
    }
    desk = w16q_desktop();
    for (h = w16q_wnd_first(desk); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        PNWinEntry *e;
        if (!w16q_wnd(h, &w)) {
            continue;
        }
        if (s->n == PNWIN_MAX) {
            s->overflow = 1;
            break;
        }
        e = &s->e[s->n++];
        memset(e, 0, sizeof *e);
        e->kind = PNWIN_KIND_WINDOW;
        e->h16 = h;
        e->serial = w.serial;
        e->owner = w.owner;
        e->style = w.style;
        e->exstyle = w.exstyle;
        e->chrome = (uint8_t)pnwin_chrome(w.style, w.exstyle);
        e->minimized = (uint8_t)((w.style & PNWIN_WS_MINIMIZE) != 0u);
        e->shown = (uint8_t)(w.shown && !e->minimized);
        e->enabled = w.enabled;
        e->active = (uint8_t)(h == s->active);
        e->has_menu = (uint8_t)(w.menu != 0u);
        e->wr = prect(&w.wr);
        e->body = prect(&w.body);
        entry_text(e->cls, sizeof e->cls, w.cls);
        entry_text(e->text, sizeof e->text, w.text);
        if (e->shown) {
            entry_vis(e);
            entry_parts(e, &w);
        } else {
            e->vis_all = 1;
        }
    }
    return 0;
}
#else
int pnwin_read(PNWinSnap *s)
{
    (void)s;
    return -1;
}
#endif
