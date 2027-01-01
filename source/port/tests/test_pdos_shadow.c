/*
 * test_pdos_shadow.c - the shadow-surface engine of extension D4a (present/dos/pdos_shadow.c; design
 * docs/verify/ext-d1-draft-B.md 7.1..7.6, 15.1; Choices B6..B9, B20, B24): lazy claims with the first
 * owner winning, bitmap create/delete, the logical resolution and its device mapping, brackets
 * (DROP and CONTEXT macros: recorded changed rectangle and text, pending targets, nesting with the
 * outermost owner, contexts), copies (SRCCOPY through the L(d) rule, overlap-safe, resolution
 * mismatch, other raster operations), window shadows and the N scene's page 0, rebinding, resizing,
 * hooks, registration checks, the 256-shadow and 32-bracket limits, and the unexplained ring.
 * Extension D4b2b2: the D4a second review's S6 (a DROP bracket bound late mutes the brackets inside it on
 * its surface), S7 (a bracket whose surface is freed or recycled is detached) and S9 (a re-registration
 * closes the open brackets, counted).
 * Extension D5a: the N-window binding (the D4a second review's S4 with O1 decided; pdos_shadow.h): two
 * 512 x 320 logical dialogs, a redraw of the lower one while the upper is the N window, the upper's
 * destruction; the attach without a redraw; a smaller client at its logical position and a larger one
 * clipped (n_clip).  The fourth query (wnd_place) is injected too.
 * Extension D7b: a negative claim declines the surface (no shadow from a later owner or the engine; its copies and
 * raw bits not followed; asked again at the next get).
 * OPT-GFX-PC98-05: an owner's logical shadow of unit 2 (twice the logical size, k 2; kept through a resize).
 *
 * The streams are synthetic ObsEvent / ObsProbe values (tests/pdos_obs.h) and the three queries on
 * the emulation are injected (PdosShadowQ): no emulation runs.  No DOS byte is held.
 * Usage: test_pdos_shadow <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_shadow.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define SRCCOPY 0x00CC0020u
#define SRCINVERT 0x00660046u
#define MAXOWN 4

/* ---- the injected queries ------------------------------------------------------------------------- */
typedef struct DcRow {
    uint16_t hdc;
    uint8_t kind;
    uint16_t key;
} DcRow;
static DcRow g_dc[8];
static int g_ndc;
typedef struct WinRow {
    uint16_t hwnd;
    int32_t w, h;
} WinRow;
static WinRow g_win[8];
static int g_nwin;
static const char g_text_hello[] = "HELLO";
static const char g_text_world[] = ", WORLD";

static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    int i;
    for (i = 0; i < g_ndc; i++) {
        if (g_dc[i].hdc == hdc) {
            *kind = g_dc[i].kind;
            *key = g_dc[i].key;
            return 1;
        }
    }
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    int i;
    for (i = 0; i < g_nwin; i++) {
        if (g_win[i].hwnd == hwnd) {
            *w = g_win[i].w;
            *h = g_win[i].h;
            return 1;
        }
    }
    return 0;
}

/* ---- extension D6a: GR_PortDataToBitmap's argument (a GrPort far pointer) and its graf's hdc and hBitmap ---- */
#define PDB_ARGS 0x30000010u            /* the probe's arg_base */
#define PDB_PORT 0x12D80100u            /* the GrPort */
static uint16_t g_pdb_hdc, g_pdb_old;

static uint32_t pdb_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t b[4];
    uint32_t len = 0u;
    if (vptr == PDB_ARGS) {
        b[0] = (uint8_t)(PDB_PORT & 0xFFu);
        b[1] = (uint8_t)((PDB_PORT >> 8) & 0xFFu);
        b[2] = (uint8_t)((PDB_PORT >> 16) & 0xFFu);
        b[3] = (uint8_t)((PDB_PORT >> 24) & 0xFFu);
        len = 4u;
    } else if (vptr == PDB_PORT + 0x18u || vptr == PDB_PORT + 0x1Au) {
        uint16_t v = vptr == PDB_PORT + 0x18u ? g_pdb_hdc : g_pdb_old;
        b[0] = (uint8_t)v;
        b[1] = (uint8_t)(v >> 8);
        len = 2u;
    }
    n = n > len ? len : n;
    memcpy(dst, b, n);
    return n;
}
/* ---- end of extension D6a ---- */

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    const char *src = NULL;
    uint32_t len = 0u;
    if ((vptr & 0xFFFF0000u) == (PDB_ARGS & 0xFFFF0000u) || (vptr & 0xFFFF0000u) == (PDB_PORT & 0xFFFF0000u)) {
        return pdb_read(vptr, dst, n);  /* extension D6a */
    }
    if (vptr == 0x1000u) {
        src = g_text_hello;
        len = 5u;
    } else if (vptr == 0x2000u) {
        src = g_text_world;
        len = 7u;
    }
    if (src == NULL) {
        return 0u;
    }
    if (n > len) {
        n = len;
    }
    memcpy(dst, src, n);
    return n;
}

/* ---- extension D5a (S4): the client's offset from the 512 x 320 rectangle centred on the desktop ---- */
static int g_place_known;
static int32_t g_place_dx, g_place_dy;

static int q_place(uint16_t hwnd, int32_t *dx, int32_t *dy)
{
    (void)hwnd;
    if (!g_place_known) {
        return 0;
    }
    *dx = g_place_dx;
    *dy = g_place_dy;
    return 1;
}
/* ---- end of extension D5a ---- */

static const PdosShadowQ g_queries = {q_dc, q_wnd, q_read, q_place};

static void set_window(uint16_t hwnd, int32_t w, int32_t h)
{
    int i;
    for (i = 0; i < g_nwin; i++) {
        if (g_win[i].hwnd == hwnd) {
            g_win[i].w = w;
            g_win[i].h = h;
            return;
        }
    }
    g_win[g_nwin].hwnd = hwnd;
    g_win[g_nwin].w = w;
    g_win[g_nwin].h = h;
    g_nwin++;
}

/* ---- events ----------------------------------------------------------------------------------------- */
static uint64_t g_t;

static void bitmap_create(uint16_t h, int w, int hh)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, ++g_t);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_CREATE;
    e.u.bmp.w = (int16_t)w;
    e.u.bmp.h = (int16_t)hh;
    pdos_shadow_on_event(&e);
}

static void bitmap_delete(uint16_t h)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, ++g_t);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_DELETE;
    pdos_shadow_on_event(&e);
}

static void bitmap_bits(uint16_t h, int l, int t, int r, int b)
{
    ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, ++g_t);
    e.u.bmp.hbmp = h;
    e.u.bmp.op = OBS_BMP_BITS;
    e.u.bmp.r.l = (int16_t)l;
    e.u.bmp.r.t = (int16_t)t;
    e.u.bmp.r.r = (int16_t)r;
    e.u.bmp.r.b = (int16_t)b;
    pdos_shadow_on_event(&e);
}

static void window_create(uint16_t hwnd, uint16_t tmpl, int32_t w, int32_t h)
{
    ObsEvent e = pdos_mkevent(OBS_WND_CREATE, hwnd, ++g_t);
    set_window(hwnd, w, h);
    pdos_shadow_on_event(&e);
    if (tmpl != 0u) {
        e = pdos_mkevent(OBS_DLG_CREATE, hwnd, ++g_t);
        e.u.create.tmpl = tmpl;
        pdos_shadow_on_event(&e);
    }
}

static void window_destroy(uint16_t hwnd)
{
    ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, hwnd, ++g_t);
    pdos_shadow_on_event(&e);
}

static void window_sized(uint16_t hwnd, int32_t w, int32_t h)
{
    ObsEvent e = pdos_mkevent(OBS_WND_RECT, hwnd, ++g_t);
    set_window(hwnd, w, h);
    e.u.rect.sized = 1u;
    pdos_shadow_on_event(&e);
}

static ObsDraw mkdraw(int op, int l, int t, int r, int b)
{
    ObsDraw d;
    memset(&d, 0, sizeof d);
    d.op = (uint16_t)op;
    d.rect.l = (int16_t)l;
    d.rect.t = (int16_t)t;
    d.rect.r = (int16_t)r;
    d.rect.b = (int16_t)b;
    d.changed = d.rect;
    return d;
}

static void draw_bmp(const ObsDraw *d)
{
    ObsEvent e = pdos_mkevent(OBS_DRAW, 0, ++g_t);
    e.u.draw = d;
    pdos_shadow_on_event(&e);
}

static void draw_win(uint16_t hwnd, const ObsDraw *d)
{
    ObsDraw dd = *d;
    ObsEvent e = pdos_mkevent(OBS_DRAW, hwnd, ++g_t);
    dd.screen = 1u;
    e.u.draw = &dd;
    pdos_shadow_on_event(&e);
}

static void blit_bmp(uint16_t dst, uint16_t src, int l, int t, int r, int b, int sx, int sy, uint32_t rop)
{
    ObsDraw d = mkdraw(OBS_OP_BITBLT, l, t, r, b);
    d.hbmp = dst;
    d.src_hbmp = src;
    d.sx = (int16_t)sx;
    d.sy = (int16_t)sy;
    d.rop = rop;
    draw_bmp(&d);
}

static void enter(uint16_t key, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(key, OBS_ENTER, ra, ++g_t);
    pdos_shadow_on_probe(&p);
}

static void leave(uint16_t key, uint32_t ra)
{
    ObsProbe p = pdos_mkprobe(key, OBS_EXIT, ra, ++g_t);
    pdos_shadow_on_probe(&p);
}

/* ---- a recording owner and macro -------------------------------------------------------------------- */
typedef struct Rec {
    int claims, draws, copies, resizes, frees, enters, leaves, targets;
    uint16_t claim_key;                 /* the bitmap handle this owner claims (0: none) */
    int claim_rs_mask;
    uint8_t claim_res;
    uint8_t claim_unit;                 /* OPT-GFX-PC98-05: PdosShadowRes.unit */
    int handle_draw, handle_copy;
    PdosShadow *last_dst;
    int last_rs;
    PdosBracket last_b;
    int last_dst_null;
    uint16_t tkey;                      /* the bracket's target bitmap, 0: none (pending) */
    int target_ok;
    uint16_t last_enter_id;
    int32_t resize_w, resize_h;
    int sctx_value;
    int nenter_null;
} Rec;

static int h_claim(uint8_t kind, uint16_t key, int32_t dw, int32_t dh, int rs, PdosShadowRes *res, void **sctx, void *ctx)
{
    Rec *r = ctx;
    r->claims++;
    if (kind == PDOS_SK_BITMAP && key == r->claim_key && ((r->claim_rs_mask >> rs) & 1) != 0) {
        res->res = r->claim_res;
        if (r->claim_res == PDOS_RES_MAP) {
            res->w = dw;
            res->h = dh;
        } else if (r->claim_res == PDOS_RES_HALF) {
            res->w = (dw + 1) / 2;
            res->h = (dh + 1) / 2;
        } else {
            res->w = pdos_shadow_logical_size(dw);
            res->h = pdos_shadow_logical_size(dh);
        }
        res->unit = r->claim_unit;
        *sctx = &r->sctx_value;
        return 1;
    }
    return 0;
}

static int h_draw(PdosShadow *s, const ObsDraw *d, void *ctx)
{
    Rec *r = ctx;
    (void)s;
    (void)d;
    r->draws++;
    return r->handle_draw;
}

static int h_copy(PdosShadow *dst, PdosShadow *src, const ObsDraw *d, void *ctx)
{
    Rec *r = ctx;
    (void)dst;
    (void)src;
    (void)d;
    r->copies++;
    return r->handle_copy;
}

static void h_resize(PdosShadow *s, int32_t dw, int32_t dh, void *ctx)
{
    Rec *r = ctx;
    (void)s;
    r->resizes++;
    r->resize_w = dw;
    r->resize_h = dh;
}

static void h_free(PdosShadow *s, void *ctx)
{
    Rec *r = ctx;
    (void)s;
    r->frees++;
}

static int m_target(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    Rec *r = ctx;
    (void)p;
    r->targets++;
    if (!r->target_ok) {
        return 0;
    }
    *kind = PDOS_SK_BITMAP;
    *key = r->tkey;
    return 1;
}

static void m_enter(const ObsProbe *p, PdosShadow *dst, int rs, void *ctx)
{
    Rec *r = ctx;
    r->enters++;
    r->last_dst = dst;
    r->last_rs = rs;
    r->last_enter_id = p->id;
    if (dst == NULL) {
        r->nenter_null++;
    }
}

static void m_leave(const ObsProbe *p, PdosShadow *dst, int rs, const PdosBracket *b, void *ctx)
{
    Rec *r = ctx;
    (void)p;
    r->leaves++;
    r->last_dst = dst;
    r->last_rs = rs;
    r->last_b = *b;
}

/* all the registrations of the test's owners removed, the engine reset */
static void reset_all(void)
{
    static const char *const names[MAXOWN] = {"B", "D", "X", "Y"};
    PdosShadowHooks none;
    int i;
    memset(&none, 0, sizeof none);
    for (i = 0; i < MAXOWN; i++) {
        (void)pdos_shadow_macros(names[i], NULL, 0);
        (void)pdos_shadow_hooks(names[i], &none, NULL);
    }
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_shadow_reset();
    pdos_shadow_set_query(&g_queries);
    g_ndc = 0;
    g_nwin = 0;
    g_place_known = 0;                  /* extension D5a */
}

static int rect_is(PresentRect r, int l, int t, int rr, int b)
{
    return r.l == l && r.t == t && r.r == rr && r.b == b;
}

static int count_nonzero_surf(const PdosSurf *f)
{
    int i;
    int n = 0;
    for (i = 0; i < f->stride * f->h; i++) {
        n += f->px[i] != 0u;
    }
    return n;
}

static void fill_pattern(PdosShadow *s)
{
    PdosSurf *f = pdos_shadow_surf(s);
    int x;
    int y;
    for (y = 0; y < f->h; y++) {
        for (x = 0; x < f->w; x++) {
            f->px[y * f->stride + x] = (uint8_t)(x + 3 * y + 1);
        }
    }
}

/* ---- the tests -------------------------------------------------------------------------------------- */
static void test_mapping(void)
{
    PresentRect r;
    CHECK(pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 0) == 0 && pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 1) == 1 &&
              pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 2) == 1 && pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 15) == 9 &&
              pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 16) == 10 && pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 639) == 399 &&
              pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, 479) == 299,
          "B9: L(d) = floor((10 d + 9) / 16)");
    CHECK(pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, -1) == -1 && pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, -16) == -10,
          "L(d) floors for negative d");
    CHECK(pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, 0) == 0 && pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, 2) == 3 &&
              pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, 10) == 16 && pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, 399) == 638,
          "the device start of a logical pixel: floor(16 p / 10)");
    {
        int p;
        int bad = 0;
        for (p = 0; p < 400; p++) {
            bad += pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, pdos_shadow_px_to_dev(PDOS_RES_LOGICAL, p)) != p;
        }
        CHECK(bad == 0, "L(px_to_dev(p)) = p: the exact-preimage case (8.3)");
    }
    r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, 0, 0, 640, 480);
    CHECK(rect_is(r, 0, 0, 400, 300), "the full device rectangle maps to the full shadow");
    r = pdos_shadow_map_rect(PDOS_RES_LOGICAL, 160, 160, 320, 320);
    CHECK(rect_is(r, 100, 100, 200, 200), "[L(l), L(r - 1) + 1)");
    r = pdos_shadow_map_rect(PDOS_RES_HALF, 3, 5, 11, 12);
    CHECK(rect_is(r, 1, 2, 6, 6), "HALF: floor(l / 2) .. ceil(r / 2)");
    r = pdos_shadow_map_rect(PDOS_RES_MAP, 3, 5, 11, 12);
    CHECK(rect_is(r, 3, 5, 11, 12), "MAP: the device pixels");
    CHECK(pdos_shadow_logical_size(640) == 400 && pdos_shadow_logical_size(480) == 300 && pdos_shadow_logical_size(1) == 1 &&
              pdos_shadow_logical_size(0) == 1 && pdos_shadow_logical_size(17) == 11 && pdos_shadow_logical_size(512) == 320,
          "the shadow size: ceil(dev * 10 / 16), at least 1");
    CHECK(pdos_shadow_dev_to_px(PDOS_RES_MAP, 77) == 77 && pdos_shadow_px_to_dev(PDOS_RES_HALF, 5) == 10 &&
              pdos_shadow_dev_to_px(PDOS_RES_HALF, 11) == 5,
          "MAP and HALF scales");
}

static void test_bitmaps(void)
{
    PdosShadow *s;
    PdosShadow *t;
    long live0;
    reset_all();
    live0 = hh_live_allocs;
    CHECK(pdos_shadow_count() == 0, "no shadow after reset");
    bitmap_create(50, 640, 480);
    CHECK(pdos_shadow_count() == 0 && pdos_shadow_find(PDOS_SK_BITMAP, 50, PDOS_RS_DOS) == NULL,
          "a bitmap's creation makes no shadow (lazy)");
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 0) == NULL, "not claimed, not a logical bitmap: none");
    s = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    CHECK(s != NULL && pdos_shadow_res(s) == PDOS_RES_LOGICAL && pdos_shadow_rule_set(s) == PDOS_RS_DOS &&
              pdos_shadow_surf(s)->w == 400 && pdos_shadow_surf(s)->h == 300 && pdos_shadow_count() == 1,
          "a logical bitmap: 640 x 480 device -> 400 x 300");
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 50, PDOS_RS_DOS) == s && pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 0) == s,
          "found again");
    {
        PdosPort p = pdos_shadow_port(s);
        CHECK(p.k == 1u && p.maxx == 399 && p.maxy == 299 && p.s == pdos_shadow_surf(s), "the shadow's port");
    }
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_WIN, 1) == NULL, "no Windows rule set without an owner");
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 51, PDOS_RS_DOS, 1) == NULL, "an unknown bitmap has no shadow");
    bitmap_create(51, 320, 200);
    t = pdos_shadow_get(PDOS_SK_BITMAP, 51, PDOS_RS_DOS, 1);
    CHECK(t != NULL && pdos_shadow_surf(t)->w == 200 && pdos_shadow_surf(t)->h == 125 && pdos_shadow_count() == 2,
          "320 x 200 device -> 200 x 125");
    bitmap_delete(51);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 51, PDOS_RS_DOS) == NULL && pdos_shadow_count() == 1,
          "a bitmap's deletion frees its shadow");
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 51, PDOS_RS_DOS, 1) == NULL, "and forgets its size");
    fill_pattern(s);
    bitmap_create(50, 160, 160);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    CHECK(s != NULL && pdos_shadow_surf(s)->w == 100 && pdos_shadow_surf(s)->h == 100 && pdos_shadow_surf(s)->px[0] == 0u &&
              pdos_shadow_count() == 1,
          "a recycled handle starts again, black, at its new size");
    reset_all();
    CHECK(pdos_shadow_count() == 0 && hh_live_allocs == live0, "reset frees the shadows (%ld blocks left)",
          hh_live_allocs - live0);
}

static void test_unexplained(void)
{
    PdosShadow *s;
    ObsDraw d;
    int i;
    reset_all();
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    d = mkdraw(OBS_OP_FILLRECT, 10, 20, 30, 40);
    d.hbmp = 51;
    draw_bmp(&d);
    CHECK(pdos_shadow_unexplained() == 0u, "a draw to a bitmap with no shadow is ignored");
    d.hbmp = 50;
    draw_bmp(&d);
    CHECK(pdos_shadow_unexplained() == 1u && pdos_diag_count(PDOS_DIAG_UNEXPLAINED) == 1u && pdos_shadow_unexplained_kept() == 1,
          "a draw to a shadowed bitmap with no bracket, hook or rule: unexplained");
    {
        const PdosUnexplained *u = pdos_shadow_unexplained_at(0);
        CHECK(u != NULL && u->kind == PDOS_SK_BITMAP && u->key == 50 && u->op == OBS_OP_FILLRECT && u->l == 10 && u->t == 20 &&
                  u->r == 30 && u->b == 40 && u->probe == 0xFFFFu,
              "the record: surface, operation, rectangle, no open probe");
    }
    CHECK(count_nonzero_surf(pdos_shadow_surf(s)) == 0, "B7: nothing is drawn for an unexplained event");
    for (i = 0; i < 25; i++) {
        d = mkdraw(OBS_OP_LINE, i, 0, i + 1, 1);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    CHECK(pdos_shadow_unexplained() == 26u && pdos_shadow_unexplained_kept() == 16, "the ring keeps the last 16");
    CHECK(pdos_shadow_unexplained_at(0)->l == 9 && pdos_shadow_unexplained_at(15)->l == 24 && pdos_shadow_unexplained_at(16) == NULL &&
              pdos_shadow_unexplained_at(-1) == NULL,
          "oldest first");
    /* a draw to a window that is not a logical dialog is the Windows profile's business */
    window_create(7, 0, 640, 480);
    d = mkdraw(OBS_OP_FILLRECT, 0, 0, 5, 5);
    draw_win(7, &d);
    CHECK(pdos_shadow_unexplained() == 26u, "a plain window has no shadow");
    /* but a dialog window of a logical template has one */
    window_create(8, 144, 640, 480);
    draw_win(8, &d);
    CHECK(pdos_shadow_unexplained() == 27u && pdos_shadow_find(PDOS_SK_WINDOW, 8, PDOS_RS_DOS) != NULL, "a logical dialog's window: shadowed, unexplained");
    CHECK(pdos_shadow_unexplained_at(15)->kind == PDOS_SK_WINDOW && pdos_shadow_unexplained_at(15)->key == 8, "recorded as a window");
    /* window management painting (no hdc, no hwnd, a memory DC without a bitmap) names no surface */
    d = mkdraw(OBS_OP_NC_PAINT, 0, 0, 5, 5);
    d.screen = 1;
    draw_bmp(&d);
    d = mkdraw(OBS_OP_FILLRECT, 0, 0, 5, 5);
    draw_bmp(&d);
    CHECK(pdos_shadow_unexplained() == 27u, "a draw naming no surface is ignored");
    /* through a DC */
    g_dc[g_ndc].hdc = 300;
    g_dc[g_ndc].kind = PDOS_SK_BITMAP;
    g_dc[g_ndc].key = 50;
    g_ndc++;
    d = mkdraw(OBS_OP_FILLRECT, 0, 0, 5, 5);
    d.screen = 1;
    d.hdc = 300;
    draw_bmp(&d);
    CHECK(pdos_shadow_unexplained() == 28u, "a screen draw through a DC that names a bitmap (the query)");
    reset_all();
}

static void test_copy(void)
{
    PdosShadow *a;
    PdosShadow *b;
    int x;
    int y;
    int bad;
    reset_all();
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    a = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    fill_pattern(a);
    blit_bmp(51, 50, 160, 160, 320, 320, 160, 160, SRCCOPY);
    b = pdos_shadow_find(PDOS_SK_BITMAP, 51, PDOS_RS_DOS);
    CHECK(b != NULL && pdos_shadow_unexplained() == 0u, "a copy from a shadowed source makes the destination's shadow");
    bad = 0;
    for (y = 0; y < 300; y++) {
        for (x = 0; x < 400; x++) {
            uint8_t want = (x >= 100 && x < 200 && y >= 100 && y < 200) ? pdos_shadow_surf(a)->px[y * 400 + x] : 0u;
            bad += pdos_shadow_surf(b)->px[y * 400 + x] != want;
        }
    }
    CHECK(bad == 0, "7.4: the same device rectangle copies the same logical pixels (%d differ)", bad);
    {
        PresentRect d = pdos_surf_take_damage(pdos_shadow_surf(b));
        CHECK(d.l <= 100 && d.t <= 100 && d.r >= 200 && d.b >= 200, "the destination is damaged there");
    }
    /* offsets */
    pdos_surf_clear(pdos_shadow_surf(b));
    blit_bmp(51, 50, 320, 320, 480, 480, 160, 160, SRCCOPY);
    bad = 0;
    for (y = 0; y < 300; y++) {
        for (x = 0; x < 400; x++) {
            uint8_t want = 0u;
            if (x >= 200 && x < 300 && y >= 200 && y < 300) {
                want = pdos_shadow_surf(a)->px[(y - 100) * 400 + (x - 100)];
            }
            bad += pdos_shadow_surf(b)->px[y * 400 + x] != want;
        }
    }
    CHECK(bad == 0, "a copy to another position (%d differ)", bad);
    /* overlapping copy within one surface: as if through a temporary buffer */
    {
        static uint8_t before[400 * 300];
        fill_pattern(a);
        memcpy(before, pdos_shadow_surf(a)->px, sizeof before);
        blit_bmp(50, 50, 16, 16, 176, 176, 0, 0, SRCCOPY);       /* device 160 x 160 -> logical 100 x 100, shifted by 10 */
        bad = 0;
        for (y = 0; y < 300; y++) {
            for (x = 0; x < 400; x++) {
                uint8_t want = before[y * 400 + x];
                if (x >= 10 && x < 110 && y >= 10 && y < 110) {
                    want = before[(y - 10) * 400 + (x - 10)];
                }
                bad += pdos_shadow_surf(a)->px[y * 400 + x] != want;
            }
        }
        CHECK(bad == 0, "an overlapping copy within one surface reads the old pixels (%d differ)", bad);
    }
    /* other raster operations and unshadowed sources */
    pdos_diag_reset();
    blit_bmp(51, 50, 0, 0, 16, 16, 0, 0, SRCINVERT);
    CHECK(pdos_shadow_unexplained() == 1u, "a raster operation other than SRCCOPY outside a bracket: unexplained");
    bitmap_create(52, 640, 480);
    blit_bmp(51, 52, 0, 0, 16, 16, 0, 0, SRCCOPY);
    CHECK(pdos_shadow_unexplained() == 2u, "a copy from an unshadowed source into a shadow: unexplained (no provenance rule yet)");
    blit_bmp(53, 52, 0, 0, 16, 16, 0, 0, SRCCOPY);
    CHECK(pdos_shadow_unexplained() == 2u && pdos_shadow_find(PDOS_SK_BITMAP, 53, PDOS_RS_DOS) == NULL,
          "unshadowed to unshadowed: nothing");
    /* empty rectangles */
    {
        long gens = (long)pdos_shadow_surf(b)->gen;
        blit_bmp(51, 50, 5, 5, 5, 20, 0, 0, SRCCOPY);
        CHECK((long)pdos_shadow_surf(b)->gen == gens, "an empty rectangle copies nothing");
    }
    /* a source outside the shadow leaves the destination as it is */
    pdos_surf_clear(pdos_shadow_surf(b));
    pdos_shadow_surf(b)->px[5] = 77u;
    blit_bmp(51, 50, 0, 0, 16, 16, 2000, 2000, SRCCOPY);
    CHECK(pdos_shadow_surf(b)->px[5] == 77u, "a source outside the surface: the destination keeps its pixels");
    reset_all();
}

static void test_window_and_n(void)
{
    PdosShadow *a;
    PdosShadow *w;
    int x;
    int y;
    int bad = 0;
    reset_all();
    bitmap_create(50, 640, 480);
    a = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    fill_pattern(a);
    window_create(7, 144, 640, 480);
    {
        ObsDraw d = mkdraw(OBS_OP_BITBLT, 0, 0, 640, 480);
        d.src_hbmp = 50;
        d.rop = SRCCOPY;
        draw_win(7, &d);
    }
    w = pdos_shadow_find(PDOS_SK_WINDOW, 7, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w)->w == 400 && pdos_shadow_surf(w)->h == 300 && pdos_shadow_unexplained() == 0u,
          "a logical dialog's window gets a 400 x 300 shadow by the copy");
    CHECK(memcmp(pdos_shadow_surf(w)->px, pdos_shadow_surf(a)->px, 400u * 300u) == 0, "equal to the bitmap's");
    /* the N scene's window: page 0 of pdos_mn (7.2) */
    window_destroy(7);
    CHECK(pdos_shadow_find(PDOS_SK_WINDOW, 7, PDOS_RS_DOS) == NULL, "the window's destruction frees its shadow");
    window_create(9, 144, 512, 320);
    pdos_shadow_set_n_window(9);
    {
        ObsDraw d = mkdraw(OBS_OP_BITBLT, 0, 0, 512, 320);
        d.src_hbmp = 50;
        d.rop = SRCCOPY;
        draw_win(9, &d);
    }
    w = pdos_shadow_find(PDOS_SK_WINDOW, 9, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w) == &pdos_mn()->page[0] && pdos_shadow_res(w) == PDOS_RES_LOGICAL,
          "the N scene window of 512 x 320 device: its shadow is page 0 (320 x 200), no copy");
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            bad += pdos_mn()->page[0].px[y * 320 + x] != pdos_shadow_surf(a)->px[y * 400 + x];
        }
    }
    CHECK(bad == 0, "page 0 holds the copied pixels (%d differ)", bad);
    /* a window of another size is not the N canvas */
    window_create(10, 144, 640, 480);
    pdos_shadow_set_n_window(10);
    {
        ObsDraw d = mkdraw(OBS_OP_BITBLT, 0, 0, 640, 480);
        d.src_hbmp = 50;
        d.rop = SRCCOPY;
        draw_win(10, &d);
    }
    w = pdos_shadow_find(PDOS_SK_WINDOW, 10, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w) != &pdos_mn()->page[0], "a 640 x 480 window is not 320 x 200: its own surface");
    /* extension D5a (S4): the 640 x 480 N window is attached at (0, 0) of page 0 and clipped */
    CHECK(pdos_shadow_n_attached() == w && pdos_diag_count(PDOS_DIAG_N_CLIP) == 1u,
          "D5a: the larger N window is attached, its clipping counted once");
    /* a resize: an own shadow is reallocated black at the new size */
    window_sized(10, 320, 200);
    w = pdos_shadow_find(PDOS_SK_WINDOW, 10, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w)->w == 200 && pdos_shadow_surf(w)->h == 125 && pdos_shadow_surf(w)->px[0] == 0u,
          "a resized window: its shadow is black at the new size");
    /* D4a dropped the page-0 shadow of a resized N window; extension D5a (S4): window 9 was detached when 10
     * became the N window, its private shadow is reallocated black at the new size */
    window_sized(9, 640, 480);
    w = pdos_shadow_find(PDOS_SK_WINDOW, 9, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w) != &pdos_mn()->page[0] && pdos_shadow_surf(w)->w == 400 &&
              pdos_shadow_surf(w)->h == 300 && count_nonzero_surf(pdos_shadow_surf(w)) == 0,
          "D5a: a resized detached window keeps a private shadow, black at the new size");
    window_sized(10, 320, 200);
    CHECK(pdos_shadow_find(PDOS_SK_WINDOW, 10, PDOS_RS_DOS) != NULL, "an unchanged size keeps the shadow");
    reset_all();
}

/* ---- extension D5a: the N-window binding (draft B 7.2 "Open for D5", D4a second review S4, O1) ---------- */
static void blit_win(uint16_t hwnd, uint16_t src, int l, int t, int r, int b)
{
    ObsDraw d = mkdraw(OBS_OP_BITBLT, l, t, r, b);
    d.src_hbmp = src;
    d.rop = SRCCOPY;
    draw_win(hwnd, &d);
}

static void fill_surf(PdosSurf *f, uint8_t v)
{
    int y;
    for (y = 0; y < f->h; y++) {
        memset(f->px + y * f->stride, v, (size_t)f->w);
    }
}

/* the pixels of f that differ from `in` inside [l, r) x [t, b) and from `out` elsewhere */
static int region_bad(const PdosSurf *f, int l, int t, int r, int b, uint8_t in, uint8_t out)
{
    int x;
    int y;
    int bad = 0;
    for (y = 0; y < f->h; y++) {
        for (x = 0; x < f->w; x++) {
            int inside = x >= l && x < r && y >= t && y < b;
            bad += f->px[y * f->stride + x] != (inside ? in : out);
        }
    }
    return bad;
}

static PdosShadow *logical_bitmap(uint16_t h, int w, int hh, uint8_t v)
{
    PdosShadow *s;
    bitmap_create(h, w, hh);
    s = pdos_shadow_get(PDOS_SK_BITMAP, h, PDOS_RS_DOS, 1);
    if (s != NULL) {
        fill_surf(pdos_shadow_surf(s), v);
    }
    return s;
}

static void test_n_binding(void)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    PdosShadow *l;
    PdosShadow *u;
    PdosShadow *s;
    int bad;
    reset_all();
    CHECK(logical_bitmap(60, 512, 320, 0x11u) != NULL && logical_bitmap(61, 512, 320, 0x22u) != NULL &&
              logical_bitmap(62, 512, 320, 0x33u) != NULL && logical_bitmap(63, 640, 400, 0x44u) != NULL,
          "D5a: the source bitmaps");
    fill_surf(p0, 0x7Eu);
    /* the vector: L, a 512 x 320 logical dialog (144), is the N window and draws onto page 0 */
    window_create(20, 144, 512, 320);
    pdos_shadow_set_n_window(20);
    blit_win(20, 60, 0, 0, 512, 320);
    l = pdos_shadow_find(PDOS_SK_WINDOW, 20, PDOS_RS_DOS);
    CHECK(l != NULL && pdos_shadow_n_attached() == l && pdos_shadow_surf(l) == p0, "D5a: L is attached as page 0");
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x11u);
    CHECK(bad == 0, "D5a: page 0 shows L (%d differ)", bad);
    /* U, a 512 x 320 logical dialog (151) over L, becomes the N window: L is detached with page 0's pixels
     * and page 0 is not cleared (O1) */
    window_create(21, 151, 512, 320);
    pdos_shadow_set_n_window(21);
    CHECK(pdos_shadow_n_attached() == NULL && pdos_shadow_surf(l) != p0 && pdos_shadow_surf(l)->w == 320 &&
              pdos_shadow_surf(l)->h == 200,
          "D5a: L detached to a private 320 x 200 surface, U has no shadow yet");
    bad = region_bad(pdos_shadow_surf(l), 0, 0, 0, 0, 0u, 0x11u) + region_bad(p0, 0, 0, 0, 0, 0u, 0x11u);
    CHECK(bad == 0, "D5a: L's private copy and page 0 keep L (%d differ)", bad);
    blit_win(21, 61, 0, 0, 512, 320);
    u = pdos_shadow_find(PDOS_SK_WINDOW, 21, PDOS_RS_DOS);
    CHECK(u != NULL && pdos_shadow_n_attached() == u && pdos_shadow_surf(u) == p0, "D5a: U is attached at its shadow's creation");
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x22u);
    CHECK(bad == 0, "D5a: page 0 shows U (%d differ)", bad);
    /* a redraw of the lower one while the upper is the N window: L's private surface only */
    blit_win(20, 62, 0, 0, 256, 160);
    bad = region_bad(pdos_shadow_surf(l), 0, 0, 160, 100, 0x33u, 0x11u);
    CHECK(bad == 0, "D5a: L's redraw reaches its private surface (%d differ)", bad);
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x22u);
    CHECK(bad == 0, "D5a: page 0 still shows U (%d differ)", bad);
    /* the upper's destruction: L is the N window again (the profile's next update_n_window) and its
     * content, changed while detached, is copied into page 0 */
    window_destroy(21);
    CHECK(pdos_shadow_n_attached() == NULL, "D5a: U's shadow freed");
    pdos_shadow_set_n_window(20);
    CHECK(pdos_shadow_n_attached() == l && pdos_shadow_surf(l) == p0, "D5a: L attached again as page 0");
    bad = region_bad(p0, 0, 0, 160, 100, 0x33u, 0x11u);
    CHECK(bad == 0, "D5a: page 0 shows L with its redraw (%d differ)", bad);
    CHECK(pdos_diag_count(PDOS_DIAG_N_CLIP) == 0u, "D5a: nothing clipped");
    /* an attach without a redraw: page 0 keeps what it shows (O1; the game repaints the uncovered client) */
    window_create(22, 151, 512, 320);
    pdos_shadow_set_n_window(22);
    blit_win(22, 61, 0, 0, 512, 320);
    window_destroy(22);
    pdos_shadow_set_n_window(20);
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x22u);
    CHECK(pdos_shadow_n_attached() == l && bad == 0, "D5a: no copy at an attach without a change (%d differ)", bad);
    blit_win(20, 60, 0, 0, 512, 320);
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x11u);
    CHECK(bad == 0, "D5a: L's repaint reaches page 0 (%d differ)", bad);
    /* a smaller logical client (143, 400 x 240 device = 250 x 150) at its logical position: offset (64, 32)
     * device = (40, 20) by L(d) */
    g_place_known = 1;
    g_place_dx = 64;
    g_place_dy = 32;
    window_create(23, 143, 400, 240);
    pdos_shadow_set_n_window(23);
    blit_win(23, 62, 0, 0, 400, 240);
    s = pdos_shadow_find(PDOS_SK_WINDOW, 23, PDOS_RS_DOS);
    CHECK(s != NULL && pdos_shadow_n_attached() == s && pdos_shadow_surf(s) != p0 && pdos_shadow_surf(s)->w == 250 &&
              pdos_shadow_surf(s)->h == 150,
          "D5a: a smaller N window keeps its own 250 x 150 surface");
    bad = region_bad(p0, 40, 20, 290, 170, 0x33u, 0x11u);
    CHECK(bad == 0, "D5a: its pixels reach page 0 at (40, 20) (%d differ)", bad);
    CHECK(pdos_diag_count(PDOS_DIAG_N_CLIP) == 0u, "D5a: it fits");
    /* a larger one (142, 640 x 400 device = 400 x 250) at (-32, 0) device = (-20, 0): clipped, counted once */
    g_place_dx = -32;
    g_place_dy = 0;
    window_create(24, 142, 640, 400);
    pdos_shadow_set_n_window(24);
    bad = region_bad(pdos_shadow_surf(s), 0, 0, 0, 0, 0u, 0x33u);
    CHECK(pdos_shadow_n_attached() == NULL && bad == 0, "D5a: the smaller one detached with its own pixels (%d differ)", bad);
    blit_win(24, 63, 0, 0, 640, 400);
    blit_win(24, 63, 0, 0, 640, 400);
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x44u);
    CHECK(pdos_diag_count(PDOS_DIAG_N_CLIP) == 1u && bad == 0, "D5a: clipped into page 0, counted once (%d differ)", bad);
    /* no N window: nothing attached, page 0 kept */
    pdos_shadow_set_n_window(0u);
    bad = region_bad(p0, 0, 0, 0, 0, 0u, 0x44u);
    CHECK(pdos_shadow_n_attached() == NULL && bad == 0, "D5a: no N window detaches, page 0 kept (%d differ)", bad);
    reset_all();
}
/* ---- end of extension D5a ---- */

static void test_owners(void)
{
    Rec d1;
    Rec d2;
    PdosShadowHooks h;
    PdosShadow *s;
    ObsDraw dr;
    reset_all();
    memset(&d1, 0, sizeof d1);
    memset(&d2, 0, sizeof d2);
    memset(&h, 0, sizeof h);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    h.claim = h_claim;
    h.on_draw = h_draw;
    h.on_copy = h_copy;
    h.on_resize = h_resize;
    h.on_free = h_free;
    d1.claim_key = 60;
    d1.claim_rs_mask = 1;
    d1.claim_res = PDOS_RES_MAP;
    d2.claim_key = 60;
    d2.claim_rs_mask = 1;
    d2.claim_res = PDOS_RES_HALF;
    CHECK(pdos_shadow_hooks("D", &h, &d1) == 0 && pdos_shadow_hooks("X", &h, &d2) == 0, "two owners registered");
    bitmap_create(60, 300, 200);
    bitmap_create(61, 300, 200);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 60, PDOS_RS_DOS, 0);
    CHECK(s != NULL && pdos_shadow_res(s) == PDOS_RES_MAP && pdos_shadow_surf(s)->w == 300 && pdos_shadow_surf(s)->h == 200 &&
              pdos_shadow_ctx(s) == &d1.sctx_value && d2.claims == 0,
          "the first owner to claim wins; the second is not asked");
    {
        PdosPort p = pdos_shadow_port(s);
        CHECK(p.k == 2u && p.maxx == 149 && p.maxy == 99, "a MAP shadow draws DOS art at 2x: port k = 2 over 300 x 200");
    }
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 61, PDOS_RS_DOS, 0) == NULL && d1.claims == 2 && d2.claims == 1,
          "a bitmap nobody claims: both asked in order, then none");
    /* draw hooks */
    dr = mkdraw(OBS_OP_FILLRECT, 0, 0, 10, 10);
    dr.hbmp = 60;
    d1.handle_draw = 1;
    draw_bmp(&dr);
    CHECK(d1.draws == 1 && pdos_shadow_unexplained() == 0u, "7.5: a hook that handles the draw explains it");
    d1.handle_draw = 0;
    draw_bmp(&dr);
    CHECK(d1.draws == 2 && pdos_shadow_unexplained() == 1u, "a hook that declines: unexplained");
    /* copy hooks */
    bitmap_create(62, 300, 200);
    d1.claim_key = 62;
    d2.claim_key = 0;
    s = pdos_shadow_get(PDOS_SK_BITMAP, 62, PDOS_RS_DOS, 0);
    CHECK(s != NULL, "another bitmap claimed");
    d1.handle_copy = 1;
    blit_bmp(62, 60, 0, 0, 10, 10, 0, 0, SRCCOPY);
    CHECK(d1.copies >= 1 && pdos_shadow_unexplained() == 1u, "7.5: a copy touching an owned shadow goes to the hook, which handles it");
    d1.handle_copy = 0;
    d1.copies = 0;
    pdos_shadow_surf(s)->px[0] = 5u;
    pdos_shadow_surf(pdos_shadow_find(PDOS_SK_BITMAP, 60, PDOS_RS_DOS))->px[0] = 99u;
    blit_bmp(62, 60, 0, 0, 10, 10, 0, 0, SRCCOPY);
    CHECK(d1.copies >= 1 && pdos_shadow_surf(s)->px[0] == 99u, "a hook that declines: the engine's copy (equal resolutions, MAP: the device pixels)");
    /* free and resize hooks */
    bitmap_delete(62);
    CHECK(d1.frees == 1, "on_free before the shadow is freed (bitmap delete)");
    bitmap_create(60, 200, 100);
    CHECK(d1.frees == 2, "and when a recycled handle starts again");
    d1.claim_key = 0;
    {
        PdosShadowHooks wh = h;
        Rec wr;
        memset(&wr, 0, sizeof wr);
        wh.claim = NULL;
        CHECK(pdos_shadow_hooks("Y", &wh, &wr) == 0, "an owner with no claim hook is never asked");
    }
    /* owner limit: one owner more than PDOS_OWNER_MAX is refused and counted */
    pdos_diag_reset();
    {
        PdosShadowHooks z;
        memset(&z, 0, sizeof z);
        /* ---- extension D6e: PDOS_OWNER_MAX 5; the slots beyond the test's MAXOWN owners are filled first ---- */
        {
            int k;
            int filled = 1;
            for (k = MAXOWN; k < PDOS_OWNER_MAX && k < 10; k++) {
                char fill[3];
                fill[0] = 'F';
                fill[1] = (char)('0' + k);
                fill[2] = '\0';
                filled = filled && pdos_shadow_hooks(fill, &z, NULL) == 0;   /* no claim hook: never asked */
            }
            CHECK(filled && pdos_diag_count(PDOS_DIAG_MACRO_FULL) == 0u, "the free owner slots accept an owner each");
        }
        /* ---- end of extension D6e ---- */
        CHECK(pdos_shadow_hooks("Z", &z, NULL) == -1 && pdos_diag_count(PDOS_DIAG_MACRO_FULL) == 1u,
              "at most PDOS_OWNER_MAX owners: one more is refused (macro_full)");
        CHECK(pdos_shadow_macros("Z", NULL, 0) == -1, "and its macros too");
    }
    /* re-registration replaces the hooks */
    {
        PdosShadowHooks none;
        memset(&none, 0, sizeof none);
        CHECK(pdos_shadow_hooks("D", &none, NULL) == 0, "re-registering an owner replaces its hooks");
        bitmap_create(63, 100, 100);
        d1.claim_key = 63;
        CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 63, PDOS_RS_DOS, 0) == NULL, "the replaced hooks no longer claim");
    }
    reset_all();
}

static void test_rule_sets(void)
{
    Rec d1;
    PdosShadowHooks h;
    PdosShadow *dos;
    PdosShadow *win;
    reset_all();
    memset(&d1, 0, sizeof d1);
    memset(&h, 0, sizeof h);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN);
    h.claim = h_claim;
    d1.claim_key = 80;
    d1.claim_rs_mask = 2;                               /* only the Windows rule set */
    d1.claim_res = PDOS_RES_MAP;
    pdos_shadow_hooks("D", &h, &d1);
    bitmap_create(80, 100, 60);
    dos = pdos_shadow_get(PDOS_SK_BITMAP, 80, PDOS_RS_DOS, 1);
    win = pdos_shadow_get(PDOS_SK_BITMAP, 80, PDOS_RS_WIN, 0);
    CHECK(dos != NULL && win != NULL && dos != win && pdos_shadow_res(dos) == PDOS_RES_LOGICAL && pdos_shadow_res(win) == PDOS_RES_MAP &&
              pdos_shadow_rule_set(win) == PDOS_RS_WIN && pdos_shadow_count() == 2,
          "two rule sets on one surface: B's logical DOS shadow and the owner's MAP shadow");
    CHECK(pdos_shadow_surf(dos)->drv == 1u && pdos_shadow_surf(win)->drv == 0u,
          "OPT-GFX-EGA-05: the DOS shadow draws by the program's driver (drv), the Windows one does not");
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 80, PDOS_RS_WIN) == win && pdos_shadow_find(PDOS_SK_BITMAP, 80, PDOS_RS_DOS) == dos,
          "found by rule set");
    bitmap_delete(80);
    CHECK(pdos_shadow_count() == 0, "a deletion frees both");
    reset_all();
}

typedef struct Fx {
    Rec a, b, c;
} Fx;

static void test_macros(void)
{
    Fx f;
    PdosMacro m[3];
    PdosShadow *s;
    PdosShadow *s2;
    const ObsProbe *ctx;
    uint32_t u0;
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    /* configuration checks */
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = 0u;                                    /* neither DROP nor CONTEXT */
    m[0].rule_sets = 1u;
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 0 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 1u,
          "RV2-1: a macro with neither flag is refused and counted (macro_config)");
#if CIV_OBSERVER
    m[0].flags = PDOS_MAC_DROP;
    m[0].key = OBS_P_SetTextFontSizeColor;              /* a key without an exit phase */
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 0 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 1u,
          "RV2-1: a macro whose key has no exit phase is refused and counted");
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].ra = 0x12345678u;                              /* no call-site row */
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 0 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 1u,
          "RV2-4: a macro whose ra names no call-site row is refused and counted");
    m[0].ra = 0u;
#endif
    /* a DROP macro with a fixed target */
    f.a.tkey = 50;
    f.a.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 1 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 0u,
          "a DROP macro is registered");
    enter(OBS_P_DrawBeveledLabelBox, 0x10123456u);
    s = pdos_shadow_find(PDOS_SK_BITMAP, 50, PDOS_RS_DOS);
    CHECK(pdos_shadow_depth() == 1 && f.a.targets == 1 && f.a.enters == 1 && s != NULL && f.a.last_dst == s && f.a.last_rs == 0,
          "entry: the bracket opens, the target's shadow is made, enter sees it");
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 16, 16, 32, 48);
        d.hbmp = 50;
        draw_bmp(&d);
        d = mkdraw(OBS_OP_TEXTOUT, 40, 40, 60, 52);
        d.hbmp = 50;
        d.text_vptr = 0x1000u;
        d.text_len = 5u;
        draw_bmp(&d);
        d = mkdraw(OBS_OP_DRAWTEXT, 100, 100, 130, 110);
        d.hbmp = 50;
        d.text_vptr = 0x2000u;
        d.text_len = 7u;
        d.changed.l = d.changed.r = d.changed.t = d.changed.b = 0;      /* empty: the rect is used */
        draw_bmp(&d);
    }
    CHECK(pdos_shadow_unexplained() == 0u, "7.3: drawing inside a DROP bracket is dropped, not unexplained");
    ctx = pdos_shadow_context(OBS_P_DrawBeveledLabelBox);
    CHECK(ctx != NULL && ctx->ra == 0x10123456u && pdos_shadow_context(OBS_P_TextBoxDraw) == NULL,
          "the entry probe of the innermost open bracket of that function (7.3), and none for another function");
    leave(OBS_P_DrawBeveledLabelBox, 0x10123456u);
    CHECK(pdos_shadow_depth() == 0 && f.a.leaves == 1 && f.a.last_b.nevents == 3 &&
              rect_is(f.a.last_b.changed, 16, 16, 130, 110) && f.a.last_b.text_len == 12 &&
              memcmp(f.a.last_b.text, "HELLO, WORLD", 12) == 0 && f.a.last_b.target_kind == PDOS_SK_BITMAP && f.a.last_b.target_key == 50,
          "exit: leave sees the record: 3 events, their union, the text (%d events, text_len %d)", (int)f.a.last_b.nevents,
          (int)f.a.last_b.text_len);
    /* the exit of an unmatched entry */
    pdos_diag_reset();
    leave(OBS_P_DrawBeveledLabelBox, 0x10123456u);
    CHECK(pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 1u, "an exit with no entry: exit_orphan");
    leave(OBS_P_ShowCivilopediaEntry, 0x10123456u);
    CHECK(pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 1u, "an exit of a function with no macro: ignored");
    /* a target that declines: no bracket */
    f.a.target_ok = 0;
    f.a.enters = 0;
    enter(OBS_P_DrawBeveledLabelBox, 0x10123456u);
    CHECK(pdos_shadow_depth() == 0 && f.a.enters == 0, "a target that declines opens no bracket");
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 16, 16, 32, 48);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    CHECK(pdos_shadow_unexplained() == 1u, "so the draw is unexplained");
    u0 = pdos_shadow_unexplained();
    leave(OBS_P_DrawBeveledLabelBox, 0x10123456u);
    f.a.target_ok = 1;
    pdos_diag_reset();
    /* a pending target: the first suppressed event names it */
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = NULL;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.b;
    CHECK(pdos_shadow_macros("D", m, 1) == 0 && pdos_shadow_macro_count() == 2, "a second owner's macro; the first stays");
    enter(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    CHECK(pdos_shadow_depth() == 1 && f.b.enters == 1 && f.b.nenter_null == 1, "a pending target: enter with no shadow");
    {
        ObsDraw d = mkdraw(OBS_OP_BITBLT, 0, 0, 32, 32);
        d.hbmp = 51;
        d.src_hbmp = 50;
        d.rop = SRCCOPY;
        draw_bmp(&d);
    }
    leave(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    CHECK(f.b.leaves == 1 && f.b.last_b.target_key == 51 && f.b.last_b.nevents == 1 && rect_is(f.b.last_b.changed, 0, 0, 32, 32) &&
              pdos_shadow_unexplained() == u0,
          "the first event named bitmap 51 as the target, and was dropped (not copied: B's own macros draw)");
    s2 = pdos_shadow_find(PDOS_SK_BITMAP, 51, PDOS_RS_DOS);
    CHECK(s2 != NULL && f.b.last_dst == s2, "leave got the target's shadow");
    CHECK(count_nonzero_surf(pdos_shadow_surf(s2)) == 0, "the dropped copy changed nothing in the shadow");
    /* a pending target that cannot be shadowed: not suppressed */
    enter(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 0, 0, 8, 8);
        d.hbmp = 99;
        draw_bmp(&d);
    }
    CHECK(pdos_shadow_unexplained() == u0, "an unknown bitmap: nothing to draw into, ignored");
    leave(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    f.b.leaves = 0;
    /* a CONTEXT macro: the entry probe is kept while the bracket is open */
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_TextBoxDraw;
    m[0].flags = PDOS_MAC_CONTEXT;
    m[0].rule_sets = 1u;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.c;
    CHECK(pdos_shadow_macros("X", m, 1) == 0 && pdos_shadow_macro_count() == 3, "a CONTEXT macro");
    enter(OBS_P_TextBoxDraw, 0x10002000u);
    ctx = pdos_shadow_context(OBS_P_TextBoxDraw);
    CHECK(ctx != NULL && ctx->id == OBS_P_TextBoxDraw && ctx->ra == 0x10002000u && pdos_shadow_context(OBS_P_DrawBeveledLabelBox) == NULL,
          "9.2: pdos_shadow_context returns the saved entry probe");
    leave(OBS_P_TextBoxDraw, 0x10002000u);
    CHECK(pdos_shadow_context(OBS_P_TextBoxDraw) == NULL && pdos_shadow_depth() == 0, "and none after the exit");
    /* re-registration replaces an owner's macros only */
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_CONTEXT;
    m[0].rule_sets = 1u;
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 3, "re-registration replaces that owner's macros");
    CHECK(pdos_shadow_macros("B", NULL, 0) == 0 && pdos_shadow_macro_count() == 2, "an empty table removes them");
    reset_all();
}

static void test_nesting(void)
{
    Fx f;
    PdosMacro m[2];
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    f.b.tkey = 50;
    f.b.target_ok = 1;
    f.c.tkey = 51;
    f.c.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_shadow_macros("B", m, 1);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].ctx = &f.b;
    pdos_shadow_macros("D", m, 1);
    m[0].key = OBS_P_TextBoxDraw;
    m[0].ctx = &f.c;
    pdos_shadow_macros("X", m, 1);
    /* B20: the outermost DROP bracket on a surface owns it, an inner one is muted there */
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    enter(OBS_P_DrawImprovementIconLogical, 0x10002222u);
    CHECK(pdos_shadow_depth() == 2 && f.a.enters == 1 && f.b.enters == 0 && f.b.targets == 1, "B20: the inner bracket on the same surface is muted (no enter)");
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    enter(OBS_P_TextBoxDraw, 0x10003333u);
    CHECK(pdos_shadow_depth() == 3 && f.c.enters == 1, "an inner bracket on another surface is not muted");
    leave(OBS_P_TextBoxDraw, 0x10003333u);
    leave(OBS_P_DrawImprovementIconLogical, 0x10002222u);
    CHECK(f.b.leaves == 0 && f.c.leaves == 1 && pdos_shadow_depth() == 1, "a muted bracket's leave is not called");
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(f.a.leaves == 1 && f.a.last_b.nevents == 1 && pdos_shadow_depth() == 0 && pdos_shadow_unexplained() == 0u,
          "the outer bracket recorded the draw");
    /* depth: 33 nested brackets */
    pdos_diag_reset();
    {
        int i;
        for (i = 0; i < 40; i++) {
            enter(OBS_P_TextBoxDraw, 0x10003333u + (uint32_t)i);
        }
        CHECK(pdos_shadow_depth() == PDOS_BRACKET_MAX && pdos_diag_count(PDOS_DIAG_BRACKET_DEEP) == 8u,
              "14: at most 32 brackets (bracket_deep counted for the rest: %u)", pdos_diag_count(PDOS_DIAG_BRACKET_DEEP));
        for (i = 39; i >= 0; i--) {
            leave(OBS_P_TextBoxDraw, 0x10003333u + (uint32_t)i);
        }
        CHECK(pdos_shadow_depth() == 0, "and they all close");
    }
    reset_all();
}

/* D4a second review S6, S7, S9 (extension D4b2b2) */
static void test_review_s6_s7_s9(void)
{
    Fx f;
    PdosMacro m[1];
    uint32_t u0;
    /* S6: an outer DROP bracket with a NULL target, an inner named one on bitmap 50; the first suppressed
     * event binds the outer one to 50, which then owns the surface: the inner one is muted */
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = NULL;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.b;
    (void)pdos_shadow_macros("D", m, 1);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].target = m_target;
    m[0].ctx = &f.a;
    (void)pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(pdos_shadow_depth() == 2 && f.a.enters == 1 && f.b.nenter_null == 1,
          "S6: the inner named bracket is not muted at its entry (the outer one has no target yet)");
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    leave(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    CHECK(f.a.leaves == 0 && f.b.leaves == 1 && f.b.last_b.target_key == 50 && f.b.last_b.nevents == 1 &&
              pdos_shadow_depth() == 0,
          "S6: bound late to bitmap 50, the outer bracket owns it: the inner one is muted (no leave), the outer "
          "one's leave sees the event");
    /* S7: a bracket on bitmap 50; the bitmap is deleted and its handle recycled */
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    (void)pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    bitmap_delete(50);
    bitmap_create(50, 640, 480);
    CHECK(pdos_diag_count(PDOS_DIAG_DETACHED) == 1u && pdos_shadow_depth() == 1,
          "S7: the bracket on the freed bitmap is detached and counted once (detached %u)",
          (unsigned)pdos_diag_count(PDOS_DIAG_DETACHED));
    (void)pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    u0 = pdos_shadow_unexplained();
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(pdos_shadow_unexplained() == u0 + 1u && f.a.leaves == 0 && pdos_shadow_depth() == 0,
          "S7: the recycled handle's drawing is not dropped into the old bracket (unexplained), and its leave "
          "does not paint it");
    /* S9: owners D then B registered; B's bracket open; D re-registers: the open bracket is closed, counted */
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    f.b.tkey = 50;
    f.b.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.b;
    (void)pdos_shadow_macros("D", m, 1);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].ctx = &f.a;
    (void)pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    pdos_diag_reset();
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].ctx = &f.b;
    CHECK(pdos_shadow_macros("D", m, 1) == 0 && pdos_shadow_depth() == 0 && pdos_diag_count(PDOS_DIAG_DETACHED) == 1u,
          "S9: a re-registration with a bracket open closes it, counted (detached)");
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(f.a.leaves == 0 && f.b.leaves == 0 && pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 0u,
          "S9: the exit calls no leave (neither B's nor the macro its old index now names)");
    reset_all();
}

static void test_callsite_filter(void)
{
    Fx f;
    PdosMacro m[1];
    reset_all();
    memset(&f, 0, sizeof f);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    bitmap_create(50, 640, 480);
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_ShowHallOfFame;
    m[0].ra = 0x11E00847u;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 1 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 0u,
          "a macro with a call-site filter that names a row of OBS_CALLSITES");
    enter(OBS_P_ShowHallOfFame, 0x108006E5u);
    CHECK(pdos_shadow_depth() == 0 && f.a.enters == 0, "the other call site: no bracket");
    leave(OBS_P_ShowHallOfFame, 0x108006E5u);
    CHECK(pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 0u, "and its exit is not an orphan");
    enter(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_shadow_depth() == 1 && f.a.enters == 1, "the named call site opens the bracket");
    leave(OBS_P_ShowHallOfFame, 0x11E00847u);
    CHECK(pdos_shadow_depth() == 0 && f.a.leaves == 1, "and closes it");
    reset_all();
}

static void test_bits_and_rebind(void)
{
    PdosShadow *s;
    PdosShadow *t;
    reset_all();
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 50, PDOS_RS_DOS, 1);
    bitmap_bits(50, 0, 0, 32, 32);
    CHECK(pdos_shadow_unexplained() == 1u, "raw bits to a shadowed bitmap outside a bracket: unexplained");
    bitmap_bits(51, 0, 0, 32, 32);
    CHECK(pdos_shadow_unexplained() == 1u, "and to an unshadowed one: ignored");
    /* GR_PortDataToBitmap's rebinding (7.1) */
    fill_pattern(s);
    t = pdos_shadow_get(PDOS_SK_BITMAP, 51, PDOS_RS_DOS, 1);
    CHECK(t != NULL && pdos_shadow_count() == 2, "two shadows");
    pdos_shadow_rebind(PDOS_SK_BITMAP, 50, 51);
    CHECK(pdos_shadow_count() == 1 && pdos_shadow_find(PDOS_SK_BITMAP, 51, PDOS_RS_DOS) == s && pdos_shadow_find(PDOS_SK_BITMAP, 50, PDOS_RS_DOS) == NULL &&
              pdos_shadow_surf(s)->px[0] == 1u,
          "rebinding moves the shadow to the new handle and frees the one already there");
    pdos_shadow_rebind(PDOS_SK_BITMAP, 77, 78);
    CHECK(pdos_shadow_count() == 1, "rebinding a handle with no shadow does nothing");
    reset_all();
}

static void test_limits(void)
{
    int i;
    int made = 0;
    reset_all();
    for (i = 1; i <= 270; i++) {
        bitmap_create((uint16_t)i, 160, 160);
    }
    pdos_diag_reset();
    for (i = 1; i <= 270; i++) {
        made += pdos_shadow_get(PDOS_SK_BITMAP, (uint16_t)i, PDOS_RS_DOS, 1) != NULL;
    }
    CHECK(made == PDOS_SHADOW_MAX && pdos_shadow_count() == PDOS_SHADOW_MAX && pdos_diag_count(PDOS_DIAG_SHADOW_FULL) == 14u,
          "14: at most 256 shadows (%d made, shadow_full %u)", made, pdos_diag_count(PDOS_DIAG_SHADOW_FULL));
    bitmap_delete(5);
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 260, PDOS_RS_DOS, 1) != NULL, "a freed slot can be used again");
    reset_all();
}

static void test_external(void)
{
    PdosSurf ext;
    PdosShadow *s;
    long live0;
    reset_all();
    live0 = hh_live_allocs;
    pdos_surf_init(&ext, 64, 32, 0);
    s = pdos_shadow_attach(PDOS_SK_WINDOW, 4, PDOS_RS_DOS, PDOS_RES_LOGICAL, &ext);
    CHECK(s != NULL && pdos_shadow_surf(s) == &ext && pdos_shadow_find(PDOS_SK_WINDOW, 4, PDOS_RS_DOS) == s, "an external surface");
    s = pdos_shadow_attach(PDOS_SK_WINDOW, 4, PDOS_RS_DOS, PDOS_RES_HALF, &ext);
    CHECK(pdos_shadow_count() == 1 && pdos_shadow_res(s) == PDOS_RES_HALF, "attaching again replaces");
    reset_all();
    CHECK(ext.px != NULL && pdos_shadow_count() == 0, "the surface is not freed with the shadow");
    pdos_surf_free(&ext);
    CHECK(hh_live_allocs == live0, "no allocation left behind (%ld)", hh_live_allocs - live0);
}

/* second review S1: an outer exit closes the brackets of an inner entry whose exit was lost */
static void test_lost_exit(void)
{
    Fx f;
    PdosMacro m[1];
    PdosShadow *a;
    uint32_t u0;
    reset_all();
    memset(&f, 0, sizeof f);
    bitmap_create(50, 640, 480);
    bitmap_create(51, 640, 480);
    f.a.tkey = 50;
    f.a.target_ok = 1;
    f.b.tkey = 51;
    f.b.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_shadow_macros("B", m, 1);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].ctx = &f.b;
    pdos_shadow_macros("D", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);             /* outer: target 50 */
    enter(OBS_P_DrawImprovementIconLogical, 0x10002222u);      /* inner: target 51, its exit is lost */
    CHECK(pdos_shadow_depth() == 2 && f.a.enters == 1 && f.b.enters == 1, "S1: two brackets open");
    pdos_diag_reset();
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);             /* the outer exit, no inner exit before it */
    CHECK(pdos_shadow_depth() == 0 && f.a.leaves == 1 && f.b.leaves == 0 &&
              pdos_shadow_context(OBS_P_DrawImprovementIconLogical) == NULL && pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 1u,
          "S1: the outer exit closes every bracket above its mark; the lost inner one without leave, counted (exit_orphan %u)",
          pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN));
    a = pdos_shadow_find(PDOS_SK_BITMAP, 50, PDOS_RS_DOS);
    CHECK(a != NULL, "the outer target's shadow");
    if (a != NULL) {
        fill_pattern(a);
    }
    blit_bmp(51, 50, 0, 0, 32, 32, 0, 0, SRCCOPY);
    CHECK(count_nonzero_surf(pdos_shadow_surf(pdos_shadow_find(PDOS_SK_BITMAP, 51, PDOS_RS_DOS))) > 0,
          "S1: a later copy into the inner target applies (no bracket drops it)");
    u0 = pdos_shadow_unexplained();
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 50;
        draw_bmp(&d);
    }
    CHECK(pdos_shadow_unexplained() == u0 + 1u && f.a.leaves == 1, "S1: a later draw to the outer target is not dropped");
    leave(OBS_P_DrawImprovementIconLogical, 0x10002222u);      /* the lost exit arriving late: no mark */
    CHECK(pdos_diag_count(PDOS_DIAG_EXIT_ORPHAN) == 2u && f.b.leaves == 0, "a late inner exit is an orphan");
    reset_all();
}

/* second review S2: PdosBracket.changed holds DC (client) rectangles only, never ObsDraw.changed */
static void test_window_bracket_changed(void)
{
    Fx f;
    PdosMacro m[1];
    reset_all();
    memset(&f, 0, sizeof f);
    window_create(20, 144, 640, 480);
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawImprovementIconLogical;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = NULL;                                         /* the first suppressed event names it */
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 10, 10, 50, 50);
        d.changed.l = 110;                                      /* screen: client origin (100, 80) added */
        d.changed.t = 90;
        d.changed.r = 150;
        d.changed.b = 130;
        draw_win(20, &d);
        d = mkdraw(OBS_OP_FILLRECT, 60, 20, 70, 30);
        d.changed.l = d.changed.r = d.changed.t = d.changed.b = 0;      /* covered by another window */
        draw_win(20, &d);
    }
    leave(OBS_P_DrawImprovementIconLogical, 0x10001000u);
    CHECK(f.a.leaves == 1 && f.a.last_b.target_kind == PDOS_SK_WINDOW && f.a.last_b.target_key == 20 && f.a.last_b.nevents == 2 &&
              rect_is(f.a.last_b.changed, 10, 10, 70, 50),
          "S2: a window target's changed is the union of the client rectangles (%d,%d,%d,%d)", (int)f.a.last_b.changed.l,
          (int)f.a.last_b.changed.t, (int)f.a.last_b.changed.r, (int)f.a.last_b.changed.b);
    reset_all();
}

/* second review S5: a DROP bracket drops only for its macro's rule sets (7.5) */
static void test_drop_per_rule_set(void)
{
    Fx f;
    Rec dos;
    Rec win;
    PdosShadowHooks hd;
    PdosShadowHooks hw;
    PdosMacro m[1];
    reset_all();
    memset(&f, 0, sizeof f);
    memset(&dos, 0, sizeof dos);
    memset(&win, 0, sizeof win);
    memset(&hd, 0, sizeof hd);
    memset(&hw, 0, sizeof hw);
    hd.rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    hd.claim = h_claim;
    hd.on_draw = h_draw;
    hd.on_copy = h_copy;
    dos.claim_key = 80;
    dos.claim_rs_mask = 1;
    dos.claim_res = PDOS_RES_LOGICAL;
    dos.handle_draw = 1;
    dos.handle_copy = 1;
    hw = hd;
    hw.rule_sets = PDOS_RSBIT(PDOS_RS_WIN);
    win = dos;
    win.claim_rs_mask = 2;
    win.claim_res = PDOS_RES_MAP;
    pdos_shadow_hooks("Y", &hd, &dos);                          /* the DOS-rule owner */
    pdos_shadow_hooks("D", &hw, &win);                          /* the Windows-rule owner (--mirror 2) */
    bitmap_create(80, 100, 60);
    bitmap_create(81, 100, 60);
    f.a.tkey = 80;
    f.a.target_ok = 1;
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 0u;
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    pdos_diag_reset();
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 0 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 1u,
          "S5: a DROP macro with no rule set is refused (macro_config)");
    m[0].rule_sets = PDOS_RSBIT(PDOS_RS_DOS);                   /* B's replay: DOS only */
    pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 80;
        draw_bmp(&d);
    }
    blit_bmp(80, 81, 0, 0, 16, 16, 0, 0, SRCCOPY);
    CHECK(dos.draws == 0 && dos.copies == 0 && win.draws == 1 && win.copies == 1 && pdos_shadow_unexplained() == 0u,
          "S5: inside a DOS-only bracket the Windows-rule owner still gets the draw and the copy (dos %d/%d, win %d/%d)",
          dos.draws, dos.copies, win.draws, win.copies);
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(f.a.leaves == 1 && f.a.last_rs == PDOS_RS_DOS && f.a.last_b.nevents == 2, "and the bracket recorded both for its DOS leave");
    m[0].rule_sets = PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN);
    pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 80;
        draw_bmp(&d);
    }
    leave(OBS_P_DrawBeveledLabelBox, 0x10001111u);
    CHECK(dos.draws == 0 && win.draws == 1 && pdos_shadow_unexplained() == 0u, "a bracket of both rule sets drops for both");
    {
        ObsDraw d = mkdraw(OBS_OP_FILLRECT, 8, 8, 24, 24);
        d.hbmp = 80;
        draw_bmp(&d);
    }
    CHECK(dos.draws == 1 && win.draws == 2, "outside the brackets both owners get the draw");
    reset_all();
}

/* ---- extension D6a: S8 (rebinding with the size, on_resize and the open brackets), GR_PortDataToBitmap's
 * wiring (7.1), the dropping query, the logical-source rule of the lazy destination, OBS_BMP_DAMAGE and the
 * per-rule-set unexplained counts ------------------------------------------------------------------------- */
static void enter_args(uint16_t key, uint32_t ra, uint32_t arg_base)
{
    ObsProbe p = pdos_mkprobe(key, OBS_ENTER, ra, ++g_t);
    p.arg_base = arg_base;
    pdos_shadow_on_probe(&p);
}

static void test_d6a(void)
{
    Rec own;
    Fx f;
    PdosShadowHooks h;
    PdosMacro m[1];
    PdosShadow *s;
    PdosShadow *t;
    ObsDraw d;
    uint32_t u0;
    reset_all();
    memset(&own, 0, sizeof own);
    memset(&f, 0, sizeof f);
    memset(&h, 0, sizeof h);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN);
    h.claim = h_claim;
    h.on_draw = h_draw;
    h.on_copy = h_copy;
    h.on_resize = h_resize;
    h.on_free = h_free;
    own.claim_key = 90;
    own.claim_rs_mask = 3;
    own.claim_res = PDOS_RES_MAP;
    pdos_shadow_hooks("D", &h, &own);
    bitmap_create(90, 100, 60);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 90, PDOS_RS_DOS, 0);
    CHECK(s != NULL && pdos_shadow_surf(s)->w == 100 && pdos_shadow_surf(s)->h == 60, "a map shadow 100 x 60");
    fill_pattern(s);
    /* S8: a bracket open on the old handle follows the shadow to the new one */
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_DrawBeveledLabelBox;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    m[0].target = m_target;
    m[0].enter = m_enter;
    m[0].leave = m_leave;
    m[0].ctx = &f.a;
    f.a.tkey = 90;
    f.a.target_ok = 1;
    pdos_shadow_macros("B", m, 1);
    enter(OBS_P_DrawBeveledLabelBox, 0x10002222u);
    CHECK(pdos_shadow_dropping(PDOS_SK_BITMAP, 90) == PDOS_RSBIT(PDOS_RS_DOS) &&
              pdos_shadow_dropping(PDOS_SK_BITMAP, 91) == 0u,
          "the dropping query: the rule sets of the open DROP bracket on the surface");
    bitmap_create(91, 120, 80);
    own.resizes = 0;
    pdos_shadow_rebind(PDOS_SK_BITMAP, 90, 91);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 91, PDOS_RS_DOS) == s && pdos_shadow_find(PDOS_SK_BITMAP, 90, PDOS_RS_DOS) == NULL &&
              pdos_shadow_surf(s)->w == 120 && pdos_shadow_surf(s)->h == 80 && count_nonzero_surf(pdos_shadow_surf(s)) == 0 &&
              own.resizes == 1 && own.resize_w == 120 && own.resize_h == 80,
          "S8: a rebinding to a bitmap of another size reallocates the shadow black and calls on_resize (%d %dx%d)",
          own.resizes, (int)own.resize_w, (int)own.resize_h);
    CHECK(pdos_shadow_dropping(PDOS_SK_BITMAP, 91) == PDOS_RSBIT(PDOS_RS_DOS) &&
              pdos_shadow_dropping(PDOS_SK_BITMAP, 90) == 0u,
          "S8: the open bracket now targets the new handle");
    own.draws = 0;
    own.claim_key = 91;                             /* its Windows-rule shadow is claimed at this draw */
    d = mkdraw(OBS_OP_FILLRECT, 0, 0, 10, 10);
    d.hbmp = 91;
    u0 = pdos_shadow_unexplained();
    own.handle_draw = 0;
    draw_bmp(&d);
    CHECK(own.draws == 1 && pdos_shadow_unexplained() == u0 + 1u && pdos_shadow_unexplained_rs(PDOS_RS_WIN) == 1u &&
              pdos_shadow_unexplained_rs(PDOS_RS_DOS) == 0u,
          "the DOS shadow's event is dropped there; the Windows-rule shadow's goes to the owner, which declines: "
          "unexplained for that rule set only (%u %u)", (unsigned)pdos_shadow_unexplained_rs(PDOS_RS_DOS),
          (unsigned)pdos_shadow_unexplained_rs(PDOS_RS_WIN));
    CHECK(pdos_shadow_unexplained_at(pdos_shadow_unexplained_kept() - 1)->rule_set == PDOS_RS_WIN,
          "the ring names the rule set");
    leave(OBS_P_DrawBeveledLabelBox, 0x10002222u);
    CHECK(f.a.leaves == 1 && f.a.last_dst == s && f.a.last_b.target_key == 91,
          "the leave draws into the rebound shadow and its record names the new handle");
    /* the same size: content kept, no on_resize */
    fill_pattern(s);
    bitmap_create(92, 120, 80);
    own.resizes = 0;
    pdos_shadow_rebind(PDOS_SK_BITMAP, 91, 92);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 92, PDOS_RS_DOS) == s && own.resizes == 0 && pdos_shadow_surf(s)->px[0] == 1u,
          "a rebinding to a bitmap of the same size keeps the pixels");
    /* S7's rule for the new handle: a bracket on it is detached */
    f.a.tkey = 93;
    bitmap_create(93, 120, 80);
    pdos_diag_reset();
    enter(OBS_P_DrawBeveledLabelBox, 0x10002222u);
    pdos_shadow_rebind(PDOS_SK_BITMAP, 92, 93);
    CHECK(pdos_diag_count(PDOS_DIAG_DETACHED) == 1u && pdos_shadow_dropping(PDOS_SK_BITMAP, 93) == 0u,
          "a bracket on the new handle is detached and counted");
    leave(OBS_P_DrawBeveledLabelBox, 0x10002222u);
    /* GR_PortDataToBitmap 10B8:0E36: the old bitmap's delete inside the call rebinds to the DC's new bitmap */
    own.claim_key = 95;
    bitmap_create(95, 50, 40);
    t = pdos_shadow_get(PDOS_SK_BITMAP, 95, PDOS_RS_DOS, 0);
    fill_pattern(t);
    g_pdb_hdc = 0x0300u;
    g_pdb_old = 95u;
    g_dc[g_ndc].hdc = 0x0300u;
    g_dc[g_ndc].kind = PDOS_SK_BITMAP;
    g_dc[g_ndc].key = 96u;                          /* SelectObject(port->graf.hdc, hNewBitmap), 10B8:113F */
    g_ndc++;
    enter_args(OBS_P_GR_PortDataToBitmap, 0x10C80044u, PDB_ARGS);
    bitmap_create(96, 50, 40);
    bitmap_create(97, 50, 1);                       /* the odd-row path's row bitmap */
    bitmap_delete(97);
    CHECK(pdos_shadow_rebinds() == 0u, "another delete inside the call frees as before");
    bitmap_delete(95);
    CHECK(pdos_shadow_rebinds() == 1u && pdos_shadow_find(PDOS_SK_BITMAP, 96, PDOS_RS_DOS) == t &&
              pdos_shadow_find(PDOS_SK_BITMAP, 95, PDOS_RS_DOS) == NULL && pdos_shadow_surf(t)->px[0] == 1u,
          "7.1: the delete of the port's old bitmap rebinds its shadows to the new one");
    leave(OBS_P_GR_PortDataToBitmap, 0x10C80044u);
    bitmap_delete(96);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 96, PDOS_RS_DOS) == NULL && pdos_shadow_rebinds() == 1u,
          "after the call a delete frees");
    /* a call whose DC shows no other bitmap: the delete frees */
    bitmap_create(95, 50, 40);
    t = pdos_shadow_get(PDOS_SK_BITMAP, 95, PDOS_RS_DOS, 0);
    g_dc[g_ndc - 1].key = 95u;
    enter_args(OBS_P_GR_PortDataToBitmap, 0x10C80044u, PDB_ARGS);
    bitmap_delete(95);
    leave(OBS_P_GR_PortDataToBitmap, 0x10C80044u);
    CHECK(t != NULL && pdos_shadow_find(PDOS_SK_BITMAP, 95, PDOS_RS_DOS) == NULL && pdos_shadow_rebinds() == 1u,
          "the DC still on the old bitmap: freed");
    /* a copy from a map shadow into an unclaimed bitmap makes no logical shadow there (DrawTile's buffer) */
    own.claim_key = 98;
    bitmap_create(98, 64, 64);
    bitmap_create(99, 32, 32);
    (void)pdos_shadow_get(PDOS_SK_BITMAP, 98, PDOS_RS_DOS, 0);
    u0 = pdos_shadow_unexplained();
    blit_bmp(99, 98, 0, 0, 32, 32, 4, 4, SRCCOPY);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 99, PDOS_RS_DOS) == NULL && pdos_shadow_unexplained() == u0,
          "a map source makes no logical destination");
    {
        PdosShadow *lg = pdos_shadow_get(PDOS_SK_BITMAP, 99, PDOS_RS_DOS, 1);
        bitmap_create(100, 32, 32);
        blit_bmp(100, 99, 0, 0, 16, 16, 0, 0, SRCCOPY);
        CHECK(lg != NULL && pdos_shadow_find(PDOS_SK_BITMAP, 100, PDOS_RS_DOS) != NULL,
              "a logical source still makes the logical destination (7.4)");
    }
    /* OBS_BMP_DAMAGE comes with its drawing's OBS_DRAW: not unexplained on its own */
    {
        ObsEvent e = pdos_mkevent(OBS_BITMAP, 0, ++g_t);
        e.u.bmp.hbmp = 98;
        e.u.bmp.op = OBS_BMP_DAMAGE;
        e.u.bmp.r.r = 8;
        e.u.bmp.r.b = 8;
        u0 = pdos_shadow_unexplained();
        pdos_shadow_on_event(&e);
        CHECK(pdos_shadow_unexplained() == u0, "OBS_BMP_DAMAGE alone is not unexplained");
        bitmap_bits(98, 0, 0, 8, 8);
        CHECK(pdos_shadow_unexplained() == u0 + 2u, "raw bits are, once per shadowed rule set");
    }
    reset_all();
}
/* ---- end of extension D6a ---- */

/* ---- extension D7b: a negative claim declines the surface (pdos_shadow.h; the report's DrawTile buffers) ---- */
static uint16_t g_decline_key;
static int g_decline_asked;

static int h_decline(uint8_t kind, uint16_t key, int32_t dw, int32_t dh, int rs, PdosShadowRes *res, void **sctx,
                     void *ctx)
{
    (void)dw;
    (void)dh;
    (void)rs;
    (void)res;
    (void)sctx;
    (void)ctx;
    g_decline_asked++;
    return kind == PDOS_SK_BITMAP && key == g_decline_key ? -1 : 0;
}

static void test_d7b_decline(void)
{
    Rec later;
    PdosShadowHooks h;
    PdosShadowHooks hl;
    PdosShadow *src;
    uint32_t u0;
    reset_all();
    memset(&h, 0, sizeof h);
    memset(&later, 0, sizeof later);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    h.claim = h_decline;
    hl = h;
    hl.claim = h_claim;
    hl.on_draw = h_draw;
    hl.on_copy = h_copy;
    later.claim_key = 70;                  /* would claim bitmap 70 when asked */
    later.claim_rs_mask = 1;
    later.claim_res = PDOS_RES_LOGICAL;
    CHECK(pdos_shadow_hooks("D", &h, NULL) == 0 && pdos_shadow_hooks("X", &hl, &later) == 0,
          "a declining owner, then a claiming one");
    bitmap_create(70, 64, 32);
    bitmap_create(71, 64, 32);
    g_decline_key = 70;
    g_decline_asked = 0;
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 70, PDOS_RS_DOS, 1) == NULL && g_decline_asked == 1 && later.claims == 0 &&
              pdos_shadow_count() == 0,
          "declined: no shadow, the later owner not asked, no logical shadow of the engine's either");
    src = pdos_shadow_get(PDOS_SK_BITMAP, 71, PDOS_RS_DOS, 1);
    CHECK(src != NULL && pdos_shadow_res(src) == PDOS_RES_LOGICAL, "another bitmap: the engine's logical shadow");
    u0 = pdos_shadow_unexplained();
    blit_bmp(70, 71, 0, 0, 16, 16, 0, 0, SRCCOPY);
    bitmap_bits(70, 0, 0, 64, 32);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 70, PDOS_RS_DOS) == NULL && pdos_shadow_unexplained() == u0,
          "a logical source copied into it makes no shadow; its raw bits are not followed (nothing unexplained)");
    blit_bmp(71, 70, 0, 0, 16, 16, 0, 0, SRCCOPY);
    CHECK(pdos_shadow_unexplained() == u0 + 1u,
          "a copy from it into a shadowed bitmap of no owner: unexplained (an unshadowed source, 7.4)");
    g_decline_key = 0u;
    later.claims = 0;
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 70, PDOS_RS_DOS, 0) != NULL && later.claims == 1,
          "asked again at the next get: no longer declined, the later owner claims it");
    reset_all();
}
/* ---- end of extension D7b ---- */

/* OPT-GFX-PC98-05: an owner's logical shadow of unit 2 (the PC-98's reports): 2w x 2h of k 2; a resize keeps it */
static void test_p98_unit(void)
{
    Rec r;
    PdosShadowHooks h;
    PdosShadow *s;
    PdosPort p;
    int32_t lw = pdos_shadow_logical_size(512);
    int32_t lh = pdos_shadow_logical_size(320);
    reset_all();
    memset(&h, 0, sizeof h);
    memset(&r, 0, sizeof r);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    h.claim = h_claim;
    h.on_resize = h_resize;
    r.claim_key = 80;
    r.claim_rs_mask = 1;
    r.claim_res = PDOS_RES_LOGICAL;
    r.claim_unit = 2u;
    CHECK(pdos_shadow_hooks("X", &h, &r) == 0, "an owner claiming logical shadows of unit 2");
    bitmap_create(80, 512, 320);
    s = pdos_shadow_get(PDOS_SK_BITMAP, 80, PDOS_RS_DOS, 0);
    CHECK(s != NULL && pdos_shadow_res(s) == PDOS_RES_LOGICAL && pdos_surf_unit(pdos_shadow_surf(s)) == 2 &&
              pdos_shadow_surf(s)->w == 2 * lw && pdos_shadow_surf(s)->h == 2 * lh,
          "unit 2: the logical size doubled, k 2 (%dx%d)", s != NULL ? (int)pdos_shadow_surf(s)->w : -1,
          s != NULL ? (int)pdos_shadow_surf(s)->h : -1);
    if (s == NULL) {
        reset_all();
        return;
    }
    p = pdos_shadow_port(s);
    CHECK(p.k == 2u && p.maxx == lw - 1 && p.maxy == lh - 1, "its port: k 2 in DOS units over the logical size");
    bitmap_create(81, 640, 480);
    pdos_shadow_rebind(PDOS_SK_BITMAP, 80, 81);
    CHECK(pdos_shadow_find(PDOS_SK_BITMAP, 81, PDOS_RS_DOS) == s && r.resizes == 1 &&
              pdos_surf_unit(pdos_shadow_surf(s)) == 2 && pdos_shadow_surf(s)->w == 2 * pdos_shadow_logical_size(640) &&
              pdos_shadow_surf(s)->h == 2 * pdos_shadow_logical_size(480),
          "a resize keeps the unit: the new logical size doubled");
    bitmap_create(82, 512, 320);
    r.claim_key = 82;
    r.claim_unit = 1u;
    s = pdos_shadow_get(PDOS_SK_BITMAP, 82, PDOS_RS_DOS, 0);
    CHECK(s != NULL && pdos_surf_unit(pdos_shadow_surf(s)) == 1 && pdos_shadow_surf(s)->w == lw,
          "unit 1: the logical size, k 1 (DOS's reports)");
    reset_all();
}

/* MODERN-52: an owner unhooked (the map layer's move between DOS instances): its shadows freed through its on_free,
 * its claims gone; registered again, it claims again; an owner never registered: nothing */
static void test_unhook(void)
{
    Rec d1;
    Rec d2;
    PdosShadowHooks h;
    reset_all();
    memset(&d1, 0, sizeof d1);
    memset(&d2, 0, sizeof d2);
    memset(&h, 0, sizeof h);
    h.rule_sets = PDOS_RSBIT(PDOS_RS_DOS);
    h.claim = h_claim;
    h.on_free = h_free;
    d1.claim_key = 70;
    d1.claim_rs_mask = 1;
    d1.claim_res = PDOS_RES_MAP;
    d2.claim_key = 71;
    d2.claim_rs_mask = 1;
    d2.claim_res = PDOS_RES_MAP;
    CHECK(pdos_shadow_hooks("D", &h, &d1) == 0 && pdos_shadow_hooks("X", &h, &d2) == 0, "MODERN-52: two owners");
    bitmap_create(70, 64, 32);
    bitmap_create(71, 64, 32);
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 70, PDOS_RS_DOS, 0) != NULL &&
              pdos_shadow_get(PDOS_SK_BITMAP, 71, PDOS_RS_DOS, 0) != NULL && pdos_shadow_count() == 2,
          "MODERN-52: each owner's shadow");
    pdos_shadow_unhook("D");
    CHECK(d1.frees == 1 && d2.frees == 0 && pdos_shadow_find(PDOS_SK_BITMAP, 70, PDOS_RS_DOS) == NULL &&
              pdos_shadow_find(PDOS_SK_BITMAP, 71, PDOS_RS_DOS) != NULL && pdos_shadow_count() == 1,
          "MODERN-52: unhooked: its shadow freed through its on_free, the other owner's kept");
    CHECK(pdos_shadow_get(PDOS_SK_BITMAP, 70, PDOS_RS_DOS, 0) == NULL && d1.claims == 2,
          "MODERN-52: and it is asked no more");
    pdos_shadow_unhook("none");
    CHECK(pdos_shadow_count() == 1, "MODERN-52: an owner never registered: nothing");
    CHECK(pdos_shadow_hooks("D", &h, &d1) == 0 && pdos_shadow_get(PDOS_SK_BITMAP, 70, PDOS_RS_DOS, 0) != NULL &&
              d1.claims == 3,
          "MODERN-52: registered again, it claims again");
    reset_all();
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    test_mapping();
    test_bitmaps();
    test_unexplained();
    test_copy();
    test_window_and_n();
    test_n_binding();                   /* extension D5a */
    test_owners();
    test_rule_sets();
    test_macros();
    test_nesting();
    test_review_s6_s7_s9();
    test_callsite_filter();
    test_bits_and_rebind();
    test_limits();
    test_external();
    test_lost_exit();
    test_window_bracket_changed();
    test_drop_per_rule_set();
    test_d6a();                         /* extension D6a */
    test_d7b_decline();                 /* extension D7b */
    test_p98_unit();                    /* OPT-GFX-PC98-05 */
    test_unhook();                      /* MODERN-52 */
    pdos_shadow_set_query(NULL);
    reset_all();
    return pdos_check_finish("test_pdos_shadow");
}
