/*
 * pbs_view.c - the Windows view of the Birth synchronisation BS (pbs_view.h; extension BS3, docs/verify/
 * BRIEF-bs.md 3.2 items 4 and 5, 3.6, 4).  Portable C.
 *
 * P0: the probes and the tick only read the core (w16q_*); everything written is this file's, the
 * replica's or the view frame's memory; no w16 API, no emulated memory, no random number, no input.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bs/pbs_core.h"
#include "bs/pbs_view.h"
#include "observe.h"
#include "w16_obs.h"                       /* CIV_OBSERVER (vm.h) */
#include "dosx/pdosx_bsync.h"            /* MODERN-52: the DOS Birth of the instance shown */

/* ---- the warp table (3.6 "The Windows side") ------------------------------------------------------- */
static int fade_of(const PbsItem *it, PbsWarpFade *f)
{
    int32_t len = it->end - it->start;
    if (it->p1 <= 0 || len <= 0 || len / it->p1 <= 0 || (len / it->p1) * it->p1 > len) {
        return -1;                        /* never reaches its full level, or no ticks per step */
    }
    f->start = it->start;
    f->end = it->end;
    f->steps = it->p1;
    f->tps = len / it->p1;
    return 0;
}

int pbs_warp_table(const PbsItem *items, int n, PbsWarp *w, const char **why)
{
    int i, k, nsw = 0, nout = 0, ntext = 0;
    int32_t last = 0;
    memset(w, 0, sizeof *w);
    if (items == NULL || n <= 0) {
        *why = "no script";
        return -1;
    }
    for (i = 0; i < n; i++) {
        const PbsItem *it = &items[i];
        switch (it->type) {
        case 2:
        case 5:
        case 6:
            break;
        case 9:
            if (nsw >= PBS_PICS || (nsw > 0 && it->start <= w->sw[nsw])) {
                *why = "the SwapAndShow items are not eight in frame order";
                return -1;
            }
            w->sw[++nsw] = it->start;
            break;
        case 3:
        case 4:
            break;
        case 7:
            if (it->p1 != PBS_STR_LIST || ntext >= PBS_TEXTS || it->p2 != ntext + 1 ||
                (ntext > 0 && it->start <= w->te[ntext]) || it->end <= it->start) {
                *why = "the texts are not STR# 139 #1..#44 in frame order";
                return -1;
            }
            ntext++;
            w->ts[ntext] = it->start;
            w->te[ntext] = it->end;
            break;
        default:
            *why = "an item type the Birth script does not have";
            return -1;
        }
        if (it->end > last) {
            last = it->end;
        }
    }
    if (nsw != PBS_PICS || ntext != PBS_TEXTS) {
        *why = "not eight SwapAndShow items and 44 texts";
        return -1;
    }
    for (i = 0; i < n; i++) {             /* the fades: a FadeIn at each swap, the FadeOuts in start order */
        const PbsItem *it = &items[i];
        PbsWarpFade f;
        if (it->type != 3 && it->type != 4) {
            continue;
        }
        if (fade_of(it, &f) != 0) {
            *why = "a fade that does not reach its full level";
            return -1;
        }
        if (it->type == 3) {
            for (k = 1; k <= PBS_PICS && w->sw[k] != it->start; k++) {
            }
            if (k > PBS_PICS || w->in[k].steps != 0) {
                *why = "a FadeIn that does not start at a SwapAndShow";
                return -1;
            }
            w->in[k] = f;
        } else {
            if (nout >= PBS_PICS || (nout > 0 && it->start <= w->out[nout].start)) {
                *why = "the FadeOut items are not eight in frame order";
                return -1;
            }
            w->out[++nout] = f;
        }
    }
    if (nout != PBS_PICS) {
        *why = "not eight FadeOut items";
        return -1;
    }
    for (k = 1; k <= PBS_PICS; k++) {
        if (w->in[k].steps == 0) {
            *why = "a SwapAndShow without its FadeIn";
            return -1;
        }
        /* FO[k] after SW[k] and before SW[k + 1]; the final one after SW[8] */
        if (w->out[k].start <= w->sw[k] || (k < PBS_PICS && w->out[k].end > w->sw[k + 1])) {
            *why = "a FadeOut outside its scene";
            return -1;
        }
    }
    w->end = last + 1;
    *why = "";
    return 0;
}

static int32_t ramp(const PbsWarpFade *f, uint32_t n, uint32_t len)
{
    uint32_t step;
    if (len == 0u || n >= len) {
        step = (uint32_t)f->steps;
    } else {
        step = (uint32_t)f->steps * n / len;
    }
    return f->start + f->tps * (int32_t)step;
}

int32_t pbs_warp_frame(const PbsWarp *w, const PdosBsync *s, int32_t cur)
{
    int32_t f = cur;
    uint32_t n = s->frame >= s->start ? s->frame - s->start : 0u;
    int k = s->k;
    switch (s->phase) {
    case PDOS_BS_PRE:
        f = w->sw[1];
        break;
    case PDOS_BS_FADE_IN:
        if (k >= 1 && k <= PBS_PICS) {
            f = ramp(&w->in[k], n, s->len);
        }
        break;
    case PDOS_BS_PIC:
        if (k >= 1 && k <= PBS_PICS) {
            f = w->in[k].end - 1;
        }
        break;
    case PDOS_BS_TEXT:
        if (k >= 1 && k <= PBS_TEXTS) {
            f = w->ts[k];
        }
        break;
    case PDOS_BS_CLEAR:
        if (k >= 1 && k <= PBS_TEXTS) {
            f = w->te[k];
        }
        break;
    case PDOS_BS_FADE_OUT:
        if (k >= 2 && k <= PBS_PICS) {
            f = ramp(&w->out[k - 1], n, s->len);
        }
        break;
    case PDOS_BS_BUILDING:
        f = w->te[PBS_TEXTS];
        break;
    case PDOS_BS_POST_FADE:
        f = ramp(&w->out[PBS_PICS], n, s->len);
        break;
    case PDOS_BS_SETUP:
        f = w->end;
        break;
    default:
        break;                            /* NONE, ABANDONED: hold */
    }
    return f > cur ? f : cur;
}

/* ---- the view ------------------------------------------------------------------------------------------ */
static int g_enabled;

#if CIV_OBSERVER

#define RA_SKIP 0x11E0094Eu                /* SetGameCursor@11E0:0949: the core's Birth skip (C.8.1) */
#define RA_BIRTH_END 0x11E001E8u           /* DestroySequencePlayer@11E0:01E3: the core's Birth end */

enum { V_OFF = 0, V_START, V_ON, V_HOLD, V_DONE };

typedef struct View {
    int state;
    PbsCore core;
    PbsWarp warp;
    int32_t f;                             /* the frame the replica has run (S(f)) */
    PdosBsync last;                        /* the last mark logged */
    int32_t last_f;                        /* and its f */
    int logged;
    int shown, switched;
    PresentFrame frame;
    int frame_ready;
    int32_t composed_f;                    /* the replica's frame and the system palette of the last */
    uint8_t sys_seen[768];                 /* composition (the early-out, note 4) */
    uint8_t *idx;                          /* the composed indices (the screen's size) */
    size_t idx_cap;
    uint8_t pal[768];                      /* the composed palette of the last composition */
    uint32_t client_ver;
    int32_t cx, cy;
    W16qRgn rgn;
    PresentRect core_dmg;
    uint32_t starts, shows, advances, fails, offs;
    char why[160];
} View;

static View g_v;
static void (*g_log)(void *ctx, const char *line);
static void *g_log_ctx;

static void vlog(const char *text)
{
    if (g_log != NULL) {
        g_log(g_log_ctx, text);
    }
}

static void set_shown(int on)
{
    if (g_v.shown != on) {
        g_v.shown = on;
        g_v.switched = 1;
    }
}

/* the replica and the frame freed; the view not shown (the Windows profile is the virtual screen again) */
static void stop(void)
{
    pbs_core_free(&g_v.core);
    g_v.state = V_OFF;
    set_shown(0);
}

static void fail(const char *what, const char *why)
{
    char t[300];
    (void)snprintf(t, sizeof t, "bs %s virtual_us %llu: %s", what, (unsigned long long)w16q_now_us(), why);
    vlog(t);
    (void)snprintf(g_v.why, sizeof g_v.why, "%s", why);
    stop();
}

static void put_list(char *t, size_t cap, const char *name, const int32_t *v, int n)
{
    size_t k = strlen(t);
    int i;
    k += (size_t)snprintf(t + k, cap - k, " %s", name);
    for (i = 1; i <= n && k < cap; i++) {
        k += (size_t)snprintf(t + k, cap - k, "%s%ld", i == 1 ? " " : ",", (long)v[i]);
    }
}

/* the core's Birth start: the replica and the table, or off for this Birth */
static void view_start(const ObsProbe *p)
{
    static PbsItem items[PBS_ITEMS_MAX];
    static char t[1400];
    int32_t frame = (int32_t)w16q_arg32(p, 2);
    int32_t fo[PBS_PICS + 1];
    const char *why = "";
    int i, n;
    stop();
    if (!g_enabled) {
        return;
    }
    g_v.starts++;
    if (pbs_assets_status() != PBS_OK) {
        g_v.offs++;
        fail("off", "the Windows Birth's store is not open (bs_assets)");
        return;
    }
    if (pbs_core_start(&g_v.core, w16q_argptr(p, 0), frame, &why) != 0) {
        g_v.offs++;
        fail("off", why);
        return;
    }
    n = pbs_movie_item_count(g_v.core.mv);
    for (i = 0; i < n && i < PBS_ITEMS_MAX; i++) {
        items[i] = *pbs_movie_item(g_v.core.mv, i);
    }
    if (pbs_warp_table(items, n, &g_v.warp, &why) != 0) {
        g_v.offs++;
        fail("off", why);                  /* bs_script */
        return;
    }
    g_v.state = V_START;
    g_v.f = frame - 1;
    g_v.logged = 0;
    g_v.frame_ready = 0;
    memset(&g_v.core_dmg, 0, sizeof g_v.core_dmg);
    for (i = 1; i <= PBS_PICS; i++) {
        fo[i] = g_v.warp.out[i].start;
    }
    (void)snprintf(t, sizeof t, "bs start virtual_us %llu frame %ld items %d end %ld", (unsigned long long)w16q_now_us(),
                   (long)frame, n, (long)g_v.warp.end);
    put_list(t, sizeof t, "sw", g_v.warp.sw, PBS_PICS);
    put_list(t, sizeof t, "fo", fo, PBS_PICS);
    put_list(t, sizeof t, "ts", g_v.warp.ts, PBS_TEXTS);
    put_list(t, sizeof t, "te", g_v.warp.te, PBS_TEXTS);
    vlog(t);
}

void pbs_view_on_probe(const ObsProbe *p)
{
    char t[160];
    if (p->phase != OBS_ENTER) {
        return;
    }
    if (p->id == OBS_P_SeekSequence && p->ra == PBS_RA_BIRTH_SEEK) {
        view_start(p);
        return;
    }
    if (g_v.state != V_START && g_v.state != V_ON && g_v.state != V_HOLD) {
        return;
    }
    if (p->id == OBS_P_SetGameCursor && p->ra == RA_SKIP && g_v.state != V_HOLD) {
        g_v.state = g_v.state == V_START ? V_OFF : V_HOLD;     /* D8: the frame held */
        (void)snprintf(t, sizeof t, "bs hold virtual_us %llu f %ld (the core's skip)",
                       (unsigned long long)p->t_us, (long)g_v.f);
        vlog(t);
        if (g_v.state == V_OFF) {
            stop();
        }
    } else if (p->id == OBS_P_DestroySequencePlayer && p->ra == RA_BIRTH_END) {
        (void)snprintf(t, sizeof t, "bs end virtual_us %llu f %ld (the core's Birth end)",
                       (unsigned long long)p->t_us, (long)g_v.f);
        vlog(t);
        if (g_v.state == V_START) {
            stop();
        } else {
            g_v.state = V_DONE;            /* the virtual screen again at the next tick */
        }
    }
}

void pbs_view_core_damage(PresentRect r)
{
    if (g_v.state != V_OFF) {
        present_rect_union(&g_v.core_dmg, &r);
    }
}

static int rgn_equal(const W16qRgn *a, const W16qRgn *b)
{
    return a->n == b->n && memcmp(a->r, b->r, sizeof a->r[0] * (size_t)(a->n > 0 ? a->n : 0)) == 0;
}

/* the frame from the live screen, the replica's client and the composed palette */
static int compose(void)
{
    static W16qRgn rgn;
    uint8_t pal[768];
    int32_t sw = 0, sh = 0, cw = 0, ch = 0, cx = 0, cy = 0, x, y, i;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    const uint8_t *sys = w16q_system_rgb();
    const uint8_t *msys = pbs_movie_sys(g_v.core.mv);
    const uint8_t *cl = pbs_movie_client(g_v.core.mv, &cw, &ch);
    uint32_t ver = pbs_movie_client_version(g_v.core.mv);
    int whole = 0, g, gmax;
    PresentRect d;
    if (scr == NULL || sys == NULL || msys == NULL || cl == NULL || sw < 1 || sh < 1) {
        return -1;
    }
    /* note 4 (BRIEF-bs.md Rulings 19:20): present_tick_at runs at every sync, many times per frame; nothing
     * to do when no input of the composition changed since the last one: no core present (its damage: the
     * screen, and with it any change of the movie window's place or cover), the same replica frame (its
     * client and palette), the same system palette and screen size */
    if (g_v.frame_ready && g_v.frame.w == sw && g_v.frame.h == sh && present_rect_empty(&g_v.core_dmg) &&
        ver == g_v.client_ver && g_v.f == g_v.composed_f && memcmp(sys, g_v.sys_seen, sizeof g_v.sys_seen) == 0) {
        return 0;
    }
    if (pbs_core_client_vis(&g_v.core, &cx, &cy, &rgn) != 0) {
        rgn.n = 0;                         /* the window is gone: the screen as it is */
    }
    memcpy(pal, sys, sizeof pal);
    gmax = g_v.f >= g_v.warp.ts[1] ? 226 : 224;   /* the text colours once the first text ran */
    for (g = 0; g < gmax; g++) {
        int s = (g_v.core.god_realized && g < (int)g_v.core.god_n) ? g_v.core.god_map[g] : g + 10;
        memcpy(pal + 3 * s, msys + 3 * s, 3u);
    }
    if (!g_v.frame_ready || g_v.frame.w != sw || g_v.frame.h != sh) {
        if (g_v.frame_ready) {
            present_frame_free(&g_v.frame);
            g_v.frame_ready = 0;
        }
        if (g_v.idx_cap < (size_t)sw * (size_t)sh) {
            uint8_t *b = (uint8_t *)realloc(g_v.idx, (size_t)sw * (size_t)sh);
            if (b == NULL) {
                return -1;
            }
            g_v.idx = b;
            g_v.idx_cap = (size_t)sw * (size_t)sh;
        }
        present_frame_init(&g_v.frame, sw, sh);
        g_v.frame_ready = 1;
        whole = 1;
    }
    if (whole || memcmp(pal, g_v.pal, sizeof pal) != 0 || cx != g_v.cx || cy != g_v.cy || !rgn_equal(&rgn, &g_v.rgn)) {
        whole = 1;
    }
    if (whole) {
        d.l = 0;
        d.t = 0;
        d.r = sw;
        d.b = sh;
    } else {
        d = g_v.core_dmg;
        if (ver != g_v.client_ver) {
            PresentRect c;
            c.l = cx;
            c.t = cy;
            c.r = cx + cw;
            c.b = cy + ch;
            present_rect_union(&d, &c);
        }
        present_rect_clip(&d, sw, sh);
    }
    memset(&g_v.core_dmg, 0, sizeof g_v.core_dmg);
    memcpy(g_v.sys_seen, sys, sizeof g_v.sys_seen);
    g_v.composed_f = g_v.f;
    memcpy(g_v.pal, pal, sizeof pal);
    g_v.client_ver = ver;
    g_v.cx = cx;
    g_v.cy = cy;
    g_v.rgn = rgn;
    if (present_rect_empty(&d)) {
        return 0;
    }
    for (y = d.t; y < d.b; y++) {
        memcpy(g_v.idx + (size_t)y * (size_t)sw + (size_t)d.l, scr + (size_t)y * (size_t)sw + (size_t)d.l,
               (size_t)(d.r - d.l));
    }
    for (i = 0; i < rgn.n; i++) {           /* the movie window's visible client: the replica's */
        PresentRect r;
        r.l = rgn.r[i].l > d.l ? rgn.r[i].l : d.l;
        r.t = rgn.r[i].t > d.t ? rgn.r[i].t : d.t;
        r.r = rgn.r[i].r < d.r ? rgn.r[i].r : d.r;
        r.b = rgn.r[i].b < d.b ? rgn.r[i].b : d.b;
        if (r.l < cx) {
            r.l = cx;
        }
        if (r.t < cy) {
            r.t = cy;
        }
        if (r.r > cx + cw) {
            r.r = cx + cw;
        }
        if (r.b > cy + ch) {
            r.b = cy + ch;
        }
        for (y = r.t; y < r.b; y++) {
            for (x = r.l; x < r.r; x++) {
                g_v.idx[(size_t)y * (size_t)sw + (size_t)x] = cl[(size_t)(y - cy) * (size_t)cw + (size_t)(x - cx)];
            }
        }
    }
    present_frame_from_indexed(&g_v.frame, g_v.idx, sw, g_v.pal, d);
    return 0;
}

static void log_mark(const PdosBsync *s)
{
    char t[300];
    uint32_t n = s->frame >= s->start ? s->frame - s->start : 0u;
    if (g_v.logged && s->phase == g_v.last.phase && s->k == g_v.last.k && s->start == g_v.last.start &&
        g_v.f == g_v.last_f) {
        return;
    }
    (void)snprintf(t, sizeof t, "bs f virtual_us %llu dos_frame %lu phase %s k %d n %lu len %lu f %ld pic %d text %d",
                   (unsigned long long)w16q_now_us(), (unsigned long)s->frame, pdos_bsync_name(s->phase), s->k,
                   (unsigned long)n, (unsigned long)s->len, (long)g_v.f, pbs_movie_front_pic(g_v.core.mv),
                   pbs_movie_text_shown(g_v.core.mv));
    vlog(t);
    g_v.last = *s;
    g_v.last_f = g_v.f;
    g_v.logged = 1;
}

void pbs_view_advance(uint64_t now_us)
{
    char t[200];
    if (g_v.state == V_OFF) {
        return;
    }
    if (g_v.state == V_DONE) {
        (void)snprintf(t, sizeof t, "bs native virtual_us %llu", (unsigned long long)now_us);
        vlog(t);
        stop();
        return;
    }
    if (g_v.state != V_HOLD) {
        PdosBsync s;
        int32_t f;
        if (pdos_bsync(&s) == PDOS_BS_NONE && g_v.state == V_START) {
            return;                        /* DOS Birth has not started (it starts at the same probe) */
        }
        f = pbs_warp_frame(&g_v.warp, &s, g_v.f);
        if (f > g_v.f) {
            if (pbs_movie_run_to(g_v.core.mv, pbs_pos_frame(f + 1)) < 0) {
                g_v.fails++;
                fail("failed", pbs_movie_message(g_v.core.mv));
                return;
            }
            g_v.f = f;
        }
        log_mark(&s);
    }
    g_v.advances++;
    if (compose() != 0) {
        g_v.fails++;
        fail("failed", "the screen or the replica cannot be read");
        return;
    }
    if (g_v.state == V_START) {
        g_v.state = V_ON;
        g_v.shows++;
        set_shown(1);
        (void)snprintf(t, sizeof t, "bs show virtual_us %llu f %ld", (unsigned long long)now_us, (long)g_v.f);
        vlog(t);
    }
}

int pbs_view_take_switch(void)
{
    int s = g_v.switched;
    g_v.switched = 0;
    return s;
}

int pbs_view_shown(void)
{
    return g_v.shown;
}

int pbs_view_active(void)
{
    return g_v.state == V_START || g_v.state == V_ON || g_v.state == V_HOLD;
}

const PresentFrame *pbs_view_frame(PresentRect *damage)
{
    if (!g_v.shown || !g_v.frame_ready) {
        memset(damage, 0, sizeof *damage);
        return NULL;
    }
    *damage = g_v.frame.damage;
    memset(&g_v.frame.damage, 0, sizeof g_v.frame.damage);
    return &g_v.frame;
}

const PresentFrame *pbs_view_peek(void)
{
    return g_v.shown && g_v.frame_ready ? &g_v.frame : NULL;
}

void pbs_view_reset(void)
{
    pbs_core_free(&g_v.core);
    if (g_v.frame_ready) {
        present_frame_free(&g_v.frame);
    }
    free(g_v.idx);
    memset(&g_v, 0, sizeof g_v);
}

void pbs_view_set_log(void (*fn)(void *ctx, const char *line), void *ctx)
{
    g_log = fn;
    g_log_ctx = ctx;
}

const char *pbs_view_diag(void)
{
    static char t[300];
    static const char *const names[] = {"off", "start", "on", "hold", "done"};
    (void)snprintf(t, sizeof t, "bs enabled %d starts %u offs %u shows %u advances %u fails %u state %s f %ld%s%s",
                   g_enabled, (unsigned)g_v.starts, (unsigned)g_v.offs, (unsigned)g_v.shows, (unsigned)g_v.advances,
                   (unsigned)g_v.fails, names[g_v.state], (long)g_v.f, g_v.why[0] != '\0' ? " last_reason " : "",
                   g_v.why);
    return t;
}

#else /* CIV_OBSERVER 0: no observer, no view */

void pbs_view_on_probe(const struct ObsProbe *p)
{
    (void)p;
}

void pbs_view_core_damage(PresentRect r)
{
    (void)r;
}

void pbs_view_advance(uint64_t now_us)
{
    (void)now_us;
}

int pbs_view_take_switch(void)
{
    return 0;
}

int pbs_view_shown(void)
{
    return 0;
}

int pbs_view_active(void)
{
    return 0;
}

const PresentFrame *pbs_view_frame(PresentRect *damage)
{
    memset(damage, 0, sizeof *damage);
    return NULL;
}

const PresentFrame *pbs_view_peek(void)
{
    return NULL;
}

void pbs_view_reset(void)
{
}

const char *pbs_view_diag(void)
{
    return "bs enabled 0 (not in this build)";
}

void pbs_view_set_log(void (*fn)(void *ctx, const char *line), void *ctx)
{
    (void)fn;
    (void)ctx;
}
#endif /* CIV_OBSERVER */

void pbs_view_set_enabled(int on)
{
    g_enabled = on != 0;
}

int pbs_view_enabled(void)
{
    return g_enabled;
}
