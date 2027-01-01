/*
 * pbs_check.c - the harness's checks of the Birth synchronisation (pbs_check.h; extension BS,
 * docs/verify/BRIEF-bs.md 5.2 tests 1 and 2).  Portable C.
 *
 * P0: inside the observer's listener only; every read is a w16q_* query, every comparison works on
 * this file's own memory; nothing calls a w16 API, writes the emulation or draws a random number.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bs/pbs_assets.h"
#include "bs/pbs_check.h"
#include "bs/pbs_core.h"
#include "bs/pbs_movie.h"
#include "frame.h"
#include "observe.h"
#include "present.h"
#include "w16_obs.h"

#if CIV_OBSERVER

/* the core's globals and fields (core/gen/civ_layout.h, read-only) */
#define VA_NO_PALETTE_DEVICE 0x142017A6u   /* g_noPaletteDevice */
#define OF_PORT_WIDTH 0x0Cu                /* GrPort.width */
#define OF_PORT_HEIGHT 0x0Eu               /* GrPort.height */
#define OF_PORT_ROWBYTES 0x10u             /* GrPort.rowBytes */
#define OF_PORT_RAWBITS 0x12u              /* GrPort.hRawBits */
#define OF_PORT_COLORTABLE 0x14u           /* GrPort.hColorTable */
#define OF_PORT_BITMAP 0x1Au               /* GrPort.graf (16h) .hBitmap (4) */
#define OF_MOVIE_ITEMS 0x10u               /* Movie.items (far) */
#define OF_MOVIE_ITEMCOUNT 0x14u
#define OF_MOVIE_FRAME 0x16u               /* long */
#define SZ_ITEM 0x1Eu                      /* MovieItem */
#define OF_ITEM_TYPE 0x00u
#define OF_ITEM_START 0x0Au                /* long */
#define OF_ITEM_END 0x0Eu                  /* long */
#define OF_ITEM_P1 0x12u
#define OF_ITEM_P2 0x14u
#define OF_ITEM_P3 0x16u
#define RA_TEXT 0x10B01280u                /* AdvanceMovie's DrawTextInRect call (10B0:127B) returns */
#define PORTS_MAX 8                        /* ports read with a Birth picture (the movie's back port) */
#define LINES_MAX 400u                     /* mismatch lines written (all are counted) */
/* the mirror (BS2); the replica's start from the core's state is pbs_core.c (BS3) */
#define RA_BIRTH_SEEK PBS_RA_BIRTH_SEEK
#define OF_ITEM_STATE 0x1Au                /* MovieItem.state (far) */
#define RA_LOAD_PIC 0x10B00F45u            /* AdvanceMovie's GR_PicRead call (10B0:0F40) returns */
#define FADE_LEVELS 41

typedef struct Check {
    int on, what;
    void (*line)(void *ctx, const char *text);
    void *ctx;
    uint8_t *buf;                          /* a raw-bits block's copy (the largest picture + 5) */
    uint32_t cap;
    /* the asset checks */
    uint32_t npic, nbmp, ntext, nother, mism, lines;
    struct { vptr_t port; int16_t id; } ports[PORTS_MAX];
    vptr_t movie;                          /* the last AdvanceMovie's movie */
    int32_t text_frame;                    /* the frame of the last text, its item index there */
    int text_next;
    /* the mirror */
    PbsCore core;                          /* the replica from the Birth's start (pbs_core.h, BS3) */
    PbsMovie *mv;                          /* core.mv */
    vptr_t bmovie, items_va;
    int nitems;
    uint16_t hwnd, god_hpal;
    int in_adv;                            /* inside the Birth movie's AdvanceMovie */
    int32_t cur;                           /* the frame whose items run (after its callback), -1 */
    int fade_started;                      /* a fade started in `cur`: the clock re-anchoring follows */
    int forced;                            /* a god palette animation: its forced present comes next */
    int bad;                               /* the core's position unknown until the next frame start */
    int ended;
    PbsPos cp;                             /* the core's position as the probes show it */
    uint8_t *comp;                         /* the composed screen (indices) for the RGB check */
    int32_t comp_w, comp_h;
    uint32_t presents, compared, equal, unattributed, backward, rgb_compared, mlines;
    uint32_t mism_client, mism_palette, mism_rgb;
    uint8_t pic_seen[PBS_PICS];
    uint8_t text_seen[PBS_TEXTS + 1];
    uint8_t level_seen[PBS_ITEMS_MAX][FADE_LEVELS];
} Check;

static Check g_c;
static uint32_t g_last_mism;               /* the mismatches of the last checks ended */

static vptr_t fp(vptr_t p, uint32_t off)
{
    return (p & 0xFFFF0000u) | ((p + off) & 0xFFFFu);
}

static void emit(const char *text)
{
    if (g_c.line != NULL) {
        g_c.line(g_c.ctx, text);
    }
}

static void mismatch(const char *text)
{
    g_c.mism++;
    if (g_c.lines < LINES_MAX) {
        g_c.lines++;
        emit(text);
    }
}

static long first_diff(const uint8_t *a, const uint8_t *b, uint32_t n)
{
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (a[i] != b[i]) {
            return (long)i;
        }
    }
    return -1;
}

/* ---- the asset checks -------------------------------------------------------------------------- */
static void port_remember(vptr_t port, int16_t id)
{
    int i, free_i = -1;
    for (i = 0; i < PORTS_MAX; i++) {
        if (g_c.ports[i].port == port) {
            g_c.ports[i].id = id;
            return;
        }
        if (g_c.ports[i].port == 0u && free_i < 0) {
            free_i = i;
        }
    }
    if (free_i >= 0) {
        g_c.ports[free_i].port = port;
        g_c.ports[free_i].id = id;
    }
}

static int16_t port_pic(vptr_t port)
{
    int i;
    for (i = 0; i < PORTS_MAX; i++) {
        if (g_c.ports[i].port == port) {
            return g_c.ports[i].id;
        }
    }
    return 0;
}

/* GR_PicRead exit: the raw bits and the colour table */
static void check_pic(const ObsProbe *p)
{
    char t[256];
    int16_t id = w16q_arg16(p, 0);
    uint8_t base = (uint8_t)w16q_arg16(p, 1);
    vptr_t port = w16q_argptr(p, 2);
    const PbsPic *pic = pbs_pic(id);
    vptr_t blk = 0u;
    uint32_t size = 0u;
    int16_t w, h;
    int n;
    if (pic == NULL) {
        port_remember(port, 0);
        return;                                /* not a Birth picture */
    }
    g_c.npic++;
    w = (int16_t)w16q_rd16(fp(port, OF_PORT_WIDTH), NULL);
    h = (int16_t)w16q_rd16(fp(port, OF_PORT_HEIGHT), NULL);
    n = snprintf(t, sizeof t, "bs pic %d ra %04X:%04X base %u %dx%d", id, (unsigned)(p->ra >> 16),
                 (unsigned)(p->ra & 0xFFFFu), base, w, h);
    port_remember(port, id);
    if (base != pic->base) {
        (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH base (the store's %u)", pic->base);
        mismatch(t);
        return;
    }
    if (w != (int16_t)pic->w || h != (int16_t)pic->h ||
        (int16_t)w16q_rd16(fp(port, OF_PORT_ROWBYTES), NULL) != (int16_t)pic->w) {
        (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH size (the store's %ux%u)", pic->w, pic->h);
        mismatch(t);
        return;
    }
    if (!w16q_block(w16q_rd16(fp(port, OF_PORT_RAWBITS), NULL), &blk, &size) || size < pic->px_size ||
        pic->px_size > g_c.cap || w16q_read(blk, g_c.buf, pic->px_size) != pic->px_size) {
        (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH raw-bits block (size %u)", (unsigned)size);
        mismatch(t);
        return;
    }
    {
        long d = first_diff(g_c.buf, pic->px, pic->px_size);
        if (d >= 0) {
            (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH pixels first %ld core %u ours %u", d,
                           g_c.buf[d], pic->px[d]);
            mismatch(t);
            return;
        }
    }
    {
        uint8_t tab[1024];
        long d;
        int pal = w16q_rd16(VA_NO_PALETTE_DEVICE, NULL) == 0u;
        if (!w16q_block(w16q_rd16(fp(port, OF_PORT_COLORTABLE), NULL), &blk, &size) || size < 1024u ||
            w16q_read(blk, g_c.buf, 1024u) != 1024u) {
            (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH colour-table block (size %u)",
                           (unsigned)size);
            mismatch(t);
            return;
        }
        pbs_pic_color_table(pic, pal, tab);
        d = first_diff(g_c.buf, tab, 1024u);
        if (d >= 0) {
            (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH colour table entry %ld byte %ld core %u ours %u",
                           d / 4, d % 4, g_c.buf[d], tab[d]);
            mismatch(t);
            return;
        }
    }
    (void)snprintf(t + n, sizeof t - (size_t)n, " ok");
    emit(t);
}

/* GR_PortDataToBitmap exit: the port bitmap */
static void check_bitmap(const ObsProbe *p)
{
    char t[200];
    vptr_t port = w16q_argptr(p, 0);
    int16_t id = port_pic(port);
    const PbsPic *pic = id != 0 ? pbs_pic(id) : NULL;
    W16qBitmap bm;
    if (pic == NULL) {
        return;
    }
    g_c.nbmp++;
    port_remember(port, 0);                    /* one bitmap per read */
    if (!w16q_bitmap(w16q_rd16(fp(port, OF_PORT_BITMAP), NULL), &bm) || bm.bits == NULL) {
        (void)snprintf(t, sizeof t, "bs bitmap %d MISMATCH no bitmap", id);
        mismatch(t);
        return;
    }
    if (bm.w != (int16_t)pic->w || bm.h != (int16_t)pic->h || bm.bpp != 8u) {
        (void)snprintf(t, sizeof t, "bs bitmap %d MISMATCH size %dx%dx%u", id, bm.w, bm.h, bm.bpp);
        mismatch(t);
        return;
    }
    {
        long d = first_diff(bm.bits, pic->px, (uint32_t)pic->w * pic->h);
        if (d >= 0) {
            (void)snprintf(t, sizeof t, "bs bitmap %d MISMATCH pixels first %ld core %u ours %u", id, d,
                           bm.bits[d], pic->px[d]);
            mismatch(t);
            return;
        }
    }
    (void)snprintf(t, sizeof t, "bs bitmap %d %dx%d ok", id, bm.w, bm.h);
    emit(t);
}

/* DrawTextInRect entry from AdvanceMovie: the text of the frame's next text item */
static void check_text(const ObsProbe *p)
{
    char t[300];
    char core[300];
    uint8_t ours[256];
    uint32_t nours = 0u, ncore, i;
    int32_t frame;
    int16_t count, list = 0, index = 0;
    vptr_t item;
    int k, seen = 0, found = 0, n;
    if (g_c.movie == 0u) {
        mismatch("bs text MISMATCH no movie");
        return;
    }
    frame = (int32_t)w16q_rd32(fp(g_c.movie, OF_MOVIE_FRAME), NULL) - 1;   /* AdvanceMovie's curFrame */
    if (frame != g_c.text_frame) {
        g_c.text_frame = frame;
        g_c.text_next = 0;
    }
    item = (vptr_t)w16q_rd32(fp(g_c.movie, OF_MOVIE_ITEMS), NULL);
    count = (int16_t)w16q_rd16(fp(g_c.movie, OF_MOVIE_ITEMCOUNT), NULL);
    for (k = 0; k < count; k++, item = fp(item, SZ_ITEM)) {
        int32_t start = (int32_t)w16q_rd32(fp(item, OF_ITEM_START), NULL);
        int32_t end = (int32_t)w16q_rd32(fp(item, OF_ITEM_END), NULL);
        if (w16q_rd16(fp(item, OF_ITEM_TYPE), NULL) != 7u || start > frame || end < frame ||
            (start != frame && (w16q_rd16(fp(item, OF_ITEM_P3), NULL) & 0x400u) == 0u)) {
            continue;                          /* AdvanceMovie's item range and its type-7 draw test */
        }
        if (seen++ == g_c.text_next) {
            list = (int16_t)w16q_rd16(fp(item, OF_ITEM_P1), NULL);
            index = (int16_t)w16q_rd16(fp(item, OF_ITEM_P2), NULL);
            found = 1;
            break;
        }
    }
    g_c.text_next++;
    if (found && list != PBS_STR_LIST) {
        g_c.nother++;                          /* another movie's text (the title's credits) */
        return;
    }
    g_c.ntext++;
    ncore = w16q_strn(w16q_argptr(p, 0), core, sizeof core);
    n = snprintf(t, sizeof t, "bs text frame %ld list %d index %d len %u", (long)frame, list, index,
                 (unsigned)ncore);
    if (!found) {
        (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH no item");
        mismatch(t);
        return;
    }
    {
        const uint8_t *s;
        if (pbs_text(index, &s, &nours) != 0) {
            nours = 0u;
        }
        for (i = 0u; i < nours && s[i] != 0u; i++) {
            ours[i] = s[i];
        }
        nours = i;                             /* PtoCstr: the C string ends at the first NUL */
    }
    if (ncore != nours || memcmp(core, ours, nours) != 0) {
        long d = first_diff((const uint8_t *)core, ours, ncore < nours ? ncore : nours);
        if (d < 0) {
            d = (long)(ncore < nours ? ncore : nours);
        }
        (void)snprintf(t + n, sizeof t - (size_t)n, " MISMATCH ours len %u first %ld", (unsigned)nours, d);
        mismatch(t);
        return;
    }
    (void)snprintf(t + n, sizeof t - (size_t)n, " ok");
    emit(t);
}

/* ---- the shadow mirror (BS2) ------------------------------------------------------------------------
 * The replica (pbs_movie.h) starts from the core's state at the Birth's start (SeekSequence from
 * 11E0:01A5) and is stepped to the core's position at each core present it can attribute:
 *   outside the Birth's AdvanceMovie and at its entry (TickCount): every frame before Movie.frame run;
 *   in BirthMovieCallback's poll of frame c (the callback runs before the frame's items): frames < c;
 *   at the forced present of a god palette animation inside frame c: the items of c up to and including
 *     the next op after the position the probes last showed (CreatePaletteFade's ppFade, the fade of
 *     ApplyPaletteFadeLevel, GR_PicRead's picture, DrawTextInRect's text);
 *   at AdvanceMovie's clock re-anchoring after a fade start in c (TickCount after the frame's items):
 *     compared at the probes' position only when the rest of c changes nothing on the screen.
 * Anything else (a palette animation the replica does not expect, a position behind the replica) is
 * counted as unattributed and not compared. */

static void mline(const char *text)
{
    if (g_c.mlines < LINES_MAX) {
        g_c.mlines++;
        emit(text);
    }
}

/* the replica from the core's state now (SeekSequence's entry: Movie.frame becomes `frame`; pbs_core.c) */
static void mirror_init(vptr_t movie, int32_t frame)
{
    static W16qRgn rgn;
    char t[300];
    const char *why = "";
    int32_t cx = 0, cy = 0;
    if (g_c.mv != NULL) {
        return;
    }
    if (pbs_core_start(&g_c.core, movie, frame, &why) != 0) {
        (void)snprintf(t, sizeof t, "bs mirror off: %s", why);
        mline(t);
        g_c.ended = 1;
        return;
    }
    (void)pbs_core_client_vis(&g_c.core, &cx, &cy, &rgn);
    g_c.mv = g_c.core.mv;
    g_c.items_va = g_c.core.items_va;
    g_c.nitems = g_c.core.nitems;
    g_c.hwnd = g_c.core.hwnd;
    g_c.god_hpal = g_c.core.god_hpal;
    g_c.bmovie = movie;
    g_c.cp = pbs_pos_frame(frame);
    g_c.cur = -1;
    (void)snprintf(t, sizeof t, "bs mirror start virtual_us %llu frame %ld items %d client %ldx%ld at %ld,%ld hwnd %04X",
                   (unsigned long long)w16q_now_us(), (long)frame, g_c.nitems, (long)g_c.core.cw,
                   (long)g_c.core.ch, (long)cx, (long)cy, g_c.hwnd);
    emit(t);
}

static void mirror_lost(const char *why)
{
    char t[200];
    if (!g_c.bad) {
        (void)snprintf(t, sizeof t, "bs mirror position lost virtual_us %llu frame %ld: %s",
                       (unsigned long long)w16q_now_us(), (long)g_c.cur, why);
        mline(t);
    }
    g_c.bad = 1;
}

/* the fade item whose core state (MovieItem.state) is `fade`, -1 when none */
static int fade_item(vptr_t fade)
{
    int i;
    for (i = 0; i < g_c.nitems; i++) {
        const PbsItem *it = pbs_movie_item(g_c.mv, i);
        if ((it->type == 3 || it->type == 4) &&
            (vptr_t)w16q_rd32(fp(g_c.items_va, (uint32_t)i * SZ_ITEM + OF_ITEM_STATE), NULL) == fade) {
            return i;
        }
    }
    return -1;
}

static void mirror_probe(const ObsProbe *p)
{
    PbsPos q;
    if (p->id == OBS_P_SeekSequence && p->phase == OBS_ENTER && p->ra == RA_BIRTH_SEEK) {
        mirror_init(w16q_argptr(p, 0), (int32_t)w16q_arg32(p, 2));
        return;
    }
    if (g_c.mv == NULL || g_c.ended) {
        return;
    }
    switch (p->id) {
    case OBS_P_AdvanceMovie:
        if (w16q_argptr(p, 0) != g_c.bmovie) {
            return;
        }
        if (p->phase == OBS_EXIT) {
            OBS_AT_EXIT(OBS_P_AdvanceMovie);
            g_c.in_adv = 0;
        } else {
            g_c.in_adv = 1;
        }
        g_c.cur = -1;
        g_c.fade_started = 0;
        g_c.bad = 0;
        g_c.cp = pbs_pos_frame((int32_t)w16q_rd32(fp(g_c.bmovie, OF_MOVIE_FRAME), NULL));
        return;
    case OBS_P_BirthMovieCallback:
        if (g_c.in_adv && w16q_argptr(p, 0) == g_c.bmovie && w16q_argptr(p, 4) == 0u) {
            g_c.cur = (int32_t)w16q_arg32(p, 2);
            g_c.fade_started = 0;
            g_c.bad = 0;
            g_c.cp = pbs_pos_frame(g_c.cur);
        }
        return;
    case OBS_P_DestroySequencePlayer:
        if (w16q_argptr(p, 0) == g_c.bmovie) {
            char t[120];
            (void)snprintf(t, sizeof t, "bs mirror end virtual_us %llu (DestroySequencePlayer)",
                           (unsigned long long)w16q_now_us());
            emit(t);
            g_c.ended = 1;
        }
        return;
    default:
        break;
    }
    if (!g_c.in_adv || g_c.cur < 0 || g_c.bad) {
        return;
    }
    if (p->id == OBS_P_CreatePaletteFade && p->phase == OBS_ENTER) {
        vptr_t pp = w16q_argptr(p, 9);         /* ppFade: &MovieItem.state */
        int32_t off = (int32_t)(pp & 0xFFFFu) - (int32_t)(g_c.items_va & 0xFFFFu) - (int32_t)OF_ITEM_STATE;
        int i = off >= 0 && off % SZ_ITEM == 0 && (pp >> 16) == (g_c.items_va >> 16) ? off / SZ_ITEM : -1;
        const PbsItem *it = pbs_movie_item(g_c.mv, i);
        if (it == NULL || pbs_movie_find(g_c.mv, g_c.cp, it->type, i, &q) != 0) {
            mirror_lost("CreatePaletteFade of an unexpected item");
            return;
        }
        g_c.cp = q;
        g_c.fade_started = 1;
    } else if (p->id == OBS_P_ApplyPaletteFadeLevel && p->phase == OBS_ENTER) {
        int i = fade_item(w16q_argptr(p, 0));
        const PbsItem *it = pbs_movie_item(g_c.mv, i);
        if (it == NULL || pbs_movie_find(g_c.mv, g_c.cp, it->type, i, &q) != 0) {
            mirror_lost("ApplyPaletteFadeLevel of an unexpected fade");
            return;
        }
        g_c.cp = q;
    } else if (p->id == OBS_P_GR_PicRead && p->phase == OBS_ENTER && p->ra == RA_LOAD_PIC) {
        if (pbs_movie_find(g_c.mv, g_c.cp, 6, w16q_arg16(p, 0), &q) != 0) {
            mirror_lost("GR_PicRead of an unexpected picture");
            return;
        }
        g_c.cp = q;
    } else if (p->id == OBS_P_DrawTextInRect && p->phase == OBS_ENTER && p->ra == RA_TEXT) {
        const PbsItem *it = pbs_movie_item(g_c.mv, g_c.cp.item);
        if (g_c.cp.phase == 1u && it != NULL && it->type == 7) {
            return;                            /* its AnimatePortPalette was the last op */
        }
        if (pbs_movie_find(g_c.mv, g_c.cp, 7, 0, &q) != 0) {
            mirror_lost("DrawTextInRect of an unexpected text");
            return;
        }
        it = pbs_movie_item(g_c.mv, q.item);
        if (it->start == q.frame && (it->p3 & 0x100) != 0) {
            mirror_lost("a text drawn without its palette animation");
            return;
        }
        g_c.cp = q;
    }
}

static void mirror_event(const ObsEvent *e)
{
    PbsPos q;
    if (g_c.mv == NULL || g_c.ended || e->type != OBS_PAL_ANIMATE || e->u.pal.hpal != g_c.god_hpal) {
        return;
    }
    g_c.forced = e->u.pal.moved != 0u;
    if (!g_c.in_adv || g_c.cur < 0) {
        mirror_lost("a god palette animation outside the movie's frames");
        return;
    }
    if (g_c.bad) {
        return;
    }
    if (pbs_movie_next_op(g_c.mv, g_c.cp, &q) != 0) {
        mirror_lost("a god palette animation the replica does not have");
        return;
    }
    g_c.cp = q;
}

/* the comparison of the core's screen with the replica at the position `at` */
static void mirror_compare(PbsPos at, int forced)
{
    static W16qRgn rgn;
    char t[400];
    int32_t sw, sh, cw, ch, cx = 0, cy = 0, i;
    const uint8_t *scr = w16q_screen(&sw, &sh);
    const uint8_t *cl = pbs_movie_client(g_c.mv, &cw, &ch);
    const uint8_t *sys = w16q_system_rgb();
    const uint8_t *msys = pbs_movie_sys(g_c.mv);
    uint32_t bad_px = 0u, npx = 0u;
    int32_t fx = -1, fy = -1;
    uint8_t fcore = 0u, fours = 0u;
    int pal_bad = -1, rgb_bad = 0;
    int16_t pic, text;
    int fi, fl;
    if (w16q_wnd_client_vis(g_c.hwnd, &cx, &cy, &rgn) != 0) {
        g_c.unattributed++;
        return;
    }
    g_c.compared++;
    for (i = 0; i < rgn.n; i++) {
        const W16Rect *r = &rgn.r[i];
        int32_t x, y;
        for (y = r->t; y < r->b; y++) {
            for (x = r->l; x < r->r; x++) {
                uint8_t a, b;
                if (x < 0 || y < 0 || x >= sw || y >= sh || x - cx < 0 || y - cy < 0 || x - cx >= cw ||
                    y - cy >= ch) {
                    continue;
                }
                a = scr[y * sw + x];
                b = cl[(y - cy) * cw + (x - cx)];
                npx++;
                if (a != b) {
                    if (bad_px++ == 0u) {
                        fx = x - cx;
                        fy = y - cy;
                        fcore = a;
                        fours = b;
                    }
                }
            }
        }
    }
    for (i = 0; i < 256; i++) {
        if (memcmp(sys + 3 * i, msys + 3 * i, 3u) != 0) {
            pal_bad = i;
            break;
        }
    }
    /* the RGB composition (the live screen, the replica's client and palette) against g_win */
    {
        const PresentFrame *g = present_core_xrgb();
        if (g != NULL && g->px != NULL && g->w == sw && g->h == sh && g_c.comp != NULL &&
            sw == g_c.comp_w && sh == g_c.comp_h) {
            int32_t k;
            memcpy(g_c.comp, scr, (size_t)sw * (size_t)sh);
            for (i = 0; i < rgn.n; i++) {
                const W16Rect *r = &rgn.r[i];
                int32_t x, y;
                for (y = r->t; y < r->b; y++) {
                    for (x = r->l; x < r->r; x++) {
                        if (x >= 0 && y >= 0 && x < sw && y < sh && x - cx >= 0 && y - cy >= 0 && x - cx < cw &&
                            y - cy < ch) {
                            g_c.comp[y * sw + x] = cl[(y - cy) * cw + (x - cx)];
                        }
                    }
                }
            }
            for (k = 0; k < sw * sh; k++) {
                const uint8_t *c = msys + 3u * g_c.comp[k];
                uint32_t v = ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | (uint32_t)c[2];
                if ((g->px[k] & 0xFFFFFFu) != v) {
                    rgb_bad++;
                }
            }
            g_c.rgb_compared++;
        }
    }
    pic = pbs_movie_front_pic(g_c.mv);
    text = pbs_movie_text_shown(g_c.mv);
    pbs_movie_last_fade(g_c.mv, &fi, &fl);
    if (bad_px == 0u && pal_bad < 0 && rgb_bad == 0) {
        g_c.equal++;
        if (pic >= PBS_PIC_FIRST && pic < PBS_PIC_FIRST + PBS_PICS) {
            g_c.pic_seen[pic - PBS_PIC_FIRST] = 1u;
        }
        if (text >= 1 && text <= PBS_TEXTS) {
            g_c.text_seen[text] = 1u;
        }
        if (forced && fi >= 0 && fi < PBS_ITEMS_MAX && fl >= 0 && fl < FADE_LEVELS) {
            g_c.level_seen[fi][fl] = 1u;
        }
        return;
    }
    g_c.mism++;
    g_c.mism_client += bad_px != 0u;
    g_c.mism_palette += pal_bad >= 0;
    g_c.mism_rgb += rgb_bad != 0;
    {
        int n = snprintf(t, sizeof t,
                         "bs mirror MISMATCH virtual_us %llu pos %ld/%d/%u %s pic %d text %d",
                         (unsigned long long)w16q_now_us(), (long)at.frame, at.item, at.phase,
                         forced ? "forced" : "polled", pic, text);
        if (bad_px != 0u) {
            n += snprintf(t + n, sizeof t - (size_t)n, " client %u of %u first %ld,%ld core %u ours %u",
                          (unsigned)bad_px, (unsigned)npx, (long)fx, (long)fy, fcore, fours);
        }
        if (pal_bad >= 0) {
            n += snprintf(t + n, sizeof t - (size_t)n, " palette entry %d core %u,%u,%u ours %u,%u,%u", pal_bad,
                          sys[3 * pal_bad], sys[3 * pal_bad + 1], sys[3 * pal_bad + 2], msys[3 * pal_bad],
                          msys[3 * pal_bad + 1], msys[3 * pal_bad + 2]);
        }
        if (rgb_bad != 0) {
            (void)snprintf(t + n, sizeof t - (size_t)n, " rgb %d", rgb_bad);
        }
        if (g_c.lines < LINES_MAX) {
            g_c.lines++;
            emit(t);
        }
    }
}

static void mirror_present(void)
{
    char t[200];
    PbsPos at = g_c.cp;
    int forced = g_c.forced;
    int r;
    g_c.forced = 0;
    if (g_c.mv == NULL || g_c.ended) {
        return;
    }
    g_c.presents++;
    if (g_c.bad) {
        g_c.unattributed++;
        return;
    }
    if (!forced && g_c.in_adv && g_c.cur >= 0 && g_c.fade_started && !pbs_movie_inert_rest(g_c.mv, at)) {
        g_c.unattributed++;                    /* the re-anchoring or a present inside the frame */
        return;
    }
    r = pbs_movie_run_to(g_c.mv, at);
    if (r == 1) {
        g_c.backward++;
        g_c.unattributed++;
        if (g_c.backward <= 20u) {
            PbsPos m = pbs_movie_pos(g_c.mv);
            (void)snprintf(t, sizeof t, "bs mirror behind virtual_us %llu core %ld/%d/%u replica %ld/%d/%u",
                           (unsigned long long)w16q_now_us(), (long)at.frame, at.item, at.phase,
                           (long)m.frame, m.item, m.phase);
            mline(t);
        }
        return;
    }
    if (r != 0) {
        (void)snprintf(t, sizeof t, "bs mirror stopped: the replica failed: %s", pbs_movie_message(g_c.mv));
        emit(t);
        g_c.mism++;
        g_c.ended = 1;
        return;
    }
    mirror_compare(at, forced);
}

static void on_event(void *ctx, const ObsEvent *e)
{
    (void)ctx;
    if (g_c.on && (g_c.what & PBS_CHECK_MIRROR) != 0) {
        mirror_event(e);
    }
}

static void on_probe(void *ctx, const ObsProbe *p)
{
    (void)ctx;
    if (!g_c.on) {
        return;
    }
    if (p->id == OBS_P_AdvanceMovie && p->phase == OBS_ENTER) {
        g_c.movie = w16q_argptr(p, 0);
    }
    if ((g_c.what & PBS_CHECK_MIRROR) != 0) {
        mirror_probe(p);
    }
    if ((g_c.what & PBS_CHECK_ASSETS) == 0) {
        return;
    }
    if (p->id == OBS_P_GR_PicRead && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_GR_PicRead);
        check_pic(p);
    } else if (p->id == OBS_P_GR_PortDataToBitmap && p->phase == OBS_EXIT) {
        OBS_AT_EXIT(OBS_P_GR_PortDataToBitmap);
        check_bitmap(p);
    } else if (p->id == OBS_P_DrawTextInRect && p->phase == OBS_ENTER && p->ra == RA_TEXT) {
        check_text(p);
    }
}

int pbs_check_start(int what, void (*line)(void *ctx, const char *text), void *ctx)
{
    ObsListener l;
    uint32_t cap = 0u;
    int i;
    pbs_check_end();
    if (what == 0 || (what & ~(PBS_CHECK_ASSETS | PBS_CHECK_MIRROR)) != 0 || pbs_assets_status() != PBS_OK) {
        return -1;
    }
    for (i = 0; i < PBS_PICS; i++) {
        const PbsPic *pic = pbs_pic((int16_t)(PBS_PIC_FIRST + i));
        if (pic != NULL && pic->px_size > cap) {
            cap = pic->px_size;
        }
    }
    memset(&g_c, 0, sizeof g_c);
    g_c.cap = cap < 1024u ? 1024u : cap;
    g_c.buf = (uint8_t *)malloc(g_c.cap);
    if (g_c.buf == NULL) {
        memset(&g_c, 0, sizeof g_c);
        return -1;
    }
    if ((what & PBS_CHECK_MIRROR) != 0) {
        int32_t sw, sh;
        (void)w16q_screen(&sw, &sh);
        g_c.comp_w = sw;
        g_c.comp_h = sh;
        g_c.comp = (uint8_t *)malloc((size_t)sw * (size_t)sh);
        if (g_c.comp == NULL) {
            free(g_c.buf);
            memset(&g_c, 0, sizeof g_c);
            return -1;
        }
    }
    memset(&l, 0, sizeof l);
    l.on_probe = on_probe;
    l.on_event = (what & PBS_CHECK_MIRROR) != 0 ? on_event : NULL;
    if (obs_listen(&l) != 0) {
        free(g_c.buf);
        free(g_c.comp);
        memset(&g_c, 0, sizeof g_c);
        return -1;
    }
    g_c.what = what;
    g_c.line = line;
    g_c.ctx = ctx;
    g_c.text_frame = -1;
    g_c.cur = -1;
    g_c.on = 1;
    return 0;
}

void pbs_check_frame(void)
{
    if (g_c.on && (g_c.what & PBS_CHECK_MIRROR) != 0) {
        mirror_present();
    }
}

void pbs_check_end(void)
{
    char buf[400];
    if (!g_c.on) {
        return;
    }
    if (g_c.what & PBS_CHECK_ASSETS) {
        (void)snprintf(buf, sizeof buf, "end bs checks pics %u bitmaps %u texts %u other_texts %u mismatches %u",
                       (unsigned)g_c.npic, (unsigned)g_c.nbmp, (unsigned)g_c.ntext, (unsigned)g_c.nother,
                       (unsigned)g_c.mism);
        emit(buf);
    }
    if (g_c.what & PBS_CHECK_MIRROR) {
        int i, j, pics = 0, texts = 0, fades = 0, levels = 0;
        for (i = 0; i < PBS_PICS; i++) {
            pics += g_c.pic_seen[i];
        }
        for (i = 1; i <= PBS_TEXTS; i++) {
            texts += g_c.text_seen[i];
        }
        for (i = 0; g_c.mv != NULL && i < pbs_movie_item_count(g_c.mv); i++) {
            const PbsItem *it = pbs_movie_item(g_c.mv, i);
            if (it->type == 3 || it->type == 4) {
                int all = 1;
                for (j = 0; j < FADE_LEVELS; j++) {
                    levels += g_c.level_seen[i][j];
                    all &= g_c.level_seen[i][j];
                }
                fades += all;
            }
        }
        (void)snprintf(buf, sizeof buf,
                       "end bs mirror presents %u compared %u equal %u mismatches %u client %u palette %u rgb %u "
                       "rgb_compared %u unattributed %u behind %u pictures %d texts %d fades_complete %d levels %d%s",
                       (unsigned)g_c.presents, (unsigned)g_c.compared, (unsigned)g_c.equal, (unsigned)g_c.mism,
                       (unsigned)g_c.mism_client, (unsigned)g_c.mism_palette, (unsigned)g_c.mism_rgb,
                       (unsigned)g_c.rgb_compared, (unsigned)g_c.unattributed, (unsigned)g_c.backward, pics, texts,
                       fades, levels, g_c.mv == NULL ? " (no replica)" : "");
        emit(buf);
    }
    g_last_mism = g_c.mism;
    pbs_core_free(&g_c.core);                   /* the replica (g_c.mv) */
    free(g_c.buf);
    free(g_c.comp);
    memset(&g_c, 0, sizeof g_c);
}

uint32_t pbs_check_mismatches(void)
{
    return g_c.on ? g_c.mism : g_last_mism;
}

#else

int pbs_check_start(int what, void (*line)(void *ctx, const char *text), void *ctx)
{
    (void)what;
    (void)line;
    (void)ctx;
    return -1;                                 /* no observer, no checks (draft A 9) */
}

void pbs_check_frame(void)
{
}

void pbs_check_end(void)
{
}

uint32_t pbs_check_mismatches(void)
{
    return 0u;
}

#endif /* CIV_OBSERVER */
