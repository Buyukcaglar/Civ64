/*
 * test_dos.c - the DOS asset store of extension phase D2 (present/dos; design
 * docs/verify/ext-d1-draft-E.md E.13.1 items 1..12 and E.13.7; extension prompt 7.6).
 *
 * The DOS files are read at run time from the copy build/dosdata (never written: item 11); the test
 * holds only hashes, sizes, offsets and hand-written synthetic vectors (prompt 2.3).  The decoded
 * content goes to <outdir>/dos-decoded.txt and is compared line by line with tests/dos-decoded.txt,
 * which gen/dos/registry.py goldens writes from the independent Python models (E.13.2).
 *
 * Usage: test_dos <gamedata> <outdir>   (the DOS copy is <gamedata>\..\dosdata, the pins and goldens
 * <gamedata>\..\..\tests\dos-files.txt and dos-decoded.txt)
 */
#include <io.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_tables.h"
#include "../res/zip.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static char g_dos[1024];        /* build\dosdata */
static char g_tests[1024];      /* tests\ */
static char g_out[1024];
static uint8_t *g_raw[PDOS_F_COUNT];      /* the DOS files as read by the test (malloc) */
static uint32_t g_rawn[PDOS_F_COUNT];
static uint8_t g_scratch[PDOS_PIC_MAX_PX];
static uint32_t g_decodes;

static const char *const g_fam[PDOS_SH_COUNT] = {"REPORT", "TERRAIN", "COAST", "MOUTH", "ROAD",
                                                 "RAIL", "CITYTILE", "RIVER", "PALACE", "EDGE",
                                                 "ICON", "CITIZEN", "GRASS", "NEWS", "TORCH"};

static double now_ms(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static void sha(const uint8_t *p, size_t n, char out[65])
{
    sha256_hex(p, n, out);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n != 0u ? n : 1u);
    if (p == NULL) {
        printf("FAIL: out of memory\n");
        exit(3);
    }
    return p;
}

static uint8_t *copy_of(const uint8_t *p, uint32_t n, uint32_t extra)
{
    uint8_t *c = (uint8_t *)xmalloc((size_t)n + extra);
    memcpy(c, p, n);
    return c;
}

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v & 0xFFFFu);
    put16(p + 2, v >> 16);
}

static uint32_t get16(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
}

/* ---- lines ---------------------------------------------------------------------------------- */
typedef struct Lines {
    char **v;
    int n, cap;
} Lines;

static void lines_add(Lines *L, const char *fmt, ...)
{
    char buf[1200];
    va_list ap;
    size_t k;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (L->n == L->cap) {
        L->cap = L->cap != 0 ? 2 * L->cap : 256;
        L->v = (char **)realloc(L->v, (size_t)L->cap * sizeof(char *));
        if (L->v == NULL) {
            exit(3);
        }
    }
    k = strlen(buf);
    L->v[L->n] = (char *)xmalloc(k + 1u);
    memcpy(L->v[L->n], buf, k + 1u);
    L->n++;
}

static void lines_free(Lines *L)
{
    int i;
    for (i = 0; i < L->n; i++) {
        free(L->v[i]);
    }
    free(L->v);
    memset(L, 0, sizeof *L);
}

/* the number of differing lines (the first few printed) */
static int lines_diff(const Lines *a, const Lines *b, const char *what, int skip_overlay_base)
{
    int i, n = a->n > b->n ? a->n : b->n, diff = 0;
    for (i = 0; i < n; i++) {
        const char *x = i < a->n ? a->v[i] : "(none)";
        const char *y = i < b->n ? b->v[i] : "(none)";
        int same = strcmp(x, y) == 0;
        if (!same && skip_overlay_base && strncmp(x, "exe overlay ", 12) == 0 &&
            strncmp(y, "exe overlay ", 12) == 0) {
            unsigned n1, b1, s1, n2, b2, s2;
            char h1[65], h2[65];
            same = sscanf(x, "exe overlay %u %u %u %64s", &n1, &b1, &s1, h1) == 4 &&
                   sscanf(y, "exe overlay %u %u %u %64s", &n2, &b2, &s2, h2) == 4 && n1 == n2 &&
                   s1 == s2 && strcmp(h1, h2) == 0;
        }
        if (!same) {
            if (diff < 8) {
                printf("  %s line %d:\n    have %s\n    want %s\n", what, i + 1, x, y);
            }
            diff++;
        }
    }
    return diff;
}

/* ---- the store's decoded content in the goldens' format (registry.py golden_lines) ----------- */
static void fam_of(uint32_t slot, int *f, int *i)
{
    int k;
    uint32_t base = 0u;
    for (k = 0; k < PDOS_SH_COUNT; k++) {
        uint32_t c = (uint32_t)pdos_shape_count(k);
        if (slot < base + c) {
            *f = k;
            *i = (int)(slot - base);
            return;
        }
        base += c;
    }
    *f = -1;
    *i = -1;
}

/* one line per entry of every family of set st, tag "shape" or "egashape" (shapes.py lines) */
static void shape_lines(Lines *L, const PdosShapeStore *st, const char *tag)
{
    char h[65];
    uint32_t i;
    int f;
    if (st == NULL) {
        lines_add(L, "%s set closed", tag);
        return;
    }
    for (f = 0, i = 0u; f < PDOS_SH_COUNT; f++) {
        int k;
        for (k = 0; k < pdos_shape_count(f); k++, i++) {
            const PdosShape *e = st->entry[i];
            if (e == NULL) {
                lines_add(L, "%s %s %d uncut", tag, g_fam[f], k);
            } else if (st->owner[i] != i) {
                int of, oi;
                fam_of(st->owner[i], &of, &oi);
                lines_add(L, "%s %s %d same %s %d", tag, g_fam[f], k, of >= 0 ? g_fam[of] : "?", oi);
            } else {
                sha(e->px, (size_t)e->w * e->h, h);
                lines_add(L, "%s %s %d %ux%u %s", tag, g_fam[f], k, e->w, e->h, h);
            }
        }
    }
}

static void store_lines(Lines *L)
{
    const PdosImage *img = pdos_assets_image();
    const PdosShapeStore *st = pdos_shapes_store();
    char h[65], h2[65];
    uint32_t i, len;
    int id, t;
    uint8_t *buf;
    if (img == NULL || st == NULL) {
        lines_add(L, "store closed");
        return;
    }
    sha(img->root.image, img->root.size, h);
    lines_add(L, "exe root %u %s", (unsigned)img->root.size, h);
    buf = (uint8_t *)xmalloc(4u * img->root.nreloc);
    for (i = 0u; i < img->root.nreloc; i++) {
        put16(buf + 4u * i, img->root.pairs[2u * i]);
        put16(buf + 4u * i + 2u, img->root.pairs[2u * i + 1u]);
    }
    sha(buf, 4u * img->root.nreloc, h);
    free(buf);
    lines_add(L, "exe reloc %u %s", (unsigned)img->root.nreloc, h);
    lines_add(L, "exe entry %04X:%04X %04X:%04X", img->root.cs, img->root.ip, img->root.ss,
              img->root.sp);
    for (i = 1u; i <= PDOS_OVERLAYS; i++) {
        sha(img->exe + img->ovl[i].lm, img->ovl[i].size, h);
        lines_add(L, "exe overlay %u %u %u %s", (unsigned)i, (unsigned)img->ovl[i].base,
                  (unsigned)img->ovl[i].size, h);
    }
    sha(img->drv, img->drv_size, h);
    lines_add(L, "drv mgraphic %u %s reloc %u", (unsigned)img->drv_size, h, img->drv_mz.nrel);
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosPin *p = &pdos_pins[id];
        if (p->use != PDOS_USE_REQ) {
            continue;
        }
        if (p->kind == PDOS_K_PIC || p->kind == PDOS_K_PAL) {
            const PdosPic *pc = pdos_pic(id);
            char m0[120], e0[120];
            if (pc->has_m0) {
                sha(pc->m0, 768u, h);
                snprintf(m0, sizeof m0, "%u..%u %s", pc->m0_first, pc->m0_last, h);
            } else {
                strcpy(m0, "-");
            }
            if (pc->px != NULL) {
                sha(pc->px, (size_t)pc->w * pc->h, h2);
            } else {
                strcpy(h2, "-");
            }
            if (!pc->has_e0) {
                strcpy(e0, "-");
            } else if (pc->e0_bad) {
                strcpy(e0, "bad");
            } else if (pc->e0_n == 0u) {
                strcpy(e0, "on");
            } else {
                uint8_t pairs[512];
                uint32_t e;
                for (e = 0u; e < pc->e0_n; e++) {
                    pairs[2u * e] = (uint8_t)(pc->e0[e] >> 4);
                    pairs[2u * e + 1u] = (uint8_t)(pc->e0[e] & 15u);
                }
                sha(pairs, 2u * pc->e0_n, h);
                snprintf(e0, sizeof e0, "%u..%u %s", pc->e0_first, pc->e0_last, h);
            }
            lines_add(L, "pic %s %ux%u x%u m0 %s e0 %s px %s", p->name, pc->w, pc->h, pc->x1, m0, e0, h2);
        } else if (p->kind == PDOS_K_FONT) {
            int n, N = pdos_font_count();
            const uint8_t *data = pdos_file(PDOS_F_FONTS_CV, &len);
            lines_add(L, "font count %d", N);
            for (n = 1; n <= N; n++) {
                const PdosFont *fo = pdos_font(n);
                uint32_t rows = (uint32_t)fo->height + fo->extra;
                uint32_t start = fo->fixed != 0u ? fo->bitmap - 8u : fo->bitmap - 8u - fo->k;
                uint32_t end = fo->bitmap + fo->stride * rows, r, k = 0u;
                uint8_t *rb = (uint8_t *)xmalloc(2u * fo->k * rows);
                uint8_t adv[512];
                char h3[65];
                int c;
                for (c = fo->first; c <= fo->last; c++) {
                    for (r = 0u; r < rows; r++) {
                        put16(rb + 2u * k++, pdos_font_row(n, c, (int)r));
                    }
                }
                for (c = 0; c < 256; c++) {
                    put16(adv + 2 * c, (uint16_t)pdos_font_advance(n, c));
                }
                sha(data + start, end - start, h);
                sha(rb, 2u * k, h2);
                sha(adv, sizeof adv, h3);
                free(rb);
                lines_add(L, "font %d %u..%u bpr %u fixed %u height %u spacing %u extra %u byte7 %u "
                          "slice %u..%u %s rows %s adv %s line %u",
                          n, fo->first, fo->last, fo->bpr, fo->fixed, fo->height, fo->spacing,
                          fo->extra, fo->byte7, (unsigned)start, (unsigned)end, h, h2, h3,
                          pdos_font_line_height(n));
            }
        } else if (p->kind == PDOS_K_LINES) {
            uint32_t cnt = pdos_text_count(id), tot = 0u, at = 0u;
            for (i = 0u; i < cnt; i++) {
                (void)pdos_text_line(id, i, &len);
                tot += len + 1u;
            }
            buf = (uint8_t *)xmalloc(tot);
            for (i = 0u; i < cnt; i++) {
                const uint8_t *s = pdos_text_line(id, i, &len);
                memcpy(buf + at, s, len);
                buf[at + len] = '\n';
                at += len + 1u;
            }
            sha(buf, tot, h);
            free(buf);
            lines_add(L, "lines %s %u %s", p->name, (unsigned)cnt, h);
            for (i = 0u; i < cnt; i++) {
                const uint8_t *s = pdos_text_line(id, i, &len);
                sha(s, len, h);
                lines_add(L, "line %s %u %u %s", p->name, (unsigned)i, (unsigned)len, h);
            }
        } else if (p->kind == PDOS_K_SECTIONS) {
            const PdosSections *s = pdos_text_sections(id);
            lines_add(L, "sections %s %u", p->name, (unsigned)s->count);
            for (i = 0u; i < s->count; i++) {
                const PdosSection *e = &s->sec[i];
                sha(s->data + e->name.off, e->name.len, h);
                if (e->records < 0) {
                    lines_add(L, "section %s %u %u %u %s none", p->name, (unsigned)i,
                              (unsigned)e->name.off, (unsigned)e->name.len, h);
                } else {
                    sha(e->text, e->text_len, h2);
                    lines_add(L, "section %s %u %u %u %s found %u %s probes %u records %d text %u %s",
                              p->name, (unsigned)i, (unsigned)e->name.off, (unsigned)e->name.len, h,
                              (unsigned)e->lookup.found,
                              e->lookup.how == PDOS_LOOKUP_INDEX ? "index" : "scan",
                              (unsigned)e->lookup.probes, (int)e->records, (unsigned)e->text_len, h2);
                }
            }
        }
    }
    for (t = 0; t < PDOS_T_COUNT; t++) {
        const PdosTableDesc *d = &pdos_tables[t];
        const uint8_t *p = pdos_table(t, &len);
        sha(p, len, h);
        if (d->kind == PDOS_TK_STR || d->kind == PDOS_TK_STRS || d->kind == PDOS_TK_PTRS) {
            uint32_t tot = 0u, at = 0u, sl;
            for (i = 0u; i < d->count; i++) {
                (void)pdos_table_str(t, i, &sl);
                tot += sl + 1u;
            }
            buf = (uint8_t *)xmalloc(tot);
            for (i = 0u; i < d->count; i++) {
                const uint8_t *s = pdos_table_str(t, i, &sl);
                memcpy(buf + at, s, sl);
                buf[at + sl] = 0u;
                at += sl + 1u;
            }
            sha(buf, tot, h2);
            free(buf);
            lines_add(L, "table %s %u %s strs %u %s", d->id, (unsigned)len, h, (unsigned)d->count, h2);
        } else {
            lines_add(L, "table %s %u %s", d->id, (unsigned)len, h);
        }
    }
    shape_lines(L, st, "shape");
    shape_lines(L, pdos_shapes_store_ega(), "egashape");
}

static int read_lines_file(const char *path, Lines *L)
{
    uint8_t *d = NULL;
    uint32_t n = 0u, i, s = 0u;
    if (hh_read_file(path, &d, &n) != 0) {
        return -1;
    }
    for (i = 0u; i <= n; i++) {
        if (i == n || d[i] == '\n') {
            uint32_t e = i;
            if (e > s && d[e - 1u] == '\r') {
                e--;
            }
            if (e > s && d[s] != '#') {
                char line[1200];
                uint32_t k = e - s < sizeof line - 1u ? e - s : (uint32_t)sizeof line - 1u;
                memcpy(line, d + s, k);
                line[k] = '\0';
                lines_add(L, "%s", line);
            }
            s = i + 1u;
        }
    }
    free(d);
    return 0;
}

static void write_lines_file(const char *path, const Lines *L)
{
    FILE *f = fopen(path, "w");
    int i;
    if (f == NULL) {
        CHECK(0, "cannot write %s", path);
        return;
    }
    fprintf(f, "# test_dos: the C store's decoded content (compare with tests/dos-decoded.txt)\n");
    for (i = 0; i < L->n; i++) {
        fprintf(f, "%s\n", L->v[i]);
    }
    fclose(f);
}

/* ---- the files ---------------------------------------------------------------------------------- */
static int read_dos_files(void)
{
    int i;
    for (i = 0; i < PDOS_F_COUNT; i++) {
        char path[1100];
        snprintf(path, sizeof path, "%s\\%s", g_dos, pdos_pins[i].name);
        if (hh_read_file(path, &g_raw[i], &g_rawn[i]) != 0) {
            printf("FAIL: cannot read %s\n", path);
            return -1;
        }
    }
    return 0;
}

/* item 1: the pins against tests/dos-files.txt and the files */
static void test_pins(void)
{
    char path[1100];
    uint8_t *d = NULL;
    uint32_t n = 0u, i, s = 0u;
    int k = 0, der = 0;
    snprintf(path, sizeof path, "%sdos-files.txt", g_tests);
    CHECK(hh_read_file(path, &d, &n) == 0, "cannot read %s", path);
    for (i = 0u; d != NULL && i <= n; i++) {
        if (i == n || d[i] == '\n') {
            char line[300], hex[65], use[8], name[32];
            unsigned size;
            uint32_t e = i;
            if (e > s && d[e - 1u] == '\r') {
                e--;
            }
            if (e > s && d[s] != '#' && e - s < sizeof line) {
                memcpy(line, d + s, e - s);
                line[e - s] = '\0';
                if (sscanf(line, "%64s %u %7s %31s", hex, &size, use, name) != 4) {
                    CHECK(0, "dos-files.txt: malformed line %s", line);
                } else if (strcmp(use, "der") == 0) {
                    const PdosPin *p = der == 0 ? &pdos_derived_root : &pdos_derived_reloc;
                    CHECK(strcmp(p->name, name) == 0 && p->size == size && strcmp(p->sha256, hex) == 0,
                          "derived pin %s differs from the generated table", name);
                    der++;
                } else if (k < PDOS_F_COUNT) {
                    const PdosPin *p = &pdos_pins[k];
                    int u = strcmp(use, "req") == 0 ? PDOS_USE_REQ : strcmp(use, "snd") == 0 ? PDOS_USE_SND
                                                                                         : PDOS_USE_OPT;
                    CHECK(strcmp(p->name, name) == 0 && p->size == size && p->use == u &&
                              strcmp(p->sha256, hex) == 0,
                          "pin %d (%s) differs from the generated table", k, name);
                    k++;
                }
            }
            s = i + 1u;
        }
    }
    free(d);
    CHECK(k == PDOS_F_COUNT && der == 2, "dos-files.txt has %d files and %d derived pins", k, der);
    for (k = 0; k < PDOS_F_COUNT; k++) {
        char hex[65];
        sha(g_raw[k], g_rawn[k], hex);
        CHECK(g_rawn[k] == pdos_pins[k].size && strcmp(hex, pdos_pins[k].sha256) == 0,
              "build/dosdata/%s does not match its pin", pdos_pins[k].name);
    }
    for (k = 0, n = 0u; k < PDOS_F_COUNT; k++) {
        n += pdos_pins[k].use == PDOS_USE_REQ ? pdos_pins[k].size : 0u;
    }
    CHECK(PDOS_REQ_COUNT == 158u && n == PDOS_REQ_BYTES && n == 1918109u,
          "required set: %u files, %u bytes", (unsigned)PDOS_REQ_COUNT, (unsigned)n);
    printf("pins: %d files (%u required, %u bytes), 2 derived\n", PDOS_F_COUNT,
           (unsigned)PDOS_REQ_COUNT, (unsigned)n);
}

/* ---- item 11: nothing written -------------------------------------------------------------------- */
typedef struct FileState {
    char name[64];
    long size;
    long long mtime;
    char hex[65];
} FileState;
static FileState g_before[256];
static int g_nbefore;

static int dos_state(FileState *out, int max)
{
    char pat[1100];
    struct _finddata_t fd;
    intptr_t h;
    int n = 0;
    snprintf(pat, sizeof pat, "%s\\*", g_dos);
    h = _findfirst(pat, &fd);
    if (h == -1) {
        return 0;
    }
    do {
        char path[1200];
        struct _stat64 st;
        uint8_t *d = NULL;
        uint32_t len = 0u;
        if ((fd.attrib & _A_SUBDIR) != 0u || n >= max) {
            continue;
        }
        snprintf(path, sizeof path, "%s\\%s", g_dos, fd.name);
        strncpy(out[n].name, fd.name, sizeof out[n].name - 1u);
        out[n].name[sizeof out[n].name - 1u] = '\0';
        if (_stat64(path, &st) == 0) {
            out[n].size = (long)st.st_size;
            out[n].mtime = (long long)st.st_mtime;
        }
        if (hh_read_file(path, &d, &len) == 0) {
            sha(d, len, out[n].hex);
        }
        free(d);
        n++;
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
    return n;
}

/* ---- activation ------------------------------------------------------------------------------- */
static int g_last_failed;
static char g_last_msg[800];

/* activates from the current source, records the content (when OK) and the failure, closes */
static int activate(Lines *L, double *ms)
{
    double t0 = now_ms();
    int st = pdos_assets_open();
    if (ms != NULL) {
        *ms = now_ms() - t0;
    }
    g_last_failed = pdos_assets_failed_file();
    strncpy(g_last_msg, pdos_assets_message(), sizeof g_last_msg - 1u);
    g_last_msg[sizeof g_last_msg - 1u] = '\0';
    if (L != NULL && st == PDOS_OK) {
        store_lines(L);
    }
    pdos_assets_close();
    return st;
}

/* items 2, 6, 12 */
static void test_folder(Lines *golden, Lines *have)
{
    Lines again;
    long live0 = hh_live_allocs;
    double ms1 = 0.0, ms2 = 0.0;
    int st, d;
    char path[1100];
    memset(&again, 0, sizeof again);
    CHECK(hh_set_dos_source(g_dos) == 0, "hh_set_dos_source(%s)", g_dos);
    CHECK(strcmp(host_dos_where(), g_dos) == 0, "host_dos_where: %s", host_dos_where());
    st = activate(have, &ms1);
    CHECK(st == PDOS_OK, "activation from the folder: status %d (%s)", st, g_last_msg);
    st = activate(&again, &ms2);
    CHECK(st == PDOS_OK, "second activation: status %d", st);
    printf("activation: %.1f ms, again %.1f ms (Release budget 150 ms, design E.12)\n", ms1, ms2);
    CHECK(hh_live_allocs == live0, "host allocations after close: %ld", hh_live_allocs - live0);
    d = lines_diff(have, &again, "second activation", 0);
    CHECK(d == 0, "two activations differ in %d lines", d);
    snprintf(path, sizeof path, "%s\\dos-decoded.txt", g_out);
    write_lines_file(path, have);
    d = lines_diff(have, golden, "tests/dos-decoded.txt", 0);
    CHECK(d == 0 && have->n == golden->n, "decoded content differs from the goldens in %d lines "
          "(%d against %d); the list is %s", d, have->n, golden->n, path);
    printf("decoded content: %d lines, %d differing from the Python models' goldens\n", have->n, d);
    lines_free(&again);
}

/* ---- item 3: a ZIP held in memory -------------------------------------------------------------- */
typedef struct ZipB {
    uint8_t *buf;
    uint32_t n, cap;
    uint8_t *cd;
    uint32_t cdn, cdcap;
    uint32_t count;
} ZipB;

static void zb_grow(uint8_t **b, uint32_t *cap, uint32_t need)
{
    if (need > *cap) {
        uint32_t c = *cap != 0u ? *cap : 4096u;
        while (c < need) {
            c *= 2u;
        }
        *b = (uint8_t *)realloc(*b, c);
        if (*b == NULL) {
            exit(3);
        }
        *cap = c;
    }
}

static void zb_entry(ZipB *z, const char *name, const uint8_t *data, uint32_t size)
{
    uint32_t nl = (uint32_t)strlen(name), crc = zip_crc32(0u, data, size), off = z->n;
    uint8_t *p;
    zb_grow(&z->buf, &z->cap, z->n + 30u + nl + size);
    p = z->buf + z->n;
    memset(p, 0, 30u);
    put32(p, 0x04034B50u);
    put16(p + 4, 20u);
    put16(p + 12, 0x21u);                      /* 1980-01-01 */
    put32(p + 14, crc);
    put32(p + 18, size);
    put32(p + 22, size);
    put16(p + 26, nl);
    memcpy(p + 30, name, nl);
    if (size > 0u) {
        memcpy(p + 30 + nl, data, size);
    }
    z->n += 30u + nl + size;
    zb_grow(&z->cd, &z->cdcap, z->cdn + 46u + nl);
    p = z->cd + z->cdn;
    memset(p, 0, 46u);
    put32(p, 0x02014B50u);
    put16(p + 4, 20u);
    put16(p + 6, 20u);
    put16(p + 14, 0x21u);
    put32(p + 16, crc);
    put32(p + 20, size);
    put32(p + 24, size);
    put16(p + 28, nl);
    put32(p + 42, off);
    memcpy(p + 46, name, nl);
    z->cdn += 46u + nl;
    z->count++;
}

static void zb_finish(ZipB *z)
{
    uint32_t off = z->n;
    uint8_t *p;
    zb_grow(&z->buf, &z->cap, z->n + z->cdn + 22u);
    memcpy(z->buf + z->n, z->cd, z->cdn);
    z->n += z->cdn;
    p = z->buf + z->n;
    memset(p, 0, 22u);
    put32(p, 0x06054B50u);
    put16(p + 8, z->count);
    put16(p + 10, z->count);
    put32(p + 12, z->cdn);
    put32(p + 16, off);
    z->n += 22u;
    free(z->cd);
    z->cd = NULL;
}

/* the 158 required files under CivDos/, one unrelated folder; omit / tamper: a file id or -1 */
static void make_zip(ZipB *z, int omit, int tamper)
{
    int i;
    static const uint8_t note[] = "civ64 test archive";
    memset(z, 0, sizeof *z);
    zb_entry(z, "Other/", NULL, 0u);
    zb_entry(z, "Other/note.txt", note, (uint32_t)sizeof note - 1u);
    zb_entry(z, "CivDos/", NULL, 0u);
    for (i = 0; i < PDOS_F_COUNT; i++) {
        char name[64];
        if (pdos_pins[i].use != PDOS_USE_REQ || i == omit) {
            continue;
        }
        snprintf(name, sizeof name, "CivDos/%s", pdos_pins[i].name);
        if (i == tamper) {
            uint8_t *c = copy_of(g_raw[i], g_rawn[i], 0u);
            c[g_rawn[i] / 3u] ^= 0x40u;        /* a changed byte with a matching CRC-32 */
            zb_entry(z, name, c, g_rawn[i]);
            free(c);
        } else {
            zb_entry(z, name, g_raw[i], g_rawn[i]);
        }
    }
    zb_finish(z);
}

static void test_zip_source(const Lines *have)
{
    ZipB z;
    Lines L;
    int st, d, mid = (int)PDOS_REQ_COUNT / 2;
    memset(&L, 0, sizeof L);
    make_zip(&z, -1, -1);
    CHECK(hh_set_dos_zip(z.buf, z.n, "C:\\test\\CivDos.zip") == 0, "hh_set_dos_zip");
    st = activate(&L, NULL);
    CHECK(st == PDOS_OK, "activation from an in-memory ZIP: status %d (%s)", st, g_last_msg);
    d = lines_diff(&L, have, "ZIP source", 0);
    CHECK(d == 0, "the ZIP source decodes differently from the folder in %d lines", d);
    (void)hh_set_dos_source(NULL);
    free(z.buf);
    lines_free(&L);
    make_zip(&z, mid, -1);
    CHECK(hh_set_dos_zip(z.buf, z.n, "C:\\test\\CivDos.zip") == 0, "hh_set_dos_zip (one left out)");
    st = activate(NULL, NULL);
    CHECK(st == PDOS_E_MISSING && g_last_failed == mid && strstr(g_last_msg, pdos_pins[mid].name) &&
              strstr(g_last_msg, "CivDos.zip"),
          "ZIP without %s: status %d failed %d message %s", pdos_pins[mid].name, st, g_last_failed,
          g_last_msg);
    (void)hh_set_dos_source(NULL);
    free(z.buf);
    make_zip(&z, -1, mid + 1);
    CHECK(hh_set_dos_zip(z.buf, z.n, "C:\\test\\CivDos.zip") == 0, "hh_set_dos_zip (one changed)");
    st = activate(NULL, NULL);
    CHECK(st == PDOS_E_HASH && g_last_failed == mid + 1 && strstr(g_last_msg, pdos_pins[mid + 1].name),
          "ZIP with %s changed: status %d failed %d message %s", pdos_pins[mid + 1].name, st,
          g_last_failed, g_last_msg);
    (void)hh_set_dos_source(NULL);
    free(z.buf);
    printf("ZIP source: decoded content equal to the folder's; missing and changed files named\n");
}

/* ---- item 4: injected failures ------------------------------------------------------------------- */
static void test_injection(const Lines *have)
{
    static const int kinds[4] = {HH_DOS_MISSING, HH_DOS_SIZE, HH_DOS_ERROR, HH_DOS_FLIP};
    static const int want[4] = {PDOS_E_MISSING, PDOS_E_SIZE, PDOS_E_READ, PDOS_E_HASH};
    int ids[3], i, k, st, n = 0;
    Lines L;
    ids[0] = 0;
    ids[1] = (int)PDOS_REQ_COUNT / 2;
    ids[2] = (int)PDOS_REQ_COUNT - 1;
    memset(&L, 0, sizeof L);
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 4; k++) {
            const char *name = pdos_pins[ids[i]].name;
            CHECK(hh_set_dos_source(g_dos) == 0, "source");
            hh_dos_inject(name, kinds[k]);
            st = activate(ids[i] == PDOS_F_CIV_EXE && kinds[k] == HH_DOS_MISSING ? &L : NULL, NULL);
            hh_dos_inject(NULL, 0);
            n++;
            if (ids[i] == PDOS_F_CIV_EXE && kinds[k] == HH_DOS_MISSING) {
                int d;
                /* E.5.3: CIV_UNP.EXE accepted instead (the overlays then lie at other offsets) */
                CHECK(st == PDOS_OK, "CIV.EXE missing, CIV_UNP.EXE present: status %d (%s)", st,
                      g_last_msg);
                d = lines_diff(&L, have, "CIV_UNP.EXE store", 1);
                CHECK(d == 0, "the CIV_UNP.EXE store differs from CIV.EXE's in %d lines", d);
                continue;
            }
            CHECK(st == want[k] && g_last_failed == ids[i] && strstr(g_last_msg, name) != NULL &&
                      strstr(g_last_msg, g_dos) != NULL,
                  "inject %s kind %d: status %d (want %d) failed %d message %s", name, kinds[k], st,
                  want[k], g_last_failed, g_last_msg);
        }
    }
    CHECK(hh_set_dos_source(g_dos) == 0, "source");
    hh_dos_inject("CIV.EXE", HH_DOS_MISSING);
    hh_dos_inject("CIV_UNP.EXE", HH_DOS_MISSING);
    st = activate(NULL, NULL);
    hh_dos_inject(NULL, 0);
    CHECK(st == PDOS_E_MISSING && g_last_failed == PDOS_F_CIV_EXE &&
              strncmp(g_last_msg, "The DOS graphics profile needs CIV.EXE, which ", 46) == 0,
          "CIV.EXE and CIV_UNP.EXE missing: status %d message %s", st, g_last_msg);
    hh_dos_inject("CIV.EXE", HH_DOS_MISSING);
    hh_dos_inject("CIV_UNP.EXE", HH_DOS_FLIP);
    st = activate(NULL, NULL);
    hh_dos_inject(NULL, 0);
    CHECK(st == PDOS_E_HASH && g_last_failed == PDOS_F_CIV_UNP_EXE,
          "CIV.EXE missing, CIV_UNP.EXE changed: status %d failed %d", st, g_last_failed);
    (void)hh_set_dos_source(NULL);
    st = activate(NULL, NULL);
    CHECK(st == PDOS_E_NONE && g_last_failed == -1 && strstr(g_last_msg, "was not found") != NULL &&
              strstr(g_last_msg, "--dos-data") != NULL && strstr(g_last_msg, "GameData") != NULL &&
              strstr(g_last_msg, "Civ-DOS.zip") != NULL && strstr(g_last_msg, "CivDos") == NULL,
          "no source: status %d message %s (the GameData package, not the old names)", st, g_last_msg);
    CHECK(pdos_assets_status() == PDOS_E_NONE, "the status after a close is PDOS_E_NONE");
    lines_free(&L);
    printf("injected failures: %d cases, CIV_UNP.EXE alternative, no source\n", n + 3);
}

/* ---- item 5: EXEPACK against CIV_UNP.EXE --------------------------------------------------------- */
static void test_exepack(void)
{
    const PdosImage *img = pdos_assets_image();
    const uint8_t *unp = g_raw[PDOS_F_CIV_UNP_EXE];
    uint32_t un = g_rawn[PDOS_F_CIV_UNP_EXE], i, diff = 0u;
    PdosMz mz;
    int r = pdos_mz_parse(unp, un, 0u, &mz);
    CHECK(img != NULL && r == PDOS_D_OK, "store open and CIV_UNP.EXE's header");
    if (img == NULL || r != PDOS_D_OK) {
        return;
    }
    CHECK(img->root.size == mz.image_end - mz.header &&
              memcmp(img->root.image, unp + mz.header, img->root.size) == 0,
          "the unpacked root equals CIV_UNP.EXE's load module (%u bytes)", (unsigned)img->root.size);
    CHECK(img->root.nreloc == mz.nrel, "relocations: %u, CIV_UNP.EXE %u", (unsigned)img->root.nreloc,
          mz.nrel);
    for (i = 0u; i < img->root.nreloc && i < mz.nrel; i++) {
        const uint8_t *e = unp + mz.lfarlc + 4u * i;
        if (img->root.pairs[2u * i] != get16(e) || img->root.pairs[2u * i + 1u] != get16(e + 2)) {
            if (diff < 4u) {
                printf("  relocation %u: %04X:%04X, CIV_UNP.EXE %04X:%04X\n", (unsigned)i,
                       img->root.pairs[2u * i + 1u], img->root.pairs[2u * i], (unsigned)get16(e + 2),
                       (unsigned)get16(e));
            }
            diff++;
        }
    }
    CHECK(diff == 0u, "%u relocations differ in set or order", (unsigned)diff);
    for (i = 0u, diff = 0u; i < mz.nrel; i++) {
        const uint8_t *e = unp + mz.lfarlc + 4u * i;
        diff += pdos_image_is_reloc(get16(e + 2) * 16u + get16(e)) ? 0u : 1u;
    }
    CHECK(diff == 0u, "%u relocation targets not found by pdos_image_is_reloc", (unsigned)diff);
    CHECK(!pdos_image_is_reloc(0x2B010u + 0x1946u), "DGROUP:1946 is not a relocation target");
    CHECK(img->root.cs == mz.cs && img->root.ip == mz.ip && img->root.ss == mz.ss &&
              img->root.sp == mz.sp,
          "entry %04X:%04X stack %04X:%04X; CIV_UNP.EXE %04X:%04X %04X:%04X", img->root.cs,
          img->root.ip, img->root.ss, img->root.sp, mz.cs, mz.ip, mz.ss, mz.sp);
    for (i = 1u; i <= PDOS_OVERLAYS; i++) {
        const PdosOverlay *o = &img->ovl[i];
        uint32_t u = o->base - img->root.file_end + mz.image_end;
        CHECK(o->number == i && u + (o->lm - o->base) + o->size <= un &&
                  memcmp(img->exe + o->base, unp + u, (o->lm - o->base) + o->size) == 0,
              "overlay %u equals CIV_UNP.EXE's tail", (unsigned)i);
    }
    CHECK(img->ovl[PDOS_OVERLAYS].lm + img->ovl[PDOS_OVERLAYS].size == img->exe_size,
          "the last overlay ends at the end of CIV.EXE");
    printf("EXEPACK: %u commands, root %u bytes, %u relocations (%u differences), 23 overlays\n",
           (unsigned)img->root.commands, (unsigned)img->root.size, (unsigned)img->root.nreloc,
           (unsigned)diff);
}

/* ---- item 7: the section lookups ---------------------------------------------------------------- */
static void test_sections(void)
{
    int id, names = 0;
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosSections *s;
        PdosRec *scan, r;
        uint32_t n = 0u, pos = PDOS_TEXT_SCAN_START, i;
        if (pdos_pins[id].kind != PDOS_K_SECTIONS) {
            continue;
        }
        s = pdos_text_sections(id);
        CHECK(s != NULL, "sections of %s", pdos_pins[id].name);
        if (s == NULL) {
            continue;
        }
        while (pdos_text_record(s->data, s->size, &pos, &r)) {
            n++;
        }
        scan = (PdosRec *)xmalloc(n * sizeof *scan);
        pos = PDOS_TEXT_SCAN_START;
        n = 0u;
        while (pdos_text_record(s->data, s->size, &pos, &r)) {
            scan[n++] = r;
        }
        for (i = 0u; i < s->count; i++) {
            const PdosSection *e = &s->sec[i];
            PdosLookup lk;
            char name[300];
            const uint8_t *text;
            uint32_t len;
            int got;
            pdos_section_lookup(s->data, s->size, s->data + e->name.off, e->name.len, scan, n, &lk);
            CHECK(lk.how == e->lookup.how && lk.found == e->lookup.found &&
                      lk.probes == e->lookup.probes && lk.after == e->lookup.after,
                  "%s name %u: the lookup differs from the kept result", pdos_pins[id].name,
                  (unsigned)i);
            memcpy(name, s->data + e->name.off, e->name.len);
            name[e->name.len] = '\0';
            got = pdos_text_section(id, name, &text, &len);
            if (e->records >= 0) {
                /* a name found twice resolves to the first (FORMATS 3.4): the kept result is shared */
                CHECK(got == e->records && len == e->text_len && memcmp(text, e->text, len) == 0,
                      "%s name %u: pdos_text_section gives %d", pdos_pins[id].name, (unsigned)i, got);
            } else {
                CHECK(got == -1 && text == NULL, "%s name %u: -1 expected", pdos_pins[id].name,
                      (unsigned)i);
            }
            names++;
        }
        free(scan);
        CHECK(pdos_text_section(id, "*D2 NO SUCH NAME", NULL, NULL) == -1, "an absent name gives -1");
    }
    CHECK(pdos_text_section(PDOS_F_CREDITS_TXT, "*A", NULL, NULL) == -1, "a line file has no sections");
    printf("section lookups: %d names re-run read-only, equal to the kept results\n", names);
}

/* ---- item 8: registry negatives --------------------------------------------------------------- */
static void test_registry(void)
{
    const PdosImage *img = pdos_assets_image();
    PdosTableDesc d;
    const uint8_t *p;
    uint32_t len, i;
    const char *why;
    uint16_t maxc = 0u;
    int t, ok;
    if (img == NULL) {
        CHECK(0, "store not open");
        return;
    }
    for (t = 0; t < PDOS_T_COUNT; t++) {
        CHECK(pdos_table_resolve(&pdos_tables[t], img, &p, &len, &why) == 1, "table %s: %s",
              pdos_tables[t].id, why);
    }
    d = pdos_tables[PDOS_T_CIV_MAIN_COLOUR];
    d.off = 0x6B30u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "a table at DGROUP:6B30 refused");
    printf("  refused DGROUP:6B30: %s\n", why);
    d.off = 0x6B2Fu;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "a table across DGROUP:6B30 refused");
    d = pdos_tables[PDOS_T_BIRTH_CYCLE];
    d.seg = 0x1946u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "an unrelocated segment word refused");
    printf("  refused [DGROUP:1946]: %s\n", why);
    d = pdos_tables[PDOS_T_BIRTH_CYCLE];
    d.off = 0xFFF0u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "a far table outside its segments refused");
    d = pdos_tables[PDOS_T_TITLE_MENU];
    d.max = 8u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "an unterminated string refused");
    printf("  refused TITLE_MENU with Max 8: %s\n", why);
    d = pdos_tables[PDOS_T_TEXT_TOKENS];
    d.max = 1u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "pointers to long strings refused");
    for (i = 0u; i < 8u; i++) {
        uint16_t v = pdos_table_u16(PDOS_T_CIV_MAIN_COLOUR, i);
        maxc = v > maxc ? v : maxc;
    }
    d = pdos_tables[PDOS_T_CIV_MAIN_COLOUR];
    d.shape_b = (uint16_t)(maxc - 1u);
    ok = pdos_table_resolve(&d, img, &p, &len, &why);
    CHECK(maxc > 0u && ok == 0, "a colour above the range refused (as a colour of 16 would be)");
    d = pdos_tables[PDOS_T_CIV_MAIN_COLOUR];
    d.shape = PDOS_TS_LAST_FFFF;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "last=FFFFh on the colour words refused");
    d = pdos_tables[PDOS_T_BIRTH_CYCLE];
    d.shape_a = 7u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "groups0=7x3 refused");
    d.shape_a = 9u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "groups0=9x3 refused");
    d = pdos_tables[PDOS_T_DRV_DEFAULT_PALETTE];
    d.off = (uint16_t)(img->drv_size - 10u);
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "a driver table past its module refused");
    d = pdos_tables[PDOS_T_ICONPG_UNIT];
    d.space = PDOS_SP_OVL;
    d.ovl = 24u;
    CHECK(pdos_table_resolve(&d, img, &p, &len, &why) == 0, "overlay 24 refused");
    /* accessors: defined values and diagnostics */
    {
        uint32_t t0 = pdos_diag_count(PDOS_DIAG_TABLE);
        CHECK(pdos_table(-1, &len) == NULL && len == 0u, "invalid table id");
        CHECK(pdos_table(PDOS_T_COUNT, &len) == NULL, "table id past the end");
        CHECK(pdos_table_u8(PDOS_T_ICONPG_TERRAIN, 12u) == 0u, "u8 past the end");
        CHECK(pdos_table_u16(PDOS_T_CIV_MAIN_COLOUR, 8u) == 0u, "u16 past the end");
        CHECK(pdos_table_str(PDOS_T_TEXT_TOKENS, 5u, &len) == NULL, "string past the end");
        CHECK(pdos_table_str(PDOS_T_BIRTH_CYCLE, 0u, &len) == NULL, "string of a byte table");
        CHECK(pdos_diag_count(PDOS_DIAG_TABLE) == t0 + 6u, "six table diagnostics counted");
        CHECK(pdos_table_u16(PDOS_T_BIRTH_SCHEDULE, 44u) == 0xFFFFu, "the schedule's last word");
    }
    printf("registry: %d tables valid; 12 negative descriptors refused\n", PDOS_T_COUNT);
}

/* ---- decoders on changed copies (item 9) --------------------------------------------------------- */
static int decode_kind(int kind, const uint8_t *p, uint32_t n)
{
    int r = PDOS_D_OK;
    g_decodes++;
    switch (kind) {
    case PDOS_K_PIC:
    case PDOS_K_PAL: {
        PdosPic pic;
        r = pdos_pic_decode(p, n, &pic, g_scratch);
        if (r == PDOS_D_OK) {
            CHECK(pic.w <= 320u && pic.h <= 200u && (pic.px == NULL) == (pic.w == 0u) &&
                      pic.m0_first <= pic.m0_last + 0u + (pic.has_m0 ? 0u : 255u),
                  "a decoded picture out of bounds");
        }
        break;
    }
    case PDOS_K_EXE: {
        PdosRoot root;
        PdosOverlay ovl[PDOS_OVERLAYS + 1];
        r = pdos_exepack(p, n, &root);
        if (r == PDOS_D_OK) {
            CHECK(root.size <= PDOS_ROOT_MAX, "a root out of bounds");
            r = pdos_overlays(p, n, root.file_end, ovl);
            pdos_root_free(&root);
        }
        break;
    }
    case PDOS_K_DRV: {
        PdosMz mz;
        r = pdos_mz_parse(p, n, 0u, &mz);
        break;
    }
    case PDOS_K_FONT: {
        static PdosFontSet fs;
        r = pdos_font_parse(p, n, &fs);
        if (r == PDOS_D_OK) {
            static const int codes[10] = {-1, 0, 31, 32, 65, 126, 127, 128, 255, 256};
            int k, c, row;
            uint32_t sum = 0u;
            for (k = 0; k <= fs.count + 1; k++) {
                for (c = 0; c < 10; c++) {
                    for (row = -1; row < 36; row++) {
                        sum += pdos_fontset_row(&fs, k, codes[c], row);
                    }
                    sum += (uint32_t)pdos_fontset_advance(&fs, k, codes[c]);
                }
                sum += pdos_fontset_line_height(&fs, k);
            }
            (void)sum;
        }
        break;
    }
    case PDOS_K_LINES: {
        PdosLines l;
        r = pdos_lines_parse(p, n, &l);
        if (r == PDOS_D_OK) {
            pdos_lines_free(&l);
        }
        break;
    }
    case PDOS_K_SECTIONS: {
        PdosSections s;
        r = pdos_sections_parse(p, n, &s);
        if (r == PDOS_D_OK) {
            (void)pdos_sections_find(&s, "*ARCH", NULL, NULL);
            pdos_sections_free(&s);
        }
        break;
    }
    default:
        break;
    }
    CHECK(r >= PDOS_D_OK && r < PDOS_D_COUNT, "a decoder result out of range: %d", r);
    return r;
}

/* the decoder of file i on a changed copy of n bytes */
static int decode_changed(int id, const uint8_t *p, uint32_t n)
{
    uint8_t *c = copy_of(p, n, 0u);
    int r = decode_kind(pdos_pins[id].kind, c, n);
    free(c);
    return r;
}

static uint32_t g_lcg = 0x2545F491u;
static uint32_t lcg(void)
{
    g_lcg = g_lcg * 1103515245u + 12345u;
    return g_lcg >> 1;
}

static void test_truncations(void)
{
    int id, cases = 0, bad = 0;
    for (id = 0; id < PDOS_F_COUNT; id++) {
        uint32_t n = g_rawn[id], cuts[64], k, nc = 0u;
        int kind = pdos_pins[id].kind;
        if (kind == PDOS_K_SND) {
            continue;                /* no decoder of the store: pdos_snd_open's refusals (test_pdos_snd) */
        }
        for (k = 0u; k <= 4u && k < n; k++) {
            cuts[nc++] = k;
        }
        cuts[nc++] = n - 1u;
        for (k = 1u; k <= 8u; k++) {
            cuts[nc++] = (uint32_t)((uint64_t)n * k / 9u);
        }
        if (kind == PDOS_K_PIC || kind == PDOS_K_PAL) {
            uint32_t pos = 0u;
            while (pos + 4u <= n && nc + 8u < 64u) {   /* each chunk boundary +-1 */
                uint32_t tag = get16(g_raw[id] + pos);
                cuts[nc++] = pos + 1u;
                cuts[nc++] = pos + 3u;
                if ((tag & 0xFFu) == 0x58u) {
                    cuts[nc++] = pos + 7u;
                    cuts[nc++] = pos + 9u;
                    cuts[nc++] = pos + 11u;    /* inside the start word */
                    break;
                }
                pos += 4u + (get16(g_raw[id] + pos + 2u) & ~1u);
                cuts[nc++] = pos - 1u;
                cuts[nc++] = pos;
            }
        } else if (kind == PDOS_K_EXE || kind == PDOS_K_DRV) {
            uint32_t h = get16(g_raw[id] + 8) * 16u, cs = get16(g_raw[id] + 22) * 16u;
            cuts[nc++] = 27u;
            cuts[nc++] = 29u;
            cuts[nc++] = h - 1u;
            cuts[nc++] = h + 1u;
            cuts[nc++] = h + cs + 1u;
            cuts[nc++] = h + cs + 15u;
            cuts[nc++] = h + cs + 300u;
        } else if (kind == PDOS_K_FONT) {
            uint32_t N = get16(g_raw[id]), j;
            cuts[nc++] = 1u + 2u * N;
            cuts[nc++] = 3u + 2u * N;
            for (j = 1u; j <= N && nc + 2u < 64u; j++) {
                cuts[nc++] = get16(g_raw[id] + 2u * j) - 9u;
                cuts[nc++] = get16(g_raw[id] + 2u * j) + 1u;
            }
        } else if (kind == PDOS_K_SECTIONS) {
            cuts[nc++] = 511u;
            cuts[nc++] = 525u;
            cuts[nc++] = 527u;
        }
        for (k = 0u; k < nc; k++) {
            int r;
            if (cuts[k] >= n) {
                continue;
            }
            r = decode_changed(id, g_raw[id], cuts[k]);
            cases++;
            if (cuts[k] <= 4u && r == PDOS_D_OK && kind != PDOS_K_LINES) {
                bad++;
            }
            if ((kind == PDOS_K_EXE || kind == PDOS_K_FONT) && r == PDOS_D_OK) {
                bad++;               /* the whole program image and the font file are needed */
            }
        }
    }
    CHECK(bad == 0, "%d truncations accepted where a refusal was expected", bad);
    printf("truncations: %d cases, each a clean result\n", cases);
}

static uint8_t *pic_copy(int id, uint32_t *n)
{
    *n = g_rawn[id];
    return copy_of(g_raw[id], g_rawn[id], 0u);
}

/* the offset of the X tag of a picture */
static uint32_t x_tag_at(const uint8_t *p, uint32_t n)
{
    uint32_t pos = 0u;
    while (pos + 4u <= n && (get16(p + pos) & 0xFFu) != 0x58u) {
        pos += 4u + (get16(p + pos + 2u) & ~1u);
    }
    return pos;
}

static void test_field_edits(void)
{
    uint32_t n, x, s, H, lm, i;
    uint8_t *c;
    int r, id;
    PdosPic a, b;
    static uint8_t px2[PDOS_PIC_MAX_PX];
    /* a picture with M0 and E0: chunk lengths, width and height, the width byte, M0 first/last */
    id = PDOS_F_SP257_PIC;
    c = pic_copy(id, &n);
    CHECK(get16(c) == 0x304Du, "SP257.PIC starts with M0");
    put16(c + 2, 0u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "M0 length 0 refused");
    put16(c + 2, 1u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "M0 length 1 refused");
    put16(c + 2, 771u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "M0 length 771 refused");
    put16(c + 2, 0xFFFFu);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "M0 length FFFFh refused");
    free(c);
    c = pic_copy(PDOS_F_SP299_PIC, &n);       /* E0 (258 bytes) first, then M0 */
    CHECK(get16(c) == 0x3045u && get16(c + 262) == 0x304Du, "SP299.PIC starts with E0 and M0");
    put16(c + 2, 259u);                       /* an odd length: its words are skipped */
    r = decode_kind(PDOS_K_PIC, c, n);
    CHECK(r == PDOS_D_OK, "E0 length 259 reads as 258: %d", r);
    put16(c + 2, 6146u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "a chunk of 6146 bytes refused");
    put16(c + 2, 6144u);
    (void)decode_kind(PDOS_K_PIC, c, n);      /* E0 over M0 and X: any clean result */
    free(c);
    c = pic_copy(PDOS_F_SP256_PAL, &n);
    put16(c + 2, 6000u);
    CHECK(decode_kind(PDOS_K_PAL, c, n) == PDOS_D_TRUNC, "a chunk beyond the end refused");
    free(c);
    c = pic_copy(id, &n);
    x = x_tag_at(c, n);
    put16(c + x + 4u, 0u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "width 0 refused");
    put16(c + x + 4u, 321u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "width 321 refused");
    put16(c + x + 4u, 0xFFFFu);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "width FFFFh refused");
    put16(c + x + 4u, 320u);
    put16(c + x + 6u, 201u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "height 201 refused");
    put16(c + x + 6u, 0xFFFFu);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "height FFFFh refused");
    put16(c + x + 6u, 0u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_SIZE, "height 0 with a width refused");
    put16(c + x + 4u, 0u);
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_OK, "width and height 0: a palette");
    free(c);
    c = pic_copy(id, &n);
    x = x_tag_at(c, n);
    CHECK(pdos_pic_decode(g_raw[id], n, &a, px2) == PDOS_D_OK, "SP257.PIC decodes");
    for (i = 0u; i < 5u; i++) {
        static const uint8_t widths[5] = {0u, 8u, 9u, 12u, 0xFFu};
        c[x + 8u] = widths[i];
        r = pdos_pic_decode(c, n, &b, g_scratch);
        g_decodes++;
        if (widths[i] >= 11u) {
            CHECK(r == PDOS_D_OK && memcmp(a.px, b.px, 64000u) == 0,
                  "width byte %u clamps to 11: the same pixels", widths[i]);
        } else {
            CHECK(r >= 0 && r < PDOS_D_COUNT, "width byte %u: a clean result %d", widths[i], r);
        }
    }
    free(c);
    c = pic_copy(id, &n);
    s = c[4];
    c[4] = c[5];
    c[5] = (uint8_t)s;
    CHECK(decode_kind(PDOS_K_PIC, c, n) == PDOS_D_CHUNK, "M0 first/last swapped refused");
    free(c);
    c = pic_copy(id, &n);
    put16(c + n - n % 2u - 2u, 0u);
    (void)decode_kind(PDOS_K_PIC, c, n);
    free(c);
    /* CIV.EXE: MZ fields */
    id = PDOS_F_CIV_EXE;
    n = g_rawn[id];
    {
        static const struct {
            uint32_t off, value;
            int want;
        } mz[] = {{2u, 512u, PDOS_D_MZ},  {4u, 0u, PDOS_D_MZ},       {4u, 0xFFFFu, PDOS_D_MZ},
                  {8u, 0xFFFFu, PDOS_D_MZ}, {6u, 1u, PDOS_D_EXEPACK}, {6u, 0xFFFFu, PDOS_D_MZ},
                  {24u, 0xFFFFu, -1},      {0u, 0x5A58u, PDOS_D_MZ},  {20u, 0u, PDOS_D_EXEPACK}};
        for (i = 0u; i < sizeof mz / sizeof mz[0]; i++) {
            c = copy_of(g_raw[id], n, 0u);
            put16(c + mz[i].off, mz[i].value);
            r = decode_kind(PDOS_K_EXE, c, n);
            CHECK(mz[i].want < 0 ? r == PDOS_D_OK : r == mz[i].want,
                  "CIV.EXE word %u = %X: result %d, want %d", (unsigned)mz[i].off,
                  (unsigned)mz[i].value, r, mz[i].want);
            free(c);
        }
    }
    /* EXEPACK fields: signature, exepack_size, dest_len, a command byte, a count word, a group */
    H = get16(g_raw[id] + 8) * 16u;
    lm = H;
    s = get16(g_raw[id] + 22) * 16u;          /* the EXEPACK header's offset in the load module */
    {
        static const struct {
            uint32_t off, value;
        } xp[] = {{14u, 0x4253u}, {6u, 0u}, {12u, 0u}, {12u, 0xFFFFu}, {293u, 0u}};
        for (i = 0u; i < sizeof xp / sizeof xp[0]; i++) {
            c = copy_of(g_raw[id], n, 0u);
            if (xp[i].off == 6u) {
                put16(c + lm + s + 6u, get16(c + lm + s + 6u) + 1u);
            } else if (xp[i].off == 293u) {
                put16(c + lm + s + 293u, get16(c + lm + s + 293u) + 1u);
            } else {
                put16(c + lm + s + xp[i].off, xp[i].value);
            }
            CHECK(decode_kind(PDOS_K_EXE, c, n) == PDOS_D_EXEPACK, "EXEPACK field %u refused",
                  (unsigned)xp[i].off);
            free(c);
        }
        c = copy_of(g_raw[id], n, 0u);
        x = lm + s - 1u;
        while (c[x] == 0xFFu) {
            x--;
        }
        c[x] = 0x00u;                          /* the first command byte */
        CHECK(decode_kind(PDOS_K_EXE, c, n) == PDOS_D_EXEPACK, "a bad command byte refused");
        free(c);
        c = copy_of(g_raw[id], n, 0u);
        put16(c + x - 2u, 0xFFFFu);            /* its count word */
        CHECK(decode_kind(PDOS_K_EXE, c, n) == PDOS_D_EXEPACK, "a huge count refused");
        free(c);
    }
    /* overlay headers */
    {
        PdosRoot root;
        PdosOverlay ovl[PDOS_OVERLAYS + 1];
        CHECK(pdos_exepack(g_raw[id], n, &root) == PDOS_D_OK &&
                  pdos_overlays(g_raw[id], n, root.file_end, ovl) == PDOS_D_OK,
              "CIV.EXE's image");
        c = copy_of(g_raw[id], n, 0u);
        c[ovl[5].base] = 'X';
        CHECK(pdos_overlays(c, n, root.file_end, ovl) == PDOS_D_MZ, "overlay 5 without MZ refused");
        free(c);
        CHECK(pdos_overlays(g_raw[id], n, root.file_end, ovl) == PDOS_D_OK, "overlays again");
        c = copy_of(g_raw[id], n, 0u);
        put16(c + ovl[7].base + 26u, 8u);
        CHECK(pdos_overlays(c, n, root.file_end, ovl) == PDOS_D_MZ, "overlay 7 numbered 8 refused");
        free(c);
        CHECK(pdos_overlays(g_raw[id], n - 1u, root.file_end, ovl) != PDOS_D_OK,
              "the last overlay must end at the end of the file");
        pdos_root_free(&root);
    }
    /* FONTS.CV */
    id = PDOS_F_FONTS_CV;
    n = g_rawn[id];
    {
        uint32_t p1 = get16(g_raw[id] + 2);
        static const struct {
            int which;
            uint32_t value;
        } fe[] = {{0, 0u}, {0, 0xFFFFu}, {1, 0u}, {1, 0xFFFFu}, {2, 0u}, {2, 3u}, {3, 0u}};
        for (i = 0u; i < sizeof fe / sizeof fe[0]; i++) {
            c = copy_of(g_raw[id], n, 0u);
            if (fe[i].which == 0) {
                put16(c, fe[i].value);
            } else if (fe[i].which == 1) {
                put16(c + 2, fe[i].value);
            } else if (fe[i].which == 2) {
                c[p1 - 6u] = (uint8_t)fe[i].value;      /* bytes per row */
            } else {
                c[p1 - 7u] = (uint8_t)(c[p1 - 8u] - 1u); /* last < first */
            }
            CHECK(decode_kind(PDOS_K_FONT, c, n) == PDOS_D_FONT, "FONTS.CV edit %u refused", (unsigned)i);
            free(c);
        }
    }
    /* texts: a record of 300 bytes, a section file of 511 bytes, a text without its end marker */
    {
        uint32_t cn = g_rawn[PDOS_F_CREDITS_TXT];
        c = (uint8_t *)xmalloc(cn + 302u);
        memset(c, 'A', 300u);
        c[300] = '\r';
        c[301] = '\n';
        memcpy(c + 302, g_raw[PDOS_F_CREDITS_TXT], cn);
        CHECK(decode_kind(PDOS_K_LINES, c, cn + 302u) == PDOS_D_TEXT, "a record of 300 bytes refused");
        free(c);
        CHECK(decode_changed(PDOS_F_KING_TXT, g_raw[PDOS_F_KING_TXT], 511u) == PDOS_D_TEXT,
              "a section file of 511 bytes refused");
    }
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosSections *ss;
        uint32_t cut, k, pos = PDOS_TEXT_SCAN_START;
        PdosRec rec, last;
        int want;
        if (pdos_pins[id].kind != PDOS_K_SECTIONS) {
            continue;
        }
        ss = pdos_text_sections(id);
        if (ss == NULL || ss->count < 2u) {
            continue;
        }
        /* cut at the end markers (the trailing names not found): the record before them then runs
         * to the end of the file; a text there is refused, a name group kept as -1 */
        k = ss->count - 1u;
        while (k > 0u && ss->sec[k - 1u].records < 0) {
            k--;
        }
        cut = ss->sec[k].name.off;
        last.off = 0u;
        last.len = 0u;
        while (pdos_text_record(g_raw[id], cut, &pos, &rec)) {
            last = rec;
        }
        want = last.len != 0u && g_raw[id][last.off] != '*' ? PDOS_D_TEXT : PDOS_D_OK;
        CHECK(want == PDOS_D_TEXT, "%s: a text precedes the end markers", pdos_pins[id].name);
        CHECK(decode_changed(id, g_raw[id], cut) == want, "%s without its end markers refused",
              pdos_pins[id].name);
    }
    printf("field edits: pictures, palettes, MZ, EXEPACK, overlays, fonts and texts refused cleanly\n");
}

static void test_bit_flips(void)
{
    static const char *const chosen[12] = {"SP257.PIC", "TER257.PIC", "SP299.PIC", "TORCH.PIC",
                                           "BIRTH1.PIC", "ADSCREEN.PIC", "SP256.PAL", "CIV.EXE",
                                           "FONTS.CV", "KING.TXT", "CREDITS.TXT", "MGRAPHIC.EXE"};
    int id, k, total = 0, ok = 0;
    double t0 = now_ms();
    for (id = 0; id < PDOS_F_COUNT; id++) {
        int flips = 32;
        uint8_t *c;
        if (pdos_pins[id].use != PDOS_USE_REQ) {
            continue;
        }
        for (k = 0; k < 12; k++) {
            if (strcmp(chosen[k], pdos_pins[id].name) == 0) {
                flips = 512;
            }
        }
        c = copy_of(g_raw[id], g_rawn[id], 0u);
        for (k = 0; k < flips; k++) {
            uint32_t pos = lcg() % g_rawn[id];
            uint8_t bit = (uint8_t)(1u << (lcg() & 7u));
            c[pos] ^= bit;
            ok += decode_kind(pdos_pins[id].kind, c, g_rawn[id]) == PDOS_D_OK;
            c[pos] ^= bit;
            total++;
        }
        free(c);
    }
    printf("bit flips: %d single-bit changes, %d decoded, %d refused, each clean (%.0f ms)\n", total,
           ok, total - ok, now_ms() - t0);
}

/* ---- item 10: synthetic vectors ------------------------------------------------------------------ */
typedef struct Enc {
    uint8_t bytes[1u << 20];
    uint32_t bits;
    uint32_t maxw, dnext, dcw, dmask;
    uint32_t resets, codes, wide[13];
    uint16_t child[2048][256];
} Enc;
static Enc g_enc;

static void put_bits(Enc *e, uint32_t v, uint32_t w)
{
    uint32_t i;
    for (i = 0u; i < w; i++, e->bits++) {
        if ((v >> i) & 1u) {
            e->bytes[e->bits >> 3] |= (uint8_t)(1u << (e->bits & 7u));
        }
    }
}

static void enc_init(Enc *e, uint32_t maxw_byte)
{
    memset(e->bytes, 0, sizeof e->bytes);
    e->bits = 0u;
    e->maxw = maxw_byte < 11u ? maxw_byte : 11u;
    e->resets = 0u;
    e->codes = 0u;
    memset(e->wide, 0, sizeof e->wide);
}

static void enc_reset(Enc *e)
{
    memset(e->child, 0, sizeof e->child);
    e->dcw = 9u;
    e->dmask = 0x1FFu;
    e->dnext = 0x100u;
}

/* one code at the decoder's width; 1 when the decoder resets after it */
static int emit(Enc *e, uint32_t code)
{
    put_bits(e, code, e->dcw);
    e->wide[e->dcw]++;
    e->codes++;
    e->dnext++;
    if (e->dnext > e->dmask) {
        e->dcw++;
        e->dmask = e->dmask * 2u + 1u;
    }
    if (e->dcw > e->maxw) {
        enc_reset(e);
        e->resets++;
        return 1;
    }
    return 0;
}

/* LZW as R:0000:1318 decodes it: the first code after a start or reset makes the (stale) entry 100h,
 * so the encoder's entries start at 101h */
static void lzw_encode(Enc *e, const uint8_t *in, uint32_t n)
{
    uint32_t i = 0u, k = 0u;
    enc_reset(e);
    while (i < n) {
        uint32_t w = in[i++];
        while (i < n && e->child[w][in[i]] != 0u) {
            w = e->child[w][in[i]];
            i++;
        }
        if (emit(e, w)) {
            k = 0u;
            continue;
        }
        k++;
        if (i < n && 0x100u + k < 2048u) {
            e->child[w][in[i]] = (uint16_t)(0x100u + k);
        }
    }
}

static uint32_t rle_encode(const uint8_t *in, uint32_t n, uint8_t *out)
{
    uint32_t i = 0u, o = 0u;
    while (i < n) {
        uint8_t b = in[i];
        uint32_t run = 1u;
        if (b == 0x90u) {
            out[o++] = 0x90u;
            out[o++] = 0u;
            i++;
            continue;
        }
        while (i + run < n && in[i + run] == b && run < 255u) {
            run++;
        }
        out[o++] = b;
        if (run >= 3u) {
            out[o++] = 0x90u;
            out[o++] = (uint8_t)run;
            i += run;
        } else {
            i++;
        }
    }
    return o;
}

/* a picture file: [M0] X0/X1 header, the width byte, then the code bits (start word's high byte
 * first); returns its size */
static uint32_t pic_file(uint8_t *f, int x1, uint32_t w, uint32_t h, uint8_t maxw, const Enc *e,
                         int m0)
{
    uint32_t p = 0u, nb = (e->bits + 7u) / 8u, i;
    if (m0) {
        put16(f, 0x304Du);
        put16(f + 2, 770u);
        f[4] = 0u;
        f[5] = 255u;
        for (i = 0u; i < 768u; i++) {
            f[6u + i] = (uint8_t)((i * 7u) & 63u);
        }
        p = 774u;
    }
    put16(f + p, x1 ? 0x3158u : 0x3058u);
    put16(f + p + 2u, 0u);
    put16(f + p + 4u, w);
    put16(f + p + 6u, h);
    f[p + 8u] = maxw;
    memcpy(f + p + 9u, e->bytes, nb != 0u ? nb : 1u);
    return p + 9u + (nb != 0u ? nb : 1u);
}

/* encodes pixels as a picture and decodes it again: the decode status; out equal checked */
static uint8_t g_rows[200000];
static uint8_t g_rle[400000];
static uint8_t g_file[600000];
static int round_trip(const uint8_t *px, uint32_t w, uint32_t h, int x1, uint8_t maxw, const char *what)
{
    uint32_t rb = x1 ? (w + 1u) / 2u : w, y, x, nr, n;
    PdosPic pic;
    int r;
    for (y = 0u; y < h; y++) {
        for (x = 0u; x < rb; x++) {
            if (x1) {
                uint8_t lo = px[y * w + 2u * x], hi = 2u * x + 1u < w ? px[y * w + 2u * x + 1u] : 5u;
                g_rows[y * rb + x] = (uint8_t)(lo | (hi << 4));
            } else {
                g_rows[y * rb + x] = px[y * w + x];
            }
        }
    }
    nr = rle_encode(g_rows, rb * h, g_rle);
    enc_init(&g_enc, maxw);
    lzw_encode(&g_enc, g_rle, nr);
    n = pic_file(g_file, x1, w, h, maxw, &g_enc, 1);
    r = pdos_pic_decode(g_file, n, &pic, g_scratch);
    CHECK(r == PDOS_D_OK && pic.w == w && pic.h == h && pic.x1 == (uint8_t)x1 &&
              memcmp(pic.px, px, w * h) == 0,
          "%s: round trip (status %d)", what, r);
    return r;
}

static int codes_file(const uint32_t *codes, int n, uint32_t w, uint32_t h, uint8_t maxw, uint32_t trim,
                      PdosPic *pic)
{
    int i;
    uint32_t size;
    enc_init(&g_enc, maxw);
    for (i = 0; i < n; i++) {
        put_bits(&g_enc, codes[i], 9u);
    }
    size = pic_file(g_file, 0, w, h, maxw, &g_enc, 0);
    return pdos_pic_decode(g_file, size - trim, pic, g_scratch);
}

static void test_synthetic_pictures(void)
{
    static uint8_t px[64000];
    uint32_t i, seed = 7u;
    PdosPic pic;
    int r;
    /* runs, strings, width growth at 1FFh/3FFh/7FFh and resets at entry 7FFh */
    for (i = 0u; i < 64000u; i++) {
        seed = seed * 1664525u + 1013904223u;
        px[i] = (uint8_t)((seed >> 24) % 7u == 0u ? (seed >> 8) & 0xFFu : (i / 37u) & 15u);
    }
    round_trip(px, 320u, 200u, 0, 11u, "320x200 X0, 11-bit codes");
    CHECK(g_enc.resets >= 1u && g_enc.wide[9] > 0u && g_enc.wide[10] > 0u && g_enc.wide[11] > 0u,
          "codes of 9, 10 and 11 bits and %u resets", (unsigned)g_enc.resets);
    printf("synthetic LZW: %u codes (9: %u, 10: %u, 11: %u bits), %u resets\n", (unsigned)g_enc.codes,
           (unsigned)g_enc.wide[9], (unsigned)g_enc.wide[10], (unsigned)g_enc.wide[11],
           (unsigned)g_enc.resets);
    round_trip(px, 320u, 200u, 0, 0xFFu, "width byte FFh (clamped to 11)");
    round_trip(px, 64u, 10u, 0, 10u, "maximum width 10");
    round_trip(px, 64u, 10u, 0, 9u, "maximum width 9");
    for (i = 0u; i < 64u; i++) {
        px[i] = (uint8_t)(i < 20u ? 'A' : i < 40u ? 0x90u : (i * 3u) & 0xFFu);
    }
    round_trip(px, 16u, 4u, 0, 11u, "runs and strings across rows, literal 90h");
    for (i = 0u; i < 39u; i++) {
        px[i] = (uint8_t)((i * 5u + 3u) & 15u);
    }
    round_trip(px, 13u, 3u, 1, 11u, "X1 of odd width 13");
    round_trip(px, 1u, 1u, 1, 11u, "X1 of width 1");
    /* KwKwK, c > next, the stale entry 100h, a first code above FFh after a start or a reset */
    {
        static const uint32_t kw[2] = {0x41u, 0x101u}, beyond[2] = {0x41u, 0x105u},
                              stale[2] = {0x41u, 0x100u}, first[1] = {0x141u},
                              reset[3] = {0x41u, 0x42u, 0x101u}, roots[3] = {0x41u, 0x42u, 0x43u};
        r = codes_file(kw, 2, 3u, 1u, 11u, 0u, &pic);
        CHECK(r == PDOS_D_OK && memcmp(pic.px, "AAA", 3u) == 0, "KwKwK: %d", r);
        r = codes_file(beyond, 2, 3u, 1u, 11u, 0u, &pic);
        CHECK(r == PDOS_D_OK && memcmp(pic.px, "AAA", 3u) == 0, "a code beyond next decodes as next");
        r = codes_file(stale, 2, 3u, 1u, 11u, 0u, &pic);
        CHECK(r == PDOS_D_LZW, "an expansion through the stale entry 100h refused: %d", r);
        r = codes_file(first, 1, 1u, 1u, 11u, 0u, &pic);
        CHECK(r == PDOS_D_LZW, "a first code above FFh refused: %d", r);
        r = codes_file(roots, 3, 3u, 1u, 8u, 0u, &pic);
        CHECK(r == PDOS_D_OK && memcmp(pic.px, "ABC", 3u) == 0, "width byte 8: roots only, %d", r);
        r = codes_file(reset, 3, 3u, 1u, 8u, 0u, &pic);
        CHECK(r == PDOS_D_LZW, "a first code above FFh after a reset refused: %d", r);
        /* the last code: bits in the missing byte of an odd file's half word, or a word past the end */
        r = codes_file(roots, 2, 2u, 1u, 11u, 0u, &pic);
        CHECK(r == PDOS_D_OK && memcmp(pic.px, "AB", 2u) == 0, "two codes: %d", r);
        r = codes_file(roots, 2, 2u, 1u, 11u, 1u, &pic);
        CHECK(r == PDOS_D_LZW, "a code using the missing byte refused: %d", r);
        r = codes_file(roots, 2, 2u, 1u, 11u, 2u, &pic);
        CHECK(r == PDOS_D_TRUNC, "a code needing a word past the end refused: %d", r);
    }
    /* 90h 0 and 90h 1 (256 copies after the earlier one) */
    {
        static const uint8_t rle[3] = {0x41u, 0x90u, 0x01u}, lit[4] = {0x90u, 0x00u, 0x42u, 0x42u};
        uint32_t n;
        enc_init(&g_enc, 11u);
        lzw_encode(&g_enc, rle, 3u);
        n = pic_file(g_file, 0, 257u, 1u, 11u, &g_enc, 0);
        r = pdos_pic_decode(g_file, n, &pic, g_scratch);
        for (i = 0u; r == PDOS_D_OK && i < 257u; i++) {
            r = pic.px[i] == 0x41u ? r : -1;
        }
        CHECK(r == PDOS_D_OK, "90h 1 gives 256 copies after the earlier one: %d", r);
        enc_init(&g_enc, 11u);
        lzw_encode(&g_enc, lit, 4u);
        n = pic_file(g_file, 0, 3u, 1u, 11u, &g_enc, 0);
        r = pdos_pic_decode(g_file, n, &pic, g_scratch);
        CHECK(r == PDOS_D_OK && pic.px[0] == 0x90u && pic.px[1] == 0x42u && pic.px[2] == 0x42u,
              "90h 0 is a literal 90h");
    }
    /* chunks: a palette, two M0, an M0 of 772 bytes, a chunk of 6146 bytes */
    {
        uint8_t rgb[768];
        uint32_t n;
        enc_init(&g_enc, 11u);
        n = pic_file(g_file, 0, 0u, 0u, 11u, &g_enc, 1);
        r = pdos_pic_decode(g_file, n, &pic, g_scratch);
        CHECK(r == PDOS_D_OK && pic.w == 0u && pic.h == 0u && pic.px == NULL && pic.has_m0 &&
                  pic.m0_first == 0u && pic.m0_last == 255u && pic.m0[767] == (uint8_t)((767u * 7u) & 63u),
              "a palette-only file");
        memset(rgb, 0xEE, sizeof rgb);
        g_file[4] = 10u;
        g_file[5] = 11u;
        r = pdos_pic_decode(g_file, n, &pic, g_scratch);
        pdos_pal_dac(&pic, rgb);
        CHECK(r == PDOS_D_OK && rgb[29] == 0xEEu && rgb[30] == pic.m0[0] && rgb[35] == pic.m0[5] &&
                  rgb[36] == 0xEEu,
              "G#28 places entries first..last only");
        memmove(g_file + 774, g_file, n);
        memcpy(g_file, g_file + 774, 774u);
        r = pdos_pic_decode(g_file, n + 774u, &pic, g_scratch);
        CHECK(r == PDOS_D_CHUNK, "two M0 chunks refused: %d", r);
        enc_init(&g_enc, 11u);
        n = pic_file(g_file, 0, 0u, 0u, 11u, &g_enc, 1);
        memmove(g_file + 2, g_file, n);
        put16(g_file, 0x304Du);
        put16(g_file + 2, 772u);
        g_file[4] = 0u;
        g_file[5] = 255u;
        r = pdos_pic_decode(g_file, n + 2u, &pic, g_scratch);
        CHECK(r == PDOS_D_CHUNK, "an M0 of 772 bytes refused: %d", r);
        memset(g_file, 0, 6150u + 16u);
        put16(g_file, 0x3045u);
        put16(g_file + 2, 6146u);
        put16(g_file + 6150, 0x3058u);
        r = pdos_pic_decode(g_file, 6150u + 10u, &pic, g_scratch);
        CHECK(r == PDOS_D_CHUNK, "a chunk of 6146 bytes refused: %d", r);
        put16(g_file + 2, 6144u);
        put16(g_file + 6148, 0x3058u);
        r = pdos_pic_decode(g_file, 6148u + 8u, &pic, g_scratch);
        CHECK(r == PDOS_D_OK && pic.w == 0u, "a chunk of 6144 bytes accepted: %d", r);
        r = pdos_pic_decode(g_file, 6148u + 7u, &pic, g_scratch);
        CHECK(r == PDOS_D_TRUNC, "a header word past the end refused: %d", r);
        put16(g_file, 0x3045u);
        r = pdos_pic_decode(g_file, 6146u, &pic, g_scratch);
        CHECK(r == PDOS_D_TRUNC, "no X tag before the end refused: %d", r);
    }
}

/* a small EXEPACK image: MZ header (32 bytes), packed data (H), EXEPACK header, stub and message
 * (zeros), relocations; the commands are a fill and a copy */
static uint32_t make_exepack(uint8_t *f, uint32_t fill_count, uint8_t *expect)
{
    const uint32_t H = 48u, D = 64u, hdr = 32u, L = 48u + 293u + 32u + 4u;
    uint8_t *lm = f + hdr;
    uint32_t i;
    memset(f, 0, hdr + L);
    for (i = 0u; i < 21u; i++) {
        lm[i] = (uint8_t)(i + 1u);
    }
    for (i = 21u; i <= 40u; i++) {
        lm[i] = (uint8_t)(100u + i);
    }
    put16(lm + 41, 20u);
    lm[43] = 0xB3u;                            /* copy 20, last */
    lm[44] = 0xAAu;
    put16(lm + 45, fill_count);
    lm[47] = 0xB0u;                            /* fill */
    put16(lm + H, 0x1234u);                    /* real IP, CS, mem_start, exepack_size, SP, SS */
    put16(lm + H + 2u, 0x0001u);
    put16(lm + H + 6u, L - H);
    put16(lm + H + 8u, 0x0100u);
    put16(lm + H + 10u, 0x0002u);
    put16(lm + H + 12u, D / 16u);
    put16(lm + H + 14u, 0x4252u);
    put16(lm + H + 293u, 2u);                  /* group 0: two relocations */
    put16(lm + H + 295u, 0x0002u);
    put16(lm + H + 297u, 0x0030u);
    put16(f, 0x5A4Du);
    put16(f + 2, hdr + L);                     /* one page: image end = e_cblp */
    put16(f + 4, 1u);
    put16(f + 8, hdr / 16u);
    put16(f + 20, 0x10u);
    put16(f + 22, H / 16u);
    put16(f + 24, 0x1Cu);
    if (expect != NULL) {
        /* fill: dst[64 - fill .. 63] = AA; d = 63 - fill; copy: dst[d - 19 .. d] = packed 21..40 */
        uint32_t d = 63u - fill_count;
        memcpy(expect, lm, H);
        memset(expect + 48, 0, 16u);
        memset(expect + 64u - fill_count, 0xAA, fill_count);
        memmove(expect + d - 19u, lm + 21, 20u);
    }
    return hdr + L;
}

static void test_synthetic_exepack(void)
{
    uint8_t f[512], expect[64];
    PdosRoot root;
    uint32_t n;
    int r;
    n = make_exepack(f, 16u, expect);
    r = pdos_exepack(f, n, &root);
    CHECK(r == PDOS_D_OK && root.size == 64u && memcmp(root.image, expect, 64u) == 0 &&
              root.nreloc == 2u && root.pairs[0] == 2u && root.pairs[2] == 0x30u && root.cs == 1u &&
              root.ip == 0x1234u && root.ss == 2u && root.sp == 0x100u && root.commands == 2u,
          "a synthetic EXEPACK image: %d", r);
    if (r == PDOS_D_OK) {
        pdos_root_free(&root);
    }
    n = make_exepack(f, 20u, expect);          /* the fill ends exactly at the unread bytes */
    r = pdos_exepack(f, n, &root);
    CHECK(r == PDOS_D_OK && memcmp(root.image, expect, 64u) == 0,
          "a fill touching the in-place limit accepted: %d", r);
    if (r == PDOS_D_OK) {
        pdos_root_free(&root);
    }
    n = make_exepack(f, 21u, NULL);            /* one byte over the unread packed data */
    CHECK(pdos_exepack(f, n, &root) == PDOS_D_EXEPACK, "a fill over unread bytes refused");
    n = make_exepack(f, 16u, NULL);
    f[32 + 43] = 0xB2u;                        /* no last command: the loop runs out */
    CHECK(pdos_exepack(f, n, &root) == PDOS_D_EXEPACK, "commands without a last one refused");
    n = make_exepack(f, 16u, NULL);
    put16(f + 32 + 48 + 297, 0x003Fu);         /* a relocation past the image */
    CHECK(pdos_exepack(f, n, &root) == PDOS_D_EXEPACK, "a relocation past the image refused");
    printf("synthetic EXEPACK: fill and copy, the in-place limit, refusals\n");
}

static void test_synthetic_fonts(void)
{
    uint8_t f[46];
    PdosFontSet fs;
    int r;
    memset(f, 0, sizeof f);
    put16(f, 3u);
    put16(f + 2, 18u);
    put16(f + 4, 30u);
    put16(f + 6, 44u);
    f[8] = 9u;                                 /* font 1: widths 9 and 5 */
    f[9] = 5u;
    f[10] = 'A';
    f[11] = 'B';
    f[12] = 1u;                                /* one byte per row */
    f[13] = 0u;
    f[14] = 2u;                                /* height 2 */
    f[15] = 1u;                                /* spacing */
    f[16] = 0u;
    f[17] = 0u;
    f[18] = 0xF0u;
    f[19] = 0x81u;
    f[20] = 0x3Cu;
    f[21] = 0x42u;
    f[22] = '0';                               /* font 2: two bytes per row, fixed 8 */
    f[23] = '1';
    f[24] = 2u;
    f[25] = 8u;
    f[26] = 1u;
    f[27] = 0u;
    f[28] = 0u;                                /* no extra row */
    f[30] = 0x12u;
    f[31] = 0x34u;
    f[32] = 0x56u;
    f[33] = 0x78u;
    f[34] = 200u;                              /* font 3: widths 200 and 120, spacing 100 */
    f[35] = 120u;
    f[36] = 'a';
    f[37] = 'b';
    f[38] = 1u;
    f[39] = 0u;
    f[40] = 1u;
    f[41] = 100u;
    f[44] = 0x11u;
    f[45] = 0x22u;
    f[28] = 0u;
    f[42] = 1u;                                /* font 3 with an extra row leaves the file */
    r = pdos_font_parse(f, 46u, &fs);
    CHECK(r == PDOS_D_FONT, "font 3's two rows leave the file: %d", r);
    f[42] = 0u;
    r = pdos_font_parse(f, 46u, &fs);
    CHECK(r == PDOS_D_OK && fs.count == 3, "three synthetic fonts: %d", r);
    if (r != PDOS_D_OK) {
        return;
    }
    CHECK(pdos_fontset_row(&fs, 1, 'A', 0) == 0xF081u, "a 9-pixel glyph borrows the next glyph's byte");
    CHECK(pdos_fontset_row(&fs, 1, 'B', 0) == 0x813Cu, "the last glyph borrows the next row's byte");
    CHECK(pdos_fontset_row(&fs, 1, 'B', 1) == 0x4230u, "the last row borrows the next font's byte");
    CHECK(pdos_fontset_row(&fs, 2, '1', 0) == 0x5678u, "two bytes per row");
    CHECK(pdos_fontset_row(&fs, 3, 'b', 0) == 0x2200u, "a byte past the file reads 0");
    CHECK(pdos_fontset_row(&fs, 1, 'C', 0) == 0u && pdos_fontset_row(&fs, 1, 'A', 2) == 0u &&
              pdos_fontset_row(&fs, 0, 'A', 0) == 0u,
          "rows outside the font read 0");
    CHECK(pdos_fontset_advance(&fs, 1, 'A') == 10 && pdos_fontset_advance(&fs, 1, 'B') == 6 &&
              pdos_fontset_advance(&fs, 2, '0') == 8,
          "advances: width + spacing");
    CHECK(pdos_fontset_advance(&fs, 3, 'a') == 44 && pdos_fontset_advance(&fs, 3, 'b') == -36,
          "advances wrap to a byte and are sign-extended (cbw)");
    CHECK(pdos_fontset_advance(&fs, 1, 0x80) == 0 && pdos_fontset_advance(&fs, 1, '@') == 0 &&
              pdos_fontset_advance(&fs, 0, 'A') == 0 && pdos_fontset_advance(&fs, 4, 'A') == 0,
          "G#4 gives 0 outside its fonts and codes");
    CHECK(pdos_fontset_line_height(&fs, 1) == 2u && pdos_fontset_line_height(&fs, 2) == 1u &&
              pdos_fontset_line_height(&fs, 0) == 0u && pdos_fontset_line_height(&fs, 4) == 0u,
          "line heights");
    printf("synthetic fonts: one and two bytes per row, borrowed bytes, G#4 and G#12\n");
}

static uint32_t name_hash8(const char *s)
{
    uint32_t h = 0u, i;
    for (i = 0u; s[i] != '\0'; i++) {
        h += (uint32_t)((int32_t)(signed char)s[i] * (int32_t)i);
    }
    return h & 0xFFu;
}

static void test_synthetic_texts(void)
{
    static const char lines_txt[] = "ab\rc\r\n\r\n  de\n\x1A" "fg\r\n";
    static const char body[] = "*A\r\ntext one\r\n*B\r\n*C\r\ntwo\r\nthree\r\n*END\r\n\x1A";
    static uint8_t f[1200];
    PdosLines l;
    PdosSections s;
    const uint8_t *t;
    uint32_t len, n, k, slot;
    int r;
    r = pdos_lines_parse((const uint8_t *)lines_txt, (uint32_t)sizeof lines_txt - 1u, &l);
    CHECK(r == PDOS_D_OK && l.count == 2u && l.rec[0].len == 4u &&
              memcmp(l.data + l.rec[0].off, "ab\rc", 4u) == 0 && l.rec[1].len == 2u &&
              memcmp(l.data + l.rec[1].off, "de", 2u) == 0,
          "lone CR kept, blank lines and leading blanks skipped, 1Ah ends the stream");
    if (r == PDOS_D_OK) {
        pdos_lines_free(&l);
    }
    r = pdos_lines_parse((const uint8_t *)"\r\nx", 3u, &l);
    CHECK(r == PDOS_D_OK && l.count == 0u, "an empty first record ends the stream");
    if (r == PDOS_D_OK) {
        pdos_lines_free(&l);
    }
    /* a section file: the index of 8 template lines, a blank line, then the sections */
    for (k = 0u; k < 8u; k++) {
        memset(f + 66u * k, '0', 64u);
        f[66u * k + 64u] = '\r';
        f[66u * k + 65u] = '\n';
    }
    f[528] = '\r';
    f[529] = '\n';
    memcpy(f + 530, body, sizeof body - 1u);
    n = 530u + (uint32_t)sizeof body - 1u;
    slot = name_hash8("*A");
    put16(f + 2u * (slot + slot / 32u), 530u);          /* *A cached */
    slot = name_hash8("*C");
    put16(f + 2u * (slot + slot / 32u), 549u);          /* *C: a stale offset (+1) on its path */
    r = pdos_sections_parse(f, n, &s);
    CHECK(r == PDOS_D_OK && s.count == 4u, "a synthetic section file: %d", r);
    if (r == PDOS_D_OK) {
        CHECK(s.sec[0].lookup.how == PDOS_LOOKUP_INDEX && s.sec[0].lookup.found == 530u &&
                  s.sec[0].lookup.probes == 1u,
              "*A found through the index");
        CHECK(s.sec[2].lookup.how == PDOS_LOOKUP_SCAN && s.sec[2].lookup.found == 548u &&
                  s.sec[2].lookup.probes == 2u,
              "*C: the stale slot, then an empty one, then the scan");
        CHECK(pdos_sections_find(&s, "*A", &t, &len) == 1 && len == 9u && memcmp(t, "text one ", 9u) == 0,
              "*A's text");
        CHECK(pdos_sections_find(&s, "*B", &t, &len) == 2 && len == 10u && memcmp(t, "two three ", 10u) == 0,
              "*B skips the '*' records of its group");
        CHECK(pdos_sections_find(&s, "*C", &t, &len) == 2, "*C shares the text");
        CHECK(pdos_sections_find(&s, "*END", &t, &len) == -1 && t == NULL,
              "the end marker runs to the end: -1");
        CHECK(pdos_sections_find(&s, "*Z", NULL, NULL) == -1, "an absent name");
        pdos_sections_free(&s);
    }
    CHECK(pdos_sections_parse(f, n - 7u, &s) == PDOS_D_TEXT, "a text running to the end refused");
    f[512] = '\n';
    CHECK(pdos_sections_parse(f, n, &s) == PDOS_D_TEXT, "an empty first record at 0200h refused");
    f[512] = '0';
    memset(f + 530, 'x', 300u);
    f[830] = '\r';
    f[831] = '\n';
    CHECK(pdos_sections_parse(f, 832u, &s) == PDOS_D_TEXT, "a record of 300 bytes refused");
    CHECK(pdos_sections_parse(f, 525u, &s) == PDOS_D_TEXT, "a file shorter than the index refused");
    printf("synthetic texts: line records, the index, stale slots, the scan, end markers\n");
}

/* ---- E.13.7: shapes ------------------------------------------------------------------------------ */
static int is_uncut(int f, int i)
{
    if (f == PDOS_SH_TERRAIN) {
        return i >= 160;                       /* rows 10 and 11: the EGA cut's alone */
    }
    if (f == PDOS_SH_RIVER) {
        return i == 0 || i == 16;
    }
    if (f == PDOS_SH_ICON) {
        return (i >= 40 && i < 64) || (i >= 64 && (i - 64) % 32 >= 28);
    }
    return 0;
}

static void shape_size(int f, int i, int *w, int *h)
{
    static const int fw[PDOS_SH_COUNT] = {41, 16, 8, 16, 16, 16, 16, 16, 7, 16, 0, 8, 7, 20, 13};
    static const int fh[PDOS_SH_COUNT] = {58, 16, 8, 16, 16, 16, 16, 16, 15, 16, 0, 16, 7, 9, 14};
    *w = fw[f];
    *h = fh[f];
    if (f == PDOS_SH_ICON) {
        *w = i < 7 ? 16 : i == 7 ? 13 : i < 16 ? 7 : 15;
        *h = i < 7 ? 16 : i == 7 ? 14 : i < 16 ? 7 : 15;
    }
}

static void test_shapes_structure(void)
{
    static const int counts[PDOS_SH_COUNT] = {3, 192, 32, 4, 8, 8, 1, 32, 60, 4, 320, 9, 1, 1, 1};
    const PdosShapeStore *st = pdos_shapes_store();
    int f, i, bad = 0, zeros = 0, sizes = 0;
    uint32_t u0 = pdos_diag_count(PDOS_DIAG_SHAPE_UNCUT), r0 = pdos_diag_count(PDOS_DIAG_SHAPE_RANGE);
    CHECK(st != NULL, "the shape store is open");
    if (st == NULL) {
        return;
    }
    for (f = 0; f < PDOS_SH_COUNT; f++) {
        CHECK(pdos_shape_count(f) == counts[f], "family %s: %d entries", g_fam[f], pdos_shape_count(f));
        for (i = 0; i < counts[f]; i++) {
            const PdosShape *s = pdos_shape(f, i);
            int w, h;
            if ((s == NULL) != is_uncut(f, i)) {
                bad++;
                printf("  %s %d: %s\n", g_fam[f], i, s == NULL ? "uncut" : "cut");
            }
            if (s != NULL) {
                uint32_t k, nz = 0u;
                shape_size(f, i, &w, &h);
                sizes += s->w == (uint16_t)w && s->h == (uint16_t)h ? 0 : 1;
                for (k = 0u; k < (uint32_t)s->w * s->h; k++) {
                    nz += s->px[k] != 0u;
                }
                if (nz == 0u) {
                    zeros++;
                    CHECK(f == PDOS_SH_ICON && (i == 0 || i == 1 || i == 18 || i == 27),
                          "all-zero shape %s %d", g_fam[f], i);
                }
            }
        }
    }
    CHECK(bad == 0, "%d entries cut or uncut against the DOS table", bad);
    CHECK(sizes == 0, "%d shapes of another size", sizes);
    CHECK(zeros == 4, "%d all-zero shapes (ICON 0, 1, 18, 27 expected)", zeros);
    CHECK(pdos_diag_count(PDOS_DIAG_SHAPE_UNCUT) == u0 + 90u, "90 uncut diagnostics counted: %u",
          (unsigned)(pdos_diag_count(PDOS_DIAG_SHAPE_UNCUT) - u0));
    for (i = 6; i <= 9; i++) {
        int m;
        for (m = 1; m < 16; m++) {
            CHECK(pdos_shape(PDOS_SH_TERRAIN, 16 * i + m) == pdos_shape(PDOS_SH_TERRAIN, 16 * i),
                  "TERRAIN %d holds %d's handle", 16 * i + m, 16 * i);
        }
    }
    for (i = 0; i <= 5; i++) {
        CHECK(pdos_shape(PDOS_SH_TERRAIN, 16 * i + 1) != pdos_shape(PDOS_SH_TERRAIN, 16 * i),
              "TERRAIN %d has its own shape", 16 * i + 1);
    }
    CHECK(pdos_shape(PDOS_SH_ICON, 7) == pdos_shape(PDOS_SH_TORCH, 0), "ICON 7 is the torch");
    CHECK(pdos_shape(-1, 0) == NULL && pdos_shape(PDOS_SH_COUNT, 0) == NULL &&
              pdos_shape(PDOS_SH_REPORT, 3) == NULL && pdos_shape(PDOS_SH_REPORT, -1) == NULL &&
              pdos_shape_count(-1) == 0 && pdos_shape_count(PDOS_SH_COUNT) == 0,
          "out of range: NULL");
    CHECK(pdos_diag_count(PDOS_DIAG_SHAPE_RANGE) == r0 + 4u, "four range diagnostics counted");
    CHECK(st->pixel_bytes == 114709u && st->filled == 586u && st->nshapes == 525u,
          "shape bytes %u, entries %u, shapes %u", (unsigned)st->pixel_bytes, (unsigned)st->filled,
          (unsigned)st->nshapes);
    printf("shapes: %u bytes, %u entries filled, %u cut shapes, 90 uncut, 4 empty\n",
           (unsigned)st->pixel_bytes, (unsigned)st->filled, (unsigned)st->nshapes);
}

/* OPT-GFX-EGA-04: the EGA set (SPRITES 2 step 6', 5), answered while the program's driver is EGA */
static void test_shapes_ega(void)
{
    const PdosShapeStore *st = pdos_shapes_store_ega();
    const PdosPic *sprites = pdos_pic(PDOS_F_SPRITES_PIC);
    const PdosShape *s;
    uint32_t n, i;
    const PdosCut *t = pdos_shapes_table_ega(&n);
    int bad = 0, k;
    CHECK(st != NULL && sprites != NULL, "the EGA set is open");
    if (st == NULL || sprites == NULL) {
        return;
    }
    CHECK(st->pixel_bytes == 92181u && st->filled == 414u && st->nshapes == 413u,
          "EGA shape bytes %u, entries %u, shapes %u", (unsigned)st->pixel_bytes, (unsigned)st->filled,
          (unsigned)st->nshapes);
    for (i = 0u; i < n; i++) {
        CHECK(t[i].kind == PDOS_CUT_COPY || (t[i].source != PDOS_SRC_TER257 && t[i].source != PDOS_SRC_SP257),
              "EGA table row %u: no TER257 or SP257 page", (unsigned)i);
    }
    CHECK(n == 20u && t[2].o5_from == 0x1667u && t[3].disp == 0xB888u, "EGA table: 20 rows, the terrain third");
    pdos_ega_select(1);
    CHECK(pdos_ega_active(), "the program's driver is EGA");
    for (k = 0; k < 12; k++) {
        int v;
        for (v = 0; v < 2; v++) {
            int r, c;
            s = pdos_shape(PDOS_SH_TERRAIN, 16 * k + v);
            if (s == NULL || s->w != 16u || s->h != 16u) {
                bad++;
                continue;
            }
            for (r = 0; r < 16; r++) {           /* SPRITES.PIC (16k, 16v): no E0, its 4-bit pixels */
                for (c = 0; c < 16; c++) {
                    bad += s->px[r * 16 + c] != (sprites->px[(16 * v + r) * 320 + 16 * k + c] & 15u);
                }
            }
        }
    }
    CHECK(bad == 0, "EGA T[i][0], T[i][1]: page 3's (16i, 0) and (16i, 16), i 0..11 (%d differ)", bad);
    CHECK(pdos_shape(PDOS_SH_TERRAIN, 2) == NULL && pdos_shape(PDOS_SH_COAST, 0) == NULL &&
              pdos_shape(PDOS_SH_MOUTH, 0) == NULL && pdos_shape(PDOS_SH_TERRAIN, 191) == NULL,
          "EGA: no variants past 1, no coast quarters or mouths");
    s = pdos_shape(PDOS_SH_ROAD, 3);
    bad = s == NULL;
    for (k = 0; s != NULL && k < 256; k++) {     /* ROAD 3 from page 1, SPRITES.PIC's copy (48, 48) */
        bad += s->px[k] != (sprites->px[(48 + k / 16) * 320 + 48 + k % 16] & 15u);
    }
    CHECK(bad == 0 && pdos_shape(PDOS_SH_ICON, 7) == pdos_shape(PDOS_SH_TORCH, 0),
          "EGA: the shared cuts from SPRITES.PIC's copy; ICON 7 the torch");
    s = pdos_shape(PDOS_SH_REPORT, 0);
    {
        const PdosPic *sp299 = pdos_pic(PDOS_F_SP299_PIC);
        int r, c;
        bad = s == NULL || sp299 == NULL;
        for (r = 0; !bad && r < 58; r++) {         /* SP299 through its E0 table, E#19's phase (x + y) */
            for (c = 0; c < 41; c++) {
                bad += s->px[r * 41 + c] != pdos_ega_pic_px(sp299, sp299->px[(142 + r) * 320 + 160 + c], 160 + c,
                                                            142 + r);
            }
        }
        CHECK(bad == 0, "EGA REPORT 0: SP299's (160, 142) through its E0 table (%d differ)", bad);
    }
    pdos_ega_select(0);
    CHECK(!pdos_ega_active() && pdos_shape(PDOS_SH_TERRAIN, 2) != NULL, "back on VGA: the 256-colour set");
    printf("EGA shapes: %u bytes, %u entries filled, %u cut shapes; the set follows the driver\n",
           (unsigned)st->pixel_bytes, (unsigned)st->filled, (unsigned)st->nshapes);
}

static void test_recolour(void)
{
    static const uint16_t cases[4][2] = {{15u, 10u}, {7u, 2u}, {2u, 11u}, {10u, 2u}};
    static const uint8_t art[8] = {2u, 3u, 7u, 10u, 11u, 15u, 0u, 5u};
    static uint8_t page[64000], orig[64000];
    int c;
    uint32_t i;
    for (c = 0; c < 4; c++) {
        uint16_t main_c = cases[c][0], second = cases[c][1];
        int bad = 0;
        for (i = 0u; i < 64000u; i++) {
            orig[i] = i >= 160u * 320u && i < 192u * 320u ? art[(i * 13u + i / 320u) % 8u] : 0xEEu;
        }
        memcpy(page, orig, sizeof page);
        pdos_shapes_unit_recolour(page, main_c, second);
        for (i = 0u; i < 64000u; i++) {
            uint8_t want = orig[i];
            if (i >= 128u * 320u && i < 160u * 320u) {
                want = orig[i + 32u * 320u];   /* rows 160..191 copied, then the passes in order */
                if (main_c == 15u && want == 15u) {
                    want = 11u;
                }
                if (main_c == 7u && want == 7u) {
                    want = 3u;
                }
                if (want == 10u) {
                    want = (uint8_t)main_c;
                }
                if (want == 2u) {
                    want = (uint8_t)second;
                }
            }
            bad += page[i] != want;
        }
        CHECK(bad == 0, "recolouring with main %u second %u: %d pixels differ", main_c, second, bad);
    }
    printf("unit recolouring: 4 colour pairs on a synthetic page, rows 160..191 unchanged\n");
}

static void test_shapes_malformed(void)
{
    const PdosPic *src[PDOS_SRC_COUNT];
    PdosPic narrow;
    PdosCut cuts[64];
    PdosShapeStore st;
    uint16_t mc[8], sc[8];
    uint32_t n, bad, i;
    const PdosCut *t = pdos_shapes_table(&n);
    long live0;
    int r;
    src[PDOS_SRC_SP299] = pdos_pic(PDOS_F_SP299_PIC);
    src[PDOS_SRC_TER257] = pdos_pic(PDOS_F_TER257_PIC);
    src[PDOS_SRC_SP257] = pdos_pic(PDOS_F_SP257_PIC);
    src[PDOS_SRC_SPRITES] = pdos_pic(PDOS_F_SPRITES_PIC);
    src[PDOS_SRC_TORCH] = pdos_pic(PDOS_F_TORCH_PIC);
    for (i = 0u; i < 8u; i++) {
        mc[i] = pdos_table_u16(PDOS_T_CIV_MAIN_COLOUR, i);
        sc[i] = pdos_table_u16(PDOS_T_CIV_SECOND_COLOUR, i);
    }
    CHECK(n <= 64u, "the cut table: %u rows", (unsigned)n);
    live0 = hh_live_allocs;
    r = pdos_shapes_build(&st, t, n, src, mc, sc, &bad);
    CHECK(r == PDOS_D_OK && st.pixel_bytes == 114709u && st.filled == 586u,
          "the DOS table on the store's pictures");
    if (r == PDOS_D_OK) {
        pdos_shapes_free(&st);
    }
    memcpy(cuts, t, n * sizeof cuts[0]);
    for (i = 0u; i < n && cuts[i].family != PDOS_SH_REPORT; i++) {
    }
    cuts[i].w = 120;                           /* REPORT 2 reaches x 364 */
    r = pdos_shapes_build(&st, cuts, n, src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE && bad == i, "a rectangle past x 320 refused (row %u): %d", (unsigned)bad, r);
    memcpy(cuts, t, n * sizeof cuts[0]);
    for (i = 0u; i < n && cuts[i].family != PDOS_SH_GRASS; i++) {
    }
    cuts[i].y0 = 195;                          /* GRASS reaches y 202 */
    r = pdos_shapes_build(&st, cuts, n, src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE, "a rectangle past y 200 refused: %d", r);
    memcpy(cuts, t, n * sizeof cuts[0]);
    cuts[0].first = 1u;                        /* TORCH 1: outside its family */
    r = pdos_shapes_build(&st, cuts, n, src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE && bad == 0u, "an index outside its family refused: %d", r);
    memcpy(cuts, t, n * sizeof cuts[0]);
    memcpy(cuts + n, t + 1, sizeof cuts[0]);   /* REPORT again: entries filled twice */
    r = pdos_shapes_build(&st, cuts, n + 1u, src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE && bad == n, "an entry filled twice refused: %d", r);
    narrow = *src[PDOS_SRC_SP257];
    narrow.w = 319u;
    src[PDOS_SRC_SP257] = &narrow;
    r = pdos_shapes_build(&st, t, n, src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE, "a source picture of another size refused: %d", r);
    src[PDOS_SRC_SP257] = pdos_pic(PDOS_F_SP257_PIC);
    narrow = *src[PDOS_SRC_SPRITES];
    narrow.h = 199u;
    src[PDOS_SRC_SPRITES] = &narrow;
    t = pdos_shapes_table_ega(&n);
    r = pdos_shapes_open_ega(src, mc, sc, &bad);
    CHECK(r == PDOS_D_SHAPE && t[bad].source == PDOS_SRC_SPRITES && pdos_shapes_store_ega() == NULL,
          "EGA: SPRITES.PIC of another size refused (row %u): %d", (unsigned)bad, r);
    src[PDOS_SRC_SPRITES] = pdos_pic(PDOS_F_SPRITES_PIC);
    r = pdos_shapes_open_ega(src, mc, sc, &bad);
    CHECK(r == PDOS_D_OK && pdos_shapes_store_ega() != NULL, "EGA: the set cut again: %d", r);
    CHECK(hh_live_allocs == live0, "refused cuts allocate nothing: %ld", hh_live_allocs - live0);
    printf("shape cut: malformed tables and sources refused\n");
}

/* ---- accessors ------------------------------------------------------------------------------------ */
static void test_accessors(void)
{
    uint32_t len, f0 = pdos_diag_count(PDOS_DIAG_FILE);
    uint8_t rgb[768];
    const PdosPic *p;
    CHECK(pdos_file_id("sp257.pic") == PDOS_F_SP257_PIC && pdos_file_id("FONTS.CV") == PDOS_F_FONTS_CV,
          "file ids ignore case");
    CHECK(pdos_file_id("TER257.PAL") == -1 && pdos_file_id("EGRAPHIC.EXE") == -1, "unknown names: -1");
    CHECK(pdos_pic(-1) == NULL && pdos_pic(PDOS_F_COUNT) == NULL && pdos_pic(PDOS_F_FONTS_CV) == NULL,
          "pdos_pic of a non-picture: NULL");
    CHECK(pdos_diag_count(PDOS_DIAG_FILE) > f0, "file diagnostics counted");
    p = pdos_pic(PDOS_F_SP256_PAL);
    CHECK(p != NULL && p->w == 0u && p->px == NULL && p->has_m0, "SP256.PAL is a palette");
    if (p != NULL) {
        memset(rgb, 0, sizeof rgb);
        pdos_pal_dac(p, rgb);
        CHECK(memcmp(rgb + 3u * p->m0_first, p->m0, 3u * (p->m0_last - p->m0_first + 1u)) == 0,
              "pdos_pal_dac");
    }
    p = pdos_pic(PDOS_F_TORCH_PIC);
    CHECK(p != NULL && p->w == 13u && p->h == 14u && p->x1 == 1u, "TORCH.PIC 13 x 14 X1");
    CHECK(pdos_text_count(PDOS_F_CREDITS_TXT) == 24u && pdos_text_count(PDOS_F_STORY_TXT) == 52u,
          "CREDITS 24 records, STORY 52");
    CHECK(pdos_text_line(PDOS_F_CREDITS_TXT, 24u, &len) == NULL && len == 0u, "a record past the end");
    CHECK(pdos_text_count(PDOS_F_KING_TXT) == 0u, "a section file has no line records");
    CHECK(pdos_font_count() == 9 && pdos_font(0) == NULL && pdos_font(10) == NULL, "nine fonts");
    CHECK(pdos_font_row(1, 0, 0) == 0u, "a code below the font");
    CHECK(pdos_font_line_height(0) == 0u && pdos_font_advance(10, 'A') == 0, "invalid fonts: 0");
    CHECK(pdos_file(PDOS_F_SP257_PIC, &len) == NULL && pdos_file(PDOS_F_FONTS_CV, &len) != NULL &&
              len == pdos_pins[PDOS_F_FONTS_CV].size,
          "raw bytes kept for fonts, freed for pictures");
}

/* E.12: the memory the open store keeps (informational) */
static void print_memory(void)
{
    const PdosShapeStore *st = pdos_shapes_store();
    uint64_t px = 0u, raw = 0u, text = 0u;
    uint32_t len;
    int id;
    for (id = 0; id < PDOS_F_COUNT; id++) {
        const PdosPin *p = &pdos_pins[id];
        if (p->kind == PDOS_K_PIC || p->kind == PDOS_K_PAL) {
            const PdosPic *pc = p->use == PDOS_USE_REQ ? pdos_pic(id) : NULL;
            px += pc != NULL ? (uint64_t)pc->w * pc->h : 0u;
        } else if (pdos_file(id, &len) != NULL) {
            raw += len;
        }
        if (p->kind == PDOS_K_SECTIONS) {
            const PdosSections *s = pdos_text_sections(id);
            uint32_t i;
            for (i = 0u; s != NULL && i < s->count; i++) {
                text += s->sec[i].records >= 0 ? s->sec[i].text_len : 0u;
            }
        }
    }
    printf("memory kept: decoded pixels %llu, raw files %llu, joined section texts %llu, shapes %u, "
           "root %u bytes\n",
           (unsigned long long)px, (unsigned long long)raw, (unsigned long long)text,
           st != NULL ? (unsigned)st->pixel_bytes : 0u,
           pdos_assets_image() != NULL ? (unsigned)pdos_assets_image()->root.size : 0u);
}

static void test_closed(void)
{
    uint32_t len, c0 = pdos_diag_count(PDOS_DIAG_CLOSED);
    CHECK(pdos_pic(PDOS_F_SP257_PIC) == NULL && pdos_shape(PDOS_SH_ICON, 2) == NULL &&
              pdos_table(0, &len) == NULL && pdos_font(1) == NULL && pdos_font_count() == 0 &&
              pdos_text_count(PDOS_F_STORY_TXT) == 0u && pdos_assets_image() == NULL &&
              pdos_text_section(PDOS_F_KING_TXT, "*A", NULL, NULL) == -1,
          "a closed store answers with defined values");
    CHECK(pdos_diag_count(PDOS_DIAG_CLOSED) >= c0 + 6u, "closed-store diagnostics counted");
}

int main(int argc, char **argv)
{
    Lines golden, have;
    char path[1100];
    FileState after[256];
    int nafter, i;
    long live0;
    double t0 = now_ms();
    if (argc < 3) {
        printf("usage: test_dos <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(g_dos, sizeof g_dos, "%s\\..\\dosdata", argv[1]);
    snprintf(g_tests, sizeof g_tests, "%s\\..\\..\\tests\\", argv[1]);
    snprintf(g_out, sizeof g_out, "%s", argv[2]);
    {
        char full[1024];
        if (_fullpath(full, g_dos, sizeof full) != NULL) {
            snprintf(g_dos, sizeof g_dos, "%s", full);
        }
    }
    memset(&golden, 0, sizeof golden);
    memset(&have, 0, sizeof have);
    g_nbefore = dos_state(g_before, 256);
    CHECK(g_nbefore >= 176, "build/dosdata holds %d files", g_nbefore);
    if (read_dos_files() != 0) {
        printf("FAIL test_dos: the DOS copy %s is incomplete\n", g_dos);
        return 1;
    }
    pdos_compose_reset();          /* the composer's machines live for the process; test_shapes_ega selects their
                                      driver, so they are made before the count */
    live0 = hh_live_allocs;
    test_pins();
    snprintf(path, sizeof path, "%sdos-decoded.txt", g_tests);
    CHECK(read_lines_file(path, &golden) == 0 && golden.n > 1000, "cannot read %s", path);
    test_closed();
    test_folder(&golden, &have);
    test_zip_source(&have);
    test_injection(&have);
    CHECK(hh_set_dos_source(g_dos) == 0, "source");
    CHECK(pdos_assets_open() == PDOS_OK, "the store for the detailed tests");
    print_memory();
    test_exepack();
    test_sections();
    test_registry();
    test_accessors();
    test_shapes_structure();
    test_shapes_ega();
    test_shapes_malformed();
    test_truncations();
    test_field_edits();
    pdos_assets_close();
    (void)hh_set_dos_source(NULL);
    test_closed();
    test_bit_flips();
    test_synthetic_pictures();
    test_synthetic_exepack();
    test_synthetic_fonts();
    test_synthetic_texts();
    test_recolour();
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    nafter = dos_state(after, 256);
    CHECK(nafter == g_nbefore, "build/dosdata: %d files before, %d after", g_nbefore, nafter);
    for (i = 0; i < nafter && i < g_nbefore; i++) {
        CHECK(strcmp(after[i].name, g_before[i].name) == 0 && after[i].size == g_before[i].size &&
                  after[i].mtime == g_before[i].mtime && strcmp(after[i].hex, g_before[i].hex) == 0,
              "build/dosdata/%s changed", after[i].name);
    }
    printf("nothing written: %d DOS files with equal size, SHA-256 and modification time\n", nafter);
    for (i = 0; i < PDOS_F_COUNT; i++) {
        free(g_raw[i]);
    }
    lines_free(&golden);
    lines_free(&have);
    printf("decodes on changed copies: %u; total %.1f s\n", (unsigned)g_decodes,
           (now_ms() - t0) / 1000.0);
    printf("%s test_dos: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}
