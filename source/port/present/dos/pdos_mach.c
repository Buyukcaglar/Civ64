/*
 * pdos_mach.c - the DOS machine model (pdos_mach.h; extension D4a; ext-d1-draft-B.md 3).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "pdos_common.h"
#include "pdos_ega.h"
#include "pdos_mach.h"
#include "pdos_pal.h"                         /* MODERN-44: pdos_dac_note_reset */

void pdos_surf_init(PdosSurf *s, int32_t w, int32_t h, int page)
{
    memset(s, 0, sizeof *s);
    s->w = w < 1 ? 1 : w;
    s->h = h < 1 ? 1 : h;
    s->stride = s->w;
    s->px = (uint8_t *)host_alloc((size_t)s->stride * (size_t)s->h);
    s->page = (uint8_t)(page != 0);
    s->k = 1u;
    s->span_x = page != 0 ? (uint16_t)(PDOS_SCR_W - 1) : 0xFFFFu;   /* G:0000:1986 in the file: 013Fh */
    s->damage.r = s->w;
    s->damage.b = s->h;
    s->gen = 1u;
}

void pdos_surf_free(PdosSurf *s)
{
    if (s->px != NULL) {
        host_free(s->px);
    }
    memset(s, 0, sizeof *s);
}

void pdos_surf_clear(PdosSurf *s)
{
    if (s->px != NULL) {
        memset(s->px, 0, (size_t)s->stride * (size_t)s->h);
    }
    s->span_x = s->page != 0 ? (uint16_t)(PDOS_SCR_W - 1) : 0xFFFFu;
    pdos_surf_dirty(s, 0, 0, s->w, s->h);
}

void pdos_surf_resize(PdosSurf *s, int32_t w, int32_t h)
{
    uint8_t page = s->page;
    uint32_t gen = s->gen;
    uint16_t *span = s->span;
    struct PdosMach *mach = s->mach;
    uint8_t drv = s->drv;
    uint8_t k = s->k;
    pdos_surf_free(s);
    pdos_surf_init(s, w, h, page);
    s->span = span;
    s->mach = mach;
    s->drv = drv;
    s->k = k;
    s->gen = gen + 1u;
}

void pdos_surf_dirty(PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b)
{
    PresentRect d;
    d.l = l;
    d.t = t;
    d.r = r;
    d.b = b;
    present_rect_clip(&d, s->w, s->h);
    present_rect_union(&s->damage, &d);
    s->gen++;
}

PresentRect pdos_surf_take_damage(PdosSurf *s)
{
    PresentRect d = s->damage;
    memset(&s->damage, 0, sizeof s->damage);
    return d;
}

int32_t pdos_surf_unit(const PdosSurf *s)
{
    return s->k == 2u ? 2 : 1;
}

uint8_t pdos_surf_unit_get(const PdosSurf *s, int32_t x, int32_t y)
{
    int32_t k = pdos_surf_unit(s);
    return s->px[(size_t)(k * y) * (size_t)s->stride + (size_t)(k * x)];
}

void pdos_surf_unit_put(PdosSurf *s, int32_t x, int32_t y, uint8_t v)
{
    int32_t k = pdos_surf_unit(s);
    int32_t j;
    for (j = 0; j < k; j++) {
        memset(s->px + (size_t)(k * y + j) * (size_t)s->stride + (size_t)(k * x), v, (size_t)k);
    }
}

int pdos_surf_copy_units(PdosSurf *dst, int32_t dx, int32_t dy, const PdosSurf *src, int32_t l, int32_t t, int32_t r,
                         int32_t b)
{
    int32_t kd = pdos_surf_unit(dst);
    int32_t ks = pdos_surf_unit(src);
    int32_t y;
    int32_t x;
    int32_t w;
    int clipped = 0;
    if (l < 0) {
        dx -= l;
        l = 0;
    }
    if (t < 0) {
        dy -= t;
        t = 0;
    }
    if (r > src->w / ks) {
        r = src->w / ks;
    }
    if (b > src->h / ks) {
        b = src->h / ks;
    }
    if (dx < 0) {
        l -= dx;
        dx = 0;
        clipped = 1;
    }
    if (dy < 0) {
        t -= dy;
        dy = 0;
        clipped = 1;
    }
    if (dx + (r - l) > dst->w / kd) {
        r = l + (dst->w / kd - dx);
        clipped = 1;
    }
    if (dy + (b - t) > dst->h / kd) {
        b = t + (dst->h / kd - dy);
        clipped = 1;
    }
    w = r - l;
    if (w <= 0 || b - t <= 0) {
        return clipped;
    }
    for (y = 0; y < (b - t) * kd; y++) {
        uint8_t *dr = dst->px + (size_t)(kd * dy + y) * (size_t)dst->stride + (size_t)(kd * dx);
        const uint8_t *sr = src->px + (size_t)((kd * t + y) * ks / kd) * (size_t)src->stride;
        if (kd == ks) {
            memmove(dr, sr + (size_t)(ks * l), (size_t)(ks * w));
            continue;
        }
        for (x = 0; x < w * kd; x++) {
            dr[x] = sr[(kd * l + x) * ks / kd];
        }
    }
    pdos_surf_dirty(dst, kd * dx, kd * dy, kd * (dx + w), kd * (dy + (b - t)));
    return clipped;
}

void pdos_port_init(PdosPort *p, PdosSurf *s, int k)
{
    int kk = k == 2 || s->k == 2u ? 2 : 1;   /* OPT-GFX-PC98-03: a PC-98 page's port has k 2 */
    memset(p, 0, sizeof *p);
    p->s = s;
    p->k = (uint8_t)kk;
    p->maxx = (int16_t)(s->w / kk - 1);
    p->maxy = (int16_t)(s->h / kk - 1);
    p->style = 1u;
    p->colour = 15u;
    p->bg = 0u;
    p->font = 1u;
}

/* DGROUP:0098 and DGROUP:19C2/19D6/19EA as the file holds them (scratch read of CIV_UNP.EXE's
 * data segment, nothing copied): page, origin 0 0, largest 319 199, style, colour 0Fh, background
 * 4, font 0; the screen's style is 1.  O2:015E then sets font 1 in the current port, the screen. */
static void init_ports(PdosMach *m)
{
    int i;
    for (i = 0; i < PDOS_PAGES; i++) {
        PdosPort *p = &m->port[i];
        memset(p, 0, sizeof *p);
        p->s = &m->page[i];
        p->k = m->page[i].k == 2u ? 2u : 1u;   /* OPT-GFX-PC98-03 */
        p->maxx = PDOS_SCR_W - 1;
        p->maxy = PDOS_SCR_H - 1;
        p->style = i == 0 ? 1u : 0u;
        p->colour = 0x0Fu;
        p->bg = 4u;
        p->font = i == 0 ? 1u : 0u;
        m->page[i].span = &m->span_x;
        m->page[i].mach = m;
    }
    m->span_x = (uint16_t)(PDOS_SCR_W - 1);   /* G:0000:1986 in the file: 013Fh, one driver variable (F3) */
    m->cur = &m->port[0];
    memset(&m->dac, 0, sizeof m->dac);
    m->dac.gen = 1u;
    pdos_dac_note_reset();                    /* MODERN-44: the gen repeats; the serial does not */
    m->vga = 1u;
    m->box_texture = 0u;
    pdos_ega_table_init(&m->ega_table);
    pdos_ega_regs_bios(m->ega_reg);
    m->shown = 0u;
}

void pdos_mach_init(PdosMach *m)
{
    int i;
    memset(m, 0, sizeof *m);
    for (i = 0; i < PDOS_PAGES; i++) {
        pdos_surf_init(&m->page[i], PDOS_SCR_W, PDOS_SCR_H, 1);
    }
    init_ports(m);
}

void pdos_mach_free(PdosMach *m)
{
    int i;
    for (i = 0; i < PDOS_PAGES; i++) {
        pdos_surf_free(&m->page[i]);
    }
    memset(m, 0, sizeof *m);
    pdos_dac_note_reset();                    /* MODERN-44: its DAC cleared */
}

void pdos_mach_reset(PdosMach *m)
{
    int i;
    for (i = 0; i < PDOS_PAGES; i++) {
        if (m->page[i].px == NULL) {
            pdos_surf_init(&m->page[i], PDOS_SCR_W, PDOS_SCR_H, 1);
        } else {
            pdos_surf_clear(&m->page[i]);
        }
    }
    init_ports(m);
}

PdosPort *pdos_mach_port(PdosMach *m, int page)
{
    return page >= 0 && page < PDOS_PAGES ? &m->port[page] : NULL;
}

uint16_t *pdos_surf_span(PdosSurf *s)
{
    return s->span != NULL ? s->span : &s->span_x;
}

static PdosMach *g_driver;          /* pdos_mach_set_driver */

PdosMach *pdos_surf_ega(const PdosSurf *s)
{
    PdosMach *m;
    if (s == NULL) {
        return NULL;
    }
    m = s->mach != NULL ? s->mach : s->drv ? g_driver : NULL;
    return m != NULL && m->vga == 0u && m->p98 == 0u ? m : NULL;   /* OPT-GFX-PC98-03: NGRAPHIC is not EGRAPHIC */
}

void pdos_mach_set_driver(PdosMach *m)
{
    g_driver = m;
}

void pdos_mach_set_p98(PdosMach *m, int on)
{
    int32_t k = on ? 2 : 1;
    int i;
    m->p98 = (uint8_t)(on != 0);
    for (i = 0; i < PDOS_PAGES; i++) {
        PdosSurf *s = &m->page[i];
        if (s->px == NULL || s->w != PDOS_SCR_W * k || s->h != PDOS_SCR_H * k) {
            s->k = (uint8_t)k;
            pdos_surf_resize(s, PDOS_SCR_W * k, PDOS_SCR_H * k);
        }
        s->k = (uint8_t)k;
        m->port[i].k = (uint8_t)k;
        m->port[i].maxx = PDOS_SCR_W - 1;
        m->port[i].maxy = PDOS_SCR_H - 1;
    }
}
