/*
 * pmst_assets.c - the Modern startup screens' art, prepared from the pack (MODERN-16; pmst_int.h).
 *
 * The pack's `startup` section (docs/modern-pack-format.md) holds the accepted Civ1RE Modern layers and the Georgia
 * atlases; nothing is read from Civ1RE's folders.  Each is prepared as Civ1RE's civ_modern_presentation_load does
 * before its owner is admitted: the ordinary layers fitted into 1280 x 800 (uniform contain, pixel-centre bilinear,
 * the title premultiplied first), the whole Intro panorama fitted into 2560 x 1024 and cut to its central 800 rows
 * (rows 48..751 the art, the first 128 columns blended to black by one smoothstep weight per column, the right half
 * the arrived panorama), the portrait panel's 256 x 128 stone sampled from the difficulty reference, the selection
 * panels' stone (the menu stone mixed with STONE), the 4 x 4 dissolve's order (the maximal 16-bit LFSR 0xB400), the
 * motion masks and the fonts each text fits.  A little each call (pmst_art_step, one per presentation tick), so a
 * live window keeps answering while the art is made.  Portable C.
 *
 * MODERN-44 (audit F9, docs/modern-performance-audit-20261108.md): the art was made one whole picture a tick on the
 * core's thread, each picture decoded there at first use when the prewarm had not reached it (the Intro 1.5 s after
 * the first black frame, ticks up to 159 ms).  Now in four phases on the pool (pmst_art_step):
 *   0  the atlases and the required pictures decoded (their bytes read on the core's thread first, the pack's reader
 *      being one; png_decode_rgba, the pixels pmod_img_get gave), a fit's source premultiplied or made opaque;
 *   1  the fonts loaded, the fits and the Intro's strip in row bands, the optional pictures decoded;
 *   2  the motion masks (a scene each), the panel, the dissolve's order, the selection rows, the Hall of Fame's fit;
 *   3  on the core's thread: the fonts each text fits, the menu's base, the Birth's captions, the optional roles.
 * Each output pixel is made by the same expression as before, only the rows are split among the calls.  A phase's
 * tasks run on the pool's threads alone (host_par_start) while the core's thread goes on with its ticks, each tick
 * asking whether they ended (a call another start's host_par_stop left out runs then on the caller's thread).
 * Without that start (one thread: headless, macOS, CIV64_THREADS=1) host_par_run rounds take the phase's next tasks
 * up to about ROUND_UNITS of work a thread (one picture's decode at least), so that a tick stays short.  Failures are
 * reported in the old step order with the old sentences and the pack's notes (pmod_file_fail).  The decoded originals
 * never enter the pack's cache (the prewarm leaves startup/ to these phases: pmod_pack.c pw_jobs) and are freed once
 * their fits are made.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bs/pbs_assets.h"
#include "host.h"
#include "modern/pmst_assets.h"
#include "modern/pmst_int.h"
#include "pmod_int.h"
#include "pmod_pack.h"
#include "png.h"

PmstArt pmst_art;

#define STRIP_W (2 * PMST_W)
#define INTRO_TOP 48
#define INTRO_BOTTOM 752
#define FEATHER 128u

static const char *const k_role[PMST_IMGS] = {
    "birth-01", "birth-02", "birth-03", "birth-04", "birth-05", "birth-06", "birth-07", "birth-08",
    "menu-background", "title", "briefing-frame", "difficulty", "portraits", "intro-panorama",
    "slots-art", "custom-art", "fame"};                 /* MODERN-17: optional */

/* the five setup headings (civ_modern_presentation.c phase_title) and the credits (pmst_draw.c) */
extern const char *const pmst_heading[5];
extern const char *const pmst_credit[PMST_CREDIT_COUNT];

uint32_t pmst_mix(uint32_t a, uint32_t b, unsigned n)
{
    unsigned m = 255u - n;
    return ((((a >> 16) & 255u) * m + ((b >> 16) & 255u) * n) / 255u << 16) |
           ((((a >> 8) & 255u) * m + ((b >> 8) & 255u) * n) / 255u << 8) | (((a & 255u) * m + (b & 255u) * n) / 255u);
}

static uint32_t mix_alpha(uint32_t a, uint32_t b, unsigned n)
{
    return pmst_mix(a, b, n) | (((a >> 24) * (255u - n) + (b >> 24) * n) / 255u << 24);
}

uint32_t pmst_sample(const PmstRaster *r, double x, double y)
{
    uint32_t x0, y0, x1, y1;
    unsigned fx, fy;
    const uint32_t *p = r->px;
    if (x < 0.0) x = 0.0;
    if (y < 0.0) y = 0.0;
    if (x > r->w - 1.0) x = r->w - 1.0;
    if (y > r->h - 1.0) y = r->h - 1.0;
    x0 = (uint32_t)x;
    y0 = (uint32_t)y;
    x1 = x0 + 1u < (uint32_t)r->w ? x0 + 1u : x0;
    y1 = y0 + 1u < (uint32_t)r->h ? y0 + 1u : y0;
    fx = (unsigned)((x - x0) * 255.0);
    fy = (unsigned)((y - y0) * 255.0);
    return mix_alpha(mix_alpha(p[(size_t)y0 * r->w + x0], p[(size_t)y0 * r->w + x1], fx),
                     mix_alpha(p[(size_t)y1 * r->w + x0], p[(size_t)y1 * r->w + x1], fx), fy);
}

static void raster_free(PmstRaster *r)
{
    if (r->px != NULL) {
        host_free(r->px);
    }
    memset(r, 0, sizeof *r);
}

static void buf_free(uint32_t **p)
{
    if (*p != NULL) {
        host_free(*p);
        *p = NULL;
    }
}

/* ---- MODERN-44: the preparation's sources, tasks and rounds ------------------------------------------------------ */
#define ROUND_UNITS 1000u               /* a round's work a thread, in fitted 1280-pixel rows (about 37 ms) */
#define SRC_ROLE(role) (PMST_FONTS + (role))
#define NSRC (PMST_FONTS + PMST_IMGS)   /* the sources: the four atlases, then the roles' pictures */
enum { T_DECODE, T_FIT, T_STRIP, T_MOTION, T_PANEL, T_SELECTION, T_ORDER };
enum { S_NONE = 0, S_READ, S_DECODED, S_UNREAD = -1, S_UNDECODED = -2 };
typedef struct Task {
    int kind, a;                        /* T_*; the source, role or scene */
    int32_t y0, y1;                     /* a band's rows */
    uint32_t cost;                      /* in fitted rows */
    int done;                           /* its call returned (read once the pool's calls have: host_par_busy 0) */
} Task;
typedef struct Src {
    int32_t fi;                         /* the pack's file, -1 none (an optional role the pack has not) */
    uint8_t *data;                      /* its bytes until decoded */
    size_t len;
    PngImage im;                        /* decoded (moved to pmst_art when kept as decoded) */
    int conv;                           /* a fit's source: 1 premultiplied (the title), 0 made opaque; -1 as decoded */
    int state;                          /* S_* */
    char err[200];
} Src;
typedef struct Fit {
    double scale, w, h, ox, oy;
    int alpha;
} Fit;
static struct {
    Src s[NSRC];
    int32_t cells_fi[PMST_FONTS];
    uint8_t *cells[PMST_FONTS];
    size_t ncells[PMST_FONTS];
    int cells_state[PMST_FONTS];
    char cells_err[PMST_FONTS][200];
    Fit fit[PMST_IMGS];
    double sscale, sox, soy;            /* the strip's fit */
    int motion[9];                      /* pmst_motion_prepare's results: births 0..7, the Intro 8 */
    Task *t;
    int nt, cap, next;                  /* the phase's tasks; the next one a round takes */
    int flight;                         /* the tasks next .. next + flight - 1 begun on the pool alone (par_start) */
    int *redo;                          /* the flight's tasks host_par_stop left out, run on the caller's thread */
} g_p;
static int g_bands;                     /* pmst_assets_test_bands */

void pmst_assets_test_bands(int n)
{
    g_bands = n > PMST_H ? PMST_H : (n < 0 ? 0 : n);
}

static void prep_free(void)
{
    int i;
    if (g_p.flight != 0) {
        host_par_wait();                /* the pool's calls write into the art: they end first */
    }
    for (i = 0; i < NSRC; i++) {
        if (g_p.s[i].data != NULL) {
            host_free(g_p.s[i].data);
        }
        png_free(&g_p.s[i].im);
    }
    for (i = 0; i < PMST_FONTS; i++) {
        if (g_p.cells[i] != NULL) {
            host_free(g_p.cells[i]);
        }
    }
    if (g_p.t != NULL) {
        host_free(g_p.t);
    }
    if (g_p.redo != NULL) {
        host_free(g_p.redo);
    }
    memset(&g_p, 0, sizeof g_p);
}

void pmst_art_free(void)
{
    int i;
    if (g_p.flight != 0) {
        host_par_wait();                /* MODERN-44: the pool's calls end before their outputs are freed */
        g_p.flight = 0;
    }
    for (i = 0; i < PMST_IMGS; i++) {
        raster_free(&pmst_art.img[i]);
    }
    raster_free(&pmst_art.panel);
    buf_free(&pmst_art.strip);
    buf_free(&pmst_art.arrived);
    buf_free(&pmst_art.selection);
    buf_free(&pmst_art.menu_base);
    buf_free(&pmst_art.clear_order);
    for (i = 0; i < 8; i++) {
        pmst_motion_free(&pmst_art.motion[i]);
    }
    pmst_motion_free(&pmst_art.intro_motion);
    for (i = 0; i < PMST_FONTS; i++) {
        pmst_font_free(&pmst_art.font[i]);
    }
    memset(&pmst_art, 0, sizeof pmst_art);
    prep_free();                        /* MODERN-44 */
}

int pmst_art_available(void)
{
    int i;
    int32_t cells;
    if (!pmod_pack_loaded()) {
        return 0;
    }
    for (i = 0; i < PMST_IMG_REQUIRED; i++) {
        if (pmod_startup_image(k_role[i]) < 0) {
            return 0;
        }
    }
    for (i = 0; i < PMST_FONTS; i++) {
        if (pmod_startup_font(pmst_font_px[i], &cells) < 0) {
            return 0;
        }
    }
    return 1;
}

static void task(int kind, int a, int32_t y0, int32_t y1, uint32_t cost)
{
    Task *t;
    if (g_p.nt == g_p.cap) {
        int cap = g_p.cap != 0 ? 2 * g_p.cap : 256;
        Task *m = (Task *)host_alloc((size_t)cap * sizeof(Task));
        if (g_p.t != NULL) {
            memcpy(m, g_p.t, (size_t)g_p.nt * sizeof(Task));
            host_free(g_p.t);
        }
        g_p.t = m;
        g_p.cap = cap;
    }
    t = &g_p.t[g_p.nt++];
    t->kind = kind;
    t->a = a;
    t->y0 = y0;
    t->y1 = y1;
    t->cost = cost != 0u ? cost : 1u;
    t->done = 0;
}

/* the row bands of a picture (pmst_assets_test_bands) */
static int bands(int twice)
{
    int n = g_bands > 0 ? g_bands : (twice ? 2 : 1) * host_par_threads();
    return n < 1 ? 1 : (n > PMST_H ? PMST_H : n);
}

/* nb bands of PMST_H rows, each costing its rows times num / den */
static void band_tasks(int kind, int a, int nb, uint32_t num, uint32_t den)
{
    int b;
    for (b = 0; b < nb; b++) {
        int32_t y0 = (int32_t)((int64_t)PMST_H * b / nb);
        int32_t y1 = (int32_t)((int64_t)PMST_H * (b + 1) / nb);
        if (y1 > y0) {
            task(kind, a, y0, y1, (uint32_t)(y1 - y0) * num / den);
        }
    }
}

/* a source's bytes, read on the core's thread (quietly: its failure is noted in the old order, src_fail) */
static void src_read(int k, int32_t fi, int conv)
{
    Src *s = &g_p.s[k];
    s->fi = fi;
    s->conv = conv;
    s->state = S_NONE;
    if (fi >= 0) {
        s->err[0] = '\0';
        s->state = pmod_file_read(fi, &s->data, &s->len, s->err, sizeof s->err) == 0 ? S_READ : S_UNREAD;
    }
}

/* a decode's task, costed by the IHDR's pixels (a 1586 x 992 picture about 1600 fitted rows) */
static void decode_task(int k)
{
    const Src *s = &g_p.s[k];
    uint64_t px = 1u;
    if (s->state != S_READ) {
        return;
    }
    if (s->len >= 24u) {
        const uint8_t *d = s->data;
        px = (((uint64_t)d[16] << 24) | ((uint64_t)d[17] << 16) | ((uint64_t)d[18] << 8) | d[19]) *
             (((uint64_t)d[20] << 24) | ((uint64_t)d[21] << 16) | ((uint64_t)d[22] << 8) | d[23]) / 1000u;
    }
    task(T_DECODE, k, 0, 0, px > 1000000u ? 1000000u : (uint32_t)px);
}

/* the pool's calls (host.h: nothing of w16 or the host but host_alloc / host_free) */
static void run_decode(int k)
{
    Src *s = &g_p.s[k];
    if (png_decode_rgba(s->data, s->len, &s->im, s->err, sizeof s->err) != 0) {
        s->state = S_UNDECODED;
    } else {
        s->state = S_DECODED;
        if (s->conv >= 0) {
            /* a fit's source: premultiplied before the interpolation (the title), else opaque (fit, MODERN-16) */
            size_t i;
            int alpha = s->conv;
            for (i = 0; i < (size_t)s->im.w * (size_t)s->im.h; i++) {
                uint32_t c = s->im.px[i];
                unsigned a = c >> 24;
                s->im.px[i] = alpha ? (pmst_mix(0u, c, a) | (a << 24)) : (c | 0xFF000000u);
            }
        }
    }
    host_free(s->data);
    s->data = NULL;
}

/* Civ1RE fit: uniform contain into 1280 x 800, pixel-centre bilinear; outside the picture INK (transparent for the
 * title, premultiplied before the interpolation so that hidden colour makes no fringe).  Rows y0 .. y1 - 1 */
static void run_fit(int role, int32_t y0, int32_t y1)
{
    const Fit *f = &g_p.fit[role];
    const Src *s = &g_p.s[SRC_ROLE(role)];
    PmstRaster src, *r = &pmst_art.img[role];
    double scale = f->scale, w = f->w, h = f->h, ox = f->ox, oy = f->oy;
    int alpha = f->alpha;
    int32_t x, y;
    src.w = s->im.w;
    src.h = s->im.h;
    src.px = s->im.px;
    for (y = y0; y < y1; y++) {
        for (x = 0; x < PMST_W; x++) {
            uint32_t p = (x + 0.5 < ox || x + 0.5 >= ox + w || y + 0.5 < oy || y + 0.5 >= oy + h) ?
                             (alpha ? 0u : PMST_INK) :
                             pmst_sample(&src, (x + 0.5 - ox) / scale - 0.5, (y + 0.5 - oy) / scale - 0.5);
            r->px[(size_t)y * PMST_W + x] = alpha ? p : (p & 0xFFFFFFu);
        }
    }
}

/* the Intro's world (prepare_intro_strip): one source-stitched panorama, no tiles.  Rows y0 .. y1 - 1 */
static void run_strip(int32_t y0, int32_t y1)
{
    const Src *s = &g_p.s[SRC_ROLE(PMST_IMG_PANORAMA)];
    PmstRaster src, *r = &src;
    double scale = g_p.sscale, ox = g_p.sox, oy = g_p.soy;
    int32_t x, y;
    src.w = s->im.w;
    src.h = s->im.h;
    src.px = s->im.px;
    for (y = y0; y < y1; y++) {
        for (x = 0; x < STRIP_W; x++) {
            uint32_t p = y >= INTRO_TOP && y < INTRO_BOTTOM ?
                             pmst_sample(r, (x + 0.5 - ox) / scale - 0.5, (y + 112.5 - oy) / scale - 0.5) & 0xFFFFFFu :
                             0u;
            if ((unsigned)x < FEATHER) {
                /* the first columns into the black outside, one smoothstep weight per column */
                unsigned n = (unsigned)x, denom = FEATHER * FEATHER * FEATHER;
                unsigned weight = (n * n * (3u * FEATHER - 2u * n) * 255u + denom / 2u) / denom;
                p = pmst_mix(0u, p, weight);
            }
            pmst_art.strip[(size_t)y * STRIP_W + x] = p;
            if (x >= PMST_W) {
                pmst_art.arrived[(size_t)y * PMST_W + (x - PMST_W)] = p;
            }
        }
    }
}

static void run_panel(void)
{
    const PmstRaster *d = &pmst_art.img[PMST_IMG_DIFFICULTY];
    size_t k;
    /* only blank stone of the difficulty reference, no interface or torch (Civ1RE: "inspected blank stone") */
    for (k = 0; k < 256u * 128u; k++) {
        pmst_art.panel.px[k] = pmst_sample(d, 1200.0 + (double)(k % 256u) * 220.0 / 256.0,
                                           600.0 + (double)(k / 256u) * 150.0 / 128.0) & 0xFFFFFFu;
    }
}

/* the selection panels: one continuous prepared image at canvas coordinates (no repeated joins).  Rows y0 .. y1 - 1 */
static void run_selection(int32_t y0, int32_t y1)
{
    size_t k;
    for (k = (size_t)y0 * PMST_W; k < (size_t)y1 * PMST_W; k++) {
        pmst_art.selection[k] = pmst_mix(pmst_art.img[PMST_IMG_MENU].px[k], PMST_STONE, 96u);
    }
}

static void run_order(void)
{
    /* the dissolve: each state 1..64000 of the maximal 16-bit sequence once; the block is state - 1 */
    uint16_t lfsr = 1u;
    uint32_t rank = 0u;
    do {
        lfsr = (uint16_t)((lfsr >> 1) ^ ((lfsr & 1u) ? 0xB400u : 0u));
        if (lfsr <= 64000u) {
            pmst_art.clear_order[lfsr - 1u] = rank++;
        }
    } while (rank < 64000u);
}

static void run_motion(int i)
{
    if (i < 8) {
        g_p.motion[i] = pmst_motion_prepare(pmst_art.img[PMST_IMG_BIRTH + i].px, (unsigned)i, 0, &pmst_art.motion[i]);
    } else {
        g_p.motion[i] = pmst_motion_prepare(pmst_art.arrived, 0u, 1, &pmst_art.intro_motion);
    }
}

static void task_run(void *arg, int i)
{
    Task *t = (Task *)arg + i;
    switch (t->kind) {
    case T_DECODE:
        run_decode(t->a);
        break;
    case T_FIT:
        run_fit(t->a, t->y0, t->y1);
        break;
    case T_STRIP:
        run_strip(t->y0, t->y1);
        break;
    case T_MOTION:
        run_motion(t->a);
        break;
    case T_PANEL:
        run_panel();
        break;
    case T_SELECTION:
        run_selection(t->y0, t->y1);
        break;
    default:
        run_order();
        break;
    }
    t->done = 1;
}

/* a flight's call host_par_stop left out (pmod_comp.c's compose stop when it found its own start's calls done but
 * not yet joined), on the caller's thread with the pool */
static void redo_run(void *arg, int i)
{
    task_run(g_p.t, ((const int *)arg)[i]);
}

/* one round.  With the pool (host_par_start, Win32) every task of the phase on the pool's threads alone while the
 * core's thread goes on with its ticks (flight_busy at each).  Else (one thread; headless, macOS) host_par_run of the
 * phase's next tasks while their work stays within the threads' share (ROUND_UNITS a thread, or the round's largest
 * task a thread when that is more: a decode is not split), at least one, so that a tick stays short */
static void round_run(void)
{
    int th = host_par_threads();
    uint64_t sum = 0u, wide = ROUND_UNITS;
    int i = g_p.next;
    if (th > 1 && host_par_start(g_p.nt - g_p.next, task_run, g_p.t + g_p.next) == 0) {
        g_p.flight = g_p.nt - g_p.next;
        return;
    }
    if (th < 1) {
        th = 1;
    }
    while (i < g_p.nt) {
        uint64_t c = g_p.t[i].cost;
        uint64_t w = c > wide ? c : wide;
        if (i > g_p.next && sum + c > (uint64_t)th * w) {
            break;
        }
        sum += c;
        wide = w;
        i++;
    }
    host_par_run(i - g_p.next, task_run, g_p.t + g_p.next);
    g_p.next = i;
    if (g_p.next >= g_p.nt) {
        g_p.next = g_p.nt = 0;          /* the phase's tasks done */
    }
}

/* the flight: 1 while the pool's calls run; else 0 with the flight ended (what its calls wrote visible after
 * host_par_busy; the calls host_par_stop left out run here) */
static int flight_busy(void)
{
    int k, m = 0;
    if (g_p.flight == 0) {
        return 0;
    }
    if (host_par_busy()) {
        return 1;
    }
    for (k = g_p.next; k < g_p.next + g_p.flight; k++) {
        if (!g_p.t[k].done) {
            if (g_p.redo == NULL) {
                g_p.redo = (int *)host_alloc((size_t)g_p.cap * sizeof(int));
            }
            g_p.redo[m++] = k;
        }
    }
    if (m > 0) {
        host_par_run(m, redo_run, g_p.redo);
        host_free(g_p.redo);
        g_p.redo = NULL;
    }
    g_p.next += g_p.flight;
    g_p.flight = 0;
    if (g_p.next >= g_p.nt) {
        g_p.next = g_p.nt = 0;
    }
    return 0;
}

/* a source that was not read or decoded: noted as pmod_img_get noted it (the file and its sentence) */
static void src_fail(const Src *s)
{
    if (s->fi >= 0 && s->state != S_DECODED) {
        pmod_file_fail(s->fi, s->err);
    }
}

/* the old load()'s check of a required picture */
static int img_check(int role)
{
    const Src *s = &g_p.s[SRC_ROLE(role)];
    if (s->state != S_DECODED || s->im.w < 1 || s->im.h < 1) {
        src_fail(s);
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the %s image cannot be read", k_role[role]);
        return -1;
    }
    return 0;
}

/* a picture kept as decoded (difficulty, portraits, the optional slots and custom art) */
static void img_keep(int role)
{
    Src *s = &g_p.s[SRC_ROLE(role)];
    pmst_art.img[role].w = s->im.w;
    pmst_art.img[role].h = s->im.h;
    pmst_art.img[role].px = s->im.px;
    memset(&s->im, 0, sizeof s->im);
}

static void fit_begin(int role, int alpha)
{
    Fit *f = &g_p.fit[role];
    const Src *s = &g_p.s[SRC_ROLE(role)];
    PmstRaster *r = &pmst_art.img[role];
    int32_t sw = s->im.w, sh = s->im.h;
    /* the old fit()'s expressions, once for its bands */
    f->alpha = alpha;
    f->scale = (double)PMST_W / sw < (double)PMST_H / sh ? (double)PMST_W / sw : (double)PMST_H / sh;
    f->w = sw * f->scale;
    f->h = sh * f->scale;
    f->ox = (PMST_W - f->w) / 2.0;
    f->oy = (PMST_H - f->h) / 2.0;
    r->w = PMST_W;
    r->h = PMST_H;
    r->px = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    band_tasks(T_FIT, role, bands(0), 1u, 1u);
}

static int font_load(int i)
{
    Src *s = &g_p.s[i];
    int ok;
    if (s->state != S_DECODED || g_p.cells_state[i] != S_READ) {
        if (s->state != S_DECODED) {
            src_fail(s);
        } else {
            pmod_file_fail(g_p.cells_fi[i], g_p.cells_err[i]);
        }
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the Georgia %d atlas cannot be read",
                       (int)pmst_font_px[i]);
        return -1;
    }
    ok = pmst_font_load(&pmst_art.font[i], s->im.px, s->im.w, s->im.h, g_p.cells[i], g_p.ncells[i]);
    host_free(g_p.cells[i]);
    g_p.cells[i] = NULL;
    png_free(&s->im);
    if (ok != 0) {
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the Georgia %d cells are not valid",
                       (int)pmst_font_px[i]);
    }
    return ok;
}

static int32_t width_of(int f, const char *s)
{
    uint32_t cp[128];
    size_t n = pmst_utf8(s, cp, 128);
    return pmst_text_width(&pmst_art.font[f], cp, n);
}

/* the fonts each text fits (credits_prepare, setup_headings_prepare) */
static int choose_fonts(void)
{
    int i;
    for (i = 0; i < PMST_CREDIT_COUNT; i++) {
        pmst_art.credit_font[i] = width_of(PMST_FONT_DISPLAY, pmst_credit[i]) <= 1040 &&
                                          pmst_art.font[PMST_FONT_DISPLAY].height <= 180 ?
                                      PMST_FONT_DISPLAY :
                                      PMST_FONT_HEADING;
    }
    pmst_art.heading_font = PMST_FONT_HEADING;
    for (i = 0; i < 5; i++) {
        if (width_of(PMST_FONT_HEADING, pmst_heading[i]) > PMST_SETUP_CONTENT_W ||
            pmst_art.font[PMST_FONT_HEADING].height > PMST_SETUP_HEADING_B - PMST_SETUP_HEADING_T) {
            pmst_art.heading_font = PMST_FONT_BODY;
        }
    }
    return 0;
}

/* the fitted roles (their sources made premultiplied or opaque as decoded) */
static int fitted(int role)
{
    return role <= PMST_IMG_BRIEFING || role == PMST_IMG_UI_FAME;
}

/* phase 0: the bytes of the atlases, their cells and every role's picture; the atlases and the required pictures
 * decoded (the optional ones in phase 1) */
static int phase_read(void)
{
    static const int order[PMST_IMG_REQUIRED] = {
        PMST_IMG_PANORAMA, PMST_IMG_TITLE, PMST_IMG_MENU, 0, 1, 2, 3, 4, 5, 6, 7,
        PMST_IMG_BRIEFING, PMST_IMG_DIFFICULTY, PMST_IMG_PORTRAITS};    /* the Intro's and the title's first */
    int i;
    if (!pmst_art_available()) {
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the pack has no complete startup section");
        return -1;
    }
    for (i = 0; i < PMST_FONTS; i++) {
        int32_t cells;
        src_read(i, pmod_startup_font(pmst_font_px[i], &cells), -1);
        g_p.cells_fi[i] = cells;
        g_p.cells_err[i][0] = '\0';
        g_p.cells_state[i] = pmod_file_read(cells, &g_p.cells[i], &g_p.ncells[i], g_p.cells_err[i],
                                            sizeof g_p.cells_err[i]) == 0 ? S_READ : S_UNREAD;
    }
    for (i = 0; i < PMST_IMGS; i++) {
        src_read(SRC_ROLE(i), pmod_startup_image(k_role[i]), fitted(i) ? i == PMST_IMG_TITLE : -1);
    }
    for (i = 0; i < PMST_FONTS; i++) {
        decode_task(i);                 /* the small atlases first: their threads go on to the last pictures */
    }
    for (i = 0; i < PMST_IMG_REQUIRED; i++) {
        decode_task(SRC_ROLE(order[i]));
    }
    return 0;
}

/* phase 1: the fonts and the required pictures checked in the old step order (fonts, menu, title, briefing, births,
 * difficulty, portraits, panorama); the fits and the strip in bands, the optional pictures decoded */
static int phase_fit(void)
{
    static const int fits[PMST_IMG_FITTED] = {PMST_IMG_TITLE, PMST_IMG_MENU, 0, 1, 2, 3, 4, 5, 6, 7, PMST_IMG_BRIEFING};
    const Src *pano = &g_p.s[SRC_ROLE(PMST_IMG_PANORAMA)];
    int i;
    for (i = 0; i < PMST_FONTS; i++) {
        if (font_load(i) != 0) {
            return -1;
        }
    }
    if (img_check(PMST_IMG_MENU) != 0 || img_check(PMST_IMG_TITLE) != 0 || img_check(PMST_IMG_BRIEFING) != 0) {
        return -1;
    }
    for (i = 0; i < 8; i++) {
        if (img_check(PMST_IMG_BIRTH + i) != 0) {
            return -1;
        }
    }
    if (img_check(PMST_IMG_DIFFICULTY) != 0 || img_check(PMST_IMG_PORTRAITS) != 0 ||
        img_check(PMST_IMG_PANORAMA) != 0) {
        return -1;
    }
    img_keep(PMST_IMG_DIFFICULTY);
    img_keep(PMST_IMG_PORTRAITS);
    for (i = PMST_IMG_UI_SLOTS; i < PMST_IMGS; i++) {
        decode_task(SRC_ROLE(i));       /* first: each a whole decode beside the bands */
    }
    g_p.sscale = 2560.0 / pano->im.w < 1024.0 / pano->im.h ? 2560.0 / pano->im.w : 1024.0 / pano->im.h;
    g_p.sox = (2560.0 - pano->im.w * g_p.sscale) / 2.0;
    g_p.soy = (1024.0 - pano->im.h * g_p.sscale) / 2.0;
    pmst_art.strip = (uint32_t *)host_alloc((size_t)STRIP_W * PMST_H * sizeof(uint32_t));
    pmst_art.arrived = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    band_tasks(T_STRIP, 0, bands(1), 2u, 1u);
    for (i = 0; i < PMST_IMG_FITTED; i++) {
        fit_begin(fits[i], fits[i] == PMST_IMG_TITLE);
    }
    return 0;
}

/* phase 2: the fits' sources freed; the motion masks, the panel, the dissolve's order, the selection rows and the Hall
 * of Fame's fit */
static int phase_motion(void)
{
    const Src *fame = &g_p.s[SRC_ROLE(PMST_IMG_UI_FAME)];
    int i;
    for (i = 0; i <= PMST_IMG_PANORAMA; i++) {
        png_free(&g_p.s[SRC_ROLE(i)].im);
    }
    for (i = 0; i < 9; i++) {
        task(T_MOTION, i, 0, 0, 800u);
    }
    pmst_art.panel.w = 256;
    pmst_art.panel.h = 128;
    pmst_art.panel.px = (uint32_t *)host_alloc(256u * 128u * sizeof(uint32_t));
    task(T_PANEL, 0, 0, 0, 40u);
    pmst_art.clear_order = (uint32_t *)host_alloc(64000u * sizeof(uint32_t));
    task(T_ORDER, 0, 0, 0, 40u);
    pmst_art.selection = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    band_tasks(T_SELECTION, 0, bands(0), 1u, 4u);
    if (fame->fi >= 0 && fame->state == S_DECODED && fame->im.w >= 1 && fame->im.h >= 1) {
        fit_begin(PMST_IMG_UI_FAME, 0);
    }
    return 0;
}

/* phase 3, on the core's thread: the motion masks checked (births, then the Intro's), the fonts each text fits, the
 * menu's base, the Birth's captions and the optional roles, as steps 21..34 were */
static int phase_end(void)
{
    int i;
    for (i = 0; i < 8; i++) {
        if (g_p.motion[i] != 0) {
            (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: birth-%02d has no motion material", i + 1);
            return -1;
        }
    }
    if (g_p.motion[8] != 0) {
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the panorama has no motion material");
        return -1;
    }
    if (choose_fonts() != 0) {
        return -1;
    }
    pmst_art.menu_base = (uint32_t *)host_alloc(PMST_PIXELS * sizeof(uint32_t));
    pmst_draw_menu_base(pmst_art.menu_base);
    /* the Birth's captions: STR# 139 of the CivData files (pbs_assets), as the core shows them */
    if (pbs_assets_status() != PBS_OK && pbs_assets_open() != PBS_OK) {
        pmod_pack_note("startup: the Birth's captions (CivData STR# 139) are not available; Birth shows none");
    }
    /* MODERN-17: the other branches' optional art; a missing or unreadable one leaves its page's fallback */
    for (i = PMST_IMG_UI_SLOTS; i < PMST_IMGS; i++) {
        const Src *s = &g_p.s[SRC_ROLE(i)];
        if (s->fi < 0) {
            continue;
        }
        if (s->state != S_DECODED || s->im.w < 1 || s->im.h < 1) {
            src_fail(s);
            (void)snprintf(pmst_art.why, sizeof pmst_art.why, "startup: the %s image cannot be read", k_role[i]);
            pmod_pack_note(pmst_art.why);
            raster_free(&pmst_art.img[i]);
            pmst_art.why[0] = '\0';
        } else if (i != PMST_IMG_UI_FAME) {
            img_keep(i);
        }
    }
    return 1;
}

static int prepare(int step)
{
    switch (step) {
    case 0:
        return phase_read();
    case 1:
        return phase_fit();
    case 2:
        return phase_motion();
    case 3:
        return phase_end();
    default:
        return 1;
    }
}

int pmst_art_step(void)
{
    int r;
    if (pmst_art.ready != 0) {
        return pmst_art.ready;
    }
    if (flight_busy()) {
        return 0;                       /* MODERN-44: the pool prepares; this tick goes on */
    }
    if (g_p.next < g_p.nt) {
        round_run();                    /* MODERN-44: the phase's next round */
        return 0;
    }
    r = prepare(pmst_art.step);
    if (r < 0) {
        char why[160];
        (void)snprintf(why, sizeof why, "%s", pmst_art.why);
        pmst_art_free();
        (void)snprintf(pmst_art.why, sizeof pmst_art.why, "%s", why);
        pmst_art.ready = -1;
        pmod_pack_note(pmst_art.why);
        return -1;
    }
    if (r > 0) {
        prep_free();
        pmst_art.ready = 1;
        return 1;
    }
    pmst_art.step++;
    if (g_p.next < g_p.nt) {
        round_run();                    /* MODERN-44: the new phase's first round in this tick */
    }
    return 0;
}
