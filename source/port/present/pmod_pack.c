/*
 * pmod_pack.c - MODERN-03a: the Modern pack (docs/modern-pack-format.md, D6): a folder holding manifest.json or a
 * ZIP of any size (res/zipf.h), the manifest's every section, the referenced files, and the decoded images' cache.
 * Portable C (stdio).
 *
 * The rules of the format, as implemented:
 *  - only a missing manifest.json, or one that is not valid JSON (or whose root is not an object), refuses the pack;
 *  - every entry is checked on its own: an entry without its required fields, with a file name that is not a safe
 *    relative path, or (at first use) a file that cannot be read or decoded is skipped with one note in the log
 *    (pmod_pack_notes), and its pixels show the original;
 *  - no cap on entries, image sizes, scales, frames or files: the images are decoded at first use (png.h
 *    png_decode_rgba) into a cache of a byte budget (default 1 GB; the host passes a quarter of the physical memory,
 *    present_modern_set_cache_budget) that evicts the least recently used image and never refuses one: an image
 *    larger than the budget is kept alone until the next is needed;
 *  - unknown fields are ignored.
 * In a ZIP the manifest is found at the root, else in the shallowest folder that holds one (a pack zipped with its
 * folder); file names are relative to the manifest's folder.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "json.h"
#include "pmod.h"
#include "pmod_int.h"
#include "pmod_pack.h"
#include "png.h"
#include "ptrace.h"
#include "zipf.h"

#define PATH_MAX_ 1024
/* MODERN-03c (no caps): a folder's file of any size, through 64-bit seeks */
#if defined(_WIN32)
#define PK_SEEK_END(f) _fseeki64((f), 0, SEEK_END)
#define PK_TELL(f) ((int64_t)_ftelli64(f))
#else
#define PK_SEEK_END(f) fseeko((f), 0, SEEK_END)
#define PK_TELL(f) ((int64_t)ftello(f))
#endif

typedef struct File {
    char *name;                 /* normalised, relative to the pack's root */
    PngImage img;               /* px NULL: not decoded */
    size_t bytes;
    int32_t prev, next;         /* the LRU list (decoded images), -1 none */
    uint8_t bad;                /* unreadable: noted once, never tried again */
    uint8_t dec;                /* MODERN-26: a band's thread decodes it outside the lock (pmod_img_get) */
    /* MODERN-06 (pmod_img_level): a reduced level is a file entry of its own, outside the name hash, made from its
     * parent (the level above); a file's reductions are lv[level] - 1 (0: not made yet) */
    int32_t parent;             /* the level above, -1 for a file of the pack */
    int32_t lv[PMOD_LEVELS];
    int32_t pw;                 /* MODERN-18: its prewarm job + 1 while the worker's result is not settled, 0 none */
} File;

static struct {
    int loaded;
    int zip;
    char root[PATH_MAX_];       /* the folder, or the ZIP's path */
    char prefix[PATH_MAX_];     /* in a ZIP: the manifest's folder ("" or "dir/") */
    ZipfArchive za;
    File *f;
    int32_t nf, capf;
    int32_t *fh;                /* name hash: file index + 1 */
    int32_t fhcap;
    int32_t lru_head, lru_tail; /* head: most recently used */
    uint64_t cached;
    PmodPack p;
} g;

static uint64_t g_budget = 1024u * 1024u * 1024u;

/* ---- the notes ---------------------------------------------------------------------------------------------------- */
static char *g_notes;
static size_t g_nnotes_len, g_nnotes_cap;
static uint32_t g_nnotes;

static void note(const char *a, const char *b, const char *c)
{
    char line[600];
    size_t k;
    snprintf(line, sizeof line, "%s%s%s", a != NULL ? a : "", b != NULL ? b : "", c != NULL ? c : "");
    k = strlen(line) + 1u;
    if (g_nnotes_len + k > g_nnotes_cap) {
        size_t cap = g_nnotes_cap != 0u ? 2u * g_nnotes_cap : 4096u;
        char *m;
        while (cap < g_nnotes_len + k) {
            cap *= 2u;
        }
        m = (char *)host_alloc(cap);
        if (g_notes != NULL) {
            memcpy(m, g_notes, g_nnotes_len);
            host_free(g_notes);
        }
        g_notes = m;
        g_nnotes_cap = cap;
    }
    memcpy(g_notes + g_nnotes_len, line, k);
    g_nnotes_len += k;
    g_nnotes++;
}

uint32_t pmod_pack_notes(const char **text)
{
    *text = g_notes != NULL ? g_notes : "";
    return g_nnotes;
}

/* ---- names -------------------------------------------------------------------------------------------------------- */
/* a manifest file name normalised into out ('/' separators): 0, or -1 when it is not a safe relative path */
static int norm(const char *s, char *out, size_t n)
{
    size_t k = 0u;
    size_t comp = 0u;
    if (s == NULL || *s == '\0' || *s == '/' || *s == '\\') {
        return -1;
    }
    for (;; s++) {
        char c = *s == '\\' ? '/' : *s;
        if (c == '/' || c == '\0') {
            size_t len = k - comp;
            if (len == 0u || (len == 1u && out[comp] == '.') || (len == 2u && out[comp] == '.' && out[comp + 1u] == '.')) {
                return -1;
            }
            if (c == '\0') {
                out[k] = '\0';
                return 0;
            }
            comp = k + 1u;
        } else if (c == ':' || (unsigned char)c < 0x20u) {
            return -1;
        }
        if (k + 1u >= n) {
            return -1;
        }
        out[k++] = c;
    }
}

static uint32_t hash_ci(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s != '\0'; s++) {
        unsigned c = (unsigned char)*s;
        h = (h ^ (c >= 'A' && c <= 'Z' ? c + 32u : c)) * 16777619u;
    }
    return h;
}

static int eq_ci(const char *a, const char *b)
{
    for (;; a++, b++) {
        unsigned x = (unsigned char)*a;
        unsigned y = (unsigned char)*b;
        x = x >= 'A' && x <= 'Z' ? x + 32u : x;
        y = y >= 'A' && y <= 'Z' ? y + 32u : y;
        if (x != y) {
            return 0;
        }
        if (x == 0u) {
            return 1;
        }
    }
}

/* the file index of a normalised name, added when new */
static int32_t file_add(const char *name)
{
    int32_t i;
    uint32_t h;
    if (2 * (g.nf + 1) > g.fhcap) {
        int32_t cap = g.fhcap != 0 ? 2 * g.fhcap : 256;
        int32_t k;
        host_free(g.fh);
        g.fh = (int32_t *)host_alloc((size_t)cap * sizeof(int32_t));
        g.fhcap = cap;
        for (k = 0; k < g.nf; k++) {
            for (h = hash_ci(g.f[k].name) & (uint32_t)(cap - 1); g.fh[h] != 0; h = (h + 1u) & (uint32_t)(cap - 1)) {
            }
            g.fh[h] = k + 1;
        }
    }
    for (h = hash_ci(name) & (uint32_t)(g.fhcap - 1); g.fh[h] != 0; h = (h + 1u) & (uint32_t)(g.fhcap - 1)) {
        if (eq_ci(g.f[g.fh[h] - 1].name, name)) {
            return g.fh[h] - 1;
        }
    }
    if (g.nf == g.capf) {
        int32_t cap = g.capf != 0 ? 2 * g.capf : 64;
        File *m = (File *)host_alloc((size_t)cap * sizeof(File));
        if (g.f != NULL) {
            memcpy(m, g.f, (size_t)g.nf * sizeof(File));
            host_free(g.f);
        }
        g.f = m;
        g.capf = cap;
    }
    i = g.nf++;
    memset(&g.f[i], 0, sizeof g.f[i]);
    g.f[i].name = (char *)host_alloc(strlen(name) + 1u);
    memcpy(g.f[i].name, name, strlen(name) + 1u);
    g.f[i].prev = g.f[i].next = -1;
    g.f[i].parent = -1;
    g.fh[h] = i + 1;
    return i;
}

/* MODERN-06: a reduced level's entry (not in the name hash, never named by the manifest) */
static int32_t level_add(int32_t parent)
{
    int32_t i;
    char lv[48];
    if (g.nf == g.capf) {
        int32_t cap = g.capf != 0 ? 2 * g.capf : 64;
        File *m = (File *)host_alloc((size_t)cap * sizeof(File));
        if (g.f != NULL) {
            memcpy(m, g.f, (size_t)g.nf * sizeof(File));
            host_free(g.f);
        }
        g.f = m;
        g.capf = cap;
    }
    i = g.nf++;
    memset(&g.f[i], 0, sizeof g.f[i]);
    snprintf(lv, sizeof lv, " (reduced)");
    g.f[i].name = (char *)host_alloc(strlen(g.f[parent].name) + strlen(lv) + 1u);
    memcpy(g.f[i].name, g.f[parent].name, strlen(g.f[parent].name));
    memcpy(g.f[i].name + strlen(g.f[parent].name), lv, strlen(lv) + 1u);
    g.f[i].prev = g.f[i].next = -1;
    g.f[i].parent = parent;
    return i;
}

/* ---- reading a file of the pack ------------------------------------------------------------------------------------ */
/* name from the ZIP za (its folder prefix) or, za NULL, from the folder root (MODERN-18: the worker's own reader) */
static int read_from(const ZipfArchive *za, const char *root, const char *prefix, const char *name, uint8_t **out,
                     size_t *len, char *err, size_t en)
{
    char path[2 * PATH_MAX_ + 2];
    FILE *f;
    int64_t n;
    *out = NULL;
    *len = 0u;
    if (za != NULL) {
        int64_t i;
        snprintf(path, sizeof path, "%s%s", prefix, name);
        i = zipf_find(za, path);
        if (i < 0) {
            snprintf(err, en, "not in the ZIP");
            return -1;
        }
        return zipf_read(za, (uint64_t)i, out, len, err, en);
    }
    snprintf(path, sizeof path, "%s/%s", root, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(err, en, "cannot be opened");
        return -1;
    }
    if (PK_SEEK_END(f) != 0 || (n = PK_TELL(f)) < 0 || (uint64_t)n >= (uint64_t)SIZE_MAX || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        snprintf(err, en, "cannot be read");
        return -1;
    }
    *out = (uint8_t *)host_alloc((size_t)n + 1u);
    if (fread(*out, 1u, (size_t)n, f) != (size_t)n) {
        fclose(f);
        host_free(*out);
        *out = NULL;
        snprintf(err, en, "cannot be read");
        return -1;
    }
    fclose(f);
    *len = (size_t)n;
    return 0;
}

static int read_file(const char *name, uint8_t **out, size_t *len, char *err, size_t en)
{
    return read_from(g.zip ? &g.za : NULL, g.root, g.prefix, name, out, len, err, en);
}

/* ---- the cache ------------------------------------------------------------------------------------------------------ */
static void lru_unlink(int32_t i)
{
    File *e = &g.f[i];
    if (e->prev >= 0) {
        g.f[e->prev].next = e->next;
    } else if (g.lru_head == i) {
        g.lru_head = e->next;
    }
    if (e->next >= 0) {
        g.f[e->next].prev = e->prev;
    } else if (g.lru_tail == i) {
        g.lru_tail = e->prev;
    }
    e->prev = e->next = -1;
}

static void lru_front(int32_t i)
{
    File *e = &g.f[i];
    e->prev = -1;
    e->next = g.lru_head;
    if (g.lru_head >= 0) {
        g.f[g.lru_head].prev = i;
    }
    g.lru_head = i;
    if (g.lru_tail < 0) {
        g.lru_tail = i;
    }
}

/* MODERN-15: changes whenever an image's pixels are freed (an address may then hold another image) */
static uint32_t g_img_gen;

uint32_t pmod_img_gen(void)
{
    return g_img_gen;
}

static void evict(int32_t keep)
{
    if (pmod_par) {
        return;                                     /* MODERN-24: the bands' pixels stay until they end (par_end) */
    }
    while (g.cached > g_budget && g.lru_tail >= 0 && g.lru_tail != keep) {
        int32_t t = g.lru_tail;
        lru_unlink(t);
        g_img_gen++;                                /* MODERN-15 */
        png_free(&g.f[t].img);
        g.cached -= g.f[t].bytes;
        g.f[t].bytes = 0u;
    }
}

static int file_bytes(int32_t fi, uint8_t **data, size_t *len)
{
    char err[200];
    *data = NULL;
    *len = 0u;
    if (!g.loaded || fi < 0 || fi >= g.nf || g.f[fi].bad) {
        return -1;
    }
    err[0] = '\0';
    if (read_file(g.f[fi].name, data, len, err, sizeof err) != 0) {
        g.f[fi].bad = 1u;
        note("file ", g.f[fi].name, "");
        note("  skipped: ", err, "");
        return -1;
    }
    return 0;
}

void pmod_pack_note(const char *line)
{
    note(line, "", "");
}

/* MODERN-06: the level below up (half its size, rounded up): each pixel the premultiplied average of its 2 x 2 */
static void reduce_half(const uint32_t *upx, int32_t uw, int32_t uh, PngImage *out)
{
    int32_t x;
    int32_t y;
    int32_t w2 = (uw + 1) / 2;
    int32_t h2 = (uh + 1) / 2;
    out->w = w2;
    out->h = h2;
    out->px = (uint32_t *)host_alloc((size_t)w2 * (size_t)h2 * sizeof(uint32_t));
    for (y = 0; y < h2; y++) {
        const uint32_t *r0 = upx + (size_t)(2 * y) * (size_t)uw;
        const uint32_t *r1 = 2 * y + 1 < uh ? r0 + uw : r0;
        uint32_t *d = out->px + (size_t)y * (size_t)w2;
        for (x = 0; x < w2; x++) {
            int32_t x1 = 2 * x + 1 < uw ? 2 * x + 1 : 2 * x;
            uint32_t q[4];
            uint32_t a = 0u;
            uint32_t r = 0u;
            uint32_t gg = 0u;
            uint32_t b = 0u;
            int k;
            q[0] = r0[2 * x];
            q[1] = r0[x1];
            q[2] = r1[2 * x];
            q[3] = r1[x1];
            for (k = 0; k < 4; k++) {       /* premultiplied: a transparent pixel's colour does not bleed */
                uint32_t qa = q[k] >> 24;
                a += qa;
                r += ((q[k] >> 16) & 255u) * qa;
                gg += ((q[k] >> 8) & 255u) * qa;
                b += (q[k] & 255u) * qa;
            }
            d[x] = a == 0u ? 0u
                           : (((a + 2u) / 4u) << 24) | (((r + a / 2u) / a) << 16) | (((gg + a / 2u) / a) << 8) |
                                 ((b + a / 2u) / a);
        }
    }
}

static void pw_settle(int32_t fi);
static int pw_busy(int32_t fi);

/* MODERN-24: an image's pixels into its entry, the pointer last (a band on another thread reads a resident image
 * without the lock: pmod_img_get) */
static void img_publish(File *e, const PngImage *im)
{
    e->img.w = im->w;
    e->img.h = im->h;
    *(uint32_t *volatile *)&e->img.px = im->px;
}

static int img_get(int32_t fi, PmodImg *out)
{
    File *e;
    memset(out, 0, sizeof *out);
    if (!g.loaded || fi < 0 || fi >= g.nf) {
        return -1;
    }
    e = &g.f[fi];
    if (e->bad) {
        return -1;
    }
    if (e->img.px == NULL) {
        int32_t root = fi;                  /* MODERN-18: the worker's result first, when it has the file */
        while (g.f[root].parent >= 0) {
            root = g.f[root].parent;
        }
        if (g.f[root].pw != 0) {
            pw_settle(root);
            e = &g.f[fi];
        }
    }
    if (e->img.px == NULL && e->parent >= 0) {
        /* MODERN-06: a reduced level, made from the level above (decoded again when evicted) */
        PmodImg up;
        PngImage red;
        if (img_get(e->parent, &up) != 0) {
            return -1;
        }
        e = &g.f[fi];
        reduce_half(up.px, up.w, up.h, &red);
        img_publish(e, &red);                   /* MODERN-24 */
        e->bytes = (size_t)e->img.w * (size_t)e->img.h * 4u;
        g.cached += e->bytes;
        lru_front(fi);
        evict(fi);
    } else if (e->img.px == NULL) {
        uint8_t *data = NULL;
        size_t len = 0u;
        char err[200];
        PngImage dec;
        uint64_t d0 = ptrace_on ? host_now_us() : 0u;
        memset(&dec, 0, sizeof dec);
        err[0] = '\0';
        if (read_file(e->name, &data, &len, err, sizeof err) != 0 ||
            png_decode_rgba(data, len, &dec, err, sizeof err) != 0) {
            e->bad = 1u;
            note("file ", e->name, "");
            note("  skipped: ", err, "");
            host_free(data);
            return -1;
        }
        host_free(data);
        img_publish(e, &dec);                   /* MODERN-24 */
        e->bytes = (size_t)e->img.w * (size_t)e->img.h * 4u;
        g.cached += e->bytes;
        lru_front(fi);
        evict(fi);
        if (ptrace_on) {
            /* MODERN-26: a decode at first use (the present trace: the file, its size, its ms, on the pool's bands) */
            ptrace_note("decode", fi, e->img.w * 10000 + e->img.h, (int32_t)((host_now_us() - d0) / 1000u), pmod_par);
        }
    } else if (g.lru_head != fi) {
        lru_unlink(fi);
        lru_front(fi);
    }
    out->w = e->img.w;
    out->h = e->img.h;
    out->px = e->img.px;
    return 0;
}

static int img_level(int32_t fi, int level, PmodImg *out)
{
    int32_t cur = fi;
    int l;
    if (level <= 0) {
        return img_get(fi, out);
    }
    memset(out, 0, sizeof *out);
    if (!g.loaded || fi < 0 || fi >= g.nf || g.f[fi].parent >= 0 || g.f[fi].bad) {
        return -1;
    }
    if (level >= PMOD_LEVELS) {
        level = PMOD_LEVELS - 1;
    }
    for (l = 1; l <= level; l++) {
        if (g.f[fi].lv[l] == 0) {
            int32_t n = level_add(cur);
            ((volatile int32_t *)g.f[fi].lv)[l] = n + 1;   /* MODERN-24: after its entry */
        }
        cur = g.f[fi].lv[l] - 1;
    }
    return img_get(cur, out);
}

/* MODERN-24: while the bands run (pmod_par) a resident image is given as it is, without the lock and without noting
 * its use (nothing is evicted until they end: pmod_pack_par_end); anything else under the lock.  The file table does
 * not move meanwhile (pmod_pack_par_begin made room for every level). */
static int img_resident_par(int32_t fi, PmodImg *out)
{
    const File *e;
    const uint32_t *px;
    if (!g.loaded || fi < 0 || fi >= g.nf) {
        return 0;
    }
    e = &g.f[fi];
    px = *(const uint32_t *const volatile *)&e->img.px;
    if (px == NULL || e->bad) {
        return 0;
    }
    out->w = e->img.w;
    out->h = e->img.h;
    out->px = px;
    return 1;
}

/* MODERN-26 (the first compose after a load, 0.95 s: the bands' first uses of the pack's images decoded one at a time
 * under the lock): under the lock a band's thread takes a file of the pack nobody decodes yet (not resident, no
 * prewarm job left), reads its bytes (the pack's reader is one) and decodes them without the lock, while the other
 * bands go on and decode theirs; a band that needs a file another decodes waits for it.  Then img_get as before (the
 * file resident).  The pixels are png_decode_rgba's either way.  Under the lock on return */
static void img_decode_par(int32_t fi)
{
    for (;;) {
        File *e;
        uint8_t *data = NULL;
        size_t len = 0u;
        char err[200];
        PngImage dec;
        uint64_t d0;
        int ok;
        if (!g.loaded || fi < 0 || fi >= g.nf) {
            return;
        }
        e = &g.f[fi];
        if (e->img.px != NULL || e->bad || e->parent >= 0) {
            return;
        }
        if (e->pw != 0) {
            if (pw_busy(fi)) {
                host_par_unlock(PM_LK_PACK);    /* the worker decodes it: its result, the other bands' decodes */
                host_worker_urge(1);            /* MODERN-27 (item 5): at normal priority while waited for */
                host_worker_nap();              /* going on meanwhile (pw_settle would wait under the lock) */
                host_par_lock(PM_LK_PACK);
                continue;
            }
            pw_settle(fi);                      /* the worker's result first, as img_get */
            continue;
        }
        if (e->dec) {
            host_par_unlock(PM_LK_PACK);        /* another thread decodes it: its result */
            host_worker_nap();
            host_par_lock(PM_LK_PACK);
            continue;
        }
        err[0] = '\0';
        d0 = ptrace_on ? host_now_us() : 0u;
        if (read_file(e->name, &data, &len, err, sizeof err) != 0) {
            return;                             /* img_get notes it */
        }
        e->dec = 1u;
        host_par_unlock(PM_LK_PACK);
        memset(&dec, 0, sizeof dec);
        ok = png_decode_rgba(data, len, &dec, err, sizeof err) == 0;
        host_free(data);
        host_par_lock(PM_LK_PACK);
        e = &g.f[fi];
        e->dec = 0u;
        if (!ok) {
            e->bad = 1u;
            note("file ", e->name, "");
            note("  skipped: ", err, "");
            return;
        }
        img_publish(e, &dec);
        e->bytes = (size_t)e->img.w * (size_t)e->img.h * 4u;
        g.cached += e->bytes;
        lru_front(fi);
        if (ptrace_on) {
            ptrace_note("decode", fi, e->img.w * 10000 + e->img.h, (int32_t)((host_now_us() - d0) / 1000u), 2);
        }
        return;
    }
}

int pmod_img_get(int32_t fi, PmodImg *out)
{
    int r;
    if (!pmod_par) {
        return img_get(fi, out);
    }
    if (img_resident_par(fi, out)) {
        return 0;
    }
    host_par_lock(PM_LK_PACK);
    img_decode_par(fi);                         /* MODERN-26 */
    r = img_get(fi, out);
    host_par_unlock(PM_LK_PACK);
    return r;
}

int pmod_img_level(int32_t fi, int level, PmodImg *out)
{
    int r;
    if (!pmod_par) {
        return img_level(fi, level, out);
    }
    if (level <= 0) {
        return pmod_img_get(fi, out);
    }
    if (g.loaded && fi >= 0 && fi < g.nf && g.f[fi].parent < 0) {
        int32_t c = ((const volatile int32_t *)g.f[fi].lv)[level >= PMOD_LEVELS ? PMOD_LEVELS - 1 : level];
        if (c != 0 && img_resident_par(c - 1, out)) {
            return 0;
        }
    }
    host_par_lock(PM_LK_PACK);
    r = img_level(fi, level, out);
    host_par_unlock(PM_LK_PACK);
    return r;
}

/* MODERN-24: before a compose's bands run on several threads: room in the file table for every reduced level of every
 * file (it never moves while they read it); after them: the cache's budget again (evict) */
void pmod_pack_par_begin(void)
{
    int32_t roots = 0;
    int32_t i;
    int64_t need;
    if (!g.loaded) {
        return;
    }
    for (i = 0; i < g.nf; i++) {
        roots += g.f[i].parent < 0;
    }
    need = (int64_t)g.nf + (int64_t)roots * PMOD_LEVELS;
    if ((int64_t)g.capf < need) {
        File *m = (File *)host_alloc((size_t)need * sizeof(File));
        if (g.f != NULL) {
            memcpy(m, g.f, (size_t)g.nf * sizeof(File));
            host_free(g.f);
        }
        g.f = m;
        g.capf = (int32_t)need;
    }
}

void pmod_pack_par_end(void)
{
    if (g.loaded && !pmod_par) {
        evict(-1);
    }
}

/* MODERN-26: the pack's reader is one: while bands run (a glyph's font on a band's thread, the skin's on the core's
 * while a compose's bands run on the pool) under the lock the bands' decodes read with */
int pmod_file_bytes(int32_t fi, uint8_t **data, size_t *len)
{
    int r;
    if (!pmod_par) {
        return file_bytes(fi, data, len);
    }
    host_par_lock(PM_LK_PACK);
    r = file_bytes(fi, data, len);
    host_par_unlock(PM_LK_PACK);
    return r;
}

/* MODERN-44 (audit F9, pmod_pack.h): the startup art decodes its pictures on the pool itself (pmst_assets.c): their
 * bytes without a note, the failure noted later in its old order (pmod_file_fail) */
static int file_read(int32_t fi, uint8_t **data, size_t *len, char *err, size_t en)
{
    *data = NULL;
    *len = 0u;
    if (en > 0u) {
        err[0] = '\0';
    }
    if (!g.loaded || fi < 0 || fi >= g.nf || g.f[fi].bad) {
        (void)snprintf(err, en, "%s", "not readable");
        return -1;
    }
    return read_file(g.f[fi].name, data, len, err, en) != 0 ? -1 : 0;
}

int pmod_file_read(int32_t fi, uint8_t **data, size_t *len, char *err, size_t en)
{
    int r;
    if (!pmod_par) {
        return file_read(fi, data, len, err, en);
    }
    host_par_lock(PM_LK_PACK);
    r = file_read(fi, data, len, err, en);
    host_par_unlock(PM_LK_PACK);
    return r;
}

void pmod_file_fail(int32_t fi, const char *err)
{
    int par = pmod_par;
    if (par) {
        host_par_lock(PM_LK_PACK);
    }
    if (g.loaded && fi >= 0 && fi < g.nf && !g.f[fi].bad) {    /* as pmod_img_get: a bad file is noted once */
        g.f[fi].bad = 1u;
        note("file ", g.f[fi].name, "");
        note("  skipped: ", err, "");
    }
    if (par) {
        host_par_unlock(PM_LK_PACK);
    }
}

/* ---- MODERN-18: the prewarm (docs/modern-performance.md) -------------------------------------------------------------
 * A pack's images were decoded at first use, on the core's thread: the terrain sheet (2.8 s) at the first map, each
 * water frame (about 0.5 s) as the animation reached it, the startup art as its screen came.  While Modern shows, one
 * worker thread (host.h host_worker_start; none headless, where nothing changes) decodes the pack's images ahead, in
 * the order they are first needed (startup, glyphs, the terrain sheet and its frames with their reduced levels, the
 * overrides, then the assets, materials, chrome and rules), up to half the cache's budget.  The worker reads with
 * its own reader and touches nothing of the cache: the core's thread adopts each result (pointers into the cache, as
 * pmod_img_get would have stored them; the reductions are reduce_half's, the same pixels) at its ticks
 * (pmod_prewarm_poll) or when it needs that file first: then it takes a job still queued for itself, or waits for the
 * one the worker decodes (sooner than decoding it again).
 * The switch (the user's report: more than 30 s from the Windows graphics to Modern): the worker starts as soon as
 * the pack is ready, whatever look shows; before Modern first shows it makes the game's look only (pw_jobs' hold),
 * the rest once Modern shows.  The terrain's composite never waited (pmod_img_pending): a square whose images were not
 * yet decoded kept its classic picture, its job went first, and their arrival redrew the view.  MODERN-25 (MR-01, the
 * classic picture never shows under Modern): it waits for the sheet; an animated frame not yet decoded is the sheet's
 * own cell until it comes (pmod_img_pending_quiet: its job first, the animation's next step draws it).
 * MODERN-44 (audit F9): the startup screens' own pictures and atlases (startup/) are no jobs (pmst_assets.c decodes
 * them on the pool), and the terrain sheet comes first, before the glyph atlases and the frames. */
enum { PW_QUEUED = 0, PW_BUSY, PW_DONE, PW_FAILED, PW_TAKEN };
typedef struct PwJob {
    int32_t fi;
    int32_t maxlv;                  /* the reduced levels made too: 1 .. maxlv */
    char *name;
    int state;                      /* PW_*, under the worker's lock */
    int wanted;                     /* the core's thread drew without it (pmod_img_pending): its arrival redraws */
    PngImage lv[PMOD_LEVELS];       /* PW_DONE: the file's pixels and its levels */
} PwJob;
static struct {
    PwJob *j;
    int32_t n, cap;
    int32_t next;                   /* the worker's next job (under the lock) */
    int32_t urgent;                 /* under the lock: 1 + the job the core's thread waits for first, 0 none */
    int32_t hold;                   /* the jobs the worker takes before Modern first shows (pw_jobs) */
    int32_t nwanted;                /* the wanted jobs not yet settled */
    int arrived;                    /* the last wanted job settled: pmod_prewarm_take_arrival */
    int32_t scan;                   /* the core's next job to settle */
    int quit;                       /* under the lock */
    int done;                       /* under the lock: the worker returned */
    int tried, running;
    uint64_t limit, used;           /* the worker's bytes, at most limit */
    int zip;
    char root[PATH_MAX_];
    char prefix[PATH_MAX_];
} g_pw;

static int is_png_name(const char *n)
{
    size_t k = strlen(n);
    return k > 4u && eq_ci(n + k - 4u, ".png");
}

static void pw_add(int32_t fi, int32_t maxlv)
{
    PwJob *jb;
    if (fi < 0 || fi >= g.nf || g.f[fi].parent >= 0 || g.f[fi].pw != 0 || g.f[fi].bad || g.f[fi].img.px != NULL ||
        !is_png_name(g.f[fi].name)) {
        return;
    }
    if (g_pw.n == g_pw.cap) {
        int32_t cap = g_pw.cap != 0 ? 2 * g_pw.cap : 64;
        PwJob *m = (PwJob *)host_alloc((size_t)cap * sizeof(PwJob));
        if (g_pw.j != NULL) {
            memcpy(m, g_pw.j, (size_t)g_pw.n * sizeof(PwJob));
            host_free(g_pw.j);
        }
        g_pw.j = m;
        g_pw.cap = cap;
    }
    jb = &g_pw.j[g_pw.n];
    memset(jb, 0, sizeof *jb);
    jb->fi = fi;
    jb->maxlv = maxlv;
    jb->name = (char *)host_alloc(strlen(g.f[fi].name) + 1u);
    memcpy(jb->name, g.f[fi].name, strlen(g.f[fi].name) + 1u);
    jb->state = PW_QUEUED;
    g.f[fi].pw = ++g_pw.n;
}

static void pw_add_entry(const PmodEntry *e, int32_t maxlv)
{
    int32_t k;
    pw_add(e->file, maxlv);
    pw_add(e->tint, 0);
    for (k = 0; k < e->fr.n; k++) {
        pw_add(e->fr.file[k], maxlv);
    }
}

static volatile int g_startup_gone;             /* MODERN-26: pmod_startup_release(1): the startup screens' pictures
                                                   are not wanted (the prewarm leaves them) */

static int is_startup_name(const char *n)
{
    static const char pre[] = "startup/";
    size_t i;
    for (i = 0u; i < sizeof pre - 1u; i++) {
        char c = n[i];
        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != pre[i]) {
            return 0;
        }
    }
    return 1;
}

/* MODERN-44 (audit F9): a picture or atlas of the startup section prewarmed unless it is the startup screens' own
 * (startup/: pmst_assets.c decodes those on the pool and never caches them, 108 MiB less); the game look's (style/,
 * the skin's fonts) as before */
static void pw_add_style(int32_t fi)
{
    if (fi >= 0 && fi < g.nf && !is_startup_name(g.f[fi].name)) {
        pw_add(fi, 0);
    }
}

/* the worker: decodes one job (its result's state) */
static int pw_decode(PwJob *jb, const ZipfArchive *za)
{
    uint8_t *data = NULL;
    size_t len = 0u;
    char err[200];
    uint64_t est;
    int l;
    if (g_startup_gone && is_startup_name(jb->name)) {
        return PW_FAILED;                   /* MODERN-26: the game shows: decoded at first use */
    }
    if (read_from(za, g_pw.root, g_pw.prefix, jb->name, &data, &len, err, sizeof err) != 0) {
        return PW_FAILED;
    }
    if (len < 24u) {
        host_free(data);
        return PW_FAILED;
    }
    /* the IHDR's size, before decoding: the levels add a third */
    est = (((uint64_t)data[16] << 24) | ((uint64_t)data[17] << 16) | ((uint64_t)data[18] << 8) | data[19]) *
          (((uint64_t)data[20] << 24) | ((uint64_t)data[21] << 16) | ((uint64_t)data[22] << 8) | data[23]) * 4u;
    est += jb->maxlv > 0 ? est / 3u : 0u;
    if (g_pw.used + est > g_pw.limit) {
        host_free(data);
        return PW_FAILED;                   /* over the prewarm's share: decoded at first use, as before */
    }
    g_pw.used += est;
    if (png_decode_rgba(data, len, &jb->lv[0], err, sizeof err) != 0) {
        host_free(data);
        return PW_FAILED;
    }
    host_free(data);
    for (l = 1; l <= jb->maxlv && l < PMOD_LEVELS; l++) {
        int quit;
        host_worker_lock();
        quit = g_pw.quit;
        host_worker_unlock();
        if (quit) {
            break;
        }
        reduce_half(jb->lv[l - 1].px, jb->lv[l - 1].w, jb->lv[l - 1].h, &jb->lv[l]);
    }
    return PW_DONE;
}

static void pw_main(void *arg)
{
    ZipfArchive za;
    char err[200];
    int zok = 0;
    (void)arg;
    memset(&za, 0, sizeof za);
    if (g_pw.zip) {
        zok = zipf_open(&za, g_pw.root, err, sizeof err) == 0;
    }
    for (;;) {
        PwJob *jb = NULL;
        int st;
        host_worker_lock();
        while (!g_pw.quit && g_pw.next < g_pw.n && g_pw.j[g_pw.next].state != PW_QUEUED) {
            g_pw.next++;
        }
        if (!g_pw.quit && g_pw.urgent > 0 && g_pw.j[g_pw.urgent - 1].state == PW_QUEUED && (!g_pw.zip || zok)) {
            jb = &g_pw.j[g_pw.urgent - 1];      /* the one the core's thread draws without: first */
            jb->state = PW_BUSY;
        } else if (!g_pw.quit && g_pw.next < g_pw.n && g_pw.next < g_pw.hold && (!g_pw.zip || zok)) {
            jb = &g_pw.j[g_pw.next++];
            jb->state = PW_BUSY;
        }
        g_pw.urgent = 0;
        host_worker_unlock();
        if (jb == NULL) {
            break;
        }
        st = pw_decode(jb, zok ? &za : NULL);
        host_worker_lock();
        jb->state = st;
        host_worker_unlock();
        host_worker_urge(0);                /* MODERN-27 (item 5): below normal again for the next one */
    }
    if (zok) {
        zipf_close(&za);
    }
    host_worker_lock();
    g_pw.done = 1;
    host_worker_unlock();
}

/* the core's thread: a finished job's images into the cache (where pmod_img_get / pmod_img_level put them) */
static void pw_adopt(PwJob *jb)
{
    int32_t fi = jb->fi;
    int32_t cur = fi;
    int l;
    for (l = 0; l < PMOD_LEVELS && jb->lv[l].px != NULL; l++) {
        File *e;
        if (l > 0) {
            if (g.f[fi].lv[l] == 0) {
                int32_t n = level_add(cur);
                ((volatile int32_t *)g.f[fi].lv)[l] = n + 1;   /* MODERN-24: after its entry */
            }
            cur = g.f[fi].lv[l] - 1;
        }
        e = &g.f[cur];
        if (e->img.px == NULL && !e->bad) {
            img_publish(e, &jb->lv[l]);         /* MODERN-24 */
            e->bytes = (size_t)e->img.w * (size_t)e->img.h * 4u;
            g.cached += e->bytes;
            lru_front(cur);
        } else {
            png_free(&jb->lv[l]);
        }
        memset(&jb->lv[l], 0, sizeof jb->lv[l]);
    }
    for (; l < PMOD_LEVELS; l++) {
        png_free(&jb->lv[l]);
    }
    evict(-1);
}

/* the core's thread: file fi's job settled (adopted, or left to pmod_img_get) */
static void pw_settle(int32_t fi)
{
    PwJob *jb = &g_pw.j[g.f[fi].pw - 1];
    int st;
    for (;;) {
        host_worker_lock();
        st = jb->state;
        if (st == PW_QUEUED) {
            jb->state = PW_TAKEN;           /* not begun: the core decodes it now itself */
        }
        host_worker_unlock();
        if (st != PW_BUSY) {
            break;
        }
        host_worker_urge(1);                /* MODERN-27 (item 5): at normal priority while waited for */
        host_worker_nap();                  /* begun: its result comes sooner than another decode */
    }
    g.f[fi].pw = 0;
    if (st == PW_DONE) {
        pw_adopt(jb);
    }
    if (jb->wanted) {
        jb->wanted = 0;
        if (--g_pw.nwanted == 0) {
            g_pw.arrived = 1;               /* what was drawn without them can be drawn with them */
        }
    }
}

/* MODERN-26: whether the worker decodes file fi's job now (img_decode_par waits for it without the pack's lock) */
static int pw_busy(int32_t fi)
{
    int st;
    host_worker_lock();
    st = g_pw.j[g.f[fi].pw - 1].state;
    host_worker_unlock();
    return st == PW_BUSY;
}

static void pw_stop(void)
{
    int32_t i;
    if (g_pw.running) {
        host_worker_lock();
        g_pw.quit = 1;
        host_worker_unlock();
        host_worker_join();
    }
    for (i = 0; i < g_pw.n; i++) {
        int l;
        for (l = 0; l < PMOD_LEVELS; l++) {
            png_free(&g_pw.j[i].lv[l]);
        }
        host_free(g_pw.j[i].name);
        if (g_pw.j[i].fi < g.nf) {
            g.f[g_pw.j[i].fi].pw = 0;
        }
    }
    host_free(g_pw.j);
    memset(&g_pw, 0, sizeof g_pw);
}

/* the jobs, in the order of first need.  shown: Modern shows from the start (its startup screens first).  Else the
 * pack is ready while another look shows (MODERN-18, the switch): the game's look is made ahead of a switch (the
 * fonts, glyphs, terrain, materials, chrome and rules: g_pw.hold), the assets and startup art once Modern shows */
static void pw_jobs(int shown)
{
    const PmodPack *p = &g.p;
    int32_t tl = 0;
    int32_t i;
    int32_t k;
    g_pw.tried = 1;
    if (p->terrain.sheet >= 0) {            /* pmod_comp.c terrain_max_level */
        while (tl + 1 < PMOD_LEVELS && (p->terrain.cell % (2 << tl)) == 0 && (p->terrain.cell >> (tl + 1)) >= 4) {
            tl++;
        }
    }
    if (shown) {
        for (i = 0; i < p->nstartup_images; i++) {
            pw_add_style(p->startup_images[i].file);
        }
    }
    for (i = 0; i < p->nstartup_fonts; i++) {
        pw_add_style(p->startup_fonts[i].file);
    }
    /* MODERN-44 (audit F9): the terrain sheet first (a map waits for it, MR-01: one file, 2.8 s on one thread), then
     * the glyph atlases (371 MiB: a text whose atlas has not come decodes it in the first map's compose), then the
     * frames (36 files, about 0.5 s each on the worker: one not yet come is the sheet's own cell, its arrival a re-put).
     * Frames before the glyphs (tried: startup44-n2) left the first map decoding the atlases (1.45 s, under load). */
    pw_add(p->terrain.sheet, tl);
    for (i = 0; i < p->nglyphs; i++) {
        pw_add(p->glyphs[i].atlas, 0);
    }
    for (i = 0; i < p->terrain.nanim; i++) {
        for (k = 0; k < p->terrain.anim[i].fr.n; k++) {
            pw_add(p->terrain.anim[i].fr.file[k], tl);
        }
    }
    for (i = 0; i < p->terrain.nover; i++) {
        pw_add_entry(&p->terrain.over[i].e, 0);
    }
    /* MODERN-28: the window manager's look (materials, chrome, rules) before the assets: they came after the 1198
     * assets, past the prewarm's share, and the first menu decoded its bar's highlight and the popup's six images in
     * its response (the present trace's decode notes, 1 to 14 ms each) */
    for (i = 0; i < p->nmaterials; i++) {
        pw_add_entry(&p->materials[i].e, 0);
    }
    for (i = 0; i < p->nchrome; i++) {
        pw_add_entry(&p->chrome[i].e, 0);
    }
    for (i = 0; i < p->nrules; i++) {
        pw_add_entry(&p->rules[i].e, 0);
    }
    if (shown) {
        for (i = 0; i < p->nassets; i++) {
            pw_add_entry(&p->assets[i].e, 0);
        }
    }
    g_pw.hold = g_pw.n;
    if (!shown) {
        for (i = 0; i < p->nassets; i++) {
            pw_add_entry(&p->assets[i].e, 0);
        }
        for (i = 0; i < p->nstartup_images; i++) {
            pw_add_style(p->startup_images[i].file);
        }
    }
    g_pw.limit = g_budget / 2u;
    g_pw.zip = g.zip;
    snprintf(g_pw.root, sizeof g_pw.root, "%s", g.root);
    snprintf(g_pw.prefix, sizeof g_pw.prefix, "%s", g.prefix);
}

static void pw_start(int shown)
{
    pw_jobs(shown);
    if (g_pw.n == 0 || host_worker_start(pw_main, NULL) != 0) {
        pw_stop();                          /* no worker (headless): first use decodes, as always */
        g_pw.tried = 1;
        return;
    }
    g_pw.running = 1;
}

void pmod_prewarm_poll(void)
{
    int shown;
    int32_t i;
    if (!g.loaded) {
        return;
    }
    shown = present_modern_active();
    if (!g_pw.tried) {
        pw_start(shown);
        return;
    }
    if (g_pw.n == 0) {
        return;
    }
    if (shown && g_pw.hold < g_pw.n) {
        host_worker_lock();
        g_pw.hold = g_pw.n;                 /* Modern shows: the rest of the jobs too */
        host_worker_unlock();
        if (!g_pw.running) {
            g_pw.done = 0;                  /* the worker returned at the hold: again for the rest */
            if (host_worker_start(pw_main, NULL) == 0) {
                g_pw.running = 1;
            }
        }
    }
    for (i = 0; g_pw.nwanted > 0 && i < g_pw.n; i++) {
        int st;
        if (!g_pw.j[i].wanted || g.f[g_pw.j[i].fi].pw == 0) {
            continue;
        }
        host_worker_lock();
        st = g_pw.j[i].state;
        host_worker_unlock();
        if (st == PW_DONE || st == PW_FAILED) {
            pw_settle(g_pw.j[i].fi);        /* what the compose drew without: adopted now, out of order */
        }
    }
    while (g_pw.scan < g_pw.n) {
        PwJob *jb = &g_pw.j[g_pw.scan];
        int st;
        if (g.f[jb->fi].pw == 0) {
            g_pw.scan++;                    /* settled already */
            continue;
        }
        host_worker_lock();
        st = jb->state;
        host_worker_unlock();
        if (st == PW_QUEUED || st == PW_BUSY) {
            break;
        }
        pw_settle(jb->fi);
        g_pw.scan++;
    }
    if (g_pw.running) {
        int done;
        host_worker_lock();
        done = g_pw.done;
        host_worker_unlock();
        if (done) {
            host_worker_join();             /* the worker returned (all jobs, or the hold): the jobs' list kept
                                               until the pack closes, the rest settled here or at first use */
            g_pw.running = 0;
        }
    }
}

void pmod_startup_release(int game)
{
    static uint64_t last;
    uint64_t now;
    int32_t i;
    if (!game) {
        g_startup_gone = 0;
        return;
    }
    g_startup_gone = 1;
    now = host_now_us();
    if (!g.loaded || pmod_par || (now >= last && now - last < 1000000u)) {
        return;
    }
    last = now;
    for (i = 0; i < g.nf; i++) {
        File *e = &g.f[i];
        if (e->parent < 0 && e->img.px != NULL && e->pw == 0 && e->lv[1] == 0 && is_startup_name(e->name)) {
            lru_unlink(i);
            g_img_gen++;                        /* MODERN-15: the samples of its pixels forgotten */
            png_free(&e->img);
            g.cached -= e->bytes;
            e->bytes = 0u;
        }
    }
}

int pmod_img_resident(int32_t fi)
{
    return g.loaded && fi >= 0 && fi < g.nf && !g.f[fi].bad && g.f[fi].img.px != NULL;
}

int pmod_img_level_resident(int32_t fi, int level)
{
    if (level <= 0) {
        return pmod_img_resident(fi);
    }
    if (!g.loaded || fi < 0 || fi >= g.nf || g.f[fi].parent >= 0 || g.f[fi].bad) {
        return 0;
    }
    if (level >= PMOD_LEVELS) {
        level = PMOD_LEVELS - 1;
    }
    /* the levels are made in order (pmod_img_level, the prewarm's adoption): lv[level] set, so are those above it */
    return g.f[fi].lv[level] != 0 && pmod_img_resident(g.f[fi].lv[level] - 1);
}

static int img_pending(int32_t fi, int quiet);

int pmod_img_pending(int32_t fi)
{
    int r;
    if (!pmod_par) {
        return img_pending(fi, 0);
    }
    host_par_lock(PM_LK_PACK);                  /* MODERN-24 */
    r = img_pending(fi, 0);
    host_par_unlock(PM_LK_PACK);
    return r;
}

int pmod_img_pending_quiet(int32_t fi)
{
    int r;
    if (!pmod_par) {
        return img_pending(fi, 1);
    }
    host_par_lock(PM_LK_PACK);
    r = img_pending(fi, 1);
    host_par_unlock(PM_LK_PACK);
    return r;
}

static int img_pending(int32_t fi, int quiet)
{
    int32_t root;
    PwJob *jb;
    int st;
    if (!g.loaded || fi < 0 || fi >= g.nf || g.f[fi].img.px != NULL || !g_pw.running) {
        return 0;
    }
    root = fi;
    while (g.f[root].parent >= 0) {
        root = g.f[root].parent;
    }
    if (g.f[root].pw == 0) {
        return 0;
    }
    jb = &g_pw.j[g.f[root].pw - 1];
    host_worker_lock();
    st = jb->state;
    if (st == PW_QUEUED) {
        g_pw.urgent = g.f[root].pw;         /* the worker's next job */
    }
    host_worker_unlock();
    if (st != PW_QUEUED && st != PW_BUSY) {
        return 0;                           /* decoded (or failed): pmod_img_get settles it now */
    }
    if (!quiet && !jb->wanted) {
        jb->wanted = 1;
        g_pw.nwanted++;
    }
    return 1;
}

int pmod_prewarm_take_arrival(void)
{
    int r = g_pw.arrived;
    g_pw.arrived = 0;
    return r;
}

int32_t pmod_prewarm_test_inline(void)
{
    if (!g.loaded) {
        return -1;
    }
    pw_stop();
    pw_jobs(1);
    pw_main(NULL);                          /* the worker's loop, here (the headless lock does nothing) */
    g_pw.running = 1;
    return g_pw.n;
}

int32_t pmod_prewarm_test_file(int32_t i)
{
    return i >= 0 && i < g_pw.n ? g_pw.j[i].fi : -1;    /* MODERN-44 (pmod_pack.h) */
}

int pmod_prewarm_state(int32_t *jobs, int32_t *settled)
{
    if (jobs != NULL) {
        *jobs = g_pw.n;
    }
    if (settled != NULL) {
        *settled = g_pw.scan;
    }
    return g_pw.running ? 1 : g_pw.tried ? 2 : 0;
}

void pmod_cache_budget(uint64_t bytes)
{
    g_budget = bytes != 0u ? bytes : 1u;
    if (g.loaded) {
        evict(-1);
    }
}

/* ---- the manifest ------------------------------------------------------------------------------------------------------ */
static const JsonDoc *g_doc;

/* a file field: its index, -1 when absent; -2 (noted) when the name is not a safe relative path */
static int32_t file_of(const JsonNode *v, const char *what)
{
    char n[PATH_MAX_];
    const char *s = json_str(v, NULL);
    if (v == NULL) {
        return -1;
    }
    if (s == NULL || norm(s, n, sizeof n) != 0) {
        note(what, ": a file name that is not a safe relative path: ", s != NULL ? s : "(not a string)");
        return -2;
    }
    return file_add(n);
}

static void frames_of(const JsonNode *fr, int32_t file0, PmodFrames *out, const char *what)
{
    const JsonNode *files = json_get(g_doc, fr, "files");
    const JsonNode *dur = json_get(g_doc, fr, "durations_ms");
    double period = json_num(json_get(g_doc, fr, "period_ms"), 0.0);
    const JsonNode *v;
    int32_t n = 0;
    uint32_t t = 0u;
    memset(out, 0, sizeof *out);
    if (fr == NULL) {
        return;
    }
    if (files == NULL || files->type != JSON_ARRAY || files->n == 0u) {
        note(what, ": frames without files (one frame)", "");
        return;
    }
    out->file = (int32_t *)host_alloc((size_t)files->n * sizeof(int32_t));
    out->end_ms = (uint32_t *)host_alloc((size_t)files->n * sizeof(uint32_t));
    for (v = json_first(g_doc, files); v != NULL; v = json_next(g_doc, v)) {
        int32_t f = file_of(v, what);
        double d = dur != NULL ? json_num(json_at(g_doc, dur, (uint32_t)n), 0.0) : period;
        if (f < 0) {
            f = file0;                        /* a bad frame shows frame 0 */
        }
        if (!(d >= 1.0)) {
            d = 1.0;
        }
        t += d > 4.0e9 ? 4000000000u : (uint32_t)d;
        out->file[n] = f;
        out->end_ms[n] = t;
        n++;
    }
    if (!(period >= 1.0) && dur == NULL) {
        note(what, ": frames without period_ms or durations_ms (shown at 1 ms each)", "");
    }
    out->n = n;
    out->once = json_bool(json_get(g_doc, fr, "once"), 0);
    out->lerp = n > 1 && json_bool(json_get(g_doc, fr, "interpolate"), 0);   /* MODERN-06 */
}

/* the common fields: 0, or -1 (noted) when the entry has no usable file */
static int entry_of(const JsonNode *o, PmodEntry *e, int32_t order, const char *what)
{
    const char *bl = json_str(json_get(g_doc, o, "blend"), "normal");
    double s = json_num(json_get(g_doc, o, "scale"), 0.0);
    memset(e, 0, sizeof *e);
    e->file = file_of(json_get(g_doc, o, "file"), what);
    e->tint = file_of(json_get(g_doc, o, "tint"), what);
    if (e->tint < 0) {
        e->tint = -1;
    }
    e->sx = json_num(json_get(g_doc, o, "scale_x"), s);
    e->sy = json_num(json_get(g_doc, o, "scale_y"), s);
    if (!(e->sx > 0.0)) {
        e->sx = 0.0;
    }
    if (!(e->sy > 0.0)) {
        e->sy = 0.0;
    }
    e->blend = strcmp(bl, "opaque") == 0 ? PMOD_BLEND_OPAQUE : strcmp(bl, "add") == 0 ? PMOD_BLEND_ADD
               : strcmp(bl, "multiply") == 0 ? PMOD_BLEND_MULTIPLY : PMOD_BLEND_NORMAL;
    e->priority = (int32_t)json_num(json_get(g_doc, o, "priority"), 0.0);
    e->order = order;
    frames_of(json_get(g_doc, o, "frames"), e->file, &e->fr, what);
    if (e->file < 0 && e->fr.n > 0) {
        e->file = e->fr.file[0];
    }
    if (e->fr.n > 1) {
        g.p.any_anim = 1u;
    }
    if (e->file < 0) {
        if (e->file == -1) {
            note(what, ": no file (skipped)", "");
        }
        host_free(e->fr.file);
        host_free(e->fr.end_ms);
        memset(&e->fr, 0, sizeof e->fr);
        return -1;
    }
    return 0;
}

static void copy_str(char *d, size_t n, const char *s)
{
    size_t k = s != NULL ? strlen(s) : 0u;
    if (k >= n) {
        k = n - 1u;
    }
    if (k != 0u) {
        memcpy(d, s, k);
    }
    d[k] = '\0';
}

static int is_obj(const JsonNode *v, const char *sec, uint32_t i)
{
    char what[64];
    if (v != NULL && v->type == JSON_OBJECT) {
        return 1;
    }
    snprintf(what, sizeof what, "%s[%u]", sec, (unsigned)i);
    note(what, ": not an object (skipped)", "");
    return 0;
}

static const JsonNode *section(const JsonNode *root, const char *name, int type)
{
    const JsonNode *s = json_get(g_doc, root, name);
    if (s != NULL && s->type != type) {
        note(name, type == JSON_ARRAY ? ": not an array (ignored)" : ": not an object (ignored)", "");
        return NULL;
    }
    return s;
}

static void parse_assets(const JsonNode *root)
{
    const JsonNode *sec = section(root, "assets", JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    int32_t maxpic = -1;
    int32_t k;
    if (sec == NULL) {
        return;
    }
    g.p.assets = (PmodAsset *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodAsset));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[96];
        PmodAsset a;
        const char *id = json_str(json_get(g_doc, v, "id"), NULL);
        double pic;
        if (id != NULL) {
            snprintf(what, sizeof what, "assets[%u] %.60s", (unsigned)i, id);
        } else {
            snprintf(what, sizeof what, "assets[%u]", (unsigned)i);
        }
        if (!is_obj(v, "assets", i)) {
            continue;
        }
        memset(&a, 0, sizeof a);
        pic = json_num(json_get(g_doc, v, "pic"), -1.0);
        if (!(pic >= 0.0 && pic < 65536.0)) {
            note(what, ": no picture id `pic` (skipped)", "");
            continue;
        }
        if (entry_of(v, &a.e, (int32_t)i, what) != 0) {
            continue;
        }
        a.pic = (int32_t)pic;
        a.x = (int32_t)json_num(json_get(g_doc, v, "x"), 0.0);
        a.y = (int32_t)json_num(json_get(g_doc, v, "y"), 0.0);
        a.w = (int32_t)json_num(json_get(g_doc, v, "w"), 0.0);
        a.h = (int32_t)json_num(json_get(g_doc, v, "h"), 0.0);
        if (a.w <= 0 || a.h <= 0) {
            a.x = a.y = a.w = a.h = 0;        /* the whole picture */
        }
        {
            /* MODERN-03b: `overflow` (the coordinator's request of 2026-11-02, wide road and rail bands meeting at
             * a corner): a rectangle's file grown by the margin on every side, painted into the terrain around */
            double ov = json_num(json_get(g_doc, v, "overflow"), 0.0);
            if (ov > 0.0 && a.w == 0) {
                note(what, ": overflow needs a rectangle (ignored)", "");
            } else if (ov >= 1.0) {
                a.overflow = ov > 65535.0 ? 65535 : (int32_t)ov;     /* an int (wider means the whole screen) */
                g.p.max_overflow = a.overflow > g.p.max_overflow ? a.overflow : g.p.max_overflow;
            }
            /* design correction 10.13: `layer`, the order in which rectangles covering the same terrain pixel draw
             * (lower first; on a tie, the earlier entry first) */
            a.layer = (int32_t)json_num(json_get(g_doc, v, "layer"), 0.0);
            /* MODERN-13: `cover`, the rectangle's art covers its whole rectangle (and margin) off the map too, over
             * the backdrop it was drawn over (a figure, a leader's body, an attendant) */
            if (json_bool(json_get(g_doc, v, "cover"), 0)) {
                if (a.w == 0) {
                    note(what, ": cover needs a rectangle (ignored)", "");
                } else {
                    a.cover = 1;
                    g.p.any_cover = 1u;
                }
            }
        }
        g.p.assets[g.p.nassets++] = a;
        maxpic = a.pic > maxpic ? a.pic : maxpic;
    }
    /* by picture: sorted best first (priority, then the later entry) */
    g.p.npic_ids = maxpic + 1;
    if (g.p.npic_ids <= 0) {
        return;
    }
    g.p.by_pic_first = (int32_t *)host_alloc((size_t)g.p.npic_ids * sizeof(int32_t));
    g.p.by_pic_n = (int32_t *)host_alloc((size_t)g.p.npic_ids * sizeof(int32_t));
    g.p.by_pic = (int32_t *)host_alloc((size_t)(g.p.nassets + 1) * sizeof(int32_t));
    for (k = 0; k < g.p.nassets; k++) {
        g.p.by_pic_n[g.p.assets[k].pic]++;
    }
    for (k = 0, i = 0u; k < g.p.npic_ids; k++) {
        g.p.by_pic_first[k] = (int32_t)i;
        i += (uint32_t)g.p.by_pic_n[k];
        g.p.by_pic_n[k] = 0;
    }
    for (k = 0; k < g.p.nassets; k++) {
        int32_t pic = g.p.assets[k].pic;
        int32_t at = g.p.by_pic_first[pic] + g.p.by_pic_n[pic]++;
        /* insertion: best first */
        while (at > g.p.by_pic_first[pic]) {
            const PmodAsset *o = &g.p.assets[g.p.by_pic[at - 1]];
            const PmodAsset *a = &g.p.assets[k];
            if (o->e.priority > a->e.priority || (o->e.priority == a->e.priority && o->e.order > a->e.order)) {
                break;
            }
            g.p.by_pic[at] = g.p.by_pic[at - 1];
            at--;
        }
        g.p.by_pic[at] = k;
    }
}

static void parse_materials(const JsonNode *root)
{
    const JsonNode *sec = section(root, "materials", JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    int32_t k;
    for (k = 0; k < 256; k++) {
        g.p.material_of[k] = -1;
    }
    if (sec == NULL) {
        return;
    }
    g.p.materials = (PmodMaterial *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodMaterial));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[48];
        PmodMaterial m;
        const char *an;
        double idx;
        snprintf(what, sizeof what, "materials[%u]", (unsigned)i);
        if (!is_obj(v, "materials", i)) {
            continue;
        }
        memset(&m, 0, sizeof m);
        idx = json_num(json_get(g_doc, v, "index"), -1.0);
        if (!(idx >= 0.0 && idx < 256.0)) {
            note(what, ": no palette index 0..255 (skipped)", "");
            continue;
        }
        if (entry_of(v, &m.e, (int32_t)i, what) != 0) {
            continue;
        }
        m.index = (int32_t)idx;
        an = json_str(json_get(g_doc, v, "anchor"), "screen");
        m.anchor = strcmp(an, "window") == 0 ? 1 : strcmp(an, "client") == 0 ? 2 : 0;
        m.match_colour = json_bool(json_get(g_doc, v, "match_colour"), 0);
        k = g.p.material_of[m.index];
        if (k < 0 || g.p.materials[k].e.priority <= m.e.priority) {
            g.p.material_of[m.index] = g.p.nmaterials;
        }
        g.p.materials[g.p.nmaterials++] = m;
    }
}

static void parse_terrain(const JsonNode *root)
{
    const JsonNode *t = section(root, "terrain", JSON_OBJECT);
    const JsonNode *an;
    const JsonNode *ov;
    const JsonNode *v;
    uint32_t i;
    g.p.terrain.sheet = -1;
    if (t == NULL) {
        return;
    }
    g.p.terrain.sheet = file_of(json_get(g_doc, t, "sheet"), "terrain.sheet");
    if (g.p.terrain.sheet < 0) {
        g.p.terrain.sheet = -1;
        note("terrain: no sheet (the map squares show the original)", "", "");
    }
    g.p.terrain.cell = (int32_t)json_num(json_get(g_doc, t, "cell"), 128.0);
    if (g.p.terrain.cell <= 0) {
        note("terrain.cell: not a positive size (128 taken)", "", "");
        g.p.terrain.cell = 128;
    }
    an = json_get(g_doc, t, "animated");
    if (an != NULL && an->type == JSON_ARRAY && an->n != 0u) {
        g.p.terrain.anim = (PmodTerrainAnim *)host_alloc((size_t)an->n * sizeof(PmodTerrainAnim));
        for (v = json_first(g_doc, an), i = 0u; v != NULL; v = json_next(g_doc, v), i++) {
            char what[48];
            PmodTerrainAnim a;
            const JsonNode *cells = json_get(g_doc, v, "cells");
            const JsonNode *c;
            snprintf(what, sizeof what, "terrain.animated[%u]", (unsigned)i);
            memset(&a, 0, sizeof a);
            if (cells == NULL || cells->type != JSON_ARRAY || cells->n == 0u) {
                note(what, ": no cells (skipped)", "");
                continue;
            }
            frames_of(json_get(g_doc, v, "frames"), g.p.terrain.sheet, &a.fr, what);
            if (a.fr.n < 1) {
                note(what, ": no frames (skipped)", "");
                continue;
            }
            a.cells = (int16_t *)host_alloc((size_t)cells->n * 2u * sizeof(int16_t));
            for (c = json_first(g_doc, cells); c != NULL; c = json_next(g_doc, c)) {
                double col = json_num(json_at(g_doc, c, 0u), -1.0);
                double row = json_num(json_at(g_doc, c, 1u), -1.0);
                if (col >= 0.0 && row >= 0.0 && col < 32768.0 && row < 32768.0) {
                    a.cells[2 * a.ncells] = (int16_t)col;
                    a.cells[2 * a.ncells + 1] = (int16_t)row;
                    a.ncells++;
                } else if (a.packed == 0) {
                    a.packed = -1;              /* a packed frame keeps the listed places: a bad cell spoils it */
                }
            }
            /* MODERN-06: frame files of the listed cells only */
            if (json_bool(json_get(g_doc, v, "packed"), 0)) {
                double cols = json_num(json_get(g_doc, v, "columns"), (double)a.ncells);
                if (a.packed < 0) {
                    note(what, ": packed with a cell that is not a (col, row) pair (skipped)", "");
                    host_free(a.cells);
                    host_free(a.fr.file);
                    host_free(a.fr.end_ms);
                    continue;
                }
                a.packed = 1;
                a.cols = cols >= 1.0 && cols < 32768.0 ? (int32_t)cols : (a.ncells > 0 ? a.ncells : 1);
            } else {
                a.packed = 0;
            }
            g.p.terrain.anim[g.p.terrain.nanim++] = a;
            g.p.any_anim = 1u;
        }
    }
    ov = json_get(g_doc, t, "overrides");
    if (ov != NULL && ov->type == JSON_ARRAY && ov->n != 0u) {
        g.p.terrain.over = (PmodOverride *)host_alloc((size_t)ov->n * sizeof(PmodOverride));
        for (v = json_first(g_doc, ov), i = 0u; v != NULL; v = json_next(g_doc, v), i++) {
            char what[48];
            PmodOverride o;
            double key = json_num(json_get(g_doc, v, "key"), -1.0);
            snprintf(what, sizeof what, "terrain.overrides[%u]", (unsigned)i);
            memset(&o, 0, sizeof o);
            if (!(key >= 0.0 && key <= 4294967295.0)) {
                note(what, ": no appearance key (skipped)", "");
                continue;
            }
            if (entry_of(v, &o.e, (int32_t)i, what) != 0) {
                continue;
            }
            o.key = (uint32_t)key;
            o.terrain = (int32_t)json_num(json_get(g_doc, v, "terrain"), -1.0);
            g.p.terrain.over[g.p.terrain.nover++] = o;
        }
    }
}

static void parse_glyphs(const JsonNode *root)
{
    const JsonNode *sec = section(root, "glyphs", JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    if (sec == NULL) {
        return;
    }
    g.p.glyphs = (PmodGlyph *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodGlyph));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[48];
        PmodGlyph gl;
        snprintf(what, sizeof what, "glyphs[%u]", (unsigned)i);
        if (!is_obj(v, "glyphs", i)) {
            continue;
        }
        memset(&gl, 0, sizeof gl);
        copy_str(gl.face, sizeof gl.face, json_str(json_get(g_doc, v, "face"), "*"));
        gl.atlas = file_of(json_get(g_doc, v, "atlas"), what);
        gl.cells = file_of(json_get(g_doc, v, "cells"), what);
        gl.font_file = file_of(json_get(g_doc, v, "font_file"), what);
        copy_str(gl.family, sizeof gl.family, json_str(json_get(g_doc, v, "family"), ""));
        gl.weight = (int32_t)json_num(json_get(g_doc, v, "weight"), 400.0);
        gl.scale = (int32_t)json_num(json_get(g_doc, v, "supersample"), 4.0);
        if (gl.scale < 1) {
            gl.scale = 4;
        }
        if (gl.atlas < 0 && gl.font_file < 0) {
            note(what, ": neither atlas nor font_file (skipped)", "");
            continue;
        }
        g.p.glyphs[g.p.nglyphs++] = gl;
    }
}

static void parse_chrome(const JsonNode *root)
{
    const JsonNode *sec = section(root, "chrome", JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    if (sec == NULL) {
        return;
    }
    g.p.chrome = (PmodChrome *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodChrome));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[48];
        PmodChrome c;
        const JsonNode *sl;
        int k;
        snprintf(what, sizeof what, "chrome[%u]", (unsigned)i);
        if (!is_obj(v, "chrome", i)) {
            continue;
        }
        memset(&c, 0, sizeof c);
        if (json_str(json_get(g_doc, v, "element"), NULL) == NULL) {
            note(what, ": no element (skipped)", "");
            continue;
        }
        if (entry_of(v, &c.e, (int32_t)i, what) != 0) {
            continue;
        }
        copy_str(c.element, sizeof c.element, json_str(json_get(g_doc, v, "element"), ""));
        sl = json_get(g_doc, v, "slice");
        for (k = 0; k < 4; k++) {
            c.slice[k] = (int32_t)json_num(json_at(g_doc, sl, (uint32_t)k), 0.0);
        }
        g.p.chrome[g.p.nchrome++] = c;
    }
}

static void parse_named(const JsonNode *root, const char *secname, const char *field, PmodNamed **out, int32_t *n)
{
    const JsonNode *sec = section(root, secname, JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    if (sec == NULL) {
        return;
    }
    *out = (PmodNamed *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodNamed));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[48];
        PmodNamed c;
        const JsonNode *hs = json_get(g_doc, v, "hotspot");
        snprintf(what, sizeof what, "%s[%u]", secname, (unsigned)i);
        if (!is_obj(v, secname, i)) {
            continue;
        }
        memset(&c, 0, sizeof c);
        if (json_str(json_get(g_doc, v, field), NULL) == NULL) {
            note(what, ": no ", field);
            continue;
        }
        if (entry_of(v, &c.e, (int32_t)i, what) != 0) {
            continue;
        }
        copy_str(c.name, sizeof c.name, json_str(json_get(g_doc, v, field), ""));
        c.hot_x = (int32_t)json_num(json_at(g_doc, hs, 0u), 0.0);
        c.hot_y = (int32_t)json_num(json_at(g_doc, hs, 1u), 0.0);
        (*out)[(*n)++] = c;
    }
}

/* MODERN-16: "startup": {"images": [{"role", "file"}], "fonts": [{"px", "file", "cells"}]} */
static void parse_startup(const JsonNode *root)
{
    const JsonNode *sec = section(root, "startup", JSON_OBJECT);
    const JsonNode *im = sec != NULL ? json_get(g_doc, sec, "images") : NULL;
    const JsonNode *fo = sec != NULL ? json_get(g_doc, sec, "fonts") : NULL;
    const JsonNode *v;
    uint32_t i = 0u;
    if (im != NULL && im->type == JSON_ARRAY) {
        g.p.startup_images = (PmodStartupImage *)host_alloc((size_t)(im->n + 1u) * sizeof(PmodStartupImage));
        for (v = json_first(g_doc, im); v != NULL; v = json_next(g_doc, v), i++) {
            char what[48];
            PmodStartupImage e;
            snprintf(what, sizeof what, "startup.images[%u]", (unsigned)i);
            if (!is_obj(v, "startup.images", i)) {
                continue;
            }
            memset(&e, 0, sizeof e);
            copy_str(e.role, sizeof e.role, json_str(json_get(g_doc, v, "role"), ""));
            e.file = file_of(json_get(g_doc, v, "file"), what);
            if (e.role[0] == '\0' || e.file < 0) {
                note(what, ": no role or no file (skipped)", "");
                continue;
            }
            g.p.startup_images[g.p.nstartup_images++] = e;
        }
    }
    i = 0u;
    if (fo != NULL && fo->type == JSON_ARRAY) {
        g.p.startup_fonts = (PmodStartupFont *)host_alloc((size_t)(fo->n + 1u) * sizeof(PmodStartupFont));
        for (v = json_first(g_doc, fo); v != NULL; v = json_next(g_doc, v), i++) {
            char what[48];
            PmodStartupFont e;
            snprintf(what, sizeof what, "startup.fonts[%u]", (unsigned)i);
            if (!is_obj(v, "startup.fonts", i)) {
                continue;
            }
            e.px = (int32_t)json_num(json_get(g_doc, v, "px"), 0.0);
            e.file = file_of(json_get(g_doc, v, "file"), what);
            e.cells = file_of(json_get(g_doc, v, "cells"), what);
            if (e.px <= 0 || e.file < 0 || e.cells < 0) {
                note(what, ": no px, file or cells (skipped)", "");
                continue;
            }
            g.p.startup_fonts[g.p.nstartup_fonts++] = e;
        }
    }
}

int32_t pmod_startup_image(const char *role)
{
    int32_t i;
    for (i = 0; g.loaded && i < g.p.nstartup_images; i++) {
        if (strcmp(g.p.startup_images[i].role, role) == 0) {
            return g.p.startup_images[i].file;
        }
    }
    return -1;
}

int32_t pmod_startup_font(int32_t px, int32_t *cells)
{
    int32_t i;
    for (i = 0; g.loaded && i < g.p.nstartup_fonts; i++) {
        if (g.p.startup_fonts[i].px == px) {
            *cells = g.p.startup_fonts[i].cells;
            return g.p.startup_fonts[i].file;
        }
    }
    *cells = -1;
    return -1;
}

static void parse_rules(const JsonNode *root)
{
    static const char *const kinds[8] = {"NONE", "PIC", "TILE", "GLYPH", "MATERIAL", "CHROME", "CURSOR", "EXT"};
    const JsonNode *sec = section(root, "rules", JSON_ARRAY);
    const JsonNode *v;
    uint32_t i = 0u;
    if (sec == NULL) {
        return;
    }
    g.p.rules = (PmodRule *)host_alloc((size_t)(sec->n + 1u) * sizeof(PmodRule));
    for (v = json_first(g_doc, sec); v != NULL; v = json_next(g_doc, v), i++) {
        char what[48];
        PmodRule r;
        const JsonNode *m;
        const char *k;
        int j;
        snprintf(what, sizeof what, "rules[%u]", (unsigned)i);
        if (!is_obj(v, "rules", i)) {
            continue;
        }
        memset(&r, 0, sizeof r);
        m = json_get(g_doc, v, "match");
        if (m == NULL || m->type != JSON_OBJECT) {
            note(what, ": no match object (skipped)", "");
            continue;
        }
        if (entry_of(v, &r.e, (int32_t)i, what) != 0) {
            continue;
        }
        r.kind = -1;
        k = json_str(json_get(g_doc, m, "kind"), NULL);
        for (j = 0; k != NULL && j < 8; j++) {
            if (strcmp(k, kinds[j]) == 0) {
                r.kind = j;
            }
        }
        r.index = (int32_t)json_num(json_get(g_doc, m, "index"), -1.0);
        copy_str(r.window_class, sizeof r.window_class, json_str(json_get(g_doc, m, "window_class"), ""));
        g.p.rules[g.p.nrules++] = r;
    }
}

/* MODERN-17: the manifest's `ink` object {"light": "#RRGGBB", "dark": luma} (docs/modern-pack-format.md "ink") */
static void parse_ink(const JsonNode *root)
{
    const JsonNode *sec = section(root, "ink", JSON_OBJECT);
    const char *light;
    uint32_t c = 0u;
    int i;
    double dark;
    if (sec == NULL) {
        return;
    }
    light = json_str(json_get(g_doc, sec, "light"), "#EEE8D5");
    if (*light == '#') {
        light++;
    }
    for (i = 0; i < 6; i++) {
        char h = light[i];
        uint32_t d = h >= '0' && h <= '9' ? (uint32_t)(h - '0')
                     : h >= 'a' && h <= 'f' ? (uint32_t)(h - 'a' + 10)
                     : h >= 'A' && h <= 'F' ? (uint32_t)(h - 'A' + 10)
                                            : 16u;
        if (d > 15u) {
            note("ink: light \"", light, "\" is not #RRGGBB (no rule)");
            return;
        }
        c = c << 4 | d;
    }
    dark = json_num(json_get(g_doc, sec, "dark"), 96.0);
    g.p.ink_light = c;
    g.p.ink_dark = dark < 0.0 ? 0 : dark > 256.0 ? 256 : (int32_t)dark;
}

static void pack_free(void)
{
    int32_t i;
    pmod_join();                                    /* MODERN-26: a compose's bands first */
    pw_stop();                                      /* MODERN-18: the worker first */
    g_img_gen++;                                    /* MODERN-15 */
    for (i = 0; i < g.nf; i++) {
        png_free(&g.f[i].img);
        host_free(g.f[i].name);
    }
    host_free(g.f);
    host_free(g.fh);
#define FREE_ENTRIES(arr, n, field)                     \
    for (i = 0; i < (n); i++) {                         \
        host_free((arr)[i].field.fr.file);              \
        host_free((arr)[i].field.fr.end_ms);            \
    }
    FREE_ENTRIES(g.p.assets, g.p.nassets, e)
    FREE_ENTRIES(g.p.materials, g.p.nmaterials, e)
    FREE_ENTRIES(g.p.chrome, g.p.nchrome, e)
    FREE_ENTRIES(g.p.cursors, g.p.ncursors, e)
    FREE_ENTRIES(g.p.exe, g.p.nexe, e)
    FREE_ENTRIES(g.p.rules, g.p.nrules, e)
    FREE_ENTRIES(g.p.terrain.over, g.p.terrain.nover, e)
#undef FREE_ENTRIES
    for (i = 0; i < g.p.terrain.nanim; i++) {
        host_free(g.p.terrain.anim[i].cells);
        host_free(g.p.terrain.anim[i].fr.file);
        host_free(g.p.terrain.anim[i].fr.end_ms);
    }
    host_free(g.p.assets);
    host_free(g.p.materials);
    host_free(g.p.glyphs);
    host_free(g.p.chrome);
    host_free(g.p.cursors);
    host_free(g.p.exe);
    host_free(g.p.rules);
    host_free(g.p.terrain.anim);
    host_free(g.p.terrain.over);
    host_free(g.p.startup_images);
    host_free(g.p.startup_fonts);
    host_free(g.p.by_pic_first);
    host_free(g.p.by_pic_n);
    host_free(g.p.by_pic);
    if (g.zip) {
        zipf_close(&g.za);
    }
    memset(&g, 0, sizeof g);
    g.lru_head = g.lru_tail = -1;
}

void pmod_pack_close(void)
{
    pmod_join();                                    /* MODERN-26: a compose's bands first */
    if (g.loaded) {
        pmod_comp_reset();
    }
    pack_free();
}

int pmod_pack_loaded(void)
{
    return g.loaded;
}

const PmodPack *pmod_pack(void)
{
    return g.loaded ? &g.p : NULL;
}

const char *pmod_file_name(int32_t f)
{
    return g.loaded && f >= 0 && f < g.nf ? g.f[f].name : NULL;   /* MODERN-18 */
}

/* the manifest's bytes: a folder's manifest.json, else a ZIP's (at its root, else in the shallowest folder) */
static int manifest_bytes(const char *path, uint8_t **data, size_t *len, const char **why)
{
    char mp[PATH_MAX_ + 16];
    char err[200];
    FILE *f;
    size_t k = strlen(path);
    int64_t best = -1;
    int best_depth = 1 << 30;
    uint64_t i;
    if (k == 0u || k >= PATH_MAX_) {
        *why = "The pack's path is empty or too long.";
        return -1;
    }
    copy_str(g.root, sizeof g.root, path);
    while (k > 1u && (g.root[k - 1u] == '/' || g.root[k - 1u] == '\\')) {
        g.root[--k] = '\0';
    }
    snprintf(mp, sizeof mp, "%s/manifest.json", g.root);
    f = fopen(mp, "rb");
    if (f != NULL) {
        fclose(f);
        g.zip = 0;
        if (read_file("manifest.json", data, len, err, sizeof err) != 0) {
            *why = "manifest.json cannot be read.";
            return -1;
        }
        return 0;
    }
    if (zipf_open(&g.za, g.root, err, sizeof err) != 0) {
        *why = "The pack has no manifest.json (neither a folder holding one nor a ZIP).";
        return -1;
    }
    g.zip = 1;
    for (i = 0; i < g.za.count; i++) {
        const char *n = g.za.e[i].name;
        size_t nl = strlen(n);
        int depth = 0;
        size_t j;
        if (nl < 13u || !eq_ci(n + nl - 13u, "manifest.json") || (nl > 13u && n[nl - 14u] != '/')) {
            continue;
        }
        for (j = 0; j < nl; j++) {
            depth += n[j] == '/';
        }
        if (depth < best_depth) {
            best_depth = depth;
            best = (int64_t)i;
        }
    }
    if (best < 0) {
        *why = "The ZIP holds no manifest.json.";
        return -1;
    }
    {
        const char *n = g.za.e[best].name;
        size_t pl = strlen(n) - 13u;
        if (pl >= sizeof g.prefix) {
            *why = "The ZIP's manifest.json lies too deep.";
            return -1;
        }
        memcpy(g.prefix, n, pl);
        g.prefix[pl] = '\0';
    }
    if (zipf_read(&g.za, (uint64_t)best, data, len, err, sizeof err) != 0) {
        *why = "The ZIP's manifest.json cannot be read.";
        return -1;
    }
    return 0;
}

int pmod_pack_open(const char *path, const char **why)
{
    static char reason[300];
    JsonDoc doc;
    uint8_t *data = NULL;
    size_t len = 0u;
    char err[200];
    const JsonNode *root;
    const char *fmt;
    pmod_pack_close();
    host_free(g_notes);
    g_notes = NULL;
    g_nnotes = 0u;
    g_nnotes_len = g_nnotes_cap = 0u;
    if (path == NULL || manifest_bytes(path, &data, &len, why) != 0) {
        if (path == NULL) {
            *why = "No pack.";
        }
        host_free(data);
        pack_free();
        return -1;
    }
    if (json_parse(&doc, data, len, err, sizeof err) != 0) {
        snprintf(reason, sizeof reason, "manifest.json is not valid JSON: %s", err);
        *why = reason;
        host_free(data);
        pack_free();
        return -1;
    }
    host_free(data);
    root = json_root(&doc);
    if (root == NULL || root->type != JSON_OBJECT) {
        *why = "manifest.json is not a JSON object.";
        json_free(&doc);
        pack_free();
        return -1;
    }
    g_doc = &doc;
    fmt = json_str(json_get(&doc, root, "format"), NULL);
    if (fmt != NULL && strcmp(fmt, "civ64-modern-pack") != 0) {
        note("format: \"", fmt, "\" is not civ64-modern-pack (read as one)");
    }
    if (json_num(json_get(&doc, root, "version"), 1.0) > 1.0) {
        note("version: newer than 1 (unknown fields ignored)", "", "");
    }
    copy_str(g.p.name, sizeof g.p.name, json_str(json_get(&doc, root, "name"), "Modern"));
    parse_assets(root);
    parse_terrain(root);
    parse_glyphs(root);
    parse_materials(root);
    parse_chrome(root);
    parse_named(root, "cursors", "cursor", &g.p.cursors, &g.p.ncursors);
    parse_named(root, "exe", "resource", &g.p.exe, &g.p.nexe);
    parse_rules(root);
    parse_startup(root);
    parse_ink(root);
    {
        int32_t k;
        for (k = 0; k < g.p.nexe; k++) {         /* MODERN-03c: the game shows civ.exe's icon only (no LoadBitmap) */
            if (strncmp(g.p.exe[k].name, "civ.exe/ICON/", 13u) != 0 &&
                strncmp(g.p.exe[k].name, "civ.exe/GROUP_ICON/", 19u) != 0) {
                note("exe: ", g.p.exe[k].name, " is never shown by the game (only civ.exe's icon is; kept)");
            }
        }
    }
    g_doc = NULL;
    json_free(&doc);
    g.p.nfiles = g.nf;
    g.loaded = 1;
    g.lru_head = g.lru_tail = -1;
    g.cached = 0u;
    *why = "";
    pmod_comp_reset();
    return 0;
}

/* ---- the frames of an entry ----------------------------------------------------------------------------------------- */
PM_TLS int pmod_time_used;                     /* MODERN-24: per thread */

int32_t pmod_frame_at(const PmodFrames *fr, int32_t file0, uint64_t t_ms, uint64_t first_ms)
{
    uint64_t cyc;
    uint64_t t;
    int32_t i;
    if (fr == NULL || fr->n <= 0) {
        return file0;
    }
    if (fr->n == 1) {
        return fr->file[0];
    }
    pmod_time_used = 1;                       /* MODERN-15 */
    cyc = fr->end_ms[fr->n - 1];
    if (fr->once) {
        t = t_ms >= first_ms ? t_ms - first_ms : 0u;
        if (t >= cyc) {
            return fr->file[fr->n - 1];
        }
    } else {
        t = t_ms % cyc;
    }
    for (i = 0; i < fr->n; i++) {
        if (t < fr->end_ms[i]) {
            return fr->file[i];
        }
    }
    return fr->file[fr->n - 1];
}

int32_t pmod_frame_index(const PmodFrames *fr, uint64_t t_ms, uint64_t first_ms, int32_t *next, uint32_t *w256)
{
    uint64_t cyc;
    uint64_t t;
    int32_t i;
    *next = 0;
    *w256 = 0u;
    if (fr == NULL || fr->n <= 1) {
        return 0;
    }
    pmod_time_used = 1;                       /* MODERN-15 */
    cyc = fr->end_ms[fr->n - 1];
    if (fr->once) {
        t = t_ms >= first_ms ? t_ms - first_ms : 0u;
        if (t >= cyc) {
            *next = fr->n - 1;
            return fr->n - 1;
        }
    } else {
        t = t_ms % cyc;
    }
    for (i = 0; i < fr->n; i++) {
        if (t < fr->end_ms[i]) {
            break;
        }
    }
    if (i >= fr->n) {
        i = fr->n - 1;
    }
    *next = i;
    if (fr->lerp && !(fr->once && i == fr->n - 1)) {
        uint64_t start = i > 0 ? fr->end_ms[i - 1] : 0u;
        uint64_t len = fr->end_ms[i] - start;
        *next = (i + 1) % fr->n;
        *w256 = len != 0u ? (uint32_t)(((t - start) * 256u + len / 2u) / len) : 0u;
        if (*w256 > 256u) {
            *w256 = 256u;
        }
    }
    return i;
}

/* ---- the referenced files (gmodlist's identity) -------------------------------------------------------------------- */
typedef struct Seen {
    char **name;
    int32_t n, cap;
    int32_t *h;                 /* open addressing: name index + 1 */
    int32_t hcap;
} Seen;

/* 1 when nn was seen, else it is added */
static int seen(Seen *s, const char *nn)
{
    uint32_t h;
    if (2 * (s->n + 1) > s->hcap) {
        int32_t cap = s->hcap != 0 ? 2 * s->hcap : 256;
        int32_t k;
        host_free(s->h);
        s->h = (int32_t *)host_alloc((size_t)cap * sizeof(int32_t));
        s->hcap = cap;
        for (k = 0; k < s->n; k++) {
            for (h = hash_ci(s->name[k]) & (uint32_t)(cap - 1); s->h[h] != 0; h = (h + 1u) & (uint32_t)(cap - 1)) {
            }
            s->h[h] = k + 1;
        }
    }
    for (h = hash_ci(nn) & (uint32_t)(s->hcap - 1); s->h[h] != 0; h = (h + 1u) & (uint32_t)(s->hcap - 1)) {
        if (eq_ci(s->name[s->h[h] - 1], nn)) {
            return 1;
        }
    }
    if (s->n == s->cap) {
        int32_t cap = s->cap != 0 ? 2 * s->cap : 64;
        char **mm = (char **)host_alloc((size_t)cap * sizeof(char *));
        if (s->name != NULL) {
            memcpy(mm, s->name, (size_t)s->n * sizeof(char *));
            host_free(s->name);
        }
        s->name = mm;
        s->cap = cap;
    }
    s->name[s->n] = (char *)host_alloc(strlen(nn) + 1u);
    memcpy(s->name[s->n], nn, strlen(nn) + 1u);
    s->h[h] = ++s->n;
    return 0;
}

static void walk(const JsonDoc *d, const JsonNode *v, Seen *s, void (*fn)(void *ctx, const char *name), void *ctx)
{
    static const char *const keys[] = {"file", "tint", "atlas", "cells", "font_file", "sheet"};
    const JsonNode *m;
    for (m = json_first(d, v); m != NULL; m = json_next(d, m)) {
        int take = 0;
        size_t k;
        if (m->key != NULL) {
            for (k = 0; k < sizeof keys / sizeof keys[0]; k++) {
                take |= strcmp(m->key, keys[k]) == 0;
            }
        }
        if ((take && m->type == JSON_STRING) || (m->key != NULL && strcmp(m->key, "files") == 0 &&
                                                 m->type == JSON_ARRAY)) {
            const JsonNode *q = m->type == JSON_STRING ? m : json_first(d, m);
            for (; q != NULL; q = m->type == JSON_STRING ? NULL : json_next(d, q)) {
                char nn[PATH_MAX_];
                if (q->type != JSON_STRING || norm(q->str, nn, sizeof nn) != 0 || seen(s, nn)) {
                    continue;
                }
                if (fn != NULL) {
                    fn(ctx, nn);
                }
            }
        } else if (m->type == JSON_ARRAY || m->type == JSON_OBJECT) {
            walk(d, m, s, fn, ctx);
        }
    }
}

int pmod_manifest_files(const uint8_t *json, size_t n, void (*fn)(void *ctx, const char *name), void *ctx)
{
    JsonDoc d;
    Seen s;
    int32_t i;
    if (json_parse(&d, json, n, NULL, 0u) != 0) {
        return -1;
    }
    memset(&s, 0, sizeof s);
    if (json_root(&d) != NULL && (json_root(&d)->type == JSON_OBJECT || json_root(&d)->type == JSON_ARRAY)) {
        walk(&d, json_root(&d), &s, fn, ctx);
    }
    json_free(&d);
    for (i = 0; i < s.n; i++) {
        host_free(s.name[i]);
    }
    host_free(s.name);
    host_free(s.h);
    return s.n;
}
