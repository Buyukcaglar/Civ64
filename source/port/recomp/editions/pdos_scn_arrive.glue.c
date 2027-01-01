/*
 * pdos_scn_arrive.glue.c - the DOS spaceship arrival O2:0BD7(civ), pure (extension D7l2; pdos_scn_arrive.h).
 *
 * This is civ64's own part: PdosArrive's fields put into the routine's frame and taken out again, its calls (fill, copy,
 * sprite, text, pixel, page) turned into civ64's drawing, the pictures.  What is drawn, where and in which order, the
 * text's chunks and the pan are the program's own code, recompiled from the builder's CIV.EXE (recomp/editions16.py;
 * pdos_scn_arrive.spec.py names the addresses each run begins and ends at).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_draw.h"
#include "pdos_ega.h"
#include "pdos_glyph.h"
#include "pdos_pal.h"
#include "pdos_scn_arrive.h"

#include "../../recomp/editions/pdos_frm.h"

#ifdef CIV_NO_EDITION
/* without the DOS edition its profile never shows: the routine ends at once */
static int rc_arrive(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
#ifdef _MSC_VER
#pragma optimize("", off)                    /* the generated routines take the optimiser very long */
#endif
/*@RECOMP*/
#ifdef _MSC_VER
#pragma optimize("", on)
#endif
/* the slots' numbers are the program's (pdos_scn_arrive.spec.py) */
#define SLOT(i) {(uint8_t)SLOT##i##_NO, (uint16_t)SLOT##i##_RATE, (uint8_t)SLOT##i##_LO, (uint8_t)SLOT##i##_HI}
const PdosArriveSlot pdos_arrive_slots[PDOS_ARRIVE_SLOTS] = {SLOT(0), SLOT(1), SLOT(2), SLOT(3), SLOT(4), SLOT(5)};

/* the frame of O2:0BD7 */
#define F_SIZE 0x246u
#define F_REST (-0x200)                     /* the text after the pan */
#define F_POS (-0x204)
#define F_SHAPE (-0x208)
#define F_CUTS (-0x238)
#define F_START (-0x23C)
#define F_K (-0x23E)
#define F_LEN (-0x240)
#define F_DOT (-0x242)
#define F_DOT_Y (-0x244)
#define F_BG (-0x246)
/* DGROUP */
#define D_PORT 0x00AAu                      /* the screen's port, the ports of pages 1 and 3 */
#define D_PORT1 0x19D4u
#define D_PORT3 0x19FCu
#define D_TEXT 0xBA06u
#define D_VGA 0xD762u
#define H_CUT 0x4000                        /* handles of the planet's cuts */

typedef struct Cut {
    int16_t x, y, w, h;
} Cut;
typedef struct Run {
    PdosMach *m;
    const PdosPic *pic;                     /* the picture to load into page 1 (PLANET1), or the palette's (SPACEST) */
    const PdosPic *planet;                  /* PLANET2, which the cuts are of */
    const PdosPic *sprites;
    Cut *cuts;                              /* taking the cuts: where they go */
    int ncut;
    int no_pic;                             /* PLANET1 is missing: page 1 is left */
    int texts;                              /* non-empty strings drawn */
} Run;
static Cut g_cut[PDOS_ARRIVE_SHAPES];
static int g_ncut;

static PdosPort port_at(const Run *q, uint16_t rec)
{
    PdosPort p = *pdos_mach_port(q->m, frm_r(rec) & 3);
    p.font = (uint16_t)frm_r(rec + 0x10u);
    return p;
}

/* G#32 of a cut of PLANET2 at (x, y): colour 0 transparent, clipped; a pixel outside the picture is 0.  On EGA the cut
 * holds page 1's EGA colours: PLANET2 at (0, 0) through its E0 table */
static void planet(const PdosPic *pic, PdosPort *p, const Cut *k, int32_t x, int32_t y)
{
    PdosSurf *s = p->s;
    int32_t r, c;
    int ega;
    if (pic == NULL || pic->px == NULL || s == NULL) {
        return;
    }
    ega = pdos_surf_ega(s) != NULL;
    for (r = 0; r < k->h; r++) {
        int32_t dy = y + r;
        int32_t py = k->y + r;
        if (dy < 0 || dy >= s->h || py >= (int32_t)pic->h) {
            continue;
        }
        for (c = 0; c < k->w; c++) {
            int32_t dx = x + c;
            int32_t px = k->x + c;
            uint8_t v;
            if (dx < 0 || dx >= s->w || px >= (int32_t)pic->w) {
                continue;
            }
            v = pic->px[(size_t)py * pic->w + (size_t)px];
            if (ega) {
                v = pdos_ega_pic_px(pic, v, px, py);
            }
            if (v != 0u) {
                s->px[(size_t)dy * (size_t)s->stride + (size_t)dx] = v;
            }
        }
    }
    pdos_surf_dirty(s, x, y, x + k->w, y + k->h);
}

static int hook(DosCpu *c, int kind, uint32_t v)
{
    Run *q = (Run *)c->ctx;
    PdosPort p, d;
    int a[8];
    unsigned i;
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;                   /* a probe: the run's end */
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = (int16_t)dosc_arg(c, kind, i);
    }
    switch (v) {
    case 0x0000033Au:                       /* the timer: the wait of a pan step is the caller's */
        c->ax = 8u;
        break;
    case 0x0000077Du:                       /* G#2 (page, x, y, w, h) */
        if (q->cuts != NULL && q->ncut < PDOS_ARRIVE_SHAPES) {
            Cut *k = &q->cuts[q->ncut];
            k->x = (int16_t)a[1];
            k->y = (int16_t)a[2];
            k->w = (int16_t)a[3];
            k->h = (int16_t)a[4];
            c->ax = (uint16_t)(H_CUT + q->ncut++);
        }
        break;
    case 0x000007FBu:                       /* G#20 (port, x, y, w, h, port, x, y) */
        p = port_at(q, (uint16_t)a[0]);
        d = port_at(q, (uint16_t)a[5]);
        if (!q->no_pic) {
            pdos_copy_rect(&p, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3], (uint16_t)a[4], &d, (int16_t)a[6],
                           (int16_t)a[7]);
        }
        break;
    case 0x00000846u:                       /* G#31 */
        pdos_show_page(q->m, a[0]);
        break;
    case 0x0000084Du:                       /* G#32 (port, x, y, sprite) */
        if (a[3] >= H_CUT && a[3] < H_CUT + g_ncut) {
            p = port_at(q, (uint16_t)a[0]);
            planet(q->planet, &p, &g_cut[a[3] - H_CUT], a[1], a[2]);
        }
        break;
    case 0x00000BFAu:                       /* (port, x, y, w, h, colour) */
        p = port_at(q, (uint16_t)a[0]);
        pdos_fill_rect(&p, (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (uint16_t)a[5]);
        break;
    case 0x0000104Fu:                       /* (port, x, y, colour) */
        p = port_at(q, (uint16_t)a[0]);
        pdos_pixel(&p, (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x018200B3u:                       /* (string, x, y, colour) on the screen's port */
        p = port_at(q, (uint16_t)frm_r(D_PORT));
        q->texts += *frm_at((uint16_t)a[0]) != 0u;
        pdos_text_centred(&p, frm_at((uint16_t)a[0]), (int16_t)a[1], (int16_t)a[2], (uint16_t)a[3]);
        break;
    case 0x1FA10220u:                       /* PLANET1 with its palette into page 1 */
        q->no_pic = !pdos_arrive_page1(q->m, q->pic);
        if (!q->no_pic && frm_r(D_VGA) != 0) {
            pdos_dac_load_m0(&q->m->dac, q->pic);       /* EGA: E#28 ignores M0 */
        }
        break;
    case 0x1FA10254u:                       /* SPRITES back into the EGA's page 3 */
        if (q->sprites != NULL) {
            (void)pdos_load_pic(q->m, a[0], q->sprites, 1, 0);
        }
        break;
    case 0x1FA1026Cu:                       /* SPACEST's palette */
        if (q->pic != NULL && q->m->vga) {
            pdos_dac_load_m0(&q->m->dac, q->pic);
        }
        break;
    case 0x20451E62u: {                     /* strcpy: the rest of the text */
        uint8_t *to = frm_at((uint16_t)a[0]);
        const uint8_t *from = frm_at((uint16_t)a[1]);
        size_t n = 0u;
        while (n < PDOS_ARRIVE_TEXT_MAX - 1u && from[n] != 0u) {
            to[n] = from[n];
            n++;
        }
        to[n] = 0u;
        break;
    }
    case 0x20451E94u:                       /* strlen */
        c->ax = (uint16_t)strlen((const char *)frm_at((uint16_t)a[0]));
        break;
    default:                                /* the timer reset, the sound, the pointer, the handles' release */
        break;
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* the machine with the arrival's state; `rest`: the text is the frame's, not DGROUP's.  A NULL `a`: the ports only */
static void fill(DosCpu *c, Run *q, PdosMach *m, const PdosArrive *a, int rest)
{
    int i;
    memset(q, 0, sizeof *q);
    q->m = m;
    frm_begin(c, hook, q);
    frm_w(D_PORT, FRM_PORT(0));
    frm_w(D_PORT1, FRM_PORT(1));
    frm_w(D_PORT3, FRM_PORT(3));
    frm_w(FRM_PORT(0) + 0x10u, PDOS_ARRIVE_FONT);
    frm_w(D_VGA, m != NULL && m->vga != 0u);
    if (a == NULL) {
        return;
    }
    q->planet = a->planet2;
    frm_w(D_VGA, a->ega == 0u);
    frm_w(FRM_PORT(0), a->page);
    if (rest) {
        memcpy(frm_f(F_REST), a->text, PDOS_ARRIVE_TEXT_MAX);
    } else {
        memcpy(frm_at(D_TEXT), a->text, sizeof a->text);
    }
    frm_fw(F_POS, a->pos);
    frm_fw(F_SHAPE, a->shape);
    frm_fw(F_START, a->start);
    frm_fw(F_K, a->k);
    frm_fw(F_LEN, a->len);
    frm_fw(F_DOT, a->dot);
    frm_fw(F_DOT_Y, DOT_Y);
    frm_fw(F_BG, a->bg);
    for (i = 0; i < PDOS_ARRIVE_SHAPES; i++) {
        frm_fw(F_CUTS + 2 * i, H_CUT + i);
    }
}

static int go(DosCpu *c, uint16_t ip)
{
    return frm_run(c, rc_arrive, FRM_OVL, ip, F_SIZE) == DOSC_WAIT;
}

/* the words of the text's run */
static void take_text(PdosArrive *a, int rest)
{
    if (rest) {
        memset(a->text, 0, sizeof a->text);
        memcpy(a->text, frm_f(F_REST), PDOS_ARRIVE_TEXT_MAX);
    } else {
        memcpy(a->text, frm_at(D_TEXT), sizeof a->text);
    }
    a->len = frm_fr(F_LEN);
    a->pos = frm_fr(F_POS);
    a->start = frm_fr(F_START);
}

static void cuts(void)
{
    DosCpu c;
    Run q;
    if (g_ncut == 0) {
        fill(&c, &q, NULL, NULL, 0);
        q.cuts = g_cut;
        (void)go(&c, 0x0C06u);
        g_ncut = q.ncut;
    }
}

void pdos_arrive_text(PdosArrive *a, const uint8_t *sec, uint32_t n, const char *const vals[PDOS_TOKENS])
{
    DosCpu c;
    Run q;
    size_t l;
    memset(a->text, 0, sizeof a->text);
    if (sec != NULL && n > 0u) {
        if (n > PDOS_ARRIVE_TEXT_MAX - 1u) {
            n = PDOS_ARRIVE_TEXT_MAX - 1u;
        }
        memcpy(a->text, sec, n);
    }
    pdos_tokens(a->text, PDOS_ARRIVE_TEXT_MAX, vals);
    l = strlen((const char *)a->text);
    memset(a->text + l, 0, sizeof a->text - l);     /* the replacements' stale tail (never drawn) */
    fill(&c, &q, NULL, NULL, 0);
    memcpy(frm_at(D_TEXT), a->text, sizeof a->text);
    (void)go(&c, 0x0E8Eu);
    take_text(a, 0);
}

int pdos_arrive_begin(PdosArrive *a, PdosMach *m, const PdosPic *planet1, const PdosPic *planet2)
{
    DosCpu c;
    Run q;
    cuts();
    a->planet2 = planet2;
    a->shape = -1;                          /* an unset word of the stack in the program */
    a->steps = 0u;
    a->chunks = 0u;
    a->ega = (uint8_t)(m->vga == 0u);
    fill(&c, &q, m, NULL, 0);
    q.pic = planet1;
    (void)go(&c, 0x0C60u);
    a->bg = (uint8_t)frm_fr(F_BG);
    a->page = (int8_t)frm_r(FRM_PORT(0));
    (void)go(&c, 0x0E8Eu);
    a->k = frm_fr(F_K);
    a->dot = frm_fr(F_DOT);
    return !q.no_pic;
}

int pdos_arrive_step(PdosArrive *a, PdosMach *m)
{
    DosCpu c;
    Run q;
    int16_t pos = a->pos;
    if (a->k < 0 || a->k >= PDOS_ARRIVE_COLS) {
        return 0;
    }
    cuts();
    fill(&c, &q, m, a, 0);
    if (!go(&c, 0x10D7u)) {
        return 0;
    }
    take_text(a, 0);
    a->shape = frm_fr(F_SHAPE);
    a->dot = frm_fr(F_DOT);
    a->k = frm_fr(F_K);
    a->page = (int8_t)frm_r(FRM_PORT(0));
    if (a->pos != pos && q.texts != 0) {
        a->chunks++;                        /* a visible chunk */
    }
    a->steps++;
    return 1;
}

void pdos_arrive_rest(PdosArrive *a)
{
    DosCpu c;
    Run q;
    fill(&c, &q, NULL, a, 0);
    (void)go(&c, 0x11BEu);
    take_text(a, 1);
    a->start = -1;
}

void pdos_arrive_page0(PdosArrive *a, PdosMach *m)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, a, 0);
    (void)go(&c, 0x11ABu);
    a->page = (int8_t)frm_r(FRM_PORT(0));
}

int pdos_arrive_next(PdosArrive *a)
{
    DosCpu c;
    Run q;
    fill(&c, &q, NULL, a, 1);
    if (!go(&c, 0x137Eu)) {
        return 0;
    }
    take_text(a, 1);
    return c.ip == 0x13BEu;                 /* else the key wait follows */
}

void pdos_arrive_chunk(PdosArrive *a, PdosMach *m)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, a, 1);
    frm_w(FRM_PORT(0), 0);
    if (a->start < 0 || a->start >= PDOS_ARRIVE_TEXT_MAX) {
        frm_fw(F_START, 0);
    }
    (void)go(&c, 0x13BEu);
    a->chunks++;
}

void pdos_arrive_dot(PdosMach *m, int on)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, NULL, 0);
    (void)go(&c, on ? 0x1418u : 0x143Cu);
}

int pdos_arrive_page1(PdosMach *m, const PdosPic *pic)
{
    PdosSurf *s = &m->page[1];
    int32_t r;
    size_t w, x;
    int ega = pdos_surf_ega(s) != NULL;
    if (pic == NULL || pic->px == NULL || pic->w == 0u || pic->h == 0u) {
        return 0;
    }
    w = pic->w < (uint16_t)s->w ? pic->w : (size_t)s->w;
    for (r = 0; r < (int32_t)pic->h && r < s->h; r++) {
        uint8_t *row = s->px + (size_t)r * (size_t)s->stride;
        const uint8_t *src = pic->px + (size_t)r * pic->w;
        if (ega) {
            for (x = 0u; x < w; x++) {
                row[x] = pdos_ega_pic_px(pic, src[x], (int32_t)x, r);   /* E#19 through the picture's E0 table */
            }
        } else {
            memcpy(row, src, w);
        }
    }
    pdos_surf_dirty(s, 0, 0, (int32_t)w, r);
    return 1;
}

void pdos_arrive_show(PdosMach *m, const PdosPic *pal)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, NULL, 0);
    q.pic = pal;
    (void)go(&c, 0x1233u);
}

void pdos_arrive_copy1(PdosMach *m)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, NULL, 0);
    (void)go(&c, 0x135Eu);
}

void pdos_arrive_clear(PdosMach *m, const PdosPic *sprites)
{
    DosCpu c;
    Run q;
    fill(&c, &q, m, NULL, 0);
    q.sprites = sprites;
    (void)go(&c, 0x14C6u);
}
