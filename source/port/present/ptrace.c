/*
 * ptrace.c - MODERN-25 (docs/modern-rendering-audit-20261105.md 2, A1 and A3): the present trace (ptrace.h).
 * Portable C (stdio).  Per frame pixel of the core's screen: the generation of its last index change (dg), of the
 * back buffer's content (cg) and of the window's (fg), and whether the back buffer or the window holds the classic
 * picture where Modern has not composed over it (cls, fcls).  A client rectangle stands for the frame pixels whose
 * scaled image it touches (the layout's nearest mapping, rounded outwards).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "ptrace.h"

int ptrace_on;

static FILE *g_f;
static uint64_t g_t0;
static int32_t g_w, g_h;                 /* the frame the arrays are for */
static uint8_t *g_prev;                  /* the screen's indices at the last core frame */
static uint32_t *g_dg, *g_cg, *g_fg;
static uint8_t *g_cls, *g_fcls;
static int g_seen;                       /* g_prev holds a frame */
static uint32_t g_lines;

static double secs(void)
{
    uint64_t t = host_now_us();
    return (double)(t > g_t0 ? t - g_t0 : 0u) / 1e6;
}

static void arrays_free(void)
{
    free(g_prev);
    free(g_dg);
    free(g_cg);
    free(g_fg);
    free(g_cls);
    free(g_fcls);
    g_prev = NULL;
    g_dg = g_cg = g_fg = NULL;
    g_cls = g_fcls = NULL;
    g_w = 0;
    g_h = 0;
    g_seen = 0;
}

/* the arrays for a w x h frame (new ones, all zero, when the size changes); 0 when they are there */
static int arrays_for(int32_t w, int32_t h)
{
    size_t n;
    if (w == g_w && h == g_h && g_dg != NULL) {
        return 0;
    }
    arrays_free();
    if (w < 1 || h < 1) {
        return -1;
    }
    n = (size_t)w * (size_t)h;
    g_prev = (uint8_t *)calloc(n, 1u);
    g_dg = (uint32_t *)calloc(n, sizeof(uint32_t));
    g_cg = (uint32_t *)calloc(n, sizeof(uint32_t));
    g_fg = (uint32_t *)calloc(n, sizeof(uint32_t));
    g_cls = (uint8_t *)calloc(n, 1u);
    g_fcls = (uint8_t *)calloc(n, 1u);
    if (g_prev == NULL || g_dg == NULL || g_cg == NULL || g_fg == NULL || g_cls == NULL || g_fcls == NULL) {
        arrays_free();
        return -1;
    }
    g_w = w;
    g_h = h;
    if (g_f != NULL) {
        fprintf(g_f, "E %.6f frame %d %d 0 0\n", secs(), (int)w, (int)h);
    }
    return 0;
}

int ptrace_open(FILE *f)
{
    if (f == NULL) {
        return -1;
    }
    g_f = f;
    g_t0 = host_now_us();
    ptrace_on = 1;
    fprintf(g_f, "# civ64 present trace (MODERN-25 A1); t = 0 at host %llu us\n", (unsigned long long)g_t0);
    fprintf(g_f, "# S t src c=l,t,r,b L=ox,oy,sw,sh,cwxch mod gen cls stale mixed maxfg | F t gen l,t,r,b changed "
                 "| E t text a b c d\n");
    return 0;
}

void ptrace_close(void)
{
    if (g_f != NULL) {
        fclose(g_f);
        g_f = NULL;
    }
    ptrace_on = 0;
    arrays_free();
}

void ptrace_core(uint32_t gen, const uint8_t *screen, int32_t w, int32_t h, const PresentRect *dmg)
{
    PresentRect r;
    int32_t x;
    int32_t y;
    uint32_t chg = 0u;
    if (!ptrace_on || screen == NULL || dmg == NULL || arrays_for(w, h) != 0) {
        return;
    }
    r = *dmg;
    if (!g_seen) {
        r.l = 0;
        r.t = 0;
        r.r = w;
        r.b = h;
    }
    r.l = r.l < 0 ? 0 : r.l;
    r.t = r.t < 0 ? 0 : r.t;
    r.r = r.r > w ? w : r.r;
    r.b = r.b > h ? h : r.b;
    for (y = r.t; y < r.b; y++) {
        const uint8_t *s = screen + (size_t)y * (size_t)w;
        uint8_t *p = g_prev + (size_t)y * (size_t)w;
        uint32_t *d = g_dg + (size_t)y * (size_t)w;
        for (x = r.l; x < r.r; x++) {
            if (!g_seen || s[x] != p[x]) {
                p[x] = s[x];
                d[x] = gen;
                chg++;
            }
        }
    }
    g_seen = 1;
    if (r.l < r.r && r.t < r.b) {
        fprintf(g_f, "F %.6f %u %d,%d,%d,%d %u\n", secs(), (unsigned)gen, (int)r.l, (int)r.t, (int)r.r, (int)r.b,
                (unsigned)chg);
    }
}

/* the frame pixels client rectangle c stands for (rounded outwards); 0 when none */
static int frame_of(const PresentLayout *L, const PresentRect *c, PresentRect *fr)
{
    int64_t l;
    int64_t t;
    int64_t r;
    int64_t b;
    if (L == NULL || c == NULL || L->sw < 1 || L->sh < 1 || g_w < 1) {
        return 0;
    }
    l = ((int64_t)(c->l - L->ox) * L->w) / L->sw;
    t = ((int64_t)(c->t - L->oy) * L->h) / L->sh;
    r = ((int64_t)(c->r - L->ox) * L->w + L->sw - 1) / L->sw;
    b = ((int64_t)(c->b - L->oy) * L->h + L->sh - 1) / L->sh;
    fr->l = (int32_t)(l < 0 ? 0 : l);
    fr->t = (int32_t)(t < 0 ? 0 : t);
    fr->r = (int32_t)(r > g_w ? g_w : r);
    fr->b = (int32_t)(b > g_h ? g_h : b);
    return fr->l < fr->r && fr->t < fr->b;
}

void ptrace_scaled(const PresentLayout *L, const PresentRect *fr, uint32_t gen, int modern)
{
    PresentRect r;
    int32_t y;
    (void)gen;
    if (!ptrace_on || g_dg == NULL || L == NULL) {
        return;
    }
    if (fr == NULL) {
        r.l = 0;
        r.t = 0;
        r.r = g_w;
        r.b = g_h;
    } else {
        r = *fr;
        r.l = r.l < 0 ? 0 : r.l;
        r.t = r.t < 0 ? 0 : r.t;
        r.r = r.r > g_w ? g_w : r.r;
        r.b = r.b > g_h ? g_h : r.b;
    }
    for (y = r.t; y < r.b; y++) {
        int32_t x;
        size_t o = (size_t)y * (size_t)g_w;
        for (x = r.l; x < r.r; x++) {
            g_cg[o + (size_t)x] = g_dg[o + (size_t)x];   /* the content of the pixel's last change */
            g_cls[o + (size_t)x] = (uint8_t)(modern != 0);
        }
    }
}

void ptrace_composed(const PresentLayout *L, const PresentRect *c, uint32_t gen)
{
    PresentRect r;
    int32_t y;
    (void)gen;
    if (!ptrace_on || g_dg == NULL || !frame_of(L, c, &r)) {
        return;
    }
    for (y = r.t; y < r.b; y++) {
        int32_t x;
        size_t o = (size_t)y * (size_t)g_w;
        for (x = r.l; x < r.r; x++) {
            g_cg[o + (size_t)x] = g_dg[o + (size_t)x];
            g_cls[o + (size_t)x] = 0u;
        }
    }
}

static const char *src_name(int src)
{
    switch (src) {
    case PTR_SRC_CORE:
        return "core";
    case PTR_SRC_VIEW:
        return "view";
    case PTR_SRC_PASS:
        return "pass";
    case PTR_SRC_PART:
        return "part";
    case PTR_SRC_RESP:
        return "resp";
    case PTR_SRC_TICK:
        return "tick";
    case PTR_SRC_PAINT:
        return "paint";
    default:
        return "?";
    }
}

void ptrace_front(const PresentLayout *L, const PresentRect *c)
{
    PresentRect r;
    int32_t y;
    if (!ptrace_on || c == NULL || g_dg == NULL || !frame_of(L, c, &r)) {
        return;
    }
    for (y = r.t; y < r.b; y++) {
        size_t o = (size_t)y * (size_t)g_w + (size_t)r.l;
        size_t k = (size_t)(r.r - r.l);
        memcpy(g_fg + o, g_cg + o, k * sizeof(uint32_t));
        memcpy(g_fcls + o, g_cls + o, k);
    }
}

void ptrace_show(const PresentLayout *L, const PresentRect *c, int src, int modern, uint32_t gen)
{
    size_t i;
    size_t n;
    uint32_t cls = 0u;
    uint32_t stale = 0u;
    uint32_t mixed = 0u;
    uint32_t maxfg = 0u;
    int32_t sl = 0, st = 0, sr = 0, sb = 0;     /* the stale pixels' bounds (frame pixels) */
    if (!ptrace_on || c == NULL || L == NULL) {
        return;
    }
    n = g_dg != NULL ? (size_t)g_w * (size_t)g_h : 0u;
    for (i = 0u; i < n; i++) {
        maxfg = g_fg[i] > maxfg ? g_fg[i] : maxfg;
    }
    for (i = 0u; i < n; i++) {
        cls += g_fcls[i] != 0u && modern;
        if (g_fg[i] < g_dg[i]) {
            int32_t x = (int32_t)(i % (size_t)g_w);
            int32_t y = (int32_t)(i / (size_t)g_w);
            if (stale == 0u) {
                sl = x;
                st = y;
                sr = x + 1;
                sb = y + 1;
            } else {
                sl = x < sl ? x : sl;
                sr = x + 1 > sr ? x + 1 : sr;
                sb = y + 1;
            }
            stale++;
            mixed += g_dg[i] <= maxfg;
        }
    }
    fprintf(g_f, "S %.6f %s c=%d,%d,%d,%d L=%d,%d,%d,%d,%dx%d mod=%d gen=%u cls=%u stale=%u mixed=%u maxfg=%u"
            " sb=%d,%d,%d,%d\n",
            secs(), src_name(src), (int)c->l, (int)c->t, (int)c->r, (int)c->b, (int)L->ox, (int)L->oy, (int)L->sw,
            (int)L->sh, (int)L->cw, (int)L->ch, modern != 0, (unsigned)gen, (unsigned)cls, (unsigned)stale,
            (unsigned)mixed, (unsigned)maxfg, (int)sl, (int)st, (int)sr, (int)sb);
    g_lines++;
    fflush(g_f);                             /* (the process may be ended without its exit) */
}

void ptrace_note(const char *text, int32_t a, int32_t b, int32_t c, int32_t d)
{
    if (!ptrace_on || text == NULL) {
        return;
    }
    fprintf(g_f, "E %.6f %s %d %d %d %d\n", secs(), text, (int)a, (int)b, (int)c, (int)d);
}
