/*
 * pbs_movie.glue.c - the replica of the Windows Birth movie (pbs_movie.h), civ64's part: a machine of its own for the
 * movie player of the builder's civ.exe (AdvanceMovie 10B0:0461 with its fades, palette and text routines, which
 * recomp/editions16.py puts at the mark below), the Windows services it calls, and the positions at which it can stop.
 * Portable C.
 *
 * The player runs one frame per call.  It stops before an item (a probe at the head of its loop over the items) and
 * inside one behind its palette animation (the hook of GDI's AnimatePalette), so a position is the machine at rest.
 * What an item will do at a frame (pbs_movie_next_op, pbs_movie_inert_rest) is asked of a second machine, which runs
 * that one item at that frame with outputs that go nowhere.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "host.h"
#include "pbs_assets.h"
#include "pbs_movie.h"

static char g_init_msg[200];

int pbs_pos_cmp(PbsPos a, PbsPos b)
{
    if (a.frame != b.frame) {
        return a.frame < b.frame ? -1 : 1;
    }
    if (a.item != b.item) {
        return a.item < b.item ? -1 : 1;
    }
    return a.phase < b.phase ? -1 : a.phase > b.phase ? 1 : 0;
}

PbsPos pbs_pos_frame(int32_t f)
{
    PbsPos p;
    p.frame = f;
    p.item = 0;
    p.phase = 0u;
    return p;
}

#ifndef CIV_NO_EDITION
#define DOSC_OWN_MEMORY 1
#include "../../recomp/dosc.h"

#define PC_RESERVED 0x01u
/* What a selector is here: the stack with the movie's structures; civ.exe's data segments (the specification's TILES);
 * the global blocks, whose handle n has the selector S_BLOCK + n */
enum { S_WORK = 1, S_DATA = 4, S_DGROUP = 5, S_CLUTS = 6, S_STATICS = 7, S_TILES = 8, S_BLOCK = 0x100 };
enum { AT_MOVIE = 0x0100, AT_WINDOW = 0x0200, AT_ITEMS = 0x0400, STACK_TOP = 0xFFF0 };
/* the fields that the movie is given (Movie, MovieItem, GrPort, WindowPort) */
enum { MV_WINDOW = 0x00, MV_RECT = 0x04, MV_DISPLAY = 0x0C, MV_ITEMS = 0x10, MV_COUNT = 0x14, MV_FRAME = 0x16,
       MV_START = 0x1A, MV_END = 0x1E, MV_PALETTE = 0x22, MV_PORTS = 0x24 };
enum { IT_RECT = 2, IT_START = 10, IT_END = 14, IT_P1 = 18, IT_P2 = 20, IT_STATE = 26, ITEM_BYTES = 30 };
enum { GP_BOUNDS = 4, GP_DC = 0x18, GP_BYTES = 0x3E, WP_DC = 2, WP_FONTHEIGHT = 0x12 };
enum { DC_WINDOW = 1, DC_PORT = 0x10 };                      /* a port's DC also says which of the two it is */
enum { H_PALETTE = 1, H_GODLOG, H_COLORS, H_FREE = H_COLORS + 2, BLOCKS = 2 * PBS_ITEMS_MAX + 16 };
enum { HGDI = 1, LOG_HEAD = 4 };                             /* any GDI object; a LOGPALETTE's head */
enum { TOUCH_OP = 1, TOUCH_DRAW = 2 };

typedef struct Block {
    uint8_t *p;
    uint32_t size;
} Block;

typedef struct Mach {
    DosCpu c;
    PbsMovie *m;                          /* NULL: the machine that only tries */
    int running, bad;
    unsigned touched;
    uint16_t clut;                        /* the colour table that LoadClut copies from */
    uint16_t tm_seg, tm_off;              /* where the text metrics go */
    uint16_t hfont;                       /* the font selected, the text colour */
    uint32_t rgb;
    Block block[BLOCKS];
    uint8_t tile[S_TILES][0x10000];
} Mach;

struct PbsMovie {
    Mach *x, *trial;
    PbsItem items[PBS_ITEMS_MAX];
    int nitems;
    int32_t cw, ch;                       /* the client surface */
    uint8_t *client;
    const PbsPic *pic[2];                 /* the picture read into a port (GR_PicRead), NULL: erased */
    uint8_t obj[256 * 4];                 /* the god palette object's entries */
    uint8_t map[256];
    uint16_t god_n;
    int realized;
    uint8_t sys[768];
    uint32_t clut_len[PBS_CLUTS];
    PbsTextOps tx;
    PbsPos pos, to;
    int failed;
    char msg[200];
    int16_t text_shown;
    int last_fade_item, last_fade_level;
    uint32_t ops, client_version, palette_version;
};

/*@RECOMP*/
static const uint16_t g_clut_at[PBS_CLUTS] = {(uint16_t)CLUT0_AT, (uint16_t)CLUT1_AT, (uint16_t)CLUT2_AT};

static int fail(PbsMovie *m, const char *what, int32_t a, int32_t b)
{
    if (!m->failed) {
        m->failed = 1;
        (void)snprintf(m->msg, sizeof m->msg, "%s (%ld, %ld) at frame %ld item %d", what, (long)a, (long)b,
                       (long)m->pos.frame, m->pos.item);
    }
    return -1;
}

static int active(const PbsItem *it, int32_t f)
{
    return it->start <= f && it->end >= f;
}

/* ---- the machine's memory ---------------------------------------------------------------------------- */
static uint8_t *at(Mach *x, uint16_t seg, uint16_t off)
{
    if (seg == S_WORK || seg == S_DATA || seg == S_DGROUP || seg == S_STATICS) {
        return x->tile[seg] + off;
    }
    if (seg >= S_BLOCK && seg < S_BLOCK + BLOCKS && off < x->block[seg - S_BLOCK].size) {
        return x->block[seg - S_BLOCK].p + off;
    }
    if (seg == S_CLUTS) {                 /* inside the table that LoadClut has chosen */
        int i;
        for (i = 0; i < PBS_CLUTS; i++) {
            if (x->m != NULL && g_clut_at[i] == x->clut && off >= x->clut && off - x->clut < (int32_t)x->m->clut_len[i]) {
                return x->tile[i == 0 ? 0 : i + 1] + (off - x->clut);
            }
        }
    }
    x->bad = 1;
    return NULL;
}

static inline uint32_t dosc_r8(const DosCpu *c, uint16_t seg, uint16_t off)
{
    const uint8_t *p;
    if (seg == 0x11E8u && (uint16_t)(off - 0x0D1Du) < sizeof g_font_cases) {
        p = g_font_cases + (off - 0x0D1Du);
    } else if (seg == 0x10B0u && (uint16_t)(off - 0x14D8u) < sizeof g_item_cases) {
        p = g_item_cases + (off - 0x14D8u);
    } else {
        p = at((Mach *)c->ctx, seg, off);
    }
    return p != NULL ? *p : 0u;
}

static inline void dosc_w8(DosCpu *c, uint16_t seg, uint16_t off, uint8_t v)
{
    uint8_t *p = at((Mach *)c->ctx, seg, off);
    if (p != NULL) {
        *p = v;
    }
}

static inline uint32_t dosc_r16(const DosCpu *c, uint16_t seg, uint16_t off)
{
    return dosc_r8(c, seg, off) | (dosc_r8(c, seg, (uint16_t)(off + 1u)) << 8);
}

static inline void dosc_w16(DosCpu *c, uint16_t seg, uint16_t off, uint16_t v)
{
    dosc_w8(c, seg, off, (uint8_t)v);
    dosc_w8(c, seg, (uint16_t)(off + 1u), (uint8_t)(v >> 8));
}

static void put16(Mach *x, uint16_t seg, int off, int32_t v)
{
    dosc_w16(&x->c, seg, (uint16_t)off, (uint16_t)(uint32_t)v);
}

static void put32(Mach *x, uint16_t seg, int off, uint32_t v)
{
    dosc_w32(&x->c, seg, (uint16_t)off, v);
}

static uint16_t local16(Mach *x, int disp)
{
    return (uint16_t)dosc_r16(&x->c, x->c.ss, (uint16_t)(x->c.bp + disp));
}

/* a zero-filled global block: its handle, 0 when there is none left */
static uint16_t block_new(Mach *x, uint32_t size)
{
    uint16_t h;
    for (h = H_FREE; h < BLOCKS; h++) {
        if (x->block[h].p == NULL) {
            x->block[h].p = (uint8_t *)host_alloc(size != 0u ? size : 1u);
            x->block[h].size = size;
            return h;
        }
    }
    x->bad = 1;
    return 0u;
}

static void block_free(Mach *x, uint16_t h)
{
    if (h < BLOCKS && x->block[h].p != NULL) {
        host_free(x->block[h].p);
        x->block[h].p = NULL;
        x->block[h].size = 0u;
    }
}

/* ---- the Windows services ---------------------------------------------------------------------------- */
/* w16_AnimatePalette(the god palette, start, count, entries) (gdi_pal.c) */
static void animate(PbsMovie *m, const DosCpu *c, uint32_t start, uint32_t count, uint16_t seg, uint16_t off)
{
    uint32_t k;
    int moved = 0;
    for (k = 0u; k < count && start + k < m->god_n; k++, off = (uint16_t)(off + 4u)) {
        uint8_t *o = m->obj + 4u * (start + k);
        int j;
        if (!(o[3] & PC_RESERVED)) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            o[j] = (uint8_t)dosc_r8(c, seg, (uint16_t)(off + j));
            if (m->realized) {
                m->sys[3u * m->map[start + k] + (uint32_t)j] = o[j];
                moved = 1;
            }
        }
    }
    m->ops++;
    if (moved) {
        m->palette_version++;
    }
}

/* BitBlt SRCCOPY from a port to the window: indices, source pixels outside the bitmap skipped */
static int blit(PbsMovie *m, const PbsPic *pic, int16_t sl, int16_t st, int16_t dl, int16_t dt, int16_t w, int16_t h)
{
    int32_t x, y;
    if (w <= 0 || h <= 0) {
        return 0;
    }
    if (pic == NULL) {
        return fail(m, "a blit from a port without a picture", sl, st);
    }
    for (y = 0; y < h; y++) {
        int32_t sy = (int32_t)st + y;
        int32_t dy = (int32_t)dt + y;
        if (sy < 0 || sy >= (int32_t)pic->h || dy < 0 || dy >= m->ch) {
            continue;
        }
        for (x = 0; x < w; x++) {
            int32_t sx = (int32_t)sl + x;
            int32_t dx = (int32_t)dl + x;
            if (sx < 0 || sx >= (int32_t)pic->w || dx < 0 || dx >= m->cw) {
                continue;
            }
            m->client[dy * m->cw + dx] = pic->px[sy * (int32_t)pic->w + sx];
        }
    }
    m->client_version++;
    return 0;
}

static int text_of(Mach *x, uint16_t seg, uint16_t off, int n, uint8_t s[256])
{
    int i;
    if (n < 0 || n > 255) {
        return fail(x->m, "a text of more than 255 bytes", n, 0);
    }
    for (i = 0; i < n; i++) {
        s[i] = (uint8_t)dosc_r8(&x->c, seg, (uint16_t)(off + i));
    }
    return 0;
}

static int text_out(Mach *x, int16_t px, int16_t py, uint16_t seg, uint16_t off, int n)
{
    PbsMovie *m = x->m;
    uint8_t s[256];
    int fg;
    if (text_of(x, seg, off, n, s) != 0) {
        return -1;
    }
    fg = m->tx.color(m->tx.ctx, x->rgb);
    if (fg < 0 || fg > 255) {
        return fail(m, "the text colour cannot be mapped", (int32_t)x->rgb, fg);
    }
    if (m->tx.draw(m->tx.ctx, m->client, m->cw, m->ch, x->hfont, px, py, s, n, (uint8_t)fg) != 0) {
        return fail(m, "the text cannot be drawn", px, py);
    }
    m->client_version++;
    return 0;
}

/* what item i does at frame f when it is run alone: TOUCH_OP a palette animation, TOUCH_DRAW a drawing */
static unsigned tries(const PbsMovie *m, int i, int32_t f);

static int probe(Mach *x, uint32_t where)
{
    PbsMovie *m = x->m;
    DosCpu *c = &x->c;
    switch (where) {
    case 0x10B0146Au: {                   /* the head of the loop over the items */
        PbsPos was;
        if (m == NULL) {
            return 0;
        }
        was = m->pos;
        m->pos.frame = dosc_s32(dosc_r32(c, c->ss, (uint16_t)(c->bp + L_FRAME)));
        m->pos.item = (int16_t)local16(x, L_INDEX);
        m->pos.phase = 0u;
        if (m->to.phase == 1u && was.phase == 0u && was.frame == m->to.frame && was.item == m->to.item &&
            m->pos.item == m->to.item + 1 && active(&m->items[was.item], was.frame)) {
            return fail(m, "the item's op did not run", m->items[was.item].type, 0);
        }
        /* before an item whose op is the aim, too: pbs_movie_run_to looks whether it has one */
        return pbs_pos_cmp(m->pos, m->to) >= 0 || (m->pos.frame == m->to.frame && m->pos.item == m->to.item) ? DOSC_WAIT : 0;
    }
    case 0x10B00833u:                     /* LoadClut has chosen its table */
        x->clut = local16(x, L_CLUT);
        return 0;
    case 0x10B01297u:                     /* a text's last frame: the picture goes over it */
        if (m != NULL && m->text_shown == m->items[m->pos.item].p2) {
            m->text_shown = 0;
        }
        return 0;
    case 0x10A80228u:                     /* ApplyPaletteFadeLevel(fade, level) */
        if (m != NULL) {
            m->last_fade_item = m->pos.item;
            m->last_fade_level = (int16_t)dosc_arg(c, DOSC_FAR, 2);
        }
        return 0;
    case 0x10980246u: {                   /* GetColorIndexRGB of a colour of the god palette, or of none */
        int color = (int)dosc_r8(c, c->ss, (uint16_t)(c->bp + 6u));
        return m != NULL && color == COLOR_NONE
                   ? fail(m, "GetColorIndexRGB of colour 10 (uninitialised, findings V1)", color, 0) : 0;
    }
    default:
        return 0;
    }
}

static int pic_read(Mach *x, int16_t id, uint8_t base, uint16_t seg, uint16_t off)
{
    PbsMovie *m = x->m;
    int k = ((int)dosc_r16(&x->c, seg, (uint16_t)(off + GP_DC)) - DC_PORT) & 1;
    const PbsPic *pic = pbs_pic(id);
    if (pic == NULL || pic->base != base) {
        return fail(m, "LoadPicture of a picture the store does not hold", id, base);
    }
    m->pic[k] = pic;
    put16(x, seg, off + GP_BOUNDS, 0);
    put16(x, seg, off + GP_BOUNDS + 2, 0);
    put16(x, seg, off + GP_BOUNDS + 4, pic->w);
    put16(x, seg, off + GP_BOUNDS + 6, pic->h);
    pbs_pic_color_table(pic, 1, x->block[H_COLORS + k].p);
    return 0;
}

/* what the player calls outside itself; the bytes of arguments that a Windows function takes off the stack */
static int serve(Mach *x, int kind, uint32_t v, unsigned *pop)
{
    DosCpu *c = &x->c;
    PbsMovie *m = x->m;
#define ARG(i) dosc_arg(c, kind, i)
#define SARG(i) ((int16_t)dosc_arg(c, kind, i))
    switch (v) {
    case 0x110002E1u: {                   /* TickCount: the clock that lets one frame run */
        uint32_t t = dosc_r32(c, S_WORK, AT_MOVIE + MV_START) + dosc_r32(c, S_WORK, AT_MOVIE + MV_FRAME) + 1u;
        c->ax = (uint16_t)t;
        c->dx = (uint16_t)(t >> 16);
        return 0;
    }
    case 0x110005B8u: {                   /* NewPtr(size) */
        uint16_t h = block_new(x, ((uint32_t)ARG(1) << 16) | ARG(0));
        c->ax = 0u;
        c->dx = (uint16_t)(h != 0u ? S_BLOCK + h : 0);
        return 0;
    }
    case 0x1100060Bu:                     /* DisposPtr(p) */
        block_free(x, (uint16_t)(ARG(1) - S_BLOCK));
        return 0;
    case 0x1100030Fu: {                   /* HandToHand(&h): h becomes a copy */
        uint16_t h = (uint16_t)dosc_r16(c, ARG(1), ARG(0));
        uint16_t to = h < BLOCKS ? block_new(x, x->block[h].size) : 0u;
        if (to != 0u) {
            memcpy(x->block[to].p, x->block[h].p, x->block[h].size);
        }
        dosc_w16(c, ARG(1), ARG(0), to);
        c->ax = 0u;
        return 0;
    }
    case 0x1100078Au: {                   /* GetIndString(text, list, index) */
        const uint8_t *s = NULL;
        uint32_t n = 0u, k;
        if (m == NULL) {
            return 0;
        }
        if (pbs_text(SARG(3), &s, &n) != 0) {
            return fail(m, "the captions are not loaded", SARG(3), 0);
        }
        dosc_w8(c, ARG(1), ARG(0), (uint8_t)n);
        for (k = 0u; k < n; k++) {
            dosc_w8(c, ARG(1), (uint16_t)(ARG(0) + 1u + k), s[k]);
        }
        m->text_shown = SARG(3);
        return 0;
    }
    case 0x110009C6u:                     /* GetPort(&port): always the window */
        dosc_w32(c, ARG(1), ARG(0), ((uint32_t)S_WORK << 16) | AT_WINDOW);
        return 0;
    case 0x10D00262u: {                   /* GetPortColorTable(port) */
        int k = ((int)dosc_r16(c, ARG(1), (uint16_t)(ARG(0) + GP_DC)) - DC_PORT) & 1;
        c->ax = (uint16_t)(H_COLORS + k);
        return m != NULL && m->pic[k] == NULL ? fail(m, "SwapAndShow of a port without a picture", k, 0) : 0;
    }
    case 0x10B8079Du:                     /* GR_PicRead(id, base, port) */
        return m != NULL ? pic_read(x, SARG(0), (uint8_t)ARG(1), ARG(3), ARG(2)) : 0;
    case 0xF0010011u:                     /* GlobalFree, GlobalLock, GlobalUnlock */
        block_free(x, ARG(0));
        c->ax = 0u;
        *pop = 2u;
        return 0;
    case 0xF0010012u:
        c->dx = (uint16_t)(S_BLOCK + ARG(0));
        c->ax = 0u;
        *pop = 2u;
        return 0;
    case 0xF0010013u:
        c->ax = 0u;
        *pop = 2u;
        return 0;
    case 0xF0020048u:                     /* SetRect(rect, l, t, r, b) */
        put16(x, ARG(5), ARG(4), ARG(3));
        put16(x, ARG(5), ARG(4) + 2, ARG(2));
        put16(x, ARG(5), ARG(4) + 4, ARG(1));
        put16(x, ARG(5), ARG(4) + 6, ARG(0));
        *pop = 12u;
        return 0;
    case 0xF002004Du: {                   /* OffsetRect(rect, dx, dy) */
        int k;
        for (k = 0; k < 4; k++) {
            uint16_t o = (uint16_t)(ARG(2) + 2 * k);
            dosc_w16(c, ARG(3), o, (uint16_t)(dosc_r16(c, ARG(3), o) + ARG(1 - (k & 1))));
        }
        *pop = 8u;
        return 0;
    }
    case 0xF002007Fu:                     /* ValidateRect */
        *pop = 6u;
        return 0;
    case 0xF0030022u:                     /* BitBlt(to, x, y, w, h, from, x, y, operation) */
        *pop = 20u;
        x->touched |= TOUCH_DRAW;
        return m != NULL ? blit(m, m->pic[(ARG(4) - DC_PORT) & 1], SARG(3), SARG(2), SARG(8), SARG(7), SARG(6), SARG(5)) : 0;
    case 0xF003002Du:                     /* SelectObject(dc, object) */
        *pop = 4u;
        if (c->cs == 0x1098u && c->ip == 0x0F16u) {           /* DrawTextInRect's font */
            int16_t i = (int16_t)dosc_r16(c, S_DATA, (uint16_t)G_FONTINDEX);
            x->hfont = ARG(0);
            if (m != NULL && (i < 0 || i >= PBS_FONTS)) {
                return fail(m, "the current font index", i, 0);
            }
        }
        c->ax = HGDI;
        return 0;
    case 0xF003005Du:                     /* GetTextMetrics(dc, metrics): filled in when the text is measured */
        x->tm_seg = ARG(1);
        x->tm_off = ARG(0);
        *pop = 6u;
        return 0;
    case 0xF003005Bu: {                   /* GetTextExtent(dc, text, n) */
        int16_t w = 0, h = 0;
        uint8_t s[256];
        *pop = 8u;
        x->touched |= TOUCH_DRAW;
        c->ax = 0u;
        if (m == NULL) {
            return 0;
        }
        if (text_of(x, ARG(2), ARG(1), SARG(0), s) != 0) {
            return -1;
        }
        if (m->tx.measure(m->tx.ctx, x->hfont, s, SARG(0), &w, &h) != 0) {
            return fail(m, "the text cannot be measured", x->hfont, SARG(0));
        }
        dosc_w16(c, x->tm_seg, x->tm_off, (uint16_t)h);      /* tmHeight, the structure's first word */
        c->ax = (uint16_t)w;
        c->dx = (uint16_t)h;
        return 0;
    }
    case 0xF0030009u:                     /* SetTextColor(dc, colour) */
        x->rgb = ((uint32_t)ARG(1) << 16) | ARG(0);
        *pop = 6u;
        return 0;
    case 0xF0030021u:                     /* TextOut(dc, x, y, text, n) */
        *pop = 12u;
        return m != NULL ? text_out(x, SARG(4), SARG(3), ARG(2), ARG(1), SARG(0)) : 0;
    case 0xF003003Du:                     /* CreatePen */
        c->ax = HGDI;
        *pop = 8u;
        return 0;
    case 0xF0030045u:                     /* DeleteObject */
        *pop = 2u;
        return 0;
    case 0xF0030002u:                     /* SetBkMode, SetTextAlign */
    case 0xF003015Au:
        *pop = 4u;
        return 0;
    case 0xF003016Fu:                     /* AnimatePalette(palette, start, n, entries) */
        *pop = 10u;
        x->touched |= TOUCH_OP;
        if (m == NULL) {
            return 0;
        }
        if (x->bad) {
            return fail(m, "a palette access outside its blocks", ARG(3), ARG(2));
        }
        animate(m, c, ARG(3), ARG(2), ARG(1), ARG(0));
        m->pos.phase = 1u;
        return 0;
    default:                              /* the ports, which have no state here; the trace hooks; the text size */
        c->ax = 0u;
        return 0;
    }
#undef ARG
#undef SARG
}

static int hook(DosCpu *c, int kind, uint32_t v)
{
    Mach *x = (Mach *)c->ctx;
    PbsMovie *m = x->m;
    unsigned pop = 0u;
    if (kind == DOSC_INT) {
        if (m != NULL) {
            (void)fail(m, "a division in the movie", m->pos.item, 0);
        }
        x->bad = 1;
        return DOSC_WAIT;
    }
    if (kind == DOSC_PROBE) {
        if (probe(x, v) != 0) {
            return DOSC_WAIT;
        }
    } else {
        kind = DOSC_FAR;                  /* push cs; call near */
        if (serve(x, kind, v, &pop) != 0) {
            return DOSC_WAIT;
        }
        dosc_ret(c, kind, pop);
    }
    if (m == NULL) {
        return 0;
    }
    if (x->bad) {
        (void)fail(m, "an access outside the movie's blocks", m->pos.item, 0);
        return DOSC_WAIT;
    }
    return v == 0xF003016Fu && pbs_pos_cmp(m->pos, m->to) >= 0 ? DOSC_WAIT : 0;
}

/* AdvanceMovie(movie) goes on, or begins with the movie's next frame */
static int go(Mach *x)
{
    int r;
    if (!x->running) {
        x->c.sp = STACK_TOP;
        dosc_push(&x->c, S_WORK);
        dosc_push(&x->c, AT_MOVIE);
        dosc_enter(&x->c, 0x10B0u, 0x0461u, 1);
        x->running = 1;
    }
    r = rc_movie(&x->c);
    if (r == DOSC_DONE) {
        x->running = 0;
    }
    return r;
}

static void put_item(Mach *x, int i, const PbsItem *it)
{
    int a = AT_ITEMS + i * ITEM_BYTES;
    put16(x, S_WORK, a, it->type);
    put16(x, S_WORK, a + IT_RECT, it->l);
    put16(x, S_WORK, a + IT_RECT + 2, it->t);
    put16(x, S_WORK, a + IT_RECT + 4, it->r);
    put16(x, S_WORK, a + IT_RECT + 6, it->b);
    put32(x, S_WORK, a + IT_START, (uint32_t)it->start);
    put32(x, S_WORK, a + IT_END, (uint32_t)it->end);
    put16(x, S_WORK, a + IT_P1, it->p1);
    put16(x, S_WORK, a + IT_P2, it->p2);
    put16(x, S_WORK, a + IT_P2 + 2, it->p3);
    put16(x, S_WORK, a + IT_P2 + 4, it->p4);
    put32(x, S_WORK, a + IT_STATE, 0u);
}

static Mach *mach_new(PbsMovie *m, const PbsMovieStart *s)
{
    Mach *x = (Mach *)host_alloc(sizeof *x);
    int i;
    x->m = m;
    x->c.hook = hook;
    x->c.ctx = x;
    x->c.ss = S_WORK;
    x->c.ds = S_DATA;
    for (i = H_PALETTE; i < H_FREE; i++) {
        x->block[i].size = i == H_PALETTE ? s->movie_pal_size : i == H_GODLOG ? LOG_HEAD + 4u * PBS_GOD_ENTRIES : 1024u;
        x->block[i].p = (uint8_t *)host_alloc(x->block[i].size);
    }
    put32(x, S_WORK, AT_MOVIE + MV_WINDOW, ((uint32_t)S_WORK << 16) | AT_WINDOW);
    put32(x, S_WORK, AT_MOVIE + MV_ITEMS, ((uint32_t)S_WORK << 16) | AT_ITEMS);
    put32(x, S_WORK, AT_MOVIE + MV_END, 0x7FFFFFFFu);
    put16(x, S_WORK, AT_MOVIE + MV_PALETTE, H_PALETTE);
    for (i = 0; i < 2; i++) {
        put16(x, S_WORK, AT_MOVIE + MV_PORTS + i * GP_BYTES + GP_DC, DC_PORT + i);
    }
    for (i = 0; i < 4; i++) {
        int32_t v = i == 0 ? s->frame_l : i == 1 ? s->frame_t : i == 2 ? s->frame_r : s->frame_b;
        put16(x, S_WORK, AT_MOVIE + MV_RECT + 2 * i, v);
        put16(x, S_WORK, AT_MOVIE + MV_PORTS + GP_BOUNDS + 2 * i, v);
        put16(x, S_WORK, AT_MOVIE + MV_PORTS + GP_BYTES + GP_BOUNDS + 2 * i, v);
    }
    put16(x, S_WORK, AT_WINDOW + WP_DC, DC_WINDOW);
    put32(x, S_DGROUP, G_GRAF, ((uint32_t)S_WORK << 16) | AT_WINDOW);
    put16(x, S_DGROUP, G_LOGPAL, H_GODLOG);
    put16(x, S_DGROUP, G_GODPAL, HGDI);
    return x;
}

static void mach_free(Mach *x)
{
    uint16_t h;
    if (x != NULL) {
        for (h = 0u; h < BLOCKS; h++) {
            block_free(x, h);
        }
        host_free(x);
    }
}

static void trial_frame(Mach *x, int32_t f)
{
    put32(x, S_WORK, AT_MOVIE + MV_FRAME, (uint32_t)f);
    x->touched = 0u;
    (void)go(x);
    x->running = 0;
}

static unsigned tries(const PbsMovie *m, int i, int32_t f)
{
    Mach *x = m->trial;
    const PbsItem *it = &m->items[i];
    uint16_t h;
    if (!active(it, f) || (it->type != 3 && it->type != 4 && it->type != 7 && it->type != 9)) {
        return 0u;
    }
    put_item(x, 0, it);
    put16(x, S_WORK, AT_MOVIE + MV_COUNT, 1);
    if (it->start != f && it->type != 7 && it->type != 9) {
        trial_frame(x, it->start);        /* the fade begins; its steps before f do not change what it does at f */
    }
    trial_frame(x, f);
    for (h = H_FREE; h < BLOCKS; h++) {
        block_free(x, h);
    }
    return x->touched;
}

/* ---- positions ------------------------------------------------------------------------------------------ */
int pbs_movie_next_op(const PbsMovie *m, PbsPos from, PbsPos *out)
{
    int i;
    for (i = from.phase != 0u ? from.item + 1 : from.item; i < m->nitems; i++) {
        if ((tries(m, i, from.frame) & TOUCH_OP) != 0u) {
            out->frame = from.frame;
            out->item = (int16_t)i;
            out->phase = 1u;
            return 0;
        }
    }
    return -1;
}

int pbs_movie_find(const PbsMovie *m, PbsPos from, int type, int id, PbsPos *out)
{
    int i;
    for (i = from.phase != 0u ? from.item + 1 : from.item; i < m->nitems; i++) {
        const PbsItem *it = &m->items[i];
        int hit;
        if (!active(it, from.frame) || it->type != type) {
            continue;
        }
        switch (type) {
        case 6:
            hit = it->p1 == id;
            break;
        case 7:
            hit = it->start == from.frame || (it->p3 & TEXT_EACH) != 0;
            break;
        case 3:
        case 4:
            hit = id < 0 ? it->start == from.frame : i == id;
            break;
        default:
            hit = 1;
            break;
        }
        if (hit) {
            out->frame = from.frame;
            out->item = (int16_t)i;
            out->phase = 0u;
            return 0;
        }
    }
    return -1;
}

int pbs_movie_inert_rest(const PbsMovie *m, PbsPos from)
{
    int i;
    for (i = from.phase != 0u ? from.item + 1 : from.item; i < m->nitems; i++) {
        if (tries(m, i, from.frame) != 0u) {
            return 0;
        }
    }
    /* the rest of a text or a SwapAndShow draws */
    return !(from.phase != 0u && from.item < m->nitems && (m->items[from.item].type == 7 || m->items[from.item].type == 9));
}

int pbs_movie_run_to(PbsMovie *m, PbsPos to)
{
    if (m->failed) {
        return -1;
    }
    if (pbs_pos_cmp(to, m->pos) < 0) {
        return 1;
    }
    m->to = to;
    while (pbs_pos_cmp(m->pos, to) < 0) {
        int r;
        if (to.phase == 1u && m->pos.frame == to.frame && m->pos.item == to.item && to.item < m->nitems &&
            active(&m->items[to.item], to.frame) && (tries(m, to.item, to.frame) & TOUCH_OP) == 0u) {
            return fail(m, "a position after an op the item does not do", m->items[to.item].type, 0);
        }
        r = go(m->x);
        if (m->failed) {
            return -1;
        }
        if (r != DOSC_DONE && r != DOSC_WAIT) {
            return fail(m, "an item the replica does not hold", (int32_t)(m->x->c.lost >> 16), (int32_t)(m->x->c.lost & 0xFFFFu));
        }
    }
    return 0;
}

/* ---- the start ---------------------------------------------------------------------------------------- */
static int validate(PbsMovie *m)
{
    int i;
    for (i = 0; i < m->nitems; i++) {
        const PbsItem *it = &m->items[i];
        switch (it->type) {
        case 2:
            if (it->p1 != CLUT0_ID && it->p1 != CLUT1_ID && it->p1 != CLUT2_ID) {
                return fail(m, "the script: LoadClut of an unknown table", i, it->p1);
            }
            break;
        case 3:
        case 4:
            if (it->p1 <= 0 || (int16_t)(uint16_t)(uint32_t)(((int64_t)it->end - it->start) / it->p1) <= 0 ||
                it->p2 < 0 || it->p3 < 0) {
                return fail(m, "the script: a fade the replica does not hold", i, it->p1);
            }
            break;
        case 5:
            if (it->p1 != 3 && it->p1 != 8) {
                return fail(m, "the script: SetFont of a font id other than 3 or 8", i, it->p1);
            }
            break;
        case 6:
            if (pbs_pic(it->p1) == NULL || pbs_pic(it->p1)->base != (uint8_t)it->p3) {
                return fail(m, "the script: a picture the store does not hold", i, it->p1);
            }
            break;
        case 7:
            if ((it->p3 & (TEXT_FRONT | TEXT_BACK)) != 0 || it->p2 == TEXT_VERSION || it->p1 != PBS_STR_LIST) {
                return fail(m, "the script: a text the replica does not hold", i, it->p3);
            }
            break;
        case 9:
            if (it->p1 < 0 || it->p1 > PBS_GOD_ENTRIES) {
                return fail(m, "the script: SwapAndShow's entries", i, it->p1);
            }
            break;
        default:
            return fail(m, "the script: an item type the replica does not hold", i, it->type);
        }
    }
    return 0;
}

int pbs_movie_init(PbsMovie **out, const PbsMovieStart *s)
{
    PbsMovie *m;
    Mach *x;
    int i;
    int32_t cw = (int32_t)s->frame_r - s->frame_l;
    int32_t ch = (int32_t)s->frame_b - s->frame_t;
    *out = NULL;
    (void)snprintf(g_init_msg, sizeof g_init_msg, "the start's inputs are refused");
    if (s->nitems <= 0 || s->nitems > PBS_ITEMS_MAX || s->items == NULL || cw <= 0 || ch <= 0 ||
        (uint32_t)cw * (uint32_t)ch > PBS_CLIENT_MAX || s->frame_l != 0 || s->frame_t != 0 ||
        s->movie_pal == NULL || s->movie_pal_size < 4u * PBS_GOD_ENTRIES || s->movie_pal_size > 0x10000u ||
        s->god == NULL || s->god_obj == NULL || s->sys == NULL || s->client == NULL ||
        s->static_colors == NULL || s->god_n > 256u || (s->god_realized && s->god_map == NULL) ||
        s->text.measure == NULL || s->text.color == NULL || s->text.draw == NULL ||
        pbs_assets_status() != PBS_OK) {
        return -1;
    }
    m = (PbsMovie *)host_alloc(sizeof *m);
    memcpy(m->items, s->items, (size_t)s->nitems * sizeof(PbsItem));
    m->nitems = s->nitems;
    m->cw = cw;
    m->ch = ch;
    m->client = (uint8_t *)host_alloc((size_t)cw * (size_t)ch);
    memcpy(m->client, s->client, (size_t)cw * (size_t)ch);
    memcpy(m->obj, s->god_obj, 4u * s->god_n);
    if (s->god_realized) {
        memcpy(m->map, s->god_map, s->god_n);
    }
    m->god_n = s->god_n;
    m->realized = s->god_realized != 0;
    memcpy(m->sys, s->sys, sizeof m->sys);
    m->tx = s->text;
    m->pos = pbs_pos_frame(s->frame);
    m->last_fade_item = -1;
    m->last_fade_level = -1;
    m->x = x = mach_new(m, s);
    m->trial = mach_new(NULL, s);
    memcpy(x->block[H_PALETTE].p, s->movie_pal, s->movie_pal_size);
    memcpy(x->block[H_GODLOG].p + LOG_HEAD, s->god, 4u * PBS_GOD_ENTRIES);
    for (i = 0; i < 80; i++) {
        dosc_w8(&x->c, S_STATICS, (uint16_t)(G_STATICS + i), s->static_colors[i]);
    }
    for (i = 0; i < PBS_CLUTS; i++) {
        uint32_t n = s->clut_len[i] > PBS_CLUT_BYTES ? PBS_CLUT_BYTES : s->clut_len[i];
        if (s->clut[i] != NULL) {
            memcpy(x->tile[i == 0 ? 0 : i + 1], s->clut[i], n);      /* three tiles that the program does not use */
            m->clut_len[i] = n;
        }
    }
    for (i = 0; i < PBS_FONTS; i++) {
        put16(x, S_DGROUP, G_CIVFONTS + 2 * i, s->fonts[i]);
    }
    put16(x, S_DATA, G_FONTINDEX, s->font_index);
    put16(x, S_WORK, AT_WINDOW + WP_FONTHEIGHT, s->window_font_height);
    put16(x, S_WORK, AT_MOVIE + MV_DISPLAY, s->display_x);
    put16(x, S_WORK, AT_MOVIE + MV_DISPLAY + 2, s->display_y);
    put32(x, S_WORK, AT_MOVIE + MV_FRAME, (uint32_t)s->frame);
    put16(x, S_WORK, AT_MOVIE + MV_COUNT, m->nitems);
    for (i = 0; i < m->nitems; i++) {
        put_item(x, i, &m->items[i]);
    }
    if (validate(m) != 0) {
        (void)snprintf(g_init_msg, sizeof g_init_msg, "%s", m->msg);
        pbs_movie_free(m);
        return -1;
    }
    g_init_msg[0] = '\0';
    *out = m;
    return 0;
}

void pbs_movie_free(PbsMovie *m)
{
    if (m == NULL) {
        return;
    }
    mach_free(m->x);
    mach_free(m->trial);
    host_free(m->client);
    host_free(m);
}

const uint8_t *pbs_movie_god(const PbsMovie *m)
{
    return m->x->block[H_GODLOG].p + LOG_HEAD;
}

int16_t pbs_movie_front_pic(const PbsMovie *m)
{
    const PbsPic *pic = m->pic[(dosc_r16(&m->x->c, S_WORK, AT_MOVIE + MV_PORTS + GP_DC) - DC_PORT) & 1u];
    return (int16_t)(pic != NULL ? pic->id : 0);
}
#else
/* without the Windows program there is no movie: pbs_movie_init refuses, the rest is never called with one */
struct PbsMovie {
    PbsItem items[1];
    int nitems;
    int32_t cw, ch;
    uint8_t *client;
    uint8_t sys[768];
    PbsPos pos;
    int failed;
    char msg[2];
    int16_t text_shown;
    int last_fade_item, last_fade_level;
    uint32_t ops, client_version, palette_version;
};

int pbs_movie_next_op(const PbsMovie *m, PbsPos from, PbsPos *out)
{
    (void)m;
    (void)from;
    (void)out;
    return -1;
}

int pbs_movie_find(const PbsMovie *m, PbsPos from, int type, int id, PbsPos *out)
{
    (void)m;
    (void)from;
    (void)type;
    (void)id;
    (void)out;
    return -1;
}

int pbs_movie_inert_rest(const PbsMovie *m, PbsPos from)
{
    (void)m;
    (void)from;
    return 1;
}

int pbs_movie_run_to(PbsMovie *m, PbsPos to)
{
    (void)m;
    (void)to;
    return -1;
}

int pbs_movie_init(PbsMovie **out, const PbsMovieStart *s)
{
    (void)s;
    *out = NULL;
    (void)snprintf(g_init_msg, sizeof g_init_msg, "this build has no Windows movie");
    return -1;
}

void pbs_movie_free(PbsMovie *m)
{
    (void)m;
}

const uint8_t *pbs_movie_god(const PbsMovie *m)
{
    return m->sys;
}

int16_t pbs_movie_front_pic(const PbsMovie *m)
{
    (void)m;
    return 0;
}
#endif

const char *pbs_movie_init_message(void)
{
    return g_init_msg;
}

/* ---- accessors ------------------------------------------------------------------------------------------ */
PbsPos pbs_movie_pos(const PbsMovie *m)
{
    return m->pos;
}

const char *pbs_movie_message(const PbsMovie *m)
{
    return m->msg;
}

int pbs_movie_failed(const PbsMovie *m)
{
    return m->failed;
}

int pbs_movie_item_count(const PbsMovie *m)
{
    return m->nitems;
}

const PbsItem *pbs_movie_item(const PbsMovie *m, int i)
{
    return i >= 0 && i < m->nitems ? &m->items[i] : NULL;
}

const uint8_t *pbs_movie_client(const PbsMovie *m, int32_t *w, int32_t *h)
{
    *w = m->cw;
    *h = m->ch;
    return m->client;
}

const uint8_t *pbs_movie_sys(const PbsMovie *m)
{
    return m->sys;
}

int16_t pbs_movie_text_shown(const PbsMovie *m)
{
    return m->text_shown;
}

void pbs_movie_last_fade(const PbsMovie *m, int *item, int *level)
{
    *item = m->last_fade_item;
    *level = m->last_fade_level;
}

uint32_t pbs_movie_ops(const PbsMovie *m)
{
    return m->ops;
}

uint32_t pbs_movie_client_version(const PbsMovie *m)
{
    return m->client_version;
}

uint32_t pbs_movie_palette_version(const PbsMovie *m)
{
    return m->palette_version;
}
