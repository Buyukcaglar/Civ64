/*
 * gdi_pal.c - the system palette, colour matching, the palette manager (RealizePalette,
 * AnimatePalette) and the virtual screen with its presentation (portable C; prompt 5.5 "Pixel
 * model", "Colour matching", "Palette manager", "Presentation").
 *
 * System palette.  Physical entries 0..9 and 246..255 hold the 20 static colours, read at reset
 * from the program's own table g_staticSystemColors (12D0:0066, 20 PALETTEENTRYs: entries 0..9
 * then 246..255; entry 9 is (164,200,240)).  The 236 entries 10..245 start black (choice).
 *
 * Colour matching (recorded rules):
 *  - explicit RGB (COLORREF high byte 0): the nearest of the 20 static entries by squared RGB
 *    distance, ties to the lowest physical index (choice of metric and tie rule; Windows 3.1
 *    matches explicit RGB on a palette device against the static colours);
 *  - PALETTEINDEX(i) (high byte 1): logical entry i of the DC's palette through that palette's
 *    realization map (index i >= the entry count uses entry 0: choice); a palette that is not
 *    realized matches the entry's RGB like an explicit RGB;
 *  - PALETTERGB (high byte 2): the nearest entry of the DC's palette (same metric), then as
 *    PALETTEINDEX;
 *  - other high bytes are treated as explicit RGB (choice);
 *  - on a monochrome surface a colour is 1 (white) when its luminance
 *    (30 R + 59 G + 11 B) / 100 is at least 128, else 0 (choice).
 *
 * Palette manager.  The program creates one palette (the 236-entry god palette, every entry
 * PC_RESERVED) and realizes it in the foreground (one task).  RealizePalette maps a palette's
 * entries into the system palette: PC_EXPLICIT entries to the index in their low word,
 * PC_RESERVED and PC_NOCOLLAPSE entries to their own free entries 10, 11, ... in order, other
 * entries to an exact match if one exists, else to a free entry (platform fact, inferred from
 * the SDK description); so god entry i becomes physical i + 10.  Realizing a different palette
 * releases the previous one's entries.  It returns the number of physical entries whose colour
 * changed and then sends WM_PALETTECHANGED (wParam = the DC's window) to every top-level
 * window when that number is not 0 (prompt 5.5; the window that realized receives it too).
 * AnimatePalette changes only entries that are PC_RESERVED in the logical palette (their flags
 * stay); for a realized palette the physical entries change at once, without a message, and
 * the screen is re-presented.
 *
 * Presentation.  Output to the virtual screen accumulates a dirty rectangle; w16_present gives
 * it to the back end (host_present) at most once per 16,667 us of virtual time, or at once when
 * forced (palette changes present the whole screen).  It only reads.  The present goes first to
 * present_core_frame (present/, extension S1 and D3; inside the observer's guard), which updates the
 * Windows frame and every graphics profile and shows the visible profile's picture when that
 * profile shows the core frame; then w16_present calls host_present itself with the screen and the
 * rectangle, whatever the profile, so the core frame trace is unchanged.
 *
 * Provenance (MODERN-02a, docs/modern-provenance-design.md 3 "The screen"; prov.h).  While the switch
 * is on the screen has a store of two planes, g_prov_screen.top and .below (the design's g_prov_top
 * and g_prov_below), of the largest screen's size like g_screen and created on their first word other
 * than NONE.  w16_screen_resize moves their rows with the screen's.  A reset (w16_palette_reset: the
 * desktop fill of a fresh screen) and the switch's off free them.  MODERN-11b: the desktop's fills are
 * the desktop element, CHROME(DESKTOP, x, y) from the screen's origin, as USER's exposed desktop is
 * (user_wnd.c): what a resize with the desktop's colour adds, and the reset's fill, at the reset when
 * the switch is on, else when the switch comes on before anything was drawn (w16_prov_screen_desktop;
 * w16_screen_dirty ends that state).  Any other resize fill is NONE.  The presentation reads them through
 * w16_prov_screen_top/below and never writes them.  USER's direct screen writers fill them through
 * w16_prov_screen_fill, and the menu loop keeps them under its popups with the pixels
 * (w16_prov_screen_save/restore).
 */
#include <string.h>

#include "clock.h"
#include "host.h"
#include "pal_scan.h"                         /* PERF-68: pal_rect's scan */
#include "present.h"
#include "prov.h"
#include "w16_api.h"
#include "w16_int.h"
#include "w16_obs.h"
#include "wl.h"                               /* MODERN-43: present_core_parts */

#define PC_RESERVED 0x01u
#define PC_EXPLICIT 0x02u
#define PC_NOCOLLAPSE 0x04u

#define STATIC_TABLE VM_PTR(0x12D0u, 0x0066u)   /* g_staticSystemColors */
#define PRESENT_INTERVAL_US 16667u

static uint8_t g_sys[768];
static uint8_t g_screen[W16_SCREEN_MAX_W * W16_SCREEN_MAX_H];
uint32_t w16_desktop_rgb = 0xC0C0C0u;           /* F24; civ64: black (F107) */
int16_t w16_screen_w = W16_SCREEN_BASE_W;
int16_t w16_screen_h = W16_SCREEN_BASE_H;
static uint16_t g_fg_palette;                   /* the realized palette (0: only the default) */
static W16Rect g_dirty;
static int g_dirty_set;
static int g_palette_dirty;
/* MODERN-43: the palette step's damage.  Every palette change presented the whole screen (2.5 to 3 million client
 * pixels converted, mirrored and composed again at each of the map's colour-cycling steps, about 7 a second: a third of
 * the idle main thread on the windowless canvas).  An AnimatePalette alters the colour of exactly the screen pixels
 * holding an entry it changed; g_pal_anim says every palette change since the last present was such a step, with the
 * entries changed in g_pal_chg (their RGB, not merely written), and the present's rectangle is then those pixels'
 * bounding rectangle with the dirty one (pal_rect).  Any other change (the reset, a realize) presents the whole screen
 * as before.  The consumers that read the palette apart from a pixel's own colour see its change in the core present's
 * rgb768 (present.c core_frame_body: the Modern memo; pmap_inview.c, pdos_reskin.c: their own conversions) */
static int g_pal_anim;
static uint8_t g_pal_chg[256];
/* MODERN-43: the dirty rectangle's parts: up to DL_MAX rectangles whose union holds every pixel drawn since the last
 * present (each draw joins the part it meets or touches, else a new one; with none free the one it grows least), for
 * the presentation, which composes a unit's blink on the map and on the World Map's dot as two small rectangles (their
 * bounding rectangle was a third of the screen on the windowless canvas: present_core_parts) */
#define DL_MAX 8
static W16Rect g_dl[DL_MAX];
static int g_dln;
/* MODERN-44: an animation step's changed pixels by the presentation's regions (present_pal_regions: the windowless
 * canvas's sources, which overlap where a window lies over the map): each region's bounding rectangle of them and
 * that of those in no region (pal_rect), so that the canvas composes the map's colours on the map and not also a
 * column of the World Map's and the Status window's where the map's rectangle meets their sources (present.c
 * present_core_pal_parts) */
#define PR_MAX PAL_SCAN_REGIONS            /* (12) */
static PresentRect g_prg[PR_MAX];
static PresentRect g_prb[PR_MAX];
static PresentRect g_prest;
static int g_prn;
static uint64_t g_last_present_us;
static int g_presented;
static W16ProvStore g_prov_screen;              /* MODERN-02a: top and below (header) */
static int g_screen_desktop;                    /* MODERN-11b: only the reset's desktop fill, nothing drawn yet */

const uint8_t *w16_system_rgb(void)
{
    return g_sys;
}

uint8_t *w16_screen(void)
{
    return g_screen;
}

/* ---- provenance planes (MODERN-02a; header) ---------------------------------------------------- */

W16ProvStore *w16_prov_screen_store(void)
{
    if (!w16_prov_on) {
        return NULL;
    }
    g_prov_screen.n = (uint32_t)W16_SCREEN_MAX_W * (uint32_t)W16_SCREEN_MAX_H;
    return &g_prov_screen;
}

const uint32_t *w16_prov_screen_top(void)
{
    return w16_prov_on ? g_prov_screen.top : NULL;
}

const uint32_t *w16_prov_screen_below(void)
{
    return w16_prov_on ? g_prov_screen.below : NULL;
}

void w16_prov_screen_free(void)
{
    w16_prov_store_free(&g_prov_screen);
}

void w16_prov_screen_desktop(void)
{
    W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    if (g_screen_desktop) {
        w16_prov_screen_chrome(&all, W16_CHROME_DESKTOP, 0, 0);
    }
}

/* the screen as a surface with its store (NULL store while off) */
static void prov_surf(W16Surf *s)
{
    memset(s, 0, sizeof *s);
    s->px = g_screen;
    s->w = W16_SCREEN_W;
    s->h = W16_SCREEN_H;
    s->stride = W16_SCREEN_W;
    s->prov = w16_prov_screen_store();
    s->pstride = W16_SCREEN_W;
}

void w16_prov_screen_fill(const W16Rect *r, uint32_t word)
{
    W16Surf s;
    W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    W16Rect c;
    if (!w16_prov_on || !w16_rect_intersect(&c, r, &all)) {
        return;
    }
    prov_surf(&s);
    w16_prov_fill(&s, &c, word);
}

void w16_prov_screen_chrome(const W16Rect *r, uint32_t element, int32_t ox, int32_t oy)
{
    W16Surf s;
    W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    W16Rect c;
    if (!w16_prov_on || !w16_rect_intersect(&c, r, &all)) {
        return;
    }
    prov_surf(&s);
    w16_prov_fill_chrome(&s, &c, element, ox, oy);
}

void w16_prov_screen_claim_fills(const W16Rect *r)
{
    W16Rect all = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    W16Rect c;
    uint32_t *top;
    int32_t y;
    if (!w16_prov_on || !w16_rect_intersect(&c, r, &all) || (top = w16_prov_store_top(w16_prov_screen_store())) == NULL) {
        return;
    }
    for (y = c.t; y < c.b; y++) {
        size_t at = (size_t)y * (size_t)W16_SCREEN_W;
        int32_t x;
        for (x = c.l; x < c.r; x++) {
            if (top[at + (size_t)x] == W16_PROV_NONE) {
                top[at + (size_t)x] = w16_prov_material(g_screen[at + (size_t)x]);
            }
        }
    }
}

uint32_t *w16_prov_screen_save(const W16Rect *r)
{
    uint32_t *save;
    size_t w = (size_t)(r->r - r->l);
    int32_t y;
    if (!w16_prov_on || (g_prov_screen.top == NULL && g_prov_screen.below == NULL) || r->r <= r->l ||
        r->b <= r->t) {
        return NULL;
    }
    save = (uint32_t *)host_alloc(2u * w * (size_t)(r->b - r->t) * sizeof *save);
    for (y = r->t; y < r->b; y++) {
        size_t at = (size_t)y * (size_t)W16_SCREEN_W + (size_t)r->l;
        uint32_t *row = save + 2u * w * (size_t)(y - r->t);
        if (g_prov_screen.top != NULL) {
            memcpy(row, g_prov_screen.top + at, w * sizeof *save);
        }
        if (g_prov_screen.below != NULL) {
            memcpy(row + w, g_prov_screen.below + at, w * sizeof *save);
        }
    }
    return save;
}

void w16_prov_screen_restore(const uint32_t *save, const W16Rect *r, const W16Rect *c)
{
    size_t w = (size_t)(r->r - r->l);
    size_t n = (size_t)(c->r - c->l);
    int32_t y;
    /* a plane absent now was absent at the save (only a reset or the switch's off frees one), so its
     * copied words are all NONE: the planes as they are suffice */
    uint32_t *top = g_prov_screen.top;
    uint32_t *below = g_prov_screen.below;
    if (!w16_prov_on || c->r <= c->l || c->b <= c->t) {
        return;
    }
    for (y = c->t; y < c->b; y++) {
        size_t at = (size_t)y * (size_t)W16_SCREEN_W + (size_t)c->l;
        const uint32_t *row = save != NULL ? save + 2u * w * (size_t)(y - r->t) + (size_t)(c->l - r->l) : NULL;
        if (top != NULL) {
            if (row != NULL) {
                memcpy(top + at, row, n * sizeof *top);
            } else {
                memset(top + at, 0, n * sizeof *top);
            }
        }
        if (below != NULL) {
            if (row != NULL) {
                memcpy(below + at, row + w, n * sizeof *below);
            } else {
                memset(below + at, 0, n * sizeof *below);
            }
        }
    }
}

/* the rows of one plane to the new stride as w16_screen_resize moves g_screen's; the rest NONE */
static void prov_resize(uint32_t *pl, int ow, int oh, int w, int h)
{
    int y;
    if (pl == NULL) {
        return;
    }
    if (w > ow) {
        for (y = (oh < h ? oh : h) - 1; y >= 0; y--) {
            memmove(pl + (size_t)y * (size_t)w, pl + (size_t)y * (size_t)ow, (size_t)ow * sizeof *pl);
            memset(pl + (size_t)y * (size_t)w + (size_t)ow, 0, (size_t)(w - ow) * sizeof *pl);
        }
    } else {
        for (y = 0; y < (oh < h ? oh : h); y++) {
            memmove(pl + (size_t)y * (size_t)w, pl + (size_t)y * (size_t)ow, (size_t)w * sizeof *pl);
        }
    }
    for (y = oh; y < h; y++) {
        memset(pl + (size_t)y * (size_t)w, 0, (size_t)w * sizeof *pl);
    }
}

void w16_palette_reset(void)
{
    uint32_t i;
    memset(g_sys, 0, sizeof g_sys);
    for (i = 0; i < 20u; i++) {
        uint32_t phys = i < 10u ? i : 236u + i;
        g_sys[3u * phys] = mem_rd8(fp_add(STATIC_TABLE, 4u * i));
        g_sys[3u * phys + 1u] = mem_rd8(fp_add(STATIC_TABLE, 4u * i + 1u));
        g_sys[3u * phys + 2u] = mem_rd8(fp_add(STATIC_TABLE, 4u * i + 2u));
    }
    /* the screen starts at 640x480 as desktop (the static colours were just loaded) */
    w16_screen_w = W16_SCREEN_BASE_W;
    w16_screen_h = W16_SCREEN_BASE_H;
    memset(g_screen, (int)w16_color_phys(NULL, W16_DESKTOP_RGB),
           (size_t)W16_SCREEN_BASE_W * W16_SCREEN_BASE_H);
    w16_prov_screen_free();                   /* MODERN-02a: a fresh screen */
    g_screen_desktop = 1;                     /* MODERN-11b: the desktop's fill, CHROME(DESKTOP) */
    w16_prov_screen_desktop();
    g_fg_palette = 0u;
    g_dirty_set = 0;
    g_palette_dirty = 1;
    g_pal_anim = 0;                           /* MODERN-43: the whole screen */
    g_last_present_us = 0u;
    g_presented = 0;
}

/* ---- matching ------------------------------------------------------------------------------- */

static uint32_t dist2(uint32_t r1, uint32_t g1, uint32_t b1, uint32_t r2, uint32_t g2, uint32_t b2)
{
    int32_t dr = (int32_t)r1 - (int32_t)r2;
    int32_t dg = (int32_t)g1 - (int32_t)g2;
    int32_t db = (int32_t)b1 - (int32_t)b2;
    return (uint32_t)(dr * dr + dg * dg + db * db);
}

static uint8_t nearest_static(uint32_t rgb)
{
    uint32_t r = rgb & 0xFFu;
    uint32_t g = (rgb >> 8) & 0xFFu;
    uint32_t b = (rgb >> 16) & 0xFFu;
    uint32_t best = 0xFFFFFFFFu;
    uint8_t besti = 0;
    uint32_t k;
    for (k = 0; k < 20u; k++) {
        uint32_t phys = k < 10u ? k : 236u + k;
        uint32_t d = dist2(r, g, b, g_sys[3u * phys], g_sys[3u * phys + 1u], g_sys[3u * phys + 2u]);
        if (d < best) {
            best = d;
            besti = (uint8_t)phys;
        }
    }
    return besti;
}

static const W16Palette *dc_palette(const W16Dc *dc)
{
    W16Obj *o = dc != NULL ? w16_obj_kind(dc->palette, GO_PALETTE) : NULL;
    if (o == NULL) {
        o = w16_obj_kind(w16_stock(W16_DEFAULT_PALETTE), GO_PALETTE);
    }
    return &o->u.pal;
}

static uint8_t via_palette(const W16Palette *p, uint32_t i)
{
    if (i >= p->n) {
        i = 0u;
    }
    if (p->realized) {
        return p->map[i];
    }
    return nearest_static((uint32_t)p->e[4u * i] | ((uint32_t)p->e[4u * i + 1u] << 8) |
                          ((uint32_t)p->e[4u * i + 2u] << 16));
}

uint8_t w16_color_phys(const W16Dc *dc, uint32_t colorref)
{
    uint32_t kind = colorref >> 24;
    if (kind == 1u) {
        return via_palette(dc_palette(dc), colorref & 0xFFFFu);
    }
    if (kind == 2u) {
        const W16Palette *p = dc_palette(dc);
        uint32_t best = 0xFFFFFFFFu;
        uint32_t besti = 0;
        uint32_t i;
        for (i = 0; i < p->n; i++) {
            uint32_t d = dist2(colorref & 0xFFu, (colorref >> 8) & 0xFFu, (colorref >> 16) & 0xFFu,
                               p->e[4u * i], p->e[4u * i + 1u], p->e[4u * i + 2u]);
            if (d < best) {
                best = d;
                besti = i;
            }
        }
        return via_palette(p, besti);
    }
    return nearest_static(colorref & 0x00FFFFFFu);
}

uint8_t w16_phys_mono(uint8_t phys)
{
    uint32_t lum = (30u * g_sys[3u * phys] + 59u * g_sys[3u * phys + 1u] + 11u * g_sys[3u * phys + 2u]) / 100u;
    return (uint8_t)(lum >= 128u ? 1u : 0u);
}

uint8_t w16_color_mono(const W16Dc *dc, uint32_t colorref)
{
    return w16_phys_mono(w16_color_phys(dc, colorref));
}

uint32_t w16_phys_rgb(uint8_t phys)
{
    return (uint32_t)g_sys[3u * phys] | ((uint32_t)g_sys[3u * phys + 1u] << 8) |
           ((uint32_t)g_sys[3u * phys + 2u] << 16);
}

/* ---- palette manager -------------------------------------------------------------------------- */

void w16_palette_deleted(uint16_t hpal)
{
    if (g_fg_palette == hpal) {
        g_fg_palette = 0u;
    }
}


uint16_t w16_RealizePalette(uint16_t hdc)
{
    W16Dc *dc = w16_dc(hdc);
    W16Obj *o;
    W16Palette *p;
    uint8_t used[256];
    uint32_t next_free = 10u;
    uint32_t changed = 0u;
    uint32_t i;
    if (dc == NULL) {
        return 0;
    }
    o = w16_obj_kind(dc->palette, GO_PALETTE);
    if (o == NULL || o->stock) {
        return 0;               /* the default palette is always realized */
    }
    p = &o->u.pal;
    if (g_fg_palette != 0u && g_fg_palette != dc->palette) {
        W16Obj *prev = w16_obj_kind(g_fg_palette, GO_PALETTE);
        if (prev != NULL) {
            prev->u.pal.realized = 0u;
        }
    }
    memset(used, 0, sizeof used);
    for (i = 0; i < p->n; i++) {
        uint8_t fl = p->e[4u * i + 3u];
        uint32_t phys;
        if (fl & PC_EXPLICIT) {
            phys = (uint32_t)p->e[4u * i] | ((uint32_t)p->e[4u * i + 1u] << 8);
            phys &= 0xFFu;
        } else {
            phys = 256u;
            if (!(fl & (PC_RESERVED | PC_NOCOLLAPSE))) {
                uint32_t k;
                for (k = 0; k < 256u; k++) {
                    if ((k < 10u || k > 245u || used[k]) && g_sys[3u * k] == p->e[4u * i] &&
                        g_sys[3u * k + 1u] == p->e[4u * i + 1u] && g_sys[3u * k + 2u] == p->e[4u * i + 2u]) {
                        phys = k;
                        break;
                    }
                }
            }
            if (phys == 256u) {
                while (next_free <= 245u && used[next_free]) {
                    next_free++;
                }
                if (next_free > 245u) {
                    phys = nearest_static((uint32_t)p->e[4u * i] | ((uint32_t)p->e[4u * i + 1u] << 8) |
                                          ((uint32_t)p->e[4u * i + 2u] << 16));
                } else {
                    phys = next_free++;
                    if (g_sys[3u * phys] != p->e[4u * i] || g_sys[3u * phys + 1u] != p->e[4u * i + 1u] ||
                        g_sys[3u * phys + 2u] != p->e[4u * i + 2u]) {
                        changed++;
                    }
                    g_sys[3u * phys] = p->e[4u * i];
                    g_sys[3u * phys + 1u] = p->e[4u * i + 1u];
                    g_sys[3u * phys + 2u] = p->e[4u * i + 2u];
                }
            }
        }
        used[phys] = 1u;
        p->map[i] = (uint8_t)phys;
    }
    p->realized = 1u;
    g_fg_palette = dc->palette;
    if (changed != 0u) {
        W16_TRACE("realize", changed, dc->hwnd, NULL);
        g_palette_dirty = 1;
        g_pal_anim = 0;                       /* MODERN-43: the whole screen */
        W16_OBS_PAL(OBS_PAL_REALIZE, dc->palette, 0u, changed, hdc, 1u, dc->hwnd);
        w16_present(1);
        w16_user_palette_changed(dc->hwnd);
    }
    return (uint16_t)changed;
}

void w16_AnimatePalette(uint16_t hpal, uint16_t iStart, uint16_t cEntries, vptr_t lppe)
{
    W16Obj *o = w16_obj_kind(hpal, GO_PALETTE);
    uint32_t i;
    int moved = 0;
    if (o == NULL) {
        return;
    }
    W16_TRACE("palette", iStart, cEntries, NULL);
    if (!g_palette_dirty) {
        g_pal_anim = 1;                       /* MODERN-43: only steps since the last present, so far none */
        memset(g_pal_chg, 0, sizeof g_pal_chg);
    }
    for (i = 0; i < cEntries; i++) {
        uint32_t li = (uint32_t)iStart + i;
        W16Palette *p = &o->u.pal;
        uint8_t e[4];
        if (li >= p->n) {
            break;
        }
        if (!(p->e[4u * li + 3u] & PC_RESERVED)) {
            continue;
        }
        mem_read_bytes(fp_add(lppe, 4u * i), e, 4u);
        p->e[4u * li] = e[0];
        p->e[4u * li + 1u] = e[1];
        p->e[4u * li + 2u] = e[2];
        if (p->realized) {
            uint8_t phys = p->map[li];
            if (g_sys[3u * phys] != e[0] || g_sys[3u * phys + 1u] != e[1] || g_sys[3u * phys + 2u] != e[2]) {
                g_pal_chg[phys] = 1u;         /* MODERN-43 */
            }
            g_sys[3u * phys] = e[0];
            g_sys[3u * phys + 1u] = e[1];
            g_sys[3u * phys + 2u] = e[2];
            moved = 1;
        }
    }
    /* after the loop, before the forced present (RV1-9) */
    W16_OBS_PAL(OBS_PAL_ANIMATE, hpal, iStart, cEntries, 0u, moved, 0u);
    if (moved) {
        g_palette_dirty = 1;
        w16_present(1);
    }
}

/* ---- presentation ----------------------------------------------------------------------------- */

/* MODERN-43: the parts (g_dl): c joins them (fresh: the first since the last present) */
static int32_t dl_area(int32_t l, int32_t t, int32_t r, int32_t b)
{
    return (r - l) * (b - t);
}

static void dl_unite(W16Rect *a, const W16Rect *c)
{
    a->l = c->l < a->l ? c->l : a->l;
    a->t = c->t < a->t ? c->t : a->t;
    a->r = c->r > a->r ? c->r : a->r;
    a->b = c->b > a->b ? c->b : a->b;
}

static void dl_add(const W16Rect *c, int fresh)
{
    int i;
    int j;
    int best = 0;
    int32_t grow = 0;
    if (fresh) {
        g_dln = 0;
    }
    for (i = 0; i < g_dln; i++) {
        const W16Rect *a = &g_dl[i];
        if (c->l <= a->r && a->l <= c->r && c->t <= a->b && a->t <= c->b) {
            break;                            /* meets or touches part i */
        }
    }
    if (i == g_dln && g_dln < DL_MAX) {
        g_dl[g_dln++] = *c;
        return;
    }
    if (i == g_dln) {
        for (i = 0; i < g_dln; i++) {
            const W16Rect *a = &g_dl[i];
            int32_t g = dl_area(c->l < a->l ? c->l : a->l, c->t < a->t ? c->t : a->t, c->r > a->r ? c->r : a->r,
                                c->b > a->b ? c->b : a->b) - dl_area(a->l, a->t, a->r, a->b);
            if (i == 0 || g < grow) {
                best = i;
                grow = g;
            }
        }
        i = best;
    }
    dl_unite(&g_dl[i], c);
    for (j = 0; j < g_dln; j++) {
        /* the grown part joins the parts it meets now */
        const W16Rect *b = &g_dl[j];
        if (j != i && g_dl[i].l <= b->r && b->l <= g_dl[i].r && g_dl[i].t <= b->b && b->t <= g_dl[i].b) {
            dl_unite(&g_dl[i], b);
            g_dl[j] = g_dl[--g_dln];
            if (i == g_dln) {
                i = j;
            }
            j = -1;
        }
    }
}

void w16_screen_dirty(const W16Rect *r)
{
    W16Rect s = { 0, 0, W16_SCREEN_W, W16_SCREEN_H };
    W16Rect c;
    W16_OBS_FORBID("w16_screen_dirty");
    if (!w16_rect_intersect(&c, r, &s)) {
        return;
    }
    g_screen_desktop = 0;                     /* MODERN-11b: drawn on */
    dl_add(&c, !g_dirty_set);                 /* MODERN-43 */
    if (!g_dirty_set) {
        g_dirty = c;
        g_dirty_set = 1;
    } else {
        if (c.l < g_dirty.l) {
            g_dirty.l = c.l;
        }
        if (c.t < g_dirty.t) {
            g_dirty.t = c.t;
        }
        if (c.r > g_dirty.r) {
            g_dirty.r = c.r;
        }
        if (c.b > g_dirty.b) {
            g_dirty.b = c.b;
        }
    }
    W16_OBS_DAMAGE(&c);                       /* after the dirty set is extended (draft A 3.3) */
}

void w16_screen_resize(int w, int h, uint8_t fill)
{
    int ow = W16_SCREEN_W;
    int oh = W16_SCREEN_H;
    int y;
    if (w < 1 || h < 1 || w > W16_SCREEN_MAX_W || h > W16_SCREEN_MAX_H) {
        return;
    }
    if (w > ow) {                             /* wider: rows move down to the new stride */
        for (y = (oh < h ? oh : h) - 1; y >= 0; y--) {
            memmove(g_screen + (size_t)y * (size_t)w, g_screen + (size_t)y * (size_t)ow, (size_t)ow);
            memset(g_screen + (size_t)y * (size_t)w + (size_t)ow, fill, (size_t)(w - ow));
        }
    } else {                                  /* narrower or as wide: rows move up */
        for (y = 0; y < (oh < h ? oh : h); y++) {
            memmove(g_screen + (size_t)y * (size_t)w, g_screen + (size_t)y * (size_t)ow, (size_t)w);
        }
    }
    for (y = oh; y < h; y++) {
        memset(g_screen + (size_t)y * (size_t)w, fill, (size_t)w);
    }
    prov_resize(g_prov_screen.top, ow, oh, w, h);     /* MODERN-02a: the planes move too */
    prov_resize(g_prov_screen.below, ow, oh, w, h);
    w16_screen_w = (int16_t)w;
    w16_screen_h = (int16_t)h;
    if (w16_prov_on && fill == w16_color_phys(NULL, W16_DESKTOP_RGB)) {
        /* MODERN-11b: the desktop's fill (USER's resize) is the desktop element, as an exposed desktop is */
        W16Rect add;
        if (w > ow) {
            add.l = (int16_t)ow;
            add.t = 0;
            add.r = (int16_t)w;
            add.b = (int16_t)(oh < h ? oh : h);
            w16_prov_screen_chrome(&add, W16_CHROME_DESKTOP, 0, 0);
        }
        if (h > oh) {
            add.l = 0;
            add.t = (int16_t)oh;
            add.r = (int16_t)w;
            add.b = (int16_t)h;
            w16_prov_screen_chrome(&add, W16_CHROME_DESKTOP, 0, 0);
        }
    }
    g_dirty.l = 0;
    g_dirty.t = 0;
    g_dirty.r = (int16_t)w;
    g_dirty.b = (int16_t)h;
    g_dirty_set = 1;
    g_dl[0] = g_dirty;                        /* MODERN-43: one part, the whole screen */
    g_dln = 1;
}

/* MODERN-43: the core present's rectangle: the dirty one, and with a palette change the whole screen, or after
 * animation steps alone the screen pixels holding a changed entry (g_pal_chg) besides; empty when none does.
 * MODERN-44: those pixels by the presentation's regions too (g_prb, g_prest; g_prn 0: none) */
static void pal_rect(PresentRect *r)
{
    PalScan ps;
    int32_t w = W16_SCREEN_W;
    int32_t h = W16_SCREEN_H;
    int k;
    g_prn = 0;
    if (g_palette_dirty && !g_pal_anim) {
        r->l = 0;
        r->t = 0;
        r->r = W16_SCREEN_W;
        r->b = W16_SCREEN_H;
        return;
    }
    if (g_dirty_set) {
        r->l = g_dirty.l;
        r->t = g_dirty.t;
        r->r = g_dirty.r;
        r->b = g_dirty.b;
    } else {
        memset(r, 0, sizeof *r);
    }
    if (!g_palette_dirty) {
        return;
    }
    g_prn = present_pal_regions(g_prg, PR_MAX);
    g_prn = g_prn < 0 ? 0 : g_prn;
    memset(&g_prest, 0, sizeof g_prest);
    for (k = 0; k < g_prn; k++) {
        present_rect_clip(&g_prg[k], w, h);
        memset(&g_prb[k], 0, sizeof g_prb[k]);
    }
    pal_scan_init(&ps, g_pal_chg);            /* PERF-68: eight pixels at a time (pal_scan.h) */
    pal_scan_screen(&ps, g_screen, w, h, g_prg, g_prn, r, g_prb, &g_prest);   /* (MODERN-44: by the regions) */
}

/* MODERN-43: before a core present: the dirty rectangle's parts (g_dl), and whether its rectangle holds an animation
 * step's colour changes besides (wl.h present_core_parts) */
static void pal_step_note(void)
{
    PresentRect pp[DL_MAX];
    int i;
    int n = g_dirty_set ? g_dln : 0;
    if (g_palette_dirty && !g_pal_anim) {
        return;                               /* the whole screen */
    }
    for (i = 0; i < n; i++) {
        pp[i].l = g_dl[i].l;
        pp[i].t = g_dl[i].t;
        pp[i].r = g_dl[i].r;
        pp[i].b = g_dl[i].b;
    }
    present_core_parts(pp, n, g_palette_dirty);
    if (g_palette_dirty && g_prn > 0) {
        present_core_pal_parts(g_prg, g_prb, g_prn, &g_prest);   /* MODERN-44 */
    }
}

void w16_present(int force)
{
    uint64_t now = w16_clock_us();
    PresentRect r;
    W16_OBS_FORBID("w16_present");
    if (!g_dirty_set && !g_palette_dirty) {
        return;
    }
    if (!force && g_presented && now - g_last_present_us < PRESENT_INTERVAL_US) {
        return;
    }
    pal_rect(&r);                             /* MODERN-43 */
    /* the presentation (its profiles, inside the observer's guard), then the core frame, whatever
     * the profile and even when the guard dropped a nested call (extension D3; draft A 8.3) */
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_PRESENT)) {
        PresentRect pr = r;                   /* present_core_frame may widen its copy */
        pal_step_note();                      /* MODERN-43 */
        present_core_frame(g_screen, W16_SCREEN_W, W16_SCREEN_H, g_sys, &pr);
        W16_OBS_GUARD_END();
    }
    host_present(g_screen, W16_SCREEN_W, W16_SCREEN_H, g_sys, r.l, r.t, r.r, r.b);
    g_dirty_set = 0;
    g_palette_dirty = 0;
    g_last_present_us = now;
    g_presented = 1;
}

/* ---- extension TLD (begin): the pending output shown before a host box blocks the game thread ----------------
 * The user's report of 2026-10-16 about 20:03 UTC: behind the file dialog of the title's Load a Saved Game the
 * title menu box was half erased.  Under Windows 3.1 every GDI output is on the screen at once; here w16_present
 * gives it to the presentation only at the next pump, clock query or SetCursor and at most once per 16,667 us of
 * virtual time, and a modal box of the back end (the COMMDLG chooser, commdlg.c; the back end's own boxes and
 * loops, host.h) stops the game thread before that, so the box stood over the last present: the menu window's
 * rectangle as GR_DialogClose's erase and the FillRect of 11E0:078E left it, not the title picture that
 * RedrawSequenceWindow (11E0:07D7, CopyPortToWindow 10B0:0452) had drawn back before the call.  Here the
 * presentation gets the pending rectangle (the whole screen after a palette change) as at a present
 * (present_core_frame, inside the observer's guard), so the Windows frame, every profile and the shown picture
 * are the virtual screen's; host_present is not called and the dirty rectangle, the palette flag and the
 * throttle's clock stay as they are, so the next w16_present presents the same output as before and the core
 * frame trace (its frames, their times and their count) is unchanged.  Nothing before the first present (no
 * picture yet) and nothing when nothing is pending.  It only reads (prompt 5.5 "Presentation"). */
void w16_present_view(void)
{
    PresentRect r;
    W16_OBS_FORBID("w16_present_view");
    if (!g_presented || (!g_dirty_set && !g_palette_dirty)) {
        return;
    }
    pal_rect(&r);                             /* MODERN-43 */
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_PRESENT)) {
        pal_step_note();                      /* MODERN-43 */
        present_core_frame(g_screen, W16_SCREEN_W, W16_SCREEN_H, g_sys, &r);
        W16_OBS_GUARD_END();
    }
}
/* ---- extension TLD (end) ---------------------------------------------------------------------------------------- */
