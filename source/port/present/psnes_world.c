/*
 * psnes_world.c - the SNES graphics' World Map window (psnes_world.h; docs/snes-graphics-record.md 17).
 *
 * The art is read from the user's cartridge image at fixed addresses (the entries D2:9916, the display codes'
 * entries C2:F413, the colours D2:A516 and the civilizations' C2:F20A); the frame's three colours are the World Map
 * dump's object colours (the analysis viewer, build/snes-analysis/emu), no cartridge bytes here.  The window is drawn
 * into its own client image, then into the frame over its visible region less the exclusions, as the Status window
 * is (psnes_status.c).  Nothing of the core or the emulation is written (P0).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "map/pmap.h"
#include "psnes_map.h"
#include "psnes_ppu.h"
#include "psnes_world.h"

#define ROM(b, a) ((((uint32_t)(b) & 0x3Fu) << 16) | (uint32_t)(a))
#define ENTRIES ROM(0xD2, 0x9916)
#define ENTRY_OF ROM(0xC2, 0xF413)
#define COLOURS ROM(0xD2, 0xA516)
#define CIV_COLOURS ROM(0xC2, 0xF20A)   /* the tribes 1..7 (each pair's) */
#define C_CIV 0x31u                     /* the civilizations' colours 31h..37h */
#define C_DARK 0x6Du                    /* the cross's dark half (set at run time; black in the dumps) */
#define INK PSNES_WORLD_INK
#define EDGE PSNES_WORLD_EDGE
#define CORNER PSNES_WORLD_CORNER
#define EXCL_MAX 16

static uint16_t word(const uint8_t *rom, uint32_t o)
{
    return (uint16_t)(rom[o] | rom[o + 1u] << 8);
}

/* the most frequent of the n colour numbers px[at[]], a tie to the first */
static uint8_t most(const uint8_t *px, const uint8_t *at, unsigned n)
{
    unsigned i, j, best = 0, count = 0;
    for (i = 0; i < n; i++) {
        unsigned k = 0;
        for (j = 0; j < n; j++) k += px[at[j]] == px[at[i]] ? 1u : 0u;
        if (k > count) {
            count = k;
            best = i;
        }
    }
    return px[at[best]];
}

int psnes_world_art_init(PsnesWorldArt *w, const uint8_t *rom, uint32_t size)
{
    static const uint8_t all[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
    static const uint8_t quarter[4][4] = {{0, 1, 4, 5}, {2, 3, 6, 7}, {8, 9, 12, 13}, {10, 11, 14, 15}};
    unsigned e, r, c, k, i;
    if (w == NULL) return 0;
    memset(w, 0, sizeof *w);
    if (rom == NULL || size < COLOURS + 256u) return 0;
    for (e = 0; e < PSNES_WORLD_ENTRIES; e++) {
        const uint8_t *t = rom + ENTRIES + 32u * e;
        for (r = 0; r < 4u; r++)
            for (c = 0; c < 4u; c++) {
                unsigned v = 0;
                /* plane k: the half k >> 2 (16 bytes), the pair (k >> 1) & 1 (8 bytes), the row's byte k & 1 */
                for (k = 0; k < 8u; k++)
                    v |= ((unsigned)(t[16u * (k >> 2) + 8u * ((k >> 1) & 1u) + 2u * r + (k & 1u)] >> (7u - c)) & 1u)
                         << k;
                w->px[e][4u * r + c] = (uint8_t)(v & 0x7Fu);
            }
        w->one[e] = most(w->px[e], all, 16u);
        for (i = 0; i < 4u; i++) w->four[e][i] = most(w->px[e], quarter[i], 4u);
    }
    for (i = 0; i < 256u; i++) w->entry[i] = rom[ENTRY_OF + i];
    for (i = 0; i < 128u; i++) w->rgb[i] = psnes_ppu_xrgb(word(rom, COLOURS + 2u * i));
    for (i = 0; i < 7u; i++) w->rgb[C_CIV + i] = psnes_ppu_xrgb(word(rom, CIV_COLOURS + 2u * i));
    w->rgb[C_DARK] = 0u;
    w->ok = 1;
    return 1;
}

unsigned psnes_world_entry(const PsnesWorldArt *w, int unseen, int city, int owner, unsigned code)
{
    unsigned e;
    if (unseen) return PSNES_WORLD_UNSEEN;
    if (city) return owner >= 1 && owner <= 7 ? PSNES_WORLD_CITY + (unsigned)owner : PSNES_WORLD_CITY + 8u;
    e = w->entry[code & 0xFFu];
    if ((code & 0x80u) != 0u && (e == 0u || e > PSNES_WORLD_CITY)) e = w->entry[code & 0x7Fu];
    return e < PSNES_WORLD_ENTRIES ? e : PSNES_WORLD_UNSEEN;
}

static void put(uint32_t *px, int32_t cw, int32_t ch, int32_t x, int32_t y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < cw && y < ch) px[(size_t)y * (size_t)cw + (size_t)x] = c;
}

/* square entry e, s x s pixels from (x, y) */
static void square(uint32_t *px, int32_t cw, int32_t ch, int32_t x, int32_t y, int32_t s, const PsnesWorldArt *w,
                   unsigned e)
{
    if (s == 1) {
        put(px, cw, ch, x, y, w->rgb[w->one[e]]);
        return;
    }
    put(px, cw, ch, x, y, w->rgb[w->four[e][0]]);
    put(px, cw, ch, x + 1, y, w->rgb[w->four[e][1]]);
    put(px, cw, ch, x, y + 1, w->rgb[w->four[e][2]]);
    put(px, cw, ch, x + 1, y + 1, w->rgb[w->four[e][3]]);
}

/* the edition's view frame on FrameRect's rectangle r: white lines, each corner's three neighbours gray and the
 * corner dark (one too small for that: white) */
static void frame(uint32_t *px, int32_t cw, int32_t ch, const PresentRect *r)
{
    int32_t l = r->l, t = r->t, R = r->r - 1, B = r->b - 1, x, y;
    int round = R - l >= 4 && B - t >= 4;
    int32_t in = round ? 2 : 0;
    if (R < l || B < t) return;
    for (x = l + in; x <= R - in; x++) {
        put(px, cw, ch, x, t, INK);
        put(px, cw, ch, x, B, INK);
    }
    for (y = t + in; y <= B - in; y++) {
        put(px, cw, ch, l, y, INK);
        put(px, cw, ch, R, y, INK);
    }
    if (!round) return;
    put(px, cw, ch, l + 1, t, EDGE);
    put(px, cw, ch, l, t + 1, EDGE);
    put(px, cw, ch, l + 1, t + 1, EDGE);
    put(px, cw, ch, R - 1, t, EDGE);
    put(px, cw, ch, R, t + 1, EDGE);
    put(px, cw, ch, R - 1, t + 1, EDGE);
    put(px, cw, ch, l + 1, B, EDGE);
    put(px, cw, ch, l, B - 1, EDGE);
    put(px, cw, ch, l + 1, B - 1, EDGE);
    put(px, cw, ch, R - 1, B, EDGE);
    put(px, cw, ch, R, B - 1, EDGE);
    put(px, cw, ch, R - 1, B - 1, EDGE);
    put(px, cw, ch, l, t, CORNER);
    put(px, cw, ch, R, t, CORNER);
    put(px, cw, ch, l, B, CORNER);
    put(px, cw, ch, R, B, CORNER);
}

void psnes_world_draw(uint32_t *px, int32_t cw, int32_t ch, const PsnesWorldModel *m, const PsnesWorldArt *w)
{
    int32_t s = m->scale == 1 ? 1 : 2;
    int32_t wx = m->ox > 0 ? m->ox - 80 * s : m->ox + 80 * s;      /* 1210:0F03: the copy to one side */
    int x, y, i;
    if (px == NULL || cw < 1 || ch < 1) return;
    for (i = 0; i < cw * ch; i++) px[i] = 0u;
    for (y = 0; y < PSNES_WORLD_H; y++)
        for (x = 0; x < PSNES_WORLD_W; x++) {
            unsigned e = m->sq[y][x] < PSNES_WORLD_ENTRIES ? m->sq[y][x] : PSNES_WORLD_UNSEEN;
            square(px, cw, ch, m->ox + s * x, m->oy + s * y, s, w, e);
            square(px, cw, ch, wx + s * x, m->oy + s * y, s, w, e);
        }
    for (i = 0; i < m->nframe && i < PSNES_WORLD_FRAMES; i++) frame(px, cw, ch, &m->frame[i]);
}

#if CIV_OBSERVER
static struct {
    PsnesWorldModel m;                  /* as last drawn */
    int have, force;
    uint32_t src_gen;
    int bx, by;
    uint16_t hwnd;                      /* the window as last shown */
    int32_t cx, cy, cw, ch;
    int nvis, nexcl;
    PresentRect vis[PMAP_VIS_MAX];
    PresentRect excl[EXCL_MAX];
    uint32_t *px;                       /* the client's image, pw x ph */
    int32_t pw, ph;
} g = {.force = 1};

void psnes_world_force(void)
{
    g.force = 1;
}

void psnes_world_free(void)
{
    if (g.px != NULL) host_free(g.px);
    g.px = NULL;
    g.pw = g.ph = 0;
    g.have = 0;
    g.force = 1;
}

static int meets(const PresentRect *a, const PresentRect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

static int excluded(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < g.nexcl; i++)
        if (x >= g.excl[i].l && x < g.excl[i].r && y >= g.excl[i].t && y < g.excl[i].b) return 1;
    return 0;
}

/* the model's geometry and frames from the small map */
static void geometry(PsnesWorldModel *m, const PmapSmMap *sm)
{
    PresentRect z;
    int32_t s = sm->scale == 1 ? 1 : 2;
    int k;
    m->scale = s;
    m->ox = sm->fl - sm->view_left * s;
    m->oy = sm->ft - sm->view_top * s;
    if (pmap_smrect_rect(&z)) {
        /* the zoom levels' rectangle and its copies 80 s to either side (pmap_smrect.c) */
        m->nframe = 3;
        for (k = 0; k < 3; k++) {
            m->frame[k] = z;
            m->frame[k].l += (k - 1) * 80 * s;
            m->frame[k].r += (k - 1) * 80 * s;
        }
    } else {
        m->nframe = 1;
        m->frame[0].l = sm->fl;         /* 1210:108A: FrameRect(fl, ft, fr + 2, fb + 2) */
        m->frame[0].t = sm->ft;
        m->frame[0].r = sm->fr + 2;
        m->frame[0].b = sm->fb + 2;
    }
}

int psnes_world_update(PresentFrame *f, const struct PsnesMapArt *a, const struct PmapSrc *s, const PresentRect *dmg,
                       int bx, int by)
{
    static PmapSmMap sm;
    static PsnesWorldModel m;
    PresentRect client, excl[EXCL_MAX];
    int nexcl, draw, show, i, x, y;
    if (f == NULL || a == NULL || s == NULL || !a->world.ok || s->gen == 0u || !pmap_smmap_read(&sm) ||
        sm.hwnd == 0u || !sm.drawn || sm.cw < 1 || sm.ch < 1 || sm.nvis <= 0) {
        g.hwnd = 0u;
        g.force = 1;
        return 0;
    }
    memset(&m, 0, sizeof m);
    geometry(&m, &sm);
    if (g.force || !g.have || s->gen != g.src_gen || bx != g.bx || by != g.by) {
        for (y = 0; y < PSNES_WORLD_H; y++)
            for (x = 0; x < PSNES_WORLD_W; x++) {
                PsnesSq q;
                psnes_map_sq(&q, s, x, y);
                if (!q.black && x == bx && y == by)
                    m.sq[y][x] = PSNES_WORLD_BLINK;
                else
                    m.sq[y][x] = (uint8_t)psnes_world_entry(&a->world, q.black, q.city, q.owner,
                                                            q.black ? 0u : psnes_map_code(a, &q));
            }
        g.src_gen = s->gen;
        g.bx = bx;
        g.by = by;
    } else {
        memcpy(m.sq, g.m.sq, sizeof m.sq);
    }
    client.l = sm.cx;
    client.t = sm.cy;
    client.r = sm.cx + sm.cw;
    client.b = sm.cy + sm.ch;
    nexcl = pmap_map_exclusions(excl, EXCL_MAX);
    if (nexcl > EXCL_MAX) nexcl = EXCL_MAX;
    if (nexcl < 0) nexcl = 0;
    draw = g.force || !g.have || g.px == NULL || g.pw != sm.cw || g.ph != sm.ch || memcmp(&m, &g.m, sizeof m) != 0;
    show = draw || (dmg != NULL && !present_rect_empty(dmg) && meets(dmg, &client)) || sm.hwnd != g.hwnd ||
           sm.cx != g.cx || sm.cy != g.cy || sm.nvis != g.nvis ||
           memcmp(sm.vis, g.vis, (size_t)sm.nvis * sizeof sm.vis[0]) != 0 || nexcl != g.nexcl ||
           memcmp(excl, g.excl, (size_t)nexcl * sizeof excl[0]) != 0;
    if (!show) return 0;
    if (g.px == NULL || g.pw != sm.cw || g.ph != sm.ch) {
        if (g.px != NULL) host_free(g.px);
        g.px = (uint32_t *)host_alloc((size_t)sm.cw * (size_t)sm.ch * sizeof *g.px);
        g.pw = sm.cw;
        g.ph = sm.ch;
    }
    if (draw) {
        psnes_world_draw(g.px, sm.cw, sm.ch, &m, &a->world);
        g.m = m;
        g.have = 1;
    }
    g.force = 0;
    g.hwnd = sm.hwnd;
    g.cx = sm.cx;
    g.cy = sm.cy;
    g.cw = sm.cw;
    g.ch = sm.ch;
    g.nvis = sm.nvis;
    memcpy(g.vis, sm.vis, (size_t)sm.nvis * sizeof sm.vis[0]);
    g.nexcl = nexcl;
    memcpy(g.excl, excl, (size_t)nexcl * sizeof excl[0]);
    for (i = 0; i < sm.nvis; i++) {
        PresentRect r = sm.vis[i];
        if (r.l < client.l) r.l = client.l;
        if (r.t < client.t) r.t = client.t;
        if (r.r > client.r) r.r = client.r;
        if (r.b > client.b) r.b = client.b;
        present_rect_clip(&r, f->w, f->h);
        if (present_rect_empty(&r)) continue;
        for (y = r.t; y < r.b; y++) {
            const uint32_t *src = g.px + (size_t)(y - sm.cy) * (size_t)sm.cw;
            uint32_t *dst = f->px + (size_t)y * (size_t)f->w;
            for (x = r.l; x < r.r; x++)
                if (g.nexcl == 0 || !excluded(x, y)) dst[x] = src[x - sm.cx];
        }
        present_frame_damage(f, r);
    }
    return 1;
}
#else
void psnes_world_force(void)
{
}

void psnes_world_free(void)
{
}

int psnes_world_update(PresentFrame *f, const struct PsnesMapArt *a, const struct PmapSrc *s, const PresentRect *dmg,
                       int bx, int by)
{
    (void)f;
    (void)a;
    (void)s;
    (void)dmg;
    (void)bx;
    (void)by;
    return 0;
}
#endif
