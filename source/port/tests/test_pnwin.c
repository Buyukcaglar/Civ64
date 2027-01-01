/*
 * test_pnwin.c - the OS native windows subtype's portable rules (present/pnwin.h; OPT-DISPLAY-NATIVE-WINDOWS-01..03,
 * docs/native-windows-record.md): the chrome classes of Win16 styles, the identity plan (kept, made, destroyed; a
 * recycled handle with a new serial never keeps an old host window; a chrome change makes a new one; too many
 * refused), the covered parts of a body, the frame-to-view rectangles and their inverse point under the integer and
 * the fit layouts, the admission without and with a view, and the snapshot refused outside the observer's guard.
 *
 * Usage: test_pnwin <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/pnwin.h"
#include "../platform/w16/vm.h"                /* CIV_OBSERVER */
#include "../present/present.h"
#include "../present/profile.h"
#include "../present/input.h"
#include "pdos_check.h"

#if CIV_OBSERVER
/* NW-09: a stand-in graphics profile (DOS, SNES, Amiga, Atari ST slots) whose frame size and input frame a check sets */
static PresentFrame g_fake;
static uint8_t g_fake_in;
static int fake_available(const char **reason)
{
    (void)reason;
    return 1;
}
static void fake_reset(void)
{
}
static int fake_shows(void)
{
    return 0;
}
static const PresentFrame *fake_frame(PresentRect *d)
{
    *d = g_fake.damage;
    memset(&g_fake.damage, 0, sizeof g_fake.damage);
    return &g_fake;
}
static const PresentFrame *fake_peek(void)
{
    return &g_fake;
}
static int fake_cursor(PresentCursor *out, int *changed)
{
    (void)out;
    *changed = 0;
    return 0;
}
static uint8_t fake_input(void)
{
    return g_fake_in;
}
static const PresentProfile fake_profile = {
    "fake", fake_available, fake_reset, NULL, NULL, NULL, NULL, fake_shows, fake_frame, fake_peek, fake_cursor, NULL,
    fake_input, NULL, NULL
};

/* NW-09: profile `id` (the stand-in) visible with a w x h frame and input frame `in`: pnwin_admit then */
static int admit_as(int id, int32_t w, int32_t h, uint8_t in)
{
    const char *why = NULL;
    int r;
    present_frame_free(&g_fake);
    present_frame_init(&g_fake, w, h);
    g_fake_in = in;
    present_profile_register(id, &fake_profile);
    if (present_start_profile(id, &why) != 0) {
        return -100;
    }
    r = pnwin_admit();
    (void)present_start_profile(PRESENT_PROFILE_WINDOWS, &why);
    present_profile_register(id, NULL);
    return r;
}
#endif

static PNWinEntry win(uint16_t h16, uint32_t serial, int chrome)
{
    PNWinEntry e;
    memset(&e, 0, sizeof e);
    e.kind = PNWIN_KIND_WINDOW;
    e.h16 = h16;
    e.serial = serial;
    e.chrome = (uint8_t)chrome;
    e.shown = 1;
    e.vis_all = 1;
    return e;
}

static PresentRect rc(int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect x;
    x.l = l;
    x.t = t;
    x.r = r;
    x.b = b;
    return x;
}

static int64_t area(const PresentRect *r, int n)
{
    int64_t a = 0;
    int i;
    for (i = 0; i < n; i++) {
        a += (int64_t)(r[i].r - r[i].l) * (r[i].b - r[i].t);
    }
    return a;
}

/* slots from a snapshot as a back end keeps them after applying it (entry i in slot i) */
static void slots_from(const PNWinSnap *s, PNWinKey *k)
{
    int i;
    memset(k, 0, sizeof(PNWinKey) * PNWIN_MAX);
    for (i = 0; i < s->n; i++) {
        k[i].used = 1;
        k[i].kind = s->e[i].kind;
        k[i].chrome = s->e[i].chrome;
        k[i].h16 = s->e[i].h16;
        k[i].serial = s->e[i].serial;
    }
}

/* every client pixel of a host window maps to a frame point inside its body, the same point as the stage's pixel
 * there; and every body point's own view pixels map back to it (integer layouts) */
static int inverse_agrees(const PresentLayout *L, const PresentRect *body, int exact)
{
    PresentRect v;
    int32_t cx;
    int32_t cy;
    pnwin_view_rect(L, body, &v);
    if (present_rect_empty(&v)) {
        return 0;
    }
    for (cy = 0; cy < v.b - v.t; cy++) {
        for (cx = 0; cx < v.r - v.l; cx++) {
            int32_t lx;
            int32_t ly;
            int32_t sx;
            int32_t sy;
            if (!pnwin_point(L, &v, cx, cy, &lx, &ly) || lx < body->l || lx >= body->r || ly < body->t ||
                ly >= body->b) {
                return 0;
            }
            (void)present_map_point(L, v.l + cx, v.t + cy, &sx, &sy);
            if (sx != lx || sy != ly) {
                return 0;
            }
        }
    }
    if (exact) {
        int32_t x;
        int32_t y;
        for (y = body->t; y < body->b; y += 7) {
            for (x = body->l; x < body->r; x += 5) {
                PresentRect one = rc(x, y, x + 1, y + 1);
                PresentRect pv;
                int32_t lx;
                int32_t ly;
                pnwin_view_rect(L, &one, &pv);
                if (present_rect_empty(&pv) || !pnwin_point(L, &v, pv.l - v.l, pv.t - v.t, &lx, &ly) || lx != x ||
                    ly != y) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    static PNWinSnap s;
    static PNWinSnap s2;
    PNWinKey keys[PNWIN_MAX];
    PNWinPlan p;
    PresentLayout L;
    PresentRect body;
    PresentRect v;
    PresentRect cov[16];
    PNWinEntry e;
    int n;
    int i;
    (void)argc;
    (void)argv;

    /* ---- the chrome classes (01) ---- */
    CHECK(pnwin_chrome(0x02FF0000u, 0u) == PNWIN_CHROME_CAPTION, "the map window (0x02FF0000): a native caption");
    CHECK(pnwin_chrome(PNWIN_WS_POPUP | PNWIN_WS_CAPTION | PNWIN_WS_SYSMENU, 0u) == PNWIN_CHROME_CAPTION,
          "a dialog with a caption");
    CHECK(pnwin_chrome(PNWIN_WS_POPUP | PNWIN_WS_DLGFRAME, 0u) == PNWIN_CHROME_DIALOG &&
              pnwin_chrome(PNWIN_WS_POPUP, PNWIN_WS_EX_DLGMODALFRAME) == PNWIN_CHROME_DIALOG,
          "a dialog frame without a caption");
    CHECK(pnwin_chrome(PNWIN_WS_POPUP | PNWIN_WS_BORDER, 0u) == PNWIN_CHROME_BORDER &&
              pnwin_chrome(PNWIN_WS_POPUP | PNWIN_WS_THICKFRAME, 0u) == PNWIN_CHROME_BORDER,
          "a border or a sizing frame alone");
    CHECK(pnwin_chrome(PNWIN_WS_POPUP, 0u) == PNWIN_CHROME_NONE, "a plain popup: no frame");

    /* ---- the identity plan (01/02) ---- */
    memset(&s, 0, sizeof s);
    s.n = 3;
    s.e[0] = win(0x10, 1, PNWIN_CHROME_CAPTION);
    s.e[1] = win(0x12, 2, PNWIN_CHROME_NONE);
    s.e[2] = win(0x14, 3, PNWIN_CHROME_DIALOG);
    memset(keys, 0, sizeof keys);
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s, &p) == 0 && p.ncreate == 3 && p.ndestroy == 0 && p.slot_of[0] == -1 &&
              p.create[0] == 0 && p.create[2] == 2 && p.free_after == PNWIN_MAX,
          "no host window yet: three made, in the snapshot's order");
    slots_from(&s, keys);
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s, &p) == 0 && p.ncreate == 0 && p.ndestroy == 0 && p.slot_of[0] == 0 &&
              p.slot_of[1] == 1 && p.slot_of[2] == 2,
          "the same windows: every host window kept");
    s2 = s;
    s2.e[0] = s.e[2];                          /* z-order changed: identities kept */
    s2.e[2] = s.e[0];
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ncreate == 0 && p.ndestroy == 0 && p.slot_of[0] == 2 &&
              p.slot_of[2] == 0,
          "a new order: the same host windows, re-ordered");
    s2 = s;
    s2.e[1].serial = 9;                        /* 0x12 freed and given to a new window */
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ndestroy == 1 && p.destroy[0] == 1 && p.ncreate == 1 &&
              p.create[0] == 1 && p.slot_of[1] == -1 && p.slot_of[0] == 0,
          "a recycled handle (new serial): the old host window destroyed, a new one made, never the old one kept");
    s2 = s;
    s2.e[2].chrome = PNWIN_CHROME_CAPTION;     /* SetWindowLong gave it a caption */
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ndestroy == 1 && p.destroy[0] == 2 && p.ncreate == 1 &&
              p.create[0] == 2,
          "a chrome change: a new host window of the new class");
    s2 = s;
    s2.n = 1;                                  /* two Win16 windows destroyed */
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ndestroy == 2 && p.destroy[0] == 1 && p.destroy[1] == 2 &&
              p.ncreate == 0,
          "Win16 windows gone: their host windows destroyed");
    s2 = s;
    s2.e[0].kind = PNWIN_KIND_MENU;            /* a float with the same numbers is not the window */
    s2.e[0].h16 = 0;
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ndestroy == 1 && p.ncreate == 1, "a float is its own key");
    s2 = s;
    s2.n = 4;
    s2.e[3] = s.e[1];                          /* the same key twice: one kept, the other made anew */
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.slot_of[1] == 1 && p.slot_of[3] == -1 && p.ncreate == 1,
          "a key twice: the first kept, the second made");
    /* full: every slot used by other identities, more needed than can be freed */
    memset(&s2, 0, sizeof s2);
    s2.n = PNWIN_MAX;
    for (i = 0; i < PNWIN_MAX; i++) {
        s2.e[i] = win((uint16_t)(0x100 + 2 * i), (uint32_t)(100 + i), PNWIN_CHROME_NONE);
    }
    slots_from(&s2, keys);
    s2.e[5].serial = 999;
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == 0 && p.ndestroy == 1 && p.ncreate == 1 && p.free_after == 1,
          "full: a recycled identity's slot freed first, then used");
    CHECK(pnwin_plan(keys, PNWIN_MAX + 1, &s2, &p) == -1, "more slots than the plan holds: refused");
    keys[7].used = 1;
    s2.n = PNWIN_MAX + 1;
    CHECK(pnwin_plan(keys, PNWIN_MAX, &s2, &p) == -1, "more entries than kept: refused");

    /* ---- the covered parts (03) ---- */
    e = win(0x20, 1, PNWIN_CHROME_CAPTION);
    e.body = rc(100, 100, 300, 250);
    CHECK(pnwin_covered(&e, cov, 16) == 0, "all visible: nothing covered");
    e.vis_all = 0;
    e.nvis = 2;
    e.vis[0] = rc(100, 100, 300, 180);         /* the top part */
    e.vis[1] = rc(100, 180, 200, 250);         /* the bottom left */
    n = pnwin_covered(&e, cov, 16);
    CHECK(n == 1 && cov[0].l == 200 && cov[0].t == 180 && cov[0].r == 300 && cov[0].b == 250,
          "a window over the bottom right: that part covered (%d)", n);
    e.nvis = 1;
    e.vis[0] = rc(150, 130, 250, 200);         /* a hole of the visible in the middle */
    n = pnwin_covered(&e, cov, 16);
    CHECK(n == 4 && area(cov, n) == 200 * 150 - 100 * 70, "only a middle part visible: the ring covered (%d)", n);
    CHECK(pnwin_covered(&e, cov, 3) == -1, "more parts than room: -1 (nothing drawn black)");
    e.nvis = 0;
    n = pnwin_covered(&e, cov, 16);
    CHECK(n == 1 && cov[0].l == 100 && cov[0].b == 250, "nothing visible: the whole body covered");

    /* ---- the frame-to-view rectangles and the inverse point (03; the input bridge's transform for 04) ---- */
    present_layout_compute(&L, 1280, 960, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    body = rc(171, 40, 600, 467);
    pnwin_view_rect(&L, &body, &v);
    CHECK(L.kx == 2 && v.l == L.ox + 342 && v.t == L.oy + 80 && v.r == L.ox + 1200 && v.b == L.oy + 934,
          "integer 2x: the body's view rectangle is its frame rectangle times 2 (%d %d %d %d)", (int)v.l, (int)v.t,
          (int)v.r, (int)v.b);
    CHECK(inverse_agrees(&L, &body, 1), "integer 2x: every client pixel maps back into the body, as the stage's");
    present_layout_compute(&L, 1000, 700, 640, 480, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
    body = rc(10, 20, 330, 220);
    CHECK(inverse_agrees(&L, &body, 0), "fit (nearest): every client pixel maps back into the body, as the stage's");
    present_layout_compute(&L, 1000, 700, 640, 480, PRESENT_FIT, PRESENT_SHARP, PRESENT_SQUARE);
    CHECK(inverse_agrees(&L, &body, 0), "fit (sharp): only pixels wholly inside the body, mapping back into it");
    {
        PresentRect cover;
        pnwin_view_rect(&L, &body, &v);
        pnwin_view_cover(&L, &body, &cover);
        CHECK(cover.l <= v.l && cover.t <= v.t && cover.r >= v.r && cover.b >= v.b,
              "the stage's cover holds the client's view rectangle");
    }
    present_layout_compute(&L, 1280, 960, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
    body = rc(-50, 400, 100, 530);             /* partly off the virtual screen */
    pnwin_view_rect(&L, &body, &v);
    CHECK(v.l == L.ox && v.t == L.oy + 800 && v.r == L.ox + 200 && v.b == L.oy + 960,
          "a body partly off the screen: only its pixels on the image");
    body = rc(700, 500, 800, 600);
    pnwin_view_rect(&L, &body, &v);
    CHECK(present_rect_empty(&v), "a body wholly off the screen: empty (the host window hidden)");

    /* ---- OPT-DISPLAY-NATIVE-WINDOWS-04/05: the frame parts, their anchors, the hit codes, frame to view ---- */
    {
        PresentRect parts[PNWIN_PARTS];
        PresentRect wr = rc(100, 50, 400, 300);
        PresentRect inner = rc(104, 54, 396, 296);
        PresentRect cap = rc(104, 54, 396, 73);
        PresentRect sys = rc(104, 54, 122, 72);
        PresentRect mn = rc(360, 54, 378, 72);
        PresentRect mx = rc(378, 54, 396, 72);
        PresentRect vis[2];
        int32_t x = 0;
        int32_t y = 0;
        int k;
        int ok = 1;
        pnwin_parts(&wr, &inner, &cap, &sys, &mn, &mx, 0, parts);
        for (k = PNWIN_PART_LEFT; k < PNWIN_PARTS; k++) {
            ok &= present_rect_empty(&parts[k]);
        }
        CHECK(ok && parts[PNWIN_PART_CAPTION].l == 104 && parts[PNWIN_PART_SYSMENU].r == 122 &&
                  parts[PNWIN_PART_MAXIMIZE].l == 378,
              "parts: the caption and its boxes; not sizable: no sizing borders");
        pnwin_parts(&wr, &inner, &cap, &sys, &mn, &mx, 1, parts);
        CHECK(parts[PNWIN_PART_TOPLEFT].l == 100 && parts[PNWIN_PART_TOPLEFT].r == 118 &&
                  parts[PNWIN_PART_TOPLEFT].b == 54 && parts[PNWIN_PART_TOP].l == 118 && parts[PNWIN_PART_TOP].r == 382 &&
                  parts[PNWIN_PART_BOTTOMRIGHT].l == 382 && parts[PNWIN_PART_BOTTOMRIGHT].t == 296 &&
                  parts[PNWIN_PART_LEFT].l == 100 && parts[PNWIN_PART_LEFT].r == 104 && parts[PNWIN_PART_LEFT].t == 68 &&
                  parts[PNWIN_PART_LEFT].b == 282 && parts[PNWIN_PART_RIGHT].l == 396,
              "parts: a sizable window's eight borders, the corners SM_CXSIZE (18) long, as w16's hit test");
        CHECK(pnwin_anchor(&cap, NULL, 0, 1, &x, &y) && x == 250 && y == 63, "anchor: all visible: the centre");
        vis[0] = rc(0, 0, 150, 480);
        vis[1] = rc(300, 0, 640, 60);
        CHECK(pnwin_anchor(&cap, vis, 2, 0, &x, &y) && x == 127 && y == 63,
              "anchor: the largest visible piece's centre (%d %d)", (int)x, (int)y);
        vis[0] = rc(0, 0, 50, 50);
        CHECK(!pnwin_anchor(&cap, vis, 1, 0, &x, &y), "anchor: nothing of it visible: none");
        CHECK(!pnwin_anchor(&parts[PNWIN_PART_CAPTION], vis, 0, 0, &x, &y), "anchor: no visible rectangles: none");
        CHECK(pnwin_part_of_hit(2) == PNWIN_PART_CAPTION && pnwin_part_of_hit(3) == PNWIN_PART_SYSMENU &&
                  pnwin_part_of_hit(8) == PNWIN_PART_MINIMIZE && pnwin_part_of_hit(9) == PNWIN_PART_MAXIMIZE &&
                  pnwin_part_of_hit(10) == PNWIN_PART_LEFT && pnwin_part_of_hit(17) == PNWIN_PART_BOTTOMRIGHT &&
                  pnwin_part_of_hit(1) == -1 && pnwin_part_of_hit(18) == -1 && pnwin_part_of_hit(20) == -1,
              "hit codes: caption, boxes, the eight borders; client, border, close: none");
        {
            int32_t vx;
            int32_t vy;
            int32_t lx;
            int32_t ly;
            int exact = 1;
            static const int fits[3] = {0, 1, 2};
            int f;
            for (f = 0; f < 3; f++) {
                if (fits[f] == 0) {
                    present_layout_compute(&L, 1280, 960, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
                } else if (fits[f] == 1) {
                    present_layout_compute(&L, 1000, 700, 640, 480, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
                } else {
                    present_layout_compute(&L, 500, 380, 640, 480, PRESENT_FIT, PRESENT_NEAREST, PRESENT_SQUARE);
                }
                for (y = 0; y < 480; y += 37) {
                    for (x = 0; x < 640; x += 41) {
                        int r = pnwin_view_point(&L, x, y, &vx, &vy);
                        if (fits[f] < 2) {
                            exact &= r == 1 && present_map_point(&L, vx, vy, &lx, &ly) && lx == x && ly == y;
                        } else {
                            exact &= r == 1 || r == 2;   /* scaled down: some frame pixels have no pixel of their own */
                        }
                    }
                }
                CHECK(exact, "frame to view: every point maps back to itself (layout %d)", f);
            }
            present_layout_compute(&L, 1280, 960, 640, 480, PRESENT_INTEGER, PRESENT_NEAREST, PRESENT_SQUARE);
            CHECK(pnwin_view_point(&L, 700, 10, &vx, &vy) == 0, "frame to view: off the frame: none");
        }
    }

    /* ---- NW-08: the map window, the bands, the native scroll bar's parts ---- */
    memset(&s, 0, sizeof s);
    s.n = 4;
    s.e[0] = win(0x40, 1, PNWIN_CHROME_CAPTION);
    (void)strcpy(s.e[0].cls, "WdwSmMap");
    s.e[1] = win(0x42, 2, PNWIN_CHROME_CAPTION);
    (void)strcpy(s.e[1].cls, "CIV");
    s.e[1].minimized = 1;
    s.e[1].shown = 0;
    s.e[2] = win(0x44, 3, PNWIN_CHROME_CAPTION);
    (void)strcpy(s.e[2].cls, "CIV");
    s.e[3] = win(0x46, 4, PNWIN_CHROME_NONE);
    s.e[3].kind = PNWIN_KIND_MENU;
    (void)strcpy(s.e[3].cls, "CIV");
    CHECK(pnwin_main(&s) == 2, "the map window: the first shown, not minimized, window of class CIV (%d)",
          pnwin_main(&s));
    s.n = 2;
    CHECK(pnwin_main(&s) == -1, "none shown: none");
    {
        PNWinBand b[4];
        PresentRect cover = rc(96, 37, 404, 304);
        PresentRect bv = rc(100, 60, 400, 300);
        int nb = pnwin_bands(&cover, &bv, 640, 480, b);
        int64_t sum = 0;
        int k;
        for (k = 0; k < nb; k++) {
            sum += area(&b[k].r, 1);
        }
        CHECK(nb == 4 && sum == area(&cover, 1) - area(&bv, 1),
              "the bands: four pieces, exactly the cover less the body (%d, %lld)", nb, (long long)sum);
        CHECK(b[0].vert && b[0].r.t == 37 && b[0].r.b == 60 && b[0].r.l == 96 && b[0].r.r == 404 && b[0].src == 36,
              "the top piece with the corners: the row just above the cover");
        CHECK(b[1].vert && b[1].r.t == 300 && b[1].r.b == 304 && b[1].src == 304, "the bottom: the row below");
        CHECK(!b[2].vert && b[2].r.l == 96 && b[2].r.r == 100 && b[2].r.t == 60 && b[2].r.b == 300 && b[2].src == 95,
              "the left: the column to its left");
        CHECK(!b[3].vert && b[3].r.l == 400 && b[3].r.r == 404 && b[3].src == 404, "the right: the column to its right");
        cover = rc(0, 0, 166, 127);
        bv = rc(4, 23, 162, 123);
        nb = pnwin_bands(&cover, &bv, 640, 480, b);
        CHECK(nb == 4 && b[0].src == 23 && b[2].src == 4 && b[1].src == 127 && b[3].src == 166,
              "at the image's edge: the body's own edge line (top %d, left %d)", (int)b[0].src, (int)b[2].src);
        sum = 0;
        for (k = 0; k < nb; k++) {
            sum += area(&b[k].r, 1);
        }
        CHECK(b[0].r.l == 0 && b[0].r.r == 162 && b[3].r.t == 0 && b[3].r.b == 123 && b[2].r.t == 23 &&
                  sum == area(&cover, 1) - area(&bv, 1),
              "and its top-right corner the right piece's (the picture to its right, not the edge row's border "
              "pixels); the left corner stays the top's (its left line is off the image too)");
        cover = rc(600, 400, 700, 500);
        bv = rc(604, 423, 696, 496);
        nb = pnwin_bands(&cover, &bv, 640, 480, b);
        sum = 0;
        for (k = 0; k < nb; k++) {
            sum += area(&b[k].r, 1);
            CHECK(b[k].r.r <= 640 && b[k].r.b <= 480, "clipped to the image");
        }
        CHECK(nb == 2 && sum == 40 * 23 + 4 * 57, "past the image: only the pieces on it (%d, %lld)", nb, (long long)sum);
        bv = rc(0, 0, 0, 0);
        CHECK(pnwin_bands(&cover, &bv, 640, 480, b) == 0, "no body on the image: no band");
    }
    CHECK(pnwin_sb_part(0, 300, 17, 17, 40) == PNWIN_SB_LINEUP && pnwin_sb_part(16, 300, 17, 17, 40) == PNWIN_SB_LINEUP &&
              pnwin_sb_part(17, 300, 17, 17, 40) == PNWIN_SB_THUMBTRACK &&
              pnwin_sb_part(39, 300, 17, 17, 40) == PNWIN_SB_THUMBTRACK &&
              pnwin_sb_part(40, 300, 17, 17, 40) == PNWIN_SB_PAGEDOWN &&
              pnwin_sb_part(283, 300, 17, 17, 40) == PNWIN_SB_LINEDOWN &&
              pnwin_sb_part(299, 300, 17, 17, 40) == PNWIN_SB_LINEDOWN,
          "the bar's parts: the arrows, the thumb, the track below it");
    CHECK(pnwin_sb_part(20, 300, 17, 100, 140) == PNWIN_SB_PAGEUP && pnwin_sb_part(300, 300, 17, 17, 40) == -1 &&
              pnwin_sb_part(-1, 300, 17, 17, 40) == -1 && pnwin_sb_part(100, 300, 17, 0, 0) == -1 &&
              pnwin_sb_part(5, 300, 17, 0, 0) == PNWIN_SB_LINEUP && pnwin_sb_part(10, 20, 17, 0, 0) == PNWIN_SB_LINEDOWN,
          "the track above the thumb; outside the bar; no thumb: the track takes nothing; a short bar's arrows");
    CHECK(pnwin_sb_thumb_pos(17, 300, 17, 30, 0, 1960) == 0 && pnwin_sb_thumb_pos(253, 300, 17, 30, 0, 1960) == 1960 &&
              pnwin_sb_thumb_pos(135, 300, 17, 30, 0, 1960) == 980 && pnwin_sb_thumb_pos(0, 300, 17, 30, 0, 1960) == 0 &&
              pnwin_sb_thumb_pos(400, 300, 17, 30, 0, 1960) == 1960 &&
              pnwin_sb_thumb_pos(135, 300, 17, 30, 10, 10) == 10 && pnwin_sb_thumb_pos(18, 300, 17, 30, -5, 231) == -4,
          "the dragged thumb's position: linear over its travel, rounded, clamped (%d)",
          (int)pnwin_sb_thumb_pos(135, 300, 17, 30, 0, 1960));

    /* ---- NW-09: the magnetic edges ---- */
    {
        PNWinSnapTarget t[4];
        PresentRect m;
        int32_t dx;
        int32_t dy;
        int got;
        t[0].r = rc(1000, 300, 1200, 500);     /* another window */
        t[0].kind = PNWIN_SNAP_WINDOW;
        t[1].r = rc(500, 200, 1700, 1000);     /* the play area */
        t[1].kind = PNWIN_SNAP_INSIDE;
        t[2].r = rc(499, 150, 1701, 1001);     /* the host's visible frame */
        t[2].kind = PNWIN_SNAP_OUTSIDE;
        m = rc(800, 350, 993, 450);            /* 7 left of the window, overlapping it vertically */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 1, 10, &dx, &dy);
        CHECK(got == PNWIN_EDGE_R && dx == 7 && dy == 0, "move: the right edge meets the window's left edge (%d %d %d)",
              got, (int)dx, (int)dy);
        m = rc(800, 350, 989, 450);
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 1, 10, &dx, &dy);
        CHECK(got == 0 && dx == 0 && dy == 0, "11 pixels away: no snap at a threshold of 10");
        m = rc(800, 520, 990, 600);            /* below it, 20 down: too far along y for a side contact */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 1, 10, &dx, &dy);
        CHECK(got == 0, "beside it only after 20 pixels along the other axis: no snap (%d)", got);
        m = rc(1004, 506, 1150, 600);          /* just below it: the top meets its bottom, the left aligns */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 1, 10, &dx, &dy);
        CHECK(got == (PNWIN_EDGE_T | PNWIN_EDGE_L) && dy == -6 && dx == -4,
              "below it: the top on its bottom, the left aligned with its left (%d %d %d)", got, (int)dx, (int)dy);
        m = rc(505, 600, 700, 700);            /* inside the play area near its left */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 3, 10, &dx, &dy);
        CHECK(got == PNWIN_EDGE_L && dx == -5 && dy == 0, "inside: the left edge on the play area's left (%d %d)", got,
              (int)dx);
        m = rc(1500, 991, 1695, 999);          /* inside near the bottom-right corner */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 3, 10, &dx, &dy);
        CHECK(got == (PNWIN_EDGE_R | PNWIN_EDGE_B) && dx == 5 && dy == 1, "inside: the bottom-right corner (%d %d %d)",
              got, (int)dx, (int)dy);
        m = rc(300, 400, 495, 500);            /* outside, left of the host */
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 3, 10, &dx, &dy);
        CHECK(got == PNWIN_EDGE_R && dx == 4, "outside: the right edge on the host's outer left (%d %d)", got, (int)dx);
        m = rc(800, 350, 993, 450);            /* sizing the left edge only: the right edge does not snap */
        got = pnwin_snap(&m, PNWIN_EDGE_L, t, 1, 10, &dx, &dy);
        CHECK(got == 0, "a size by the left border: the far right edge is not moved");
        got = pnwin_snap(&m, PNWIN_EDGE_R, t, 1, 10, &dx, &dy);
        CHECK(got == PNWIN_EDGE_R && dx == 7, "a size by the right border: it meets the window (%d)", (int)dx);
        m = rc(1003, 503, 1100, 600);          /* both an inside edge and the window's within reach: the nearest */
        t[3].r = rc(1000, 200, 1700, 1000);
        t[3].kind = PNWIN_SNAP_INSIDE;
        got = pnwin_snap(&m, PNWIN_EDGE_ALL, t, 4, 10, &dx, &dy);
        CHECK(got == (PNWIN_EDGE_L | PNWIN_EDGE_T) && dx == -3 && dy == -3, "the nearest edge in each axis (%d %d %d)",
              got, (int)dx, (int)dy);
        CHECK(pnwin_snap(&m, PNWIN_EDGE_ALL, t, 0, 10, &dx, &dy) == 0 && dx == 0 && dy == 0, "no target: nothing");
        CHECK(pnwin_part_edges(PNWIN_PART_CAPTION) == PNWIN_EDGE_ALL &&
                  pnwin_part_edges(PNWIN_PART_BOTTOMRIGHT) == (PNWIN_EDGE_B | PNWIN_EDGE_R) &&
                  pnwin_part_edges(PNWIN_PART_LEFT) == PNWIN_EDGE_L && pnwin_part_edges(PNWIN_PART_SYSMENU) == 0 &&
                  pnwin_part_edges(PNWIN_PART_MINIMIZE) == 0,
              "the edges a part drags");
    }
    /* ---- NW-09: the centred title ---- */
    {
        int32_t w;
        int32_t x = pnwin_title_x(100, 400, 354, 40, 10, &w);
        CHECK(x == 230 && w == 40, "centred on the bar (%d %d)", (int)x, (int)w);
        x = pnwin_title_x(100, 266, 220, 60, 10, &w);   /* a narrow window: centring would reach the buttons */
        CHECK(x == 150 && w == 60, "kept left of the buttons (%d %d)", (int)x, (int)w);
        x = pnwin_title_x(100, 200, 154, 60, 10, &w);   /* too narrow: cut */
        CHECK(x == 110 && w == 34, "too narrow: from the left margin, cut to the room (%d %d)", (int)x, (int)w);
        x = pnwin_title_x(100, 115, 110, 60, 10, &w);
        CHECK(w == 0, "no room at all: nothing (%d)", (int)w);
    }
    /* ---- FORUM-63 (N2): a full screen of the DOS or SNES graphics over the game pauses the native layout ---- */
    CHECK(pnwin_pause(PNWIN_WHY_FRAME, 1, 0x2018, 0x2018) == 1,
          "FORUM-63: a screen of the graphics' own over the filled map window: the pause");
    CHECK(pnwin_pause(PNWIN_ADMITTED, 1, 0x2018, 0x2018) == 0 && pnwin_pause(PNWIN_WHY_WINDOWLESS, 1, 0x2018, 0x2018) == 0 &&
              pnwin_pause(PNWIN_WHY_VIEW, 1, 0x2018, 0x2018) == 0 && pnwin_pause(PNWIN_WHY_PROFILE, 1, 0x2018, 0x2018) == 0,
          "FORUM-63: admitted, or not shown for another reason: no pause");
    CHECK(pnwin_pause(PNWIN_WHY_FRAME, 0, 0x2018, 0x2018) == 0,
          "FORUM-63: the Windows, Amiga and Atari ST graphics keep their own rules: no pause");
    CHECK(pnwin_pause(PNWIN_WHY_FRAME, 1, 0, 0) == 0 && pnwin_pause(PNWIN_WHY_FRAME, 1, 0, 0x2018) == 0,
          "FORUM-63: the stage is not the map window (the intro, the title, the setup): no pause");
    CHECK(pnwin_pause(PNWIN_WHY_FRAME, 1, 0x2018, 0) == 0 && pnwin_pause(PNWIN_WHY_FRAME, 1, 0x2018, 0x2030) == 0,
          "FORUM-63: the map window gone or another one (the game ended, a new one): the pause ends");
    /* ---- NW-10: the Amiga and Atari ST panels ---- */
    {
        static const uint32_t pens[PNWIN_PENS] = {0xEEEEEEu, 0x444444u, 0x000000u, 0x888888u};
        PNWinEntry pe;
        PresentLayout PL;
        PresentRect pv;
        PresentRect pb;
        uint32_t px[8];
        int32_t tw = -1;
        CHECK(pnwin_panel_entry(PNWIN_PANEL_MAP, PNWIN_LOOK_WORKBENCH, pens, &pe) == 0 && pe.kind == PNWIN_KIND_PANEL &&
                  pe.chrome == PNWIN_CHROME_CAPTION && pe.shown && pe.serial == PNWIN_PANEL_MAP &&
                  strcmp(pe.text, "World Map") == 0 && pe.body.l == 0 && pe.body.t == 8 && pe.body.r == 80 &&
                  pe.body.b == 58 && (pe.style & PNWIN_WS_SYSMENU) == 0u && !pe.sizable && pe.look == PNWIN_LOOK_WORKBENCH &&
                  pe.pens[PNWIN_PEN_LIGHT] == 0xEEEEEEu && pe.pens[PNWIN_PEN_PANEL] == 0x888888u,
              "the World Map panel: the page's (0, 8, 80, 58), captioned, no system menu, not sizable, the look");
        CHECK(pnwin_panel_entry(PNWIN_PANEL_STATUS, PNWIN_LOOK_GEM, NULL, &pe) == 0 && pe.serial == PNWIN_PANEL_STATUS &&
                  strcmp(pe.text, "Status") == 0 && pe.body.t == 58 && pe.body.b == 200 && pe.look == PNWIN_LOOK_GEM &&
                  pe.pens[PNWIN_PEN_LIGHT] == 0xFFFFFFu && pe.pens[PNWIN_PEN_BLACK] == 0u,
              "the status panel: (0, 58, 80, 200); without the page's pens neutral ones");
        CHECK(pnwin_panel_entry(3, PNWIN_LOOK_GEM, NULL, &pe) == -1, "no third panel");
        /* the page at 3x (integer), cropped so that its column 80, row 8 is the client's corner (present.c panels_lay) */
        memset(&PL, 0, sizeof L);
        present_layout_compute_k(&PL, 1200 + 240, 576 + 24, 400, 200, PRESENT_NEAREST, 3);
        PL.cw = 1200;
        PL.ch = 576;
        PL.ox = -240;
        PL.oy = -24;
        pb = rc(0, 8, 80, 58);
        pnwin_panel_view(&PL, &pb, &pv);
        CHECK(pv.l == -240 && pv.t == 0 && pv.r == 0 && pv.b == 150, "the World Map's pixels left of the client (%d %d %d %d)",
              (int)pv.l, (int)pv.t, (int)pv.r, (int)pv.b);
        pb = rc(0, 58, 80, 200);
        pnwin_panel_view(&PL, &pb, &pv);
        CHECK(pv.l == -240 && pv.t == 150 && pv.r == 0 && pv.b == 576, "the status panel's (%d %d %d %d)", (int)pv.l,
              (int)pv.t, (int)pv.r, (int)pv.b);
        pnwin_view_rect(&PL, &pb, &pv);
        CHECK(present_rect_empty(&pv), "the stage's own view rectangle has none of them (clipped to the client)");
        CHECK(pnwin_panel_title(PNWIN_LOOK_SYSTEM, "Status", 0u, 0xFFFFFFu, px, 8, 1, &tw) == 0,
              "the system look: no page font");
    }

    /* ---- admission and the snapshot ---- */
    present_reset();
    present_set_view(NULL, 0, 0);
    i = pnwin_admit();
#if CIV_OBSERVER
    CHECK(i == PNWIN_WHY_VIEW, "no view: not admitted (%d %s)", i, pnwin_why_text(i));
    {
        uint32_t *bits = (uint32_t *)calloc((size_t)1280 * 960, sizeof *bits);
        const PresentFrame *core;
        present_set_view(bits, 1280, 960);
        i = pnwin_admit();
        CHECK(i == PNWIN_ADMITTED, "the Windows graphics with a view: admitted (%d %s)", i, pnwin_why_text(i));
        /* NW-09: OS Native under every graphics style whose play screen lies on the core's screen */
        core = pwin_frame();
        CHECK(admit_as(PRESENT_PROFILE_DOS, core->w, core->h, PI_FRAME_A) == PNWIN_ADMITTED,
              "the DOS graphics' A canvas (the play screen, DOS art at the Windows windows' places): admitted");
        CHECK(admit_as(PRESENT_PROFILE_DOS, 320, 200, PI_FRAME_N) == PNWIN_WHY_FRAME,
              "the DOS graphics' N canvas (a screen of their own: the intro, a city screen): not admitted");
        CHECK(admit_as(PRESENT_PROFILE_DOS, 320, 200, PI_FRAME_A) == PNWIN_WHY_FRAME,
              "an A canvas not of the core screen's size: not admitted");
        CHECK(admit_as(PRESENT_PROFILE_SNES, core->w, core->h, PI_FRAME_WINDOWS) == PNWIN_ADMITTED,
              "the SNES graphics' play view (the core's screen in the edition's squares): admitted");
        CHECK(admit_as(PRESENT_PROFILE_SNES, 256, 224, PI_FRAME_SNES) == PNWIN_WHY_FRAME,
              "the SNES pages: not admitted");
        /* NW-10: the Amiga and Atari ST graphics are admitted only while their play page lays out for its panels'
         * host windows (present_panels_active: OS native in effect, the play or a modal view, the panels' page size) */
        CHECK(admit_as(PRESENT_PROFILE_AMIGA, core->w, core->h, PI_FRAME_AMIGA) == PNWIN_WHY_FRAME &&
                  admit_as(PRESENT_PROFILE_ATARI_ST, core->w, core->h, PI_FRAME_ATARI_ST) == PNWIN_WHY_FRAME,
              "the Amiga and Atari ST graphics, no panels' page: not admitted (the frame)");
        present_set_native_panels(1);
        CHECK(admit_as(PRESENT_PROFILE_AMIGA, core->w, core->h, PI_FRAME_AMIGA) == PNWIN_WHY_FRAME &&
                  !present_panels_active(),
              "the native windows wanted, but not the play page: not admitted, no panels");
        CHECK(pnwin_panels(&s) == -1, "no panels' page: no panels' snapshot");
        present_set_native_panels(0);
        CHECK(present_profile_visible() == PRESENT_PROFILE_WINDOWS && pnwin_admit() == PNWIN_ADMITTED,
              "back to the Windows graphics: admitted again");
        present_frame_free(&g_fake);
        CHECK(present_set_windowless(1) == 1 && pnwin_admit() == PNWIN_ADMITTED,
              "windowless play on, but no map window: the canvas does not show, admitted");
        (void)present_set_windowless(0);
        present_set_view(NULL, 0, 0);
        free(bits);
    }
#else
    CHECK(i == PNWIN_WHY_OBSERVER, "no observer: not admitted");
#endif
    memset(&s, 0x5A, sizeof s.n);
    CHECK(pnwin_read(&s) == -1, "outside the observer's guard: no snapshot");
    CHECK(pnwin_why_text(PNWIN_ADMITTED)[0] == '\0' && pnwin_why_text(PNWIN_WHY_PROFILE)[0] != '\0',
          "the reasons' texts");
    return pdos_check_finish("test_pnwin");
}
