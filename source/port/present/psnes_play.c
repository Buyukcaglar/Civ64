/*
 * psnes_play.c - the SNES graphics' play frame (psnes_play.h; docs/snes-graphics-record.md 13, 14).
 *
 * At each tick the core frame's damage is copied into the play frame.  The map's squares are drawn again into the
 * client's mirror (the whole client: the windowless canvas takes the parts other windows cover from it, wl.c) whenever
 * something they show changed: the view, the snapshot, the region, the core's pixels under it, the active unit's
 * blink phase, a moving unit's step or the waves' step; the mirror then goes into the frame over the client's visible
 * region, less what is drawn over the windows (the open menus' popups, the move or size outline).  The mirror is
 * drawn as indices of the art's table and converted; the indices, the table and the world of the levels out
 * (psnes_zoom.c) are the map layer's SNES sources (pmap_snes_source; record 15), the changed part of the mirror its
 * damage.  The menu bar and
 * the open menus are drawn in place over the core's (psnes_menu.h) when they change or the core draws them again.
 * Nothing of the core or the emulation is written (P0).
 */
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "map/pmap.h"
#include "psnes_dialog.h"
#include "psnes_menu.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "psnes_slots.h"
#include "psnes_status.h"
#include "psnes_world.h"
#include "psnes_zoom.h"

#define FONT_D2 0x120000u               /* the in-game font: 2 bits a pixel, a glyph two 8 x 8 tiles 16 apart */
#define SQ 32                           /* the core's square: frame pixels */
#define EXCL_MAX 16
#define MENU_RECTS (1 + PSNES_MENU_POPUPS)
#define BLINK_US 250000u                /* the active unit's phase */
#define LABEL_INK 0x00F8F8F8u
#define LABEL_SHADOW 0x00000000u

static struct {
    PresentFrame f;
    int have, force;
    uint32_t view_gen, src_gen;
    int32_t cx, cy, cw, ch;
    int nvis, nexcl;
    PresentRect vis[PMAP_VIS_MAX], excl[EXCL_MAX];
    int32_t blink_key, move_key;
    unsigned wave;
    uint32_t rgb[256];
    uint32_t *mir;                      /* the client's SNES pixels, mir_w x mir_h */
    uint8_t *mix, *mold;                /* their indices (rgb), and the last ones (the layer's damage) */
    int32_t mxv, myv;                   /* the view's world origin they were drawn for */
    uint32_t pal_gen;                   /* changes with rgb */
    const uint8_t *ring;                /* the world given to the layer (levels out only; NULL: none) */
    int32_t mir_w, mir_h;
    uint16_t mir_hwnd;                  /* the map window they show (0: none) */
    int menu_force;
    PsnesMenuModel menu;                /* the menu as last drawn */
    int dlg_force;
    PsnesDialogModel dlg;               /* the message box as last drawn */
} g;

unsigned psnes_font_code(int c)
{
    if (c >= '0' && c <= '9') return 0x01u + (unsigned)(c - '0');
    if (c >= 'A' && c <= 'Z') return 0x0Bu + (unsigned)(c - 'A');
    if (c >= 'a' && c <= 'z') return 0x25u + (unsigned)(c - 'a');
    switch (c) {
    case '.': return 0x3Fu;
    case ',': return 0x40u;
    case '\'': return 0x42u;
    case '"': return 0x43u;
    case ':': return 0x44u;
    case '&': return 0x45u;
    case '!': return 0x46u;
    case '?': return 0x47u;
    case '-': return 0x48u;
    case '/': return 0x49u;
    case '(': return 0x4Au;
    case ')': return 0x4Bu;
    case ';': return 0x4Cu;
    case '+': return 0x4Fu;
    case '%': return 0x50u;
    default: return 0u;
    }
}

void psnes_play_reset(void)
{
    g.force = 1;
    g.menu_force = 1;
    g.dlg_force = 1;
    g.view_gen = g.src_gen = 0;
    g.blink_key = g.move_key = -1;
    g.mir_hwnd = 0u;
    g.ring = NULL;
    pmap_snes_source(NULL);             /* the layer's SNES sources go with the frame */
    psnes_status_force();
    psnes_world_force();
}

void psnes_play_free(void)
{
    if (g.have) present_frame_free(&g.f);
    if (g.mir != NULL) host_free(g.mir);
    if (g.mix != NULL) host_free(g.mix);
    if (g.mold != NULL) host_free(g.mold);
    pmap_snes_source(NULL);
    psnes_zoom_free();
    psnes_status_free();
    psnes_world_free();
    memset(&g, 0, sizeof g);
    g.blink_key = g.move_key = -1;
}

PresentFrame *psnes_play_frame(void)
{
    return g.have ? &g.f : NULL;
}

int psnes_play_mirror(uint16_t hwnd, int32_t *cx, int32_t *cy, int32_t *cw, int32_t *ch, const uint32_t **px)
{
    if (hwnd == 0u || g.mir == NULL || g.mir_hwnd != hwnd || g.mir_w != g.cw || g.mir_h != g.ch) return 0;
    *cx = g.cx;
    *cy = g.cy;
    *cw = g.mir_w;
    *ch = g.mir_h;
    *px = g.mir;
    return 1;
}

void psnes_text_ix(const uint8_t *rom, const char *s, int32_t x, int32_t y, uint8_t *px, int32_t stride,
                   const PresentRect *clip)
{
    for (; *s != '\0'; s++, x += 8) {
        unsigned code = psnes_font_code((unsigned char)*s), top = (code / 16u) * 32u + code % 16u, half, r, c;
        if (code == 0u) continue;
        for (half = 0; half < 2u; half++) {
            const uint8_t *src = rom + FONT_D2 + (top + half * 16u) * 16u;
            for (r = 0; r < 8u; r++)
                for (c = 0; c < 8u; c++) {
                    unsigned sh = 7u - c, v = ((src[2u * r] >> sh) & 1u) | ((src[2u * r + 1u] >> sh) & 1u) << 1;
                    int32_t qx = x + (int32_t)c, qy = y + (int32_t)(half * 8u + r);
                    if (v != 0u && qx >= clip->l && qy >= clip->t && qx < clip->r && qy < clip->b)
                        px[(size_t)qy * (size_t)stride + (size_t)qx] =
                            (uint8_t)(v == 1u ? PSNES_IX_LABEL : PSNES_IX_BLACK);
                }
        }
    }
}

#if CIV_OBSERVER
static PsnesMenuModel g_menu_now;       /* the menu at this tick */
static PsnesDialogModel g_dlg_now;      /* the message box at this tick */
static PsnesDialogModel g_fit;          /* the newspaper's box fitted to its headline */

static int fdiv(int32_t n, int32_t d)
{
    return n >= 0 ? (int)(n / d) : -(int)((d - 1 - n) / d);
}

static int wrap(int x)
{
    int r = x % 80;
    return r < 0 ? r + 80 : r;
}

static int inside(const PresentRect *r, int32_t x, int32_t y)
{
    return x >= r->l && x < r->r && y >= r->t && y < r->b;
}

static int excluded(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < g.nexcl; i++)
        if (inside(&g.excl[i], x, y)) return 1;
    return 0;
}

/* a square's 16 x 16 indices at the client point (sx, sy), each pixel 2 x 2, into the mirror */
static void blit(const uint8_t idx[PSNES_SQ * PSNES_SQ], int32_t sx, int32_t sy)
{
    int32_t l = sx > 0 ? sx : 0, t = sy > 0 ? sy : 0, r = sx + SQ, b = sy + SQ, x, y;
    if (r > g.mir_w) r = g.mir_w;
    if (b > g.mir_h) b = g.mir_h;
    for (y = t; y < b; y++) {
        const uint8_t *row = idx + ((y - sy) >> 1) * PSNES_SQ;
        uint8_t *dst = g.mix + (size_t)y * (size_t)g.mir_w;
        for (x = l; x < r; x++) dst[x] = row[(x - sx) >> 1];
    }
}

/* a unit's 16 x 16 indices (0: transparent) at the client point (sx, sy), each pixel 2 x 2, into the mirror */
static void sprite(const uint8_t idx[PSNES_SQ * PSNES_SQ], int32_t sx, int32_t sy)
{
    int32_t x, y;
    for (y = 0; y < SQ; y++)
        for (x = 0; x < SQ; x++) {
            uint8_t v = idx[(y >> 1) * PSNES_SQ + (x >> 1)];
            if (v != 0u && sx + x >= 0 && sy + y >= 0 && sx + x < g.mir_w && sy + y < g.mir_h)
                g.mix[(size_t)(sy + y) * (size_t)g.mir_w + (size_t)(sx + x)] = v;
        }
}

/* text in the in-game font at the client point (x, y), into the mirror */
static void text(const uint8_t *rom, const char *s, int32_t x, int32_t y)
{
    PresentRect clip;
    clip.l = clip.t = 0;
    clip.r = g.mir_w;
    clip.b = g.mir_h;
    psnes_text_ix(rom, s, x, y, g.mix, g.mir_w, &clip);
}

/* the layer's SNES sources: the mirror's indices at the view they were drawn for, the world, the table */
static void publish(void)
{
    PmapSnesSrc src;
    if (g.mix == NULL || g.mir_hwnd == 0u) {
        pmap_snes_source(NULL);
        return;
    }
    src.m = g.mix;
    src.mxv = g.mxv;
    src.myv = g.myv;
    src.mw = g.mir_w;
    src.mh = g.mir_h;
    src.ring = g.ring;
    src.pal = g.rgb;
    src.pal_gen = g.pal_gen;
    src.black = (uint8_t)PSNES_IX_BLACK;
    pmap_snes_source(&src);
}

/* the bounding box (client) of the mirror's indices that differ from the last ones */
static PresentRect changed(void)
{
    PresentRect bb;
    int32_t y;
    memset(&bb, 0, sizeof bb);
    for (y = 0; y < g.mir_h; y++) {
        const uint8_t *a = g.mix + (size_t)y * (size_t)g.mir_w, *b = g.mold + (size_t)y * (size_t)g.mir_w;
        PresentRect c;
        if (memcmp(a, b, (size_t)g.mir_w) == 0) continue;
        for (c.l = 0; a[c.l] == b[c.l]; c.l++) {
        }
        for (c.r = g.mir_w; a[c.r - 1] == b[c.r - 1]; c.r--) {
        }
        c.t = y;
        c.b = y + 1;
        present_rect_union(&bb, &c);
    }
    return bb;
}
/* the mirror into the frame over the client's visible region, less the exclusions */
static void show(void)
{
    int i;
    for (i = 0; i < g.nvis; i++) {
        PresentRect r = g.vis[i];
        int32_t x, y;
        if (r.l < g.cx) r.l = g.cx;
        if (r.t < g.cy) r.t = g.cy;
        if (r.r > g.cx + g.mir_w) r.r = g.cx + g.mir_w;
        if (r.b > g.cy + g.mir_h) r.b = g.cy + g.mir_h;
        present_rect_clip(&r, g.f.w, g.f.h);
        if (present_rect_empty(&r)) continue;
        for (y = r.t; y < r.b; y++) {
            const uint32_t *src = g.mir + (size_t)(y - g.cy) * (size_t)g.mir_w;
            uint32_t *dst = g.f.px + (size_t)y * (size_t)g.f.w;
            if (g.nexcl == 0) {
                memcpy(dst + r.l, src + (r.l - g.cx), (size_t)(r.r - r.l) * sizeof *dst);
                continue;
            }
            for (x = r.l; x < r.r; x++)
                if (!excluded(x, y)) dst[x] = src[x - g.cx];
        }
    }
}

/* the latest map snapshot as the squares show it: the initial map before the core sets its viewer mask
 * (SetMapViewAndRedraw) with the human's bit, as the other native profiles take it
 * (docs/native-settler-visibility-20261028.md); the snapshot itself is unchanged */
static const PmapSrc *source(PmapSrc *initial)
{
    const PmapView *v = pmap_view_current();
    const PmapSrc *s = pmap_src_current();
    if (v->constructor_initial && s->viewer_mask == 0 && s->human > 0 && s->human < 8 && !s->reveal &&
        !s->draw_mode && !s->city_mode) {
        *initial = *s;
        initial->viewer_mask = (int16_t)(1 << s->human);
        return initial;
    }
    return s;
}

static int map(const PsnesMapArt *a, const uint8_t *rom, uint64_t now, const PsnesBlink *b, const PsnesMove *mv,
               const PresentRect *dmg)
{
    const PmapMap *m = pmap_map_current();
    const PmapView *v = pmap_view_current();
    PmapSrc initial;
    const PmapSrc *s = source(&initial);
    PresentRect client, cut, excl[EXCL_MAX];
    uint32_t rgb[256];
    size_t i;
    int diff;
    int nexcl, redraw = g.force, x0, x1, y0, y1, wx, wy, bx = -1, by = -1, phase = 0, mx = -1, my = -1;
    unsigned wave = (unsigned)((now * 60u / 1000000u) / PSNES_WAVE_FRAMES) % PSNES_WAVE_STEPS;
    int32_t key = -1, mkey = -1;
    uint8_t brec[12];
    if (m->hwnd == 0u || !m->shown || m->iconic || m->nvis <= 0 || v->gen == 0u || v->hwnd != m->hwnd ||
        s->gen == 0u || m->cw <= 0 || m->ch <= 0) {
        g.force = 1;
        g.mir_hwnd = 0u;
        publish();
        return 0;
    }
    client.l = m->cx;
    client.t = m->cy;
    client.r = m->cx + m->cw;
    client.b = m->cy + m->ch;
    nexcl = pmap_map_exclusions(excl, EXCL_MAX);
    if (nexcl > EXCL_MAX) nexcl = EXCL_MAX;
    if (nexcl < 0) nexcl = 0;
    if (b != NULL && b->on && b->civ >= 0 && b->civ <= 7 && b->unit >= 0 && b->unit < 128) {
        phase = (int)(((now - (now >= b->t0 ? b->t0 : now)) / BLINK_US) & 1u);
        key = (int32_t)(phase << 16 | (b->civ * 128 + b->unit));
    }
    if (mv != NULL && mv->active && mv->frame >= 0 && mv->civ >= 0 && mv->civ <= 7 && mv->unit >= 0 &&
        mv->unit < 128 && mv->record[1] < 80u && mv->record[2] < 50u) {
        mx = mv->record[1];
        my = mv->record[2];
        mkey = (int32_t)((mv->frame + 1) << 16 | (mv->civ * 128 + mv->unit));
    }
    cut = client;
    if (dmg != NULL && !present_rect_empty(dmg)) {
        if (cut.l < dmg->l) cut.l = dmg->l;
        if (cut.t < dmg->t) cut.t = dmg->t;
        if (cut.r > dmg->r) cut.r = dmg->r;
        if (cut.b > dmg->b) cut.b = dmg->b;
        if (!present_rect_empty(&cut)) redraw = 1;
    }
    if (v->gen != g.view_gen || s->gen != g.src_gen || m->cx != g.cx || m->cy != g.cy || m->cw != g.cw ||
        m->ch != g.ch || m->nvis != g.nvis || memcmp(m->vis, g.vis, (size_t)m->nvis * sizeof g.vis[0]) != 0 ||
        nexcl != g.nexcl || memcmp(excl, g.excl, (size_t)nexcl * sizeof excl[0]) != 0 || wave != g.wave ||
        key != g.blink_key || mkey != g.move_key || g.mir_hwnd != m->hwnd)
        redraw = 1;
    if (!redraw) return 0;
    /* the same mirror for the same view: the layer is damaged where its indices change */
    diff = g.mix != NULL && g.mir_w == m->cw && g.mir_h == m->ch && g.mir_hwnd == m->hwnd && g.mxv == v->xv &&
           g.myv == v->yv;
    if (g.mir == NULL || g.mir_w != m->cw || g.mir_h != m->ch) {
        size_t n = (size_t)m->cw * (size_t)m->ch;
        if (g.mir != NULL) host_free(g.mir);
        if (g.mix != NULL) host_free(g.mix);
        if (g.mold != NULL) host_free(g.mold);
        g.mir = (uint32_t *)host_alloc(n * sizeof *g.mir);
        g.mix = (uint8_t *)host_alloc(n);
        g.mold = (uint8_t *)host_alloc(n);
        g.mir_w = m->cw;
        g.mir_h = m->ch;
    }
    if (diff) memcpy(g.mold, g.mix, (size_t)g.mir_w * (size_t)g.mir_h);
    g.force = 0;
    g.view_gen = v->gen;
    g.src_gen = s->gen;
    g.cx = m->cx;
    g.cy = m->cy;
    g.cw = m->cw;
    g.ch = m->ch;
    g.nvis = m->nvis;
    memcpy(g.vis, m->vis, (size_t)m->nvis * sizeof g.vis[0]);
    g.nexcl = nexcl;
    memcpy(g.excl, excl, (size_t)nexcl * sizeof excl[0]);
    g.wave = wave;
    g.blink_key = key;
    g.move_key = mkey;
    g.mir_hwnd = m->hwnd;
    g.mxv = v->xv;
    g.myv = v->yv;
    memcpy(rgb, a->rgb, sizeof rgb);
    memcpy(rgb + 96, a->wave[wave], sizeof a->wave[0]);
    rgb[PSNES_IX_LABEL] = LABEL_INK;
    rgb[PSNES_IX_BLACK] = LABEL_SHADOW;
    if (memcmp(rgb, g.rgb, sizeof rgb) != 0) {
        memcpy(g.rgb, rgb, sizeof rgb);
        g.pal_gen++;                    /* the layer converts its image again (the waves' step) */
    }
    if (key >= 0) {
        memcpy(brec, s->unit(s, b->civ, b->unit), sizeof brec);
        bx = brec[1];
        by = brec[2];
    }
    x0 = fdiv(v->xv, SQ);
    x1 = fdiv(v->xv + m->cw - 1, SQ);
    y0 = fdiv(v->yv, SQ);
    y1 = fdiv(v->yv + m->ch - 1, SQ);
    for (wy = y0; wy <= y1; wy++)
        for (wx = x0; wx <= x1; wx++) {
            PsnesSq q;
            uint8_t idx[PSNES_SQ * PSNES_SQ];
            psnes_map_sq(&q, s, wx, wy);
            if (mx >= 0 && wrap(wx) == mx && wy == my && !q.black) {
                /* the square it leaves: the next unit of its stack, if any */
                unsigned next = mv->record[10];
                psnes_map_draw(a, &q, 0, idx);
                if (next < 128u && (int)next != mv->unit) {
                    const uint8_t *r = s->unit(s, mv->civ, (int)next);
                    (void)psnes_map_unit(a, mv->civ, r[3], r[0], 0, idx);
                }
            } else if (key >= 0 && wrap(wx) == bx && wy == by && !q.black) {
                psnes_map_draw(a, &q, 0, idx);
                if (phase == 0) (void)psnes_map_unit(a, b->civ, brec[3], brec[0], brec[10] != 0xFFu, idx);
            } else {
                psnes_map_draw(a, &q, 1, idx);
            }
            blit(idx, wx * SQ - v->xv, wy * SQ - v->yv);
        }
    if (mx >= 0) {
        /* the moving unit, 4 frame pixels (2 of its own) a step in its direction, from its column nearest the view */
        PsnesSq q;
        int col = x0 + wrap(mx - x0);
        psnes_map_sq(&q, s, mx, my);
        if (!q.black && col <= x1 + 1) {
            uint8_t idx[PSNES_SQ * PSNES_SQ];
            memset(idx, 0, sizeof idx);
            if (psnes_map_unit(a, mv->civ, mv->record[3], mv->record[0], 0, idx))
                sprite(idx, col * SQ - v->xv + 4 * mv->frame * mv->dx, my * SQ - v->yv + 4 * mv->frame * mv->dy);
        }
    }
    /* the city names under their squares (centred as DrawCityLabels centres them) */
    for (wy = y0 - 1; wy <= y1; wy++)
        for (wx = x0 - 4; wx <= x1 + 4; wx++) {
            PsnesSq q;
            char name[32];
            size_t n;
            if (wy < 0 || wy >= 50) continue;
            psnes_map_sq(&q, s, wx, wy);
            if (!q.city || q.ci < 0) continue;
            (void)snprintf(name, sizeof name, "%s", s->name(s, s->city(s, q.ci)[0x16]));
            n = psnes_names_swap(name, sizeof name);   /* a Zulu city as the edition's Japanese (record 42) */
            text(rom, name, wx * SQ - v->xv + SQ / 2 - (int32_t)(4u * n), wy * SQ - v->yv + SQ + 2);
        }
    for (i = 0; i < (size_t)g.mir_w * (size_t)g.mir_h; i++) g.mir[i] = g.rgb[g.mix[i]];
    show();
    present_frame_damage(&g.f, client);
    publish();
    if (diff) {
        PresentRect bb = changed();
        if (!present_rect_empty(&bb))
            pmap_snes_damage((int64_t)g.mxv + bb.l, (int64_t)g.myv + bb.t, (int64_t)g.mxv + bb.r,
                             (int64_t)g.myv + bb.b, 0);
    }
    return 1;
}

/* the World Map window (psnes_world.c): the cross on the active unit's square while the map hides the unit */
static void world(const PsnesMapArt *a, uint64_t now, const PsnesBlink *b, const PresentRect *dmg)
{
    PmapSrc initial;
    const PmapSrc *s = source(&initial);
    int bx = -1, by = -1;
    if (s->gen != 0u && b != NULL && b->on && b->civ >= 0 && b->civ <= 7 && b->unit >= 0 && b->unit < 128 &&
        (((now - (now >= b->t0 ? b->t0 : now)) / BLINK_US) & 1u) != 0u) {
        const uint8_t *r = s->unit(s, b->civ, b->unit);
        if (r[1] < 80u && r[2] < 50u) {
            bx = r[1];
            by = r[2];
        }
    }
    (void)psnes_world_update(&g.f, a, s, dmg, bx, by);
}

/* the world of the levels out brought up to date and given to the layer (none at the other levels: it is not kept
 * up to date there) */
static void zoom(const PsnesMapArt *a, const uint8_t *rom)
{
    PmapSrc initial;
    const uint8_t *ring = NULL;
    if (g.mir_hwnd != 0u && pmap_level() < 0 && psnes_zoom_update(a, rom, source(&initial)) >= 0)
        ring = psnes_zoom_world();
    if (ring != g.ring) {
        g.ring = ring;
        publish();
    }
}

static int meets(const PresentRect *a, const PresentRect *b)
{
    return a->l < b->r && b->l < a->r && a->t < b->b && b->t < a->b;
}

/* the menu bar and the open menus, drawn again when they changed or the core drew over them */
static void menu(const uint8_t *rom, const PresentRect *dmg)
{
    PresentRect was[MENU_RECTS], now[MENU_RECTS];
    int nwas, nnow, redraw = g.menu_force, i;
    (void)psnes_menu_read(&g_menu_now, pmap_map_current()->hwnd);
    if (memcmp(&g_menu_now, &g.menu, sizeof g.menu) != 0) redraw = 1;
    nwas = psnes_menu_rects(&g.menu, was, MENU_RECTS);
    nnow = psnes_menu_rects(&g_menu_now, now, MENU_RECTS);
    for (i = 0; !redraw && dmg != NULL && !present_rect_empty(dmg) && i < nwas; i++)
        if (meets(&was[i], dmg)) redraw = 1;
    if (!redraw) return;
    g.menu_force = 0;
    memcpy(&g.menu, &g_menu_now, sizeof g.menu);
    psnes_menu_draw(&g.f, rom, &g.menu);
    for (i = 0; i < nnow; i++) {
        PresentRect r = now[i];
        present_rect_clip(&r, g.f.w, g.f.h);
        if (!present_rect_empty(&r)) present_frame_damage(&g.f, r);
    }
}

static void unite(PresentRect *d, const PresentRect *r)
{
    if (present_rect_empty(r)) return;
    if (present_rect_empty(d)) {
        *d = *r;
        return;
    }
    if (r->l < d->l) d->l = r->l;
    if (r->t < d->t) d->t = r->t;
    if (r->r > d->r) d->r = r->r;
    if (r->b > d->b) d->b = r->b;
}

/* the message box read; when it changed, the places of the last and the new one come back from the core's frame
 * (d) and the box is drawn again (1) */
static int dialog_changed(const uint8_t *rom, PresentRect *d)
{
    if (!psnes_slots_play(g.f.w, g.f.h, &g_dlg_now)) (void)psnes_dialog_read(rom, &g_dlg_now);   /* the save page */
    if (!g.dlg_force && memcmp(&g_dlg_now, &g.dlg, sizeof g.dlg) == 0) return 0;
    if (g.dlg.hwnd != 0u) unite(d, &g.dlg.box);
    if (g_dlg_now.hwnd != 0u) unite(d, &g_dlg_now.box);
    if ((g.dlg.hwnd != 0u && g.dlg.backdrop) || (g_dlg_now.hwnd != 0u && g_dlg_now.backdrop)) {
        /* the launch's black screen came or went: everything drawn again */
        PresentRect all = {0, 0, g.f.w, g.f.h};
        unite(d, &all);
        g.force = 1;
        g.menu_force = 1;
    }
    return 1;
}

/* 1 when the mirror covers all of r (the map below a window over it) */
static int over_map(const PresentRect *r)
{
    return g.mir != NULL && g.mir_hwnd != 0u && r->l >= g.cx && r->t >= g.cy && r->r <= g.cx + g.mir_w &&
           r->b <= g.cy + g.mir_h;
}

/* the mirror into the frame over the parts v of a window over the map, less the exclusions */
static void below(const PresentRect *v, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        PresentRect r = v[i];
        int32_t x, y;
        present_rect_clip(&r, g.f.w, g.f.h);
        if (present_rect_empty(&r) || !over_map(&r)) continue;
        for (y = r.t; y < r.b; y++) {
            const uint32_t *src = g.mir + (size_t)(y - g.cy) * (size_t)g.mir_w;
            uint32_t *dst = g.f.px + (size_t)y * (size_t)g.f.w;
            for (x = r.l; x < r.r; x++)
                if (!excluded(x, y)) dst[x] = src[x - g.cx];
        }
    }
}

/* the message box over the core's dialog, drawn again when it changed or the core drew over it; the newspaper's
 * fitted to its headline over the map below its window */
static void dialog(const PsnesMapArt *a, const uint8_t *rom, const PresentRect *dmg, int changed)
{
    if (g_dlg_now.hwnd != 0u && g_dlg_now.backdrop) {
        /* the launch (C2:6A12): the edition's box alone on its black screen; the menu bar again over it */
        if (changed || (dmg != NULL && !present_rect_empty(dmg))) {
            PresentRect all = {0, 0, g.f.w, g.f.h};
            memset(g.f.px, 0, (size_t)g.f.w * (size_t)g.f.h * sizeof *g.f.px);
            psnes_dialog_draw(&g.f, rom, &g_dlg_now, a);
            present_frame_damage(&g.f, all);
            g.menu_force = 1;
        }
    } else if (g_dlg_now.hwnd != 0u && (changed || (dmg != NULL && meets(&g_dlg_now.box, dmg)))) {
        PresentRect r = g_dlg_now.box;
        if (g_dlg_now.kind == PSNES_DLG_NEWS && over_map(&g_dlg_now.box)) {
            below(g_dlg_now.vis, g_dlg_now.nvis);
            psnes_dialog_fit(rom, &g_dlg_now, &g_fit);
            psnes_dialog_draw(&g.f, rom, &g_fit, a);
        } else {
            psnes_dialog_draw(&g.f, rom, &g_dlg_now, a);
        }
        present_rect_clip(&r, g.f.w, g.f.h);
        if (!present_rect_empty(&r)) present_frame_damage(&g.f, r);
    }
    g.dlg_force = 0;
    memcpy(&g.dlg, &g_dlg_now, sizeof g.dlg);
}
#endif

int psnes_play_update(const PsnesMapArt *a, const uint8_t *rom, const PresentFrame *core,
                      const PresentRect *core_damage, uint64_t now_us, const PsnesBlink *blink,
                      const PsnesMove *move)
{
    PresentRect d;
    int32_t y;
#if CIV_OBSERVER
    int dlg, mapped;
#endif
    if (a == NULL || rom == NULL || core == NULL || core->px == NULL || core->w < 1 || core->h < 1) return 0;
    d = core_damage != NULL ? *core_damage : (PresentRect){0, 0, 0, 0};
    if (!g.have || g.f.w != core->w || g.f.h != core->h) {
        if (g.have) present_frame_free(&g.f);
        present_frame_init(&g.f, core->w, core->h);
        g.have = 1;
        g.force = 1;
        g.menu_force = 1;
        d.l = d.t = 0;
        d.r = core->w;
        d.b = core->h;
    }
#if CIV_OBSERVER
    dlg = dialog_changed(rom, &d);
#endif
    present_rect_clip(&d, core->w, core->h);
    if (!present_rect_empty(&d)) {
        for (y = d.t; y < d.b; y++) {
            size_t at = (size_t)y * (size_t)core->w + (size_t)d.l;
            memcpy(g.f.px + at, core->px + at, (size_t)(d.r - d.l) * sizeof *core->px);
        }
        present_frame_damage(&g.f, d);
    }
#if CIV_OBSERVER
    mapped = 0;
    if (g_dlg_now.hwnd == 0u || !g_dlg_now.backdrop) {     /* the launch's black screen: no map below */
        mapped = map(a, rom, now_us, blink, move, &d);
        (void)psnes_status_update(&g.f, a, rom, core, &d);
        world(a, now_us, blink, &d);
        zoom(a, rom);
    }
    dialog(a, rom, &d, dlg || (mapped && (g_dlg_now.kind == PSNES_DLG_NEWS || g_dlg_now.hwnd == PSNES_SLOTS_HWND)));
    menu(rom, &d);
#else
    (void)now_us;
    (void)blink;
    (void)move;
#endif
    return 1;
}
