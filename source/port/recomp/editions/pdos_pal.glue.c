/*
 * pdos_pal.glue.c - DOS palettes (pdos_pal.h; extension D4a; docs/dos/PALETTE.md).  This is civ64's own part: the DAC
 * model, its conversion and serials, the slots' state between steps.  The recipes, the fade step and the cycling slots
 * are recompiled from the builder's own CIV.EXE (recomp/editions16.py; pdos_pal.spec.py names the routines).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pdos_compose.h"
#include "pdos_ega.h"
#include "pdos_pal.h"
#include "pdos_shapes98.h"
#include "../../recomp/editions/pdos_rc.h"

#ifdef CIV_NO_EDITION
/* without the DOS edition: the routines end at once */
static int rc_pal_root(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_pal_iface(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_pal_king(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_pal_terrain(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_pal_fade(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
static int rc_pal_cycle(DosCpu *c)
{
    (void)c;
    return DOSC_LOST;
}
#endif
/*@RECOMP*/
/* Choice B1, (v * 255 + 31) / 63 for v = 0..63 */
const uint8_t pdos_v8[64] = {
      0,   4,   8,  12,  16,  20,  24,  28,  32,  36,  40,  45,  49,  53,  57,  61,
     65,  69,  73,  77,  81,  85,  89,  93,  97, 101, 105, 109, 113, 117, 121, 125,
    130, 134, 138, 142, 146, 150, 154, 158, 162, 166, 170, 174, 178, 182, 186, 190,
    194, 198, 202, 206, 210, 215, 219, 223, 227, 231, 235, 239, 243, 247, 251, 255};

static uint32_t g_dac_serial;              /* MODERN-44: pdos_dac_serial (pdos_pal.h) */

static void touch(PdosDac *d)
{
    d->gen++;
    g_dac_serial++;
}

uint32_t pdos_dac_serial(void)
{
    return g_dac_serial;
}

void pdos_dac_note_write(PdosDac *d)
{
    touch(d);
}

void pdos_dac_note_reset(void)
{
    g_dac_serial++;
}

void pdos_dac_clear(PdosDac *d)
{
    memset(d->v, 0, sizeof d->v);
    touch(d);
}

void pdos_dac_set(PdosDac *d, int index, int r, int g, int b)
{
    uint8_t *e = d->v[index & 255];
    e[0] = (uint8_t)(r & 63);
    e[1] = (uint8_t)(g & 63);
    e[2] = (uint8_t)(b & 63);
    touch(d);
}

void pdos_dac_load_m0(PdosDac *d, const PdosPic *pic)
{
    uint32_t i, k;
    if (pic == NULL || !pic->has_m0) {
        return;
    }
    /* G#28 G:0000:017C..0188 counts `last - first + 1` in 16 bits and G:0000:01A1 writes that many
     * triples with an 8-bit index, so last < first would write about 65536 triples read far past the
     * chunk (memory DOS does not define).  Here last < first writes nothing: a recorded deviation
     * (review F6), unreachable with the shipped files (PALETTE 5: every M0 chunk is 0..255). */
    for (i = pic->m0_first, k = 0u; i <= pic->m0_last && i < 256u; i++, k++) {
        d->v[i][0] = pic->m0[3u * k];
        d->v[i][1] = pic->m0[3u * k + 1u];
        d->v[i][2] = pic->m0[3u * k + 2u];
    }
    touch(d);
}

void pdos_dac_from_m0(PdosDac *d, const PdosPic *pic)
{
    uint32_t i;
    if (pic == NULL || !pic->has_m0) {
        return;
    }
    for (i = 0u; i < 256u; i++) {
        d->v[i][0] = pic->m0[3u * i];
        d->v[i][1] = pic->m0[3u * i + 1u];
        d->v[i][2] = pic->m0[3u * i + 2u];
    }
    touch(d);
}

void pdos_dac_load_raw(PdosDac *d, int first, int last, const uint8_t *rgb6)
{
    int i;
    for (i = first; i <= last && i < 256; i++) {
        if (i >= 0) {
            d->v[i][0] = rgb6[3 * (i - first)];
            d->v[i][1] = rgb6[3 * (i - first) + 1];
            d->v[i][2] = rgb6[3 * (i - first) + 2];
        }
    }
    touch(d);
}

void pdos_dac_copy_range(PdosDac *d, const PdosDac *src, int first, int last)
{
    int i;
    for (i = first; i <= last && i < 256; i++) {
        if (i >= 0) {
            memcpy(d->v[i], src->v[i], 3u);
        }
    }
    /* OPT-GFX-PC98-04: the play palette onto the PC-98 driver's N machine, whose pages hold colours 0..15: entries
     * 0..15 BASE.PIC's, the play palette's 16..31 (pdos_ega_set_p98), as root 1358:1E78 sets them for play */
    if (pdos_ega_p98_on() && src == &pdos_ma()->dac && d == &pdos_mn()->dac && pdos_mn()->p98 != 0u &&
        first <= (int)PDOS_P98_MAP_DAC && last >= (int)PDOS_P98_MAP_DAC + 15) {
        memcpy(d->v[0], src->v[PDOS_P98_MAP_DAC], 48u);
    }
    touch(d);
}

void pdos_dac_to_rgb8(const PdosDac *d, uint8_t rgb8[768])
{
    int i, c;
    for (i = 0; i < 256; i++) {
        for (c = 0; c < 3; c++) {
            rgb8[3 * i + c] = pdos_v8[d->v[i][c] & 63];
        }
    }
}

void pdos_dac_fill(PdosDac *d, int r, int g, int b)
{
    int i;
    for (i = 0; i < 256; i++) {
        d->v[i][0] = (uint8_t)(r & 63);
        d->v[i][1] = (uint8_t)(g & 63);
        d->v[i][2] = (uint8_t)(b & 63);
    }
    touch(d);
}

/* ---- the runs ------------------------------------------------------------------------------------- */
#define PAL_A 0xBDEEu                   /* the program's three .PAL buffers; the triples start at + 6 */
#define PAL_B 0xC1D6u
#define PAL_C 0xC5BEu
#define PAL_DATA 6u
#define PAL_IFACE 0x6B34u               /* the saved interface colours */
#define FADE_TARGET 0xBA06u
#define FADE_START 0xBD06u
#define FADE_OUT 0xC006u
#define CYC_SEG 0x25CFu                 /* the slots' own data segment */
#define CYC_REC 0x0100u                 /* where the glue puts the one record of a run */
#define OVL_SEG 0x2374u

typedef struct PalRun {
    PdosDac *d;
    const PdosPic *pic[2];              /* what the program's loads read, in their order */
    const uint8_t *iface;
    PdosPlay *play;
    uint8_t index;                      /* the DAC's register and component counters */
    uint8_t comp;
    uint8_t wrote;
    int n;
} PalRun;

static uint8_t *pal_mem(DosCpu *c, uint16_t off)
{
    return c->mem + dosc_lin(PDOS_RC_PAL, off);
}

static int pal_hook(DosCpu *c, int kind, uint32_t v)
{
    PalRun *q = (PalRun *)c->ctx;
    if (kind == DOSC_OUT || kind == DOSC_IN) {      /* 3C7h, 3C8h: the register; 3C9h: its components */
        if (c->port != 0x3C9u) {
            q->index = (uint8_t)c->data;
            q->comp = 0u;
            return 0;
        }
        if (kind == DOSC_IN) {
            c->data = q->d->v[q->index][q->comp];
        } else {
            q->d->v[q->index][q->comp] = (uint8_t)c->data;
            q->wrote = 1u;
        }
        if (++q->comp == 3u) {
            q->comp = 0u;
            q->index++;
        }
        return 0;
    }
    if (kind != DOSC_FAR && kind != DOSC_NEAR) {    /* a near call here is push cs, call: a far one's stack */
        return DOSC_WAIT;
    }
    switch (v) {
    case 0x1FA10288u: {                             /* load a .PAL into the buffer */
        const PdosPic *pic = q->n < 2 ? q->pic[q->n++] : NULL;
        uint8_t *m = pal_mem(c, dosc_arg(c, DOSC_FAR, 1u));
        if (pic != NULL) {
            memcpy(m + PAL_DATA, pic->m0, sizeof pic->m0);
        }
        memcpy(pal_mem(c, PAL_IFACE), q->iface != NULL ? q->iface : m + PAL_DATA, 48u);
        break;
    }
    case 0x00000833u: {                             /* G#28: the buffer to the DAC */
        PdosPic tmp = *q->pic[0];
        memcpy(tmp.m0, pal_mem(c, dosc_arg(c, DOSC_FAR, 0u)) + PAL_DATA, sizeof tmp.m0);
        pdos_dac_load_m0(q->d, &tmp);
        break;
    }
    case 0x1DC40698u:
        pdos_dac_set(q->d, dosc_arg(c, DOSC_FAR, 0u), dosc_arg(c, DOSC_FAR, 1u), dosc_arg(c, DOSC_FAR, 2u),
                     dosc_arg(c, DOSC_FAR, 3u));
        break;
    case 0x20452A08u: {                             /* memcpy(to, from, n) */
        uint16_t to = dosc_arg(c, DOSC_FAR, 0u);
        uint16_t from = dosc_arg(c, DOSC_FAR, 1u);
        memmove(pal_mem(c, to), pal_mem(c, from), dosc_arg(c, DOSC_FAR, 2u));
        break;
    }
    case 0x00000382u: {                             /* set up slot n */
        unsigned slot = dosc_arg(c, DOSC_FAR, 0u) - 1u;
        if (q->play != NULL && slot < PDOS_PLAY_SLOTS) {
            (void)pdos_cycle_setup(&q->play->slot[slot], q->d, dosc_arg(c, DOSC_FAR, 2u), dosc_arg(c, DOSC_FAR, 3u));
        }
        break;
    }
    default:
        return DOSC_WAIT;
    }
    dosc_ret(c, DOSC_FAR, 0u);
    return 0;
}

static void pal_cpu(DosCpu *c, PalRun *q)
{
    pdos_rc_cpu(c, NULL, pal_hook, q);
    c->ds = c->es = c->ss = PDOS_RC_PAL;
    c->bp = (uint16_t)(c->sp - 8u);                 /* the frame of a routine entered in its middle */
    c->sp = (uint16_t)(c->sp - 0x80u);
}

static void pal_put(DosCpu *c, uint16_t buffer, const PdosPic *pic)
{
    if (pic != NULL && pic->has_m0) {
        memcpy(pal_mem(c, (uint16_t)(buffer + PAL_DATA)), pic->m0, sizeof pic->m0);
    } else {
        memset(pal_mem(c, (uint16_t)(buffer + PAL_DATA)), 0, 768u);
    }
}

static void pal_out(DosCpu *c, uint16_t at_, PdosDac *out)
{
    memcpy(out->v, pal_mem(c, at_), sizeof out->v);
    touch(out);
}

/* ---- recipes ------------------------------------------------------------------------------------ */
void pdos_recipe_pedia(PdosDac *d, const PdosPic *pal, const uint8_t iface[48])
{
    DosCpu c;
    PalRun q;
    if (pal == NULL || !pal->has_m0) {
        return;
    }
    memset(&q, 0, sizeof q);
    q.d = d;
    q.pic[0] = pal;
    q.iface = iface;
    pal_cpu(&c, &q);
    dosc_w16(&c, c.ds, 0xD762u, 1u);                 /* VGA */
    dosc_push(&c, 0u);                               /* the name: the glue knows the picture */
    dosc_enter(&c, 0x1DC4u, 0x047Du, 1);
    (void)rc_pal_root(&c);
}

void pdos_iface_save(uint8_t iface[48], const PdosPic *sp256_pal)
{
    DosCpu c;
    PalRun q;
    if (sp256_pal == NULL || !sp256_pal->has_m0) {
        return;
    }
    memset(&q, 0, sizeof q);
    pal_cpu(&c, &q);
    pal_put(&c, PAL_A, sp256_pal);
    dosc_enter(&c, OVL_SEG, 0x16DAu, 1);
    if (rc_pal_iface(&c) == DOSC_STOP) {
        memcpy(iface, pal_mem(&c, PAL_IFACE), 48u);
    }
}

void pdos_recipe_grey253(PdosDac *d, int level)
{
    pdos_dac_set(d, 253, level, level, level);
}

void pdos_recipe_terrain_page(PdosDac *d, const PdosPic *sp256_pal)
{
    DosCpu c;
    PalRun q;
    PdosPic none;
    memset(&q, 0, sizeof q);
    if (sp256_pal == NULL) {
        memset(&none, 0, sizeof none);
        sp256_pal = &none;
    }
    q.d = d;
    q.pic[0] = sp256_pal;
    pal_cpu(&c, &q);
    dosc_w16(&c, c.ds, 0xD762u, 1u);
    dosc_enter(&c, OVL_SEG, 0x0AF0u, 1);
    (void)rc_pal_terrain(&c);
}

void pdos_recipe_play(PdosDac *out, const PdosPic *sp256_pal, const PdosPic *back_pal)
{
    DosCpu c;
    PalRun q;
    memset(&q, 0, sizeof q);
    pdos_dac_from_m0(out, sp256_pal);
    pal_cpu(&c, &q);
    memcpy(pal_mem(&c, PAL_C + PAL_DATA), out->v, sizeof out->v);
    pal_put(&c, PAL_B, back_pal);
    dosc_enter(&c, 0x0238u, 0x1C6Au, 1);
    if (rc_pal_root(&c) == DOSC_STOP) {
        pal_out(&c, PAL_C + PAL_DATA, out);
    }
}

void pdos_recipe_king(PdosDac *out, const PdosPic *base_pal, const PdosPic *king_pal)
{
    DosCpu c;
    PalRun q;
    memset(&q, 0, sizeof q);
    pdos_dac_from_m0(out, base_pal);
    pal_cpu(&c, &q);
    memcpy(pal_mem(&c, PAL_A + PAL_DATA), out->v, sizeof out->v);
    pal_put(&c, PAL_B, king_pal);
    dosc_enter(&c, OVL_SEG, 0x22CAu, 1);
    if (rc_pal_king(&c) == DOSC_STOP) {
        pal_out(&c, PAL_A + PAL_DATA, out);
    }
}

void pdos_recipe_discovery(PdosDac *out, const PdosPic *iconpg1_pal, const PdosPic *discovr_pal)
{
    DosCpu c;
    PalRun q;
    memset(&q, 0, sizeof q);
    pdos_dac_from_m0(out, iconpg1_pal);
    pal_cpu(&c, &q);
    memcpy(pal_mem(&c, PAL_C + PAL_DATA), out->v, sizeof out->v);
    pal_put(&c, PAL_B, discovr_pal);
    dosc_enter(&c, 0x0ADEu, 0x1970u, 1);
    if (rc_pal_root(&c) == DOSC_STOP) {
        pal_out(&c, PAL_C + PAL_DATA, out);
    }
}

/* ---- fades -------------------------------------------------------------------------------------- */
void pdos_fade_step(PdosDac *out, const PdosDac *start, const PdosDac *target, uint16_t w)
{
    DosCpu c;
    PalRun q;
    memset(&q, 0, sizeof q);
    pal_cpu(&c, &q);
    memcpy(pal_mem(&c, FADE_START), start->v, sizeof start->v);
    memcpy(pal_mem(&c, FADE_TARGET), target->v, sizeof target->v);
    dosc_w16(&c, c.ds, 0x0062u, 0u);                 /* the first entry (with the count added: 0), the count */
    dosc_w16(&c, c.ds, 0x0064u, 256u);
    dosc_w16(&c, c.ds, 0x006Au, w);
    dosc_w16(&c, c.ds, 0x006Cu, 0u);                 /* the step of w: the caller's affair */
    dosc_enter(&c, 0u, 0x05B7u, 0);
    if (rc_pal_fade(&c) == DOSC_DONE) {
        memcpy(out->v, pal_mem(&c, FADE_OUT), sizeof out->v);
    }
    touch(out);
}

/* ---- cycling ------------------------------------------------------------------------------------ */
/* The record of slot 1: the step, the position and 3 count in bytes, the first register, the rate, the countdown, the
 * colours from + 9 */
static void cycle_cpu(DosCpu *c, PalRun *q, PdosDac *d)
{
    memset(q, 0, sizeof *q);
    q->d = d;
    pal_cpu(c, q);
    dosc_w16(c, CYC_SEG, 0u, 0u);
    dosc_w16(c, CYC_SEG, 2u, CYC_REC);
    dosc_w16(c, CYC_SEG, 4u, 0xFFFFu);               /* the end of the slots */
}

int pdos_cycle_setup(PdosCycle *c, const PdosDac *d, int lo, int hi)
{
    DosCpu cpu;
    PalRun q;
    PdosDac regs = *d;                               /* read only, through the same hook */
    if (hi <= lo) {
        return 0;
    }
    cycle_cpu(&cpu, &q, &regs);
    dosc_w16(&cpu, CYC_SEG, CYC_REC + 4u, 0u);
    dosc_push(&cpu, (uint16_t)hi);
    dosc_push(&cpu, (uint16_t)lo);
    dosc_push(&cpu, 1u);
    dosc_push(&cpu, 1u);
    dosc_enter(&cpu, 0u, 0x0382u, 1);
    if (rc_pal_cycle(&cpu) != DOSC_DONE || dosc_r16(&cpu, CYC_SEG, CYC_REC + 4u) == 0u) {
        return 0;
    }
    c->count = (uint8_t)(dosc_r16(&cpu, CYC_SEG, CYC_REC + 4u) / 3u);
    c->lo = (uint8_t)dosc_r8(&cpu, CYC_SEG, CYC_REC + 6u);
    c->pos = (uint8_t)(dosc_r16(&cpu, CYC_SEG, CYC_REC + 2u) / 3u);
    memcpy(c->colours, cpu.mem + dosc_lin(CYC_SEG, CYC_REC + 9u), 3u * (2u * c->count - 1u));
    return 1;
}

/* n steps of the program's timer routine, one DAC write for the serials */
static void cycle_run(PdosCycle *c, PdosDac *d, int dir, uint32_t n)
{
    DosCpu cpu;
    PalRun q;
    uint32_t i;
    cycle_cpu(&cpu, &q, d);
    dosc_w16(&cpu, CYC_SEG, CYC_REC + 2u, (uint16_t)(3u * c->pos));
    dosc_w16(&cpu, CYC_SEG, CYC_REC + 4u, (uint16_t)(3u * c->count));
    dosc_w8(&cpu, CYC_SEG, CYC_REC + 6u, c->lo);
    dosc_w8(&cpu, CYC_SEG, CYC_REC + 7u, 1u);        /* the rate: every call steps */
    memcpy(cpu.mem + dosc_lin(CYC_SEG, CYC_REC + 9u), c->colours, 3u * (2u * c->count - 1u));
    dosc_push(&cpu, dir >= 0 ? 1u : 0xFFFFu);
    dosc_enter(&cpu, 0u, 0x03FAu, 1);
    if (rc_pal_cycle(&cpu) != DOSC_DONE) {
        return;
    }
    for (i = 0u; i < n; i++) {
        dosc_enter(&cpu, 0u, 0x044Au, 1);
        if (rc_pal_cycle(&cpu) != DOSC_DONE) {
            return;
        }
    }
    c->pos = (uint8_t)(dosc_r16(&cpu, CYC_SEG, CYC_REC + 2u) / 3u);
    if (q.wrote != 0u) {
        touch(d);
    }
}

void pdos_cycle_step(PdosCycle *c, PdosDac *d, int dir)
{
    if (c->count == 0u) {
        return;
    }
    c->dir = (int8_t)(dir >= 0 ? 1 : -1);
    cycle_run(c, d, dir, 1u);
}

void pdos_cycle_advance(PdosCycle *c, PdosDac *d, int dir, uint32_t n)
{
    if (c->count == 0u || n == 0u) {
        return;
    }
    c->dir = (int8_t)(dir >= 0 ? 1 : -1);
    n %= c->count;
    cycle_run(c, d, dir, n != 0u ? n : c->count);    /* a whole turn: the same position, the DAC written */
}

/* ---- the play palette --------------------------------------------------------------------------- */
void pdos_play_reset(PdosPlay *p)
{
    memset(p, 0, sizeof *p);
    p->dac_gen = ~0u;
}

void pdos_play_slots_setup(PdosPlay *p, const PdosDac *d)
{
    DosCpu c;
    PalRun q;
    PdosDac regs = *d;
    memset(&q, 0, sizeof q);
    q.d = &regs;
    q.play = p;
    pal_cpu(&c, &q);
    dosc_enter(&c, 0x1DC4u, 0x05DDu, 1);
    (void)rc_pal_root(&c);
    p->slot[0].dir = p->slot[1].dir = p->slot[2].dir = 1;
}

void pdos_play_first(PdosPlay *p, PdosDac *d, const PdosPic *sp257)
{
    pdos_dac_load_m0(d, sp257);                      /* R:01A8:0867 */
    pdos_play_slots_setup(p, d);                     /* R:01A8:086F */
}

void pdos_play_back(PdosPlay *p, PdosDac *d, const PdosPic *sp256_pal, const PdosPic *back_pal)
{
    PdosDac target;
    int i;
    memset(&target, 0, sizeof target);
    pdos_recipe_play(&target, sp256_pal, back_pal);
    memcpy(d->v, target.v, sizeof d->v);             /* the fade of R:0238:1C86 ends on it */
    touch(d);
    /* extension D6e (the D6c review's R3): R:1DC4:0626 restarts the stopped slots through R:0000:03FA (the step
     * +3, the countdown reloaded) without R:0000:0382, so each slot keeps its captured colours and its position;
     * the next cycle writes them over the recipe's entries 96..127.  A slot never set up (no WdwMapOpen exit yet)
     * is set up from the new DAC (a guard: DOS has no such state) */
    for (i = 0; i < PDOS_PLAY_SLOTS; i++) {
        if (p->slot[i].count == 0u) {
            pdos_play_slots_setup(p, d);
            return;
        }
        p->slot[i].dir = 1;
    }
}

void pdos_play_cycle(PdosPlay *p, PdosDac *d)
{
    int i;
    for (i = 0; i < PDOS_PLAY_SLOTS; i++) {
        pdos_cycle_step(&p->slot[i], d, 1);
    }
}

const uint8_t *pdos_play_rgb8(PdosPlay *p, const PdosDac *d, uint32_t *gen)
{
    if (p->dac_gen != d->gen) {
        pdos_dac_to_rgb8(d, p->rgb8);
        p->dac_gen = d->gen;
        p->gen++;
    }
    if (gen != NULL) {
        *gen = p->gen;
    }
    return p->rgb8;
}
