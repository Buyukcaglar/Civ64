/*
 * pmap_check.c - the mirror checks of the harness (pmap.h; extension M, claude/port/docs/verify/
 * ext-d1-draft-D.md 10, M1 of decision C2: key, render, settled under --mirror 1).  Portable C.
 *
 * Each check compares the core's own drawing with the Windows rules of pmap_win.c over live memory
 * (pmap_src_live), at the core's own call:
 *   key      TileCacheLookup 1110:030C entry from DrawMapTile (return address 1110:0579): its key
 *            argument with mw_key of the enclosing DrawMapTile's square (ComputeTileAppearanceKey);
 *   render   TileCacheInsert 1110:01A3 entry from DrawMapTile (1110:05B8): the shape block the core
 *            rendered (RenderTileFromKey into TileNew(32, 32)) with mw_render_key(key, terrain);
 *   settled  DrawTilesToPort 1208:1866 (the map window into the map port, modes 0 and 1) and
 *            RedrawMapRect 1208:1534 (the map window): the port bitmap at the exit with the port
 *            bitmap at the entry redrawn by the rules in the core's order: the squares of
 *            GetVisibleTileRange (RedrawMapSquare at RestoreBlockXY's position, unclipped but by the
 *            bitmap; unseen ones FillRect BLACK_BRUSH, or EraseRect with g_hEraseBrush in
 *            RedrawMapRect and mode 1), then the labels by the core's policy
 *            (CollectVisibleCityLabels 1208:1DD7: the 32-label cap, column-major order, the top row
 *            clamped without moving the pixel origin; DrawCityLabels 1208:1F64: every label whose box
 *            meets the update rectangle, whole).  Mode 1 (the dissolve) draws in the order of its
 *            shuffled table, taken from the entries the call makes, so no random number is drawn
 *            here: RedrawMapSquare (DrawMapTile's part), DrawCityLabels from DrawMapTile's flush
 *            1110:0CF1 (g_autoFlushToWindow is 1: the labels over the square, before its unit),
 *            DrawUnit (the unit) and DrawCityLabels from 1208:1B66 (an erased square).  Mode 2 (a
 *            blit) and other modes draw nothing into the port.
 * A mismatch never stops the run: it writes a line and counts (D 10.1).  Lines (D 10.2):
 *   mirror N virtual_us US kind key|render|settled rect l t r b ok pixels P
 *   mirror N virtual_us US kind ... rect l t r b MISMATCH pixels P first x y core C ours O
 * (settled checks always, key and render checks on a mismatch only: they run at every DrawMapTile),
 * and pmap_mirror_end's "end mirror checks N mismatches M unexplained 0 key K render R settled S
 * keys D units U cities C" (D: distinct key and terrain pairs checked; U, C: distinct unit marks
 * and city states the settled checks drew).
 *
 * Extension D6a (M2; D 10.1, 10.2): --mirror 2 adds the Windows rule set of the map display model
 * (pmap_model.c, which needs the DOS profile's shadow engine, B19) and the present check: at every core
 * present (pmap_on_core_present) the map window's Windows-rule shadow Wn_win against the virtual screen over
 * the client's visible region, less the popups of an open menu and the move or size outline (both drawn on
 * the screen over the windows).  It compares the whole client when the window, its visible region, the
 * exclusions or the shadow changed shape since the last check, else the present's rectangle and the shadow's
 * own damage.  A mismatch writes "mirror N virtual_us US kind present rect l t r b MISMATCH pixels P first x y
 * core C ours O" (screen coordinates; ok present checks are counted only); the model's unexplained events
 * write "unexplained draw|copy|bits|tile virtual_us US surface P|S|Wn op OP rect l t r b after PROBE
 * enter|exit" (2000 at most).  The end line carries the unexplained count (the engine's Windows rule set and
 * the model's own) and, after the fields above, "present P present_mismatched Q present_pixels X
 * present_skipped K present_noshadow Z squares .. unit_draws .. label_calls .. fills .. copies .. tiles ..
 * tiles_outside .. replays .. bits .. dos_deferred .. scaled .. unsized .. resizes .. clipped .. nothing ..
 * bevels ..".
 *
 * Extension D6c (D 10.1 dos-settled): under --mirror 2 every settled call (DrawTilesToPort modes 0 and 1, and
 * RedrawMapRect: the D6c decision, the same calls as settled) also checks the DOS rule set: P_dos (the DOS shadow of
 * the map port's bitmap) at the exit against P_dos at the entry redrawn by the DOS rules (pmap_dos.c) in the same
 * order of the same calls: the squares (DOS layers and the DrawUnit rules of R:1AEA:0E29), the black of an unseen
 * square or an erase (DOS colour 0, the brush's black as the model takes it), the labels of the core's list by the
 * DOS label rule.  A mismatch writes "mirror N virtual_us US kind dos-settled rect l t r b MISMATCH pixels P first x y
 * core C ours O" (C: P_dos's pixel); ok checks are counted only.  A P_dos missing at the entry is black (a shadow is
 * made black); one of another size than the bitmap is skipped (counted).  The end line adds "dos_settled D
 * dos_mismatched X dos_skipped K dos_unexplained U" (U: the DOS map shadows' unexplained events, pmap_model.c) and
 * the DOS rule set's counters.  The screen exclusions of the present check are pmap_screen_exclusions (shared with
 * the map element, pmap_dos.c).
 *
 * P0 (D 1): inside the observer's listener only; every read is a w16q_* query, every drawing goes
 * to this file's own memory through the rules (w16q_draw_on); nothing calls a w16 API, writes the
 * emulation or draws a random number.  The rules' shapes are loaded here too (mw_res_load), which
 * the world canvas notices by pmap_g.n_world_res.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dos/pdos_reskin.h"                   /* extension D6fS-a: pdos_reskin_popups_shown */
#include "dos/pdos_shadow.h"
#include "observe.h"
#include "pmap_int.h"
#include "profile.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

/* the core's globals (claude/src; core/gen/civ_layout.h) */
#define VA_MAP_WINDOW_PORT 0x12B00004u     /* g_mapWindowPort: +0x0A rect (GetClientRect) */
#define VA_MAP_PORT 0x12D84542u            /* g_mapOffscreenPort (GrPort): +0x0C width, +0x0E height */
#define VA_MAP_PORT_HDC 0x12D8455Au        /* its graf's hdc */
#define VA_MAP_PORT_BITMAP 0x12D8455Cu     /* its graf's hBitmap */
#define VA_MAP_WINDOW_DATA 0x1420485Au     /* g_hMapWindowData: GameWindowData, +0x04 clientRect */
#define VA_ERASE_BRUSH 0x1420995Eu         /* g_hEraseBrush (EraseRect 1100:0876) */
#define VA_VIEW_TOP 0x1330400Eu            /* g_mapViewTop */
#define VA_VIEW_LEFT 0x13304010u           /* g_mapViewLeft */
#define VA_SCROLL_Y 0x140800C4u            /* g_mapScrollY */
#define VA_SCROLL_X 0x140800C6u            /* g_mapScrollX */
#define RA_LOOKUP 0x11100579u              /* DrawMapTile's TileCacheLookup call (1110:0576) returns */
#define RA_INSERT 0x111005B8u              /* DrawMapTile's TileCacheInsert call (1110:05B5) returns */
#define RA_LABELS_ERASED 0x12081B69u       /* DrawTilesToPort's DrawCityLabels call (1208:1B66) */
#define M 32                               /* the replay surface's margin (a square's overhang) */
#define OPS_MAX 8192                       /* recorded mode-1 operations (a 2726 x 1600 port: 4,300) */
#define KEYS_MAX 16384                     /* the coverage set of key and terrain pairs */
#define LINES_MAX 2000u                    /* mismatch lines written (all are counted) */

enum { K_KEY = 0, K_RENDER, K_SETTLED, K_PRESENT, K_DOS_SETTLED };   /* K_DOS_SETTLED: extension D6c */
static const char *const kind_name[] = {"key", "render", "settled", "present", "dos-settled"};
#define EXCL_MAX (W16Q_MENU_LEVELS + 4)            /* extension D6a: menu popups and the outline's strips */

/* the operations of a dissolve (mode 1), in the core's order */
enum { OP_ERASE = 0,                       /* EraseRect, then DrawCityLabels (1208:1B4A) */
       OP_TILE,                            /* RedrawMapSquare(x, y): DrawMapTile's part */
       OP_LABELS,                          /* DrawMapTile's flush 1110:0CF1: DrawCityLabels(r) */
       OP_UNIT };                          /* DrawUnit 1110:0DBA from RedrawMapSquare: the unit */
typedef struct Op {
    uint8_t kind;
    int16_t x, y;
    W16Rect r;
} Op;

typedef struct Lab {
    int16_t x, y;                          /* the square's pixel position (port) */
    int16_t id;
} Lab;

static struct {
    int on;
    void (*line)(void *ctx, const char *text);
    void *ctx;
    uint32_t n, mism, lines;
    uint32_t nk[5], mk[5];
    /* extension D6a: --mirror 2 */
    int mmode;                             /* the mirror mode, 1 or 2 */
    uint32_t ux0;                          /* the engine's Windows-rule unexplained count at the start */
    uint64_t present_px;                   /* the pixels compared (a long soak passes 2^32) */
    uint32_t present_skipped, present_noshadow;
    int pv_valid;                          /* the shape of the last present check: */
    PmapMap pv_map;
    PresentRect pv_excl[EXCL_MAX];
    int pv_nx;
    int32_t pv_sw, pv_sh;
    const void *pv_wn;
    /* the enclosing DrawMapTile (entry .. exit) */
    int tile_depth;
    int16_t tx, ty, tsx, tsy;
    /* a settled check between the entry and the exit */
    int open;                              /* 0, 1 DrawTilesToPort, 2 RedrawMapRect */
    char what[64];                         /* the settled line's call: name, mode, operations */
    int mode;
    W16Rect arg;                           /* RedrawMapRect's rectangle */
    uint8_t *pre;                          /* the port bitmap at the entry */
    size_t precap;
    int32_t pw, ph;
    Op *ops;
    int nops, ops_over;
    int16_t last_x, last_y;                /* the last RedrawMapSquare of a dissolve */
    /* the replay surface, (pw + 2M) x (ph + 2M) */
    uint8_t *e;
    size_t ecap;
    /* coverage */
    uint64_t *keys;
    uint32_t nkeys;
    uint8_t unit_seen[1024], city_seen[64];
    uint32_t nunits, ncities;
    /* ---- extension D6c: dos-settled (P_dos at the entry, the skipped checks) ---- */
    uint8_t *pre_dos;                      /* b.w x b.h */
    size_t pre_dos_cap;
    int dos_ok;
    uint32_t dos_skipped;
    /* ---- end of extension D6c ---- */
} g_c;

static int16_t r16(vptr_t p, int *ok)
{
    int k = 1;
    uint16_t v = w16q_rd16(p, &k);
    *ok = *ok && k;
    return (int16_t)v;
}

static int wrap_x(int x)                    /* WrapMapX 1128:177E: one correction step */
{
    return x < 0 ? x + 80 : (x >= 80 ? x - 80 : x);
}

static int sect(W16Rect *out, const W16Rect *a, const W16Rect *b)   /* SectRect: 1 if not empty */
{
    W16Rect r;
    r.l = a->l > b->l ? a->l : b->l;
    r.t = a->t > b->t ? a->t : b->t;
    r.r = a->r < b->r ? a->r : b->r;
    r.b = a->b < b->b ? a->b : b->b;
    if (r.r <= r.l || r.b <= r.t) {
        memset(out, 0, sizeof *out);
        return 0;
    }
    *out = r;
    return 1;
}

static void emit(int kind, const W16Rect *rc, uint32_t pixels, int bad, int32_t fx, int32_t fy,
                 uint32_t core, uint32_t ours)
{
    char buf[256];
    g_c.n++;
    g_c.nk[kind]++;
    if (bad) {
        g_c.mism++;
        g_c.mk[kind]++;
    }
    if (g_c.line == NULL || (!bad && kind != K_SETTLED) || (bad && g_c.lines >= LINES_MAX)) {
        return;
    }
    if (bad) {
        g_c.lines++;
        (void)snprintf(buf, sizeof buf,
                       "mirror %u virtual_us %llu kind %s rect %d %d %d %d MISMATCH pixels %u first "
                       "%d %d core %X ours %X", (unsigned)g_c.n, (unsigned long long)w16q_now_us(),
                       kind_name[kind], rc->l, rc->t, rc->r, rc->b, (unsigned)pixels, (int)fx,
                       (int)fy, (unsigned)core, (unsigned)ours);
    } else {
        (void)snprintf(buf, sizeof buf, "mirror %u virtual_us %llu kind %s rect %d %d %d %d ok pixels %u",
                       (unsigned)g_c.n, (unsigned long long)w16q_now_us(), kind_name[kind], rc->l,
                       rc->t, rc->r, rc->b, (unsigned)pixels);
    }
    if (kind == K_SETTLED) {
        size_t k = strlen(buf);
        (void)snprintf(buf + k, sizeof buf - k, " call %s", g_c.what);
    }
    g_c.line(g_c.ctx, buf);
}

static void note_key(uint32_t key, int terrain)
{
    uint64_t v = ((uint64_t)key << 8 | (uint64_t)(terrain & 0xFF)) + 1u;
    uint32_t h = (uint32_t)((v * 0x9E3779B97F4A7C15ull) >> 50) % KEYS_MAX;
    if (g_c.keys == NULL || g_c.nkeys >= KEYS_MAX / 2u) {
        return;
    }
    while (g_c.keys[h] != 0u) {
        if (g_c.keys[h] == v) {
            return;
        }
        h = (h + 1u) % KEYS_MAX;
    }
    g_c.keys[h] = v;
    g_c.nkeys++;
}

/* ---- key and render (10.1) -------------------------------------------------------------------- */
static void check_key(const ObsProbe *p)
{
    uint32_t core = w16q_arg32(p, 0);
    uint32_t ours = mw_key(pmap_src_live(), g_c.tx, g_c.ty);
    W16Rect rc;
    rc.l = g_c.tsx;
    rc.t = g_c.tsy;
    rc.r = (int16_t)(g_c.tsx + 32);
    rc.b = (int16_t)(g_c.tsy + 32);
    note_key(core, w16q_arg16(p, 2));
    emit(K_KEY, &rc, core != ours, core != ours, g_c.tx, g_c.ty, core, ours);
}

static void check_render(const ObsProbe *p)
{
    static uint8_t blk[4 + 32 * 32];
    static uint8_t ours[32 * 32];
    uint32_t key = w16q_arg32(p, 0);
    int terrain = w16q_arg16(p, 2) & 0xFF;
    uint16_t h = (uint16_t)w16q_arg16(p, 3);
    vptr_t base = 0u;
    uint32_t size = 0u;
    uint32_t bad = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    uint32_t cv = 0u;
    uint32_t ov = 0u;
    int i;
    W16Rect rc = {0, 0, 32, 32};
    (void)mw_res_load();
    if (h == 0u || w16q_block(h, &base, &size) != 1 || size < sizeof blk ||
        w16q_read(base, blk, sizeof blk) < sizeof blk || blk[0] != 32u || blk[1] != 0u ||
        blk[2] != 32u || blk[3] != 0u) {
        emit(K_RENDER, &rc, 1u, 1, -1, -1, size, 32u);   /* not TileNew(32, 32)'s block */
        return;
    }
    mw_render_key(key, terrain, ours);
    for (i = 0; i < 32 * 32; i++) {
        if (blk[4 + i] != ours[i]) {
            if (bad++ == 0u) {
                fx = i % 32;
                fy = i / 32;
                cv = blk[4 + i];
                ov = ours[i];
            }
        }
    }
    emit(K_RENDER, &rc, bad, bad != 0u, fx, fy, cv, ov);
}

/* ---- settled (10.1) --------------------------------------------------------------------------- */
typedef struct Replay {
    const PmapSrc *s;
    W16Surf d;
    W16Rect bmp;                           /* the bitmap in surface coordinates */
    int view_left, view_top, scroll_x, scroll_y;
    uint16_t hpal, erase;
    uint32_t text_rgb, bk_rgb;
    Lab lab[32];
    int nlab;
    /* ---- extension D6c: the DOS rule set's replay (dos-settled): d's pixels as a PdosSurf ---- */
    int dos;
    PdosSurf *ds;
    /* ---- end of extension D6c ---- */
} Replay;

/* RedrawMapSquare 1110:1461 at RestoreBlockXY 1110:0448's position (parts: MW_PART_*) */
static void square(Replay *r, int x, int y, int parts)
{
    int32_t sx = (wrap_x(x - r->view_left) << 5) - r->scroll_x;
    int32_t sy = ((y - r->view_top) << 5) - r->scroll_y;
    int civ = 0;
    int u;
    if (y < 0 || y >= 50) {
        return;                             /* DrawMapTile 1110:04E2; no unit is found there */
    }
    /* ---- extension D6c: the DOS rules (the model's DrawMapTile and DrawUnit, pmap_model.c) ---- */
    if (r->dos) {
        if (parts & MW_PART_TILE) {
            pmap_dos_square(r->s, x, y, r->ds, sx + M, sy + M, &r->bmp);
        }
        u = (parts & MW_PART_UNIT) ? mw_top_unit(r->s, x, y, &civ) : -1;
        if (u != -1) {
            pmap_dos_unit(r->s, civ, u, r->ds, sx + M, sy + M, &r->bmp, MW_UNIT_STACK);
        }
        return;
    }
    /* ---- end of extension D6c ---- */
    mw_square_clip(r->s, x, y, &r->d, sx + M, sy + M, &r->bmp, parts);
    u = (parts & MW_PART_UNIT) ? mw_top_unit(r->s, x, y, &civ) : -1;
    if (u != -1) {
        const uint8_t *rec = r->s->unit(r->s, civ, u);
        uint32_t m = (uint32_t)rec[0] | ((r->s->human == civ && rec[6] != 0xFFu) ? 0x100u : 0u) |
                     ((int8_t)rec[10] != -1 ? 0x200u : 0u);
        if (!g_c.unit_seen[m & 1023u]) {
            g_c.unit_seen[m & 1023u] = 1u;
            g_c.nunits++;
        }
    }
    if ((parts & MW_PART_TILE) && (mw_known(r->s, x, y) & 1) && r->s->draw_mode == 0) {
        int ci = mw_city_at(r->s, x, y);
        if (ci >= 0) {
            const uint8_t *c = r->s->city(r->s, ci);
            uint32_t m = (uint32_t)(c[6] & 1u) | ((c[0] & 0x80u) ? 2u : 0u) |
                         (mw_unit_at(r->s, x, y, &civ) != -1 || c[0x1A] != 0xFFu ? 4u : 0u) |
                         ((int8_t)c[0x0B] == r->s->human ? 8u : 0u);
            if (!g_c.city_seen[m & 63u]) {
                g_c.city_seen[m & 63u] = 1u;
                g_c.ncities++;
            }
        }
    }
}

/* FillRect of a port rectangle: the brush (EraseRect) or, hbrush 0, the black of BLACK_BRUSH */
static void paint(Replay *r, const W16Rect *rc, uint16_t hbrush)
{
    W16qOp op;
    /* ---- extension D6c: the DOS rule set fills a black brush's rectangle with DOS colour 0 (9.4) and leaves any
     * other brush's (the model counts it unexplained) ---- */
    if (r->dos) {
        W16Rect c;
        int32_t y;
        W16Rect pr = *rc;
        pr.l = (int16_t)(pr.l + M);
        pr.t = (int16_t)(pr.t + M);
        pr.r = (int16_t)(pr.r + M);
        pr.b = (int16_t)(pr.b + M);
        if ((hbrush == 0u || pmap_model_black_brush(hbrush, r->hpal, r->text_rgb, r->bk_rgb)) &&
            sect(&c, &pr, &r->bmp)) {
            for (y = c.t; y < c.b; y++) {
                memset(r->d.px + (size_t)y * (size_t)r->d.stride + (size_t)c.l, 0, (size_t)(c.r - c.l));
            }
        }
        return;
    }
    /* ---- end of extension D6c ---- */
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_FILLRECT;
    op.ox = M;
    op.oy = M;
    op.clip = r->bmp;
    op.rect = *rc;
    op.hbrush = hbrush;
    op.hpal = r->hpal;
    op.text_rgb = r->text_rgb;
    op.bk_rgb = r->bk_rgb;
    op.fg = pmap_res.phys_black;
    if (w16q_draw_on(&r->d, &op) < 0) {
        pmap_g.n_bad_read++;
    }
}

/* CollectVisibleCityLabels 1208:1DD7 over the map port's GetVisibleTileRange 1208:1D21 */
static void collect(Replay *r, int32_t pw, int32_t ph)
{
    int left = r->view_left;
    int top = r->view_top;
    int right = left + pw / 32 + (r->scroll_x != 0) + (pw % 32 != 0);
    int bottom = top + ph / 32 + (r->scroll_y != 0) + (ph % 32 != 0);
    int col;
    int row;
    int32_t px = -r->scroll_x;
    int32_t py0 = -r->scroll_y;
    r->nlab = 0;
    bottom = bottom > 50 ? 50 : bottom;
    if (top < 0) {
        py0 += -32 * top;                   /* FORUM-67: the core's origin moved with the clamped row (findings V23) */
        top = 0;
    }
    for (col = left; col < right; col++, px += 32) {
        int32_t py = py0;
        for (row = top; row < bottom; row++, py += 32) {
            int x = wrap_x(col);
            int ci;
            const uint8_t *c;
            int i;
            if (!(mw_known(r->s, x, row) & 1) || r->s->draw_mode != 0) {
                continue;
            }
            ci = mw_city_at(r->s, x, row);
            if (ci < 0) {
                continue;                   /* the core reads g_cities[-1] (Mb1 deviation) */
            }
            c = r->s->city(r->s, ci);
            if (((int8_t)c[0x0B] != r->s->human && c[8] == 0u) || r->nlab >= 32) {
                continue;
            }
            for (i = 0; i < r->nlab && r->lab[i].id != ci; i++) {
            }
            if (i == r->nlab) {
                r->lab[r->nlab].x = (int16_t)px;
                r->lab[r->nlab].y = (int16_t)py;
                r->lab[r->nlab].id = (int16_t)ci;
                r->nlab++;
            }
        }
    }
}

/* DrawCityLabels 1208:1F64: every collected label whose box meets `upd`, whole */
static void labels(Replay *r, const W16Rect *upd)
{
    int i;
    for (i = 0; i < r->nlab; i++) {
        W16Rect box;
        W16Rect cut;
        box.l = (int16_t)(r->lab[i].x - 134);
        box.t = (int16_t)(r->lab[i].y + 32);
        box.r = (int16_t)(r->lab[i].x + 166);
        box.b = (int16_t)(r->lab[i].y + 52);
        /* ---- extension D6c: the DOS label rule (14.5) and its own box (pmap_model.c's DOS labels) ---- */
        if (r->dos) {
            W16Rect edge;
            const uint8_t *c = r->s->city(r->s, r->lab[i].id);
            char name[33];
            strncpy(name, r->s->name(r->s, c[0x16]), 32);
            name[32] = '\0';
            edge.l = 0;
            edge.t = 0;
            edge.r = (int16_t)(r->bmp.r - M);
            edge.b = (int16_t)(r->bmp.b - M);
            if (pmap_dos_label_box(name, r->lab[i].x, r->lab[i].y, &edge, &box) && sect(&cut, &box, upd)) {
                pmap_dos_label(name, r->lab[i].x + M, r->lab[i].y + M, r->ds, &r->bmp, &r->bmp);
            }
            continue;
        }
        /* ---- end of extension D6c ---- */
        if (sect(&cut, &box, upd)) {
            const uint8_t *c = r->s->city(r->s, r->lab[i].id);
            char name[33];
            strncpy(name, r->s->name(r->s, c[0x16]), 32);
            name[32] = '\0';
            mw_label(name, r->lab[i].x + M, r->lab[i].y + M, &r->d, &r->bmp);
        }
    }
}

static int seen(const Replay *r, int col, int row)
{
    return row >= 0 && row < 50 &&
           (r->s->city_mode != 0 ||
            (r->s->vis(r->s, wrap_x(col) * 50 + row) & (uint8_t)r->s->viewer_mask) != 0u);
}

/* the calls' drawing in the core's order on the replay surface (the rule set of r): 0 when a dissolve's operations
 * overflowed (the check fails) */
static int replay_ops(Replay *r, int32_t pw, int32_t ph, const W16Rect *win, W16Rect *upd)
{
    int ok = 1;
    if (g_c.open == 1) {
        /* DrawTilesToPort 1208:1866: clipRect = the window data's clientRect */
        W16Rect clip = {0, 0, 0, 0};
        vptr_t base = 0u;
        uint32_t size = 0u;
        uint16_t hd = (uint16_t)r16(VA_MAP_WINDOW_DATA, &ok);
        if (hd != 0u && w16q_block(hd, &base, &size) == 1 && size >= 12u) {
            clip.l = r16(base + 4u, &ok);
            clip.t = r16(base + 6u, &ok);
            clip.r = r16(base + 8u, &ok);
            clip.b = r16(base + 10u, &ok);
        }
        *upd = clip;
        if (g_c.mode == 0) {
            int left = r->view_left;
            int top = r->view_top;
            int right = left + pw / 32 + (r->scroll_x != 0) + (pw % 32 != 0);
            int bottom = top + ph / 32 + (r->scroll_y != 0) + (ph % 32 != 0);
            int col;
            int row;
            int32_t tx = -r->scroll_x;
            for (col = left; col < right; col++, tx += 32) {
                int32_t ty = -r->scroll_y;
                for (row = top; row < bottom; row++, ty += 32) {
                    W16Rect tr;
                    tr.l = (int16_t)tx;
                    tr.t = (int16_t)ty;
                    tr.r = (int16_t)(tx + 32);
                    tr.b = (int16_t)(ty + 32);
                    if (!sect(&tr, &tr, &clip)) {
                        continue;
                    }
                    if (seen(r, col, row)) {
                        square(r, wrap_x(col), row, MW_PART_TILE | MW_PART_UNIT);
                    } else {
                        paint(r, &tr, 0u);     /* FillRect BLACK_BRUSH 1208:1C69 */
                    }
                }
            }
            labels(r, win);                     /* DrawCityLabels(&window->rect) 1208:1C9C */
        } else {
            int i;
            for (i = 0; i < g_c.nops; i++) {    /* the dissolve's own order */
                const Op *o = &g_c.ops[i];
                if (o->kind == OP_TILE) {
                    square(r, o->x, o->y, MW_PART_TILE);
                } else if (o->kind == OP_UNIT) {
                    square(r, o->x, o->y, MW_PART_UNIT);
                } else {
                    if (o->kind == OP_ERASE) {
                        paint(r, &o->r, r->erase);  /* EraseRect 1208:1B4A */
                    }
                    labels(r, &o->r);
                }
            }
            if (g_c.ops_over) {
                return 0;
            }
        }
    } else {
        /* RedrawMapRect 1208:1534 */
        const W16Rect *a = &g_c.arg;
        int first_col = r->view_left + a->l / 32;
        int first_row = r->view_top + a->t / 32;
        int end_col = first_col + (a->r - a->l) / 32 + 1;
        int end_row = first_row + (a->b - a->t) / 32 + 1;
        int col;
        int row;
        int32_t tx;
        *upd = *a;
        upd->r = (int16_t)(upd->r + 32);
        upd->b = (int16_t)(upd->b + 32);
        if ((a->r - a->l) % 32 != 0) {
            end_col++;
            upd->r = (int16_t)(upd->r + 32);
        }
        if ((a->b - a->t) % 32 != 0) {
            end_row++;
            upd->b = (int16_t)(upd->b + 32);
        }
        upd->r = win->r > upd->r ? upd->r : win->r;
        upd->b = win->b > upd->b ? upd->b : win->b;
        tx = (int16_t)((first_col - r->view_left) << 5);
        for (col = first_col; col < end_col; col++, tx += 32) {
            int32_t ty = (int16_t)((first_row - r->view_top) << 5);
            for (row = first_row; row < end_row; row++, ty += 32) {
                W16Rect tr;
                tr.l = (int16_t)tx;
                tr.t = (int16_t)ty;
                tr.r = (int16_t)(tx + 32);
                tr.b = (int16_t)(ty + 32);
                if (!sect(&tr, &tr, upd)) {
                    continue;
                }
                if (seen(r, col, row)) {
                    square(r, wrap_x(col), row, MW_PART_TILE | MW_PART_UNIT);
                } else {
                    paint(r, &tr, r->erase);    /* EraseRect 1208:1750 (no scroll, as compiled) */
                }
            }
        }
        labels(r, upd);                         /* 1208:177F */
    }
    (void)ok;                               /* as before: a failed window data read leaves the clip empty */
    return 1;
}

/* the differing pixels of the w x h image `cur` (stride cs) against the replay surface's interior */
static uint32_t compare_replay(const uint8_t *cur, int32_t cs, int32_t w, int32_t h, int32_t sw, int32_t *fx,
                               int32_t *fy, uint32_t *cv, uint32_t *ov)
{
    uint32_t bad = 0u;
    int32_t y;
    int32_t x;
    for (y = 0; y < h; y++) {
        const uint8_t *cr = cur + (size_t)y * (size_t)cs;
        const uint8_t *er = g_c.e + (size_t)(y + M) * (size_t)sw + M;
        if (memcmp(cr, er, (size_t)w) == 0) {
            continue;
        }
        for (x = 0; x < w; x++) {
            if (cr[x] != er[x] && bad++ == 0u) {
                *fx = x;
                *fy = y;
                *cv = cr[x];
                *ov = er[x];
            }
        }
    }
    return bad;
}

/* ---- extension D6c: dos-settled (D 10.1): P_dos at the exit against P_dos at the entry redrawn by the DOS rules ---- */
static void dos_settled(Replay *r, uint16_t hbmp, int32_t bw, int32_t bh, int32_t pw, int32_t ph, const W16Rect *win)
{
    PdosShadow *ps = pdos_shadow_find(PDOS_SK_BITMAP, hbmp, PDOS_RS_DOS);
    PdosSurf *cur;
    PdosSurf ds;
    W16Rect upd;
    int32_t sw = bw + 2 * M;
    int32_t y;
    uint32_t bad;
    int32_t fx = -1;
    int32_t fy = -1;
    uint32_t cv = 0u;
    uint32_t ov = 0u;
    if (!g_c.dos_ok || ps == NULL || g_c.pre_dos == NULL) {
        g_c.dos_skipped++;                      /* no DOS shadow, or one of another size, at the entry or now */
        return;
    }
    cur = pdos_shadow_surf(ps);
    if (cur->w != bw || cur->h != bh) {
        g_c.dos_skipped++;
        return;
    }
    memset(g_c.e, 0, (size_t)sw * (size_t)(bh + 2 * M));
    for (y = 0; y < bh; y++) {
        memcpy(g_c.e + (size_t)(y + M) * (size_t)sw + M, g_c.pre_dos + (size_t)y * (size_t)bw, (size_t)bw);
    }
    memset(&ds, 0, sizeof ds);
    ds.px = g_c.e;
    ds.w = sw;
    ds.h = bh + 2 * M;
    ds.stride = sw;
    ds.span_x = 0xFFFFu;                        /* a surface outside a machine (pdos_mach.h) */
    r->dos = 1;
    r->ds = &ds;
    if (!replay_ops(r, pw, ph, win, &upd)) {
        W16Rect z = {0, 0, 0, 0};
        emit(K_DOS_SETTLED, &z, 1u, 1, -1, -1, (uint32_t)g_c.nops, OPS_MAX);
        return;
    }
    bad = compare_replay(cur->px, cur->stride, bw, bh, sw, &fx, &fy, &cv, &ov);
    emit(K_DOS_SETTLED, &upd, bad != 0u ? bad : (uint32_t)bw * (uint32_t)bh, bad != 0u, fx, fy, cv, ov);
}
/* ---- end of extension D6c ---- */

static void settled(void)
{
    Replay r;
    W16qBitmap b;
    W16qDc dc;
    W16Rect win;
    W16Rect upd;
    int ok = 1;
    uint16_t hbmp = (uint16_t)r16(VA_MAP_PORT_BITMAP, &ok);
    int32_t pw;
    int32_t ph;
    int32_t sw;
    int32_t y;
    uint32_t bad;
    int32_t fx = -1;
    int32_t fy = -1;
    uint32_t cv = 0u;
    uint32_t ov = 0u;
    memset(&r, 0, sizeof r);
    if (!ok || hbmp == 0u || w16q_bitmap(hbmp, &b) != 1 || b.bpp != 8 || b.bits == NULL ||
        b.w != g_c.pw || b.h != g_c.ph) {
        W16Rect z = {0, 0, 0, 0};
        emit(K_SETTLED, &z, 1u, 1, -1, -1, 0u, 0u);   /* the bitmap changed during the call */
        if (g_c.mmode == 2) {
            g_c.dos_skipped++;                  /* extension D6c */
        }
        return;
    }
    (void)mw_res_load();
    r.s = pmap_src_live();
    r.view_left = r16(VA_VIEW_LEFT, &ok);
    r.view_top = r16(VA_VIEW_TOP, &ok);
    r.scroll_x = r16(VA_SCROLL_X, &ok);
    r.scroll_y = r16(VA_SCROLL_Y, &ok);
    pw = r16(VA_MAP_PORT + 0x0Cu, &ok);
    ph = r16(VA_MAP_PORT + 0x0Eu, &ok);
    win.l = r16(VA_MAP_WINDOW_PORT + 0x0Au, &ok);
    win.t = r16(VA_MAP_WINDOW_PORT + 0x0Cu, &ok);
    win.r = r16(VA_MAP_WINDOW_PORT + 0x0Eu, &ok);
    win.b = r16(VA_MAP_WINDOW_PORT + 0x10u, &ok);
    r.erase = (uint16_t)r16(VA_ERASE_BRUSH, &ok);
    if (w16q_dc((uint16_t)r16(VA_MAP_PORT_HDC, &ok), &dc) == 1) {
        r.hpal = dc.palette;
        r.text_rgb = dc.text_rgb;
        r.bk_rgb = dc.bk_rgb;
    }
    if (!ok) {
        pmap_g.n_bad_read++;
    }
    /* the replay surface: the entry's bitmap with a margin for the squares' overhang */
    sw = b.w + 2 * M;
    if ((size_t)sw * (size_t)(b.h + 2 * M) > g_c.ecap) {
        free(g_c.e);
        g_c.ecap = (size_t)sw * (size_t)(b.h + 2 * M);
        g_c.e = (uint8_t *)malloc(g_c.ecap);
        if (g_c.e == NULL) {
            g_c.ecap = 0u;
            pmap_g.n_no_memory++;
            return;
        }
    }
    memset(g_c.e, 0, (size_t)sw * (size_t)(b.h + 2 * M));
    for (y = 0; y < b.h; y++) {
        memcpy(g_c.e + (size_t)(y + M) * (size_t)sw + M, g_c.pre + (size_t)y * (size_t)b.w,
               (size_t)b.w);
    }
    r.d.px = g_c.e;
    r.d.w = sw;
    r.d.h = b.h + 2 * M;
    r.d.stride = sw;
    r.d.mono = 0;
    r.bmp.l = M;
    r.bmp.t = M;
    r.bmp.r = (int16_t)(M + b.w);
    r.bmp.b = (int16_t)(M + b.h);
    collect(&r, pw, ph);
    {
        int i;
        int nsq = 0;
        for (i = 0; i < g_c.nops; i++) {
            nsq += g_c.ops[i].kind == OP_TILE;
        }
        (void)snprintf(g_c.what, sizeof g_c.what, "%s mode %d ops %d squares %d labels %d",
                       g_c.open == 1 ? "DrawTilesToPort" : "RedrawMapRect",
                       g_c.open == 1 ? g_c.mode : 0, g_c.nops, nsq, r.nlab);
    }
    if (!replay_ops(&r, pw, ph, &win, &upd)) {
        W16Rect z = {0, 0, 0, 0};
        emit(K_SETTLED, &z, 1u, 1, -1, -1, (uint32_t)g_c.nops, OPS_MAX);
        if (g_c.mmode == 2) {
            dos_settled(&r, hbmp, b.w, b.h, pw, ph, &win);   /* extension D6c: fails the same way */
        }
        return;
    }
    /* the port bitmap now against the replay */
    bad = compare_replay(b.bits, b.w, b.w, b.h, sw, &fx, &fy, &cv, &ov);
    emit(K_SETTLED, &upd, bad != 0u ? bad : (uint32_t)b.w * (uint32_t)b.h, bad != 0u, fx, fy, cv, ov);
    if (g_c.mmode == 2) {
        dos_settled(&r, hbmp, b.w, b.h, pw, ph, &win);       /* extension D6c */
    }
}

/* the port bitmap at the entry of a checked call (1), else 0 */
static int open_settled(int which)
{
    W16qBitmap b;
    int ok = 1;
    uint16_t hbmp = (uint16_t)r16(VA_MAP_PORT_BITMAP, &ok);
    size_t n;
    if (!ok || hbmp == 0u || w16q_bitmap(hbmp, &b) != 1 || b.bpp != 8 || b.bits == NULL ||
        b.w < 1 || b.h < 1) {
        return 0;
    }
    n = (size_t)b.w * (size_t)b.h;
    if (n > g_c.precap || g_c.pre == NULL) {
        free(g_c.pre);
        g_c.pre = (uint8_t *)malloc(n);
        g_c.precap = g_c.pre != NULL ? n : 0u;
        if (g_c.pre == NULL) {
            pmap_g.n_no_memory++;
            return 0;
        }
    }
    memcpy(g_c.pre, b.bits, n);
    g_c.pw = b.w;
    g_c.ph = b.h;
    /* ---- extension D6c: P_dos at the entry (black when it does not exist yet: a shadow is made black) ---- */
    g_c.dos_ok = 0;
    if (g_c.mmode == 2) {
        PdosShadow *ps = pdos_shadow_find(PDOS_SK_BITMAP, hbmp, PDOS_RS_DOS);
        PdosSurf *cur = ps != NULL ? pdos_shadow_surf(ps) : NULL;
        if (n > g_c.pre_dos_cap || g_c.pre_dos == NULL) {
            free(g_c.pre_dos);
            g_c.pre_dos = (uint8_t *)malloc(n);
            g_c.pre_dos_cap = g_c.pre_dos != NULL ? n : 0u;
        }
        if (g_c.pre_dos == NULL) {
            pmap_g.n_no_memory++;
        } else if (cur == NULL) {
            memset(g_c.pre_dos, 0, n);
            g_c.dos_ok = 1;
        } else if (cur->w == b.w && cur->h == b.h) {
            int32_t y;
            for (y = 0; y < b.h; y++) {
                memcpy(g_c.pre_dos + (size_t)y * (size_t)b.w, cur->px + (size_t)y * (size_t)cur->stride,
                       (size_t)b.w);
            }
            g_c.dos_ok = 1;
        }
    }
    /* ---- end of extension D6c ---- */
    g_c.open = which;
    g_c.nops = 0;
    g_c.ops_over = 0;
    return 1;
}

static void record(const Op *o)
{
    if (g_c.ops == NULL || g_c.nops >= OPS_MAX) {
        g_c.ops_over = 1;
        return;
    }
    g_c.ops[g_c.nops++] = *o;
}

void pmap_check_probe(const ObsProbe *p)
{
    int ok = 1;
    if (!g_c.on) {
        return;
    }
    switch (p->id) {
    case OBS_P_DrawMapTile:
        if (p->phase == OBS_ENTER) {
            g_c.tile_depth++;
            g_c.tx = w16q_arg16(p, 0);
            g_c.ty = w16q_arg16(p, 1);
            g_c.tsx = w16q_arg16(p, 2);
            g_c.tsy = w16q_arg16(p, 3);
        } else if (g_c.tile_depth > 0) {
            OBS_AT_EXIT(OBS_P_DrawMapTile);
            g_c.tile_depth--;
        }
        break;
    case OBS_P_TileCacheLookup:
        if (p->phase == OBS_ENTER && p->ra == RA_LOOKUP && g_c.tile_depth > 0) {
            check_key(p);
        }
        break;
    case OBS_P_TileCacheInsert:
        if (p->phase == OBS_ENTER && p->ra == RA_INSERT && g_c.tile_depth > 0) {
            check_render(p);
        }
        break;
    case OBS_P_DrawTilesToPort:
        if (p->phase == OBS_ENTER) {
            int mode = w16q_arg16(p, 2);
            if (w16q_argptr(p, 0) == VA_MAP_WINDOW_PORT && w16q_argptr(p, 3) == VA_MAP_PORT &&
                (mode == 0 || mode == 1) && open_settled(1)) {
                g_c.mode = mode;
            }
        } else if (g_c.open == 1) {
            OBS_AT_EXIT(OBS_P_DrawTilesToPort);
            settled();
            g_c.open = 0;
        }
        break;
    case OBS_P_RedrawMapRect:
        if (p->phase == OBS_ENTER) {
            vptr_t rc = w16q_argptr(p, 2);
            if (w16q_argptr(p, 0) == VA_MAP_WINDOW_PORT) {
                g_c.arg.l = r16(rc, &ok);
                g_c.arg.t = r16(rc + 2u, &ok);
                g_c.arg.r = r16(rc + 4u, &ok);
                g_c.arg.b = r16(rc + 6u, &ok);
                if (ok) {
                    (void)open_settled(2);
                }
            }
        } else if (g_c.open == 2) {
            OBS_AT_EXIT(OBS_P_RedrawMapRect);
            settled();
            g_c.open = 0;
        }
        break;
    case OBS_P_RedrawMapSquare:
        if (g_c.open == 1 && g_c.mode == 1) {
            Op o;
            memset(&o, 0, sizeof o);
            o.kind = OP_TILE;
            o.x = w16q_arg16(p, 0);
            o.y = w16q_arg16(p, 1);
            g_c.last_x = o.x;
            g_c.last_y = o.y;
            record(&o);
        }
        break;
    case OBS_P_DrawUnit:
        if (p->phase == OBS_ENTER && g_c.open == 1 && g_c.mode == 1 && g_c.nops > 0) {
            Op o;
            memset(&o, 0, sizeof o);
            o.kind = OP_UNIT;                   /* the unit of the last RedrawMapSquare */
            o.x = g_c.last_x;
            o.y = g_c.last_y;
            record(&o);
        }
        break;
    case OBS_P_DrawCityLabels:
        if (p->phase == OBS_ENTER && g_c.open == 1 && g_c.mode == 1) {
            vptr_t rc = w16q_argptr(p, 0);
            Op o;
            memset(&o, 0, sizeof o);
            o.kind = p->ra == RA_LABELS_ERASED ? OP_ERASE : OP_LABELS;
            o.r.l = r16(rc, &ok);
            o.r.t = r16(rc + 2u, &ok);
            o.r.r = r16(rc + 4u, &ok);
            o.r.b = r16(rc + 6u, &ok);
            record(&o);
        }
        break;
    default:
        break;
    }
}

/* ---- present (10.1, M2; extension D6a) ---------------------------------------------------------- */
static int32_t imax(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

static int32_t imin(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

/* the differing pixels of one row span [l, r) (screen) against the shadow row; a pixel outside the shadow
 * differs */
static uint32_t cmp_span(const uint8_t *scr, int32_t y, int32_t l, int32_t r, const PmapMap *m, const uint8_t *sh,
                         int32_t ss, int32_t sw, int32_t sh_h, int32_t *fx, int32_t *fy, uint32_t *core,
                         uint32_t *ours, uint32_t bad)
{
    int32_t wy = y - m->cy;
    int32_t x;
    int32_t in_l = imax(l, m->cx);
    int32_t in_r = imin(r, m->cx + sw);
    if (wy < 0 || wy >= sh_h) {
        in_r = in_l;                        /* the whole span lies outside the shadow */
    }
    if (in_r > in_l && in_l == l && in_r == r &&
        memcmp(scr + in_l, sh + (size_t)wy * (size_t)ss + (size_t)(in_l - m->cx), (size_t)(in_r - in_l)) == 0) {
        return bad;                         /* the whole span equal */
    }
    for (x = l; x < r; x++) {
        int inside = x >= in_l && x < in_r;
        uint8_t o = inside ? sh[(size_t)wy * (size_t)ss + (size_t)(x - m->cx)] : 0u;
        if (!inside || scr[x] != o) {
            if (bad++ == 0u) {
                *fx = x;
                *fy = y;
                *core = scr[x];
                *ours = inside ? o : 0x100u;
            }
        }
    }
    return bad;
}

uint32_t pmap_present_compare(const PmapMap *m, const PresentRect *rc, const PresentRect *excl, int nx,
                              const uint8_t *screen, int32_t w, int32_t h, const uint8_t *sh, int32_t ss,
                              int32_t sw, int32_t sh_h, int32_t *fx, int32_t *fy, uint32_t *core, uint32_t *ours,
                              uint32_t *n)
{
    uint32_t bad = 0u;
    int i;
    *n = 0u;
    for (i = 0; i < m->nvis; i++) {
        int32_t l = imax(imax(m->vis[i].l, rc->l), imax(0, m->cx));
        int32_t t = imax(imax(m->vis[i].t, rc->t), imax(0, m->cy));
        int32_t r = imin(imin(m->vis[i].r, rc->r), imin(w, m->cx + m->cw));
        int32_t b = imin(imin(m->vis[i].b, rc->b), imin(h, m->cy + m->ch));
        int32_t y;
        for (y = t; y < b && l < r; y++) {
            /* the row's spans outside the exclusions, left to right */
            int32_t x = l;
            while (x < r) {
                int32_t end = r;
                int j;
                int cut = 0;
                for (j = 0; j < nx; j++) {
                    const PresentRect *e = &excl[j];
                    if (y >= e->t && y < e->b && e->l < e->r) {
                        if (x >= e->l && x < e->r) {
                            x = e->r;       /* inside an exclusion: skip it */
                            cut = 1;
                            break;
                        }
                        if (e->l > x && e->l < end) {
                            end = e->l;
                        }
                    }
                }
                if (cut) {
                    continue;
                }
                bad = cmp_span(screen + (size_t)y * (size_t)w, y, x, end, m, sh, ss, sw, sh_h, fx, fy, core, ours,
                               bad);
                *n += (uint32_t)(end - x);
                x = end;
            }
        }
    }
    return bad;
}

/* ---- extension D6c: the present check's exclusions as a function (pmap_int.h; the map element's too) ---- */
int pmap_screen_exclusions(const PmapMap *m, PresentRect *excl, int max)
{
    W16qMenu mn;
    int nx = 0;
    int i;
    /* drawn on the screen over the windows: an open menu's popups (OBS_MENU_OPEN; OBS_OP_MENU_PAINT puts the
     * screen back) and the move or size outline (w16q_sys_track, 5.2) */
    if (w16q_menu_state(&mn) == 1) {
        for (i = 1; i <= mn.depth && i < W16Q_MENU_LEVELS && nx < max; i++) {
            excl[nx].l = mn.lv[i].frame.l;
            excl[nx].t = mn.lv[i].frame.t;
            excl[nx].r = mn.lv[i].frame.r;
            excl[nx].b = mn.lv[i].frame.b;
            nx++;
        }
    }
    if (m->band && nx + 4 <= max) {
        const PresentRect *o = &m->band_outer;
        int32_t bw = m->band_w;
        excl[nx].l = o->l;                      /* top, bottom, left, right strips */
        excl[nx].t = o->t;
        excl[nx].r = o->r;
        excl[nx].b = o->t + bw;
        excl[nx + 1].l = o->l;
        excl[nx + 1].t = o->b - bw;
        excl[nx + 1].r = o->r;
        excl[nx + 1].b = o->b;
        excl[nx + 2].l = o->l;
        excl[nx + 2].t = o->t;
        excl[nx + 2].r = o->l + bw;
        excl[nx + 2].b = o->b;
        excl[nx + 3].l = o->r - bw;
        excl[nx + 3].t = o->t;
        excl[nx + 3].r = o->r;
        excl[nx + 3].b = o->b;
        nx += 4;
    }
    return nx;
}
/* ---- end of extension D6c ---- */

/* ---- extension D6fS-a: the A canvas's region and exclusions (pmap_int.h) ---- */
const PresentRect *pmap_a_vis(const PmapMap *m, int *n)
{
    if (m->a_set) {
        *n = m->navis;
        return m->avis;
    }
    *n = m->nvis;
    return m->vis;
}

int pmap_screen_exclusions_a(const PmapMap *m, PresentRect *excl, int max)
{
    /* the popups the DOS graphics do not hide (the system menu's), frame and shadow: the region (avis) leaves every
     * popup in, a hidden one's drop-down and the A frame below show there */
    int nx = pdos_reskin_popups_shown(excl, max);
    if (m->band && nx + 4 <= max) {
        const PresentRect *o = &m->band_outer;
        int32_t bw = m->band_w;
        excl[nx].l = o->l;                      /* top, bottom, left, right strips (pmap_screen_exclusions) */
        excl[nx].t = o->t;
        excl[nx].r = o->r;
        excl[nx].b = o->t + bw;
        excl[nx + 1].l = o->l;
        excl[nx + 1].t = o->b - bw;
        excl[nx + 1].r = o->r;
        excl[nx + 1].b = o->b;
        excl[nx + 2].l = o->l;
        excl[nx + 2].t = o->t;
        excl[nx + 2].r = o->l + bw;
        excl[nx + 2].b = o->b;
        excl[nx + 3].l = o->r - bw;
        excl[nx + 3].t = o->t;
        excl[nx + 3].r = o->r;
        excl[nx + 3].b = o->b;
        nx += 4;
    }
    return nx;
}
/* ---- end of extension D6fS-a ---- */

static int same_shape(const PmapMap *m, const PresentRect *excl, int nx, int32_t sw, int32_t sh, const void *wn)
{
    const PmapMap *o = &g_c.pv_map;
    return g_c.pv_valid && o->hwnd == m->hwnd && o->cx == m->cx && o->cy == m->cy && o->cw == m->cw &&
           o->ch == m->ch && o->nvis == m->nvis &&
           memcmp(o->vis, m->vis, (size_t)(m->nvis > 0 ? m->nvis : 0) * sizeof m->vis[0]) == 0 &&
           g_c.pv_nx == nx && memcmp(g_c.pv_excl, excl, (size_t)nx * sizeof excl[0]) == 0 && g_c.pv_sw == sw &&
           g_c.pv_sh == sh && g_c.pv_wn == wn;
}

void pmap_check_present(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r)
{
    const PmapMap *m = &pmap_g.map;
    PresentRect excl[EXCL_MAX];
    int nx = 0;
    PresentRect u;
    PresentRect dmg;
    PdosShadow *wn;
    PdosSurf *ws;
    uint32_t bad;
    uint32_t n = 0u;
    int32_t fx = -1;
    int32_t fy = -1;
    uint32_t cv = 0u;
    uint32_t ov = 0u;
    if (!g_c.on || g_c.mmode != 2) {
        return;
    }
    if (m->hwnd == 0u || !m->shown || m->iconic || m->cw < 1 || m->ch < 1 || m->nvis == 0) {
        g_c.pv_valid = 0;                       /* nothing of the client shows */
        return;
    }
    if (m->nvis < 0) {
        g_c.present_skipped++;                  /* a region of more than PMAP_VIS_MAX rectangles */
        g_c.pv_valid = 0;
        return;
    }
    wn = pdos_shadow_find(PDOS_SK_WINDOW, m->hwnd, PDOS_RS_WIN);
    if (wn == NULL) {
        g_c.present_noshadow++;                 /* no event has reached the client yet */
        g_c.pv_valid = 0;
        return;
    }
    ws = pdos_shadow_surf(wn);
    nx = pmap_screen_exclusions(m, excl, EXCL_MAX);   /* extension D6c: shared with the map element */
    dmg = pdos_surf_take_damage(ws);
    if (!same_shape(m, excl, nx, ws->w, ws->h, wn)) {
        u.l = m->cx;                            /* the whole client */
        u.t = m->cy;
        u.r = m->cx + m->cw;
        u.b = m->cy + m->ch;
    } else {
        u = *r;
        if (!present_rect_empty(&dmg)) {
            PresentRect d2;
            d2.l = dmg.l + m->cx;
            d2.t = dmg.t + m->cy;
            d2.r = dmg.r + m->cx;
            d2.b = dmg.b + m->cy;
            present_rect_union(&u, &d2);
        }
    }
    g_c.pv_valid = 1;
    g_c.pv_map = *m;
    memcpy(g_c.pv_excl, excl, sizeof excl);
    g_c.pv_nx = nx;
    g_c.pv_sw = ws->w;
    g_c.pv_sh = ws->h;
    g_c.pv_wn = wn;
    if (present_rect_empty(&u)) {
        return;
    }
    bad = pmap_present_compare(m, &u, excl, nx, screen, w, h, ws->px, ws->stride, ws->w, ws->h, &fx, &fy, &cv,
                               &ov, &n);
    if (n == 0u) {
        return;                                 /* none of the rectangle shows */
    }
    g_c.present_px += n;
    {
        W16Rect rc;
        rc.l = (int16_t)u.l;
        rc.t = (int16_t)u.t;
        rc.r = (int16_t)u.r;
        rc.b = (int16_t)u.b;
        emit(K_PRESENT, &rc, bad != 0u ? bad : n, bad != 0u, fx, fy, cv, ov);
    }
}

int pmap_mirror_start(int mode, void (*line)(void *ctx, const char *text), void *ctx)
{
    if (mode != 1 && mode != 2) {
        return -1;
    }
    if (mode == 2 && present_profile(PRESENT_PROFILE_DOS) == NULL) {
        return -1;                              /* B19: the shadow engine runs in the DOS profile */
    }
    pmap_mirror_end();
    memset(&g_c, 0, sizeof g_c);
    g_c.ops = (Op *)calloc(OPS_MAX, sizeof(Op));
    g_c.keys = (uint64_t *)calloc(KEYS_MAX, sizeof(uint64_t));
    if (g_c.ops == NULL || g_c.keys == NULL) {
        free(g_c.ops);
        free(g_c.keys);
        memset(&g_c, 0, sizeof g_c);
        return -1;
    }
    g_c.line = line;
    g_c.ctx = ctx;
    g_c.mmode = mode;
    if (mode == 2) {
        /* extension D6a: the Windows rule set of the map display model (D 9.2) */
        if (pmap_model_register(1) != 0) {
            free(g_c.ops);
            free(g_c.keys);
            memset(&g_c, 0, sizeof g_c);
            return -1;
        }
        pmap_model_set_log(line, ctx);
        g_c.ux0 = pdos_shadow_unexplained_rs(PDOS_RS_WIN);
    }
    g_c.on = 1;
    return 0;
}

void pmap_mirror_end(void)
{
    char buf[2048];                             /* extension D6c: the DOS fields (1024 before) */
    if (!g_c.on) {
        return;
    }
    if (g_c.mmode == 2) {
        const PmapModelDiag *d = pmap_model_diag();
        uint32_t ux = pdos_shadow_unexplained_rs(PDOS_RS_WIN) - g_c.ux0 + d->unexplained;
        pmap_model_set_log(NULL, NULL);
        (void)snprintf(buf, sizeof buf,
                       "end mirror checks %u mismatches %u unexplained %u key %u render %u settled %u "
                       "mismatched %u %u %u keys %u units %u cities %u present %u present_mismatched %u "
                       "present_pixels %llu present_skipped %u present_noshadow %u squares %u unit_draws %u "
                       "label_calls %u fills %u copies %u tiles %u tiles_outside %u replays %u bits %u "
                       "dos_deferred %u scaled %u unsized %u resizes %u clipped %u nothing %u bevels %u",
                       (unsigned)g_c.n, (unsigned)g_c.mism, (unsigned)ux, (unsigned)g_c.nk[K_KEY],
                       (unsigned)g_c.nk[K_RENDER], (unsigned)g_c.nk[K_SETTLED], (unsigned)g_c.mk[K_KEY],
                       (unsigned)g_c.mk[K_RENDER], (unsigned)g_c.mk[K_SETTLED], (unsigned)g_c.nkeys,
                       (unsigned)g_c.nunits, (unsigned)g_c.ncities, (unsigned)g_c.nk[K_PRESENT],
                       (unsigned)g_c.mk[K_PRESENT], (unsigned long long)g_c.present_px,
                       (unsigned)g_c.present_skipped, (unsigned)g_c.present_noshadow, (unsigned)d->squares,
                       (unsigned)d->units, (unsigned)d->label_calls, (unsigned)d->fills, (unsigned)d->copies,
                       (unsigned)d->tiles, (unsigned)d->tiles_outside, (unsigned)d->replays, (unsigned)d->bits,
                       (unsigned)d->dos_deferred, (unsigned)d->scaled, (unsigned)d->unsized,
                       (unsigned)d->resizes, (unsigned)d->clipped, (unsigned)d->nothing, (unsigned)d->bevels);
        /* ---- extension D6c: dos-settled and the DOS rule set's counters ---- */
        {
            const PmapDosDiag *dd = pmap_dos_diag();
            size_t k = strlen(buf);
            (void)snprintf(buf + k, sizeof buf - k,
                           " dos_settled %u dos_mismatched %u dos_skipped %u dos_unexplained %u dos_squares %u "
                           "dos_unit_draws %u dos_label_calls %u dos_fills %u dos_copies %u dos_tiles %u dos_tile_ctx %u "
                           "dos_tile_unknown %u dos_tiles_outside %u dos_bits %u dos_nothing %u dos_scaled %u "
                           "dos_drawn_squares %u dos_drawn_units %u dos_labels %u dos_sprites %u dos_no_art %u dos_odd %u "
                           "dos_elem_sets %u dos_elem_removes %u dos_clip_over %u",
                           (unsigned)g_c.nk[K_DOS_SETTLED], (unsigned)g_c.mk[K_DOS_SETTLED], (unsigned)g_c.dos_skipped,
                           (unsigned)d->dos_unexplained, (unsigned)d->dos_squares, (unsigned)d->dos_units,
                           (unsigned)d->dos_label_calls, (unsigned)d->dos_fills, (unsigned)d->dos_copies,
                           (unsigned)d->dos_tiles, (unsigned)d->dos_tile_ctx, (unsigned)d->dos_tile_unknown,
                           (unsigned)d->dos_tiles_outside, (unsigned)d->dos_bits, (unsigned)d->dos_nothing,
                           (unsigned)d->dos_scaled, (unsigned)dd->squares, (unsigned)dd->units, (unsigned)dd->labels,
                           (unsigned)dd->sprites, (unsigned)dd->no_art, (unsigned)dd->odd, (unsigned)dd->elem_sets,
                           (unsigned)dd->elem_removes, (unsigned)dd->clip_over);
        }
        /* ---- end of extension D6c ---- */
    } else {
        (void)snprintf(buf, sizeof buf,
                       "end mirror checks %u mismatches %u unexplained 0 key %u render %u settled %u "
                       "mismatched %u %u %u keys %u units %u cities %u", (unsigned)g_c.n,
                       (unsigned)g_c.mism, (unsigned)g_c.nk[K_KEY], (unsigned)g_c.nk[K_RENDER],
                       (unsigned)g_c.nk[K_SETTLED], (unsigned)g_c.mk[K_KEY], (unsigned)g_c.mk[K_RENDER],
                       (unsigned)g_c.mk[K_SETTLED], (unsigned)g_c.nkeys, (unsigned)g_c.nunits,
                       (unsigned)g_c.ncities);
    }
    if (g_c.line != NULL) {
        g_c.line(g_c.ctx, buf);
    }
    free(g_c.pre);
    free(g_c.pre_dos);                          /* extension D6c */
    free(g_c.e);
    free(g_c.ops);
    free(g_c.keys);
    memset(&g_c, 0, sizeof g_c);
}

#else

int pmap_mirror_start(int mode, void (*line)(void *ctx, const char *text), void *ctx)
{
    (void)mode;
    (void)line;
    (void)ctx;
    return -1;                                  /* no observer, no checks (draft A 9) */
}

void pmap_mirror_end(void)
{
}

/* extension D6a: no present check without the observer */
void pmap_check_present(const uint8_t *screen, int32_t w, int32_t h, const PresentRect *r)
{
    (void)screen;
    (void)w;
    (void)h;
    (void)r;
}

uint32_t pmap_present_compare(const PmapMap *m, const PresentRect *rc, const PresentRect *excl, int nx,
                              const uint8_t *screen, int32_t w, int32_t h, const uint8_t *sh, int32_t ss,
                              int32_t sw, int32_t sh_h, int32_t *fx, int32_t *fy, uint32_t *core, uint32_t *ours,
                              uint32_t *n)
{
    (void)m;
    (void)rc;
    (void)excl;
    (void)nx;
    (void)screen;
    (void)w;
    (void)h;
    (void)sh;
    (void)ss;
    (void)sw;
    (void)sh_h;
    (void)fx;
    (void)fy;
    (void)core;
    (void)ours;
    *n = 0u;
    return 0u;
}

#endif /* CIV_OBSERVER */
