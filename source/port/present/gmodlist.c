/*
 * gmodlist.c - the list of graphics mods and their identities (gmodlist.h; CUSTOM-01, CUSTOM-02,
 * docs/graphics-mods-record.md).  Portable C: <stdlib.h> (qsort), <string.h>, host.h, sha256.h and gmod.h.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "gmodlist.h"
#include "host.h"
#include "sha256.h"

/* ---- small helpers ---------------------------------------------------------------------------------------------- */
static char lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

static char *dup_n(const char *s, size_t k)
{
    char *d = (char *)host_alloc(k + 1u);
    memcpy(d, s, k);
    d[k] = '\0';
    return d;
}

/* the last component of a path (after '/', '\' or ':') */
static const char *base_of(const char *name)
{
    const char *b = name;
    for (; *name != '\0'; name++) {
        if (*name == '/' || *name == '\\' || *name == ':') {
            b = name + 1;
        }
    }
    return b;
}

static void put(char *dst, size_t n, const char *s)
{
    size_t k = strlen(s);
    if (n == 0u) {
        return;
    }
    if (k >= n) {
        k = n - 1u;
    }
    memcpy(dst, s, k);
    dst[k] = '\0';
}

static void cat(char *dst, size_t n, const char *s)
{
    size_t a;
    if (n == 0u) {
        return;
    }
    a = strlen(dst);
    put(dst + a, n - a, s);
}

/* ---- identities (CUSTOM-02) ------------------------------------------------------------------------------------- */
void gmodid_init(GmodId *id)
{
    memset(id, 0, sizeof *id);
    id->sorted = 1;
}

void gmodid_free(GmodId *id)
{
    uint32_t i;
    for (i = 0u; i < id->count; i++) {
        host_free(id->items[i].name);
    }
    host_free(id->items);
    gmodid_init(id);
}

/* appends without checking repeats; takes name (host_alloc) over */
static void append(GmodId *id, char *name, const uint8_t sha[32])
{
    if (id->count == id->cap) {
        uint32_t cap = id->cap != 0u ? id->cap * 2u : 8u;
        GmodIdItem *items = (GmodIdItem *)host_alloc(cap * sizeof *items);
        if (id->count > 0u) {
            memcpy(items, id->items, id->count * sizeof *items);
        }
        host_free(id->items);
        id->items = items;
        id->cap = cap;
    }
    id->items[id->count].name = name;
    memcpy(id->items[id->count].sha, sha, 32u);
    id->count++;
    id->sorted = id->count <= 1u;
}

static int item_cmp(const void *a, const void *b)
{
    const GmodIdItem *x = (const GmodIdItem *)a;
    const GmodIdItem *y = (const GmodIdItem *)b;
    int c = memcmp(x->sha, y->sha, 32u);
    return c != 0 ? c : strcmp(x->name, y->name);
}

void gmodid_sort(GmodId *id)
{
    uint32_t i, k = 0u;
    if (id->sorted) {
        return;
    }
    qsort(id->items, id->count, sizeof id->items[0], item_cmp);
    for (i = 0u; i < id->count; i++) {
        if (k > 0u && item_cmp(&id->items[k - 1u], &id->items[i]) == 0) {
            host_free(id->items[i].name);       /* a repeat */
            continue;
        }
        id->items[k++] = id->items[i];
    }
    id->count = k;
    id->sorted = 1;
}

void gmodid_copy(GmodId *dst, const GmodId *src)
{
    uint32_t i;
    gmodid_free(dst);
    for (i = 0u; i < src->count; i++) {
        append(dst, dup_n(src->items[i].name, strlen(src->items[i].name)), src->items[i].sha);
    }
    gmodid_sort(dst);
}

void gmodid_add(GmodId *id, const char *name, const uint8_t sha[32])
{
    const char *b = base_of(name != NULL ? name : "");
    char *s = dup_n(b, strlen(b));
    char *p;
    for (p = s; *p != '\0'; p++) {
        *p = lower(*p);                         /* ASCII only: other bytes (UTF-8) as they are */
    }
    append(id, s, sha);
}

void gmodid_add_path(GmodId *id, const char *path, const uint8_t sha[32])
{
    const char *b = path != NULL ? path : "";
    char *s = dup_n(b, strlen(b));
    char *p;
    for (p = s; *p != '\0'; p++) {
        *p = *p == '\\' ? '/' : lower(*p);    /* ASCII only: other bytes (UTF-8) as they are */
    }
    append(id, s, sha);
}

void gmodid_add_data(GmodId *id, const char *name, const uint8_t *data, size_t n)
{
    Sha256 c;
    uint8_t sha[32];
    sha256_init(&c);
    if (n > 0u) {
        sha256_update(&c, data, n);
    }
    sha256_final(&c, sha);
    gmodid_add(id, name, sha);
}

void gmodid_of_gmod(GmodId *id, const Gmod *m)
{
    int i;
    for (i = 0; m != NULL && i < m->count; i++) {
        gmodid_add_data(id, m->files[i].name, m->files[i].data, m->files[i].size);
    }
    gmodid_sort(id);
}

/* CUSTOM-03: what an identity's members say the mod is (gmodlist.h) */
int gmodid_kind(const GmodId *id)
{
    uint32_t i;
    int k = 0;
    for (i = 0u; id != NULL && i < id->count; i++) {
        const char *name = id->items[i].name;
        int index = 0;
        int role;
        if (strcmp(name, "manifest.json") == 0) {
            return GMODID_MODERN;              /* a Modern pack's members are its files, whatever their names */
        }
        role = gmod_kind(name, &index);
        k |= role == GMOD_WIN ? GMODID_CIVWIN : role == GMOD_DOS ? GMODID_CIVDOS : 0;
    }
    return k;
}

/* both sorted: every member of a in b */
static int subset_sorted(const GmodId *a, const GmodId *b)
{
    uint32_t i = 0u, j = 0u;
    while (i < a->count) {
        int c;
        if (j >= b->count) {
            return 0;
        }
        c = item_cmp(&a->items[i], &b->items[j]);
        if (c < 0) {
            return 0;
        }
        if (c == 0) {
            i++;
        }
        j++;
    }
    return 1;
}

int gmodid_subset(const GmodId *a, const GmodId *b)
{
    GmodId ca, cb;
    int r;
    if (a->sorted && b->sorted) {
        return subset_sorted(a, b);
    }
    gmodid_init(&ca);
    gmodid_init(&cb);
    gmodid_copy(&ca, a);
    gmodid_copy(&cb, b);
    r = subset_sorted(&ca, &cb);
    gmodid_free(&ca);
    gmodid_free(&cb);
    return r;
}

/* ---- the list (CUSTOM-01) --------------------------------------------------------------------------------------- */
void gmodlist_init(GmodList *l)
{
    memset(l, 0, sizeof *l);
    l->selected = -1;
}

void gmodlist_free(GmodList *l)
{
    uint32_t i;
    for (i = 0u; i < l->count; i++) {
        host_free(l->entries[i].path);
        gmodid_free(&l->entries[i].id);
    }
    host_free(l->entries);
    gmodlist_init(l);
}

/* a new entry at the end (path copied, identity empty) */
static GmodEntry *grow(GmodList *l, const char *path)
{
    GmodEntry *e;
    if (l->count == l->cap) {
        uint32_t cap = l->cap != 0u ? l->cap * 2u : 4u;
        GmodEntry *entries = (GmodEntry *)host_alloc(cap * sizeof *entries);
        if (l->count > 0u) {
            memcpy(entries, l->entries, l->count * sizeof *entries);
        }
        host_free(l->entries);
        l->entries = entries;
        l->cap = cap;
    }
    e = &l->entries[l->count++];
    e->path = dup_n(path, strlen(path));
    gmodid_init(&e->id);
    return e;
}

void gmodlist_copy(GmodList *dst, const GmodList *src)
{
    uint32_t i;
    gmodlist_free(dst);
    for (i = 0u; i < src->count; i++) {
        gmodid_copy(&grow(dst, src->entries[i].path)->id, &src->entries[i].id);
    }
    dst->selected = src->selected;
}

void gmodlist_entry_name(const char *path, char *out, size_t n)
{
    size_t k = path != NULL ? strlen(path) : 0u, a;
    if (out == NULL || n == 0u) {
        return;
    }
    while (k > 0u && (path[k - 1u] == '/' || path[k - 1u] == '\\')) {
        k--;
    }
    a = k;
    while (a > 0u && path[a - 1u] != '/' && path[a - 1u] != '\\' && path[a - 1u] != ':') {
        a--;
    }
    if (k - a >= n) {
        k = a + n - 1u;
    }
    if (k > a) {
        memcpy(out, path + a, k - a);
    }
    out[k - a] = '\0';
}

int gmodlist_find(const GmodList *l, const GmodId *id)
{
    GmodId c;
    uint32_t i;
    int r = -1;
    if (id->count == 0u) {
        return -1;                              /* an empty identity is never a duplicate */
    }
    gmodid_init(&c);
    gmodid_copy(&c, id);
    for (i = 0u; i < l->count && r < 0; i++) {
        if (subset_sorted(&c, &l->entries[i].id)) {
            r = (int)i;
        }
    }
    gmodid_free(&c);
    return r;
}

/* path's length without trailing separators */
static size_t path_len(const char *p)
{
    size_t k = strlen(p);
    while (k > 0u && (p[k - 1u] == '/' || p[k - 1u] == '\\')) {
        k--;
    }
    return k;
}

static int path_eq(const char *a, const char *b)
{
    size_t ka = path_len(a), kb = path_len(b), i;
    if (ka != kb) {
        return 0;
    }
    for (i = 0u; i < ka; i++) {
        char x = a[i] == '/' ? '\\' : lower(a[i]);
        char y = b[i] == '/' ? '\\' : lower(b[i]);
        if (x != y) {
            return 0;
        }
    }
    return 1;
}

int gmodlist_index_of_path(const GmodList *l, const char *path)
{
    uint32_t i;
    for (i = 0u; path != NULL && i < l->count; i++) {
        if (path_eq(l->entries[i].path, path)) {
            return (int)i;
        }
    }
    return -1;
}

int gmodlist_add(GmodList *l, const char *path, const GmodId *id, char *err, size_t n)
{
    int dup;
    if (path == NULL || path[0] == '\0') {
        if (err != NULL) {
            put(err, n, "The mod's path is empty.");
        }
        return -1;
    }
    dup = id != NULL ? gmodlist_find(l, id) : -1;
    if (dup >= 0) {
        char name[260];
        gmodlist_entry_name(l->entries[dup].path, name, sizeof name);
        if (err != NULL) {
            put(err, n, "This mod is already in the list as ");
            cat(err, n, name);
            cat(err, n, ".");
        }
        return -1;
    }
    {
        GmodEntry *e = grow(l, path);
        if (id != NULL) {
            gmodid_copy(&e->id, id);
        }
    }
    return (int)l->count - 1;
}

int gmodlist_remove(GmodList *l, int i)
{
    if (i < 0 || (uint32_t)i >= l->count) {
        return -1;
    }
    host_free(l->entries[i].path);
    gmodid_free(&l->entries[i].id);
    memmove(&l->entries[i], &l->entries[i + 1], (l->count - (uint32_t)i - 1u) * sizeof l->entries[0]);
    l->count--;
    if (l->selected == i) {
        l->selected = -1;
    } else if (l->selected > i) {
        l->selected--;
    }
    return 0;
}

int gmodlist_select(GmodList *l, int i)
{
    if (i < -1 || (i >= 0 && (uint32_t)i >= l->count)) {
        return -1;
    }
    l->selected = i;
    return 0;
}

const GmodEntry *gmodlist_selected(const GmodList *l)
{
    return l->selected >= 0 && (uint32_t)l->selected < l->count ? &l->entries[l->selected] : NULL;
}

int gmodlist_set_id(GmodList *l, int i, const GmodId *id)
{
    if (i < 0 || (uint32_t)i >= l->count) {
        return -1;
    }
    gmodid_copy(&l->entries[i].id, id);
    return 0;
}

int gmodlist_migrate(GmodList *l, int present, const char *old_path, const GmodId *id)
{
    int i;
    if (present || l->count != 0u || old_path == NULL || old_path[0] == '\0') {
        return 0;
    }
    i = gmodlist_add(l, old_path, id, NULL, 0u);
    return i >= 0 && gmodlist_select(l, i) == 0 ? 1 : 0;
}

/* ---- the file --------------------------------------------------------------------------------------------------- */
typedef struct Text {
    char *b;
    uint32_t len, cap;
} Text;

static void text_add(Text *t, const char *s, size_t k)
{
    if (t->len + k + 1u > t->cap) {
        uint32_t cap = t->cap != 0u ? t->cap : 256u;
        char *b;
        while (t->len + k + 1u > cap) {
            cap *= 2u;
        }
        b = (char *)host_alloc(cap);
        if (t->len > 0u) {
            memcpy(b, t->b, t->len);
        }
        host_free(t->b);
        t->b = b;
        t->cap = cap;
    }
    memcpy(t->b + t->len, s, k);
    t->len += (uint32_t)k;
    t->b[t->len] = '\0';
}

static void text_str(Text *t, const char *s)
{
    text_add(t, s, strlen(s));
}

char *gmodlist_format(const GmodList *l, uint32_t *len)
{
    static const char hex[] = "0123456789abcdef";
    Text t = {NULL, 0u, 0u};
    char num[12];
    uint32_t i, k, v;
    int p;
    text_str(&t, "# civ64 graphics mods (CUSTOM-01, docs/graphics-mods-record.md), written by civ64: selected= the "
                 "entry used (1..; 0 none),\r\n# one mod= line per entry and its identity's file= lines (SHA-256, "
                 "name) after it\r\nversion=1\r\nselected=");
    v = l->selected >= 0 && (uint32_t)l->selected < l->count ? (uint32_t)l->selected + 1u : 0u;
    p = 11;
    num[p] = '\0';
    do {
        num[--p] = (char)('0' + (int)(v % 10u));
        v /= 10u;
    } while (v != 0u && p > 0);
    text_str(&t, num + p);
    text_str(&t, "\r\n");
    for (i = 0u; i < l->count; i++) {
        text_str(&t, "mod=");
        text_str(&t, l->entries[i].path);
        text_str(&t, "\r\n");
        for (k = 0u; k < l->entries[i].id.count; k++) {
            const GmodIdItem *it = &l->entries[i].id.items[k];
            char h[65];
            int j;
            for (j = 0; j < 32; j++) {
                h[2 * j] = hex[it->sha[j] >> 4];
                h[2 * j + 1] = hex[it->sha[j] & 15u];
            }
            h[64] = '\0';
            text_str(&t, "file=");
            text_str(&t, h);
            text_str(&t, " ");
            text_str(&t, it->name);
            text_str(&t, "\r\n");
        }
    }
    *len = t.len;
    return t.b;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* one line s[0..k) (without its end) into l; *sel the selected= value (0 none) */
static void parse_line(GmodList *l, const char *s, size_t k, uint32_t *sel)
{
    const char *eq = (const char *)memchr(s, '=', k);
    size_t kl = eq != NULL ? (size_t)(eq - s) : 0u;
    const char *v = eq != NULL ? eq + 1 : NULL;
    size_t vl = eq != NULL ? k - kl - 1u : 0u;
    if (eq == NULL || s[0] == '#') {
        return;
    }
    if (kl == 8u && memcmp(s, "selected", 8u) == 0) {
        uint32_t x = 0u;
        size_t i;
        for (i = 0u; i < vl; i++) {
            if (v[i] < '0' || v[i] > '9' || x > 100000000u) {
                return;
            }
            x = x * 10u + (uint32_t)(v[i] - '0');
        }
        *sel = vl > 0u ? x : 0u;
    } else if (kl == 3u && memcmp(s, "mod", 3u) == 0) {
        if (vl > 0u) {
            char *p = dup_n(v, vl);             /* grow copies a terminated path */
            (void)grow(l, p);
            host_free(p);
        }
    } else if (kl == 4u && memcmp(s, "file", 4u) == 0 && l->count > 0u && vl > 65u && v[64] == ' ') {
        uint8_t sha[32];
        char *name;
        int j;
        for (j = 0; j < 32; j++) {
            int a = hexval(v[2 * j]), b = hexval(v[2 * j + 1]);
            if (a < 0 || b < 0) {
                return;
            }
            sha[j] = (uint8_t)(a * 16 + b);
        }
        name = dup_n(v + 65, vl - 65u);
        gmodid_add(&l->entries[l->count - 1u].id, name, sha);
        host_free(name);
    }
}

void gmodlist_parse(GmodList *l, const char *text, size_t len)
{
    size_t i, start = 0u;
    uint32_t sel = 0u, e;
    gmodlist_free(l);
    if (text == NULL) {
        return;
    }
    if (len >= 3u && (unsigned char)text[0] == 0xEFu && (unsigned char)text[1] == 0xBBu &&
        (unsigned char)text[2] == 0xBFu) {
        start = 3u;                             /* a byte-order mark */
    }
    for (i = start; i <= len; i++) {
        if (i == len || text[i] == '\n') {
            size_t end = i;
            if (end > start && text[end - 1u] == '\r') {
                end--;
            }
            if (end > start) {
                parse_line(l, text + start, end - start, &sel);
            }
            start = i + 1u;
        }
    }
    for (e = 0u; e < l->count; e++) {
        gmodid_sort(&l->entries[e].id);
    }
    l->selected = sel >= 1u && sel <= l->count ? (int)sel - 1 : -1;
}
