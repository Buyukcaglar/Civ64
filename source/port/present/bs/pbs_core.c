/*
 * pbs_core.c - the replica started from the core's state (pbs_core.h; extension BS3, moved unchanged from
 * BS2's shadow mirror pbs_check.c).  Portable C.
 *
 * P0: called inside the observer's listener; every read is a w16q_* query, every result goes to this
 * file's or the replica's own memory; nothing calls a w16 API, writes the emulation or draws a random
 * number.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "bs/pbs_core.h"

#if CIV_OBSERVER

/* the core's globals and fields (core/gen/civ_layout.h, read-only) */
#define VA_NO_PALETTE_DEVICE 0x142017A6u   /* g_noPaletteDevice */
#define VA_IS16 0x142017A8u                /* g_is16ColorDisplay */
#define VA_MONO 0x12D828FCu                /* g_monochromeMode */
#define VA_GOD_LOG 0x14209964u             /* g_hGodLogPalette (a GodLogPalette: entries at +4) */
#define VA_GOD_PAL 0x14209966u             /* g_hGodPalette */
#define VA_STATICS 0x12D00066u             /* g_staticSystemColors (20 PALETTEENTRYs) */
#define VA_CLUT129 0x12B0005Au             /* g_clut129Colors */
#define VA_CLUT130 0x12B00082u             /* g_clut130Colors */
#define VA_CLUT133 0x12B0006Eu             /* g_clut133Colors */
#define VA_FONTS 0x14205484u               /* g_civFonts (30 HFONTs) */
#define VA_FONT_INDEX 0x12D80024u          /* g_currentFontIndex */
#define OF_MOVIE_WINDOW 0x00u              /* Movie.window (far WindowPort) */
#define OF_MOVIE_FRAMERECT 0x04u
#define OF_MOVIE_DISPLAY 0x0Cu             /* displayOffsetX, Y */
#define OF_MOVIE_ITEMS 0x10u               /* Movie.items (far) */
#define OF_MOVIE_ITEMCOUNT 0x14u
#define OF_MOVIE_HPALETTE 0x22u
#define OF_WPORT_HWND 0x00u                /* WindowPort.hwnd */
#define OF_WPORT_FONTHEIGHT 0x12u
#define SZ_ITEM 0x1Eu                      /* MovieItem */

static vptr_t fp(vptr_t p, uint32_t off)
{
    return (p & 0xFFFF0000u) | ((p + off) & 0xFFFFu);
}

/* ---- the text operations (D4; ctx: the PbsCore) ---------------------------------------------------- */
static int tx_measure(void *ctx, uint16_t hfont, const uint8_t *text, int len, int16_t *w, int16_t *h)
{
    static uint8_t one;
    W16Surf s;
    W16qOp op;
    W16qFont f;
    (void)ctx;
    if (!w16q_font(hfont, &f)) {
        return -1;
    }
    s.px = &one;
    s.w = 1;
    s.h = 1;
    s.stride = 1;
    s.mono = 0;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_TEXTOUT;
    op.hfont = hfont;
    op.text = text;
    op.len = len;
    if (w16q_draw_on(&s, &op) < 0) {
        return -1;
    }
    *w = (int16_t)(uint16_t)(uint32_t)op.result;  /* GetTextExtent's low word */
    *h = f.height;                                  /* tmHeight */
    return 0;
}

static int tx_color(void *ctx, uint32_t colorref)
{
    W16qOp op;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_COLOR;
    op.colorref = colorref;
    op.hpal = ((const PbsCore *)ctx)->god_hpal;     /* the window DC's palette */
    if (w16q_draw_on(NULL, &op) != 1) {
        return -1;
    }
    return (int)op.result;
}

static int tx_draw(void *ctx, uint8_t *surf, int32_t w, int32_t h, uint16_t hfont, int32_t x, int32_t y,
                   const uint8_t *text, int len, uint8_t fg)
{
    W16Surf s;
    W16qOp op;
    (void)ctx;
    s.px = surf;
    s.w = w;
    s.h = h;
    s.stride = w;
    s.mono = 0;
    memset(&op, 0, sizeof op);
    op.op = W16Q_OP_TEXTOUT;
    op.hfont = hfont;
    op.x0 = x;
    op.y0 = y;
    op.text = text;
    op.len = len;
    op.fg = fg;
    return w16q_draw_on(&s, &op) < 0 ? -1 : 0;
}

/* ---- the start --------------------------------------------------------------------------------------- */
int pbs_core_start(PbsCore *c, vptr_t movie, int32_t frame, const char **why)
{
    static uint8_t raw[PBS_ITEMS_MAX * SZ_ITEM];
    static PbsItem items[PBS_ITEMS_MAX];
    static uint8_t god[PBS_GOD_ENTRIES * 4];
    static uint8_t mpal[0x10000];
    static uint8_t statics[80];
    static uint8_t clut[PBS_CLUTS][PBS_CLUT_BYTES];
    static const uint32_t clut_va[PBS_CLUTS] = {VA_CLUT129, VA_CLUT130, VA_CLUT133};
    static W16qRgn rgn;
    PbsMovieStart st;
    W16qPal gp;
    vptr_t win, blk = 0u;
    uint32_t size = 0u;
    int32_t cx = 0, cy = 0, sw, sh, x, y, cw, ch;
    const uint8_t *scr;
    uint8_t *client;
    int i, n;
    memset(c, 0, sizeof *c);
    memset(&st, 0, sizeof st);
    if (w16q_rd16(VA_NO_PALETTE_DEVICE, NULL) != 0u || w16q_rd16(VA_IS16, NULL) != 0u ||
        w16q_rd16(VA_MONO, NULL) != 0u) {
        *why = "not the 256-colour path (BRIEF-bs.md 3.5)";
        return -1;
    }
    n = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_ITEMCOUNT), NULL);
    c->items_va = (vptr_t)w16q_rd32(fp(movie, OF_MOVIE_ITEMS), NULL);
    if (n <= 0 || n > PBS_ITEMS_MAX ||
        w16q_read(c->items_va, raw, (uint32_t)n * SZ_ITEM) != (uint32_t)n * SZ_ITEM) {
        *why = "the script cannot be read";
        return -1;
    }
    for (i = 0; i < n; i++) {
        const uint8_t *r = raw + i * SZ_ITEM;
        items[i].type = (int16_t)(r[0] | r[1] << 8);
        items[i].l = (int16_t)(r[2] | r[3] << 8);
        items[i].t = (int16_t)(r[4] | r[5] << 8);
        items[i].r = (int16_t)(r[6] | r[7] << 8);
        items[i].b = (int16_t)(r[8] | r[9] << 8);
        items[i].start = (int32_t)((uint32_t)r[10] | (uint32_t)r[11] << 8 | (uint32_t)r[12] << 16 | (uint32_t)r[13] << 24);
        items[i].end = (int32_t)((uint32_t)r[14] | (uint32_t)r[15] << 8 | (uint32_t)r[16] << 16 | (uint32_t)r[17] << 24);
        items[i].p1 = (int16_t)(r[18] | r[19] << 8);
        items[i].p2 = (int16_t)(r[20] | r[21] << 8);
        items[i].p3 = (int16_t)(r[22] | r[23] << 8);
        items[i].p4 = (int16_t)(r[24] | r[25] << 8);
    }
    c->nitems = n;
    st.items = items;
    st.nitems = n;
    st.frame_l = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_FRAMERECT), NULL);
    st.frame_t = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_FRAMERECT + 2u), NULL);
    st.frame_r = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_FRAMERECT + 4u), NULL);
    st.frame_b = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_FRAMERECT + 6u), NULL);
    st.frame = frame;
    st.display_x = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_DISPLAY), NULL);
    st.display_y = (int16_t)w16q_rd16(fp(movie, OF_MOVIE_DISPLAY + 2u), NULL);
    if (!w16q_block(w16q_rd16(fp(movie, OF_MOVIE_HPALETTE), NULL), &blk, &size) || size > sizeof mpal ||
        w16q_read(blk, mpal, size) != size) {
        *why = "the movie palette cannot be read";
        return -1;
    }
    st.movie_pal = mpal;
    st.movie_pal_size = size;
    if (!w16q_block(w16q_rd16(VA_GOD_LOG, NULL), &blk, &size) || size < 4u + sizeof god ||
        w16q_read(fp(blk, 4u), god, sizeof god) != sizeof god) {
        *why = "the god log palette cannot be read";
        return -1;
    }
    st.god = god;
    c->god_hpal = w16q_rd16(VA_GOD_PAL, NULL);
    if (!w16q_palette(c->god_hpal, &gp)) {
        *why = "no god palette";
        return -1;
    }
    st.god_obj = gp.entries;
    st.god_map = gp.map;
    st.god_n = gp.n;
    st.god_realized = gp.realized;
    c->god_n = gp.n <= 256u ? gp.n : 256u;
    c->god_realized = gp.realized;
    if (gp.map != NULL) {
        memcpy(c->god_map, gp.map, c->god_n);
    }
    st.sys = w16q_system_rgb();
    (void)w16q_read(VA_STATICS, statics, sizeof statics);
    st.static_colors = statics;
    for (i = 0; i < PBS_CLUTS; i++) {
        st.clut_len[i] = w16q_read(clut_va[i], clut[i], PBS_CLUT_BYTES);
        st.clut[i] = clut[i];
    }
    for (i = 0; i < PBS_FONTS; i++) {
        st.fonts[i] = w16q_rd16(VA_FONTS + 2u * (uint32_t)i, NULL);
    }
    st.font_index = (int16_t)w16q_rd16(VA_FONT_INDEX, NULL);
    win = (vptr_t)w16q_rd32(fp(movie, OF_MOVIE_WINDOW), NULL);
    c->hwnd = w16q_rd16(fp(win, OF_WPORT_HWND), NULL);
    st.window_font_height = (int16_t)w16q_rd16(fp(win, OF_WPORT_FONTHEIGHT), NULL);
    cw = (int32_t)st.frame_r - st.frame_l;
    ch = (int32_t)st.frame_b - st.frame_t;
    if (cw <= 0 || ch <= 0 || (uint32_t)cw * (uint32_t)ch > PBS_CLIENT_MAX ||
        w16q_wnd_client_vis(c->hwnd, &cx, &cy, &rgn) != 0) {
        *why = "the movie window";
        return -1;
    }
    client = (uint8_t *)calloc((size_t)cw * (size_t)ch, 1u);
    scr = w16q_screen(&sw, &sh);
    if (client == NULL) {
        *why = "no memory";
        return -1;
    }
    for (y = 0; y < ch; y++) {
        for (x = 0; x < cw; x++) {
            if (cx + x >= 0 && cx + x < sw && cy + y >= 0 && cy + y < sh) {
                client[y * cw + x] = scr[(cy + y) * sw + cx + x];
            }
        }
    }
    st.client = client;
    st.text.ctx = c;
    st.text.measure = tx_measure;
    st.text.color = tx_color;
    st.text.draw = tx_draw;
    i = pbs_movie_init(&c->mv, &st);
    free(client);
    if (i != 0) {
        c->mv = NULL;
        *why = pbs_movie_init_message();
        return -1;
    }
    c->movie = movie;
    c->cw = cw;
    c->ch = ch;
    *why = "";
    return 0;
}

void pbs_core_free(PbsCore *c)
{
    if (c->mv != NULL) {
        pbs_movie_free(c->mv);
    }
    memset(c, 0, sizeof *c);
}

int pbs_core_client_vis(const PbsCore *c, int32_t *cx, int32_t *cy, W16qRgn *rgn)
{
    return w16q_wnd_client_vis(c->hwnd, cx, cy, rgn) != 0 ? -1 : 0;
}

#else
typedef int PbsCoreNone;                   /* CIV_OBSERVER 0: nothing (not an empty translation unit) */
#endif /* CIV_OBSERVER */
