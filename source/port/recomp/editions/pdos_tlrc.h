/*
 * pdos_tlrc.h - what the glue files of the timed programs share (the intro, Birth): a recompiled routine is run from one
 * wait to the next, and nothing of the machine is kept between two runs.  Every run starts on a cleared segment with the
 * routine's frame at TLRC_BP, its words filled from the timeline's variables (PdosTl.v) and its ip at the address behind
 * the wait; at the next wait the words go back.  So a timeline may be copied, and several may be under way.
 *
 * The drawing ports of the program are records here whose first word is the page and whose word +10h is the font; before
 * every call of the glue and at the end of a run they are brought to the presentation's current port.
 */
#ifndef CIV_PDOS_TLRC_H
#define CIV_PDOS_TLRC_H
#include <stdio.h>
#include <string.h>

#include "../../present/dos/pdos_common.h"
#include "../../present/dos/pdos_draw.h"
#include "../../present/dos/pdos_ega.h"
#include "../../present/dos/pdos_mach.h"
#include "../../present/dos/pdos_pal.h"
#include "../../present/dos/pdos_tl.h"
#include "pdos_rc.h"

#define TLRC_BP 0xFE00u                 /* the routine's bp */
#define TLRC_PORTS 0xF000u              /* the port records: the current one, then those of pages 1..3 */
#define TLRC_PORT(i) ((uint16_t)(TLRC_PORTS + 0x20u * (unsigned)(i)))
#define TLRC_ENTRY 2                    /* sp - bp where a routine is entered (before its push bp) */

typedef struct TlRc {
    DosCpu c;
    PdosTl *tl;
    uint16_t cur;                       /* the DGROUP word that points at the current port */
    uint16_t page;                      /* the current port's words as last seen */
    uint16_t font;
    const char *unit;                   /* the overlay's name in the step log, and its segment */
    uint16_t seg;
} TlRc;

/* the step log's name of an address, kept for good (a few dozen in all) */
static inline const char *tlrc_name(const char *unit, unsigned off)
{
    static struct {
        const char *unit;
        unsigned off;
        char s[16];
    } t[192];
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0] && t[i].unit != NULL; i++) {
        if (t[i].off == off && strcmp(t[i].unit, unit) == 0) {
            return t[i].s;
        }
    }
    if (i == sizeof t / sizeof t[0]) {
        return "-";
    }
    t[i].unit = unit;
    t[i].off = off;
    (void)snprintf(t[i].s, sizeof t[i].s, "%s:%04X", unit, off & 0xFFFFu);
    return t[i].s;
}

/* in a hook of a far call: the call's own address */
static inline const char *tlrc_here(const TlRc *r, const DosCpu *c)
{
    unsigned off = (unsigned)c->ip - 5u;
    if (c->cs == r->seg) {
        return tlrc_name(r->unit, off);
    }
    return tlrc_name(c->cs == 0x01A8u ? "R:01A8" : "R:1DC4", off);
}

static inline uint16_t tlrc_get(const TlRc *r, uint16_t off)
{
    return (uint16_t)dosc_r16(&r->c, PDOS_RC_TL, off);
}
static inline int32_t tlrc_s(const TlRc *r, uint16_t off)
{
    return (int32_t)(int16_t)tlrc_get(r, off);
}
static inline void tlrc_set(TlRc *r, uint16_t off, int32_t v)
{
    dosc_w16(&r->c, PDOS_RC_TL, off, (uint16_t)((uint32_t)v & 0xFFFFu));
}

/* the page the presentation's current port draws on: 0..3, or -1 */
static inline int tlrc_page(const PdosTl *tl)
{
    int i;
    for (i = 0; i < PDOS_PAGES; i++) {
        if (tl->m->cur->s == &tl->m->page[i]) {
            return i;
        }
    }
    return -1;
}

/* the current port's page and font, when the program has stored new ones */
static inline void tlrc_sync(TlRc *r)
{
    uint16_t page = tlrc_get(r, TLRC_PORT(0));
    uint16_t font = tlrc_get(r, (uint16_t)(TLRC_PORT(0) + 0x10u));
    if (page != r->page) {
        r->page = page;
        if (page < PDOS_PAGES) {
            r->tl->m->cur->s = &r->tl->m->page[page];
        }
    }
    if (font != r->font) {
        r->font = font;
        r->tl->m->cur->font = font;
    }
}

/* the machine before a run: p1..p3 are the DGROUP words that hold the ports of pages 1..3 (0: none), nowhere the word of
 * a current port on no page */
static inline void tlrc_begin(TlRc *r, PdosTl *tl, DosHook hook, void *ctx, uint16_t cur, const uint16_t p[3], uint16_t nowhere)
{
    int page = tlrc_page(tl);
    int i;
    pdos_rc_cpu(&r->c, NULL, hook, ctx);
    memset(r->c.mem + ((size_t)PDOS_RC_TL << 4), 0, 0x10000u);
    r->c.ds = r->c.es = r->c.ss = PDOS_RC_TL;
    r->c.bp = TLRC_BP;
    tlrc_set(r, TLRC_BP + 2u, (int32_t)DOSC_END_IP);
    tlrc_set(r, TLRC_BP + 4u, (int32_t)DOSC_END_CS);
    r->tl = tl;
    r->cur = cur;
    tlrc_set(r, cur, TLRC_PORT(0));
    for (i = 0; i < 3; i++) {
        tlrc_set(r, TLRC_PORT(i + 1), i + 1);
        if (p[i] != 0u) {
            tlrc_set(r, p[i], TLRC_PORT(i + 1));
        }
    }
    r->page = page >= 0 ? (uint16_t)page : nowhere;
    r->font = (uint16_t)tl->m->cur->font;
    tlrc_set(r, TLRC_PORT(0), r->page);
    tlrc_set(r, TLRC_PORT(0) + 0x10u, r->font);
}

/* a run from seg:ip with sp = bp + spx; the DOSC_ result */
static inline int tlrc_run(TlRc *r, int (*prog)(DosCpu *), uint16_t seg, uint16_t ip, int spx)
{
    int k;
    r->c.sp = (uint16_t)(TLRC_BP + (unsigned)spx);
    r->c.cs = seg;
    r->c.ip = ip;
    k = prog(&r->c);
    tlrc_sync(r);
    return k;
}

static inline PdosPort *tlrc_port(const TlRc *r, uint16_t off)
{
    return off == TLRC_PORT(0) ? r->tl->m->cur : pdos_mach_port(r->tl->m, (int)((off - TLRC_PORTS) / 0x20u));
}

/* a string of the program's memory */
static inline const uint8_t *tlrc_str(const TlRc *r, uint16_t off, uint8_t buf[256])
{
    unsigned n = 0u;
    while (n < 255u && (buf[n] = (uint8_t)dosc_r8(&r->c, PDOS_RC_TL, (uint16_t)(off + n))) != 0u) {
        n++;
    }
    buf[n] = 0u;
    return buf;
}
static inline void tlrc_put(TlRc *r, uint16_t off, const uint8_t *s, uint32_t n)
{
    uint32_t i;
    for (i = 0u; i < n; i++) {
        dosc_w8(&r->c, PDOS_RC_TL, (uint16_t)(off + i), s[i]);
    }
}

/* the calls of CIV.EXE's drawing driver, sound and library that the timed programs share: 1 when v was one of them */
static inline int tlrc_dos(TlRc *r, DosCpu *c, int kind, uint32_t v)
{
#define A(i) dosc_arg(c, kind, i)
    PdosTl *tl = r->tl;
    uint8_t buf[256];
    if (kind != DOSC_FAR) {
        return 0;
    }
    switch (v) {
    case 0x00000BFAu:
        pdos_fill_rect(tlrc_port(r, A(0)), (int16_t)A(1), (int16_t)A(2), (int16_t)A(3), (int16_t)A(4), A(5));
        break;
    case 0x000007FBu:
        pdos_copy_rect(tlrc_port(r, A(0)), (int16_t)A(1), (int16_t)A(2), A(3), A(4), tlrc_port(r, A(5)), (int16_t)A(6),
                       (int16_t)A(7));
        break;
    case 0x00000846u:
        pdos_show_page(tl->m, A(0));
        break;
    case 0x0000104Fu:
        pdos_pixel(tlrc_port(r, A(0)), (int16_t)A(1), (int16_t)A(2), A(3));
        break;
    case 0x00000382u:
        (void)pdos_tl_cycle_setup(tl, (int16_t)A(0), (int16_t)A(1), (int16_t)A(2), (int16_t)A(3), tlrc_here(r, c));
        break;
    case 0x000003FAu:
        pdos_tl_cycle_start(tl, (int16_t)A(0), tlrc_here(r, c));
        break;
    case 0x0000042Bu:
        pdos_tl_cycle_stop(tl, (int16_t)A(0), tlrc_here(r, c));
        break;
    case 0x01A8046Cu:
        pdos_tl_tune(tl, (int16_t)A(0), tlrc_here(r, c));
        break;
    case 0x20451E94u:                   /* strlen */
        c->ax = (uint16_t)strlen((const char *)tlrc_str(r, A(0), buf));
        break;
    default:
        return 0;
    }
    dosc_ret(c, kind, 0u);
    return 1;
#undef A
}
#endif
