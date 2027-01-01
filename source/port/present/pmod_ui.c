/*
 * pmod_ui.c - MODERN-03c: the Modern pack's interface kinds (docs/modern-pack-format.md "glyphs", "chrome, cursors,
 * exe", "rules"; docs/modern-provenance-design.md 5): the glyphs of every face the screen's GLYPH words name (an image
 * atlas, or a font file the host rasterises), the window chrome's nine-slice images per CHROME element, civ.exe's
 * icon over the ICON element, the rules on any recorded provenance and window class, and the cursors (the game's
 * cursor replaced through the host, with frames and hot spot).  Portable C.
 *
 * P0: pmod_ui_on_present runs inside the observer's guard (the font cells and the window list are read there through
 * w16q_* only); every other function reads only this module's copies, the compositor's mirror (pmod_mirror_*) and the
 * pack, and writes nothing but its own caches.  Nothing is kept while Modern is off (pmod_ui_reset).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "json.h"
#include "pmod.h"
#include "pmod_int.h"
#include "prov.h"
#include "w16_obs.h"

/* ---- the glyph cells of the faces (filled inside the guard) -------------------------------------------------- */
#define FACES 64
static struct {
    uint8_t known;
    int32_t height, ascent;
    uint16_t res_id;
    uint8_t cw[256];
} g_face[FACES];

/* ---- the windows under the screen, topmost first (window_class rules) ------------------------------------------ */
typedef struct Wnd {
    int32_t l, t, r, b;
    char cls[40];
    uint16_t hwnd;              /* DISPLAY-69: the window (0: a test's) */
} Wnd;
static Wnd *g_wnd;
static int32_t g_nwnd, g_capwnd;
static Wnd *g_owd;                  /* MODERN-15: the list read before, to see whether it changed */
static int32_t g_capowd;
static int g_wnd_test;              /* MODERN-22: windows a test set (pmod_test_window), kept until it clears them */
static uint32_t g_ui_gen;           /* MODERN-15: pmod_ui_gen */
static uint32_t g_ui_fgen;          /* MODERN-27: pmod_ui_face_gen (a face's cells, the tests' windows) */
/* MODERN-27: the screen rectangles where the topmost window (its rectangle and class) differs since the last
 * pmod_ui_wchg_take: the windows of one list without their like in the other (WCHG_MAX, else all) */
#define WCHG_MAX 16
static PresentRect g_wchg[WCHG_MAX];
static int g_nwchg;
static int g_wchg_all;
static int8_t *g_fm;                /* MODERN-15: per (glyph entry, face) face_match's answer + 1, 0 not asked */
static int32_t g_nfm;
static uint32_t g_fm_gen;

/* ---- per glyph entry: its cells (atlas) or its font (font_file) ---------------------------------------------- */
typedef struct Cell {
    int32_t x, y, w, h;         /* the atlas's rectangle (w 0: none) */
    int32_t cw, ch;             /* the original cell (0: the face's) */
    uint8_t own;                /* MODERN-17: drawn in its own colours (a picture: the gold coin), not the text's */
} Cell;
typedef struct GlyphState {
    int state;                  /* 0 not read, 1 read, -1 unusable */
    Cell *cell;                 /* 256 */
    uint8_t *font;              /* font_file's bytes */
    size_t font_len;
} GlyphState;
static GlyphState *g_gs;
static int32_t g_ngs;

/* rasterised glyphs (font_file): (entry, face, char) -> coverage at the entry's scale */
typedef struct Ras {
    uint32_t key;               /* entry << 16 | face << 8 | char, + 1 (0 empty) */
    int32_t w, h;
    uint8_t *a;                 /* NULL: the rasteriser refused it */
} Ras;
static Ras *g_ras;
static uint32_t g_nras, g_capras;

static PmodRaster g_raster;
static void *g_raster_ctx;
static PmodCursorHook g_cursor_hook;

/* ---- chrome extents (per mirror generation) -------------------------------------------------------------------- */
typedef struct Ext {
    uint32_t key;               /* element << 24 ^ origin hash, + 1 */
    int32_t ox, oy, w, h;
    uint32_t element;
} Ext;
#define EXT_N 4096
static PM_TLS Ext *g_ext;           /* MODERN-24: per thread (each band's own; the main thread's freed with the pack) */
static PM_TLS uint32_t g_ext_gen;
static int32_t g_chrome_of[W16_CHROME_COUNT];
static int32_t g_icon_entry = -2;   /* the exe entry drawn over the ICON element, -1 none, -2 not looked up */
static int g_chrome_mapped;

/* ---- cursors -------------------------------------------------------------------------------------------------- */
static int g_cur_predef;
static uint16_t g_cur_id;
static int g_cur_known;
static int32_t g_cur_entry = -1;
static int32_t g_cur_file = -1;
static uint64_t g_cur_next = UINT64_MAX;

void present_modern_set_rasteriser(PmodRaster fn, void *ctx)
{
    g_raster = fn;
    g_raster_ctx = ctx;
}

void present_modern_set_cursor_hook(PmodCursorHook fn)
{
    g_cursor_hook = fn;
}

void pmod_ui_reset(void)
{
    int32_t i;
    for (i = 0; i < g_ngs; i++) {
        host_free(g_gs[i].cell);
        host_free(g_gs[i].font);
    }
    host_free(g_gs);
    g_gs = NULL;
    g_ngs = 0;
    for (i = 0; i < (int32_t)g_capras; i++) {
        host_free(g_ras[i].a);
    }
    host_free(g_ras);
    g_ras = NULL;
    g_nras = g_capras = 0u;
    host_free(g_ext);
    g_ext = NULL;
    host_free(g_wnd);
    g_wnd = NULL;
    g_nwnd = g_capwnd = 0;
    host_free(g_owd);
    g_owd = NULL;
    g_capowd = 0;
    host_free(g_fm);
    g_fm = NULL;
    g_nfm = 0;
    g_ui_gen++;
    g_chrome_mapped = 0;
    g_icon_entry = -2;
    g_cur_entry = -1;
    g_cur_file = -1;
    g_cur_next = UINT64_MAX;
}

#if CIV_OBSERVER
/* MODERN-27: a window list's change: where the topmost window at a pixel (its rectangle and class) may differ.  Each
 * window of one list is matched with the first unmatched window of the other with the same rectangle and class; the
 * unmatched ones' rectangles are the region (a pixel outside them has the same windows over it, in the same order,
 * when the matched ones keep their order: else every pixel) */
static int wnd_same(const Wnd *a, const Wnd *b)
{
    return a->l == b->l && a->t == b->t && a->r == b->r && a->b == b->b && strcmp(a->cls, b->cls) == 0;
}

static void wchg_add(const Wnd *w)
{
    PresentRect r;
    int i;
    r.l = w->l;
    r.t = w->t;
    r.r = w->r;
    r.b = w->b;
    if (r.r <= r.l || r.b <= r.t) {
        return;
    }
    for (i = 0; i < g_nwchg; i++) {
        if (memcmp(&g_wchg[i], &r, sizeof r) == 0) {
            return;
        }
    }
    if (g_nwchg == WCHG_MAX) {
        g_wchg_all = 1;
        return;
    }
    g_wchg[g_nwchg++] = r;
}

static void wchg_note(const Wnd *o, int32_t no, const Wnd *n, int32_t nn)
{
    uint8_t mo[256];
    int32_t last = -1;
    int32_t i;
    int32_t j;
    if (no > 256 || nn > 256) {
        g_wchg_all = 1;
        return;
    }
    memset(mo, 0, sizeof mo);
    for (j = 0; j < nn; j++) {
        for (i = 0; i < no && (mo[i] || !wnd_same(&o[i], &n[j])); i++) {
        }
        if (i == no) {
            wchg_add(&n[j]);                /* a new window (or moved, or of another class) */
            continue;
        }
        mo[i] = 1u;
        if (i < last) {
            g_wchg_all = 1;                 /* the matched windows' order changed */
        }
        last = i;
    }
    for (i = 0; i < no; i++) {
        if (!mo[i]) {
            wchg_add(&o[i]);                /* gone (or moved) */
        }
    }
}

#endif

int pmod_ui_wchg_take(PresentRect *r, int max)
{
    int n = g_wchg_all || g_nwchg > max ? -1 : g_nwchg;
    int i;
    for (i = 0; i < n; i++) {
        r[i] = g_wchg[i];
    }
    g_nwchg = 0;
    g_wchg_all = 0;
    return n;
}

uint32_t pmod_ui_face_gen(void)
{
    return g_ui_fgen;
}

/* ---- inside the guard ------------------------------------------------------------------------------------------ */
#if CIV_OBSERVER
static void wnd_add(uint16_t h, int depth)
{
    W16qWnd q;
    uint16_t c;
    if (depth > 16 || w16q_wnd(h, &q) != 1 || !q.shown) {
        return;
    }
    for (c = w16q_wnd_first(h); c != 0u; c = w16q_wnd_next(c)) {
        wnd_add(c, depth + 1);              /* the children lie over their parent */
    }
    if (g_nwnd == g_capwnd) {
        int32_t cap = g_capwnd != 0 ? 2 * g_capwnd : 32;
        Wnd *m = (Wnd *)host_alloc((size_t)cap * sizeof(Wnd));
        if (g_wnd != NULL) {
            memcpy(m, g_wnd, (size_t)g_nwnd * sizeof(Wnd));
            host_free(g_wnd);
        }
        g_wnd = m;
        g_capwnd = cap;
    }
    if (q.frameless) {
        /* MODERN-18 (NW-09d, OS native windows): the back end draws its frame and caption; on the screen they show the
         * windows below (the map), so the window holds only its body there: a cover or a window class rule of the
         * window never reaches the map around it (the grey band under Status, the classic patch above it) */
        q.wr = q.body;
    }
    g_wnd[g_nwnd].l = q.wr.l;
    g_wnd[g_nwnd].t = q.wr.t;
    g_wnd[g_nwnd].r = q.wr.r;
    g_wnd[g_nwnd].b = q.wr.b;
    memcpy(g_wnd[g_nwnd].cls, q.cls, sizeof q.cls);
    g_wnd[g_nwnd].cls[sizeof g_wnd[g_nwnd].cls - 1u] = '\0';
    g_wnd[g_nwnd].hwnd = h;
    g_nwnd++;
}
#endif

void pmod_ui_on_present(void)
{
#if CIV_OBSERVER
    const PmodPack *pk = pmod_pack();
    uint32_t f;
    if (pk == NULL) {
        return;
    }
    if (pk->nglyphs > 0) {
        for (f = 0u; f < FACES; f++) {
            int32_t cw;
            int32_t h;
            int32_t a;
            uint16_t res;
            uint32_t c;
            if (g_face[f].known || w16q_font_prov_cell(f, 0u, &cw, &h, &a, &res) != 1) {
                continue;
            }
            g_face[f].height = h;
            g_face[f].ascent = a;
            g_face[f].res_id = res;
            for (c = 0u; c < 256u; c++) {
                g_face[f].cw[c] = w16q_font_prov_cell(f, (uint8_t)c, &cw, &h, &a, &res) == 1 && cw > 0 && cw < 256
                                      ? (uint8_t)cw
                                      : 0u;
            }
            g_face[f].known = 1u;
            g_ui_gen++;                     /* MODERN-15 */
            g_ui_fgen++;                    /* MODERN-27 */
        }
    }
    if ((pk->nrules > 0 || pk->any_cover) && !g_wnd_test) {
        int32_t i;
        int32_t on = g_nwnd;
        int same;
        int any = pk->any_cover != 0u;      /* MODERN-13: a cover stays inside its own window (pmod_ui_window_at) */
        for (i = 0; i < pk->nrules; i++) {
            any |= pk->rules[i].window_class[0] != '\0';
        }
        if (on > g_capowd) {
            host_free(g_owd);
            g_capowd = g_capwnd;
            g_owd = (Wnd *)host_alloc((size_t)g_capowd * sizeof(Wnd));
        }
        if (on > 0) {
            memcpy(g_owd, g_wnd, (size_t)on * sizeof(Wnd));
        }
        g_nwnd = 0;
        if (any) {
            uint16_t d = w16q_desktop();
            uint16_t c;
            for (c = d != 0u ? w16q_wnd_first(d) : 0u; c != 0u; c = w16q_wnd_next(c)) {
                wnd_add(c, 0);
            }
        }
        same = g_nwnd == on;
        for (i = 0; same && i < on; i++) {
            same = g_owd[i].l == g_wnd[i].l && g_owd[i].t == g_wnd[i].t && g_owd[i].r == g_wnd[i].r &&
                   g_owd[i].b == g_wnd[i].b && strcmp(g_owd[i].cls, g_wnd[i].cls) == 0;
        }
        if (!same) {
            g_ui_gen++;                     /* MODERN-15: the windows changed */
            wchg_note(g_owd, on, g_wnd, g_nwnd);   /* MODERN-27: where */
        }
    }
#endif
}

/* MODERN-57 (the mod kit): a face's FONT resource id, -1 when unknown */
int pmod_ui_face_res(uint32_t face)
{
    return face < FACES && g_face[face].known ? (int)g_face[face].res_id : -1;
}

void pmod_test_face(uint32_t face, int32_t height, int32_t ascent, uint16_t res_id, const uint8_t cw[256])
{
    if (face < FACES) {
        g_ui_gen++;
        g_ui_fgen++;                        /* MODERN-27 */
        g_face[face].known = 1u;
        g_face[face].height = height;
        g_face[face].ascent = ascent;
        g_face[face].res_id = res_id;
        memcpy(g_face[face].cw, cw, 256u);
    }
}

void pmod_test_window(int32_t l, int32_t t, int32_t r, int32_t b, const char *cls)
{
    g_ui_gen++;
    g_ui_fgen++;                            /* MODERN-27: a test's windows forget every pixel as before */
    g_wnd_test = cls != NULL;               /* MODERN-22: kept over the presents until cleared */
    if (cls == NULL) {
        g_nwnd = 0;
        return;
    }
    if (g_nwnd == g_capwnd) {
        int32_t cap = g_capwnd != 0 ? 2 * g_capwnd : 32;
        Wnd *m = (Wnd *)host_alloc((size_t)cap * sizeof(Wnd));
        if (g_wnd != NULL) {
            memcpy(m, g_wnd, (size_t)g_nwnd * sizeof(Wnd));
            host_free(g_wnd);
        }
        g_wnd = m;
        g_capwnd = cap;
    }
    g_wnd[g_nwnd].l = l;
    g_wnd[g_nwnd].t = t;
    g_wnd[g_nwnd].r = r;
    g_wnd[g_nwnd].b = b;
    snprintf(g_wnd[g_nwnd].cls, sizeof g_wnd[g_nwnd].cls, "%s", cls);
    g_wnd[g_nwnd].hwnd = 0u;                /* DISPLAY-69 */
    g_nwnd++;
}

uint32_t pmod_ui_gen(void)
{
    return g_ui_gen;
}

/* ---- glyphs --------------------------------------------------------------------------------------------------- */
/* the face names of docs/modern-pack-format.md: "*", "system" (id 0), "chrome" (63), "face/<id>" (the provenance id),
 * "civfonts/<id>" (the face's FONT resource id) */
static int face_match(const char *name, uint32_t face)
{
    long n;
    char *end = NULL;
    if (strcmp(name, "*") == 0) {
        return 1;
    }
    if (strcmp(name, "system") == 0) {
        return face == 0u;
    }
    if (strcmp(name, "chrome") == 0) {
        return face == (uint32_t)W16_PROV_FACE_CHROME;
    }
    if (strncmp(name, "face/", 5u) == 0) {
        n = strtol(name + 5, &end, 10);
        return end != name + 5 && *end == '\0' && n == (long)face;
    }
    if (strncmp(name, "civfonts/", 9u) == 0) {
        n = strtol(name + 9, &end, 10);
        return end != name + 9 && *end == '\0' && face < FACES && g_face[face].known && face != 0u &&
               n == (long)g_face[face].res_id;
    }
    return 0;
}

/* MODERN-15: face_match of glyph entry gi once per face (the faces' cells change with pmod_ui_gen): the names were
 * parsed for every glyph pixel, a sixth of a compose of text */
static int face_is(const PmodPack *pk, int32_t gi, uint32_t face)
{
    int8_t *e;
    if (g_fm == NULL || g_nfm != pk->nglyphs || g_fm_gen != g_ui_gen) {
        host_free(g_fm);
        g_nfm = pk->nglyphs;
        g_fm = (int8_t *)host_alloc((size_t)(g_nfm > 0 ? g_nfm : 1) * FACES);
        memset(g_fm, 0, (size_t)(g_nfm > 0 ? g_nfm : 1) * FACES);
        g_fm_gen = g_ui_gen;
    }
    e = &g_fm[(size_t)gi * FACES + face];
    if (*e == 0) {
        *e = (int8_t)(face_match(pk->glyphs[gi].face, face) ? 2 : 1);
    }
    return *e == 2;
}

static void gs_ensure(const PmodPack *pk)
{
    if (g_ngs != pk->nglyphs) {
        int32_t i;
        for (i = 0; i < g_ngs; i++) {
            host_free(g_gs[i].cell);
            host_free(g_gs[i].font);
        }
        host_free(g_gs);
        g_ngs = pk->nglyphs;
        g_gs = g_ngs > 0 ? (GlyphState *)host_alloc((size_t)g_ngs * sizeof(GlyphState)) : NULL;
        if (g_gs != NULL) {
            memset(g_gs, 0, (size_t)g_ngs * sizeof(GlyphState));
        }
    }
}

/* the cells file (or none): {"glyphs": [{"char", "x", "y", "w", "h", "cw"?, "ch"?}]}; an atlas without cells is a
 * 16 x 16 grid of the 256 characters */
static void cells_read(const PmodGlyph *gl, GlyphState *s)
{
    uint8_t *data = NULL;
    size_t len = 0u;
    JsonDoc d;
    const JsonNode *v;
    PmodImg im;
    s->cell = (Cell *)host_alloc(256u * sizeof(Cell));
    memset(s->cell, 0, 256u * sizeof(Cell));
    s->state = -1;
    if (gl->atlas >= 0 && gl->cells < 0) {
        int c;
        if (pmod_img_get(gl->atlas, &im) != 0) {
            return;
        }
        for (c = 0; c < 256; c++) {
            s->cell[c].x = (c % 16) * im.w / 16;
            s->cell[c].y = (c / 16) * im.h / 16;
            s->cell[c].w = im.w / 16;
            s->cell[c].h = im.h / 16;
        }
        s->state = 1;
        return;
    }
    if (gl->cells < 0 || pmod_file_bytes(gl->cells, &data, &len) != 0) {
        return;
    }
    if (json_parse(&d, data, len, NULL, 0u) != 0) {
        host_free(data);
        pmod_pack_note("glyphs: a cells file is not valid JSON (that atlas is not drawn)");
        return;
    }
    host_free(data);
    for (v = json_first(&d, json_get(&d, json_root(&d), "glyphs")); v != NULL; v = json_next(&d, v)) {
        double c = json_num(json_get(&d, v, "char"), -1.0);
        Cell *e;
        if (c < 0.0 || c > 255.0) {
            continue;
        }
        e = &s->cell[(int)c];
        e->x = (int32_t)json_num(json_get(&d, v, "x"), 0.0);
        e->y = (int32_t)json_num(json_get(&d, v, "y"), 0.0);
        e->w = (int32_t)json_num(json_get(&d, v, "w"), 0.0);
        e->h = (int32_t)json_num(json_get(&d, v, "h"), 0.0);
        e->cw = (int32_t)json_num(json_get(&d, v, "cw"), 0.0);
        e->ch = (int32_t)json_num(json_get(&d, v, "ch"), 0.0);
        e->own = json_num(json_get(&d, v, "own"), 0.0) != 0.0 ? 1u : 0u;
        if (e->w <= 0 || e->h <= 0) {
            e->w = 0;
        }
    }
    json_free(&d);
    s->state = 1;
}

static const Ras *ras_get(const PmodGlyph *gl, GlyphState *s, int32_t gi, uint32_t face, uint8_t ch, int32_t cw,
                          int32_t chh)
{
    uint32_t key = (((uint32_t)gi << 16) | (face << 8) | ch) + 1u;
    uint32_t h;
    int32_t scale = gl->scale > 0 ? gl->scale : 4;
    Ras *r;
    if (g_raster == NULL) {
        return NULL;
    }
    if (s->font == NULL && s->state == 0) {
        s->state = pmod_file_bytes(gl->font_file, &s->font, &s->font_len) == 0 ? 1 : -1;
    }
    if (s->font == NULL) {
        return NULL;
    }
    if (2u * (g_nras + 1u) > g_capras) {
        uint32_t cap = g_capras != 0u ? 2u * g_capras : 512u;
        Ras *m = (Ras *)host_alloc((size_t)cap * sizeof(Ras));
        uint32_t i;
        memset(m, 0, (size_t)cap * sizeof(Ras));
        for (i = 0u; i < g_capras; i++) {
            if (g_ras[i].key != 0u) {
                for (h = (g_ras[i].key * 2654435761u) & (cap - 1u); m[h].key != 0u; h = (h + 1u) & (cap - 1u)) {
                }
                m[h] = g_ras[i];
            }
        }
        host_free(g_ras);
        g_ras = m;
        g_capras = cap;
    }
    for (h = (key * 2654435761u) & (g_capras - 1u); g_ras[h].key != 0u; h = (h + 1u) & (g_capras - 1u)) {
        if (g_ras[h].key == key) {
            return g_ras[h].a != NULL ? &g_ras[h] : NULL;
        }
    }
    r = &g_ras[h];
    r->key = key;
    r->w = cw * scale;
    r->h = chh * scale;
    r->a = (uint8_t *)host_alloc((size_t)r->w * (size_t)r->h);
    memset(r->a, 0, (size_t)r->w * (size_t)r->h);
    g_nras++;
    if (g_raster(g_raster_ctx, s->font, s->font_len, gl->family, gl->weight, ch, r->w, r->h,
                 g_face[face].ascent * scale, r->a) != 0) {
        host_free(r->a);
        r->a = NULL;
        return NULL;
    }
    return r;
}

/* MODERN-24: ras_get's entry copied (its coverage stays until pmod_ui_reset); while the bands run (pmod_par) under the
 * lock, as the table may grow */
static int ras_copy(const PmodGlyph *gl, GlyphState *s, int32_t gi, uint32_t face, uint8_t ch, int32_t cw, int32_t chh,
                    Ras *out)
{
    const Ras *r;
    if (pmod_par) {
        host_par_lock(PM_LK_UI);
    }
    r = ras_get(gl, s, gi, face, ch, cw, chh);
    if (r != NULL) {
        *out = *r;
    }
    if (pmod_par) {
        host_par_unlock(PM_LK_UI);
    }
    return r != NULL;
}

static void chrome_map(const PmodPack *pk);

/* MODERN-24: before a compose's bands run on several threads: what pmod_ui_glyph, pmod_ui_glyph_own and pmod_ui_chrome
 * would fill at their first use (the glyph entries' states and cells, the faces' answers, the chrome's entries), so the
 * bands only read them */
void pmod_ui_par_prep(const PmodPack *pk)
{
    int32_t gi;
    uint32_t face;
    if (pk == NULL) {
        return;
    }
    if (!g_chrome_mapped) {
        chrome_map(pk);
    }
    if (pk->nglyphs <= 0) {
        return;
    }
    gs_ensure(pk);
    for (gi = 0; gi < pk->nglyphs; gi++) {
        for (face = 0u; face < FACES; face++) {
            (void)face_is(pk, gi, face);
        }
        if (pk->glyphs[gi].atlas >= 0 && g_gs[gi].state == 0) {
            cells_read(&pk->glyphs[gi], &g_gs[gi]);
        }
    }
}

int pmod_ui_glyph(const PmodPack *pk, uint32_t w, double gx, double gy, double fp, uint32_t *art)
{
    uint32_t face = w16q_prov_glyph_face(w);
    uint8_t ch = (uint8_t)w16q_prov_glyph_char(w);
    int32_t gi;
    int32_t cw;
    int32_t chh;
    if (pk == NULL || pk->nglyphs <= 0 || face >= FACES) {
        return 0;
    }
    gs_ensure(pk);
    for (gi = 0; gi < pk->nglyphs; gi++) {
        const PmodGlyph *gl = &pk->glyphs[gi];
        GlyphState *s = &g_gs[gi];
        if (!face_is(pk, gi, face)) {
            continue;
        }
        cw = g_face[face].known ? g_face[face].cw[ch] : 0;
        chh = g_face[face].known ? g_face[face].height : 0;
        if (gl->atlas >= 0) {
            PmodImg im;
            const Cell *c;
            if (s->state == 0) {
                cells_read(gl, s);
            }
            if (s->state != 1 || (c = &s->cell[ch])->w <= 0 || pmod_img_get(gl->atlas, &im) != 0) {
                continue;
            }
            if (c->cw > 0) {
                cw = c->cw;
            }
            if (c->ch > 0) {
                chh = c->ch;
            }
            if (cw <= 0 || chh <= 0 || gx < 0.0 || gy < 0.0 || gx >= cw || gy >= chh) {
                return gx >= 0.0 && gy >= 0.0 && cw > 0 && chh > 0 ? (*art = 0u, 1) : 0;
            }
            {
                double kx = (double)c->w / cw;
                double ky = (double)c->h / chh;
                double x = c->x + gx * kx;
                double y = c->y + gy * ky;
                uint32_t a;
                /* inside the cell's rectangle only (clamped: no bleeding from the neighbouring cell) */
                x = x < c->x + 0.5 ? c->x + 0.5 : (x > c->x + c->w - 0.5 ? c->x + c->w - 0.5 : x);
                y = y < c->y + 0.5 ? c->y + 0.5 : (y > c->y + c->h - 0.5 ? c->y + c->h - 0.5 : y);
                a = pmod_sample(im.px, im.w, im.h, x, y, fp * kx, fp * ky);
                *art = a;
                return 1;
            }
        }
        if (gl->font_file >= 0) {
            Ras rc;
            const Ras *r = &rc;
            int32_t scale = gl->scale > 0 ? gl->scale : 4;
            if (cw <= 0 || chh <= 0) {
                continue;
            }
            if (gx < 0.0 || gy < 0.0 || gx >= cw || gy >= chh) {
                *art = 0u;
                return 1;
            }
            if (!ras_copy(gl, s, gi, face, ch, cw, chh, &rc)) {
                continue;
            }
            {
                int32_t x0 = (int32_t)(gx * scale);
                int32_t y0 = (int32_t)(gy * scale);
                int32_t n = (int32_t)(fp * scale + 0.5);
                uint32_t sum = 0u;
                int32_t k = 0;
                int32_t i;
                int32_t j;
                n = n < 1 ? 1 : (n > scale ? scale : n);
                for (j = 0; j < n; j++) {
                    for (i = 0; i < n; i++) {
                        int32_t xx = x0 + i - n / 2;
                        int32_t yy = y0 + j - n / 2;
                        xx = xx < 0 ? 0 : (xx >= r->w ? r->w - 1 : xx);
                        yy = yy < 0 ? 0 : (yy >= r->h ? r->h - 1 : yy);
                        sum += r->a[(size_t)yy * (size_t)r->w + (size_t)xx];
                        k++;
                    }
                }
                *art = ((sum / (uint32_t)k) << 24) | 0xFFFFFFu;
                return 1;
            }
        }
    }
    return 0;
}

int pmod_ui_glyph_own(const PmodPack *pk, uint32_t w)
{
    uint32_t face = w16q_prov_glyph_face(w);
    uint8_t ch = (uint8_t)w16q_prov_glyph_char(w);
    int32_t gi;
    if (pk == NULL || pk->nglyphs <= 0 || face >= FACES) {
        return 0;
    }
    gs_ensure(pk);
    for (gi = 0; gi < pk->nglyphs; gi++) {      /* the entry pmod_ui_glyph draws with */
        const PmodGlyph *gl = &pk->glyphs[gi];
        GlyphState *s = &g_gs[gi];
        PmodImg im;
        if (!face_is(pk, gi, face)) {
            continue;
        }
        if (gl->atlas >= 0) {
            if (s->state == 0) {
                cells_read(gl, s);
            }
            if (s->state != 1 || s->cell[ch].w <= 0 || pmod_img_get(gl->atlas, &im) != 0) {
                continue;
            }
            return s->cell[ch].own;
        }
        if (gl->font_file >= 0) {
            return 0;
        }
    }
    return 0;
}

int pmod_ui_glyph_cell(uint32_t w, int32_t *cw, int32_t *ch)
{
    uint32_t face = w16q_prov_glyph_face(w);
    const PmodPack *pk = pmod_pack();
    int32_t gi;
    uint8_t c = (uint8_t)w16q_prov_glyph_char(w);
    *cw = face < FACES && g_face[face].known ? g_face[face].cw[c] : 0;
    *ch = face < FACES && g_face[face].known ? g_face[face].height : 0;
    if (pk != NULL) {
        gs_ensure(pk);
        for (gi = 0; gi < pk->nglyphs; gi++) {
            if (face < FACES && face_is(pk, gi, face) && pk->glyphs[gi].atlas >= 0) {
                if (g_gs[gi].state == 0) {
                    cells_read(&pk->glyphs[gi], &g_gs[gi]);
                }
                if (g_gs[gi].state == 1 && g_gs[gi].cell[c].w > 0) {
                    *cw = g_gs[gi].cell[c].cw > 0 ? g_gs[gi].cell[c].cw : *cw;
                    *ch = g_gs[gi].cell[c].ch > 0 ? g_gs[gi].cell[c].ch : *ch;
                }
                break;
            }
        }
    }
    return *cw > 0 && *ch > 0;
}

/* ---- chrome ------------------------------------------------------------------------------------------------------ */
static void chrome_map(const PmodPack *pk)
{
    int32_t e;
    int32_t i;
    for (e = 0; e < W16_CHROME_COUNT; e++) {
        const char *nm = w16q_prov_chrome_name((uint32_t)e);
        g_chrome_of[e] = -1;
        for (i = 0; nm != NULL && i < pk->nchrome; i++) {
            if (strcmp(pk->chrome[i].element, nm) == 0 &&
                (g_chrome_of[e] < 0 || pk->chrome[i].e.priority >= pk->chrome[g_chrome_of[e]].e.priority)) {
                g_chrome_of[e] = i;
            }
        }
    }
    g_icon_entry = -1;
    for (i = 0; i < pk->nexe; i++) {
        if (strncmp(pk->exe[i].name, "civ.exe/ICON/", 13u) == 0 ||
            strncmp(pk->exe[i].name, "civ.exe/GROUP_ICON/", 19u) == 0) {
            g_icon_entry = i;
            break;
        }
    }
    g_chrome_mapped = 1;
}

/* MODERN-14: the last screen coordinate (x for dx 1, y for dy 1) of element el's run from (sx, sy), its origin
 * (x0, y0): its words at the matching element coordinates, and text drawn over it (GLYPH words, below NONE) where
 * the element's words go on after the text.  The icon title's text, cut by the screen's left edge, made the column
 * through the first pixel composed end at the first ink, so the whole title took the image's bottom row. */
static int32_t run_end(int32_t sx, int32_t sy, int dx, int dy, uint32_t el, int32_t x0, int32_t y0)
{
    int32_t last = dx != 0 ? sx : sy;
    int32_t i;
    for (i = 1;; i++) {
        int32_t x = sx + dx * i;
        int32_t y = sy + dy * i;
        uint32_t n = pmod_mirror_word(x, y);    /* NONE outside the screen */
        if (w16q_prov_kind(n) == W16_PROV_GLYPH) {
            continue;
        }
        if (w16q_prov_kind(n) != W16_PROV_CHROME || w16q_prov_chrome_element(n) != el ||
            (int32_t)w16q_prov_chrome_x(n) != x - x0 || (int32_t)w16q_prov_chrome_y(n) != y - y0) {
            return last;
        }
        last = dx != 0 ? x : y;
    }
}

/* MODERN-15: the element's first pixel in the screen's raster order, at or before (*sx, *sy) (which holds one): the
 * pixel a whole compose meets first.  The extent is read from there whichever pixel asks first, so a compose that
 * takes some pixels as composed before (the compose's memo) or a part of the screen draws the element as a whole
 * compose does (a column cut by a title bar gave a shorter element when read from below it). */
static void first_px(uint32_t el, int32_t x0, int32_t y0, int32_t *sx, int32_t *sy)
{
    int32_t mw = 0;
    int32_t mh = 0;
    int32_t x;
    int32_t y;
    pmod_mirror_dims(&mw, &mh);
    for (y = y0 > 0 ? y0 : 0; y <= *sy; y++) {
        int32_t xe = y < *sy ? mw : *sx;
        for (x = x0 > 0 ? x0 : 0; x < xe; x++) {
            uint32_t n = pmod_mirror_word(x, y);
            if (w16q_prov_kind(n) == W16_PROV_CHROME && w16q_prov_chrome_element(n) == el &&
                (int32_t)w16q_prov_chrome_x(n) == x - x0 && (int32_t)w16q_prov_chrome_y(n) == y - y0) {
                *sx = x;
                *sy = y;
                return;
            }
        }
    }
}

/* the element's extent from the mirror: the run of its words along the row and the column through its first pixel */
static void extent(uint32_t w, int32_t sx, int32_t sy, int32_t *ox, int32_t *oy, int32_t *ew, int32_t *eh)
{
    uint32_t el = w16q_prov_chrome_element(w);
    int32_t x0 = sx - (int32_t)w16q_prov_chrome_x(w);
    int32_t y0 = sy - (int32_t)w16q_prov_chrome_y(w);
    uint32_t key = ((el << 24) ^ ((uint32_t)x0 * 73856093u) ^ ((uint32_t)y0 * 19349663u)) + 1u;
    uint32_t slot = (key * 2654435761u) >> 20;      /* 12 bits */
    uint32_t gen = pmod_mirror_gen();
    Ext *e;
    if (g_ext == NULL || g_ext_gen != gen) {
        if (g_ext == NULL) {
            g_ext = (Ext *)host_alloc(EXT_N * sizeof(Ext));
        }
        memset(g_ext, 0, EXT_N * sizeof(Ext));
        g_ext_gen = gen;
    }
    e = &g_ext[slot & (EXT_N - 1u)];
    *ox = x0;
    *oy = y0;
    if (e->key == key && e->ox == x0 && e->oy == y0 && e->element == el) {
        *ew = e->w;
        *eh = e->h;
        return;
    }
    first_px(el, x0, y0, &sx, &sy);                 /* MODERN-15 */
    *ew = run_end(sx, sy, 1, 0, el, x0, y0) - x0 + 1;
    *eh = run_end(sx, sy, 0, 1, el, x0, y0) - y0 + 1;
    e->key = key;
    e->element = el;
    e->ox = x0;
    e->oy = y0;
    e->w = *ew;
    e->h = *eh;
}

/* one axis of a nine-slice: logical position X (with its fraction) in an element of W logical pixels, at k image
 * pixels per logical pixel, slices a (start) and b (end) of an image of n pixels: the image coordinate */
double pmod_nine(double X, int32_t W, double k, int32_t a, int32_t b, int32_t n)
{
    double pos = X * k;
    double tot = (double)W * k;
    if (a < 0 || b < 0 || a + b >= n) {
        a = b = 0;
    }
    if (a + b == 0) {
        return tot > 0.0 ? pos / tot * n : 0.0;
    }
    if (tot <= (double)(a + b)) {                 /* smaller than its corners: the corners shrink alike */
        return pos < tot * a / (double)(a + b) ? pos * a / (tot * a / (a + b)) : n - (tot - pos) * b / (tot * b / (a + b));
    }
    if (pos < (double)a) {
        return pos;
    }
    if (tot - pos <= (double)b) {
        return (double)n - (tot - pos);
    }
    return a + (pos - a) / (tot - a - b) * (double)(n - a - b);
}

uint32_t pmod_ui_chrome(const PmodPack *pk, uint32_t w, int32_t sx, int32_t sy, uint32_t u, uint32_t v, double fpx,
                        double fpy, int32_t hx, int32_t hy, int *ok, int *blend)
{
    uint32_t el = w16q_prov_chrome_element(w);
    const PmodEntry *en = NULL;
    const int32_t *slice = NULL;
    static const int32_t none[4] = {0, 0, 0, 0};
    int32_t ox;
    int32_t oy;
    int32_t ew;
    int32_t eh;
    int32_t f;
    PmodImg im;
    double kx;
    double ky;
    double X;
    double Y;
    *ok = 0;
    if (!g_chrome_mapped) {
        chrome_map(pk);
    }
    if (el >= W16_CHROME_COUNT) {
        return 0u;
    }
    if (el == W16_CHROME_ICON && g_icon_entry >= 0) {
        en = &pk->exe[g_icon_entry].e;     /* exe: civ.exe's icon, the only civ.exe image the game shows */
        slice = none;
    } else if (g_chrome_of[el] >= 0) {
        en = &pk->chrome[g_chrome_of[el]].e;
        slice = pk->chrome[g_chrome_of[el]].slice;
    } else {
        return 0u;
    }
    f = pmod_frame_at(&en->fr, en->file, pmod_now_ms(), 0u);
    if (pmod_img_get(f, &im) != 0) {
        return 0u;
    }
    extent(w, sx, sy, &ox, &oy, &ew, &eh);
    ky = en->sy > 0.0 ? en->sy : (double)im.h / (double)eh;
    kx = en->sx > 0.0 ? en->sx : (slice[0] + slice[2] > 0 ? ky : (double)im.w / (double)ew);
    X = (double)(sx - ox) + (double)u / 65536.0;
    Y = (double)(sy - oy) + (double)v / 65536.0;
    if (en->fr.n > 1) {
        pmod_anim_note(hx, hy, pmod_next_boundary(&en->fr, pmod_now_ms()));
    }
    *ok = 1;
    *blend = en->blend;
    return pmod_sample_file(f, im.w, im.h, im.px, pmod_nine(X, ew, kx, slice[0], slice[2], im.w),
                            pmod_nine(Y, eh, ky, slice[1], slice[3], im.h), fpx * kx, fpy * ky);
}

/* ---- rules ------------------------------------------------------------------------------------------------------- */
/* DISPLAY-69 (pmod_int.h pmod_ui_window_hole): while the Modern compose's hole pass runs, its patched points (fn) lie
 * in the map window (g_hole_wi), whatever window's core rectangle covers them: the canvas shows that window elsewhere
 * (a float) and the map there, so a cover crossing the hole's edge keeps one window */
static int (*g_hole_fn)(int32_t, int32_t);
static int32_t g_hole_wi = -1;

void pmod_ui_window_hole(int (*fn)(int32_t, int32_t), uint16_t map)
{
    int32_t i;
    g_hole_fn = fn;
    g_hole_wi = -1;
    for (i = 0; fn != NULL && map != 0u && i < g_nwnd; i++) {
        if (g_wnd[i].hwnd == map) {
            g_hole_wi = i;
            break;
        }
    }
}

int32_t pmod_ui_window_at(int32_t sx, int32_t sy)
{
    int32_t i;
    if (g_hole_fn != NULL && g_hole_fn(sx, sy)) {
        return g_hole_wi;
    }
    for (i = 0; i < g_nwnd; i++) {
        if (sx >= g_wnd[i].l && sy >= g_wnd[i].t && sx < g_wnd[i].r && sy < g_wnd[i].b) {
            return i;
        }
    }
    return -1;
}

int pmod_ui_window_rect(int32_t i, PresentRect *out)
{
    if (i < 0 || i >= g_nwnd) {
        return 0;
    }
    out->l = g_wnd[i].l;
    out->t = g_wnd[i].t;
    out->r = g_wnd[i].r;
    out->b = g_wnd[i].b;
    return 1;
}

const char *pmod_ui_window_class(int32_t i)
{
    return i >= 0 && i < g_nwnd ? g_wnd[i].cls : "";
}

uint32_t pmod_ui_rule(const PmodPack *pk, uint32_t w, int32_t sx, int32_t sy, double fpx, double fpy, int32_t hx,
                      int32_t hy, int *ok, int *blend)
{
    uint32_t k = w16q_prov_kind(w);
    int32_t idx = k == W16_PROV_MATERIAL ? (int32_t)w16q_prov_material_index(w)
                  : k == W16_PROV_PIC     ? (int32_t)w16q_prov_pic_id(w)
                  : k == W16_PROV_GLYPH   ? (int32_t)w16q_prov_glyph_face(w)
                  : k == W16_PROV_CHROME  ? (int32_t)w16q_prov_chrome_element(w)
                  : k == W16_PROV_TILE    ? (int32_t)w16q_prov_tile_dict(w)
                                          : -1;
    int32_t i;
    int32_t wi = pmod_ui_window_at(sx, sy);
    /* MODERN-18 (play): the last match (the word's kind and index, the window) and its image, not the rules' names
     * compared again at every pixel */
    static PM_TLS struct {                  /* MODERN-24: per thread */
        const PmodPack *pk;
        uint32_t gen, igen;
        uint64_t now;
        uint32_t k;
        int32_t idx, wi, rule;
        PmodImg im;
    } lc;
    *ok = 0;
    if (lc.pk == pk && lc.gen == g_ui_gen && lc.k == k && lc.idx == idx && lc.wi == wi) {
        const PmodRule *r = lc.rule >= 0 ? &pk->rules[lc.rule] : NULL;
        if (r == NULL) {
            return 0u;                              /* no rule matches */
        }
        if (lc.igen != pmod_img_gen() || (r->e.fr.n > 1 && lc.now != pmod_now_ms())) {
            lc.pk = NULL;                           /* its image again (the frame, or the cache freed it) */
        }
    } else {
        lc.pk = NULL;
    }
    for (i = lc.pk != NULL ? lc.rule : 0; i < pk->nrules; i++) {
        const PmodRule *r = &pk->rules[i];
        PmodImg im;
        double tx;
        double ty;
        if (lc.pk != NULL) {
            im = lc.im;
        } else {
            if ((r->kind >= 0 && (uint32_t)r->kind != k) || (r->index >= 0 && r->index != idx) ||
                (r->window_class[0] != '\0' &&
                 strcmp(r->window_class, wi >= 0 ? g_wnd[wi].cls : "") != 0)) {
                continue;
            }
            if (pmod_img_get(pmod_frame_at(&r->e.fr, r->e.file, pmod_now_ms(), 0u), &im) != 0) {
                continue;
            }
            lc.pk = pk;
            lc.gen = g_ui_gen;
            lc.igen = pmod_img_gen();
            lc.now = pmod_now_ms();
            lc.k = k;
            lc.idx = idx;
            lc.wi = wi;
            lc.rule = i;
            lc.im = im;
        }
        /* a texture tiled in host space, as a material (sx: texture pixels per logical pixel) */
        tx = (double)hx * (r->e.sx > 0.0 ? r->e.sx * fpx : 1.0);
        ty = (double)hy * (r->e.sy > 0.0 ? r->e.sy * fpy : 1.0);
        tx -= (double)im.w * (double)(int64_t)(tx / im.w);
        ty -= (double)im.h * (double)(int64_t)(ty / im.h);
        if (r->e.fr.n > 1) {
            pmod_anim_note(hx, hy, pmod_next_boundary(&r->e.fr, pmod_now_ms()));
        }
        *ok = 1;
        *blend = r->e.blend;
        return im.px[(size_t)((int32_t)ty % im.h) * (size_t)im.w + (size_t)((int32_t)tx % im.w)];
    }
    lc.pk = pk;                                     /* none matches this word in this window */
    lc.gen = g_ui_gen;
    lc.k = k;
    lc.idx = idx;
    lc.wi = wi;
    lc.rule = -1;
    return 0u;
}

/* ---- cursors ---------------------------------------------------------------------------------------------------- */
void pmod_cursor_note(int predefined, uint16_t id)
{
    g_cur_predef = predefined;
    g_cur_id = id;
    g_cur_known = 1;
}

/* the cursor entry of a cursor: "civ.exe/CURSOR/<id>" or "civ.exe/GROUP_CURSOR/<id>" (the id the game loads,
 * LoadCursor's), "IDC/<n>" for a predefined one */
static int32_t cursor_entry(const PmodPack *pk, int predefined, uint16_t id)
{
    char a[48];
    char b[48];
    int32_t i;
    if (predefined) {
        snprintf(a, sizeof a, "IDC/%u", (unsigned)id);
        b[0] = '\0';
    } else {
        snprintf(a, sizeof a, "civ.exe/CURSOR/%u", (unsigned)id);
        snprintf(b, sizeof b, "civ.exe/GROUP_CURSOR/%u", (unsigned)id);
    }
    for (i = 0; i < pk->ncursors; i++) {
        if (strcmp(pk->cursors[i].name, a) == 0 || (b[0] != '\0' && strcmp(pk->cursors[i].name, b) == 0)) {
            return i;
        }
    }
    return -1;
}

/* entry k's frame at `now` into out: the decoded file, or -1 */
static int32_t cursor_fill(const PmodPack *pk, int32_t k, uint64_t now, PmodCursorArt *out)
{
    const PmodNamed *c = &pk->cursors[k];
    PmodImg im;
    int32_t f = pmod_frame_at(&c->e.fr, c->e.file, now, 0u);
    if (pmod_img_get(f, &im) != 0) {
        return -1;
    }
    out->argb = im.px;
    out->w = im.w;
    out->h = im.h;
    out->hot_x = c->hot_x;
    out->hot_y = c->hot_y;
    out->scale = c->e.sx > 0.0 ? c->e.sx : (double)im.w / 32.0;   /* the game's cursors are 32 x 32 */
    if (out->scale <= 0.0) {
        out->scale = 1.0;
    }
    return f;
}

int pmod_cursor_art(PmodCursorArt *out)
{
    const PmodPack *pk = pmod_pack();
    uint64_t now = pmod_now_ms();
    memset(out, 0, sizeof *out);
    g_cur_entry = pk != NULL && present_modern_active() && g_cur_known ? cursor_entry(pk, g_cur_predef, g_cur_id) : -1;
    g_cur_next = UINT64_MAX;
    g_cur_file = g_cur_entry >= 0 ? cursor_fill(pk, g_cur_entry, now, out) : -1;
    if (g_cur_file < 0) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    g_cur_next = pmod_next_boundary(&pk->cursors[g_cur_entry].e.fr, now);
    return 1;
}

/* MODERN-14: the art of any cursor (its frame at the animation's clock), the game's current cursor unchanged */
int pmod_cursor_art_of(int predefined, uint16_t id, PmodCursorArt *out)
{
    const PmodPack *pk = pmod_pack();
    int32_t k = pk != NULL && present_modern_active() ? cursor_entry(pk, predefined, id) : -1;
    memset(out, 0, sizeof *out);
    if (k < 0 || cursor_fill(pk, k, pmod_now_ms(), out) < 0) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    return 1;
}

int pmod_cursor_due(uint64_t now_us)
{
    return g_cur_entry >= 0 && g_cur_next != UINT64_MAX && now_us / 1000u >= g_cur_next;
}

PmodCursorHook pmod_cursor_hook(void)
{
    return g_cursor_hook;
}
