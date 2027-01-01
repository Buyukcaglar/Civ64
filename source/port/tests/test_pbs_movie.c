/*
 * test_pbs_movie.c - the replica of the Windows Birth movie (present/bs/pbs_movie.c; extension BS2,
 * docs/verify/BRIEF-bs.md 5.2 test 2, portable part).
 *
 * A synthetic store (two pictures and the captions, built here: no game byte) and a small script with
 * the Birth's item types: LoadPicture, SwapAndShow (with a display offset), FadeIn and FadeOut (their
 * 16-bit level arithmetic, overlapping in one frame), LoadClut, SetFont, a text with its palette
 * animation, drawing and erasure.  The expectations are the core's rules restated here; the text goes
 * through a model PbsTextOps (a box per text, the call list recorded).  Positions: ops, the phase
 * between an op and the rest of its item, running behind, the inert rest of a frame.  Refusals of
 * scripts the replica does not hold, and no memory kept.
 * Usage: test_pbs_movie <gamedata> <outdir> (the game data is not read; the store is built in <outdir>)
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/bs/pbs_assets.h"
#include "../present/bs/pbs_movie.h"
#include "headless/host_headless.h"
#include "pbs_testdata.h"
#include "pdos_check.h"

#define CW 64
#define CH 40
#define MPAL 948u                         /* a GodLogPalette's block, as Movie.hPalette's copy */
#define FONT_W 5                          /* the model font: 5 pixels a character, 12 high */
#define FONT_H 12

/* ---- the store ---------------------------------------------------------------------------------- */
static uint8_t g_px128[128 * CH], g_px129[CW * CH];

static void make_store(const char *outdir)
{
    static uint8_t f[200000];
    static uint8_t strs[2048];
    char dir[1100], path[1200];
    uint8_t *pic[8];
    uint32_t plen[8], sl = 2u;
    Res r[10];
    Lzw z;
    FILE *fp;
    int i, x, y;
    for (y = 0; y < CH; y++) {
        for (x = 0; x < 128; x++) {
            g_px128[y * 128 + x] = (uint8_t)((x * 3 + y * 7) % 200);
        }
        for (x = 0; x < CW; x++) {
            g_px129[y * CW + x] = (uint8_t)((x + y * 5) % 210 + 3);
        }
    }
    for (i = 0; i < 8; i++) {
        lzw_init(&z, 8);
        if (i == 0) {
            lzw_encode(&z, g_px128, sizeof g_px128);
            pic[i] = cvpc(&z, 128, CH, 153, 255, &plen[i]);
        } else if (i == 1) {
            lzw_encode(&z, g_px129, sizeof g_px129);
            pic[i] = cvpc(&z, CW, CH, 224, 255, &plen[i]);
        } else {
            static const uint8_t one[8] = {1, 2, 3, 4, 5, 6, 7, 8};
            lzw_encode(&z, one, sizeof one);
            pic[i] = cvpc(&z, 4, 2, 16, 255, &plen[i]);
        }
        lzw_free(&z);
    }
    for (i = 1; i <= 44; i++) {
        int k = snprintf((char *)strs + sl + 1u, 64, "Caption %d", i);
        strs[sl] = (uint8_t)k;
        sl += 1u + (uint32_t)k;
    }
    wbe16(strs, 44u);
    r[0].type = "STR#";
    r[0].id = 139;
    r[0].data = strs;
    r[0].len = sl;
    for (i = 0; i < 8; i++) {
        r[1 + i].type = "CvPc";
        r[1 + i].id = (int16_t)(128 + i);
        r[1 + i].data = pic[i];
        r[1 + i].len = plen[i];
    }
    snprintf(dir, sizeof dir, "%s\\pbs-movie", outdir);
    (void)_mkdir(dir);
    for (i = 1; i < 5; i++) {
        snprintf(path, sizeof path, "%s\\CivData%d.rsc", dir, i);
        remove(path);
    }
    snprintf(path, sizeof path, "%s\\CivData0.rsc", dir);
    fp = fopen(path, "wb");
    if (fp != NULL) {
        fwrite(f, 1u, rsc_build(f, r, 9), fp);
        fclose(fp);
    }
    for (i = 0; i < 8; i++) {
        free(pic[i]);
    }
    hh_set_datadir(dir);
}

/* ---- the model text ops ------------------------------------------------------------------------- */
typedef struct Call {
    int32_t x, y;
    uint8_t fg;
    int len;
} Call;
static Call g_calls[64];
static int g_ncalls;

static int m_measure(void *ctx, uint16_t hfont, const uint8_t *text, int len, int16_t *w, int16_t *h)
{
    (void)ctx;
    (void)text;
    if (hfont != 0x1717u) {
        return -1;                        /* g_civFonts[17] of the start below */
    }
    *w = (int16_t)(FONT_W * len);
    *h = FONT_H;
    return 0;
}

static int m_color(void *ctx, uint32_t colorref)
{
    (void)ctx;
    return (int)((colorref & 0xFFu) ^ ((colorref >> 8) & 0xFFu));   /* any fixed function */
}

static int m_draw(void *ctx, uint8_t *surf, int32_t w, int32_t h, uint16_t hfont, int32_t x, int32_t y,
                  const uint8_t *text, int len, uint8_t fg)
{
    int32_t i, j;
    (void)ctx;
    (void)hfont;
    (void)text;
    if (g_ncalls < 64) {
        g_calls[g_ncalls].x = x;
        g_calls[g_ncalls].y = y;
        g_calls[g_ncalls].fg = fg;
        g_calls[g_ncalls].len = len;
        g_ncalls++;
    }
    for (j = y; j < y + FONT_H; j++) {
        for (i = x; i < x + FONT_W * len; i++) {
            if (i >= 0 && j >= 0 && i < w && j < h) {
                surf[j * w + i] = fg;
            }
        }
    }
    return 0;
}

/* ---- the script and the start ----------------------------------------------------------------------- */
static PbsItem g_items[16];
static int g_nitems;

static void item(int16_t type, int16_t l, int16_t t, int16_t r, int16_t b, int32_t start, int32_t end,
                 int16_t p1, int16_t p2, int16_t p3, int16_t p4)
{
    PbsItem *it = &g_items[g_nitems++];
    it->type = type;
    it->l = l;
    it->t = t;
    it->r = r;
    it->b = b;
    it->start = start;
    it->end = end;
    it->p1 = p1;
    it->p2 = p2;
    it->p3 = p3;
    it->p4 = p4;
}

/* the script: 0 LoadPicture 128 at 10; 1 SwapAndShow at 10 (display x 64); 2 FadeIn 10..18 (4 steps);
 * 3 LoadClut 130 at 12 (2 entries at 224); 4 SetFont 3 at 12; 5 text 1 at 12..15 (rect 0,24,64,40,
 * 0x111, colour 224); 6 LoadPicture 129 at 13; 7 FadeOut 16..24; 8 SwapAndShow at 24; 9 FadeIn 24..32 */
static void script(void)
{
    g_nitems = 0;
    item(6, 0, 0, 0, 0, 10, 10, 128, 0, 0, 0);
    item(9, 0, 0, 0, 0, 10, 10, 0, 224, 64, 0);
    item(3, 0, 0, 0, 0, 10, 18, 4, 0, 224, 0);
    item(2, 0, 0, 0, 0, 12, 12, 0x82, 224, 2, 0);
    item(5, 0, 0, 0, 0, 12, 12, 3, 18, 0, 0);
    item(7, 0, 24, 64, 40, 12, 15, 139, 1, 0x111, 224);
    item(6, 0, 0, 0, 0, 13, 13, 129, 0, 0, 0);
    item(4, 0, 0, 0, 0, 16, 24, 4, 0, 224, 0);
    item(9, 0, 0, 0, 0, 24, 24, 0, 224, 0, 0);
    item(3, 0, 0, 0, 0, 24, 32, 4, 0, 224, 0);
}

static uint8_t g_mpal[MPAL], g_god[PBS_GOD_ENTRIES * 4], g_obj[PBS_GOD_ENTRIES * 4], g_map[PBS_GOD_ENTRIES];
static uint8_t g_sys[768], g_client[CW * CH], g_statics[80], g_clut[PBS_CLUTS][16];

static void start_of(PbsMovieStart *s)
{
    int i;
    memset(s, 0, sizeof *s);
    for (i = 0; i < (int)MPAL; i++) {
        g_mpal[i] = (uint8_t)(i * 13 + 7);
    }
    for (i = 0; i < PBS_GOD_ENTRIES; i++) {
        g_god[4 * i] = (uint8_t)i;
        g_god[4 * i + 1] = (uint8_t)(i + 1);
        g_god[4 * i + 2] = (uint8_t)(i + 2);
        g_god[4 * i + 3] = 1u;
        memcpy(g_obj + 4 * i, g_god + 4 * i, 4u);
        g_map[i] = (uint8_t)(i + 10);
    }
    for (i = 0; i < 768; i++) {
        g_sys[i] = (uint8_t)(i * 7);
    }
    for (i = 0; i < 80; i++) {
        g_statics[i] = (uint8_t)(200 + i % 50);
    }
    for (i = 0; i < 16; i++) {
        g_clut[0][i] = (uint8_t)(10 + i);
        g_clut[1][i] = (uint8_t)(100 + i * 9);
        g_clut[2][i] = (uint8_t)(30 + i);
    }
    memset(g_client, 0x55, sizeof g_client);
    s->items = g_items;
    s->nitems = g_nitems;
    s->frame_r = CW;
    s->frame_b = CH;
    s->frame = 10;
    s->movie_pal = g_mpal;
    s->movie_pal_size = MPAL;
    s->god = g_god;
    s->god_obj = g_obj;
    s->god_map = g_map;
    s->god_n = PBS_GOD_ENTRIES;
    s->god_realized = 1;
    s->sys = g_sys;
    s->client = g_client;
    s->static_colors = g_statics;
    for (i = 0; i < PBS_CLUTS; i++) {
        s->clut[i] = g_clut[i];
        s->clut_len[i] = 16u;
    }
    for (i = 0; i < PBS_FONTS; i++) {
        s->fonts[i] = (uint16_t)(0x1700u + (uint16_t)i);
    }
    s->fonts[17] = 0x1717u;
    s->font_index = 2;
    s->window_font_height = 14;
    s->text.measure = m_measure;
    s->text.color = m_color;
    s->text.draw = m_draw;
}

static PbsPos pos(int32_t f, int i, int ph)
{
    PbsPos p;
    p.frame = f;
    p.item = (int16_t)i;
    p.phase = (uint8_t)ph;
    return p;
}

/* the expected god entry i after a fade at `level` of 4 over the movie palette copy `src` */
static int god_is_level(const PbsMovie *m, const uint8_t *src, int level)
{
    const uint8_t *god = pbs_movie_god(m);
    const uint8_t *sys = pbs_movie_sys(m);
    int i, c;
    for (i = 0; i < 224; i++) {
        for (c = 0; c < 3; c++) {
            uint8_t e = (uint8_t)((int16_t)((int16_t)src[4 * i + c] * level) / 4);
            if (god[4 * i + c] != e || sys[3 * (i + 10) + c] != e) {
                return 0;
            }
        }
        if (god[4 * i + 3] != 1u) {
            return 0;
        }
    }
    return 1;
}

static int client_is(const PbsMovie *m, const uint8_t *px, int pw, int xoff, int rows_from, int rows_to)
{
    int32_t w, h, x, y;
    const uint8_t *c = pbs_movie_client(m, &w, &h);
    for (y = rows_from; y < rows_to; y++) {
        for (x = 0; x < CW; x++) {
            if (c[y * w + x] != (uint8_t)(px[y * pw + x + xoff] + 10u)) {
                return 0;
            }
        }
    }
    return 1;
}

static void test_run(void)
{
    PbsMovieStart s;
    PbsMovie *m = NULL;
    PbsPos q;
    uint8_t src[MPAL], ctab[1024];
    long live = hh_live_allocs;
    int i, ok;
    script();
    start_of(&s);
    CHECK(pbs_movie_init(&m, &s) == 0 && pbs_movie_init_message()[0] == '\0', "init (%s)",
          pbs_movie_init_message());
    if (m == NULL) {
        return;
    }
    q = pbs_movie_pos(m);
    CHECK(pbs_pos_cmp(q, pos(10, 0, 0)) == 0, "start position 10/0/0");
    /* frame 10: LoadPicture 128, SwapAndShow (display x 64), FadeIn created (no op) */
    CHECK(pbs_movie_next_op(m, pos(10, 0, 0), &q) == -1, "frame 10 has no op");
    CHECK(pbs_movie_run_to(m, pbs_pos_frame(11)) == 0, "run to 11 (%s)", pbs_movie_message(m));
    CHECK(client_is(m, g_px128, 128, 64, 0, CH) && pbs_movie_front_pic(m) == 128,
          "SwapAndShow: the right half of picture 128 (display offset 64)");
    pbs_pic_color_table(pbs_pic(128), 1, ctab);
    memcpy(src, g_mpal, MPAL);
    memcpy(src, ctab, 224u * 4u);         /* CopyPaletteEntries(ctab, 0, mpal, 0, 224) */
    CHECK(pbs_movie_ops(m) == 0u && memcmp(pbs_movie_sys(m), g_sys, 768u) == 0, "no op yet, the palette as at the start");
    /* frame 11: the FadeIn at level 0 */
    CHECK(pbs_movie_next_op(m, pos(11, 0, 0), &q) == 0 && pbs_pos_cmp(q, pos(11, 2, 1)) == 0, "frame 11's op: 11/2/1");
    CHECK(pbs_movie_run_to(m, q) == 0 && pbs_movie_ops(m) == 1u && god_is_level(m, src, 0), "FadeIn level 0: black");
    /* frame 12: FadeIn (level 1), LoadClut, SetFont, the text's palette animation, then its drawing */
    CHECK(pbs_movie_next_op(m, pos(12, 0, 0), &q) == 0 && pbs_pos_cmp(q, pos(12, 2, 1)) == 0 &&
              pbs_movie_next_op(m, q, &q) == 0 && pbs_pos_cmp(q, pos(12, 5, 1)) == 0 &&
              pbs_movie_next_op(m, q, &q) == -1,
          "frame 12's ops: 12/2/1, 12/5/1");
    g_ncalls = 0;
    CHECK(pbs_movie_run_to(m, pos(12, 5, 1)) == 0 && g_ncalls == 0 && client_is(m, g_px128, 128, 64, 0, CH),
          "12/5/1: the text's palette animation done, nothing drawn");
    {
        const uint8_t *god = pbs_movie_god(m);
        const uint8_t *sys = pbs_movie_sys(m);
        CHECK(memcmp(god + 4 * 224, g_clut[1], 3u) == 0 && memcmp(god + 4 * 225, g_clut[1] + 4, 3u) == 0 &&
                  memcmp(sys + 3 * 234, g_clut[1], 3u) == 0 && memcmp(sys + 3 * 235, g_clut[1] + 4, 3u) == 0 &&
                  god_is_level(m, src, 1),
              "LoadClut 130 into the movie palette, AnimatePortPalette into god 224, 225 (system 234, 235)");
    }
    CHECK(pbs_movie_run_to(m, pbs_pos_frame(13)) == 0 && g_ncalls == 2, "the text drawn (%d calls)", g_ncalls);
    {
        /* "Caption 1": 9 characters, width 45: x = (64 - 45) / 2 = 9, y = 24 + (16 - 12) / 2 = 26;
         * the shadow (colour 235: god 225) at (10, 27) first, then colour 234 (god 224) at (9, 26) */
        const uint8_t *g = g_clut[1];
        int sh = (int)(g[4] ^ g[5]), fg = (int)(g[0] ^ g[1]);
        CHECK(g_calls[0].x == 10 && g_calls[0].y == 27 && g_calls[0].fg == sh && g_calls[0].len == 9 &&
                  g_calls[1].x == 9 && g_calls[1].y == 26 && g_calls[1].fg == fg && pbs_movie_text_shown(m) == 1,
              "DrawTextInRect: centred, one shadow (font height 18 <= 24), the colours through GetColorIndexRGB");
    }
    /* frame 13: LoadPicture 129 (the back port), FadeIn level 1; the rest of 13 from item 3 is inert */
    CHECK(pbs_movie_inert_rest(m, pos(13, 3, 0)) == 1 && pbs_movie_inert_rest(m, pos(13, 0, 0)) == 0 &&
              pbs_movie_inert_rest(m, pos(15, 3, 0)) == 0 && pbs_movie_inert_rest(m, pos(24, 0, 0)) == 0,
          "the inert rest of a frame");
    /* frame 15: the text erased (the front port re-blitted with the display offset) */
    CHECK(pbs_movie_run_to(m, pbs_pos_frame(16)) == 0 && client_is(m, g_px128, 128, 64, 0, CH) &&
              pbs_movie_text_shown(m) == 0,
          "the text erased at its last frame");
    /* frame 18: the FadeIn's last step (level 4) and then the FadeOut's (4 - 1 = 3), in item order */
    CHECK(pbs_movie_next_op(m, pos(18, 0, 0), &q) == 0 && pbs_pos_cmp(q, pos(18, 2, 1)) == 0, "frame 18: FadeIn's op");
    CHECK(pbs_movie_run_to(m, q) == 0 && god_is_level(m, src, 4), "FadeIn's last level: the palette whole");
    {
        int fi, fl;
        uint8_t mp[MPAL];
        memcpy(mp, src, MPAL);
        memcpy(mp + 4 * 224, g_clut[1], 8u);   /* the FadeOut copied the movie palette with the clut */
        CHECK(pbs_movie_next_op(m, q, &q) == 0 && pbs_pos_cmp(q, pos(18, 7, 1)) == 0 && pbs_movie_run_to(m, q) == 0 &&
                  god_is_level(m, mp, 3),
              "frame 18: the FadeOut's level 3 after the FadeIn's 4");
        pbs_movie_last_fade(m, &fi, &fl);
        CHECK(fi == 7 && fl == 3, "the last fade: item 7 level 3");
    }
    CHECK(pbs_movie_run_to(m, pos(12, 0, 0)) == 1 && pbs_pos_cmp(pbs_movie_pos(m), pos(18, 7, 1)) == 0,
          "running behind: 1, nothing changes");
    /* frame 24: the FadeOut's level 0, SwapAndShow 129 (offset 0), FadeIn created */
    CHECK(pbs_movie_run_to(m, pbs_pos_frame(25)) == 0 && client_is(m, g_px129, CW, 0, 0, CH) &&
              pbs_movie_front_pic(m) == 129,
          "SwapAndShow 129");
    pbs_pic_color_table(pbs_pic(129), 1, ctab);
    memcpy(src, ctab, 224u * 4u);
    memcpy(src + 4 * 224, g_clut[1], 8u);
    ok = 1;
    for (i = 26; i <= 34 && ok; i++) {
        ok = pbs_movie_run_to(m, pbs_pos_frame(i)) == 0 && god_is_level(m, src, (i - 1 - 24) / 2 > 4 ? 4 : (i - 1 - 24) / 2);
    }
    CHECK(ok, "the second FadeIn's levels 0..4 over 129's colour table");
    CHECK(pbs_movie_ops(m) == 25u, "ops: 8 FadeIn, 1 text, 8 FadeOut, 8 FadeIn (%u)", (unsigned)pbs_movie_ops(m));
    CHECK(!pbs_movie_failed(m), "no failure (%s)", pbs_movie_message(m));
    pbs_movie_free(m);
    CHECK(hh_live_allocs == live, "freed (%ld)", hh_live_allocs - live);
}

static void test_refusals(void)
{
    static const struct {
        int i;
        int16_t field, value;
        const char *what;
    } bad[] = {{3, 1, 0x83, "LoadClut of an unknown table"},
               {4, 1, 5, "SetFont 5"},
               {5, 3, 0x311, "a text on the front port (0x200)"},
               {5, 2, 0x23E7, "the version string"},
               {5, 1, 140, "another STR# list"},
               {0, 1, 140, "a picture the store does not hold"},
               {0, 3, 7, "another colour base"},
               {2, 1, 0, "a fade of 0 steps"},
               {2, 1, 9, "a fade of 0 ticks per step"},
               {1, 0, 1, "an item of type 1"},
               {8, 1, 300, "SwapAndShow's entries past 236"}};
    unsigned k;
    long live = hh_live_allocs;
    for (k = 0u; k < sizeof bad / sizeof bad[0]; k++) {
        PbsMovieStart s;
        PbsMovie *m = (PbsMovie *)&s;
        PbsItem *it;
        script();
        it = &g_items[bad[k].i];
        if (bad[k].field == 0) {
            it->type = bad[k].value;
        } else if (bad[k].field == 1) {
            it->p1 = bad[k].value;
        } else if (bad[k].field == 2) {
            it->p2 = bad[k].value;
        } else {
            it->p3 = bad[k].value;
        }
        start_of(&s);
        CHECK(pbs_movie_init(&m, &s) == -1 && m == NULL && pbs_movie_init_message()[0] != '\0',
              "refused: %s (%s)", bad[k].what, pbs_movie_init_message());
    }
    {
        PbsMovieStart s;
        PbsMovie *m = NULL;
        script();
        start_of(&s);
        s.movie_pal_size = 100u;
        CHECK(pbs_movie_init(&m, &s) == -1 && m == NULL, "refused: a movie palette under 236 entries");
        start_of(&s);
        s.frame_l = 1;
        CHECK(pbs_movie_init(&m, &s) == -1, "refused: a frame rectangle not at 0, 0");
        start_of(&s);
        s.text.draw = NULL;
        CHECK(pbs_movie_init(&m, &s) == -1, "refused: no text drawing");
    }
    {
        /* an error met while running: a text with colour 10 - 10 = 0 (index 10: findings V1) */
        PbsMovieStart s;
        PbsMovie *m = NULL;
        script();
        g_items[5].p4 = 0;
        start_of(&s);
        CHECK(pbs_movie_init(&m, &s) == 0, "a script with a colour-10 text starts");
        if (m != NULL) {
            CHECK(pbs_movie_run_to(m, pbs_pos_frame(13)) == -1 && pbs_movie_failed(m) &&
                      strstr(pbs_movie_message(m), "V1") != NULL && pbs_movie_run_to(m, pbs_pos_frame(14)) == -1,
                  "the replica stops on GetColorIndexRGB(10) (%s)", pbs_movie_message(m));
            pbs_movie_free(m);
        }
    }
    CHECK(hh_live_allocs == live, "refusals keep nothing (%ld)", hh_live_allocs - live);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    const char *outdir = argc > 2 ? argv[2] : ".";
    int st;
    make_store(outdir);
    st = pbs_assets_open();
    CHECK(st == PBS_OK, "the synthetic store opens (%s: %s)", pbs_status_name(st), pbs_assets_message());
    if (st == PBS_OK) {
        test_run();
        test_refusals();
    }
    pbs_assets_close();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pbs_movie");
}
