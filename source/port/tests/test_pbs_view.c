/*
 * test_pbs_view.c - the warp of the Birth synchronisation (present/bs/pbs_view.c's portable part) and DOS
 * Birth's sync accessor (present/dos/pdos_bsync.h; extension BS3, docs/verify/BRIEF-bs.md 5.2 test 3).
 *
 * A synthetic store (eight pictures and the 44 captions, built here: no game byte) and a script of the
 * Birth's shape (78 items: per scene a LoadPicture one scene ahead, a SwapAndShow with its FadeIn, the
 * scene's texts 200 frames apart lasting 180 frames, the FadeOut; LoadClut and SetFont at 1100; the counts
 * 3, 3, 8, 5, 6, 8, 10, 1), and a synthetic DOS Birth (a list of sync marks on DOS frames).  Checked: the
 * table; W at every row of 3.6 with the fade levels at n = 0, 1, N/2, N; the holds (NONE, ABANDONED, a mark
 * outside the table, never below the current frame); W non-decreasing along the DOS Birth; a jump runs the
 * frames in between (one run_to equals frame-by-frame stepping: client, palette, ops); partition independence
 * (12 random tick partitions give the same f, client and palette at the same DOS frames); every validation
 * failure refused (BS off); pdos_bsync_of on timeline states; no memory kept.
 * Usage: test_pbs_view <gamedata> <outdir> (the game data is not read; the store is built in <outdir>\pbs-view)
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/bs/pbs_assets.h"
#include "../present/bs/pbs_movie.h"
#include "../present/bs/pbs_view.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_bsync.h"
#include "headless/host_headless.h"
#include "pbs_testdata.h"
#include "pdos_check.h"

#define CW 64
#define CH 40
#define MPAL 948u
#define FONT_W 5
#define FONT_H 12
#define NSCENES 8

static const int g_counts[NSCENES] = {3, 3, 8, 5, 6, 8, 10, 1};

/* ---- the store ---------------------------------------------------------------------------------- */
static void make_store(const char *outdir)
{
    static uint8_t f[400000];
    static uint8_t strs[2048];
    static uint8_t px[128 * CH];
    char dir[1100], path[1200];
    uint8_t *pic[NSCENES];
    uint32_t plen[NSCENES], sl = 2u;
    Res r[NSCENES + 1];
    Lzw z;
    FILE *fp;
    int i, x, y, w;
    for (i = 0; i < NSCENES; i++) {
        w = i == 0 ? 128 : CW;
        for (y = 0; y < CH; y++) {
            for (x = 0; x < w; x++) {
                px[y * w + x] = (uint8_t)((x * (i + 2) + y * (7 + i) + i * 11) % (i == 0 ? 150 : 220));
            }
        }
        lzw_init(&z, 8);
        lzw_encode(&z, px, (uint32_t)(w * CH));
        pic[i] = cvpc(&z, w, CH, i == 0 ? 153 : 224, 255, &plen[i]);
        lzw_free(&z);
    }
    for (i = 1; i <= PBS_TEXTS; i++) {
        int k = snprintf((char *)strs + sl + 1u, 64, "Line %d", i);
        strs[sl] = (uint8_t)k;
        sl += 1u + (uint32_t)k;
    }
    wbe16(strs, (uint16_t)PBS_TEXTS);
    r[0].type = "STR#";
    r[0].id = PBS_STR_LIST;
    r[0].data = strs;
    r[0].len = sl;
    for (i = 0; i < NSCENES; i++) {
        r[1 + i].type = "CvPc";
        r[1 + i].id = (int16_t)(PBS_PIC_FIRST + i);
        r[1 + i].data = pic[i];
        r[1 + i].len = plen[i];
    }
    snprintf(dir, sizeof dir, "%s\\pbs-view", outdir);
    (void)_mkdir(dir);
    for (i = 1; i < 5; i++) {
        snprintf(path, sizeof path, "%s\\CivData%d.rsc", dir, i);
        remove(path);
    }
    snprintf(path, sizeof path, "%s\\CivData0.rsc", dir);
    fp = fopen(path, "wb");
    if (fp != NULL) {
        fwrite(f, 1u, rsc_build(f, r, NSCENES + 1), fp);
        fclose(fp);
    }
    for (i = 0; i < NSCENES; i++) {
        free(pic[i]);
    }
    hh_set_datadir(dir);
}

/* ---- the model text ops ------------------------------------------------------------------------- */
static int m_measure(void *ctx, uint16_t hfont, const uint8_t *text, int len, int16_t *w, int16_t *h)
{
    (void)ctx;
    (void)hfont;
    (void)text;
    *w = (int16_t)(FONT_W * len);
    *h = FONT_H;
    return 0;
}

static int m_color(void *ctx, uint32_t colorref)
{
    (void)ctx;
    return (int)((colorref & 0xFFu) ^ ((colorref >> 8) & 0xFFu));
}

static int m_draw(void *ctx, uint8_t *surf, int32_t w, int32_t h, uint16_t hfont, int32_t x, int32_t y,
                  const uint8_t *text, int len, uint8_t fg)
{
    int32_t i, j;
    (void)ctx;
    (void)hfont;
    for (j = y; j < y + FONT_H; j++) {
        for (i = x; i < x + FONT_W * len; i++) {
            if (i >= 0 && j >= 0 && i < w && j < h) {
                surf[j * w + i] = (uint8_t)(fg ^ text[(i - x) / FONT_W]);
            }
        }
    }
    return 0;
}

/* ---- the script of the Birth's shape -------------------------------------------------------------- */
static PbsItem g_items[PBS_ITEMS_MAX];
static int g_nitems;
static int32_t g_sw[NSCENES + 1], g_fo[NSCENES + 1], g_ts[PBS_TEXTS + 1], g_te[PBS_TEXTS + 1];

static void item(int16_t type, int16_t l, int16_t t, int16_t r, int16_t b, int32_t start, int32_t end, int16_t p1,
                 int16_t p2, int16_t p3, int16_t p4)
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

static void script(void)
{
    int k, i, j = 0;
    int32_t f = 1000;
    g_nitems = 0;
    g_sw[1] = f;
    item(6, 0, 0, 0, 0, f, f, PBS_PIC_FIRST, 0, 0, 0);
    item(9, 0, 0, 0, 0, f, f, 0, 224, 64, 0);                 /* picture 128's right half */
    item(3, 0, 0, 0, 0, f, f + 100, 40, 0, 224, 0);
    item(2, 0, 0, 0, 0, f + 100, f + 100, 0x82, 224, 2, 0);   /* LoadClut 130 at 224 */
    item(5, 0, 0, 0, 0, f + 100, f + 100, 3, 18, 0, 0);       /* SetFont 3 */
    for (k = 1; k <= NSCENES; k++) {
        int32_t t = g_sw[k] + 100;
        if (k < NSCENES) {
            item(6, 0, 0, 0, 0, t, t, (int16_t)(PBS_PIC_FIRST + k), 0, 0, 0);   /* one scene ahead */
        }
        for (i = 0; i < g_counts[k - 1]; i++) {
            j++;
            g_ts[j] = t;
            g_te[j] = t + (j == PBS_TEXTS ? 280 : 180);
            item(7, 0, 24, CW, CH, g_ts[j], g_te[j], PBS_STR_LIST, (int16_t)j, 0x111, 224);
            t += 200;
        }
        g_fo[k] = k == NSCENES ? g_te[j] + 20 : t;
        item(4, 0, 0, 0, 0, g_fo[k], g_fo[k] + 100, 40, 0, 224, 0);
        if (k < NSCENES) {
            g_sw[k + 1] = g_fo[k] + 100;
            item(9, 0, 0, 0, 0, g_sw[k + 1], g_sw[k + 1], 0, 224, 0, 0);
            item(3, 0, 0, 0, 0, g_sw[k + 1], g_sw[k + 1] + 100, 40, 0, 224, 0);
        }
    }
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
    s->frame = 1000;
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
    s->font_index = 2;
    s->window_font_height = 14;
    s->text.measure = m_measure;
    s->text.color = m_color;
    s->text.draw = m_draw;
}

/* ---- a synthetic DOS Birth: its marks on DOS frames ------------------------------------------------ */
typedef struct Mark {
    uint32_t at;
    int phase, k;
    uint32_t len;
} Mark;
static Mark g_marks[200];
static int g_nmarks;
static uint32_t g_dos_end;                 /* the last mark's frame (SETUP) */

static void mark(uint32_t at, int phase, int k, uint32_t len)
{
    g_marks[g_nmarks].at = at;
    g_marks[g_nmarks].phase = phase;
    g_marks[g_nmarks].k = k;
    g_marks[g_nmarks].len = len;
    g_nmarks++;
}

/* DOS's order (TIMING 5.5): per picture its fades (picture 1: PRE stays during its fade to black), then
 * per line its draw (10 frames after its event) and its clear at the next event; the end's wait(180),
 * the post-Birth fade, the hand-over */
static void dos_birth(void)
{
    uint32_t t = 0u;
    int k, i, j = 0;
    g_nmarks = 0;
    mark(t, PDOS_BS_PRE, 0, 0u);
    t += 20u;
    for (k = 1; k <= NSCENES; k++) {
        if (k >= 2) {
            mark(t, PDOS_BS_FADE_OUT, k, 48u);
        }
        t += k == 1 ? 49u : 48u;
        mark(t, PDOS_BS_FADE_IN, k, 48u);
        t += 48u;
        mark(t, PDOS_BS_PIC, k, 0u);
        t += 15u;
        for (i = 0; i < g_counts[k - 1]; i++) {
            j++;
            mark(t, PDOS_BS_TEXT, j, 0u);
            t += 100u + (uint32_t)((j * 37) % 230);
            if (j < PBS_TEXTS) {
                mark(t, PDOS_BS_CLEAR, j, 0u);   /* the next event's strip clear */
                t += 10u;
            }
        }
        t += 5u;                            /* the marker line's draws */
    }
    t += 180u + 95u;                        /* EOF, wait(180) */
    mark(t, PDOS_BS_POST_FADE, 0, 30u);
    t += 30u;
    mark(t, PDOS_BS_SETUP, 0, 0u);
    g_dos_end = t;
}

static void dos_state(uint32_t frame, PdosBsync *s)
{
    int i;
    memset(s, 0, sizeof *s);
    s->frame = frame;
    for (i = 0; i < g_nmarks && g_marks[i].at <= frame; i++) {
        s->phase = g_marks[i].phase;
        s->k = g_marks[i].k;
        s->start = g_marks[i].at;
        s->len = g_marks[i].len;
    }
}

static PdosBsync bs(int phase, int k, uint32_t start, uint32_t len, uint32_t frame)
{
    PdosBsync s;
    memset(&s, 0, sizeof s);
    s.phase = phase;
    s.k = k;
    s.start = start;
    s.len = len;
    s.frame = frame;
    return s;
}

/* ---- the tests ------------------------------------------------------------------------------------- */
static PbsWarp g_w;

static void test_table(void)
{
    const char *why = "";
    int k, j, ok = 1;
    script();
    CHECK(g_nitems == 78, "the script of the Birth's shape: 78 items (%d)", g_nitems);
    CHECK(pbs_warp_table(g_items, g_nitems, &g_w, &why) == 0, "the table (%s)", why);
    for (k = 1; k <= NSCENES; k++) {
        ok &= g_w.sw[k] == g_sw[k] && g_w.out[k].start == g_fo[k] && g_w.in[k].start == g_sw[k] &&
              g_w.in[k].steps == 40 && g_w.in[k].tps == 2 && g_w.out[k].steps == 40 && g_w.out[k].tps == 2;
    }
    for (j = 1; j <= PBS_TEXTS; j++) {
        ok &= g_w.ts[j] == g_ts[j] && g_w.te[j] == g_te[j];
    }
    CHECK(ok && g_w.sw[1] == 1000 && g_w.sw[2] == 1800 && g_w.out[1].start == 1700 && g_w.ts[1] == 1100 &&
              g_w.te[1] == 1280 && g_w.out[NSCENES].start == 11400 && g_w.end == 11501,
          "SW, FO, TS, TE and the end (11501) as the script has them");
}

static void test_rows(void)
{
    PdosBsync s;
    int k, j, ok;
    /* PRE */
    s = bs(PDOS_BS_PRE, 0, 0u, 0u, 7u);
    CHECK(pbs_warp_frame(&g_w, &s, 999) == 1000, "PRE: SW[1] = 1000");
    /* FADE_IN(k): level floor(40 n / N) at n = 0, 1, N / 2, N, and past N */
    ok = 1;
    for (k = 1; k <= NSCENES; k++) {
        uint32_t st = 500u * (uint32_t)k;
        s = bs(PDOS_BS_FADE_IN, k, st, 48u, st);
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k];
        s.frame = st + 1u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k];          /* 40 / 48 = 0 */
        s.frame = st + 24u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k] + 40;     /* level 20 */
        s.frame = st + 48u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k] + 80;     /* full: level 40 */
        s.frame = st + 60u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k] + 80;
    }
    CHECK(ok, "FADE_IN(k): SW[k] + 2 floor(40 n / N) at n = 0, 1, 24, 48 (and past N)");
    ok = 1;
    for (k = 1; k <= NSCENES; k++) {
        s = bs(PDOS_BS_PIC, k, 10u, 0u, 99u);
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_sw[k] + 99;
    }
    CHECK(ok, "PIC(k): SW[k] + 99");
    ok = 1;
    for (j = 1; j <= PBS_TEXTS; j++) {
        s = bs(PDOS_BS_TEXT, j, 10u, 0u, 300u);
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_ts[j];
        s.phase = PDOS_BS_CLEAR;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_te[j];
    }
    CHECK(ok, "TEXT(j): TS[j], CLEAR(j): TE[j] for the 44 texts");
    ok = 1;
    for (k = 2; k <= NSCENES; k++) {
        s = bs(PDOS_BS_FADE_OUT, k, 100u, 48u, 100u);
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_fo[k - 1];
        s.frame = 101u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_fo[k - 1];
        s.frame = 124u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_fo[k - 1] + 40;
        s.frame = 148u;
        ok &= pbs_warp_frame(&g_w, &s, 0) == g_fo[k - 1] + 80;  /* black */
    }
    CHECK(ok, "FADE_OUT(k): FO[k - 1] + 2 floor(40 n / N), black at n = N");
    s = bs(PDOS_BS_BUILDING, 0, 10u, 0u, 20u);
    CHECK(pbs_warp_frame(&g_w, &s, 0) == g_te[PBS_TEXTS], "BUILDING: TE[44]");
    s = bs(PDOS_BS_POST_FADE, 0, 200u, 30u, 200u);
    ok = pbs_warp_frame(&g_w, &s, 0) == 11400;
    s.frame = 201u;
    ok &= pbs_warp_frame(&g_w, &s, 0) == 11402;                /* 40 / 30 = 1 */
    s.frame = 215u;
    ok &= pbs_warp_frame(&g_w, &s, 0) == 11440;
    s.frame = 230u;
    ok &= pbs_warp_frame(&g_w, &s, 0) == 11480;
    CHECK(ok, "POST_FADE: FO[8] + 2 floor(40 n / 30) at n = 0, 1, 15, 30");
    s = bs(PDOS_BS_POST_FADE, 0, 200u, 30u, 200u);
    CHECK(pbs_warp_frame(&g_w, &s, 11380) == 11400 && 11380 == g_te[PBS_TEXTS],
          "POST_FADE passes TE[44] at its first frame");
    s = bs(PDOS_BS_SETUP, 0, 300u, 0u, 300u);
    CHECK(pbs_warp_frame(&g_w, &s, 11480) == 11501, "SETUP: the movie's end 11501");
    /* the holds */
    s = bs(PDOS_BS_ABANDONED, 0, 0u, 0u, 5000u);
    CHECK(pbs_warp_frame(&g_w, &s, 4321) == 4321, "ABANDONED: f held");
    s = bs(PDOS_BS_NONE, 0, 0u, 0u, 5000u);
    CHECK(pbs_warp_frame(&g_w, &s, 4321) == 4321, "NONE: f held");
    s = bs(PDOS_BS_TEXT, 45, 0u, 0u, 5000u);
    ok = pbs_warp_frame(&g_w, &s, 4321) == 4321;
    s = bs(PDOS_BS_FADE_IN, 9, 0u, 48u, 5000u);
    ok &= pbs_warp_frame(&g_w, &s, 4321) == 4321;
    s = bs(PDOS_BS_FADE_OUT, 1, 0u, 48u, 5000u);
    ok &= pbs_warp_frame(&g_w, &s, 4321) == 4321;
    s = bs(PDOS_BS_CLEAR, 0, 0u, 0u, 5000u);
    ok &= pbs_warp_frame(&g_w, &s, 4321) == 4321;
    CHECK(ok, "a mark outside the table (line 45, picture 9, FADE_OUT(1), CLEAR(0)): f held");
    s = bs(PDOS_BS_TEXT, 1, 0u, 0u, 5000u);
    CHECK(pbs_warp_frame(&g_w, &s, 4321) == 4321, "never below the current frame (TEXT(1) after 4321)");
    s = bs(PDOS_BS_FADE_IN, 3, 1000u, 0u, 990u);
    CHECK(pbs_warp_frame(&g_w, &s, 0) == g_sw[3] + 80, "a fade of length 0 (or n before its start): its full level");
}

static void test_monotone(void)
{
    PdosBsync s;
    uint32_t fr;
    int32_t f = 999, prev = 999, texts = 0, last_text = 0;
    int ok = 1, order = 1;
    dos_birth();
    for (fr = 0u; fr <= g_dos_end + 50u; fr++) {
        int32_t w;
        dos_state(fr, &s);
        w = pbs_warp_frame(&g_w, &s, 0);    /* W itself, without the hold */
        ok &= w >= prev;
        prev = w;
        f = pbs_warp_frame(&g_w, &s, f);
        if (s.phase == PDOS_BS_TEXT && s.k != last_text) {
            order &= s.k == last_text + 1 && f == g_ts[s.k];
            last_text = s.k;
            texts++;
        }
    }
    CHECK(ok, "W is non-decreasing along the DOS Birth's marks (%u frames)", (unsigned)g_dos_end);
    CHECK(order && texts == PBS_TEXTS && f == 11501, "the 44 lines in order, each at its TS; the end at 11501 (%d)",
          (int)f);
}

static int frames_equal(const PbsMovie *a, const PbsMovie *b)
{
    int32_t wa, ha, wb, hb;
    const uint8_t *ca = pbs_movie_client(a, &wa, &ha);
    const uint8_t *cb = pbs_movie_client(b, &wb, &hb);
    return wa == wb && ha == hb && memcmp(ca, cb, (size_t)wa * (size_t)ha) == 0 &&
           memcmp(pbs_movie_sys(a), pbs_movie_sys(b), 768u) == 0 &&
           memcmp(pbs_movie_god(a), pbs_movie_god(b), PBS_GOD_ENTRIES * 4u) == 0 &&
           pbs_movie_front_pic(a) == pbs_movie_front_pic(b) && pbs_movie_text_shown(a) == pbs_movie_text_shown(b);
}

static void test_jumps(void)
{
    static const int32_t at[] = {1000, 1099, 1100, 1450, 1690, 1760, 1800, 2085, 4430, 9000, 11380, 11440, 11501};
    PbsMovieStart st;
    PbsMovie *a = NULL, *b = NULL;
    int32_t f = 999;
    int i, ok = 1;
    start_of(&st);
    if (pbs_movie_init(&a, &st) != 0 || pbs_movie_init(&b, &st) != 0) {
        CHECK(0, "two replicas (%s)", pbs_movie_init_message());
        pbs_movie_free(a);
        pbs_movie_free(b);
        return;
    }
    for (i = 0; i < (int)(sizeof at / sizeof at[0]); i++) {
        for (; f < at[i]; f++) {
            ok &= pbs_movie_run_to(b, pbs_pos_frame(f + 2)) == 0;   /* b: frame by frame */
        }
        ok &= pbs_movie_run_to(a, pbs_pos_frame(at[i] + 1)) == 0;   /* a: one jump */
        ok &= frames_equal(a, b) && pbs_movie_ops(a) == pbs_movie_ops(b);
    }
    CHECK(ok && !pbs_movie_failed(a), "a jump runs every frame in between: one run_to per point equals frame-by-frame "
          "stepping (client, palette, god palette, picture, text, ops) at 13 points (%s)", pbs_movie_message(a));
    CHECK(pbs_movie_front_pic(a) == PBS_PIC_FIRST + 7 && pbs_movie_text_shown(a) == 0,
          "at the end: picture 135 in front, no caption");
    CHECK(pbs_movie_run_to(a, pbs_pos_frame(5000)) == 1, "running backward changes nothing (1)");
    pbs_movie_free(a);
    pbs_movie_free(b);
}

static uint32_t fnv(const PbsMovie *m)
{
    int32_t w, h, i;
    const uint8_t *c = pbs_movie_client(m, &w, &h);
    const uint8_t *s = pbs_movie_sys(m);
    uint32_t v = 2166136261u;
    for (i = 0; i < w * h; i++) {
        v = (v ^ c[i]) * 16777619u;
    }
    for (i = 0; i < 768; i++) {
        v = (v ^ s[i]) * 16777619u;
    }
    return v;
}

static void test_partitions(void)
{
    static const uint32_t checks[] = {0u, 70u, 117u, 300u, 1000u, 2200u, 3333u, 5000u, 7000u, 9000u, 0u};
    enum { NCHECK = sizeof checks / sizeof checks[0] };
    uint32_t want_hash[NCHECK], cks[NCHECK];
    int32_t want_f[NCHECK];
    PbsMovieStart st;
    uint32_t seed = 12345u;
    int p, c, ok = 1, ran = 0;
    memcpy(cks, checks, sizeof cks);
    cks[NCHECK - 1] = g_dos_end + 10u;
    start_of(&st);
    for (p = 0; p <= 12; p++) {             /* p 0: every DOS frame (the reference); 1..12: random ticks */
        PbsMovie *m = NULL;
        PdosBsync s;
        uint32_t fr = 0u;
        int32_t f = 999;
        c = 0;
        if (pbs_movie_init(&m, &st) != 0) {
            ok = 0;
            break;
        }
        for (;;) {
            dos_state(fr, &s);
            f = pbs_warp_frame(&g_w, &s, f);
            if (pbs_movie_run_to(m, pbs_pos_frame(f + 1)) < 0) {
                ok = 0;
                break;
            }
            if (fr == cks[c]) {
                if (p == 0) {
                    want_f[c] = f;
                    want_hash[c] = fnv(m);
                } else {
                    ok &= want_f[c] == f && want_hash[c] == fnv(m);
                }
                if (++c == NCHECK) {
                    break;
                }
            }
            if (p == 0) {
                fr++;
            } else {
                uint32_t gap;
                seed = seed * 1103515245u + 12345u;
                gap = 1u + (seed >> 16) % 120u;
                fr = fr + gap < cks[c] ? fr + gap : cks[c];   /* the check frames are ticks of every partition */
            }
        }
        ran += c == NCHECK;
        pbs_movie_free(m);
    }
    CHECK(ok && ran == 13, "partition independence: 12 random tick partitions give the reference's f, client and "
          "palette at %d DOS frames (%d runs complete)", (int)NCHECK, ran);
}

static void refuse(const char *what, void (*mutate)(void))
{
    PbsWarp w;
    const char *why = "";
    script();
    mutate();
    CHECK(pbs_warp_table(g_items, g_nitems, &w, &why) == -1 && why[0] != '\0', "refused: %s (%s)", what, why);
}

static int find(int type, int nth)
{
    int i, n = 0;
    for (i = 0; i < g_nitems; i++) {
        if (g_items[i].type == type && n++ == nth) {
            return i;
        }
    }
    return -1;
}

static void m_type8(void)
{
    g_items[10].type = 8;
}
static void m_swap7(void)
{
    g_items[find(9, 7)].type = 6;
}
static void m_text_list(void)
{
    g_items[find(7, 4)].p1 = 137;
}
static void m_text_order(void)
{
    g_items[find(7, 5)].p2 = 7;
}
static void m_text_len(void)
{
    g_items[find(7, 2)].end = g_items[find(7, 2)].start;
}
static void m_fade_steps(void)
{
    g_items[find(3, 2)].p1 = 0;
}
static void m_fade_in_at(void)
{
    g_items[find(3, 4)].start += 1;
}
static void m_fade_out_count(void)
{
    g_items[find(4, 3)].type = 2;      /* a LoadClut in its place */
}
static void m_fade_out_scene(void)
{
    g_items[find(4, 2)].end += 40;      /* reaches past SW[4] */
}
static void m_fade_long(void)
{
    g_items[find(4, 0)].p1 = 300;       /* 100 frames / 300 steps: no ticks per step */
}

static void test_refusals(void)
{
    PbsWarp w;
    const char *why = "";
    CHECK(pbs_warp_table(g_items, 0, &w, &why) == -1, "refused: no script");
    refuse("an item type the Birth has not (8)", m_type8);
    refuse("seven SwapAndShow items", m_swap7);
    refuse("a text of another STR# list", m_text_list);
    refuse("texts out of order", m_text_order);
    refuse("a text that ends at its start", m_text_len);
    refuse("a fade of 0 steps", m_fade_steps);
    refuse("a FadeIn not at its SwapAndShow", m_fade_in_at);
    refuse("seven FadeOut items", m_fade_out_count);
    refuse("a FadeOut past its scene's end", m_fade_out_scene);
    refuse("a fade without ticks per step", m_fade_long);
    script();
}

static void test_bsync_of(void)
{
    static PdosTl b, p;
    PdosBsync s;
    memset(&b, 0, sizeof b);
    memset(&p, 0, sizeof p);
    b.prog = pdos_birth_prog;
    b.seq = PDOS_SEQ_BIRTH;
    b.state = PDOS_TL_RUN;
    b.frame = 500u;
    b.grid.t0_us = 22687300u;
    b.v.birth.bs_phase = PDOS_BS_TEXT;
    b.v.birth.bs_k = 7;
    b.v.birth.bs_start = 450u;
    b.v.birth.bs_len = 0u;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_TEXT && s.k == 7 && s.start == 450u && s.len == 0u && s.frame == 500u &&
              s.t0_us == 22687300u,
          "pdos_bsync_of: a running Birth's mark, its frame and t0");
    b.state = PDOS_TL_DONE;
    b.v.birth.bs_phase = PDOS_BS_SETUP;
    pdos_bsync_of(&b, NULL, &s);
    CHECK(s.phase == PDOS_BS_SETUP, "a Birth at its hand-over (DONE): SETUP");
    p.prog = pdos_birth_prog;
    p.seq = PDOS_SEQ_FX_FADE;
    p.state = PDOS_TL_RUN;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_ABANDONED, "the post-Birth timeline of C.8.8 running: ABANDONED");
    p.state = PDOS_TL_IDLE;
    b.state = PDOS_TL_ABANDONED;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_ABANDONED && s.frame == 500u, "an abandoned Birth: ABANDONED");
    b.state = PDOS_TL_IDLE;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_NONE, "an idle Birth: NONE");
    b.state = PDOS_TL_RUN;
    b.seq = PDOS_SEQ_FX_FADE;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_NONE, "a timeline of another sequence: NONE");
    b.seq = PDOS_SEQ_BIRTH;
    b.prog = NULL;
    pdos_bsync_of(&b, &p, &s);
    CHECK(s.phase == PDOS_BS_NONE, "another program: NONE");
    pdos_bsync_of(NULL, NULL, &s);
    CHECK(s.phase == PDOS_BS_NONE && pdos_bsync(&s) == PDOS_BS_NONE, "no timeline, and the sequencer's idle Birth: NONE");
    CHECK(strcmp(pdos_bsync_name(PDOS_BS_POST_FADE), "post_fade") == 0 && strcmp(pdos_bsync_name(PDOS_BS_PRE), "pre") == 0 &&
              strcmp(pdos_bsync_name(99), "?") == 0,
          "the phase names");
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    int st;
    if (argc < 3) {
        printf("usage: test_pbs_view <gamedata> <outdir>\n");
        return 2;
    }
    make_store(argv[2]);
    st = pbs_assets_open();
    CHECK(st == PBS_OK, "the synthetic store opens (%s: %s)", pbs_status_name(st), pbs_assets_message());
    test_table();
    test_rows();
    test_refusals();
    test_bsync_of();
    if (st == PBS_OK) {
        test_monotone();
        test_jumps();
        test_partitions();
    }
    pbs_assets_close();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pbs_view");
}
