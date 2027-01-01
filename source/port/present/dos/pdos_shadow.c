/*
 * pdos_shadow.c - the shadow-surface engine (pdos_shadow.h; extension D4a; ext-d1-draft-B.md 7).
 * The engine is driven by the observer's events and probes by value; the only reads of the emulation
 * go through the three queries of PdosShadowQ (w16q_* under the observer).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "observe.h"
#include "pdos_common.h"
#include "pdos_compose.h"
#include "pdos_shadow.h"
#include "w16_obs.h"

#define ROP_SRCCOPY_V 0x00CC0020u
#define LOG_DLGS 9

struct PdosShadow {
    uint8_t used, kind, rule_set, res, k;
    uint16_t key;
    int32_t dev_w, dev_h;           /* the device size of the surface when the shadow was made */
    PdosSurf own;                   /* the shadow's surface unless ext */
    PdosSurf *surf;                 /* own, or the caller's surface */
    uint8_t ext;
    uint8_t owner;                  /* 0: B's; else the owner index + 1 */
    void *sctx;
    /* extension D5a (S4): the N-window binding (pdos_shadow.h) */
    uint8_t att;                    /* attached to page 0 (g_att) */
    uint8_t alias;                  /* attached, surf is page 0 itself (a 320 x 200 client at (0, 0)) */
    int32_t px, py;                 /* the client's logical position in page 0 while attached */
    uint32_t gen_mark;              /* own.gen at creation, resize or the last detach: newer content is
                                       copied into page 0 at an attach (O1) */
    uint32_t sync_gen;              /* own.gen when its changes were last copied into page 0 (not alias) */
};

typedef struct Owner {
    uint8_t used;
    char name[16];
    PdosShadowHooks h;
    void *ctx;
} Owner;

typedef struct Mac {
    PdosMacro m;
    uint8_t owner;                  /* owner index + 1 */
    int16_t site;                   /* the call-site row of obs_callsite, -1: none or not resolved */
} Mac;

typedef struct Br {
    int mac;
    uint32_t group;
    ObsProbe probe;                 /* the saved entry probe */
    uint8_t has_target, tkind;
    uint16_t tkey;
    uint8_t muted;
    uint8_t detached;               /* its target surface was freed (S7): drops and draws nothing more */
    PdosBracket rec;
    /* extension D6b (S3, option a): the copies from the target queued until after the leave */
    struct {
        ObsDraw d;                  /* by value (a BITBLT: no point list) */
        uint8_t dk;
        uint16_t dkey;
        uint8_t rs;
    } s3[PDOS_S3_QUEUE];
    uint8_t ns3;
} Br;

typedef struct Mark {
    uint16_t id;
    uint32_t ra;
    uint32_t group;
} Mark;

static const uint16_t g_logical_dlgs[LOG_DLGS] = {130, 142, 143, 144, 146, 147, 148, 149, 151};

static PdosShadow g_sh[PDOS_SHADOW_MAX];
static int g_nsh;
/* MODERN-37: g_sh[i]'s used, kind, rule set and key in one word (0 while unused), kept with them (make_shadow,
 * free_shadow, the key's change): pdos_shadow_find reads 1 KB, not the 256 shadows */
static uint32_t g_shk[PDOS_SHADOW_MAX];

static uint32_t shk_of(uint8_t kind, uint16_t key, uint8_t rule_set)
{
    return 0x80000000u | ((uint32_t)kind << 24) | ((uint32_t)rule_set << 16) | (uint32_t)key;
}

static void shk_note(const PdosShadow *s)
{
    g_shk[s - g_sh] = s->used ? shk_of(s->kind, s->key, s->rule_set) : 0u;
}
static Owner g_owner[PDOS_OWNER_MAX];
static Mac g_mac[PDOS_MACRO_MAX];
static int g_nmac;
static uint8_t g_mac_keys[0x10000u / 8u];   /* MODERN-37: bit k: some macro's key is k (pdos_shadow_macros) */
static Br g_br[PDOS_BRACKET_MAX];
static int g_nbr;
static Mark g_mark[PDOS_BRACKET_MAX];
static int g_nmark;
static uint32_t g_group;
static uint16_t *g_bw;              /* bitmap handle -> device width (0: unknown) */
static uint16_t *g_bh;
static uint16_t *g_wdlg;            /* window handle -> dialog template of a creation, 0: none */
static uint16_t g_nwin;             /* the N scene window (7.2) */
static PdosShadow *g_att;           /* extension D5a (S4): the shadow attached to page 0, NULL: none */
static PdosShadowQ g_q;
static int g_q_set;
static uint32_t g_s3_deferred;      /* extension D6b (S3) */
static uint32_t g_s3_full;
static uint32_t g_s3_dropped;
static uint32_t g_unexplained;
static PdosUnexplained g_ring[16];
static int g_ring_n;
/* ---- extension D6a ---- */
static uint32_t g_unexplained_rs[2];        /* per rule set */
static uint32_t g_rebinds;
/* the open GR_PortDataToBitmap 10B8:0E36 calls (draft B 7.1): the port's hdc and old bitmap at the entry */
#define PDB_MAX 4
typedef struct Pdb {
    uint32_t ra;
    uint16_t hdc, old;
} Pdb;
static Pdb g_pdb[PDB_MAX];
static int g_npdb;
/* ---- end of extension D6a ---- */

/* ---- the queries ---------------------------------------------------------------------------------- */
#if CIV_OBSERVER
static int def_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    W16qDc dc;
    if (hdc == 0u || !w16q_dc(hdc, &dc)) {
        return 0;
    }
    if (dc.bitmap != 0u) {
        *kind = PDOS_SK_BITMAP;
        *key = dc.bitmap;
        return 1;
    }
    if (dc.hwnd != 0u) {
        *kind = PDOS_SK_WINDOW;
        *key = dc.hwnd;
        return 1;
    }
    return 0;
}

static int def_wnd_client(uint16_t hwnd, int32_t *w, int32_t *h)
{
    W16qWnd wi;
    if (!w16q_wnd(hwnd, &wi)) {
        return 0;
    }
    *w = (int32_t)wi.cr.r - (int32_t)wi.cr.l;
    *h = (int32_t)wi.cr.b - (int32_t)wi.cr.t;
    return 1;
}

static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    return w16q_read((vptr_t)vptr, dst, n);
}

/* extension D5a (S4): the client's offset from the 512 x 320 rectangle centred on the desktop's client */
static int def_wnd_place(uint16_t hwnd, int32_t *dx, int32_t *dy)
{
    W16qWnd wi;
    W16qWnd de;
    int32_t dw, dh;
    if (!w16q_wnd(hwnd, &wi) || !w16q_wnd(w16q_desktop(), &de)) {
        return 0;
    }
    dw = (int32_t)de.cr.r - (int32_t)de.cr.l;
    dh = (int32_t)de.cr.b - (int32_t)de.cr.t;
    *dx = (int32_t)wi.cr.l - ((int32_t)de.cr.l + (dw - 512) / 2);
    *dy = (int32_t)wi.cr.t - ((int32_t)de.cr.t + (dh - 320) / 2);
    return 1;
}
#else
static int def_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    (void)hdc;
    (void)kind;
    (void)key;
    return 0;
}

static int def_wnd_client(uint16_t hwnd, int32_t *w, int32_t *h)
{
    (void)hwnd;
    (void)w;
    (void)h;
    return 0;
}

static uint32_t def_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static int def_wnd_place(uint16_t hwnd, int32_t *dx, int32_t *dy)
{
    (void)hwnd;
    (void)dx;
    (void)dy;
    return 0;
}
#endif

void pdos_shadow_set_query(const PdosShadowQ *q)
{
    if (q == NULL) {
        g_q_set = 0;
        memset(&g_q, 0, sizeof g_q);
    } else {
        g_q = *q;
        g_q_set = 1;
    }
}

static int q_dc_target(uint16_t hdc, uint8_t *kind, uint16_t *key)
{
    if (g_q_set && g_q.dc_target != NULL) {
        return g_q.dc_target(hdc, kind, key);
    }
    return def_dc_target(hdc, kind, key);
}

static int q_wnd_client(uint16_t hwnd, int32_t *w, int32_t *h)
{
    if (g_q_set && g_q.wnd_client != NULL) {
        return g_q.wnd_client(hwnd, w, h);
    }
    return def_wnd_client(hwnd, w, h);
}

static uint32_t q_read(uint32_t vptr, void *dst, uint32_t n)
{
    if (g_q_set && g_q.read != NULL) {
        return g_q.read(vptr, dst, n);
    }
    return def_read(vptr, dst, n);
}

static int q_wnd_place(uint16_t hwnd, int32_t *dx, int32_t *dy)
{
    if (g_q_set && g_q.wnd_place != NULL) {
        return g_q.wnd_place(hwnd, dx, dy);
    }
    return def_wnd_place(hwnd, dx, dy);
}

/* ---- mapping --------------------------------------------------------------------------------------- */
static int32_t floordiv(int32_t a, int32_t b)
{
    int32_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

int32_t pdos_shadow_dev_to_px(uint8_t res, int32_t d)
{
    if (res == PDOS_RES_LOGICAL) {
        return floordiv(10 * d + 9, 16);                  /* L(d), Choice B9 */
    }
    if (res == PDOS_RES_HALF) {
        return floordiv(d, 2);
    }
    return d;
}

int32_t pdos_shadow_px_to_dev(uint8_t res, int32_t p)
{
    if (res == PDOS_RES_LOGICAL) {
        return floordiv(16 * p, 10);                      /* the device start of logical pixel p */
    }
    if (res == PDOS_RES_HALF) {
        return 2 * p;
    }
    return p;
}

PresentRect pdos_shadow_map_rect(uint8_t res, int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect o;
    if (res == PDOS_RES_LOGICAL) {
        o.l = pdos_shadow_dev_to_px(res, l);
        o.t = pdos_shadow_dev_to_px(res, t);
        o.r = pdos_shadow_dev_to_px(res, r - 1) + 1;      /* [L(l), L(r - 1) + 1) */
        o.b = pdos_shadow_dev_to_px(res, b - 1) + 1;
    } else if (res == PDOS_RES_HALF) {
        o.l = floordiv(l, 2);
        o.t = floordiv(t, 2);
        o.r = floordiv(r + 1, 2);                         /* ceil(r / 2) */
        o.b = floordiv(b + 1, 2);
    } else {
        o.l = l;
        o.t = t;
        o.r = r;
        o.b = b;
    }
    return o;
}

int32_t pdos_shadow_logical_size(int32_t dev)
{
    int32_t v = floordiv(dev * 10 + 15, 16);              /* ceil(dev * 10 / 16) */
    return v < 1 ? 1 : v;
}

static void shadow_size_for(uint8_t res, int32_t dw, int32_t dh, int32_t *w, int32_t *h)
{
    if (res == PDOS_RES_LOGICAL) {
        *w = pdos_shadow_logical_size(dw);
        *h = pdos_shadow_logical_size(dh);
    } else if (res == PDOS_RES_HALF) {
        *w = floordiv(dw + 1, 2) < 1 ? 1 : floordiv(dw + 1, 2);
        *h = floordiv(dh + 1, 2) < 1 ? 1 : floordiv(dh + 1, 2);
    } else {
        *w = dw < 1 ? 1 : dw;
        *h = dh < 1 ? 1 : dh;
    }
}

/* ---- registries ------------------------------------------------------------------------------------ */
static void ensure_registry(void)
{
    if (g_bw == NULL) {
        g_bw = (uint16_t *)host_alloc(65536u * sizeof(uint16_t));
        g_bh = (uint16_t *)host_alloc(65536u * sizeof(uint16_t));
        g_wdlg = (uint16_t *)host_alloc(65536u * sizeof(uint16_t));
    }
}

static int is_logical_dlg(uint16_t t)
{
    int i;
    for (i = 0; i < LOG_DLGS; i++) {
        if (g_logical_dlgs[i] == t) {
            return 1;
        }
    }
    return 0;
}

/* ---- shadows --------------------------------------------------------------------------------------- */
PdosShadow *pdos_shadow_find(uint8_t kind, uint16_t key, int rule_set)
{
    int i;
    uint32_t want;
    if (rule_set < 0 || rule_set > 255) {
        return NULL;                        /* MODERN-37: no stored rule set (a byte) equals it */
    }
    want = shk_of(kind, key, (uint8_t)rule_set);
    for (i = 0; i < PDOS_SHADOW_MAX; i++) {
        if (g_shk[i] == want) {             /* MODERN-37: g_sh[i] used with this kind, key and rule set */
            return &g_sh[i];
        }
    }
    return NULL;
}

static void free_shadow(PdosShadow *s)
{
    if (s->owner != 0u && g_owner[s->owner - 1u].used && g_owner[s->owner - 1u].h.on_free != NULL) {
        g_owner[s->owner - 1u].h.on_free(s, g_owner[s->owner - 1u].ctx);
    }
    if (!s->ext) {
        pdos_surf_free(&s->own);
    }
    if (s == g_att) {
        g_att = NULL;                                       /* D5a (S4): page 0 keeps what it shows */
    }
    memset(s, 0, sizeof *s);
    shk_note(s);                                            /* MODERN-37 */
    g_nsh--;
}

static PdosShadow *make_shadow(uint8_t kind, uint16_t key, int rule_set, uint8_t res, int32_t w, int32_t h,
                               int32_t dev_w, int32_t dev_h, uint8_t owner, void *sctx, PdosSurf *ext)
{
    int i;
    PdosShadow *s = NULL;
    for (i = 0; i < PDOS_SHADOW_MAX; i++) {
        if (!g_sh[i].used) {
            s = &g_sh[i];
            break;
        }
    }
    if (s == NULL) {
        pdos_diag_note(PDOS_DIAG_SHADOW_FULL);
        return NULL;
    }
    memset(s, 0, sizeof *s);
    s->used = 1u;
    s->kind = kind;
    s->key = key;
    s->rule_set = (uint8_t)rule_set;
    shk_note(s);                                            /* MODERN-37 */
    s->res = res;
    s->k = (uint8_t)(res == PDOS_RES_MAP ? 2 : 1);
    s->dev_w = dev_w;
    s->dev_h = dev_h;
    s->owner = owner;
    s->sctx = sctx;
    if (ext != NULL) {
        s->surf = ext;
        s->ext = 1u;
    } else {
        pdos_surf_init(&s->own, w, h, 0);
        s->own.drv = (uint8_t)(rule_set == PDOS_RS_DOS);   /* OPT-GFX-EGA-05: DOS draws its scenes by its driver */
        s->surf = &s->own;
        if (kind == PDOS_SK_WINDOW && owner == 0u) {
            (void)pdos_surf_take_damage(&s->own);          /* D5a (S4): a fresh client has no content */
        }
        s->gen_mark = s->own.gen;
        s->sync_gen = s->own.gen;
    }
    g_nsh++;
    return s;
}

/* OPT-GFX-PC98-05 (PdosShadowRes.unit 2): s's private surface made again with two pixels a DOS pixel, empty; its
 * colours stored as they are (no driver rules: the PC-98 driver's pages keep bits 0..3 when it is shown) */
static void unit2(PdosShadow *s)
{
    int32_t w = s->own.w;
    int32_t h = s->own.h;
    pdos_surf_free(&s->own);
    pdos_surf_init(&s->own, 2 * w, 2 * h, 0);
    s->own.k = 2u;
    s->surf = &s->own;
    s->gen_mark = s->own.gen;
    s->sync_gen = s->own.gen;
}

PdosShadow *pdos_shadow_attach(uint8_t kind, uint16_t key, int rule_set, uint8_t res, PdosSurf *external)
{
    PdosShadow *s = pdos_shadow_find(kind, key, rule_set);
    if (s != NULL) {
        free_shadow(s);
    }
    return make_shadow(kind, key, rule_set, res, external->w, external->h, 0, 0, 0u, NULL, external);
}

static int dev_size_of(uint8_t kind, uint16_t key, int32_t *w, int32_t *h)
{
    ensure_registry();
    if (kind == PDOS_SK_BITMAP) {
        if (g_bw[key] == 0u || g_bh[key] == 0u) {
            return 0;
        }
        *w = g_bw[key];
        *h = g_bh[key];
        return 1;
    }
    return q_wnd_client(key, w, h);
}

/* ---- extension D5a: the N-window binding (draft B 7.2 "Open for D5"; D4a second review S4, O1) -------- */
/* the logical shadow of a window that may be attached (B's, not an owner's, not an external surface) */
static int attachable(const PdosShadow *s)
{
    return s != NULL && s->used && s->kind == PDOS_SK_WINDOW && s->rule_set == PDOS_RS_DOS && s->owner == 0u &&
           !s->ext && s->res == PDOS_RES_LOGICAL;
}

/* copies the rectangle [l, r) x [t, b) of src to (dx, dy) of dst, clipped on both; 1 when a part of it fell
 * outside dst */
static int copy_rect(PdosSurf *dst, int32_t dx, int32_t dy, const PdosSurf *src, int32_t l, int32_t t, int32_t r,
                     int32_t b)
{
    /* OPT-GFX-PC98-05: in DOS pixels, so a logical shadow reaches the PC-98 driver's page 0 (k 2) at its place */
    return pdos_surf_copy_units(dst, dx, dy, src, l, t, r, b);
}

/* the changes of a non-alias attached shadow since its last copy go to page 0 at its position */
static void n_sync(void)
{
    PdosShadow *s = g_att;
    PresentRect r;
    if (s == NULL || s->alias || s->own.gen == s->sync_gen) {
        return;
    }
    r = pdos_surf_take_damage(&s->own);
    if (!present_rect_empty(&r)) {
        (void)copy_rect(&pdos_mn()->page[0], s->px + r.l, s->py + r.t, &s->own, r.l, r.t, r.r, r.b);
    }
    s->sync_gen = s->own.gen;
}

/* attaches s (O1: page 0 is not cleared; the private surface is copied in only when it changed after its
 * creation, resize or last detach) */
static void n_attach(PdosShadow *s)
{
    PdosSurf *p0 = &pdos_mn()->page[0];
    int content = s->own.gen != s->gen_mark;
    int32_t dx = 0;
    int32_t dy = 0;
    s->px = 0;
    s->py = 0;
    s->alias = (uint8_t)(s->own.w == PDOS_N_W && s->own.h == PDOS_N_H);
    if (!s->alias && q_wnd_place(s->key, &dx, &dy)) {
        s->px = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, dx);          /* L(d), 8.3 */
        s->py = pdos_shadow_dev_to_px(PDOS_RES_LOGICAL, dy);
    }
    if (s->px < 0 || s->py < 0 || s->px + s->own.w > p0->w || s->py + s->own.h > p0->h) {
        pdos_diag_note(PDOS_DIAG_N_CLIP);                              /* a part of the client never shows */
    }
    if (content) {
        (void)copy_rect(p0, s->px, s->py, &s->own, 0, 0, s->own.w, s->own.h);
    }
    (void)pdos_surf_take_damage(&s->own);
    s->sync_gen = s->own.gen;
    s->surf = s->alias ? p0 : &s->own;
    s->att = 1u;
    g_att = s;
}

/* detaches the attached shadow: page 0's part under its client becomes its private content again */
static void n_detach(void)
{
    PdosShadow *s = g_att;
    if (s == NULL) {
        return;
    }
    n_sync();
    (void)copy_rect(&s->own, -s->px, -s->py, &pdos_mn()->page[0], 0, 0, PDOS_N_W, PDOS_N_H);
    (void)pdos_surf_take_damage(&s->own);
    s->surf = &s->own;
    s->alias = 0u;
    s->att = 0u;
    s->gen_mark = s->own.gen;
    s->sync_gen = s->own.gen;
    g_att = NULL;
}
/* ---- end of extension D5a (binding helpers) ---------------------------------------------------------- */

PdosShadow *pdos_shadow_get(uint8_t kind, uint16_t key, int rule_set, int logical_bitmap)
{
    PdosShadow *s = pdos_shadow_find(kind, key, rule_set);
    int32_t dw = 0, dh = 0;
    int i;
    int c;                                            /* extension D7b: an owner's claim (pdos_shadow.h) */
    int known;
    if (s != NULL) {
        return s;
    }
    ensure_registry();
    known = dev_size_of(kind, key, &dw, &dh);
    for (i = 0; i < PDOS_OWNER_MAX; i++) {            /* the owners first, in registration order */
        PdosShadowRes res;
        void *sctx = NULL;
        if (!g_owner[i].used || (g_owner[i].h.rule_sets & PDOS_RSBIT(rule_set)) == 0u ||
            g_owner[i].h.claim == NULL) {
            continue;
        }
        memset(&res, 0, sizeof res);
        c = g_owner[i].h.claim(kind, key, dw, dh, rule_set, &res, &sctx, g_owner[i].ctx);
        if (c < 0) {
            return NULL;                              /* extension D7b: declined, no shadow at all (pdos_shadow.h) */
        }
        if (c != 0) {
            PdosShadow *ns = make_shadow(kind, key, rule_set, res.res, res.w, res.h, dw, dh, (uint8_t)(i + 1), sctx,
                                         NULL);
            if (ns != NULL && res.unit == 2u && res.res == PDOS_RES_LOGICAL) {
                unit2(ns);                            /* OPT-GFX-PC98-05 */
            }
            return ns;
        }
    }
    if (rule_set != PDOS_RS_DOS || !known) {
        return NULL;
    }
    if (kind == PDOS_SK_WINDOW && is_logical_dlg(g_wdlg[key])) {
        int32_t w, h;
        shadow_size_for(PDOS_RES_LOGICAL, dw, dh, &w, &h);
        /* extension D5a (S4): every logical window shadow is private; the N window's is attached to page 0
         * at its creation (pdos_shadow.h), which replaces D4a's alias decided once here */
        s = make_shadow(kind, key, rule_set, PDOS_RES_LOGICAL, w, h, dw, dh, 0u, NULL, NULL);
        if (s != NULL && key == g_nwin && g_att == NULL) {
            n_attach(s);
        }
        return s;
    }
    if (kind == PDOS_SK_BITMAP && logical_bitmap) {
        int32_t w, h;
        shadow_size_for(PDOS_RES_LOGICAL, dw, dh, &w, &h);
        return make_shadow(kind, key, rule_set, PDOS_RES_LOGICAL, w, h, dw, dh, 0u, NULL, NULL);
    }
    return NULL;
}

PdosSurf *pdos_shadow_surf(PdosShadow *s)
{
    return s->surf;
}

PdosPort pdos_shadow_port(PdosShadow *s)
{
    PdosPort p;
    pdos_port_init(&p, s->surf, s->k);
    return p;
}

int pdos_shadow_rule_set(const PdosShadow *s)
{
    return s->rule_set;
}

uint8_t pdos_shadow_res(const PdosShadow *s)
{
    return s->res;
}

void *pdos_shadow_ctx(PdosShadow *s)
{
    return s->sctx;
}

int pdos_shadow_count(void)
{
    return g_nsh;
}

/* extension D5a (S4): replaces D4a's handle store (pdos_shadow.h) */
void pdos_shadow_set_n_window(uint16_t hwnd)
{
    if (hwnd != g_nwin) {
        n_detach();
        g_nwin = hwnd;
    }
    if (g_att == NULL && g_nwin != 0u) {
        PdosShadow *s = pdos_shadow_find(PDOS_SK_WINDOW, g_nwin, PDOS_RS_DOS);
        if (attachable(s)) {
            n_attach(s);
        }
    }
    n_sync();
}

int pdos_shadow_logical_template(uint16_t tmpl)
{
    return tmpl != 0u && is_logical_dlg(tmpl);
}

PdosShadow *pdos_shadow_n_attached(void)
{
    return g_att;
}

static void free_surface_shadows(uint8_t kind, uint16_t key)
{
    int rs;
    int i;
    for (rs = 0; rs < 2; rs++) {
        PdosShadow *s = pdos_shadow_find(kind, key, rs);
        if (s != NULL) {
            free_shadow(s);
        }
    }
    /* D4a second review S7: an open bracket on the freed (kind, key) is detached and counted, so a
     * recycled handle is neither dropped into nor painted by it */
    for (i = 0; i < g_nbr; i++) {
        Br *b = &g_br[i];
        if (b->has_target && !b->detached && b->tkind == kind && b->tkey == key) {
            b->detached = 1u;
            pdos_diag_note(PDOS_DIAG_DETACHED);
        }
    }
}

/* ---- registration ---------------------------------------------------------------------------------- */
static int owner_index(const char *name, int create)
{
    int i, freei = -1;
    for (i = 0; i < PDOS_OWNER_MAX; i++) {
        if (g_owner[i].used && strncmp(g_owner[i].name, name, sizeof g_owner[i].name - 1u) == 0) {
            return i;
        }
        if (!g_owner[i].used && freei < 0) {
            freei = i;
        }
    }
    if (create && freei >= 0) {
        memset(&g_owner[freei], 0, sizeof g_owner[freei]);
        g_owner[freei].used = 1u;
        strncpy(g_owner[freei].name, name, sizeof g_owner[freei].name - 1u);
        return freei;
    }
    return -1;
}

int pdos_shadow_hooks(const char *owner, const PdosShadowHooks *h, void *ctx)
{
    int i = owner_index(owner, 1);
    if (i < 0) {
        pdos_diag_note(PDOS_DIAG_MACRO_FULL);
        return -1;
    }
    g_owner[i].h = *h;
    g_owner[i].ctx = ctx;
    return 0;
}

/* resolves one macro against the observer's tables: 1 when it is usable */
static int check_macro(const PdosMacro *m, int16_t *site)
{
    *site = -1;
    if ((m->flags & (PDOS_MAC_DROP | PDOS_MAC_CONTEXT)) == 0u) {
        return 0;
    }
    if ((m->flags & PDOS_MAC_DROP) != 0u &&
        (m->rule_sets & (PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN))) == 0u) {
        return 0;                                          /* drops per rule set (S5): none named */
    }
    if ((m->flags & PDOS_MAC_LEAVE_DRAWS) != 0u && (m->flags & PDOS_MAC_DROP) == 0u) {
        return 0;                                          /* extension D6b (S3): a drawing leave needs DROP */
    }
#if CIV_OBSERVER
    if (m->key >= OBS_NPROBES) {
        return 0;
    }
    {
        uint32_t a = OBS_PROBES[m->key].addr;
        if ((obs_probe_phases(a) & OBS_EXIT) == 0u) {
            return 0;                                      /* a bracket closes only at the exit (RV2-1) */
        }
        if (m->ra != 0u) {
            *site = (int16_t)obs_callsite(a, m->ra);
            if (*site < 0) {
                return 0;                                  /* RV2-4 */
            }
        }
    }
#endif
    return 1;
}

int pdos_shadow_macros(const char *owner, const PdosMacro *m, int n)
{
    int oi = owner_index(owner, 1);
    int i;
    Mac tmp[PDOS_MACRO_MAX];
    int ntmp = 0;
    if (oi < 0) {
        pdos_diag_note(PDOS_DIAG_MACRO_FULL);
        return -1;
    }
    if (g_nbr > 0) {
        /* D4a second review S9: the open brackets name macros by their index, which this registration
         * shifts: they are closed without their leave and counted (registration belongs to the profile's
         * set-up, between runs) */
        pdos_diag_add(PDOS_DIAG_DETACHED, (uint32_t)g_nbr);
        for (i = 0; i < g_nbr; i++) {
            g_s3_dropped += g_br[i].ns3;                    /* extension D6b (S3): their queued copies go too */
        }
        g_nbr = 0;
    }
    for (i = 0; i < g_nmac; i++) {                          /* the others' macros stay */
        if (g_mac[i].owner != (uint8_t)(oi + 1)) {
            tmp[ntmp++] = g_mac[i];
        }
    }
    for (i = 0; i < n; i++) {
        int16_t site;
        if (!check_macro(&m[i], &site)) {
            pdos_diag_note(PDOS_DIAG_MACRO_CONFIG);
            continue;
        }
        if (ntmp >= PDOS_MACRO_MAX) {
            pdos_diag_note(PDOS_DIAG_MACRO_FULL);
            return -1;
        }
        tmp[ntmp].m = m[i];
        tmp[ntmp].owner = (uint8_t)(oi + 1);
        tmp[ntmp].site = site;
        ntmp++;
    }
    memcpy(g_mac, tmp, (size_t)ntmp * sizeof g_mac[0]);
    g_nmac = ntmp;
    memset(g_mac_keys, 0, sizeof g_mac_keys);              /* MODERN-37: the macros' keys */
    for (i = 0; i < g_nmac; i++) {
        g_mac_keys[g_mac[i].m.key >> 3] = (uint8_t)(g_mac_keys[g_mac[i].m.key >> 3] | (1u << (g_mac[i].m.key & 7u)));
    }
    return 0;
}

int pdos_shadow_macro_count(void)
{
    return g_nmac;
}

/* MODERN-52 (pdos_shadow.h) */
void pdos_shadow_unhook(const char *owner)
{
    int oi = owner_index(owner, 0);
    int i;
    int n = 0;
    if (oi < 0) {
        return;
    }
    if (g_nbr > 0) {
        pdos_diag_add(PDOS_DIAG_DETACHED, (uint32_t)g_nbr);   /* as pdos_shadow_macros (S9) */
        for (i = 0; i < g_nbr; i++) {
            g_s3_dropped += g_br[i].ns3;
        }
        g_nbr = 0;
    }
    for (i = 0; i < PDOS_SHADOW_MAX; i++) {
        if (g_sh[i].used && g_sh[i].owner == (uint8_t)(oi + 1)) {
            free_shadow(&g_sh[i]);                          /* its on_free first */
        }
    }
    for (i = 0; i < g_nmac; i++) {
        if (g_mac[i].owner != (uint8_t)(oi + 1)) {
            g_mac[n++] = g_mac[i];
        }
    }
    g_nmac = n;
    memset(g_mac_keys, 0, sizeof g_mac_keys);
    for (i = 0; i < g_nmac; i++) {
        g_mac_keys[g_mac[i].m.key >> 3] = (uint8_t)(g_mac_keys[g_mac[i].m.key >> 3] | (1u << (g_mac[i].m.key & 7u)));
    }
    memset(&g_owner[oi], 0, sizeof g_owner[oi]);
}

void pdos_shadow_reset(void)
{
    int i;
    for (i = 0; i < PDOS_SHADOW_MAX; i++) {
        if (g_sh[i].used) {
            free_shadow(&g_sh[i]);
        }
    }
    g_nsh = 0;
    g_nbr = 0;
    g_nmark = 0;
    g_group = 0u;
    g_nwin = 0u;
    g_att = NULL;                                           /* D5a (S4); free_shadow cleared it already */
    g_unexplained = 0u;
    g_ring_n = 0;
    g_unexplained_rs[0] = 0u;                               /* extension D6a */
    g_unexplained_rs[1] = 0u;
    g_rebinds = 0u;
    g_npdb = 0;
    g_s3_deferred = 0u;                                     /* extension D6b (S3) */
    g_s3_full = 0u;
    g_s3_dropped = 0u;
    ensure_registry();
    memset(g_bw, 0, 65536u * sizeof(uint16_t));
    memset(g_bh, 0, 65536u * sizeof(uint16_t));
    memset(g_wdlg, 0, 65536u * sizeof(uint16_t));
    for (i = 0; i < g_nmac; i++) {                          /* resolve the call sites again */
        int16_t site;
        if (!check_macro(&g_mac[i].m, &site)) {
            pdos_diag_note(PDOS_DIAG_MACRO_CONFIG);
        }
        g_mac[i].site = site;
    }
}

/* ---- unexplained ----------------------------------------------------------------------------------- */
static uint16_t innermost_probe(void)
{
    return g_nbr > 0 ? g_br[g_nbr - 1].probe.id : (g_nmark > 0 ? g_mark[g_nmark - 1].id : 0xFFFFu);
}

static void note_unexplained(uint8_t kind, uint16_t key, const ObsDraw *d, int rs)
{
    PdosUnexplained *u;
    pdos_diag_note(PDOS_DIAG_UNEXPLAINED);
    g_unexplained++;
    g_unexplained_rs[rs & 1]++;                             /* extension D6a */
    if (g_ring_n < 16) {
        u = &g_ring[g_ring_n++];
    } else {
        memmove(&g_ring[0], &g_ring[1], 15u * sizeof g_ring[0]);
        u = &g_ring[15];
    }
    u->kind = kind;
    u->key = key;
    u->op = d->op;
    u->l = d->rect.l;
    u->t = d->rect.t;
    u->r = d->rect.r;
    u->b = d->rect.b;
    u->probe = innermost_probe();
    u->rule_set = (uint8_t)(rs & 1);
}

uint32_t pdos_shadow_unexplained(void)
{
    return g_unexplained;
}

uint32_t pdos_shadow_unexplained_rs(int rule_set)            /* extension D6a */
{
    return rule_set == PDOS_RS_DOS || rule_set == PDOS_RS_WIN ? g_unexplained_rs[rule_set] : 0u;
}

int pdos_shadow_unexplained_kept(void)
{
    return g_ring_n;
}

const PdosUnexplained *pdos_shadow_unexplained_at(int i)
{
    return i >= 0 && i < g_ring_n ? &g_ring[i] : NULL;
}

/* ---- brackets -------------------------------------------------------------------------------------- */
static int ra_ok(const Mac *m, const ObsProbe *p)
{
    if (m->m.ra == 0u) {
        return 1;
    }
    if (m->site >= 0) {
        return p->site == m->site;
    }
    return p->ra == m->m.ra;
}

static int dest_of(const ObsEvent *e, const ObsDraw *d, uint8_t *kind, uint16_t *key)
{
    if (!d->screen) {
        if (d->hbmp == 0u) {
            return 0;
        }
        *kind = PDOS_SK_BITMAP;
        *key = d->hbmp;
        return 1;
    }
    if (e->hwnd != 0u) {
        *kind = PDOS_SK_WINDOW;
        *key = e->hwnd;
        return 1;
    }
    if (d->hdc != 0u) {
        return q_dc_target(d->hdc, kind, key);
    }
    return 0;
}

static int src_of(const ObsDraw *d, uint8_t *kind, uint16_t *key)
{
    if (!d->src_screen) {
        if (d->src_hbmp == 0u) {
            return 0;
        }
        *kind = PDOS_SK_BITMAP;
        *key = d->src_hbmp;
        return 1;
    }
    return d->src_hdc != 0u ? q_dc_target(d->src_hdc, kind, key) : 0;
}

/* an outer DROP bracket already owns this surface */
static int owned_by_outer(int upto, uint8_t kind, uint16_t key)
{
    int i;
    for (i = 0; i < upto; i++) {
        if ((g_mac[g_br[i].mac].m.flags & PDOS_MAC_DROP) != 0u && g_br[i].has_target &&
            g_br[i].tkind == kind && g_br[i].tkey == key && !g_br[i].muted && !g_br[i].detached) {
            return 1;
        }
    }
    return 0;
}

/* the first suppressed event names the target of a bracket without one (7.3) */
static void bind_pending(uint8_t kind, uint16_t key)
{
    int i;
    for (i = g_nbr - 1; i >= 0; i--) {
        Br *b = &g_br[i];
        if (!b->has_target && (g_mac[b->mac].m.flags & PDOS_MAC_DROP) != 0u &&
            g_mac[b->mac].m.target == NULL) {
            if (pdos_shadow_get(kind, key, PDOS_RS_DOS, 1) == NULL) {
                return;                                     /* nothing to draw into: not suppressed */
            }
            int j;
            b->has_target = 1u;
            b->tkind = kind;
            b->tkey = key;
            b->rec.target_kind = kind;
            b->rec.target_key = key;
            b->muted = (uint8_t)owned_by_outer(i, kind, key);
            /* D4a second review S6: the brackets opened inside it on the same surface were not muted at
             * their entry (this one had no target yet): now it owns the surface, so they are muted */
            for (j = i + 1; j < g_nbr; j++) {
                Br *c = &g_br[j];
                if (!b->muted && (g_mac[c->mac].m.flags & PDOS_MAC_DROP) != 0u && c->has_target &&
                    !c->detached && c->tkind == kind && c->tkey == key) {
                    c->muted = 1u;
                }
            }
            return;
        }
    }
}

static void record_event(Br *b, const ObsDraw *d)
{
    PresentRect r;
    b->rec.nevents++;
    /* ObsDraw.rect only: DC (device) coordinates of the target, as engine_copy and leave's 8.3 mapping
     * use; ObsDraw.changed is in target-surface (screen) coordinates and clipped (second review S2) */
    r.l = d->rect.l;
    r.t = d->rect.t;
    r.r = d->rect.r;
    r.b = d->rect.b;
    present_rect_union(&b->rec.changed, &r);
    if ((d->op == OBS_OP_TEXTOUT || d->op == OBS_OP_DRAWTEXT) && d->text_len > 0u &&
        b->rec.text_len < PDOS_BRACKET_TEXT) {
        uint32_t room = PDOS_BRACKET_TEXT - b->rec.text_len;
        uint32_t n = d->text_len < room ? d->text_len : room;
        uint32_t got = q_read(d->text_vptr, b->rec.text + b->rec.text_len, n);
        b->rec.text_len = (uint16_t)(b->rec.text_len + got);
    }
    if (d->op == OBS_OP_TEXTOUT || d->op == OBS_OP_DRAWTEXT) {
        b->rec.text_rgb_set = 1u;                           /* extension D6b: the text's colour */
        b->rec.text_rgb = d->text_rgb;
    }
}

/* a DROP bracket on the destination drops and records the event (7.3), for its macro's rule sets only:
 * the mask of the rule sets suppressed (7.5: B's DOS-only replay leaves the Windows-rule shadow's
 * events to its owner's on_draw; second review S5) */
static unsigned drop_event(uint8_t kind, uint16_t key, const ObsDraw *d)
{
    int i;
    unsigned mask = 0u;
    for (i = 0; i < g_nbr; i++) {
        Br *b = &g_br[i];
        if ((g_mac[b->mac].m.flags & PDOS_MAC_DROP) != 0u && b->has_target && !b->detached && b->tkind == kind &&
            b->tkey == key) {
            record_event(b, d);
            mask |= g_mac[b->mac].m.rule_sets;
        }
    }
    return mask;
}

#define PDOS_RS_ALL (PDOS_RSBIT(PDOS_RS_DOS) | PDOS_RSBIT(PDOS_RS_WIN))

/* ---- copies ---------------------------------------------------------------------------------------- */
static void engine_copy(PdosShadow *ds, PdosShadow *ss, const ObsDraw *d)
{
    int32_t wl = d->rect.l, wt = d->rect.t;
    int32_t ww = (int32_t)d->rect.r - wl, wh = (int32_t)d->rect.b - wt;
    PresentRect dr;
    int32_t x, y, pw, ph;
    uint8_t *tmp;
    if (ww <= 0 || wh <= 0) {
        return;
    }
    if (ds->res != ss->res) {
        pdos_diag_note(PDOS_DIAG_RES_MISMATCH);
    }
    /* OPT-GFX-PC98-05: shadow pixels are DOS pixels of either surface (an attached shadow's surface is the PC-98
     * driver's page 0 of k 2) */
    dr = pdos_shadow_map_rect(ds->res, wl, wt, wl + ww, wt + wh);
    present_rect_clip(&dr, ds->surf->w / pdos_surf_unit(ds->surf), ds->surf->h / pdos_surf_unit(ds->surf));
    if (present_rect_empty(&dr)) {
        return;
    }
    pw = dr.r - dr.l;
    ph = dr.b - dr.t;
    tmp = (uint8_t *)host_alloc((size_t)pw * (size_t)ph);
    for (y = 0; y < ph; y++) {
        int32_t dev_y = pdos_shadow_px_to_dev(ds->res, dr.t + y) - wt;
        int32_t sy = pdos_shadow_dev_to_px(ss->res, d->sy + (dev_y < 0 ? 0 : dev_y));
        for (x = 0; x < pw; x++) {
            int32_t dev_x = pdos_shadow_px_to_dev(ds->res, dr.l + x) - wl;
            int32_t sx = pdos_shadow_dev_to_px(ss->res, d->sx + (dev_x < 0 ? 0 : dev_x));
            if (sx >= 0 && sy >= 0 && sx < ss->surf->w / pdos_surf_unit(ss->surf) &&
                sy < ss->surf->h / pdos_surf_unit(ss->surf)) {
                tmp[y * pw + x] = pdos_surf_unit_get(ss->surf, sx, sy);
            } else {
                tmp[y * pw + x] = pdos_surf_unit_get(ds->surf, dr.l + x, dr.t + y);
            }
        }
    }
    for (y = 0; y < ph; y++) {
        for (x = 0; x < pw; x++) {
            pdos_surf_unit_put(ds->surf, dr.l + x, dr.t + y, tmp[y * pw + x]);
        }
    }
    host_free(tmp);
    pdos_surf_dirty(ds->surf, dr.l * pdos_surf_unit(ds->surf), dr.t * pdos_surf_unit(ds->surf),
                    dr.r * pdos_surf_unit(ds->surf), dr.b * pdos_surf_unit(ds->surf));
}

static int owner_copy(PdosShadow *ds, PdosShadow *ss, const ObsDraw *d)
{
    PdosShadow *two[2];
    int i;
    two[0] = ds;
    two[1] = ss;
    for (i = 0; i < 2; i++) {
        /* extension D6a: the owner of both shadows is asked once (the map's copies between its shadows) */
        if (two[i] != NULL && two[i]->owner != 0u &&
            (i == 0 || two[0] == NULL || two[0]->owner != two[i]->owner)) {
            Owner *o = &g_owner[two[i]->owner - 1u];
            if (o->used && o->h.on_copy != NULL && o->h.on_copy(ds, ss, d, o->ctx)) {
                return 1;
            }
        }
    }
    return 0;
}

/* one rule set's copy (7.4) */
static void copy_rs(uint8_t dk, uint16_t dkey, const ObsDraw *d, int rs)
{
    uint8_t sk = 0;
    uint16_t skey = 0;
    int have_src = src_of(d, &sk, &skey);
    PdosShadow *ss = have_src ? pdos_shadow_get(sk, skey, rs, 0) : NULL;
    PdosShadow *ds;
    /* extension D6a: a logical destination only from a logical source (a map shadow's copy into a
     * DrawTile buffer, 11A8:12D5, makes no logical shadow of the buffer) */
    ds = pdos_shadow_get(dk, dkey, rs, ss != NULL && ss->res == PDOS_RES_LOGICAL);
    if (ds == NULL) {
        return;                                             /* the destination is not shadowed */
    }
    if (d->rop != ROP_SRCCOPY_V || ss == NULL) {
        /* other ROPs outside a bracket, or an unshadowed source: unexplained (extension D6b: draft B 8.5's
         * provenance names shapes, not bitmaps; a copy from an unshadowed bitmap stays unexplained) */
        if (!owner_copy(ds, ss, d)) {
            note_unexplained(dk, dkey, d, rs);
        }
        return;
    }
    if (!owner_copy(ds, ss, d)) {
        engine_copy(ds, ss, d);
    }
}

/* ---- extension D6b (S3, option a; pdos_shadow.h PDOS_MAC_LEAVE_DRAWS) ---------------------------------- */
/* the bracket that owns the surface and draws at its leave for the rule set: the outermost unmuted DROP bracket
 * on it (7.3), when its macro has PDOS_MAC_LEAVE_DRAWS, a leave and that rule set */
static Br *s3_owner(uint8_t kind, uint16_t key, int rs)
{
    int i;
    for (i = 0; i < g_nbr; i++) {
        Br *b = &g_br[i];
        const PdosMacro *m = &g_mac[b->mac].m;
        if ((m->flags & PDOS_MAC_DROP) != 0u && b->has_target && !b->muted && !b->detached && b->tkind == kind &&
            b->tkey == key) {
            if ((m->flags & PDOS_MAC_LEAVE_DRAWS) != 0u && m->leave != NULL && (m->rule_sets & PDOS_RSBIT(rs)) != 0u) {
                return b;
            }
            return NULL;
        }
    }
    return NULL;
}

/* applies a closed bracket's queue (the bracket already popped, its slot not yet reused) */
static void s3_apply(const Br *b)
{
    int i;
    if (b->detached) {
        g_s3_dropped += b->ns3;                             /* the source may be a recycled handle (S7) */
        return;
    }
    for (i = 0; i < (int)b->ns3; i++) {
        copy_rs(b->s3[i].dk, b->s3[i].dkey, &b->s3[i].d, b->s3[i].rs);
    }
}

uint32_t pdos_shadow_s3_deferred(void)
{
    return g_s3_deferred;
}

uint32_t pdos_shadow_s3_full(void)
{
    return g_s3_full;
}

uint32_t pdos_shadow_s3_dropped(void)
{
    return g_s3_dropped;
}
/* ---- end of extension D6b ---- */

static void do_copy(uint8_t dk, uint16_t dkey, const ObsDraw *d, unsigned dropped)
{
    uint8_t sk = 0;
    uint16_t skey = 0;
    int have_src = src_of(d, &sk, &skey);
    int rs;
    for (rs = 0; rs < 2; rs++) {
        if ((dropped & PDOS_RSBIT(rs)) != 0u) {
            continue;                                       /* a DROP bracket of this rule set took it */
        }
        if (have_src) {                                     /* extension D6b (S3): after the leave */
            Br *o = s3_owner(sk, skey, rs);
            if (o != NULL && o->ns3 < PDOS_S3_QUEUE) {
                o->s3[o->ns3].d = *d;
                o->s3[o->ns3].d.pts = NULL;
                o->s3[o->ns3].d.npts = 0u;
                o->s3[o->ns3].dk = dk;
                o->s3[o->ns3].dkey = dkey;
                o->s3[o->ns3].rs = (uint8_t)rs;
                o->ns3++;
                g_s3_deferred++;
                continue;
            }
            if (o != NULL) {
                g_s3_full++;                                /* the queue is full: applied at once */
            }
        }
        copy_rs(dk, dkey, d, rs);
    }
}

/* ---- events ---------------------------------------------------------------------------------------- */
static void on_draw(const ObsEvent *e)
{
    const ObsDraw *d = e->u.draw;
    uint8_t dk = 0;
    uint16_t dkey = 0;
    unsigned dropped;
    int rs;
    if (d == NULL || !dest_of(e, d, &dk, &dkey)) {
        return;                                             /* window-management painting: no surface */
    }
    bind_pending(dk, dkey);
    dropped = drop_event(dk, dkey, d);
    if ((dropped & PDOS_RS_ALL) == PDOS_RS_ALL) {
        return;
    }
    if (d->op == OBS_OP_BITBLT) {
        do_copy(dk, dkey, d, dropped);
        return;
    }
    for (rs = 0; rs < 2; rs++) {
        PdosShadow *s;
        Owner *o;
        if ((dropped & PDOS_RSBIT(rs)) != 0u) {
            continue;                                       /* dropped for this rule set only (7.5) */
        }
        s = pdos_shadow_get(dk, dkey, rs, 0);
        if (s == NULL) {
            continue;
        }
        o = s->owner != 0u ? &g_owner[s->owner - 1u] : NULL;
        if (o != NULL && o->used && o->h.on_draw != NULL && o->h.on_draw(s, d, o->ctx)) {
            continue;
        }
        note_unexplained(dk, dkey, d, rs);
    }
}

static void resize_shadow(PdosShadow *s, int32_t dw, int32_t dh)
{
    int32_t w, h;
    int was_att = s == g_att;
    if (s->ext) {
        free_shadow(s);                                     /* page 0 stays; made again when needed */
        return;
    }
    if (was_att) {
        n_detach();                                         /* D5a (S4): page 0 is never resized */
    }
    shadow_size_for(s->res, dw, dh, &w, &h);
    pdos_surf_resize(s->surf, pdos_surf_unit(s->surf) * w, pdos_surf_unit(s->surf) * h);   /* OPT-GFX-PC98-05 */
    s->dev_w = dw;
    s->dev_h = dh;
    if (s->kind == PDOS_SK_WINDOW && s->owner == 0u) {      /* D5a (S4): black at the new size, no content */
        (void)pdos_surf_take_damage(&s->own);
        s->gen_mark = s->own.gen;
        s->sync_gen = s->own.gen;
    }
    if (was_att) {
        n_attach(s);                                        /* page 0 keeps what it shows (O1) */
    }
    if (s->owner != 0u && g_owner[s->owner - 1u].used && g_owner[s->owner - 1u].h.on_resize != NULL) {
        g_owner[s->owner - 1u].h.on_resize(s, dw, dh, g_owner[s->owner - 1u].ctx);
    }
}

/* ---- extension D6a: GR_PortDataToBitmap 10B8:0E36 (draft B 7.1; pdos_shadow.h) ---------------------- */
/* the 16-bit word at a far pointer plus an offset (offset arithmetic without a segment carry) */
static int rd16_at(uint32_t vptr, uint16_t off, uint16_t *v)
{
    uint8_t b[2];
    uint32_t p = (vptr & 0xFFFF0000u) | ((vptr + off) & 0xFFFFu);
    if (q_read(p, b, 2u) < 2u) {
        return 0;
    }
    *v = (uint16_t)(b[0] | (b[1] << 8));
    return 1;
}

/* GR_PortDataToBitmap(port, freeRawBits): at the entry the port's hdc (+0x18) and hBitmap (+0x1A), from the
 * far pointer of the first argument; at the exit the call and every call above it end */
static void pdb_probe(const ObsProbe *p)
{
    if (p->id != OBS_P_GR_PortDataToBitmap) {
        return;
    }
    if (p->phase == OBS_ENTER) {
        uint8_t a[4];
        uint32_t port;
        Pdb *c;
        if (g_npdb >= PDB_MAX) {
            pdos_diag_note(PDOS_DIAG_BRACKET_DEEP);
            return;
        }
        c = &g_pdb[g_npdb];
        memset(c, 0, sizeof *c);
        c->ra = p->ra;
        if (q_read(p->arg_base, a, 4u) == 4u) {
            port = (uint32_t)a[0] | ((uint32_t)a[1] << 8) | ((uint32_t)a[2] << 16) | ((uint32_t)a[3] << 24);
            if (!rd16_at(port, 0x18u, &c->hdc) || !rd16_at(port, 0x1Au, &c->old)) {
                c->hdc = 0u;
                c->old = 0u;
            }
        }
        g_npdb++;
    } else if (p->phase == OBS_EXIT) {
        int i;
        OBS_AT_EXIT(OBS_P_GR_PortDataToBitmap);
        for (i = g_npdb - 1; i >= 0; i--) {
            if (g_pdb[i].ra == p->ra) {
                g_npdb = i;                                  /* that call and the ones above it */
                break;
            }
        }
    }
}

/* the delete of the innermost open call's old bitmap while its DC shows another bitmap: 1 when rebound */
static int pdb_delete(uint16_t h)
{
    Pdb *c;
    uint8_t kind = 0;
    uint16_t key = 0;
    if (g_npdb <= 0 || h == 0u) {
        return 0;
    }
    c = &g_pdb[g_npdb - 1];
    if (c->old != h || c->hdc == 0u || !q_dc_target(c->hdc, &kind, &key) || kind != PDOS_SK_BITMAP ||
        key == 0u || key == h) {
        return 0;
    }
    c->old = 0u;                                            /* once per call */
    pdos_shadow_rebind(PDOS_SK_BITMAP, h, key);
    g_rebinds++;
    return 1;
}

uint32_t pdos_shadow_rebinds(void)
{
    return g_rebinds;
}

unsigned pdos_shadow_dropping(uint8_t kind, uint16_t key)
{
    int i;
    unsigned mask = 0u;
    for (i = 0; i < g_nbr; i++) {
        const Br *b = &g_br[i];
        if ((g_mac[b->mac].m.flags & PDOS_MAC_DROP) != 0u && b->has_target && !b->detached && b->tkind == kind &&
            b->tkey == key) {
            mask |= g_mac[b->mac].m.rule_sets;
        }
    }
    return mask & PDOS_RS_ALL;
}
/* ---- end of extension D6a (GR_PortDataToBitmap) -------------------------------------------------- */

void pdos_shadow_on_event(const ObsEvent *e)
{
    int rs;
    ensure_registry();
    switch (e->type) {
    case OBS_BITMAP: {
        uint16_t h = e->u.bmp.hbmp;
        if (e->u.bmp.op == OBS_BMP_CREATE) {
            free_surface_shadows(PDOS_SK_BITMAP, h);        /* a recycled handle starts again */
            g_bw[h] = (uint16_t)(e->u.bmp.w > 0 ? e->u.bmp.w : 0);
            g_bh[h] = (uint16_t)(e->u.bmp.h > 0 ? e->u.bmp.h : 0);
        } else if (e->u.bmp.op == OBS_BMP_DELETE) {
            if (!pdb_delete(h)) {                           /* extension D6a: GR_PortDataToBitmap */
                free_surface_shadows(PDOS_SK_BITMAP, h);
            }
            g_bw[h] = 0u;
            g_bh[h] = 0u;
        } else {
            /* raw bits to a bitmap (palace, leader, city view): the scene renderer's through its macros;
             * otherwise unexplained when the bitmap has a shadow and no bracket owns it */
            ObsDraw d;
            unsigned dropped;
            memset(&d, 0, sizeof d);
            d.op = OBS_OP_BITBLT;
            d.hbmp = h;
            d.rect.l = e->u.bmp.r.l;
            d.rect.t = e->u.bmp.r.t;
            d.rect.r = e->u.bmp.r.r;
            d.rect.b = e->u.bmp.r.b;
            bind_pending(PDOS_SK_BITMAP, h);
            dropped = drop_event(PDOS_SK_BITMAP, h, &d);
            /* extension D6a: OBS_BMP_DAMAGE (w16_target_done's damage of a memory DC's bitmap, gdi_dc.c) comes
             * just before the OBS_DRAW event of the same drawing (obs_lint: every funnel call lies in a
             * function that emits OBS_DRAW), which is judged on its own: only raw bits count here */
            for (rs = 0; rs < 2 && e->u.bmp.op == OBS_BMP_BITS; rs++) {
                if ((dropped & PDOS_RSBIT(rs)) == 0u && pdos_shadow_find(PDOS_SK_BITMAP, h, rs) != NULL) {
                    note_unexplained(PDOS_SK_BITMAP, h, &d, rs);
                }
            }
        }
        break;
    }
    case OBS_DLG_CREATE:
        g_wdlg[e->hwnd] = e->u.create.tmpl;
        break;
    case OBS_WND_CREATE:
        g_wdlg[e->hwnd] = 0u;
        free_surface_shadows(PDOS_SK_WINDOW, e->hwnd);
        break;
    case OBS_WND_DESTROY:
        free_surface_shadows(PDOS_SK_WINDOW, e->hwnd);
        g_wdlg[e->hwnd] = 0u;
        if (g_nwin == e->hwnd) {
            g_nwin = 0u;
        }
        break;
    case OBS_WND_RECT:
        if (e->u.rect.sized) {
            for (rs = 0; rs < 2; rs++) {
                PdosShadow *s = pdos_shadow_find(PDOS_SK_WINDOW, e->hwnd, rs);
                int32_t dw, dh;
                if (s != NULL && q_wnd_client(e->hwnd, &dw, &dh) && (dw != s->dev_w || dh != s->dev_h)) {
                    resize_shadow(s, dw, dh);
                }
            }
        }
        break;
    case OBS_DRAW:
        on_draw(e);
        break;
    default:
        break;
    }
    n_sync();                                               /* D5a (S4): the event's drawing reaches page 0 */
}

void pdos_shadow_rebind(uint8_t kind, uint16_t old_key, uint16_t new_key)
{
    int rs;
    int i;
    if (old_key == new_key) {
        return;
    }
    ensure_registry();
    /* extension D6a (S8): the brackets on the new handle lose their surface (S7's recycled handle) ... */
    for (i = 0; i < g_nbr; i++) {
        Br *b = &g_br[i];
        if (b->has_target && !b->detached && b->tkind == kind && b->tkey == new_key) {
            b->detached = 1u;
            pdos_diag_note(PDOS_DIAG_DETACHED);
        }
    }
    for (rs = 0; rs < 2; rs++) {
        PdosShadow *s = pdos_shadow_find(kind, old_key, rs);
        if (s != NULL) {
            PdosShadow *t = pdos_shadow_find(kind, new_key, rs);
            int32_t dw = 0;
            int32_t dh = 0;
            if (t != NULL) {
                free_shadow(t);
            }
            s->key = new_key;
            shk_note(s);                                    /* MODERN-37 */
            /* ... the shadow takes the new surface's size (black, the owner's on_resize; 7.1, 7.5) ... */
            if (dev_size_of(kind, new_key, &dw, &dh) && (dw != s->dev_w || dh != s->dev_h)) {
                resize_shadow(s, dw, dh);
            }
        }
    }
    /* ... and the brackets on the old handle follow it */
    for (i = 0; i < g_nbr; i++) {
        Br *b = &g_br[i];
        if (b->has_target && !b->detached && b->tkind == kind && b->tkey == old_key) {
            b->tkey = new_key;
            b->rec.target_key = new_key;
        }
    }
}

/* ---- probes ---------------------------------------------------------------------------------------- */
static void push_bracket(int mi, const ObsProbe *p, uint32_t group)
{
    const Mac *m = &g_mac[mi];
    Br *b;
    uint8_t kind = 0;
    uint16_t key = 0;
    int has = 0;
    int rs;
    if (m->m.target != NULL) {
        if (!m->m.target(p, &kind, &key, m->m.ctx)) {
            return;                                         /* not ours: no bracket */
        }
        has = 1;
    }
    if (g_nbr >= PDOS_BRACKET_MAX) {
        pdos_diag_note(PDOS_DIAG_BRACKET_DEEP);
        return;
    }
    b = &g_br[g_nbr];
    memset(b, 0, sizeof *b);
    b->mac = mi;
    b->group = group;
    b->probe = *p;
    b->has_target = (uint8_t)has;
    b->tkind = kind;
    b->tkey = key;
    b->rec.target_kind = kind;
    b->rec.target_key = key;
    if ((m->m.flags & PDOS_MAC_DROP) != 0u && has) {
        b->muted = (uint8_t)owned_by_outer(g_nbr, kind, key);
    }
    g_nbr++;
    if (b->muted || m->m.enter == NULL) {
        return;
    }
    for (rs = 0; rs < 2; rs++) {
        PdosShadow *s;
        if ((m->m.rule_sets & PDOS_RSBIT(rs)) == 0u) {
            continue;
        }
        if (!has) {
            m->m.enter(p, NULL, rs, m->m.ctx);              /* the target is fixed by the first event */
            break;
        }
        s = pdos_shadow_get(kind, key, rs, 1);
        if (s != NULL) {
            m->m.enter(p, s, rs, m->m.ctx);
        }
    }
}

static void probe_body(const ObsProbe *p)
{
    int i;
    if ((g_mac_keys[p->id >> 3] & (1u << (p->id & 7u))) == 0u) {
        return;                     /* MODERN-37: no macro's key: no bracket opens or closes (the loops below) */
    }
    if (p->phase == OBS_ENTER) {
        uint32_t group = 0u;
        int any = 0;
        for (i = 0; i < g_nmac; i++) {
            if (g_mac[i].m.key == p->id && ra_ok(&g_mac[i], p)) {
                if (!any) {
                    any = 1;
                    group = ++g_group;
                    if (g_nmark >= PDOS_BRACKET_MAX) {
                        pdos_diag_note(PDOS_DIAG_BRACKET_DEEP);
                        return;
                    }
                    g_mark[g_nmark].id = p->id;
                    g_mark[g_nmark].ra = p->ra;
                    g_mark[g_nmark].group = group;
                    g_nmark++;
                }
                push_bracket(i, p, group);
            }
        }
        return;
    }
    if (p->phase == OBS_EXIT) {
        uint32_t group;
        int mi = -1;
        int known = 0;
        for (i = 0; i < g_nmac; i++) {
            if (g_mac[i].m.key == p->id && ra_ok(&g_mac[i], p)) {
                known = 1;                                  /* an entry from another call site opened nothing */
                break;
            }
        }
        if (!known) {
            return;
        }
        for (i = g_nmark - 1; i >= 0; i--) {
            if (g_mark[i].id == p->id && g_mark[i].ra == p->ra) {
                mi = i;
                break;
            }
        }
        if (mi < 0) {
            pdos_diag_note(PDOS_DIAG_EXIT_ORPHAN);
            return;
        }
        group = g_mark[mi].group;
        if (g_nmark - mi - 1 > 0) {
            /* marks above it lost their exits (9.2: "everything pushed above it"): counted */
            pdos_diag_add(PDOS_DIAG_EXIT_ORPHAN, (uint32_t)(g_nmark - mi - 1));
        }
        g_nmark = mi;                                       /* the mark and everything above it */
        /* groups increase with the stack: the brackets of the discarded marks lie above this group's
         * and close too, without their leave (their function never returned; second review S1) */
        while (g_nbr > 0 && g_br[g_nbr - 1].group >= group) {
            Br *b = &g_br[g_nbr - 1];
            const Mac *m = &g_mac[b->mac];
            int rs;
            if (b->group == group && !b->muted && !b->detached && m->m.leave != NULL) {
                for (rs = 0; rs < 2; rs++) {
                    PdosShadow *s;
                    if ((m->m.rule_sets & PDOS_RSBIT(rs)) == 0u || !b->has_target) {
                        continue;
                    }
                    s = pdos_shadow_find(b->tkind, b->tkey, rs);
                    if (s != NULL) {
                        m->m.leave(p, s, rs, &b->rec, m->m.ctx);
                    }
                }
            }
            g_nbr--;
            if (b->ns3 > 0u) {
                s3_apply(b);                                /* extension D6b (S3): the flushes after the leave */
            }
        }
    }
}

void pdos_shadow_on_probe(const ObsProbe *p)
{
    pdb_probe(p);                                           /* extension D6a: GR_PortDataToBitmap (7.1) */
    probe_body(p);
    n_sync();                                               /* D5a (S4): a leave's drawing reaches page 0 */
}

const ObsProbe *pdos_shadow_context(uint16_t key)
{
    int i;
    for (i = g_nbr - 1; i >= 0; i--) {
        if (g_mac[g_br[i].mac].m.key == key) {
            return &g_br[i].probe;
        }
    }
    return NULL;
}

int pdos_shadow_depth(void)
{
    return g_nbr;
}
