/*
 * test_pdos_mouse.c - the DOS profile's mouse conversion of extension D4c1 (present/dos/pdos_mouse.c; prompt
 * 5.6 I5; design docs/verify/ext-d1-draft-C.md C.14).  The C.14.2 proofs as unit vectors: class P and W
 * (d = ceil(16 L / 10) back through PollMouseClick 1108:0169..018F and WaitForKeyOrClick 1038:0CB6..0CE2 for
 * every N-canvas coordinate, the least such d, inside the 512 x 320 client), class S (floor(1.6 L) strictly
 * inside every forward-scaled rectangle [L0, L1) of 0..320, ScaleLogicalX / Y 11E8:0D81 / 0DA8), the class-P
 * counterexample (the forward scale read back by PollMouseClick misses), the signed and unsigned back
 * conversions; under CIV_OBSERVER the w16 fixture of class C (overlapping child controls: the centre of a
 * control's whole rectangle can hit its sibling, the class-C point is delivered to the control itself),
 * class X and the client-origin classes.  Extension D4cF (review R8): class X with the client's centre
 * covered (the largest visible rectangle's centre), class C with a higher sibling of the control's parent
 * (subtracted at that level).  Headless; civ.exe from <gamedata> for the emulation's NE image
 * (as test_observer); no DOS data.
 *
 * Usage: test_pdos_mouse <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_dispatch.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../platform/w16/w16_obs.h"
#include "../present/dos/pdos_mouse.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL line %d: ", __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* ---- C.14.2: the arithmetic --------------------------------------------------------------------------- */
static void classes_p_w(void)
{
    int32_t l;
    int bad_p = 0;
    int bad_w = 0;
    int bad_min = 0;
    int32_t dmax_x = 0;
    int32_t dmax_y = 0;
    /* x: N-canvas columns 0..319, y: rows 0..199 (graphics.md 4.7: the 512 x 320 dialog client) */
    for (l = 0; l < 320; l++) {
        int32_t d = pdos_mouse_ceil16(l);
        bad_p += pdos_mouse_back_p(d) != l;
        bad_w += pdos_mouse_back_w(d) != l;
        bad_min += l > 0 && (pdos_mouse_back_p(d - 1) >= l || pdos_mouse_back_w(d - 1) >= l);
        dmax_x = d > dmax_x ? d : dmax_x;
        if (l < 200) {
            dmax_y = d > dmax_y ? d : dmax_y;
        }
    }
    CHECK(bad_p == 0, "class P: (int16)(10 d) / 16 of d = ceil(16 L / 10) is L for L = 0..319 (%d differ)", bad_p);
    CHECK(bad_w == 0, "class W: (uint16)(10 d) >> 4 of the same d is L for L = 0..319 (%d differ)", bad_w);
    CHECK(bad_min == 0, "d is the least such device coordinate: d - 1 maps below L (%d differ)", bad_min);
    CHECK(dmax_x == 511 && dmax_y == 319, "every d lies in the 512 x 320 client: x <= %d, y <= %d", dmax_x, dmax_y);
    CHECK(pdos_mouse_ceil16(0) == 0 && pdos_mouse_ceil16(1) == 2 && pdos_mouse_ceil16(5) == 8 &&
              pdos_mouse_ceil16(319) == 511 && pdos_mouse_ceil16(-1) == -1,
          "ceil16 vectors: 0 -> 0, 1 -> 2, 5 -> 8, 319 -> 511, -1 refused");
}

static void class_s(void)
{
    int32_t l0;
    int32_t l1;
    int32_t l;
    long bad = 0;
    long cases = 0;
    for (l0 = 0; l0 < 320; l0++) {
        for (l1 = l0 + 1; l1 <= 320; l1++) {
            int32_t a = pdos_mouse_scale(l0);
            int32_t b = pdos_mouse_scale(l1);
            for (l = l0; l < l1; l++) {
                int32_t d = pdos_mouse_scale(l);
                cases++;
                bad += !(d >= a && d < b);
            }
        }
    }
    CHECK(bad == 0, "class S: floor(1.6 L) lies in [floor(1.6 L0), floor(1.6 L1)) for every L of every [L0, L1) "
                    "within 0..320 (%ld cases, %ld outside)", cases, bad);
    CHECK(pdos_mouse_scale(0) == 0 && pdos_mouse_scale(1) == 1 && pdos_mouse_scale(5) == 8 &&
              pdos_mouse_scale(320) == 512 && pdos_mouse_scale(200) == 320 && pdos_mouse_scale(-3) == -1,
          "scale vectors (ScaleLogicalX / Y 11E8:0D81 / 0DA8): 1 -> 1, 5 -> 8, 320 -> 512, 200 -> 320");
}

static void counterexample(void)
{
    int32_t l;
    int miss = 0;
    int first = -1;
    int32_t d;
    int differ = 0;
    /* the forward scale is not class P's inverse: PollMouseClick reads floor(1.6 L) back as another L */
    for (l = 0; l < 320; l++) {
        if (pdos_mouse_back_p(pdos_mouse_scale(l)) != l) {
            miss++;
            if (first < 0) {
                first = (int)l;
            }
        }
    }
    CHECK(miss > 0 && first == 1 && pdos_mouse_back_p(pdos_mouse_scale(1)) == 0,
          "class P counterexample: floor(1.6 * 1) = 1 is read back as 0 (%d of 320 columns miss)", miss);
    /* the signed and unsigned back conversions agree while 10 d fits 15 bits, not beyond */
    for (d = 0; d <= 3276; d++) {
        differ += pdos_mouse_back_p(d) != pdos_mouse_back_w(d);
    }
    CHECK(differ == 0 && pdos_mouse_back_p(3277) < 0 && pdos_mouse_back_w(3277) == 2048,
          "P and W agree for d = 0..3276 (10 d < 32768); at 3277 P is negative (%d), W 2048",
          (int)pdos_mouse_back_p(3277));
    CHECK(pdos_mouse_device(PDOS_I5_P, 100) == 160 && pdos_mouse_device(PDOS_I5_W, 7) == 12 &&
              pdos_mouse_device(PDOS_I5_S, 7) == 11 && pdos_mouse_device(PDOS_I5_X, 7) == -1 &&
              pdos_mouse_device(PDOS_I5_C, 7) == -1 && pdos_mouse_device(PDOS_I5_P, -1) == -1,
          "pdos_mouse_device: P and W ceil16, S the scale, X and C none");
}

static void centres(void)
{
    static const PdosMRect r[4] = {{0, 0, 10, 10}, {20, 20, 40, 30}, {50, 0, 70, 10}, {5, 5, 5, 50}};
    int32_t x = -1;
    int32_t y = -1;
    CHECK(pdos_mouse_centre(r, 4, &x, &y) == 1 && x == 30 && y == 25,
          "the centre of the largest rectangle (20, 20, 40, 30): (30, 25)");
    CHECK(pdos_mouse_centre(r, 1, &x, &y) == 1 && x == 5 && y == 5, "one rectangle: its centre");
    {
        static const PdosMRect t[2] = {{0, 0, 4, 4}, {10, 10, 14, 14}};
        CHECK(pdos_mouse_centre(t, 2, &x, &y) == 1 && x == 2 && y == 2, "equal areas: the first");
    }
    CHECK(pdos_mouse_centre(r + 3, 1, &x, &y) == 0 && pdos_mouse_centre(r, 0, &x, &y) == 0,
          "an empty rectangle or none: no point");
    CHECK(pdos_mouse_in(r, 4, 9, 9) && !pdos_mouse_in(r, 4, 10, 9) && pdos_mouse_in(r, 4, 20, 20) &&
              !pdos_mouse_in(r, 4, 40, 25),
          "pdos_mouse_in: right and bottom exclusive");
    CHECK(pdos_mouse_class_name(PDOS_I5_C) != NULL && strcmp(pdos_mouse_class_name(PDOS_I5_NONE), "-") == 0,
          "class names");
    {
        /* the region less a window above: the four pieces around a hole, a corner, apart, covered */
        PdosMRect a[8] = {{0, 0, 100, 60}};
        PdosMRect hole = {20, 10, 40, 30};
        PdosMRect corner = {50, 30, 200, 200};
        PdosMRect all = {-5, -5, 500, 500};
        int n = pdos_mouse_sub(a, 1, 8, &hole);
        int32_t area = 0;
        int i;
        for (i = 0; i < n; i++) {
            area += (a[i].r - a[i].l) * (a[i].b - a[i].t);
        }
        CHECK(n == 4 && area == 6000 - 400 && !pdos_mouse_in(a, n, 20, 10) && !pdos_mouse_in(a, n, 39, 29) &&
                  pdos_mouse_in(a, n, 19, 10) && pdos_mouse_in(a, n, 40, 29) && pdos_mouse_in(a, n, 30, 30) &&
                  pdos_mouse_in(a, n, 30, 9),
              "pdos_mouse_sub: a hole leaves above, below, left and right (%d pieces, area %d)", n, (int)area);
        memset(a, 0, sizeof a);
        a[0].r = 100;
        a[0].b = 60;
        n = pdos_mouse_sub(a, 1, 8, &corner);
        CHECK(n == 2 && pdos_mouse_centre(a, n, &x, &y) && x == 50 && y == 15 && !pdos_mouse_in(a, n, 50, 30),
              "a corner: two pieces, the larger one's centre (%d, %d)", (int)x, (int)y);
        CHECK(pdos_mouse_sub(a, n, 8, &r[3]) == n && pdos_mouse_sub(a, n, 1, &hole) == 1 &&
                  pdos_mouse_sub(a, 1, 8, &all) == 0,
              "an empty or apart rectangle keeps all; the cap drops pieces; a covering one leaves none");
    }
}

/* ---- the w16 fixture (CIV_OBSERVER) ---------------------------------------------------------------------- */
#if CIV_OBSERVER
#define PROC_CODE 0xFF000040u
#define HINST 0x1422u
#define CLS_OFF 0x40u
#define WC_OFF 0x80u
#define MSG_OFF 0xE0u
#define TEXT_OFF 0x140u
#define S_POPUP 0x80000000u
#define S_CHILD 0x40000000u
#define S_VISIBLE 0x10000000u
#define WM_LBUTTONDOWN_ 0x0201u
#define WM_LBUTTONUP_ 0x0202u

static uint16_t g_sel;
#define BUF(off) VM_PTR(g_sel, (uint16_t)(off))

static int32_t mouse_wndproc(uint32_t ra, uint16_t hwnd, uint16_t msg, uint16_t wp, int32_t lp)
{
    int32_t r;
    (void)ra;
    r = w16_DefWindowProc(hwnd, msg, wp, lp);
    cpu.sp = (uint16_t)(cpu.sp + 10u);
    return r;
}

static void put_str(uint32_t off, const char *s)
{
    mem_write_bytes(BUF(off), s, (uint32_t)strlen(s) + 1u);
}

static uint16_t reg_class(const char *name)
{
    vptr_t wc = BUF(WC_OFF);
    put_str(CLS_OFF, name);
    mem_fill(wc, 0u, 26u);
    mem_wr32(fp_add(wc, 2u), PROC_CODE);
    mem_wr16(fp_add(wc, 10u), HINST);
    mem_wr16(fp_add(wc, 16u), 6u);
    mem_wr32(fp_add(wc, 22u), BUF(CLS_OFF));
    return w16_RegisterClass(wc);
}

static uint16_t create(const char *cls, uint32_t style, int x, int y, int w, int h, uint16_t parent, uint16_t id)
{
    put_str(CLS_OFF, cls);
    put_str(TEXT_OFF, "");
    return w16_CreateWindow(BUF(CLS_OFF), BUF(TEXT_OFF), style, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h,
                            parent, id, HINST, 0u);
}

/* a left press at the virtual-screen point (x, y) as raw input (host_sync.c's form): the window its
 * WM_LBUTTONDOWN is retrieved for (0: none), the release and anything else drained */
static uint16_t press_at(int32_t x, int32_t y)
{
    uint16_t to = 0u;
    int k;
    (void)w16_queue_post_input(0u, WM_LBUTTONDOWN_, 1u, 0u, (int16_t)x, (int16_t)y);
    (void)w16_queue_post_input(0u, WM_LBUTTONUP_, 0u, 0u, (int16_t)x, (int16_t)y);
    for (k = 0; k < 64 && w16_PeekMessage(BUF(MSG_OFF), 0u, 0u, 0u, 1u); k++) {
        if (mem_rd16(fp_add(BUF(MSG_OFF), 2u)) == WM_LBUTTONDOWN_ && to == 0u) {
            to = mem_rd16(BUF(MSG_OFF));
        }
    }
    return to;
}

static void fixture(void)
{
    uint16_t a;
    uint16_t c1;
    uint16_t c2;
    uint16_t top;
    uint16_t low;
    W16qWnd w;
    int16_t x = 0;
    int16_t y = 0;
    int32_t ox = 0;
    int32_t oy = 0;
    W16qRgn rg;
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
    CHECK(reg_class("MouseWnd") != 0u, "the fixture's class");
    a = create("MouseWnd", S_POPUP | S_VISIBLE, 20, 20, 400, 300, 0u, 0u);
    /* two overlapping controls (as the MenuZ item controls' neighbours): each one's whole rectangle
     * centre lies under the other, whichever is above */
    c1 = create("MouseWnd", S_CHILD | S_VISIBLE, 10, 10, 100, 60, a, 501u);
    c2 = create("MouseWnd", S_CHILD | S_VISIBLE, 40, 20, 100, 60, a, 502u);
    CHECK(a != 0u && c1 != 0u && c2 != 0u, "a popup and two overlapping child controls");
    top = w16q_wnd_first(a);
    low = top == c1 ? c2 : c1;
    CHECK(top == c1 || top == c2, "one control is above the other (%04X)", top);
    CHECK(w16q_wnd(low, &w) == 1, "the lower control's record");
    CHECK(press_at(w.wr.l + (w.wr.r - w.wr.l) / 2, w.wr.t + (w.wr.b - w.wr.t) / 2) == top,
          "the centre of the lower control's whole rectangle is delivered to the control above it");
    CHECK(pdos_mouse_point(PDOS_I5_C, low, 0, 0, &x, &y) == 1 && press_at(x, y) == low,
          "class C: the centre of the largest rectangle of its visible region is delivered to the lower control "
          "itself (%d, %d)", x, y);
    CHECK(pdos_mouse_point(PDOS_I5_C, top, 0, 0, &x, &y) == 1 && press_at(x, y) == top,
          "and for the control above");
    CHECK(pdos_mouse_point(PDOS_I5_C, 0x7777u, 0, 0, &x, &y) == 0 && pdos_mouse_point(PDOS_I5_C, 0u, 0, 0, &x, &y) == 0,
          "no window: no point (the caller consumes, C.14.1)");
    /* class X: the client's centre */
    CHECK(w16q_wnd(a, &w) == 1 && pdos_mouse_point(PDOS_I5_X, a, 7, 9, &x, &y) == 1 &&
              x == w.cr.l + (w.cr.r - w.cr.l) / 2 && y == w.cr.t + (w.cr.b - w.cr.t) / 2 && press_at(x, y) == a,
          "class X: the client's centre (%d, %d), delivered to the window", x, y);
    /* extension D4cF (review R8): class X's fallback and class C's subtraction at an ancestor's level */
    {
        uint16_t b;
        uint16_t pl;
        uint16_t pq;
        uint16_t c;
        int32_t cx;
        int32_t cy;
        b = create("MouseWnd", S_POPUP | S_VISIBLE, w.cr.l + 150, w.cr.t + 100, 120, 120, 0u, 0u);
        CHECK(b != 0u && press_at(x, y) == b, "R8: a popup above the client's centre takes a press there");
        CHECK(pdos_mouse_point(PDOS_I5_X, a, 0, 0, &x, &y) == 1 && press_at(x, y) == a &&
                  (x != w.cr.l + (w.cr.r - w.cr.l) / 2 || y != w.cr.t + (w.cr.b - w.cr.t) / 2),
              "R8: class X with the centre covered: the centre of the largest visible rectangle (%d, %d), "
              "delivered to the window", x, y);
        (void)w16_ShowWindow(b, 0);
        /* two panels in the popup, q above p (child windows without WS_CLIPSIBLINGS: w16 keeps q in p's
         * region; w16 links a new child below its siblings, so q is created first), a control in p under q's
         * right edge: its own level has nothing above it */
        pq = create("MouseWnd", S_CHILD | S_VISIBLE, 150, 150, 70, 120, a, 602u);
        pl = create("MouseWnd", S_CHILD | S_VISIBLE, 150, 150, 200, 120, a, 601u);
        c = create("MouseWnd", S_CHILD | S_VISIBLE, 10, 10, 100, 60, pl, 603u);
        {
            uint16_t s = w16q_wnd_first(a);
            int k = 0;
            while (s != 0u && s != pq && s != pl && k++ < 16) {
                s = w16q_wnd_next(s);
            }
            CHECK(pl != 0u && pq != 0u && c != 0u && s == pq && w16q_wnd(c, &w) == 1,
                  "R8: panel q above panel p, a control in p");
        }
        cx = w.wr.l + (w.wr.r - w.wr.l) / 2;
        cy = w.wr.t + (w.wr.b - w.wr.t) / 2;
        CHECK(press_at(cx, cy) == pq, "R8: the centre of the control's whole rectangle is delivered to q");
        CHECK(pdos_mouse_point(PDOS_I5_C, c, 0, 0, &x, &y) == 1 && press_at(x, y) == c && x >= cx,
              "R8: class C subtracts q at p's level: (%d, %d) is delivered to the control itself", x, y);
        (void)w16_ShowWindow(pq, 0);
        (void)w16_ShowWindow(pl, 0);
    }
    /* the client-origin classes: the origin plus d, inside the client's visible region */
    CHECK(w16q_wnd_client_vis(a, &ox, &oy, &rg) == 0, "the popup's client region");
    CHECK(pdos_mouse_point(PDOS_I5_P, a, 200, 150, &x, &y) == 1 && x == ox + 320 && y == oy + 240 &&
              press_at(x, y) == a,
          "class P: the origin plus (ceil(16 L / 10)) = (+320, +240), delivered to the window");
    CHECK(pdos_mouse_point(PDOS_I5_S, a, 200, 150, &x, &y) == 1 && x == ox + 320 && y == oy + 240,
          "class S: the origin plus floor(1.6 L)");
    CHECK(pdos_mouse_point(PDOS_I5_W, a, 300, 10, &x, &y) == 0,
          "a d outside the client's visible region (480 > 400): no point");
    (void)w16_ShowWindow(a, 0);
    CHECK(pdos_mouse_point(PDOS_I5_X, a, 0, 0, &x, &y) == 0 && pdos_mouse_point(PDOS_I5_C, low, 0, 0, &x, &y) == 0,
          "a hidden window: no point");
}
#endif

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 3) {
        fprintf(stderr, "usage: test_pdos_mouse <gamedata> <outdir>\n");
        return 2;
    }
    classes_p_w();
    class_s();
    counterexample();
    centres();
#if CIV_OBSERVER
    {
        static NeFile ne;
        char path[1024];
        uint8_t *data;
        uint32_t size;
        uint16_t h;
        snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
        if (hh_read_file(path, &data, &size) != 0) {
            printf("FAIL: cannot read %s\n", path);
            return 1;
        }
        vm_init();
        if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
            printf("FAIL: NE load\n");
            free(data);
            return 1;
        }
        g_sel = vm_block_alloc(0x400u, 0x40u, &h);
        disp_clear_test();
        if (disp_register_test(PROC_CODE, DC_WNDPROC, 10u, "mouse_wndproc", (DispFnGeneric)mouse_wndproc) != 0) {
            printf("FAIL: cannot register the test procedure\n");
            free(data);
            return 1;
        }
        cpu.bp = 0xC000u;
        fixture();
        disp_clear_test();
        vm_shutdown();
        free(data);
    }
#else
    (void)argv;
    CHECK(pdos_mouse_point(PDOS_I5_X, 1u, 0, 0, NULL, NULL) == 0, "CIV_OBSERVER 0: no window reads, no point");
#endif
    printf("test_pdos_mouse: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
