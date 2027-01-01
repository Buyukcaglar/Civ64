/*
 * pdos_scnrc.h - what the glue files of the setup, the introduction text, the customisation, the file screens, the
 * newspaper and the leader screen share: a machine of each file's own (the drawing it calls runs recompiled routines on
 * the shared one of pdos_rc.h), the program's DGROUP as the installed CIV.EXE has it, and the calls of the two programs'
 * drawing and C libraries turned into civ64's.  civ64's own code.
 *
 * A run starts on a fresh DGROUP (sc_begin): nothing is kept between two runs but what the glue puts back.
 */
#ifndef CIV_PDOS_SCNRC_H
#define CIV_PDOS_SCNRC_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "host.h"
#include "../../present/dos/pdos_assets.h"
#include "../../present/dos/pdos_common.h"
#include "../../present/dos/pdos_draw.h"
#include "../../present/dos/pdos_exe.h"
#include "../../present/dos/pdos_glyph.h"
#include "../../present/dos/pdos_mach.h"
#include "../../present/dos/pdos_rand.h"
#include "../../present/dos/pdos_ui.h"
#include "pdos_rc.h"

#define SC_DOVL 0x2374u                 /* editions16.py: the segment of a DOS overlay, and of a PC-98 one */
#define SC_NOVL 0x1E00u
#define SC_BP 0xFE00u                   /* a frame for the runs that start inside a routine */
#define SC_SP 0xFD00u
#define SC_PORTS 0xF000u                /* the port records: the current one, then those of pages 1..3 */
#define SC_PORT(i) ((uint16_t)(SC_PORTS + 0x20u * (unsigned)(i)))
#define SC_STR 0xE800u                  /* room for the glue's strings (sc_text) */
#define SC_STR_END 0xF000u
#define SC_OTHER 99                     /* a file's hook: not one of its calls */

/* in place of a program whose edition is not there: it ends at once */
#define SC_NO_PROGRAM(name) \
    static int name(DosCpu *c)  \
    {                           \
        (void)c;                \
        return DOSC_LOST;       \
    }

typedef struct ScRc ScRc;
/* a file's own calls: 0 or DOSC_WAIT when v was one of them (returned from with dosc_ret), else SC_OTHER */
typedef int (*ScHook)(ScRc *r, DosCpu *c, int kind, uint32_t v);
struct ScRc {
    DosCpu c;
    PdosMach *m;
    PdosPort *cur;
    PdosRand *rng;                      /* of the border's tiles */
    ScHook more;
    void *user;
    uint16_t str;                       /* the next string's place */
    uint16_t buf;                       /* the program's text buffer and the room in it, its end included */
    uint16_t bufcap;
    uint8_t p98;                        /* the PC-98 program's calls */
};

static inline uint8_t *sc_mem(const ScRc *r, uint16_t off)
{
    return r->c.mem + dosc_lin(PDOS_RC_DS, off);
}
static inline int sc_get(const ScRc *r, uint16_t off)
{
    return (int)(int16_t)dosc_r16(&r->c, PDOS_RC_DS, off);
}
static inline void sc_set(ScRc *r, uint16_t off, int v)
{
    dosc_w16(&r->c, PDOS_RC_DS, off, (uint16_t)((unsigned)v & 0xFFFFu));
}
/* a word of the frame at SC_BP, by its distance from bp */
static inline int sc_loc(const ScRc *r, int d)
{
    return sc_get(r, (uint16_t)(SC_BP + (unsigned)d));
}
static inline void sc_setloc(ScRc *r, int d, int v)
{
    sc_set(r, (uint16_t)(SC_BP + (unsigned)d), v);
}

/* n bytes and a NUL put into the glue's strings: their offset (an empty string's when there is no room) */
static inline uint16_t sc_text(ScRc *r, const void *s, size_t n)
{
    uint16_t at = r->str;
    if (n + 1u > (size_t)(SC_STR_END - r->str)) {
        n = 0u;
        at = (uint16_t)(SC_STR_END - 1u);
    } else {
        r->str = (uint16_t)(r->str + n + 1u);
    }
    if (n > 0u) {
        memcpy(sc_mem(r, at), s, n);
    }
    *sc_mem(r, (uint16_t)(at + n)) = 0u;
    return at;
}

static inline PdosPort *sc_port(const ScRc *r, uint16_t off)
{
    return off == SC_PORT(0) || off < SC_PORTS ? r->cur : pdos_mach_port(r->m, (int)((off - SC_PORTS) / 0x20u));
}
/* the current port's words between the machine and the presentation */
static inline void sc_port_in(ScRc *r)
{
    sc_set(r, SC_PORT(0) + 0x0Cu, r->cur->colour);
    sc_set(r, SC_PORT(0) + 0x0Eu, r->cur->bg);
    sc_set(r, SC_PORT(0) + 0x10u, r->cur->font);
}
static inline void sc_port_out(ScRc *r)
{
    r->cur->colour = (uint16_t)sc_get(r, SC_PORT(0) + 0x0Cu);
    r->cur->bg = (uint16_t)sc_get(r, SC_PORT(0) + 0x0Eu);
    r->cur->font = (uint16_t)sc_get(r, SC_PORT(0) + 0x10u);
}

/* R:2045:1E22, strcat, and 1E62, strcpy (the same from an empty string): inside the text buffer at most its room */
static inline void sc_cat(ScRc *r, uint16_t to, const uint8_t *s, size_t n)
{
    size_t o = strlen((const char *)sc_mem(r, to));
    if (to == r->buf && o + n + 1u > r->bufcap) {
        n = o + 1u < r->bufcap ? r->bufcap - 1u - o : 0u;
    }
    memmove(sc_mem(r, (uint16_t)(to + o)), s, n);
    *sc_mem(r, (uint16_t)(to + o + n)) = 0u;
}

static inline void sc_itoa(ScRc *r, int v, uint16_t to)         /* R:2045:1F6A with base 10 */
{
    uint8_t d[8];
    unsigned u = (unsigned)(v < 0 ? -v : v);
    size_t k = sizeof d;
    d[--k] = 0u;
    do {
        d[--k] = (uint8_t)('0' + u % 10u);
        u /= 10u;
    } while (u != 0u);
    if (v < 0) {
        d[--k] = (uint8_t)'-';
    }
    memcpy(sc_mem(r, to), d + k, sizeof d - k);
}

/* the C library's strings, at the two programs' addresses: 1 when v was one of them */
static inline int sc_strings(ScRc *r, DosCpu *c, uint32_t v, uint16_t a0, uint16_t a1)
{
    const uint8_t *s;
    switch (v) {
    case 0x20451E62u:                                   /* strcpy */
    case 0x1AC324A4u:
        s = sc_mem(r, a1);
        if (a0 != a1) {
            size_t n = strlen((const char *)s);
            *sc_mem(r, a0) = 0u;
            sc_cat(r, a0, s, n);
        }
        c->ax = a0;
        return 1;
    case 0x20451E22u:                                   /* strcat */
    case 0x1AC32464u:
        s = sc_mem(r, a1);
        sc_cat(r, a0, s, strlen((const char *)s));
        c->ax = a0;
        return 1;
    case 0x20451E94u:                                   /* strlen */
    case 0x1AC32502u:
        c->ax = (uint16_t)strlen((const char *)sc_mem(r, a0));
        return 1;
    case 0x20451F6Au:                                   /* itoa */
        sc_itoa(r, (int16_t)a0, a1);
        c->ax = a1;
        return 1;
    case 0x2045298Au: {                                 /* strupr */
        uint8_t *p = sc_mem(r, a0);
        for (; *p != 0u; p++) {
            if (*p >= (uint8_t)'a' && *p <= (uint8_t)'z') {
                *p = (uint8_t)(*p - 0x20u);
            }
        }
        c->ax = a0;
        return 1;
    }
    default:
        return 0;
    }
}

/* DOS's pixel of a PC-98 place */
static inline int16_t sc_half(uint16_t v)
{
    return (int16_t)((int16_t)v / 2);
}
/* a text of the PC-98 program at its own pixel */
static inline void sc_text98(ScRc *r, const uint8_t *s, uint16_t px, uint16_t py, uint16_t colour)
{
    int16_t x, y;
    PdosPort q = pdos_p98_at(r->cur, (int16_t)px, (int16_t)py, &x, &y);
    (void)pdos_text_t(&q, s, x, y, colour);
    r->cur->colour = q.colour;
    r->cur->style = q.style;
}

static inline int sc_hook(DosCpu *c, int kind, uint32_t v)
{
    ScRc *r = (ScRc *)c->ctx;
    uint16_t a[8];
    unsigned i;
    int k;
    if (kind == DOSC_NEAR) {                            /* a far routine of the caller's segment: push cs, call near */
        kind = DOSC_FAR;
    }
    if (r->cur != NULL) {
        sc_port_out(r);
    }
    k = r->more != NULL ? r->more(r, c, kind, v) : SC_OTHER;
    if (k != SC_OTHER) {
        if (r->cur != NULL) {
            sc_port_in(r);
        }
        return k;
    }
    if (kind != DOSC_FAR) {
        return DOSC_WAIT;
    }
    if (v == 0x1AC301A0u) {                             /* the PC-98's: room on the stack for ax bytes */
        dosc_ret(c, kind, 0u);
        c->sp = (uint16_t)(c->sp - c->ax);
        return 0;
    }
    for (i = 0u; i < 8u; i++) {
        a[i] = dosc_arg(c, kind, i);
    }
    if (sc_strings(r, c, v, a[0], a[1])) {
        dosc_ret(c, kind, 0u);
        return 0;
    }
    if (!r->p98) {
        switch (v) {
        case 0x00000BFAu:                               /* fill(port, x, y, w, h, colour) */
            pdos_fill_rect(sc_port(r, a[0]), (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], a[5]);
            break;
        case 0x000007FBu:                               /* copy(from, x, y, w, h, to, x, y) */
            pdos_copy_rect(sc_port(r, a[0]), (int16_t)a[1], (int16_t)a[2], a[3], a[4], sc_port(r, a[5]), (int16_t)a[6],
                           (int16_t)a[7]);
            break;
        case 0x0182000Au:
            pdos_line(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], a[4]);
            break;
        case 0x0182002Au:
            (void)pdos_text(r->cur, sc_mem(r, a[0]), (int16_t)a[1], (int16_t)a[2], a[3]);
            break;
        case 0x0182005Cu:
            (void)pdos_text_t(r->cur, sc_mem(r, a[0]), (int16_t)a[1], (int16_t)a[2], a[3]);
            break;
        case 0x018200B3u:
            pdos_text_centred(r->cur, sc_mem(r, a[0]), (int16_t)a[1], (int16_t)a[2], a[3]);
            break;
        case 0x018200EFu:
            c->ax = (uint16_t)pdos_text_width(r->cur, sc_mem(r, a[0]));
            break;
        case 0x0000078Bu:
            c->ax = (uint16_t)pdos_char_width((int)a[0], (int)(a[1] & 0xFFu));
            break;
        case 0x0866260Eu:
            pdos_border(r->m, r->cur, r->rng);
            break;
        case 0x1F4D0088u:                               /* the text buffer(columns, x, y, colour) */
            c->ax = (uint16_t)pdos_wrap_draw(r->cur, sc_mem(r, r->buf), (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], a[3]);
            break;
        case 0x1DC4007Cu:
            c->ax = (uint16_t)pdos_clamp16((int16_t)a[0], (int16_t)a[1], (int16_t)a[2]);
            break;
        case 0x01A80250u:                               /* the pointer on, off */
        case 0x01A80268u:
        case 0x01A8046Cu:                               /* a tune */
            break;
        default:
            return DOSC_WAIT;
        }
    } else {
        switch (v) {
        case 0x032101AAu:                               /* fill(x, y, w, h, colour) */
            pdos_p98_fill(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint8_t)a[4]);
            break;
        case 0x00DC0255u:
            pdos_copy_rect(sc_port(r, a[0]), sc_half(a[1]), sc_half(a[2]), (uint16_t)(a[3] / 2u), (uint16_t)(a[4] / 2u),
                           sc_port(r, a[5]), sc_half(a[6]), sc_half(a[7]));
            break;
        case 0x03210008u:                               /* line, both ends in it */
            pdos_p98_line(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint8_t)a[4]);
            break;
        case 0x124309B8u:
            pdos_p98_frame(r->cur, (int16_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (uint8_t)a[4]);
            break;
        case 0x1487009Eu:
            c->ax = (uint16_t)(2 * pdos_wrap_draw(r->cur, sc_mem(r, r->buf), sc_half(a[0]), sc_half(a[1]), sc_half(a[2]),
                                                  a[3]));
            break;
        case 0x000003FCu:                               /* the pointer on, off */
        case 0x0000041Cu:
        case 0x00000470u:                               /* a tune */
            break;
        default:
            return DOSC_WAIT;
        }
    }
    if (r->cur != NULL) {
        sc_port_in(r);
    }
    dosc_ret(c, kind, 0u);
    return 0;
}

/* the calls are DOS's from now on, or the PC-98's (its screens take DOS's texts, made by DOS's code): the words that
 * hold the current port and those of pages 1 and 2 */
static inline void sc_edition(ScRc *r, int p98)
{
    static const uint16_t at[2][3] = {{0x00AAu, 0x19D4u, 0x19E8u}, {0x1BE6u, 0x1ACCu, 0u}};
    int i;
    r->p98 = (uint8_t)(p98 != 0);
    for (i = 0; i < 3; i++) {
        if (at[p98 != 0][i] != 0u) {
            sc_set(r, at[p98 != 0][i], SC_PORT(i));
        }
    }
}

/* the machine before a run, its memory made for it and given back by sc_end: cur is the port the program's current one
 * stands for.  0 when there is no memory (nothing to give back then) */
static inline int sc_begin(ScRc *r, PdosMach *m, PdosPort *cur, int p98, ScHook more, void *user)
{
    const PdosImage *img = p98 ? NULL : pdos_assets_image();
    uint8_t *mem = (uint8_t *)host_alloc(DOSC_MEM);
    int i;
    if (mem == NULL) {
        return 0;
    }
    memset(r, 0, sizeof *r);
    r->c.mem = mem;
    r->c.hook = sc_hook;
    r->c.ctx = r;
    r->c.ds = r->c.es = r->c.ss = PDOS_RC_DS;
    r->c.bp = SC_BP;
    r->c.sp = SC_SP;
    r->m = m;
    r->cur = cur;
    r->more = more;
    r->user = user;
    r->str = SC_STR;
    memset(sc_mem(r, 0u), 0, 0x10000u);
    if (img != NULL && img->root.image != NULL && img->root.size >= PDOS_DGROUP_SEG * 16u + PDOS_DGROUP_EXTENT) {
        memcpy(sc_mem(r, 0u), img->root.image + PDOS_DGROUP_SEG * 16u, PDOS_DGROUP_EXTENT);
    }
    for (i = 0; i < 4; i++) {
        sc_set(r, SC_PORT(i), i);
    }
    sc_edition(r, p98);
    if (cur != NULL) {
        sc_port_in(r);
    }
    return 1;
}

static inline void sc_end(ScRc *r)
{
    host_free(r->c.mem);
    r->c.mem = NULL;
}

/* a run of prog from seg:off on the frame at SC_BP: the DOSC_ result */
static inline int sc_go(ScRc *r, int (*prog)(DosCpu *), uint16_t seg, uint16_t off)
{
    int k;
    r->c.bp = SC_BP;
    r->c.sp = SC_SP;
    r->c.cs = seg;
    r->c.ip = off;
    k = prog(&r->c);
    if (r->cur != NULL && k != DOSC_LOST) {
        sc_port_out(r);
    }
    return k;
}

/* a whole routine with n word arguments, far: the DOSC_ result; ax is in r->c */
static inline int sc_call(ScRc *r, int (*prog)(DosCpu *), uint16_t seg, uint16_t off, int n, const int *a)
{
    int k;
    r->c.bp = SC_BP;
    r->c.sp = SC_SP;
    while (n > 0) {
        dosc_push(&r->c, (uint16_t)a[--n]);
    }
    dosc_enter(&r->c, seg, off, 1);
    k = prog(&r->c);
    if (r->cur != NULL && k != DOSC_LOST) {
        sc_port_out(r);
    }
    return k;
}

/* inside a hook: another program's routine without arguments, below the stack of the run under way */
static inline int sc_nested(DosCpu *c, int (*prog)(DosCpu *), uint16_t seg, uint16_t off)
{
    DosCpu n = *c;
    n.sp = (uint16_t)(c->sp - 0x40u);
    dosc_enter(&n, seg, off, 1);
    return prog(&n);
}
#endif
