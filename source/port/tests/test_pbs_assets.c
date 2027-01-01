/*
 * test_pbs_assets.c - the Windows Birth's asset store of BS (present/bs/pbs_assets.c; extension BS1,
 * docs/verify/BRIEF-bs.md 5.2 test 1, portable part).
 *
 * Synthetic vectors only (no game byte): Mac resource files built here with the core's precedence
 * across files and within one file, a missing file skipped, a malformed map, a missing resource; GIF LZW
 * streams built here from an independent model (clear codes, KwKwK, the code width growing to 12,
 * sub-block boundaries of 1, 7 and 255 bytes), the decompressor's two tile effects (findings H11, C15)
 * on 512 x 300 pictures, the colour table with its 236 clamp, and the refusals (truncated, a code beyond
 * the table, output past the end, a table overflow without a clear, bad headers).  With the game data
 * (argv[1]) the store also opens the user's CivData*.rsc and checks the eight pictures' sizes and the
 * 44 captions; nothing of them is stored here.
 * Usage: test_pbs_assets <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../present/bs/pbs_assets.h"
#include "headless/host_headless.h"
#include "pdos_check.h"
#include "pbs_testdata.h"

static long first_diff(const uint8_t *expect, const PbsPic *p, size_t n)
{
    size_t i;
    for (i = 0u; i < n; i++) {
        if (p->px[i] != expect[i]) {
            return (long)i;
        }
    }
    return -1;
}

static uint8_t *expected(const Lzw *z, size_t n, uint8_t base)
{
    uint8_t *e = (uint8_t *)calloc(n + 5u, 1u);
    size_t i;
    for (i = 0u; i < n && i < z->npx; i++) {
        e[i] = (uint8_t)(z->ideal[i] + base + 10u);
    }
    return e;
}

static uint32_t g_rand = 12345u;
static uint32_t rnd(void)
{
    g_rand = g_rand * 1103515245u + 12345u;
    return (g_rand >> 16) & 0x7FFFu;
}

static void test_decode_basic(void)
{
    Lzw z;
    PbsPic p;
    uint32_t len;
    uint8_t *r, *e;
    int i, d;
    static const uint8_t lit[32] = {0, 1, 2, 3, 3, 2, 1, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                    3, 0, 3, 0, 1, 2, 1, 2, 0, 0, 0, 0, 3, 3, 3, 3};
    lzw_init(&z, 2);
    emit(&z, z.clear);
    for (i = 0; i < 32; i++) {
        emit(&z, lit[i]);
    }
    emit(&z, z.eoi);
    lzw_flush(&z);
    r = cvpc(&z, 8, 4, 4, 255, &len);
    d = pbs_cvpc_decode(r, len, 0u, &p);
    CHECK(d == PBS_DEC_OK && p.w == 8 && p.h == 4 && p.ncolors == 4 && p.min_code == 2 && p.px_size == 37u,
          "basic: decode %s %ux%u", pbs_decode_name(d), p.w, p.h);
    e = expected(&z, 32u, 0u);
    CHECK(d == PBS_DEC_OK && first_diff(e, &p, 37u) < 0, "basic: pixels (literal + 10), the 5 extra bytes 0");
    pbs_pic_free(&p);
    free(e);
    /* colour base 7: literal + 17 */
    d = pbs_cvpc_decode(r, len, 7u, &p);
    e = expected(&z, 32u, 7u);
    CHECK(d == PBS_DEC_OK && first_diff(e, &p, 32u) < 0 && p.base == 7u, "basic: colour base 7");
    pbs_pic_free(&p);
    free(e);
    free(r);
    lzw_free(&z);
}

/* a 100 x 80 picture of runs and noise (KwKwK, long strings, the width to 12, clears), in sub-blocks
 * of 1, 7 and 255 bytes */
static void test_decode_greedy(void)
{
    static uint8_t px[100 * 80];
    static const int blks[3] = {1, 7, 255};
    Lzw z;
    size_t i;
    int k;
    for (i = 0u; i < sizeof px; i++) {
        if (i < 3000u) {
            px[i] = (uint8_t)((i / 37u) % 3u == 0u ? 200u : (uint8_t)((i / 5u) % 7u));
        } else if (i < 3400u) {
            px[i] = 77u;                     /* one long run: KwKwK */
        } else {
            px[i] = (uint8_t)rnd();
        }
    }
    lzw_init(&z, 8);
    lzw_encode(&z, px, sizeof px);
    CHECK(z.npx == sizeof px && !z.overflow && z.maxw == 12, "greedy: the model reproduces the input (%u px), width 12 (%d)",
          (unsigned)z.npx, z.maxw);
    CHECK(memcmp(z.ideal, px, sizeof px) == 0, "greedy: the model's output is the input");
    for (k = 0; k < 3; k++) {
        PbsPic p;
        uint32_t len;
        uint8_t *r = cvpc(&z, 100, 80, 256, blks[k], &len);
        uint8_t *e = expected(&z, sizeof px, 0u);
        int d = pbs_cvpc_decode(r, len, 0u, &p);
        long f = d == PBS_DEC_OK ? first_diff(e, &p, sizeof px + 5u) : -2;
        CHECK(f == -1, "greedy, sub-blocks of %d: %s, first difference %ld", blks[k], pbs_decode_name(d), f);
        pbs_pic_free(&p);
        free(e);
        free(r);
    }
    lzw_free(&z);
}

/* literals up to pixel `upto` (exclusive), a clear every 1500 codes; the model's position */
static void fill_literals(Lzw *z, size_t upto)
{
    int since = 0;
    while (z->npx < upto) {
        if (since == 1500) {
            emit(z, z->clear);
            since = 0;
        }
        emit(z, (int)(z->npx * 7u % 200u) + 1);
        since++;
    }
}

/* findings H11: the string "xyz" at 65535..65537 crosses the first 64 KB tile boundary of a 512-wide
 * picture; at the next row-end test the core copies its 2 bytes past the row end, backwards from the
 * end, through the selector of the last write (tile 0) at the same offsets: pixel 2 := pixel 65538
 * (not yet written: 0) and pixel 1 := pixel 65537 ('z') */
static void test_h11(void)
{
    Lzw z;
    PbsPic p;
    uint32_t len;
    uint8_t *r, *e;
    int d, xyz;
    const uint8_t x = 3u, y = 4u, zc = 5u;
    lzw_init(&z, 8);
    fill_literals(&z, 64000u);
    emit(&z, z.clear);
    emit(&z, x);                             /* first after the clear */
    emit(&z, y);                             /* eoi+1 = "xy" */
    emit(&z, zc);                            /* eoi+2 = "yz" */
    emit(&z, z.eoi + 1);                     /* "xy"; eoi+3 = "zx" */
    emit(&z, zc);                            /* eoi+4 = "xyz" */
    xyz = z.eoi + 4;
    {
        int since = 0;
        while (z.npx < 65535u) {
            emit(&z, (int)(z.npx * 3u % 150u) + 20);
            since++;
        }
        (void)since;
    }
    emit(&z, xyz);                           /* "xyz" at 65535..65537 */
    fill_literals(&z, 512u * 300u);
    emit(&z, z.eoi);
    lzw_flush(&z);
    CHECK(z.npx == 512u * 300u && z.ideal[65535] == x && z.ideal[65537] == zc, "h11: the model");
    r = cvpc(&z, 512, 300, 256, 255, &len);
    e = expected(&z, 512u * 300u, 0u);
    e[2] = 0u;                               /* pixel 65538, unwritten then */
    e[1] = (uint8_t)(zc + 10u);              /* pixel 65537 */
    d = pbs_cvpc_decode(r, len, 0u, &p);
    CHECK(d == PBS_DEC_OK && first_diff(e, &p, 512u * 300u + 5u) == -1,
          "h11: decode %s, first difference %ld", pbs_decode_name(d), d == PBS_DEC_OK ? first_diff(e, &p, 512u * 300u + 5u) : -2);
    pbs_pic_free(&p);
    free(e);
    free(r);
    lzw_free(&z);
}

/* findings C15: a KwKwK string "aa" at 65534..65535 ends at the tile boundary; its last byte goes
 * through the far pointer destPos - 1 = tile 1 : FFFFh (later overwritten by pixel 131071's own code),
 * so pixel 65535 stays 0 */
static void test_c15(void)
{
    Lzw z;
    PbsPic p;
    uint32_t len;
    uint8_t *r, *e;
    int d;
    lzw_init(&z, 8);
    fill_literals(&z, 65533u);
    emit(&z, 9);                             /* 'a' at 65533 (not the first code after a clear) */
    emit(&z, z.next);                        /* KwKwK: "aa" at 65534..65535 */
    fill_literals(&z, 512u * 300u);
    emit(&z, z.eoi);
    lzw_flush(&z);
    CHECK(z.npx == 512u * 300u && z.ideal[65535] == 9u, "c15: the model");
    r = cvpc(&z, 512, 300, 256, 255, &len);
    e = expected(&z, 512u * 300u, 0u);
    e[65535] = 0u;
    d = pbs_cvpc_decode(r, len, 0u, &p);
    CHECK(d == PBS_DEC_OK && first_diff(e, &p, 512u * 300u + 5u) == -1,
          "c15: decode %s, first difference %ld", pbs_decode_name(d), d == PBS_DEC_OK ? first_diff(e, &p, 512u * 300u + 5u) : -2);
    pbs_pic_free(&p);
    free(e);
    free(r);
    lzw_free(&z);
}

/* a decode expected to fail: never keeps a picture */
static int refused(const uint8_t *r, uint32_t len, PbsPic *p)
{
    int d = pbs_cvpc_decode(r, len, 0u, p);
    if (d == PBS_DEC_OK) {
        pbs_pic_free(p);
    }
    return d;
}

static void test_refusals(void)
{
    Lzw z;
    PbsPic p;
    uint32_t len;
    uint8_t *r;
    int i, d;
    long live = hh_live_allocs;
    /* truncated: the 8x4 stream cut in half */
    lzw_init(&z, 2);
    emit(&z, z.clear);
    for (i = 0; i < 32; i++) {
        emit(&z, i % 4);
    }
    emit(&z, z.eoi);
    lzw_flush(&z);
    r = cvpc(&z, 8, 4, 4, 255, &len);
    d = refused(r, 6u + 12u + 4u, &p);
    CHECK(d == PBS_DEC_TRUNCATED && p.px == NULL, "refusal: truncated stream (%s)", pbs_decode_name(d));
    d = refused(r, 5u, &p);
    CHECK(d == PBS_DEC_HEADER, "refusal: a 5-byte resource (%s)", pbs_decode_name(d));
    d = refused(r, 6u + 11u, &p);
    CHECK(d == PBS_DEC_HEADER, "refusal: the colours cut (%s)", pbs_decode_name(d));
    r[4] = 11u;
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_HEADER, "refusal: minimum code size 11 (%s)", pbs_decode_name(d));
    r[4] = 2u;
    r[0] = 0u;
    r[1] = 0u;
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_SIZE, "refusal: width 0 (%s)", pbs_decode_name(d));
    free(r);
    /* output past the end: 33 literals into 8 x 4 */
    r = cvpc(&z, 8, 3, 4, 255, &len);
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_PAST_END, "refusal: output past width * height (%s)", pbs_decode_name(d));
    free(r);
    lzw_free(&z);
    /* a code beyond the next free one */
    lzw_init(&z, 2);
    emit(&z, z.clear);
    emit(&z, 1);
    emit(&z, 2);
    emit(&z, 3);                             /* next 8: the width 4 */
    emit(&z, z.next + 1);
    emit(&z, z.eoi);
    lzw_flush(&z);
    r = cvpc(&z, 8, 4, 4, 255, &len);
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_CODE, "refusal: a code beyond the table (%s)", pbs_decode_name(d));
    free(r);
    lzw_free(&z);
    /* a 4097th entry without a clear: 4000 literals into 64 x 64 */
    lzw_init(&z, 8);
    emit(&z, z.clear);
    for (i = 0; i < 4000; i++) {
        emit(&z, i % 251);
    }
    emit(&z, z.eoi);
    lzw_flush(&z);
    CHECK(z.overflow, "refusal: the model overflows too");
    r = cvpc(&z, 64, 64, 256, 255, &len);
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_TABLE, "refusal: the table full without a clear (%s)", pbs_decode_name(d));
    free(r);
    lzw_free(&z);
    /* a stream without the end code: fewer bytes than codes (EOI cut, terminator only) */
    lzw_init(&z, 2);
    emit(&z, z.clear);
    for (i = 0; i < 32; i++) {
        emit(&z, i % 4);
    }
    lzw_flush(&z);
    r = cvpc(&z, 8, 4, 4, 255, &len);
    d = refused(r, len, &p);
    CHECK(d == PBS_DEC_TRUNCATED || d == PBS_DEC_PAST_END, "refusal: no end code (%s)", pbs_decode_name(d));
    free(r);
    lzw_free(&z);
    CHECK(hh_live_allocs == live, "refusals keep nothing (%ld)", hh_live_allocs - live);
}

static void test_color_table(void)
{
    PbsPic p;
    uint8_t t[1024];
    int i, bad = 0;
    memset(&p, 0, sizeof p);
    p.ncolors = 153u;
    for (i = 0; i < 768; i++) {
        p.rgb[i] = (uint8_t)(i * 7 + 1);
    }
    pbs_pic_color_table(&p, 1, t);
    for (i = 0; i < 256; i++) {
        int expect_rgb = i < 153;
        uint8_t fl = i < 236 ? 1u : 0u;
        if (t[4 * i + 3] != fl || (expect_rgb && (t[4 * i] != p.rgb[3 * i] || t[4 * i + 2] != p.rgb[3 * i + 2])) ||
            (!expect_rgb && (t[4 * i] | t[4 * i + 1] | t[4 * i + 2]) != 0u)) {
            bad++;
        }
    }
    CHECK(bad == 0, "colour table: base 0, 153 colours, flags 1 to 235, zero above (%d bad)", bad);
    p.base = 20u;
    p.ncolors = 230u;
    pbs_pic_color_table(&p, 0, t);
    bad = 0;
    for (i = 0; i < 256; i++) {
        int file = i >= 20 && i < 236;
        if (t[4 * i + 3] != 0u || (file && t[4 * i + 1] != p.rgb[3 * (i - 20) + 1]) ||
            (!file && (t[4 * i] | t[4 * i + 1] | t[4 * i + 2]) != 0u)) {
            bad++;
        }
    }
    CHECK(bad == 0, "colour table: base 20, 230 colours clamped to 216, no palette device (%d bad)", bad);
}

static void test_rsc_find(void)
{
    static uint8_t f[4096];
    static const uint8_t a[3] = {1, 2, 3}, b[2] = {4, 5}, c[1] = {6};
    Res r[4] = {{"CvPc", 128, a, 3}, {"STR#", 139, b, 2}, {"CvPc", 129, c, 1}, {"CvPc", 128, b, 2}};
    uint32_t len = rsc_build(f, r, 4), off = 0, n = 0;
    int k = pbs_rsc_find(f, len, "CvPc", 128, &off, &n);
    CHECK(k == 1 && n == 2u && memcmp(f + off, b, 2u) == 0, "rsc: the last reference with the id wins in a file");
    k = pbs_rsc_find(f, len, "STR#", 139, &off, &n);
    CHECK(k == 1 && n == 2u && f[off] == 4u, "rsc: the second type");
    k = pbs_rsc_find(f, len, "CvPc", 130, &off, &n);
    CHECK(k == 0, "rsc: none");
    k = pbs_rsc_find(f, len, "STR#", 128, &off, &n);
    CHECK(k == 0, "rsc: the id under another type is not found");
    k = pbs_rsc_find(f, 20u, "CvPc", 128, &off, &n);
    CHECK(k == -1, "rsc: a map past the end");
    wbe32(f + 256u + 4u + 3u, 0x7FFFFFF0u);   /* the second resource's length */
    k = pbs_rsc_find(f, len, "STR#", 139, &off, &n);
    CHECK(k == -1, "rsc: data past the file");
}

static void test_str(void)
{
    static const uint8_t s[] = {0, 3, 2, 'a', 'b', 0, 4, 'w', 'x', 'y', 'z'};
    uint8_t out[256];
    uint32_t n = 99;
    CHECK(pbs_str_get(s, sizeof s, 1, out, &n) == 0 && n == 2u && memcmp(out, "ab", 2u) == 0, "str: #1");
    CHECK(pbs_str_get(s, sizeof s, 2, out, &n) == 0 && n == 0u, "str: #2, empty");
    CHECK(pbs_str_get(s, sizeof s, 3, out, &n) == 0 && n == 4u && memcmp(out, "wxyz", 4u) == 0, "str: #3");
    CHECK(pbs_str_get(s, sizeof s, 4, out, &n) == 0 && n == 0u, "str: an index above the count is empty");
    CHECK(pbs_str_get(s, sizeof s, 0, out, &n) == 0 && n == 0u, "str: index 0 is empty");
    CHECK(pbs_str_get(s, sizeof s, -3, out, &n) == 0 && n == 0u, "str: a negative index is empty");
    CHECK(pbs_str_get(s, 9u, 3, out, &n) == -1, "str: the resource ends inside the string");
    CHECK(pbs_str_get(s, 1u, 1, out, &n) == -1, "str: no count");
}

/* ---- the store over files of a temporary data directory -------------------------------------------- */
static char g_dir[1100];

static void write_file(const char *name, const uint8_t *b, uint32_t n)
{
    char path[1200];
    FILE *f;
    snprintf(path, sizeof path, "%s\\%s", g_dir, name);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(b, 1u, n, f);
        fclose(f);
    }
}

static void remove_file(const char *name)
{
    char path[1200];
    snprintf(path, sizeof path, "%s\\%s", g_dir, name);
    remove(path);
}

/* a tiny picture: n literals of value v (4 x 2, minimum code size 2) */
static uint8_t *tiny_pic(int v, uint32_t *len)
{
    Lzw z;
    uint8_t *r;
    int i;
    lzw_init(&z, 2);
    emit(&z, z.clear);
    for (i = 0; i < 8; i++) {
        emit(&z, (v + i) % 4);
    }
    emit(&z, z.eoi);
    lzw_flush(&z);
    r = cvpc(&z, 4, 2, 4, 255, len);
    lzw_free(&z);
    return r;
}

static void test_store(const char *outdir)
{
    static uint8_t f[65536];
    static uint8_t strs[2048];
    uint8_t *pic[12];
    uint32_t plen[12];
    Res r[16];
    uint32_t n, sl = 2u;
    long live;
    int i, st;
    const uint8_t *s;
    snprintf(g_dir, sizeof g_dir, "%s\\pbs-assets", outdir);
    (void)_mkdir(g_dir);
    for (i = 0; i < 5; i++) {
        char nm[16];
        snprintf(nm, sizeof nm, "CivData%d.rsc", i);
        remove_file(nm);
    }
    for (i = 0; i < 12; i++) {
        pic[i] = tiny_pic(i, &plen[i]);
    }
    for (i = 1; i <= 44; i++) {
        int k = snprintf((char *)strs + sl + 1u, 64, "Caption %d", i);
        strs[sl] = (uint8_t)k;
        sl += 1u + (uint32_t)k;
    }
    wbe16(strs, 44u);
    /* CivData0: STR# 139 and CvPc 128..135 (pictures 0..7) */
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
    write_file("CivData0.rsc", f, rsc_build(f, r, 9));
    /* CivData1: CvPc 130 (picture 8) */
    r[0].type = "CvPc";
    r[0].id = 130;
    r[0].data = pic[8];
    r[0].len = plen[8];
    write_file("CivData1.rsc", f, rsc_build(f, r, 1));
    /* CivData2: none (skipped).  CivData3: CvPc 130 twice (pictures 9, then 10) and 131 (11) */
    r[0].data = pic[9];
    r[0].len = plen[9];
    r[1].type = "CvPc";
    r[1].id = 131;
    r[1].data = pic[11];
    r[1].len = plen[11];
    r[2].type = "CvPc";
    r[2].id = 130;
    r[2].data = pic[10];
    r[2].len = plen[10];
    write_file("CivData3.rsc", f, rsc_build(f, r, 3));
    /* CivData4: other resources only */
    r[0].type = "GDAT";
    r[0].id = 128;
    r[0].data = pic[0];
    r[0].len = 3u;
    r[1].type = "STR#";
    r[1].id = 140;
    r[1].data = strs;
    r[1].len = 4u;
    write_file("CivData4.rsc", f, rsc_build(f, r, 2));
    hh_set_datadir(g_dir);
    live = hh_live_allocs;
    st = pbs_assets_open();
    CHECK(st == PBS_OK && pbs_assets_message()[0] == '\0', "store: opens (%s: %s)", pbs_status_name(st),
          pbs_assets_message());
    if (st == PBS_OK) {
        static const int files[8] = {0, 0, 3, 3, 0, 0, 0, 0};
        static const int pics[8] = {0, 1, 10, 11, 4, 5, 6, 7};
        int bad = 0;
        for (i = 0; i < 8; i++) {
            const PbsPic *p = pbs_pic((int16_t)(128 + i));
            PbsPic q;
            int d = pbs_cvpc_decode(pic[pics[i]], plen[pics[i]], 0u, &q);
            if (p == NULL || d != PBS_DEC_OK || pbs_assets_file_of((int16_t)(128 + i)) != files[i] ||
                memcmp(p->px, q.px, q.px_size) != 0 || p->id != 128 + i) {
                bad++;
            }
            pbs_pic_free(&q);
        }
        CHECK(bad == 0, "store: the precedence (file 3's last 130 over file 1's; 131 from file 3) (%d bad)", bad);
        CHECK(pbs_assets_file_of(PBS_STR_LIST) == 0 && pbs_text_count() == 44u, "store: STR# 139 from file 0, 44");
        CHECK(pbs_text(44, &s, &n) == 0 && n == 10u && memcmp(s, "Caption 44", 10u) == 0, "store: caption 44");
        CHECK(pbs_text(45, &s, &n) == 0 && n == 0u, "store: caption 45 is empty");
        CHECK(pbs_pic(127) == NULL && pbs_pic(136) == NULL, "store: other ids");
    }
    pbs_assets_close();
    CHECK(hh_live_allocs == live && pbs_pic(128) == NULL && pbs_assets_status() == PBS_E_NONE,
          "store: closed, nothing kept (%ld)", hh_live_allocs - live);
    /* refusals */
    hh_data_inject("CivData1.rsc", HH_DOS_ERROR);
    st = pbs_assets_open();
    CHECK(st == PBS_E_READ && strstr(pbs_assets_message(), "CivData1.rsc") != NULL && pbs_pic(128) == NULL,
          "store: an unreadable file (%s: %s)", pbs_status_name(st), pbs_assets_message());
    hh_data_inject(NULL, 0);
    hh_data_inject("CivData3.rsc", HH_DOS_FLIP);   /* a bit in the middle of the file */
    st = pbs_assets_open();
    CHECK(st != PBS_E_NONE, "store: a changed file is read as it is (%s)", pbs_status_name(st));
    hh_data_inject(NULL, 0);
    pbs_assets_close();
    {
        uint8_t *bad = (uint8_t *)malloc(plen[10]);
        memcpy(bad, pic[10], plen[10]);
        bad[plen[10] - 3u] = 0xFFu;           /* a code beyond the table in the winning 130 */
        r[0].type = "CvPc";
        r[0].id = 130;
        r[0].data = pic[9];
        r[0].len = plen[9];
        r[1].type = "CvPc";
        r[1].id = 131;
        r[1].data = pic[11];
        r[1].len = plen[11];
        r[2].type = "CvPc";
        r[2].id = 130;
        r[2].data = bad;
        r[2].len = plen[10];
        write_file("CivData3.rsc", f, rsc_build(f, r, 3));
        st = pbs_assets_open();
        CHECK(st == PBS_E_DECODE && strstr(pbs_assets_message(), "CivData3.rsc") != NULL &&
                  strstr(pbs_assets_message(), "130") != NULL,
              "store: a picture refused (%s: %s)", pbs_status_name(st), pbs_assets_message());
        free(bad);
    }
    write_file("CivData3.rsc", f, 100u);       /* a map past the end */
    st = pbs_assets_open();
    CHECK(st == PBS_E_FORMAT && strstr(pbs_assets_message(), "CivData3.rsc") != NULL,
          "store: a malformed map (%s: %s)", pbs_status_name(st), pbs_assets_message());
    remove_file("CivData3.rsc");
    remove_file("CivData0.rsc");
    st = pbs_assets_open();
    CHECK(st == PBS_E_MISSING, "store: a missing picture (%s: %s)", pbs_status_name(st), pbs_assets_message());
    hh_set_datadir("");
    st = pbs_assets_open();
    CHECK(st == PBS_E_MISSING, "store: no data directory (%s)", pbs_status_name(st));
    pbs_assets_close();
    CHECK(hh_live_allocs == live, "store: refusals keep nothing (%ld)", hh_live_allocs - live);
    for (i = 0; i < 12; i++) {
        free(pic[i]);
    }
}

/* the user's data (argv[1]), when it has the resource files: sizes and captions only */
static void test_user_data(const char *gamedata)
{
    char path[1200];
    FILE *f;
    int st, i, bad = 0;
    long live = hh_live_allocs;
    snprintf(path, sizeof path, "%s\\civdata0.rsc", gamedata);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("SKIP the user's data: %s not found\n", path);
        return;
    }
    fclose(f);
    hh_set_datadir(gamedata);
    st = pbs_assets_open();
    CHECK(st == PBS_OK, "user data: opens (%s: %s)", pbs_status_name(st), pbs_assets_message());
    for (i = 0; st == PBS_OK && i < PBS_PICS; i++) {
        const PbsPic *p = pbs_pic((int16_t)(PBS_PIC_FIRST + i));
        int w = i == 0 ? 1024 : 512;
        int nc = i == 0 ? 153 : 224;     /* WINDOWS-INVENTORY rows 93, 94 */
        printf("user data: CvPc %d from CivData%d.rsc: %ux%u, %u colours, minimum code size %u\n", 128 + i,
               pbs_assets_file_of((int16_t)(PBS_PIC_FIRST + i)), p->w, p->h, p->ncolors, p->min_code);
        bad += p->w != w || p->h != 320 || p->ncolors != nc;
    }
    CHECK(st == PBS_OK && bad == 0, "user data: 128 is 1024x320 with 153 colours, 129..135 512x320 with 224");
    if (st == PBS_OK) {
        int empty = 0;
        for (i = 1; i <= PBS_TEXTS; i++) {
            const uint8_t *s;
            uint32_t n;
            empty += pbs_text((int16_t)i, &s, &n) != 0 || n == 0u;
        }
        printf("user data: STR# 139 from CivData%d.rsc, %u strings\n", pbs_assets_file_of(PBS_STR_LIST),
               (unsigned)pbs_text_count());
        CHECK(pbs_text_count() >= PBS_TEXTS && empty == 0, "user data: the 44 captions (%d empty)", empty);
    }
    pbs_assets_close();
    CHECK(hh_live_allocs == live, "user data: closed (%ld)", hh_live_allocs - live);
}

int main(int argc, char **argv)
{
    long live0 = hh_live_allocs;
    const char *outdir = argc > 2 ? argv[2] : ".";
    test_decode_basic();
    test_decode_greedy();
    test_h11();
    test_c15();
    test_refusals();
    test_color_table();
    test_rsc_find();
    test_str();
    test_store(outdir);
    if (argc > 1) {
        test_user_data(argv[1]);
    }
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pbs_assets");
}
