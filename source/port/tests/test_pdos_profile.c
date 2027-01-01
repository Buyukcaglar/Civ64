/*
 * test_pdos_profile.c - the DOS graphics profile of extension D4a (present/dos/pdos_profile.c; design
 * docs/verify/ext-d1-draft-B.md 2.1, B22, B24, 7.4; extension prompt 5.2 O6, 5.5, D-2): availability,
 * reset (page-2 art, the play palette, no configuration errors), the callbacks' order (the scene
 * stack before the shadow engine for events and entry probes; at an exit the engine's leave sees the
 * returning scene row before it is popped), the N scene window, the frames (N at first, the core
 * frame as the A frame after a core present), the pointer, the input frame, and 7.4: the profile's
 * frames are the same whenever the profile was visible and however often a frame was peeked at.
 * Extension D6cF (G2): the play palette: phase 0 at WdwMapOpen's exit, one step (direction +) at each
 * CyclePaletteColors entry probe and none at its exit, steps while the Windows profile is visible and the
 * phase kept across the switches.
 * Extension D7a: the return's fade-in (pdos_fx.h) in the profile: no map-slot step while it runs, an N scene wanted
 * before its end abandons it (C.9), the profile's advance runs it to its end.
 *
 * Area C's pdos_seq_* are D4b's and not in this build; their call places are marked in the profile.
 * The streams are synthetic (tests/pdos_obs.h); the shapes and pictures are the real ones, read at
 * run time from build\dosdata (no DOS byte is held).  Usage: test_pdos_profile <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_clock.h"              /* OPT-GFX-EGA-07 */
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_cursor.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_ega.h"                /* OPT-GFX-EGA-07 */
#include "../present/dos/pdos_fx.h"                 /* extension D7a */
#include "../present/dos/pdos_obs44.h"              /* MODERN-44 */
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_scene.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes.h"
#include "../present/present.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define DLG144_RA 0x10E80067u          /* row 21: GR_DialogOpen, dialog 144 (setup pages), class N */
/* extension D5c: dialog 144's windows are the setup owner's (pdos_scn_setup.c), never page 0; the engine's own
 * N-window rules are tested on row 19's dialog 142 (the leader audience), which no D5 owner claims */
#define DLG142_RA 0x11602256u          /* row 19: GR_DialogOpen, dialog 142, class N */

/* ---- the injected queries ------------------------------------------------------------------------- */
static int32_t g_wcw = 512;
static int32_t g_wch = 320;

static int q_dc(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int q_wnd(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (hwnd == 5u) {
        *w = g_wcw;
        *h = g_wch;
        return 1;
    }
    return 0;
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

/* extension D6d: the fourth query (wnd_place) named, none, for the C99 parse's -Wextra */
static const PdosShadowQ g_queries = {q_dc, q_wnd, q_read, NULL};

/* ---- a log ------------------------------------------------------------------------------------------ */
static char g_log[16][40];
static int g_nlog;

static void note(const char *what)
{
    if (g_nlog < 16) {
        snprintf(g_log[g_nlog], sizeof g_log[g_nlog], "%s", what);
        g_nlog++;
    }
}

static void on_scene(const PdosSceneRow *r, int entered, uint64_t t_us)
{
    char b[40];
    (void)t_us;
    snprintf(b, sizeof b, "%s%d", entered ? "push" : "pop", r->row);
    note(b);
}

static int claim_win(uint8_t kind, uint16_t key, int32_t dw, int32_t dh, int rs, PdosShadowRes *res, void **sctx, void *ctx)
{
    (void)rs;
    (void)ctx;
    (void)sctx;
    if (kind == PDOS_SK_WINDOW && key == 5u) {
        res->res = PDOS_RES_LOGICAL;
        res->w = pdos_shadow_logical_size(dw);
        res->h = pdos_shadow_logical_size(dh);
        return 1;
    }
    return 0;
}

static int draw_ok(PdosShadow *s, const ObsDraw *d, void *ctx)
{
    (void)s;
    (void)d;
    (void)ctx;
    note("draw");
    return 1;
}

static void free_note(PdosShadow *s, void *ctx)
{
    (void)s;
    (void)ctx;
    note("free");
}

typedef struct Seen {
    int enter_depth, leave_depth;
    int enter_row, leave_row;
    int enters, leaves;
} Seen;

static int mt_target(const ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx)
{
    (void)p;
    (void)ctx;
    *kind = PDOS_SK_BITMAP;
    *key = 50;
    return 1;
}

static void mt_enter(const ObsProbe *p, PdosShadow *dst, int rs, void *ctx)
{
    Seen *s = ctx;
    (void)p;
    (void)dst;
    (void)rs;
    s->enters++;
    s->enter_depth = pdos_scene_depth();
    s->enter_row = pdos_scene_top() != NULL ? pdos_scene_top()->row : 0;
}

static void mt_leave(const ObsProbe *p, PdosShadow *dst, int rs, const PdosBracket *b, void *ctx)
{
    Seen *s = ctx;
    (void)p;
    (void)dst;
    (void)rs;
    (void)b;
    s->leaves++;
    s->leave_depth = pdos_scene_depth();
    s->leave_row = pdos_scene_top() != NULL ? pdos_scene_top()->row : 0;
}

static int rect_is(PresentRect r, int l, int t, int rr, int b)
{
    return r.l == l && r.t == t && r.r == rr && r.b == b;
}

static void clear_registrations(void)
{
    static const char *const names[4] = {"B", "D", "X", "Y"};
    PdosShadowHooks none;
    int i;
    memset(&none, 0, sizeof none);
    (void)pdos_shadow_macros("replay", NULL, 0);   /* extension D6b: the replay's macros (pdos_replay_reset) */
    (void)pdos_shadow_macros("aplay", NULL, 0);    /* extension D6e: the play elements' macros (pdos_aplay_reset) */
    for (i = 0; i < 4; i++) {
        (void)pdos_shadow_macros(names[i], NULL, 0);
        (void)pdos_shadow_hooks(names[i], &none, NULL);
    }
}

static void hash_frame(const PresentFrame *f, char out[65])
{
    Sha256 c;
    uint8_t dig[32];
    uint8_t hdr[8];
    static const char hex[] = "0123456789abcdef";
    int i;
    memcpy(hdr, &f->w, 4);
    memcpy(hdr + 4, &f->h, 4);
    sha256_init(&c);
    sha256_update(&c, hdr, sizeof hdr);
    sha256_update(&c, (const uint8_t *)f->px, (size_t)f->w * (size_t)f->h * 4u);
    sha256_final(&c, dig);
    for (i = 0; i < 32; i++) {
        out[2 * i] = hex[dig[i] >> 4];
        out[2 * i + 1] = hex[dig[i] & 15];
    }
    out[64] = 0;
}

static void core_present_whole(void)
{
    static uint8_t screen[640 * 480];
    static uint8_t pal[768];
    PresentRect r = {0, 0, 640, 480};
    int i;
    for (i = 0; i < 640 * 480; i++) {
        screen[i] = (uint8_t)(i % 251);
    }
    for (i = 0; i < 768; i++) {
        pal[i] = (uint8_t)(i * 7);
    }
    present_core_frame(screen, 640, 480, pal, &r);
}

/* ---- tests ------------------------------------------------------------------------------------------ */
static void test_closed(void)
{
    const char *why = NULL;
    CHECK(pdos_assets_status() != PDOS_OK, "the store is closed");
    CHECK(pdos_profile.available(&why) == 0 && why != NULL && why[0] != 0, "no store: unavailable, with a sentence");
    CHECK(strcmp(pdos_profile.name, "dos") == 0 && pdos_profile.shows_core_frame() == 0, "the profile's name; it never shows the core frame (8.4)");
}

static void test_reset(void)
{
    const char *why = NULL;
    const PdosPic *sp299 = pdos_pic(PDOS_F_SP299_PIC);
    const PdosPic *sp257 = pdos_pic(PDOS_F_SP257_PIC);
    int x;
    int y;
    int bad = 0;
    int e;
    pdos_diag_reset();
    CHECK(pdos_profile.available(&why) == 1, "the store is open: available");
    pdos_profile.reset();
    CHECK(pdos_diag_count(PDOS_DIAG_SCENE_CONFIG) == 0u && pdos_scene_config_errors() == 0 && pdos_diag_count(PDOS_DIAG_MACRO_CONFIG) == 0u,
          "reset: the scene table and the macros resolve against the observer's tables (no configuration error)");
    CHECK(pdos_scene_depth() == 0 && pdos_shadow_count() == 0 && pdos_shadow_depth() == 0, "empty scene stack, no shadow, no bracket");
    if (sp299 == NULL || sp257 == NULL || sp299->px == NULL) {
        CHECK(0, "SP299.PIC and SP257.PIC decode");
        return;
    }
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            uint8_t want = (x >= 160 && y >= 50) ? sp299->px[y * 320 + x] : 0u;
            bad += pdos_mn()->page[2].px[y * 320 + x] != want;
            bad += pdos_ma()->page[2].px[y * 320 + x] != want;
        }
    }
    CHECK(bad == 0, "O5:1484: page 2 of both machines holds SP299's rectangle (160, 50, 160 x 150) (%d differ)", bad);
    bad = 0;
    for (e = 0; e < 256; e++) {
        if (e >= sp257->m0_first && e <= sp257->m0_last) {
            int k = e - sp257->m0_first;
            bad += pdos_ma()->dac.v[e][0] != sp257->m0[3 * k] || pdos_ma()->dac.v[e][1] != sp257->m0[3 * k + 1] ||
                   pdos_ma()->dac.v[e][2] != sp257->m0[3 * k + 2];
        }
    }
    CHECK(bad == 0, "5.5: the A machine's DAC is SP257.PIC's palette");
    CHECK(pdos_play()->slot[0].count == 8 && pdos_play()->slot[1].count == 8 && pdos_play()->slot[2].count == 16,
          "and the three play slots are set up");
    CHECK(pdos_compose_kind() == PDOS_FRAME_N && pdos_profile.input_frame() == 1u, "nothing drawn yet: the N frame, input frame 1");
    {
        PresentRect d;
        const PresentFrame *f = pdos_profile.frame(&d);
        const PresentFrame *g = pdos_profile.peek();
        const uint8_t *px;
        int32_t w;
        int32_t h;
        uint8_t tab[768];
        CHECK(f->w == 320 && f->h == 200 && g == f, "frame and peek give the N frame, 320 x 200");
        CHECK(pdos_profile.indexed(&px, &w, &h, tab) == 1 && w == 320 && h == 200 && px == pdos_mn()->page[0].px, "indexed: page 0 and the DAC table");
    }
    {
        PresentCursor c;
        int changed = 0;
        int r;
        memset(&c, 0, sizeof c);
        r = pdos_profile.cursor(&c, &changed);
        CHECK(r == 1 && c.argb != NULL && c.w > 0 && c.h > 0 && changed == 1, "the torch is reported at reset");
        r = pdos_profile.cursor(&c, &changed);
        CHECK(r == 1 && changed == 0, "and not again until it changes");
        pdos_cursor_set_id(136);
        pdos_profile.advance(1000u);
        r = pdos_profile.cursor(&c, &changed);
        CHECK(r == 0 && changed == 0, "id 136: the game's own cursor (0)");
        pdos_cursor_set_id(132);
        pdos_profile.advance(2000u);
        r = pdos_profile.cursor(&c, &changed);
        CHECK(r == 1 && c.argb == NULL && changed == 1, "id 132: hidden (argb NULL), changed");
        pdos_cursor_set_id(129);
        pdos_profile.advance(3000u);
        r = pdos_profile.cursor(&c, &changed);
        CHECK(r == 1 && c.argb != NULL && changed == 1, "and the torch again");
    }
}

static void test_frames(void)
{
    PresentRect d;
    const PresentFrame *f;
    const PresentFrame *core;
    pdos_profile.reset();
    present_reset();
    core = present_core_xrgb();
    core_present_whole();
    pdos_profile.on_core_present(NULL, 640, 480, NULL, (PresentRect){0, 0, 640, 480});
    CHECK(pdos_compose_kind() == PDOS_FRAME_A && pdos_profile.input_frame() == 2u, "a core present: the A frame, input frame 2");
    f = pdos_profile.frame(&d);
    CHECK(f == core && rect_is(d, 0, 0, 640, 480), "the A frame is present_core_xrgb() itself");
    f = pdos_profile.frame(&d);
    CHECK(f == core && present_rect_empty(&d), "its damage was taken");
    pdos_profile.on_core_present(NULL, 640, 480, NULL, (PresentRect){100, 100, 2000, 2000});
    f = pdos_profile.peek();
    f = pdos_profile.frame(&d);
    CHECK(rect_is(d, 100, 100, 640, 480), "a core rectangle is clipped to the frame");
    {
        const uint8_t *px;
        int32_t w;
        int32_t h;
        uint8_t tab[768];
        CHECK(pdos_profile.indexed(&px, &w, &h, tab) == 0, "the A frame has no 8-bit form");
    }
    {
        PresentCursor c;
        int changed = 0;
        const PdosShape *torch = pdos_shape(PDOS_SH_ICON, 7);
        pdos_cursor_set_id(129);
        pdos_profile.advance(5000u);
        CHECK(pdos_profile.cursor(&c, &changed) == 1 && c.argb != NULL && changed == 1, "the pointer on the A frame is a new image");
        CHECK(torch != NULL && c.w == torch->w && c.h == torch->h,
              "the DOS size itself (UX1: the back end draws it at the Windows cursor's factors)");
    }
}

static void test_order(void)
{
    Seen seen;
    PdosMacro m[1];
    PdosShadowHooks h;
    ObsDraw dr;
    ObsEvent e;
    ObsProbe p;
    pdos_profile.reset();
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    memset(&seen, 0, sizeof seen);
    memset(m, 0, sizeof m);
    m[0].key = OBS_P_RunIntroAndTitleMenu;
    m[0].flags = PDOS_MAC_DROP;
    m[0].rule_sets = 1u;
    m[0].target = mt_target;
    m[0].enter = mt_enter;
    m[0].leave = mt_leave;
    m[0].ctx = &seen;
    CHECK(pdos_shadow_macros("B", m, 1) == 0 && pdos_shadow_macro_count() == 1, "a macro on the function of scene row 1");
    p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, 0x11E01234u, 100u);
    {
        ObsEvent bc = pdos_mkevent(OBS_BITMAP, 0, 90u);
        bc.u.bmp.hbmp = 50;
        bc.u.bmp.op = OBS_BMP_CREATE;
        bc.u.bmp.w = 640;
        bc.u.bmp.h = 480;
        pdos_profile.on_event(&bc);
    }
    pdos_profile.on_probe(&p);
    CHECK(pdos_scene_depth() == 1 && seen.enters == 1 && seen.enter_depth == 1 && seen.enter_row == 1,
          "2.1: at an entry the scene row is pushed before the engine's enter (depth %d, row %d)", seen.enter_depth, seen.enter_row);
    p.phase = OBS_EXIT;
    p.t_us = 200u;
    pdos_profile.on_probe(&p);
    CHECK(seen.leaves == 1 && seen.leave_depth == 1 && seen.leave_row == 1 && pdos_scene_depth() == 0,
          "B24: at an exit leave runs before the scene pop and sees the returning row (depth %d, row %d)", seen.leave_depth, seen.leave_row);
    /* events: the scene pops a window-bound row before the engine frees the window's shadow */
    clear_registrations();
    pdos_profile.reset();
    pdos_shadow_set_query(&g_queries);
    g_nlog = 0;
    pdos_scene_listen(on_scene);
    memset(&h, 0, sizeof h);
    h.rule_sets = 1u;
    h.claim = claim_win;
    h.on_draw = draw_ok;
    h.on_free = free_note;
    CHECK(pdos_shadow_hooks("D", &h, NULL) == 0, "an owner that claims window 5");
    p = pdos_mkprobe(OBS_P_GR_DialogOpen, OBS_ENTER, DLG142_RA, 300u);
    pdos_profile.on_probe(&p);
    e = pdos_mkevent(OBS_WND_CREATE, 5, 310u);
    pdos_profile.on_event(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, 5, 311u);
    e.u.create.tmpl = 142;
    pdos_profile.on_event(&e);
    CHECK(pdos_scene_depth() == 1 && pdos_scene_hwnd_at(0) == 5u && pdos_scene_top()->row == 19, "dialog 142 created: row 19 bound to window 5");
    dr = (ObsDraw){0};
    dr.op = OBS_OP_FILLRECT;
    dr.screen = 1u;
    dr.rect.r = 10;
    dr.rect.b = 10;
    dr.changed = dr.rect;
    e = pdos_mkevent(OBS_DRAW, 5, 320u);
    e.u.draw = &dr;
    pdos_profile.on_event(&e);
    CHECK(pdos_shadow_find(PDOS_SK_WINDOW, 5, PDOS_RS_DOS) != NULL && pdos_shadow_unexplained() == 0u, "the owner's hook explained the draw");
    e = pdos_mkevent(OBS_WND_DESTROY, 5, 330u);
    pdos_profile.on_event(&e);
    CHECK(g_nlog == 4 && strcmp(g_log[0], "push19") == 0 && strcmp(g_log[1], "draw") == 0 && strcmp(g_log[2], "pop19") == 0 &&
              strcmp(g_log[3], "free") == 0,
          "2.1: the scene stack handles an event before the engine (log: %s %s %s %s)", g_nlog > 0 ? g_log[0] : "-",
          g_nlog > 1 ? g_log[1] : "-", g_nlog > 2 ? g_log[2] : "-", g_nlog > 3 ? g_log[3] : "-");
    pdos_scene_listen(NULL);
    clear_registrations();
}

#if CIV_OBSERVER
static void test_n_window(void)
{
    ObsEvent e;
    ObsProbe p;
    ObsDraw dr;
    PdosShadow *w;
    uint32_t u0;
    pdos_profile.reset();
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    g_wcw = 512;
    g_wch = 320;
    p = pdos_mkprobe(OBS_P_GR_DialogOpen, OBS_ENTER, DLG142_RA, 400u);
    pdos_profile.on_probe(&p);
    e = pdos_mkevent(OBS_WND_CREATE, 5, 410u);
    pdos_profile.on_event(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, 5, 411u);
    e.u.create.tmpl = 142;
    pdos_profile.on_event(&e);
    dr = (ObsDraw){0};
    dr.op = OBS_OP_FILLRECT;
    dr.screen = 1u;
    dr.rect.r = 10;
    dr.rect.b = 10;
    dr.changed = dr.rect;
    e = pdos_mkevent(OBS_DRAW, 5, 420u);
    e.u.draw = &dr;
    pdos_profile.on_event(&e);
    w = pdos_shadow_find(PDOS_SK_WINDOW, 5, PDOS_RS_DOS);
    CHECK(w != NULL && pdos_shadow_surf(w) == &pdos_mn()->page[0], "7.2: the topmost N row's window is the N scene window: its shadow is page 0 of the N machine");
    e = pdos_mkevent(OBS_WND_DESTROY, 5, 430u);
    pdos_profile.on_event(&e);
    CHECK(pdos_scene_depth() == 0 && pdos_shadow_find(PDOS_SK_WINDOW, 5, PDOS_RS_DOS) == NULL, "destroyed: popped and freed");
    /* extension D5c: dialog 144 (row 21) is the setup owner's: its window's shadow is not page 0, the core's
     * drawing into it is explained */
    p = pdos_mkprobe(OBS_P_GR_DialogOpen, OBS_ENTER, DLG144_RA, 440u);
    pdos_profile.on_probe(&p);
    e = pdos_mkevent(OBS_WND_CREATE, 5, 450u);
    pdos_profile.on_event(&e);
    e = pdos_mkevent(OBS_DLG_CREATE, 5, 451u);
    e.u.create.tmpl = 144;
    pdos_profile.on_event(&e);
    u0 = pdos_shadow_unexplained();
    e = pdos_mkevent(OBS_DRAW, 5, 460u);
    e.u.draw = &dr;
    pdos_profile.on_event(&e);
    w = pdos_shadow_find(PDOS_SK_WINDOW, 5, PDOS_RS_DOS);
    CHECK(pdos_scene_depth() == 1 && pdos_scene_top()->row == 21 && w != NULL &&
              pdos_shadow_surf(w) != &pdos_mn()->page[0] && pdos_shadow_n_attached() != w &&
              pdos_shadow_unexplained() == u0,
          "D5c: dialog 144's window is the setup owner's: row 21 bound, a shadow not page 0, its drawing explained");
    e = pdos_mkevent(OBS_WND_DESTROY, 5, 470u);
    pdos_profile.on_event(&e);
    CHECK(pdos_scene_depth() == 0 && pdos_shadow_find(PDOS_SK_WINDOW, 5, PDOS_RS_DOS) == NULL, "destroyed: popped and freed");
}

/* MODERN-44: update_wover's scene serial (pdos_profile.c): with no ready N row on top the serial's decisions (wover
 * still 0, no walk) agree with the computation in the verify mode; a push, a pop and a ready change compute again; a
 * wover set from outside is computed over at the next probe, as before */
static void test_wover_serial(void)
{
    ObsProbe p;
    ObsProbe cy = pdos_mkprobe(OBS_P_CyclePaletteColors, OBS_ENTER, 0x12000010u, 0u);
    uint64_t n = 0u, d = 0u, n0;
    pdos_profile.reset();
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    present_verify_on = 1;
    obs_verify_reset();
    cy.t_us = 100u;
    pdos_profile.on_probe(&cy);                     /* the reset's stack: computed once, then the serial's */
    cy.t_us = 110u;
    pdos_profile.on_probe(&cy);
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK((PDOS_OBS44 ? n >= 1u : n == 0u) && d == 0u && pdos_compose_wover() == 0,
          "wover: an empty stack, %llu decisions of the serial compared, 0 disagreements", (unsigned long long)n);
    n0 = n;
    p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, 0x11E01234u, 120u);
    pdos_profile.on_probe(&p);                      /* row 1 pushed, not ready: computed, quiet */
    cy.t_us = 130u;
    pdos_profile.on_probe(&cy);
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK((!PDOS_OBS44 || pdos_scene_wants_n() || n > n0) && d == 0u && pdos_compose_wover() == 0,
          "wover: row 1 pushed (wants N %d): the serial's decisions agree", pdos_scene_wants_n());
    pdos_scene_set_ready(1, 1);                     /* the serial changes: a ready N row on top, computed */
    n0 = n;
    cy.t_us = 140u;
    pdos_profile.on_probe(&cy);
    cy.t_us = 150u;
    pdos_profile.on_probe(&cy);
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK(pdos_scene_wants_n() && n == n0 && d == 0u && pdos_compose_wover() == 0,
          "wover: a ready N row on top (no window): computed at every probe, no serial decision");
    pdos_compose_set_wover(1);
    cy.t_us = 160u;
    pdos_profile.on_probe(&cy);
    CHECK(pdos_compose_wover() == 0, "wover: set from outside, computed over at the next probe");
    p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_EXIT, 0x11E01234u, 170u);
    pdos_profile.on_probe(&p);                      /* popped: quiet again */
    present_verify_on = 0;
    obs_verify_reset();
    pdos_compose_set_wover(1);
    cy.t_us = 180u;
    pdos_profile.on_probe(&cy);
    CHECK(pdos_compose_wover() == 0, "wover: without the verify mode too, an outside wover is computed over");
    cy.t_us = 190u;
    pdos_profile.on_probe(&cy);
    obs_verify_counts(OBS_VFY_WOVER, &n, &d);
    CHECK(n == 0u && d == 0u && pdos_compose_wover() == 0, "wover: no comparison outside the verify mode");
}
#endif

/* ---- 7.4: the profile's frames do not depend on when it was visible ---------------------------------- */
#define NSTEP 12
static void script(int variant, int peeks, char hash_out[NSTEP][65])
{
    int step;
    int i;
    pdos_profile.reset();
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    g_wcw = 512;
    g_wch = 320;
    if (variant == 2) {
        (void)present_start_profile(PRESENT_PROFILE_DOS, NULL);
    }
    for (step = 0; step < NSTEP; step++) {
        uint64_t t = 20000u + (uint64_t)step * 30000u;
        switch (step) {
        case 0: {
            ObsProbe p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, 0x11E01234u, t);
            pdos_profile.on_probe(&p);
            pdos_scene_set_ready(1, 1);
            break;
        }
        case 1:
            pdos_dac_set(&pdos_mn()->dac, 5, 63, 10, 0);
            pdos_fill_rect(&pdos_mn()->port[0], 40, 30, 100, 60, 5u);
            pdos_compose_note_n_drawn();
            break;
        case 2:
            core_present_whole();
            break;
        case 3: {
            ObsEvent e = pdos_mkevent(OBS_WND_CREATE, 5, t);
            pdos_profile.on_event(&e);
            e = pdos_mkevent(OBS_DLG_CREATE, 5, t + 1u);
            e.u.create.tmpl = 144;
            pdos_profile.on_event(&e);
            break;
        }
        case 4:
            pdos_dac_set(&pdos_mn()->dac, 6, 0, 63, 30);
            pdos_fill_rect(&pdos_mn()->port[0], 60, 50, 30, 30, 6u);
            break;
        case 5: {
            ObsProbe p = pdos_mkprobe(OBS_P_CyclePaletteColors, OBS_ENTER, 0x12000010u, t);
            pdos_profile.on_probe(&p);
            break;
        }
        case 6:
            core_present_whole();
            pdos_compose_set_wover(1);
            break;
        case 7:
            pdos_compose_set_wover(0);
            pdos_fill_rect(&pdos_mn()->port[0], 200, 100, 50, 50, 5u);
            break;
        case 8: {
            ObsEvent e = pdos_mkevent(OBS_WND_DESTROY, 5, t);
            pdos_profile.on_event(&e);
            break;
        }
        case 9: {
            ObsProbe p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_EXIT, 0x11E01234u, t);
            pdos_profile.on_probe(&p);
            break;
        }
        default:
            break;
        }
        for (i = 0; i < peeks; i++) {
            (void)pdos_profile.peek();
        }
        if (variant == 1) {
            if (step == 2) {
                (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
            } else if (step == 7) {
                (void)present_request_profile(PRESENT_PROFILE_WINDOWS, NULL);
            } else if (step == 10) {
                (void)present_request_profile(PRESENT_PROFILE_DOS, NULL);
            }
        }
        present_tick_at(t + 5000u);
        hash_frame(pdos_profile.peek(), hash_out[step]);
    }
}

static void test_visibility_independence(void)
{
    static char a[NSTEP][65];
    static char b[NSTEP][65];
    static char c[NSTEP][65];
    static char d[NSTEP][65];
    int i;
    int ab = 0;
    int ac = 0;
    int ad = 0;
    int distinct = 0;
    script(0, 0, a);
    script(0, 3, b);
    script(1, 0, c);
    script(2, 1, d);
    for (i = 0; i < NSTEP; i++) {
        ab += strcmp(a[i], b[i]) != 0;
        ac += strcmp(a[i], c[i]) != 0;
        ad += strcmp(a[i], d[i]) != 0;
        if (i > 0) {
            distinct += strcmp(a[i], a[i - 1]) != 0;
        }
    }
    CHECK(ab == 0, "7.4: peeking never changes the frame (%d of %d steps differ)", ab, NSTEP);
    CHECK(ac == 0, "7.4: the frame is the same whether or not the profile was visible meanwhile, switched at ticks (%d differ)", ac);
    CHECK(ad == 0, "7.4: and when the profile was visible from the start (%d differ)", ad);
    CHECK(distinct >= 5, "the script's steps change the frame (%d changes)", distinct);
    present_reset();
}

/* ---- extension D6cF (G2): the play palette's steps (draft B 5.5; WdwMapOpen 1208:0AF1's exit, each
 * CyclePaletteColors 1208:22B7 entry probe; slots R:1DC4:05DD 96..103, 104..111, 112..127, direction +) ---- */
static int slots_at(int p0, int p1, int p2)
{
    const PdosPlay *pl = pdos_play();
    return pl->slot[0].pos == p0 && pl->slot[1].pos == p1 && pl->slot[2].pos == p2;
}

static void cycle_probe(int phase, uint64_t t)
{
    ObsProbe p = pdos_mkprobe(OBS_P_CyclePaletteColors, phase, 0x120801B2u, t);
    pdos_profile.on_probe(&p);
}

static void map_open(uint64_t t)
{
    ObsProbe p = pdos_mkprobe(OBS_P_WdwMapOpen, OBS_ENTER, 0x11E00100u, t);
    pdos_profile.on_probe(&p);
    p = pdos_mkprobe(OBS_P_WdwMapOpen, OBS_EXIT, 0x11E00100u, t + 1u);
    pdos_profile.on_probe(&p);
}

/* the slots' entries now equal `was` stepped n times in direction + (each entry its lower neighbour's colour) */
static int stepped_from(const PdosDac *was, int n)
{
    static const int lo[3] = {0x60, 0x68, 0x70};
    static const int cnt[3] = {8, 8, 16};
    const PdosDac *d = &pdos_ma()->dac;
    int s;
    int j;
    int c;
    for (s = 0; s < 3; s++) {
        for (j = 0; j < cnt[s]; j++) {
            int from = lo[s] + (((j - n) % cnt[s]) + cnt[s]) % cnt[s];
            for (c = 0; c < 3; c++) {
                if (d->v[lo[s] + j][c] != was->v[from][c]) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static void test_play_cycle(void)
{
    static PdosDac first;
    static PdosDac was;
    uint32_t g0;
    int i;
    pdos_profile.reset();
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    map_open(1000u);
    first = pdos_ma()->dac;
    CHECK(slots_at(0, 0, 0), "D6cF G2: phase 0 at WdwMapOpen's exit");
    /* one step at each CyclePaletteColors entry probe, none at its exit */
    g0 = pdos_ma()->dac.gen;
    cycle_probe(OBS_ENTER, 2000u);
    CHECK(slots_at(7, 7, 15) && pdos_ma()->dac.gen != g0 && stepped_from(&first, 1),
          "D6cF G2: one step at the entry probe (positions %d %d %d)", pdos_play()->slot[0].pos,
          pdos_play()->slot[1].pos, pdos_play()->slot[2].pos);
    g0 = pdos_ma()->dac.gen;
    cycle_probe(OBS_EXIT, 2001u);
    CHECK(slots_at(7, 7, 15) && pdos_ma()->dac.gen == g0 && stepped_from(&first, 1), "D6cF G2: none at the exit");
    for (i = 0; i < 4; i++) {
        cycle_probe(OBS_ENTER, 3000u + 1000u * (uint64_t)i);
        cycle_probe(OBS_EXIT, 3001u + 1000u * (uint64_t)i);
    }
    CHECK(slots_at(3, 3, 11) && stepped_from(&first, 5), "D6cF G2: five entries, five steps");
    /* WdwMapOpen's exit again: SP257.PIC's colours and phase 0 */
    map_open(8000u);
    CHECK(slots_at(0, 0, 0) && memcmp(pdos_ma()->dac.v, first.v, sizeof first.v) == 0,
          "D6cF G2: phase 0 and SP257.PIC's slots at the next WdwMapOpen exit");
    /* stepping while the Windows profile is visible; the phase kept by the switches */
    CHECK(present_request_profile(PRESENT_PROFILE_WINDOWS, NULL) == 0, "D6cF G2: the Windows profile requested");
    present_tick_at(9000u);
    CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS, "D6cF G2: the Windows profile is visible");
    cycle_probe(OBS_ENTER, 10000u);
    cycle_probe(OBS_ENTER, 11000u);
    CHECK(slots_at(6, 6, 14) && stepped_from(&first, 2), "D6cF G2: the DOS slots step while Windows is visible");
    was = pdos_ma()->dac;
    CHECK(present_request_profile(PRESENT_PROFILE_DOS, NULL) == 0, "D6cF G2: the DOS profile requested");
    present_tick_at(12000u);
    CHECK(present_profile_visible() == PRESENT_PROFILE_DOS && slots_at(6, 6, 14) &&
              memcmp(pdos_ma()->dac.v, was.v, sizeof was.v) == 0,
          "D6cF G2: after the switch to DOS the phase is the one stepped while hidden (no restart)");
    cycle_probe(OBS_ENTER, 13000u);
    CHECK(slots_at(5, 5, 13) && stepped_from(&first, 3), "D6cF G2: and the next step continues from it");
    present_reset();
}
/* ---- end of extension D6cF ---- */

/* ---- extension D7a: the return's fade-in in the profile (pdos_fx.h; decision 3, ruling 3; draft C C.9) ---- */
static void test_return_fade(void)
{
    static PdosDac target;
    static PdosDac black;
    ObsProbe p;
    uint64_t end;
    pdos_profile.reset();
    present_reset();
    present_profile_register(PRESENT_PROFILE_DOS, &pdos_profile);
    pdos_shadow_set_query(&g_queries);
    clear_registrations();
    map_open(1000u);
    target = pdos_ma()->dac;
    memset(&black, 0, sizeof black);
    pdos_dac_fill(&black, 0, 0, 0);
    /* a fade-in from black (R:0238:1B44) runs: the map slots hold (R:0238:1BFC .. 1C8E) */
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    CHECK(pdos_fx_return(&pdos_ma()->dac, NULL, 2000u) == PDOS_EXIT_1B44 && pdos_fx_return_active() &&
              memcmp(pdos_ma()->dac.v, black.v, sizeof black.v) == 0,
          "D7a: the return's fade-in starts from black");
    cycle_probe(OBS_ENTER, 2100u);
    CHECK(slots_at(0, 0, 0) && pdos_fx_return_active(), "D7a: no map-slot step while the fade runs");
    /* an N row pushed but not ready: the fade goes on; ready: the next probe abandons it (C.9) */
    p = pdos_mkprobe(OBS_P_ShowCityStatus, OBS_ENTER, 0x101C0105u, 2200u);
    pdos_profile.on_probe(&p);
    CHECK(pdos_scene_depth() == 1 && pdos_scene_top()->row == 67 && pdos_fx_return_active(),
          "D7a: row 67 pushed, not ready: the fade runs on");
    pdos_scene_set_ready(67u, 1);
    cycle_probe(OBS_EXIT, 2300u);
    CHECK(!pdos_fx_return_active() && memcmp(pdos_ma()->dac.v, target.v, sizeof target.v) == 0 &&
              pdos_fx_return_diag()->abandoned == 1u && slots_at(0, 0, 0),
          "D7a: an N scene wanted before the fade's end abandons it: the play palette at once (C.9)");
    pdos_scene_set_ready(67u, 0);
    p = pdos_mkprobe(OBS_P_ShowCityStatus, OBS_EXIT, 0x101C0105u, 2400u);
    pdos_profile.on_probe(&p);
    CHECK(pdos_scene_depth() == 0, "D7a: ShowCityStatus's exit pops row 67");
    /* the profile's advance runs the fade (TX on its own grid, M1) to the target at frame 30 */
    pdos_fx_exit_set(PDOS_EXIT_1B44);
    (void)pdos_fx_return(&pdos_ma()->dac, NULL, 3000u);
    end = pdos_fx_return_end_us();
    present_tick_at(3000u + (end - 3000u) / 2u);
    CHECK(pdos_fx_return_active() && memcmp(pdos_ma()->dac.v, target.v, sizeof target.v) != 0 &&
              memcmp(pdos_ma()->dac.v, black.v, sizeof black.v) != 0,
          "D7a: the profile's advance runs the fade (half way: between black and the target)");
    present_tick_at(end);
    CHECK(!pdos_fx_return_active() && memcmp(pdos_ma()->dac.v, target.v, sizeof target.v) == 0 &&
              pdos_fx_return_diag()->ended == 1u,
          "D7a: at frame 30 the play palette exactly, the fade ended");
    cycle_probe(OBS_ENTER, end + 1000u);
    CHECK(slots_at(7, 7, 15), "D7a: after the fade the map slots step again");
    present_reset();
}
/* ---- end of extension D7a ---- */

/* ---- extension D7d2: page 2's SP299 art again at WdwMapOpen's exit (R:01A8:0810, O5:1455 steps 3 and 4), for
 * every branch: after the intro's BIRTH1.PIC into page 2 (O2:028C) and Load a Saved Game, which runs no Birth ---- */
static void test_page2_at_play(void)
{
    const PdosPic *sp299 = pdos_pic(PDOS_F_SP299_PIC);
    int x;
    int y;
    int bad = 0;
    int kept = 0;
    pdos_profile.reset();
    if (sp299 == NULL || sp299->px == NULL) {
        CHECK(0, "D7d2: SP299.PIC decodes");
        return;
    }
    memset(pdos_mn()->page[2].px, 0xEE, 320u * 200u);   /* page 2 overwritten (the intro's BIRTH1.PIC) */
    memset(pdos_ma()->page[2].px, 0xEE, 320u * 200u);
    CHECK(pdos_mn()->box_texture == 0u, "D7d2: the box texture flag 0 before play (R:1D05:0975)");
    map_open(20000u);
    CHECK(pdos_mn()->box_texture == 1u, "D7d2: WdwMapOpen's exit: the box texture flag 1 (R:01A8:0815)");
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            int art = x >= PDOS_PAGE2_ART_X && x < PDOS_PAGE2_ART_X + PDOS_PAGE2_ART_W && y >= PDOS_PAGE2_ART_Y &&
                      y < PDOS_PAGE2_ART_Y + PDOS_PAGE2_ART_H;
            uint8_t want = art ? sp299->px[y * 320 + x] : 0xEEu;
            bad += pdos_mn()->page[2].px[y * 320 + x] != want;
            bad += pdos_ma()->page[2].px[y * 320 + x] != want;
            kept += !art && pdos_mn()->page[2].px[y * 320 + x] == 0xEEu;
        }
    }
    CHECK(bad == 0 && kept == 320 * 200 - PDOS_PAGE2_ART_W * PDOS_PAGE2_ART_H,
          "D7d2: WdwMapOpen's exit: page 2 of both machines holds SP299's (160, 50, 160 x 150) again, the rest as "
          "it was (%d differ, %d kept)", bad, kept);
    bad = 0;
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            bad += pdos_mn()->page[2].px[(100 + y) * 320 + 208 + x] != sp299->px[(100 + y) * 320 + 208 + x];
        }
    }
    CHECK(bad == 0, "D7d2: the city screen's panel texture cell (208, 100, 16 x 16) is SP299's (%d differ)", bad);
}
/* ---- end of extension D7d2 ---- */

/* ---- OPT-GFX-EGA-07: the run's driver at the profile's reset ------------------------------------------------- */
static void test_ega_driver(void)
{
    PdosGrid g;
    int x, y, e, big = 0, lit = 0;
    g.t0_us = 0u;
    pdos_profile_set_ega(1);
    pdos_profile.reset();
    CHECK(pdos_profile_ega() == 1 && pdos_ega_active() && pdos_mn()->vga == 0u && pdos_ma()->vga == 0u &&
              pdos_frame_clk() == PDOS_FRAME_CLK_EGA && pdos_frames_done(&g, 1000000u) == 60u,
          "EGA-07: the reset selects the EGA driver on both machines, and the 60 Hz frame (60 frames in a second)");
    for (y = 0; y < 200; y++) {
        for (x = 0; x < 320; x++) {
            big += pdos_mn()->page[2].px[y * 320 + x] >= 16u;
            big += pdos_ma()->page[2].px[y * 320 + x] >= 16u;
        }
    }
    for (e = 16; e < 256; e++) {
        lit += pdos_ma()->dac.v[e][0] != 0u || pdos_ma()->dac.v[e][1] != 0u || pdos_ma()->dac.v[e][2] != 0u;
    }
    CHECK(big == 0 && lit == 0, "EGA-07: page 2's art in EGA colours, no play palette: the DAC's 16..255 black (%d, %d)",
          big, lit);
    {
        /* FORUM-63: the root's map (O2:020E) on both machines from the reset on: register 5 black on the play
         * machine too (the railroads, the city walls and the terrain's shadows were magenta) */
        uint8_t reg[PDOS_EGA_REGS];
        if (pdos_ega_regs_root(reg) == 0) {
            const uint8_t (*a)[3] = pdos_ma()->dac.v;
            const uint8_t (*n)[3] = pdos_mn()->dac.v;
            CHECK(memcmp(pdos_ma()->ega_reg, reg, sizeof reg) == 0 && memcmp(pdos_mn()->ega_reg, reg, sizeof reg) == 0 &&
                      a[5][0] == 0u && a[5][1] == 0u && a[5][2] == 0u && n[5][0] == 0u && n[5][1] == 0u && n[5][2] == 0u &&
                      a[4][0] != 0u && a[13][0] != 0u,
                  "FORUM-63: the EGA reset gives both machines the root's map: colour 5 black, 4 and 13 as the BIOS's");
        }
    }
    pdos_profile_set_ega(0);
    pdos_profile.reset();
    CHECK(pdos_profile_ega() == 0 && !pdos_ega_active() && pdos_frame_clk() == PDOS_FRAME_CLK &&
              pdos_frames_done(&g, 1000000u) == 70u,
          "EGA-07: the VGA driver again at the next reset, its 70 Hz frame");
}

int main(int argc, char **argv)
{
    char dos[1100];
    char full[1100];
    if (argc < 3) {
        printf("usage: test_pdos_profile <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", argv[1]);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    test_closed();
    CHECK(hh_set_dos_source(dos) == 0 && pdos_assets_open() == PDOS_OK, "the DOS copy opens: %s", pdos_assets_message());
    pdos_shadow_set_query(&g_queries);
    test_reset();
    test_frames();
    test_order();
#if CIV_OBSERVER
    test_n_window();
    test_wover_serial();                            /* MODERN-44 */
#endif
    test_visibility_independence();
    test_play_cycle();                              /* extension D6cF (G2) */
    test_return_fade();                             /* extension D7a */
    test_page2_at_play();                           /* extension D7d2 */
    test_ega_driver();                              /* OPT-GFX-EGA-07 */
    pdos_shadow_set_query(NULL);
    clear_registrations();
    pdos_profile.reset();
    pdos_cursor_reset();
    present_reset();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    return pdos_check_finish("test_pdos_profile");
}
