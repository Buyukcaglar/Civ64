/*
 * test_pkit.c - MODERN-57: the Modern mod kit (present/pkit.c, pkit_catalog.inc, res/png.c's png_encode_small;
 * docs/ext-MODKIT-record.md).  Hand-written vectors:
 * - the catalog: its size, every item's file-safe name unique and of [A-Za-z0-9_.-], the kinds and rectangles sane;
 *   the page's three parts hold the catalog and the validator;
 * - png_encode_small: random, flat and patterned images, RGB and RGBA, decode (png_decode_rgba) to the same pixels;
 *   a flat image is far smaller than png_encode's stored one;
 * - the contexts (observer builds): a synthetic screen whose words show one catalog item's picture rectangle (through
 *   pmod_test_pic) and a MATERIAL index gives that item's and the material's context pictures, outlined, at least
 *   the minimum size and inside the screen; a second pass writes nothing new (a context picture is never replaced);
 * - the references: with the game data (argv[1], CivData0..4.rsc), every item with a picture gets ref/<item>.png of
 *   its rectangle's size.
 * The pictures are written to a memory sink; nothing is written to disk.
 *
 * Usage: test_pkit <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/prov.h"
#include "../present/pkit.h"
#include "../present/pmod.h"
#include "../res/png.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

/* ---- a memory sink -------------------------------------------------------------------------------------------- */
#define MEM_FILES 4096
typedef struct MemFile {
    char rel[200];
    uint8_t *data;
    size_t n;
} MemFile;
typedef struct Mem {
    MemFile f[MEM_FILES];
    int count;
    int writes;
} Mem;

static MemFile *mem_find(Mem *m, const char *rel)
{
    int i;
    for (i = 0; i < m->count; i++) {
        if (strcmp(m->f[i].rel, rel) == 0) return &m->f[i];
    }
    return NULL;
}

static int mem_write(void *ctx, const char *rel, const uint8_t *data, size_t n)
{
    Mem *m = (Mem *)ctx;
    MemFile *f = mem_find(m, rel);
    m->writes++;
    if (f == NULL) {
        if (m->count >= MEM_FILES || strlen(rel) >= sizeof f->rel) return -1;
        f = &m->f[m->count++];
        strcpy(f->rel, rel);
    } else {
        free(f->data);
    }
    f->data = (uint8_t *)malloc(n ? n : 1u);
    memcpy(f->data, data, n);
    f->n = n;
    return 0;
}

static int mem_exists(void *ctx, const char *rel)
{
    return mem_find((Mem *)ctx, rel) != NULL;
}

static void mem_free(Mem *m)
{
    int i;
    for (i = 0; i < m->count; i++) free(m->f[i].data);
    m->count = 0;
}

static Mem g_mem;

/* ---- the catalog ---------------------------------------------------------------------------------------------- */
static int safe_ok(const char *s)
{
    if (s == NULL || s[0] == '\0') return 0;
    for (; *s; s++) {
        char c = *s;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
              c == '.')) {
            return 0;
        }
    }
    return 1;
}

static int cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void test_catalog(void)
{
    int n = pkit_item_count(), i, bad = 0, dup = 0, pics = 0, kinds[6] = {0};
    const char **names = (const char **)malloc((size_t)(n > 0 ? n : 1) * sizeof *names);
    PkitStats st;
    Mem *m = &g_mem;
    PkitSink o;
    MemFile *page;
    CHECK(n > 1500, "catalog: %d items", n);
    for (i = 0; i < n; i++) {
        const PkitItem *it = pkit_item(i);
        names[i] = it->safe;
        if (!safe_ok(it->safe) || it->mk < 0 || it->mk > 5 || it->file > 4 ||
            (it->pic >= 0 && (it->w <= 0 || it->h <= 0 || it->x < 0 || it->y < 0)) ||
            (it->file >= 0 && it->pic < 0)) {
            if (bad++ < 5) printf("  bad item %d %s\n", i, it->safe != NULL ? it->safe : "(null)");
        }
        pics += it->pic >= 0;
        if (it->mk >= 0 && it->mk <= 5) kinds[it->mk]++;
    }
    CHECK(bad == 0, "catalog: %d bad items", bad);
    CHECK(pkit_item(-1) == NULL && pkit_item(n) == NULL, "catalog: out of range");
    qsort(names, (size_t)n, sizeof *names, cmp_str);
    for (i = 1; i < n; i++) dup += strcmp(names[i - 1], names[i]) == 0;
    CHECK(dup == 0, "catalog: %d names twice", dup);
    CHECK(pics > 1000 && kinds[PKIT_MK_PIC] > 1000 && kinds[PKIT_MK_TILE] > 100 && kinds[PKIT_MK_GLYPH] > 0 &&
              kinds[PKIT_MK_MATERIAL] > 0 && kinds[PKIT_MK_CHROME] > 0,
          "catalog: kinds %d pic %d tile %d glyph %d material %d chrome %d", pics, kinds[1], kinds[2], kinds[3],
          kinds[4], kinds[5]);
    free(names);
    memset(&st, 0, sizeof st);
    o.ctx = m;
    o.write = mem_write;
    o.exists = mem_exists;
    CHECK(pkit_write_page(&o, &st) == 0 && st.items == n, "page written");
    page = mem_find(m, "index.html");
    CHECK(page != NULL && page->n > 100000u, "page size");
    if (page != NULL) {
        char *t = (char *)malloc(page->n + 1u);
        memcpy(t, page->data, page->n);
        t[page->n] = '\0';
        CHECK(strstr(t, "<!DOCTYPE html>") == t || strstr(t, "<!doctype html>") == t, "page: a document");
        CHECK(strstr(t, "window.PKIT_CATALOG={") != NULL && strstr(t, "/*PKIT_CATALOG*/") == NULL, "page: the catalog in it");
        CHECK(strstr(t, "<script id=\"pkit-validator\">") != NULL && strstr(t, "</html>") != NULL, "page: the validator");
        free(t);
    }
    mem_free(m);
}

/* ---- png_encode_small ----------------------------------------------------------------------------------------- */
static uint32_t g_rng = 12345u;
static uint32_t rnd(void)
{
    g_rng = g_rng * 1103515245u + 12345u;
    return g_rng >> 8;
}

static void round_trip(const char *what, const uint32_t *px, int32_t w, int32_t h, int alpha)
{
    size_t n = 0u;
    uint8_t *enc = png_encode_small(px, w, h, alpha, &n);
    PngImage img;
    char err[256] = "";
    int i, diff = 0;
    memset(&img, 0, sizeof img);
    CHECK(enc != NULL && png_decode_rgba(enc, n, &img, err, sizeof err) == 0, "%s: decodes (%s)", what, err);
    if (enc != NULL && img.px != NULL) {
        CHECK(img.w == w && img.h == h, "%s: size", what);
        for (i = 0; i < w * h; i++) {
            uint32_t want = alpha ? px[i] : (px[i] | 0xFF000000u);
            diff += img.px[i] != want;
        }
        CHECK(diff == 0, "%s: %d pixels differ", what, diff);
        png_free(&img);
    }
    host_free(enc);
}

static void test_png(void)
{
    static uint32_t px[300 * 200];
    size_t ns = 0u, nb = 0u;
    uint8_t *a;
    uint8_t *b;
    int i;
    for (i = 0; i < 300 * 200; i++) px[i] = rnd() & 0xFFFFFFu;
    round_trip("random RGB", px, 300, 200, 0);
    for (i = 0; i < 300 * 200; i++) px[i] = rnd();
    round_trip("random RGBA", px, 300, 200, 1);
    for (i = 0; i < 300 * 200; i++) px[i] = ((i % 300) / 7 % 3 ? 0xFF204080u : 0x00000000u) | ((i / 300) % 5 ? 0x10u : 0u);
    round_trip("pattern RGBA", px, 300, 200, 1);
    round_trip("one pixel", px, 1, 1, 0);
    round_trip("one row", px, 300, 1, 1);
    round_trip("one column", px, 1, 200, 0);
    for (i = 0; i < 300 * 200; i++) px[i] = 0xFF336699u;
    round_trip("flat", px, 300, 200, 0);
    a = png_encode_small(px, 300, 200, 0, &ns);
    b = png_encode(px, 300, 200, 0, &nb);
    CHECK(a != NULL && b != NULL && ns * 20u < nb, "flat: %u bytes against stored %u", (unsigned)ns, (unsigned)nb);
    host_free(a);
    host_free(b);
    CHECK(png_encode_small(px, 0, 5, 0, &ns) == NULL && png_encode_small(px, 5, -1, 1, &ns) == NULL, "empty refused");
}

/* ---- the contexts --------------------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static void test_contexts(void)
{
    static uint8_t picpx[1024 * 1024];
    const PkitItem *it = NULL;
    const PkitItem *mat = NULL;
    int n = pkit_item_count(), i;
    PkitShot s;
    PkitStats st;
    PkitSink o;
    char rel[256];
    MemFile *f;
    int32_t x, y, pw = 0, ph = 0;
    /* an item of a picture with several items: a part smaller than its picture, the picture at most 1024 x 1024 */
    for (i = 0; i < n && it == NULL; i++) {
        const PkitItem *q = pkit_item(i);
        int j;
        if (!(q->mk == PKIT_MK_PIC && q->w >= 16 && q->h >= 16 && q->w <= 64 && q->h <= 64 && q->x > 0)) continue;
        pw = 0;
        ph = 0;
        for (j = 0; j < n; j++) {
            const PkitItem *r = pkit_item(j);
            if (r->mk == PKIT_MK_PIC && r->pic == q->pic) {
                pw = r->x + r->w > pw ? r->x + r->w : pw;
                ph = r->y + r->h > ph ? r->y + r->h : ph;
            }
        }
        if (pw <= 1024 && ph <= 1024) it = q;
    }
    for (i = 0; i < n && mat == NULL; i++) {
        const PkitItem *q = pkit_item(i);
        if (q->mk == PKIT_MK_MATERIAL) mat = q;
    }
    CHECK(it != NULL && mat != NULL, "contexts: items found");
    if (it == NULL || mat == NULL) return;
    memset(picpx, 7, sizeof picpx);
    CHECK(pmod_test_pic(3u, (uint16_t)it->pic, 0u, pw, ph, picpx) == 0, "contexts: picture table");
    memset(&s, 0, sizeof s);
    s.w = 640;
    s.h = 400;
    s.idx = (uint8_t *)host_alloc((size_t)s.w * (size_t)s.h);
    s.top = (uint32_t *)host_alloc((size_t)s.w * (size_t)s.h * sizeof(uint32_t));
    memset(s.idx, 1, (size_t)s.w * (size_t)s.h);
    memset(s.top, 0, (size_t)s.w * (size_t)s.h * sizeof(uint32_t));
    for (i = 0; i < 256; i++) {
        s.rgb[3 * i] = (uint8_t)i;
        s.rgb[3 * i + 1] = (uint8_t)(255 - i);
        s.rgb[3 * i + 2] = 64u;
    }
    /* the item drawn at (300, 150), the material in a band at the top left */
    for (y = 0; y < it->h; y++) {
        for (x = 0; x < it->w; x++) {
            s.top[(size_t)(150 + y) * (size_t)s.w + (size_t)(300 + x)] =
                w16_prov_pic(3u, (uint32_t)(it->x + x), (uint32_t)(it->y + y));
            s.idx[(size_t)(150 + y) * (size_t)s.w + (size_t)(300 + x)] = 9u;
        }
    }
    for (y = 0; y < 10; y++) {
        for (x = 0; x < 50; x++) {
            s.top[(size_t)y * (size_t)s.w + (size_t)x] = w16_prov_material((uint32_t)mat->mi);
        }
    }
    memset(&st, 0, sizeof st);
    o.ctx = &g_mem;
    o.write = mem_write;
    o.exists = mem_exists;
    CHECK(pkit_write_contexts(&o, &s, &st) == 0, "contexts: written");
    CHECK(st.ctx_seen >= 2 && st.ctx_new == st.ctx_seen && st.ctx_have == st.ctx_seen && st.write_fail == 0,
          "contexts: seen %d new %d have %d", st.ctx_seen, st.ctx_new, st.ctx_have);
    snprintf(rel, sizeof rel, "ctx/%s.png", it->safe);
    f = mem_find(&g_mem, rel);
    CHECK(f != NULL, "contexts: the item's picture (%s)", rel);
    if (f != NULL) {
        PngImage img;
        char err[256] = "";
        memset(&img, 0, sizeof img);
        CHECK(png_decode_rgba(f->data, f->n, &img, err, sizeof err) == 0, "contexts: decodes (%s)", err);
        if (img.px != NULL) {
            int yellow = 0, item = 0, k;
            CHECK(img.w >= 200 && img.h >= 150 && img.w <= 640 && img.h <= 400, "contexts: size %dx%d", img.w, img.h);
            for (k = 0; k < img.w * img.h; k++) {
                yellow += img.px[k] == 0xFFFFE000u;
                item += img.px[k] == (0xFF000000u | (9u << 16) | ((255u - 9u) << 8) | 64u);
            }
            CHECK(yellow > 2 * (it->w + it->h) && item > it->w * it->h / 2, "contexts: outline %d, item pixels %d",
                  yellow, item);
            png_free(&img);
        }
    }
    snprintf(rel, sizeof rel, "ctx/%s.png", mat->safe);
    CHECK(mem_find(&g_mem, rel) != NULL, "contexts: the material's picture (%s)", rel);
    {
        int writes = g_mem.writes;
        memset(&st, 0, sizeof st);
        CHECK(pkit_write_contexts(&o, &s, &st) == 0 && st.ctx_new == 0 && g_mem.writes == writes && st.ctx_seen >= 2,
              "contexts: never replaced (new %d)", st.ctx_new);
    }
    host_free(s.idx);
    host_free(s.top);
    mem_free(&g_mem);
}
#endif

/* ---- the references (with the game data) --------------------------------------------------------------------- */
static void test_refs(const char *gamedata)
{
    PkitStats st;
    PkitSink o;
    int n = pkit_item_count(), i, want = 0, sized = 0, checked = 0;
    uint32_t size = 0u;
    hh_set_datadir(gamedata);
    if (host_data_read("CivData0.rsc", NULL, 0u, &size) != HOST_DATA_SIZE) {
        printf("test_pkit: no game data in %s: the references are not checked\n", gamedata);
        return;
    }
    memset(&st, 0, sizeof st);
    o.ctx = &g_mem;
    o.write = mem_write;
    o.exists = mem_exists;
    CHECK(pkit_write_refs(&o, &st) == 0, "refs: written");
    for (i = 0; i < n; i++) {
        const PkitItem *it = pkit_item(i);
        char rel[256];
        MemFile *f;
        if (it->file < 0) continue;
        want++;
        snprintf(rel, sizeof rel, "ref/%s.png", it->safe);
        f = mem_find(&g_mem, rel);
        if (f != NULL && (i % 23) == 0) {
            PngImage img;
            char err[256] = "";
            memset(&img, 0, sizeof img);
            checked++;
            if (png_decode_rgba(f->data, f->n, &img, err, sizeof err) == 0) {
                sized += img.w == it->w && img.h == it->h;
                png_free(&img);
            }
        } else if (f == NULL && st.ref_fail == 0) {
            printf("  no reference %s\n", rel);
        }
    }
    CHECK(st.refs == want && st.ref_fail == 0 && st.write_fail == 0, "refs: %d of %d (failed %d)", st.refs, want,
          st.ref_fail);
    CHECK(checked > 20 && sized == checked, "refs: %d of %d sampled have their rectangle's size", sized, checked);
    mem_free(&g_mem);
}

int main(int argc, char **argv)
{
    test_catalog();
    test_png();
#if CIV_OBSERVER
    test_contexts();
#endif
    if (argc >= 2) test_refs(argv[1]);
    printf("test_pkit: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
