/*
 * test_pdos_compose.c - the N and A canvases and the frame choice of extension D4a (present/dos/
 * pdos_compose.c; design docs/verify/ext-d1-draft-B.md 6.1..6.5, 15.1): the frame kind (nothing drawn
 * yet, a ready N scene, a window over it, the A frame), damage unions, element overlays on both
 * canvases (transparent index 0, clips, 1x and 2x, element palettes), the 8-bit dump, the
 * input-frame kind, and that composing never changes what is composed (7.4: the same frames however
 * often a frame is peeked at or taken, whenever the profile was visible).  Extension D6fS-a:
 * pdos_compose_elem_set_under (a new element below the canvas's others, an existing one keeping its place);
 * pdos_compose_hold (held pixels kept while held, composed when given back; a new hold composes what changed first,
 * with the core frame pdos_compose_set_core named when none was composed yet; a composition made anew holds
 * nothing).
 *
 * OPT-GFX-PC98-05: pdos_compose_n_read2 on the PC-98 driver's N machine: the page at its own resolution, an element
 * of k 1 as 2 x 2 blocks and one of a surface of k 2 with its own pixels over it, colour 0 transparent, below an
 * element without it.
 * The scene stack is driven with synthetic probes (tests/pdos_obs.h).  No DOS byte is held.
 * Usage: test_pdos_compose <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_common.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_draw.h"
#include "../present/dos/pdos_scene.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pdos_obs.h"

#define CW 640
#define CH 480
#define INTRO_ENTRY_RA 0x11E01234u

static PresentFrame g_core;

static uint32_t core_px(int x, int y)
{
    return 0x00800000u | ((uint32_t)(x & 255) << 8) | (uint32_t)(y & 255);
}

static void make_core(void)
{
    int x;
    int y;
    present_frame_init(&g_core, CW, CH);
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            g_core.px[y * CW + x] = core_px(x, y);
        }
    }
}

/* PERF-68 (step 3): the core frame's pixels again (the tests change some) */
static void make_core_again(void)
{
    int x;
    int y;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            g_core.px[y * CW + x] = core_px(x, y);
        }
    }
}

static void hash_frame(const PresentFrame *f, const PresentRect *d, char out[65])
{
    Sha256 c;
    uint8_t dig[32];
    uint8_t hdr[24];
    static const char hex[] = "0123456789abcdef";
    int i;
    memcpy(hdr, &f->w, 4);
    memcpy(hdr + 4, &f->h, 4);
    memcpy(hdr + 8, d, 16);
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

static int rect_is(PresentRect r, int l, int t, int rr, int b)
{
    return r.l == l && r.t == t && r.r == rr && r.b == b;
}

static void fresh(void)
{
    pdos_diag_reset();
    pdos_compose_reset();
    pdos_scene_reset();
}

/* enter / leave the scene of row 1 (class N, RunIntroAndTitleMenu) */
static void enter_intro(void)
{
    ObsProbe p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_ENTER, INTRO_ENTRY_RA, 1000u);
    pdos_scene_on_probe(&p);
}

static void leave_intro(void)
{
    ObsProbe p = pdos_mkprobe(OBS_P_RunIntroAndTitleMenu, OBS_EXIT, INTRO_ENTRY_RA, 2000u);
    pdos_scene_on_probe(&p);
}

static void test_n_frame(void)
{
    PresentRect d;
    PresentRect d2;
    const PresentFrame *f;
    PdosMach *m;
    fresh();
    m = pdos_mn();
    CHECK(pdos_compose_kind() == PDOS_FRAME_N && pdos_compose_input_frame() == 1u,
          "6.3 item 1: nothing drawn yet presents the N frame");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->w == 320 && f->h == 200 && rect_is(d, 0, 0, 320, 200) && f->px[0] == 0u && f->px[319 + 199 * 320] == 0u,
          "a black 320 x 200 frame, wholly damaged at first");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(present_rect_empty(&d), "and nothing damaged afterwards");
    enter_intro();                                      /* an N scene whose renderer is ready */
    pdos_scene_set_ready(1, 1);
    pdos_dac_set(&m->dac, 5, 63, 0, 0);
    pdos_dac_set(&m->dac, 6, 0, 32, 63);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 0, 0, 320, 200), "a DAC change damages the whole frame");
    pdos_pixel(&m->port[0], 10, 10, 5u);
    pdos_pixel(&m->port[0], 11, 10, 6u);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[10 * 320 + 10] == 0x00FF0000u && f->px[10 * 320 + 11] == 0x000082FFu,
          "page 0 through the DAC and the 6-to-8 table: %06X %06X", f->px[10 * 320 + 10], f->px[10 * 320 + 11]);
    CHECK(rect_is(d, 10, 10, 12, 11), "damage is the pixels' rectangle");
    /* a recoloured entry recolours its pixels */
    pdos_dac_set(&m->dac, 5, 0, 63, 0);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[10 * 320 + 10] == 0x0000FF00u, "the palette is applied at composition");
    /* peek keeps the damage, frame takes it */
    pdos_fill_rect(&m->port[0], 100, 100, 4, 4, 5u);
    f = pdos_compose_peek(&g_core);
    (void)pdos_compose_peek(&g_core);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 100, 100, 104, 104), "peek kept the damage for the frame that takes it");
    f = pdos_compose_peek(&g_core);
    CHECK(f->px[100 * 320 + 100] == 0x0000FF00u, "and peek composed it");
    d2 = f->damage;
    CHECK(present_rect_empty(&d2), "taken: the frame's own damage is empty");
    {
        const uint8_t *ix;
        int32_t w;
        int32_t h;
        uint8_t tab[768];
        CHECK(pdos_compose_indexed(&ix, &w, &h, tab) == 1 && w == 320 && h == 200 && ix == m->page[0].px,
              "the 8-bit dump is page 0 itself while no overlay is set");
        CHECK(ix[100 * 320 + 100] == 5u && tab[3 * 5 + 1] == 255 && tab[3 * 6 + 2] == 255 && tab[3 * 6 + 1] == 130,
              "and the table is the DAC through the 6-to-8 rule");
    }
}

static void test_kind(void)
{
    PresentRect d;
    const PresentFrame *f;
    fresh();
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    CHECK(pdos_compose_kind() == PDOS_FRAME_A && pdos_compose_input_frame() == 2u,
          "a core present ends 'nothing drawn yet': the A frame");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core && rect_is(d, 0, 0, 640, 480), "the A frame is the core frame itself, no copy");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core && present_rect_empty(&d), "and its damage was taken");
    pdos_compose_core_present((PresentRect){10, 20, 30, 40});
    pdos_compose_core_present((PresentRect){25, 35, 100, 60});
    pdos_compose_core_present((PresentRect){600, 460, 900, 900});
    f = pdos_compose_peek(&g_core);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 10, 20, 640, 480), "core rectangles are united and clipped to the frame");
    {
        const uint8_t *ix;
        int32_t w;
        int32_t h;
        uint8_t tab[768];
        CHECK(pdos_compose_indexed(&ix, &w, &h, tab) == 0, "the A frame has no 8-bit form");
    }
    /* an N drawing alone: still no ready scene, so the A frame */
    fresh();
    pdos_compose_note_n_drawn();
    CHECK(pdos_compose_kind() == PDOS_FRAME_A, "an N drawing with no ready N scene presents the A frame");
    /* a pushed N scene is not enough without a renderer */
    enter_intro();
    CHECK(pdos_scene_depth() == 1 && pdos_compose_kind() == PDOS_FRAME_A, "an N row with no ready renderer: A");
    pdos_scene_set_ready(1, 1);
    CHECK(pdos_compose_kind() == PDOS_FRAME_N, "6.3 item 2: a ready N row on top: the N frame");
    /* 6.4: a window over it */
    pdos_compose_set_wover(1);
    CHECK(pdos_compose_kind() == PDOS_FRAME_A && pdos_diag_count(PDOS_DIAG_W_OVER_N) == 1u && pdos_compose_wover() == 1,
          "a window over the N scene: the A frame, counted once");
    pdos_compose_set_wover(2);
    CHECK(pdos_diag_count(PDOS_DIAG_W_OVER_N) == 1u, "the first case of a run only");
    pdos_compose_set_wover(0);
    CHECK(pdos_compose_kind() == PDOS_FRAME_N, "the window closed: N again");
    pdos_compose_set_wover(3);
    CHECK(pdos_diag_count(PDOS_DIAG_W_OVER_N) == 2u, "a new run is counted again");
    pdos_compose_set_wover(-4);
    CHECK(pdos_compose_wover() == 0, "a negative count is 0");
    leave_intro();
    CHECK(pdos_scene_depth() == 0 && pdos_compose_kind() == PDOS_FRAME_A, "the scene left: the A frame");
    {   /* a class R row over the N row does not hide it (6.3: the topmost non-R row) */
        ObsProbe p = pdos_mkprobe(OBS_P_RunListBoxDialog, OBS_ENTER, 0x10680188u, 3000u);
        enter_intro();
        pdos_scene_on_probe(&p);
        CHECK(pdos_scene_depth() == 2 && pdos_scene_top()->cls == PDOS_R && pdos_compose_kind() == PDOS_FRAME_N,
              "an R element over a ready N scene keeps the N frame");
        p.phase = OBS_EXIT;
        pdos_scene_on_probe(&p);
        leave_intro();
    }
    /* a window over N with no scene wanting N does not count */
    pdos_diag_reset();
    pdos_compose_set_wover(1);
    CHECK(pdos_diag_count(PDOS_DIAG_W_OVER_N) == 0u, "no N scene: no w_over_n");
    pdos_compose_set_wover(0);
}

static void test_n_elements(void)
{
    PdosSurf es;
    PdosSurf es2;
    PdosElem e;
    PdosMach *m;
    PresentRect d;
    const PresentFrame *f;
    int i;
    fresh();
    enter_intro();
    pdos_scene_set_ready(1, 1);
    m = pdos_mn();
    pdos_dac_set(&m->dac, 1, 63, 63, 63);
    pdos_dac_set(&m->dac, 2, 0, 0, 63);
    pdos_dac_set(&m->dac, 3, 63, 0, 0);
    pdos_clear_page(m, 0, 1u);
    (void)pdos_compose_frame(&g_core, &d);
    pdos_surf_init(&es, 8, 6, 0);
    for (i = 0; i < 48; i++) {
        static const uint8_t pat[4] = {0, 2, 3, 2};
        es.px[i] = pat[i % 4];
    }
    memset(&e, 0, sizeof e);
    e.id = 7;
    e.canvas = PDOS_CV_N;
    e.s = &es;
    e.x = 200;
    e.y = 100;
    e.k = 1;
    e.visible = 1;
    CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_count(PDOS_CV_N) == 1 && pdos_compose_elem_count(PDOS_CV_A) == 0,
          "an N overlay is set");
    (void)pdos_surf_take_damage(&es);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 200, 100, 208, 106), "its area is damaged: %d %d %d %d", d.l, d.t, d.r, d.b);
    CHECK(f->px[100 * 320 + 200] == 0x00FFFFFFu && f->px[100 * 320 + 201] == 0x000000FFu &&
              f->px[100 * 320 + 202] == 0x00FF0000u && f->px[100 * 320 + 203] == 0x000000FFu,
          "index 0 is transparent (page 0 shows), others through the DAC: %06X %06X %06X %06X",
          f->px[100 * 320 + 200], f->px[100 * 320 + 201], f->px[100 * 320 + 202], f->px[100 * 320 + 203]);
    CHECK(f->px[106 * 320 + 200] == 0x00FFFFFFu && f->px[100 * 320 + 208] == 0x00FFFFFFu, "outside the element: page 0");
    {   /* opaque: index 0 is the colour 0 of the DAC (black) */
        e.opaque = 1;
        CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_count(PDOS_CV_N) == 1, "replacing the element keeps one");
        f = pdos_compose_frame(&g_core, &d);
        CHECK(f->px[100 * 320 + 200] == 0u && rect_is(d, 200, 100, 208, 106), "opaque: index 0 is black");
        e.opaque = 0;
        (void)pdos_compose_elem_set(&e);
        (void)pdos_compose_frame(&g_core, &d);
    }
    /* the element's own change */
    {
        PdosPort ep;
        pdos_port_init(&ep, &es, 1);
        pdos_pixel(&ep, 4, 3, 2u);
        f = pdos_compose_frame(&g_core, &d);
        CHECK(rect_is(d, 204, 103, 205, 104) && f->px[103 * 320 + 204] == 0x000000FFu, "an element pixel damages its canvas pixel");
    }
    /* 2x */
    e.id = 8;
    pdos_surf_init(&es2, 4, 3, 0);
    memset(es2.px, 3, 12);
    e.s = &es2;
    e.x = 10;
    e.y = 20;
    e.k = 2;
    CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_count(PDOS_CV_N) == 2, "a second overlay at 2x");
    (void)pdos_surf_take_damage(&es2);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 10, 20, 18, 26) && f->px[20 * 320 + 10] == 0x00FF0000u && f->px[25 * 320 + 17] == 0x00FF0000u &&
              f->px[26 * 320 + 10] == 0x00FFFFFFu && f->px[20 * 320 + 18] == 0x00FFFFFFu,
          "a 2x overlay covers 8 x 6 canvas pixels");
    {   /* a clip list restricts the visible region */
        e.id = 9;
        e.s = &es2;
        e.x = 50;
        e.y = 50;
        e.k = 1;
        e.nclip = 1;
        e.clip[0].l = 51;
        e.clip[0].t = 50;
        e.clip[0].r = 53;
        e.clip[0].b = 52;
        CHECK(pdos_compose_elem_set(&e) == 0, "a clipped overlay");
        f = pdos_compose_frame(&g_core, &d);
        CHECK(f->px[50 * 320 + 50] == 0x00FFFFFFu && f->px[50 * 320 + 51] == 0x00FF0000u && f->px[51 * 320 + 52] == 0x00FF0000u &&
                  f->px[50 * 320 + 53] == 0x00FFFFFFu && f->px[52 * 320 + 51] == 0x00FFFFFFu,
              "only the clip rectangle shows");
        pdos_compose_elem_remove(9, PDOS_CV_N);
        f = pdos_compose_frame(&g_core, &d);
        CHECK(rect_is(d, 50, 50, 54, 53) && f->px[50 * 320 + 51] == 0x00FFFFFFu, "removing an overlay damages and restores its area");
    }
    {   /* an overlay's own palette */
        static uint8_t tab[768];
        e.id = 10;
        e.nclip = 0;
        e.x = 100;
        e.y = 150;
        e.k = 1;
        e.rgb8 = tab;
        e.rgb_gen = 1u;
        tab[3 * 3] = 1;
        tab[3 * 3 + 1] = 2;
        tab[3 * 3 + 2] = 3;
        CHECK(pdos_compose_elem_set(&e) == 0, "an overlay with its own table");
        f = pdos_compose_frame(&g_core, &d);
        CHECK(f->px[150 * 320 + 100] == 0x00010203u, "composed through the overlay's table: %06X", f->px[150 * 320 + 100]);
        tab[3 * 3] = 9;
        (void)pdos_compose_frame(&g_core, &d);
        CHECK(present_rect_empty(&d) && f->px[150 * 320 + 100] == 0x00010203u, "an unflagged table change is not seen");
        e.rgb_gen = 2u;
        (void)pdos_compose_elem_set(&e);
        f = pdos_compose_frame(&g_core, &d);
        CHECK(f->px[150 * 320 + 100] == 0x00090203u && rect_is(d, 100, 150, 104, 153),
              "a new table generation recomposes the overlay: %06X", f->px[150 * 320 + 100]);
    }
    {   /* 8-bit dump with overlays */
        const uint8_t *ix;
        int32_t w;
        int32_t h;
        uint8_t tab[768];
        CHECK(pdos_compose_indexed(&ix, &w, &h, tab) == 1 && ix != m->page[0].px, "overlays: a composed index buffer");
        CHECK(ix[100 * 320 + 200] == 1u && ix[100 * 320 + 201] == 2u && ix[100 * 320 + 202] == 3u && ix[20 * 320 + 10] == 3u &&
                  ix[25 * 320 + 17] == 3u && ix[26 * 320 + 10] == 1u,
              "the overlays' indices over page 0");
        CHECK(m->page[0].px[100 * 320 + 201] == 1u, "page 0 itself is untouched");
    }
    /* the element limit */
    pdos_diag_reset();
    for (i = 0; i < 40; i++) {
        PdosElem q = e;
        q.id = (uint16_t)(100 + i);
        q.rgb8 = NULL;
        (void)pdos_compose_elem_set(&q);
    }
    CHECK(pdos_compose_elem_count(PDOS_CV_N) == PDOS_ELEM_MAX && pdos_diag_count(PDOS_DIAG_ELEM_FULL) > 0u,
          "at most 16 elements, the rest counted (elem_full)");
    {
        PdosElem bad = e;
        bad.s = NULL;
        CHECK(pdos_compose_elem_set(&bad) == -1, "an element without a surface is refused");
        bad = e;
        bad.k = 3;
        CHECK(pdos_compose_elem_set(&bad) == -1, "a scale of 3 is refused");
        bad = e;
        bad.canvas = 9;
        CHECK(pdos_compose_elem_set(&bad) == -1, "a bad canvas is refused");
    }
    pdos_surf_free(&es);
    pdos_surf_free(&es2);
    fresh();
}

static void test_a_elements(void)
{
    PdosSurf es;
    PdosElem e;
    PresentRect d;
    const PresentFrame *f;
    PdosPort ep;
    int x;
    int y;
    int bad = 0;
    fresh();
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core, "no A element: the core frame itself");
    pdos_dac_set(&pdos_ma()->dac, 7, 0, 63, 0);
    pdos_dac_set(&pdos_ma()->dac, 8, 63, 63, 0);
    pdos_surf_init(&es, 10, 4, 0);
    memset(es.px, 7, 40);
    es.px[0] = 0;
    memset(&e, 0, sizeof e);
    e.id = 3;
    e.canvas = PDOS_CV_A;
    e.s = &es;
    e.x = 100;
    e.y = 100;
    e.k = 2;
    e.visible = 1;
    CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 1, "an A element at 2x");
    (void)pdos_surf_take_damage(&es);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f != &g_core && f->w == CW && f->h == CH && rect_is(d, 0, 0, CW, CH),
          "the A frame becomes a private composition, wholly damaged once");
    for (y = 0; y < CH; y++) {
        for (x = 0; x < CW; x++) {
            uint32_t want = core_px(x, y);
            if (x >= 100 && x < 120 && y >= 100 && y < 108 && !(x < 102 && y < 102)) {
                want = 0x0000FF00u;
            }
            bad += f->px[y * CW + x] != want;
        }
    }
    CHECK(bad == 0, "the core frame with the element's 20 x 8 pixels over it, index 0 transparent (%d differ)", bad);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(present_rect_empty(&d), "nothing changed: no damage");
    /* a core present re-copies its rectangle and re-draws the element over it */
    g_core.px[105 * CW + 105] = 0x00123456u;
    g_core.px[200 * CW + 300] = 0x00ABCDEFu;
    pdos_compose_core_present((PresentRect){300, 200, 301, 201});
    pdos_compose_core_present((PresentRect){105, 105, 106, 106});
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 105, 105, 301, 201) && f->px[200 * CW + 300] == 0x00ABCDEFu && f->px[105 * CW + 105] == 0x0000FF00u,
          "the core's change appears, the element stays on top");
    /* the element's pixel */
    pdos_port_init(&ep, &es, 1);
    pdos_pixel(&ep, 3, 2, 8u);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 106, 104, 108, 106) && f->px[104 * CW + 106] == 0x00FFFF00u && f->px[105 * CW + 107] == 0x00FFFF00u,
          "an element pixel damages its 2 x 2 block");
    /* the play palette changes: elements on the play palette are recomposed */
    pdos_dac_set(&pdos_ma()->dac, 7, 63, 0, 0);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 100, 100, 120, 108) && f->px[103 * CW + 110] == 0x00FF0000u,
          "a play-palette change recomposes the element: %06X", f->px[103 * CW + 110]);
    /* removal returns to the core frame */
    pdos_compose_elem_remove(3, PDOS_CV_A);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core && rect_is(d, 0, 0, CW, CH), "removing the last A element: the core frame, wholly damaged");
    /* OPT-GFX-PC98-05: a surface of k 2 (two pixels a DOS pixel) at scale 2 composes one frame pixel each */
    pdos_surf_free(&es);
    pdos_surf_init(&es, 20, 8, 0);
    es.k = 2u;
    memset(es.px, 7, 160);
    es.px[0] = 0;
    e.s = &es;
    CHECK(pdos_compose_elem_set(&e) == 0, "an A element of a k 2 surface");
    (void)pdos_surf_take_damage(&es);
    f = pdos_compose_frame(&g_core, &d);
    bad = 0;
    for (y = 96; y < 112; y++) {
        for (x = 96; x < 124; x++) {
            uint32_t want = core_px(x, y);
            if (x >= 100 && x < 120 && y >= 100 && y < 108 && !(x == 100 && y == 100)) {
                want = 0x00FF0000u;
            }
            bad += f->px[y * CW + x] != want;
        }
    }
    CHECK(bad == 0, "its 20 x 8 pixels at 1x, its pixel 0 alone transparent (%d differ)", bad);
    pdos_port_init(&ep, &es, 1);
    CHECK(ep.k == 2u && ep.maxx == 9 && ep.maxy == 3, "its port has k 2 and the DOS extent 10 x 4");
    es.px[3 * es.stride + 5] = 8u;
    pdos_surf_dirty(&es, 5, 3, 6, 4);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(rect_is(d, 105, 103, 106, 104) && f->px[103 * CW + 105] == 0x00FFFF00u,
          "a surface pixel damages one frame pixel");
    pdos_compose_elem_remove(3, PDOS_CV_A);
    pdos_surf_free(&es);
    fresh();
}

/* extension D6fS-a: pdos_compose_elem_set_under */
static void test_a_under(void)
{
    static uint8_t tab[768];
    PdosSurf top;
    PdosSurf low;
    PdosElem e;
    PdosElem u;
    PresentRect d;
    const PresentFrame *f;
    fresh();
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    pdos_dac_set(&pdos_ma()->dac, 7, 0, 63, 0);
    pdos_surf_init(&top, 4, 4, 0);
    memset(top.px, 7, 16);
    top.px[0] = 0;                                 /* transparent */
    memset(&e, 0, sizeof e);
    e.id = 3;
    e.canvas = PDOS_CV_A;
    e.s = &top;
    e.x = 100;
    e.y = 100;
    e.k = 2;
    e.visible = 1;
    CHECK(pdos_compose_elem_set(&e) == 0, "an A element");
    pdos_surf_init(&low, 20, 20, 0);
    memset(low.px, 5, 400);
    memset(tab, 0, sizeof tab);
    tab[15] = 1;
    tab[16] = 2;
    tab[17] = 3;
    memset(&u, 0, sizeof u);
    u.id = 0xFF20u;
    u.canvas = PDOS_CV_A;
    u.s = &low;
    u.x = 96;
    u.y = 96;
    u.k = 1;
    u.opaque = 1;
    u.visible = 1;
    u.rgb8 = tab;
    CHECK(pdos_compose_elem_set_under(&u) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 2, "set under: two A elements");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[104 * CW + 104] == 0x0000FF00u && f->px[97 * CW + 97] == 0x00010203u &&
              f->px[100 * CW + 100] == 0x00010203u && f->px[120 * CW + 120] == core_px(120, 120),
          "the element set later but under is composed first: the other's pixels over it, its own where the other is "
          "transparent or absent (%06X %06X %06X)", f->px[104 * CW + 104], f->px[97 * CW + 97], f->px[100 * CW + 100]);
    u.x = 98;
    tab[15] = 9;
    u.rgb_gen = 1u;
    CHECK(pdos_compose_elem_set_under(&u) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 2, "set under again: replaced");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[104 * CW + 104] == 0x0000FF00u && f->px[99 * CW + 99] == 0x00090203u &&
              f->px[97 * CW + 97] == core_px(97, 97),
          "it keeps its place under the other, moved and recoloured");
    CHECK(pdos_compose_elem_set(&u) == 0 && pdos_compose_elem_count(PDOS_CV_A) == 2, "set (not under) again: replaced");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[104 * CW + 104] == 0x0000FF00u, "an existing element keeps its place either way");
    e.id = 4;
    e.x = 108;
    CHECK(pdos_compose_elem_set(&e) == 0, "a third element, set normally");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 109] == 0x0000FF00u, "a new element set normally goes on top of the under one");
    pdos_compose_elem_remove(3, PDOS_CV_A);
    pdos_compose_elem_remove(4, PDOS_CV_A);
    pdos_compose_elem_remove(0xFF20u, PDOS_CV_A);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core && pdos_compose_elem_count(PDOS_CV_A) == 0, "all removed: the core frame");
    pdos_surf_free(&top);
    pdos_surf_free(&low);
    fresh();
}

/* extension D6fS-a: pdos_compose_hold */
static void test_a_hold(void)
{
    PdosSurf es;
    PdosSurf es2;
    PdosElem e;
    PdosElem e2;
    PresentRect d;
    const PresentFrame *f;
    PresentRect h = {100, 100, 110, 110};
    static PresentFrame small;
    int x;
    int y;
    fresh();
    for (y = 0; y < CH; y++) {                      /* the earlier tests changed some of its pixels */
        for (x = 0; x < CW; x++) {
            g_core.px[y * CW + x] = core_px(x, y);
        }
    }
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    pdos_dac_set(&pdos_ma()->dac, 7, 0, 63, 0);
    pdos_surf_init(&es, 20, 20, 0);
    memset(es.px, 7, 400);
    pdos_surf_init(&es2, 4, 4, 0);
    memset(es2.px, 7, 16);
    memset(&e, 0, sizeof e);
    e.id = 5;
    e.canvas = PDOS_CV_A;
    e.s = &es;
    e.x = 96;
    e.y = 96;
    e.k = 1;
    e.visible = 1;
    e2 = e;
    e2.id = 6;
    e2.s = &es2;
    e2.x = 300;
    e2.y = 300;
    CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_set(&e2) == 0, "two A elements");
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f != &g_core && f->px[105 * CW + 105] == 0x0000FF00u, "composed");
    pdos_compose_hold(&h, 1);
    pdos_compose_elem_remove(5, PDOS_CV_A);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 105] == 0x0000FF00u && f->px[109 * CW + 109] == 0x0000FF00u &&
              f->px[97 * CW + 97] == core_px(97, 97) && f->px[110 * CW + 105] == core_px(105, 110),
          "held: the removed element's pixels inside the held rectangle kept, those outside composed");
    g_core.px[103 * CW + 103] = 0x00102030u;
    pdos_compose_core_present((PresentRect){103, 103, 104, 104});
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[103 * CW + 103] == 0x0000FF00u, "a core change inside it is not composed either");
    pdos_compose_hold(NULL, 0);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 105] == core_px(105, 105) && f->px[103 * CW + 103] == 0x00102030u &&
              d.l <= 100 && d.t <= 100 && d.r >= 110 && d.b >= 110,
          "given back: what changed under it composed and damaged");
    g_core.px[103 * CW + 103] = core_px(103, 103);
    pdos_compose_core_present((PresentRect){103, 103, 104, 104});
    CHECK(pdos_compose_elem_set(&e) == 0, "the element set again");
    pdos_compose_hold(&h, 1);
    pdos_compose_elem_remove(5, PDOS_CV_A);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 105] == 0x0000FF00u && f->px[97 * CW + 97] == core_px(97, 97),
          "a new hold composes what changed before it first: the element set just before is the held picture");
    /* a composition made anew (a new size) has no earlier picture: its held rectangles are composed */
    present_frame_init(&small, 320, 200);
    small.px[105 * 320 + 105] = 0x00445566u;
    pdos_compose_core_present((PresentRect){0, 0, 320, 200});
    f = pdos_compose_frame(&small, &d);
    CHECK(f->w == 320 && f->px[105 * 320 + 105] == 0x00445566u && f->px[0] == 0u,
          "a new size during a hold: the held rectangle composed with the rest (%08X)", (unsigned)f->px[105 * 320 + 105]);
    pdos_compose_hold(NULL, 0);
    present_frame_free(&small);
    pdos_compose_elem_remove(6, PDOS_CV_A);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core, "no element: the core frame");
    /* the DOS graphics hidden since the start (no frame composed yet): the hold composes with the core frame given,
       so a frame composed later shows the picture of the hold's moment, as if it had been shown */
    fresh();
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    pdos_dac_set(&pdos_ma()->dac, 7, 0, 63, 0);
    CHECK(pdos_compose_elem_set(&e) == 0 && pdos_compose_elem_set(&e2) == 0, "two A elements, nothing composed");
    pdos_compose_hold(&h, 1);                       /* no core frame named: nothing composed, nothing held */
    pdos_compose_hold(NULL, 0);
    pdos_compose_set_core(&g_core);                 /* the profile names it at each core present */
    pdos_compose_hold(&h, 1);
    pdos_compose_elem_remove(5, PDOS_CV_A);
    g_core.px[103 * CW + 103] = 0x00102030u;
    pdos_compose_core_present((PresentRect){103, 103, 104, 104});
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 105] == 0x0000FF00u && f->px[103 * CW + 103] == 0x0000FF00u &&
              f->px[97 * CW + 97] == core_px(97, 97),
          "hidden until then: the held picture is the one of the hold's moment (the element), the rest composed now");
    pdos_compose_hold(NULL, 0);
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f->px[105 * CW + 105] == core_px(105, 105) && f->px[103 * CW + 103] == 0x00102030u,
          "given back: the core frame's pixels there");
    g_core.px[103 * CW + 103] = core_px(103, 103);
    pdos_compose_elem_remove(6, PDOS_CV_A);
    pdos_surf_free(&es);
    pdos_surf_free(&es2);
    fresh();
}

static void test_input_and_switch(void)
{
    PresentRect d;
    const PresentFrame *f;
    char h1[65];
    char h2[65];
    PdosMach *m;
    static const PresentRect none = {0, 0, 0, 0};
    fresh();
    m = pdos_mn();
    enter_intro();
    pdos_scene_set_ready(1, 1);
    pdos_dac_set(&m->dac, 9, 40, 20, 10);
    pdos_clear_page(m, 0, 9u);
    pdos_compose_note_n_drawn();
    f = pdos_compose_frame(&g_core, &d);
    hash_frame(f, &none, h1);
    CHECK(pdos_compose_kind() == PDOS_FRAME_N && pdos_compose_input_frame() == 1u && f->px[0] == 0x00A25128u,
          "N while the scene is ready: %06X", f->px[0]);
    leave_intro();
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    f = pdos_compose_frame(&g_core, &d);
    CHECK(f == &g_core && pdos_compose_input_frame() == 2u && rect_is(d, 0, 0, 640, 480),
          "N -> A: the core frame, input frame 2");
    (void)pdos_compose_frame(&g_core, &d);
    /* drawing on the hidden N canvas goes on (O6) */
    pdos_fill_rect(&m->port[0], 0, 0, 10, 10, 9u);
    enter_intro();
    CHECK(pdos_compose_kind() == PDOS_FRAME_N, "the scene entered again: its renderer is still ready");
    f = pdos_compose_frame(&g_core, &d);
    hash_frame(f, &none, h2);
    CHECK(f->w == 320 && f->h == 200 && strcmp(h1, h2) == 0, "A -> N: the same N picture as before the detour");
    CHECK(rect_is(d, 0, 0, 10, 10) || rect_is(d, 0, 0, 320, 200), "and the damage includes what was drawn meanwhile: %d %d %d %d", d.l, d.t, d.r, d.b);
    leave_intro();
}

/* a fixed sequence of operations; `peeks` extra peeks between them; the hashes of the checkpoints */
#define NCHECK 8
static void scenario(int peeks, char out[NCHECK][65])
{
    PdosSurf nes;
    PdosSurf aes;
    PdosElem e;
    PresentRect d;
    PdosMach *m;
    PdosPort ep;
    int n = 0;
    int i;
#define PEEKS() do { for (i = 0; i < peeks; i++) { (void)pdos_compose_peek(&g_core); } } while (0)
    fresh();
    m = pdos_mn();
    enter_intro();
    pdos_scene_set_ready(1, 1);
    pdos_dac_set(&m->dac, 1, 63, 0, 0);
    pdos_dac_set(&m->dac, 2, 0, 63, 0);
    pdos_dac_set(&pdos_ma()->dac, 4, 0, 0, 63);
    pdos_fill_rect(&m->port[0], 20, 30, 50, 40, 1u);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_surf_init(&nes, 6, 6, 0);
    memset(nes.px, 2, 36);
    memset(&e, 0, sizeof e);
    e.id = 1;
    e.canvas = PDOS_CV_N;
    e.s = &nes;
    e.x = 40;
    e.y = 40;
    e.k = 2;
    e.visible = 1;
    (void)pdos_compose_elem_set(&e);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_compose_set_wover(1);
    pdos_compose_core_present((PresentRect){0, 0, 640, 480});
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_surf_init(&aes, 5, 5, 0);
    memset(aes.px, 4, 25);
    e.id = 2;
    e.canvas = PDOS_CV_A;
    e.s = &aes;
    e.x = 300;
    e.y = 300;
    e.k = 2;
    (void)pdos_compose_elem_set(&e);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_port_init(&ep, &aes, 1);
    pdos_pixel(&ep, 2, 2, 0u);
    pdos_dac_set(&pdos_ma()->dac, 4, 63, 63, 0);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_compose_set_wover(0);
    pdos_fill_rect(&m->port[0], 100, 100, 20, 20, 2u);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    leave_intro();
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_compose_elem_remove(2, PDOS_CV_A);
    pdos_compose_elem_remove(1, PDOS_CV_N);
    PEEKS();
    hash_frame(pdos_compose_frame(&g_core, &d), &d, out[n++]);
    pdos_surf_free(&nes);
    pdos_surf_free(&aes);
#undef PEEKS
}

/* OPT-GFX-PC98-05: the expected index at frame pixel (fx, fy) of test_n_read2 (with2: the element of k 2 composed) */
static uint8_t exp_read2(int fx, int fy, int with2)
{
    static const uint8_t e1[4] = {20u, 21u, 22u, 23u};
    static const uint8_t e2[4] = {30u, 0u, 31u, 32u};
    uint8_t v = (uint8_t)((fx + 3 * fy) & 15);
    if (fx >= 22 && fx < 26 && fy >= 20 && fy < 24) {
        v = e1[((fy - 20) / 2) * 2 + (fx - 22) / 2];
    }
    if (with2 && fx >= 26 && fx < 28 && fy >= 22 && fy < 24 && e2[(fy - 22) * 2 + (fx - 26)] != 0u) {
        v = e2[(fy - 22) * 2 + (fx - 26)];
    }
    return v;
}

static void test_n_read2(void)
{
    static const uint8_t e1[4] = {20u, 21u, 22u, 23u};
    static const uint8_t e2[4] = {30u, 0u, 31u, 32u};
    static uint8_t buf[4 * 8];
    PdosSurf es;
    PdosSurf es2;
    PdosElem e;
    PdosMach *m;
    PresentRect r;
    int x, y, bad;
    fresh();
    m = pdos_mn();
    pdos_mach_set_p98(m, 1);
    CHECK(m->page[0].k == 2u && m->page[0].w == 640 && pdos_compose_n_scale() == 2,
          "the PC-98 driver's N machine: pages of k 2, 640 wide");
    for (y = 0; y < m->page[0].h; y++) {
        for (x = 0; x < m->page[0].w; x++) {
            m->page[0].px[(size_t)y * (size_t)m->page[0].stride + (size_t)x] = (uint8_t)((x + 3 * y) & 15);
        }
    }
    pdos_surf_init(&es, 2, 2, 0);
    memcpy(es.px, e1, 4u);
    pdos_surf_init(&es2, 2, 2, 0);
    es2.k = 2u;                                    /* one DOS pixel of 2 x 2 PC-98 pixels */
    memcpy(es2.px, e2, 4u);
    memset(&e, 0, sizeof e);
    e.id = 5;
    e.canvas = PDOS_CV_N;
    e.s = &es;
    e.x = 11;
    e.y = 10;
    e.k = 1;
    e.visible = 1;
    CHECK(pdos_compose_elem_set(&e) == 0, "an element of k 1 at (11, 10)");
    e.id = 6;
    e.s = &es2;
    e.x = 13;
    e.y = 11;
    CHECK(pdos_compose_elem_set(&e) == 0, "an element of a surface of k 2 at (13, 11)");
    r.l = 10;
    r.t = 10;
    r.r = 14;
    r.b = 12;
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read2(r, 0x0001u, buf, 8);
    bad = 0;
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 8; x++) {
            bad += buf[y * 8 + x] != exp_read2(20 + x, 20 + y, 1);
        }
    }
    CHECK(bad == 0, "(10, 10)-(14, 12) at the PC-98's resolution: the page's own pixels, the first element's 2 x 2, "
                    "the second's own (its 0 transparent) (%d differ)", bad);
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read2(r, 6u, buf, 8);
    bad = 0;
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 8; x++) {
            bad += buf[y * 8 + x] != exp_read2(20 + x, 20 + y, 0);
        }
    }
    CHECK(bad == 0, "below element 6: without it (%d differ)", bad);
    pdos_mach_set_p98(m, 0);
    memset(buf, 0xEE, sizeof buf);
    pdos_compose_n_read2(r, 0x0001u, buf, 8);
    CHECK(buf[0] == 0xEEu && buf[31] == 0xEEu, "pages of k 1: nothing read");
    pdos_surf_free(&es);
    pdos_surf_free(&es2);
    fresh();
}

static void test_determinism(void)
{
    static char a[NCHECK][65];
    static char b[NCHECK][65];
    static char c[NCHECK][65];
    int i;
    int bad = 0;
    scenario(0, a);
    scenario(1, b);
    scenario(5, c);
    for (i = 0; i < NCHECK; i++) {
        bad += strcmp(a[i], b[i]) != 0 || strcmp(a[i], c[i]) != 0;
    }
    CHECK(bad == 0, "7.4: the frames and damage taken are the same however often the frame was peeked at (%d differ)", bad);
    {
        int distinct = 0;
        for (i = 1; i < NCHECK; i++) {
            distinct += strcmp(a[i], a[i - 1]) != 0;
        }
        CHECK(distinct >= 6, "the scenario's checkpoints differ from one another (%d)", distinct);
    }
}


/* ---- PERF-68 (step 3): the A composition by what is not under an opaque element and an exact list
 * (pdos_compose_set_fine, pdos_compose_frame_parts).  The same random events are run with the fine composition and
 * with every rectangle composed whole (as before PERF-68): every frame taken and its damage must be the same, and
 * every pixel a fine frame changed since the take before must lie in the parts it reports.  Then single cases: a
 * play-palette change of an entry used in one small patch (tiles), of more than 48 entries (the areas), a core
 * present under an opaque element (nothing composed) and beside it. ---- */
#define FN_EL 4
#define FN_TAKES 1200
static uint32_t g_fn_rng;
static PdosSurf g_fn_s[FN_EL];
static PdosElem g_fn_e[FN_EL];
static int g_fn_on[FN_EL];
static uint8_t g_fn_tab[768];
static uint32_t g_fn_prev[CW * CH];

static unsigned fn_rand(unsigned n)
{
    g_fn_rng = g_fn_rng * 1103515245u + 12345u;
    return (unsigned)(g_fn_rng >> 16) % n;
}

static PresentRect fn_rect(int x0, int y0, int w, int h)
{
    PresentRect r;
    r.l = x0 + (int)fn_rand((unsigned)w);
    r.t = y0 + (int)fn_rand((unsigned)h);
    r.r = r.l + 1 + (int)fn_rand(80u);
    r.b = r.t + 1 + (int)fn_rand(60u);
    return r;
}

static void fn_fill(PdosSurf *s, int pattern)
{
    int x;
    int y;
    for (y = 0; y < s->h; y++) {
        for (x = 0; x < s->w; x++) {
            /* bands of indices 0..47, a few patches of 50..55 (index 0 transparent in the overlay) */
            uint8_t v = (uint8_t)((x / 9 + y / 7 + pattern) % 48);
            if ((x / 23 + y / 17) % 11 == 3) {
                v = (uint8_t)(50 + (x + y) % 6);
            }
            s->px[y * s->stride + x] = v;
        }
    }
    pdos_surf_dirty(s, 0, 0, s->w, s->h);
}

/* the scenario's elements: an opaque clipped map, an opaque unclipped status, a transparent overlay, an element drawn
 * at 2x from a surface of k 1 */
static void fn_setup(void)
{
    static const int dim[FN_EL][4] = {{100, 80, 300, 200}, {420, 60, 120, 150}, {150, 120, 60, 40}, {50, 300, 40, 30}};
    int i;
    for (i = 0; i < FN_EL; i++) {
        pdos_surf_init(&g_fn_s[i], dim[i][2], dim[i][3], 0);
        fn_fill(&g_fn_s[i], i * 5);
        memset(&g_fn_e[i], 0, sizeof g_fn_e[i]);
        g_fn_e[i].id = (uint16_t)(40 + i);
        g_fn_e[i].canvas = PDOS_CV_A;
        g_fn_e[i].s = &g_fn_s[i];
        g_fn_e[i].x = dim[i][0];
        g_fn_e[i].y = dim[i][1];
        g_fn_e[i].k = (uint8_t)(i == 3 ? 2 : 1);
        g_fn_e[i].opaque = (uint8_t)(i != 2);
        g_fn_e[i].visible = 1;
        g_fn_on[i] = 1;
    }
    g_fn_e[0].nclip = 3;
    g_fn_e[0].clip[0] = (PresentRect){100, 80, 400, 200};
    g_fn_e[0].clip[1] = (PresentRect){100, 200, 300, 280};
    g_fn_e[0].clip[2] = (PresentRect){320, 230, 400, 280};
    for (i = 0; i < 768; i++) {
        g_fn_tab[i] = (uint8_t)(i * 7);
    }
    for (i = 0; i < FN_EL; i++) {
        (void)pdos_compose_elem_set(&g_fn_e[i]);
    }
    for (i = 0; i < 64; i++) {
        pdos_dac_set(&pdos_ma()->dac, i, i, 63 - i, (i * 5) & 63);
    }
}

static void fn_teardown(void)
{
    int i;
    for (i = 0; i < FN_EL; i++) {
        pdos_compose_elem_remove(g_fn_e[i].id, PDOS_CV_A);
        pdos_surf_free(&g_fn_s[i]);
    }
}

/* one random event */
static void fn_event(void)
{
    unsigned k = fn_rand(15u);
    int i = (int)fn_rand(FN_EL);
    int j;
    PresentRect r;
    PresentRect h;
    switch (k) {
    case 0:
    case 1:
    case 2:                                     /* a palette step: a few entries (a cycle's) */
        for (j = 1 + (int)fn_rand(3u); j > 0; j--) {
            pdos_dac_set(&pdos_ma()->dac, (int)fn_rand(64u), (int)fn_rand(64u), (int)fn_rand(64u), (int)fn_rand(64u));
        }
        break;
    case 3:                                     /* many entries */
        for (j = 0; j < 60; j++) {
            pdos_dac_set(&pdos_ma()->dac, j, (int)fn_rand(64u), (int)fn_rand(64u), (int)fn_rand(64u));
        }
        break;
    case 4:
    case 5:                                     /* a core present, under or beside the elements */
        r = fn_rect(0, 0, CW - 1, CH - 1);
        present_rect_clip(&r, CW, CH);
        {
            uint32_t v = 0x00010101u * fn_rand(200u);
            int x;
            int y;
            for (y = r.t; y < r.b; y++) {
                for (x = r.l; x < r.r; x++) {
                    g_core.px[y * CW + x] = v ^ (uint32_t)x;
                }
            }
        }
        pdos_compose_core_present(r);
        break;
    case 6:
    case 7:                                     /* a surface's pixels */
        r = fn_rect(0, 0, g_fn_s[i].w, g_fn_s[i].h);
        present_rect_clip(&r, g_fn_s[i].w, g_fn_s[i].h);
        {
            uint8_t v = (uint8_t)fn_rand(56u);
            int x;
            int y;
            for (y = r.t; y < r.b; y++) {
                for (x = r.l; x < r.r; x++) {
                    g_fn_s[i].px[y * g_fn_s[i].stride + x] = v;
                }
            }
        }
        pdos_surf_dirty(&g_fn_s[i], r.l, r.t, r.r, r.b);
        break;
    case 8:                                     /* moved */
        g_fn_e[i].x += (int)fn_rand(41u) - 20;
        g_fn_e[i].y += (int)fn_rand(41u) - 20;
        if (g_fn_on[i]) {
            (void)pdos_compose_elem_set(&g_fn_e[i]);
        }
        break;
    case 9:                                     /* exclusions (a menu's popups over it) */
        g_fn_e[i].nexcl = (int)fn_rand(3u);
        for (j = 0; j < g_fn_e[i].nexcl; j++) {
            g_fn_e[i].excl[j] = fn_rect(g_fn_e[i].x, g_fn_e[i].y, 200, 150);
        }
        if (g_fn_on[i]) {
            (void)pdos_compose_elem_set(&g_fn_e[i]);
        }
        break;
    case 10:                                    /* shown or hidden, removed or set again */
        if (fn_rand(2u) == 0u) {
            g_fn_e[i].visible = (uint8_t)!g_fn_e[i].visible;
            if (g_fn_on[i]) {
                (void)pdos_compose_elem_set(&g_fn_e[i]);
            }
        } else if (i != 0) {
            if (g_fn_on[i]) {
                pdos_compose_elem_remove(g_fn_e[i].id, PDOS_CV_A);
            } else {
                (void)pdos_compose_elem_set(&g_fn_e[i]);
            }
            g_fn_on[i] = !g_fn_on[i];
        }
        break;
    case 11:                                    /* held rectangles set, or given back */
        if (fn_rand(2u) == 0u) {
            h = fn_rect(80, 60, 300, 200);
            pdos_compose_hold(&h, 1);
        } else {
            pdos_compose_hold(NULL, 0);
        }
        break;
    case 12:                                    /* a surface resized in place (a window's shadow), set again or not */
        pdos_surf_resize(&g_fn_s[i], 30 + (int)fn_rand(300u), 20 + (int)fn_rand(200u));
        fn_fill(&g_fn_s[i], (int)fn_rand(9u));
        if (g_fn_on[i] && fn_rand(2u) == 0u) {
            (void)pdos_compose_elem_set(&g_fn_e[i]);
        }
        break;
    case 13:                                    /* its own table, changed (the overlay's) */
        g_fn_e[2].rgb8 = fn_rand(3u) == 0u ? NULL : g_fn_tab;
        g_fn_tab[3 * fn_rand(64u)] ^= 0x55u;
        g_fn_e[2].rgb_gen++;
        if (g_fn_on[2]) {
            (void)pdos_compose_elem_set(&g_fn_e[2]);
        }
        break;
    default:                                    /* peeked at (the composed list grows until the take) */
        (void)pdos_compose_peek(&g_core);
        break;
    }
}

/* the scenario: hashes of every frame and damage taken; fine: parts checked against the changed pixels (*bad pixels
 * outside them, *narrow takes whose parts are smaller than their damage) */
static void fn_run(int fine, uint32_t seed, char (*out)[65], int *bad, int *narrow, int *known)
{
    int t;
    int x;
    int y;
    fresh();
    make_core_again();
    g_fn_rng = seed;
    pdos_compose_set_fine(fine);
    pdos_compose_core_present((PresentRect){0, 0, CW, CH});
    fn_setup();
    memset(g_fn_prev, 0, sizeof g_fn_prev);
    for (t = 0; t < FN_TAKES; t++) {
        PresentRect d;
        PresentRect pl[PRESENT_PARTS_MAX];
        const PresentFrame *f;
        int n;
        int e;
        for (e = (int)fn_rand(3u); e >= 0; e--) {
            fn_event();
        }
        f = pdos_compose_frame(&g_core, &d);
        hash_frame(f, &d, out[t]);
        n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
        if (fine && t > 0 && n >= 0 && f->w == CW && f->h == CH) {
            int64_t a = 0;
            int i;
            (*known)++;
            for (i = 0; i < n; i++) {
                a += ((int64_t)pl[i].r - pl[i].l) * ((int64_t)pl[i].b - pl[i].t);
            }
            *narrow += a < ((int64_t)d.r - d.l) * ((int64_t)d.b - d.t);
            for (y = 0; y < CH; y++) {
                for (x = 0; x < CW; x++) {
                    int in = 0;
                    if (f->px[y * CW + x] == g_fn_prev[y * CW + x]) {
                        continue;
                    }
                    for (i = 0; i < n && !in; i++) {
                        in = x >= pl[i].l && x < pl[i].r && y >= pl[i].t && y < pl[i].b;
                    }
                    *bad += !in;
                }
            }
        }
        if (f->w == CW && f->h == CH) {
            memcpy(g_fn_prev, f->px, sizeof g_fn_prev);
        }
    }
    pdos_compose_hold(NULL, 0);
    fn_teardown();
    pdos_compose_set_fine(1);
}

/* the pixels of rectangle c that the n parts pl cover */
static long parts_in(const PresentRect *pl, int n, PresentRect c)
{
    long a = 0;
    int x;
    int y;
    int i;
    for (y = c.t; y < c.b; y++) {
        for (x = c.l; x < c.r; x++) {
            int in = 0;
            for (i = 0; i < n && !in; i++) {
                in = x >= pl[i].l && x < pl[i].r && y >= pl[i].t && y < pl[i].b;
            }
            a += in;
        }
    }
    return a;
}

static void test_fine(void)
{
    static char a[FN_TAKES][65];
    static char b[FN_TAKES][65];
    static const uint32_t seeds[] = {1u, 77u, 4242u, 900001u};
    int si;
    int t;
    PresentRect d;
    PresentRect pl[PRESENT_PARTS_MAX];
    const PresentFrame *f;
    int n;
    int64_t area;
    int i;
    for (si = 0; si < (int)(sizeof seeds / sizeof seeds[0]); si++) {
        int diff = 0;
        int first = -1;
        int bad = 0;
        int narrow = 0;
        int known = 0;
        fn_run(0, seeds[si], a, &bad, &narrow, &known);
        fn_run(1, seeds[si], b, &bad, &narrow, &known);
        for (t = 0; t < FN_TAKES; t++) {
            if (strcmp(a[t], b[t]) != 0) {
                diff++;
                first = first < 0 ? t : first;
            }
        }
        CHECK(diff == 0, "seed %u: fine frames and damage as composed whole: %d of %d takes differ (first %d)",
              (unsigned)seeds[si], diff, FN_TAKES, first);
        CHECK(bad == 0, "seed %u: %d changed pixels outside the parts reported", (unsigned)seeds[si], bad);
        CHECK(known > FN_TAKES / 2 && narrow > FN_TAKES / 20, "seed %u: the parts known in %d takes, narrower than the "
              "damage in %d", (unsigned)seeds[si], known, narrow);
    }
    /* single cases */
    fresh();
    make_core_again();
    pdos_compose_core_present((PresentRect){0, 0, CW, CH});
    g_fn_rng = 5u;
    fn_setup();
    f = pdos_compose_frame(&g_core, &d);
    n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
    CHECK(n >= 1 && rect_is(d, 0, 0, CW, CH), "made anew: the whole frame composed (%d parts)", n);
    pdos_dac_set(&pdos_ma()->dac, 52, 1, 2, 3);     /* (the first change: the table before it is not known) */
    (void)pdos_compose_frame(&g_core, &d);
    pdos_dac_set(&pdos_ma()->dac, 53, 9, 9, 9);     /* index 53: the patches alone */
    f = pdos_compose_frame(&g_core, &d);
    n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
    area = parts_in(pl, n, (PresentRect){100, 80, 400, 200});     /* (the map's first clip: covered) */
    CHECK(n > 0 && area > 0 && area < 300 * 120 * 3 / 4 && d.l <= 50 && d.r >= 540 && d.t <= 60 && d.b >= 360,
          "an entry of a few patches: the box the elements' areas as before, the parts their tiles (%d, %ld of "
          "36000 px of the map's clip)", n, (long)area);
    for (i = 0; i < 60; i++) {
        pdos_dac_set(&pdos_ma()->dac, i, 7, 7, (i * 3) & 63);
    }
    f = pdos_compose_frame(&g_core, &d);
    n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
    area = parts_in(pl, n, (PresentRect){100, 80, 400, 280});
    CHECK(n > 0 && area == 300 * 200, "more than 48 entries: the areas whole (%ld px of the map)", (long)area);
    g_core.px[150 * CW + 150] ^= 0x00FFFFFFu;       /* under the map (opaque) */
    pdos_compose_core_present((PresentRect){150, 150, 151, 151});
    f = pdos_compose_frame(&g_core, &d);
    n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
    CHECK(rect_is(d, 150, 150, 151, 151) && n == 0, "a core present under an opaque element: damaged, nothing "
          "composed (%d)", n);
    g_core.px[10 * CW + 10] ^= 0x00FFFFFFu;         /* beside every element */
    pdos_compose_core_present((PresentRect){10, 10, 11, 11});
    f = pdos_compose_frame(&g_core, &d);
    n = pdos_compose_frame_parts(pl, PRESENT_PARTS_MAX);
    CHECK(rect_is(d, 10, 10, 11, 11) && n == 1 && rect_is(pl[0], 10, 10, 11, 11) &&
              f->px[10 * CW + 10] == g_core.px[10 * CW + 10],
          "a core present beside them: composed (%d)", n);
    (void)f;
    fn_teardown();
    fresh();
    make_core_again();
}

int main(int argc, char **argv)
{
    long live0;
    (void)argc;
    (void)argv;
    make_core();
    fresh();
    live0 = hh_live_allocs;
    test_n_frame();
    test_kind();
    test_n_elements();
    test_a_elements();
    test_a_under();                                /* extension D6fS-a */
    test_a_hold();
    test_input_and_switch();
    test_determinism();
    test_n_read2();                                /* OPT-GFX-PC98-05 */
    test_fine();                                   /* PERF-68 (step 3) */
    fresh();
    CHECK(hh_live_allocs == live0, "host allocations after the tests: %ld", hh_live_allocs - live0);
    present_frame_free(&g_core);
    return pdos_check_finish("test_pdos_compose");
}
