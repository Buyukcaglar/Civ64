/*
 * test_pdos_p98.c - the PC-98 pictures and sprite files of present/dos/pdos_p98.h (OPT-GFX-PC98-02;
 * docs/pc98-graphics-record.md 2): hand-built pictures (a plane writer of the LZ code of 2ab6:000e: literals,
 * short and long copies, the count byte, the segment step, the end) and their refusals (signature, size, a
 * copy from before the plane, a short plane, a plane past its length word, the flag word past the file); a
 * hand-built sprite file (the plane order red, blue, intensity, green; colour 0 transparent; the width and
 * surface clips) and its refusals.  Then the PC-98 edition's files, read at run time from
 * build\pc98data\Civ-PC98.zip (gen/gamedata.py --pc98; no PC-98 byte is held here; without it those checks
 * are skipped): every *.PIC decodes, only ARCH.PIC's last plane runs past its length word; every *.SPC opens
 * but SAD.SPC (another layout); the pixels and palettes of four pictures and eight sprites against the
 * SHA-256 of an independent Python decoder's output (port measurement).
 * OPT-GFX-PC98-03 (docs/pc98-graphics-record.md 4.2, 7): the store over the same ZIP (all or nothing, CREDITS.TXT
 * raw, a DOS picture's PC-98 picture), then with the DOS copy build\dosdata (FONTS.CV) the PC-98 intro on a PC-98
 * machine: its fades, columns, cues and holds at the port's pace, the credit in the band, the logo with the gleam's
 * palette, and a key that ends the pan only.  Then Birth (4.4): the schedule's first frames, BIRTH1 on the pages with
 * its sprite, the text line and its stash, every scene animated at most once a frame, the end on a cleared page 0; a
 * key after the story (BUILDING), a key with the world done (the skip), and the post-Birth steps alone.  Then the
 * setup (4.3) on the PC-98 driver's pdos_mn(): the PC-98 DIFFS.PIC with its palette at the hand-over, the tribe page
 * of seven civilizations with OVL07 03D9's copy, a name page's box, field and cursor at PC-98 pixels in colours 13,
 * 12 and 8, and the introduction text's screen: colour 14, root 154C:2D4A's three rectangles, white text.
 * OPT-GFX-PC98-04 (4.6): the city view's files: HILL.PIC, the 16 sprite files and their counts, and every sprite the
 * view's rules (pdos_cv98_*) can name present.
 * OPT-GFX-PC98-05: the surfaces by DOS pixel (pdos_surf_copy_units, _unit_get, _unit_put): a DOS-resolution shadow
 * doubled onto a page of k 2 at its place, a page's block top-left back, equal k as rows, the clipping.
 *
 * Usage: test_pdos_p98 <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_birth.h"
#include "../present/dos/pdos_clock.h"
#include "../present/dos/pdos_compose.h"
#include "../present/dos/pdos_ega.h"
#include "../present/dos/pdos_fx.h"
#include "../present/dos/pdos_glyph.h"
#include "../present/dos/pdos_intro.h"
#include "../present/dos/pdos_scn_cityview.h"
#include "../present/dos/pdos_scn_end.h"
#include "../present/dos/pdos_scn_fame.h"
#include "../present/dos/pdos_p98.h"
#include "../present/dos/pdos_p98st.h"
#include "../present/dos/pdos_pal.h"
#include "../present/dos/pdos_scn_init.h"
#include "../present/dos/pdos_scn_leader.h"
#include "../present/dos/pdos_scn_news.h"
#include "../present/dos/pdos_scn_palace.h"
#include "../present/dos/pdos_scn_pedia.h"
#include "../present/dos/pdos_scn_setup.h"
#include "../present/dos/pdos_scn_space.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_shadow.h"
#include "../present/dos/pdos_shapes98.h"
#include "../present/dos/pdos_tl.h"
#include "../present/dos/pdos_ui.h"
#include "../res/zip.h"
#include "headless/host_headless.h"
#include "pdos_check.h"

static uint8_t g_buf[PDOS_P98_BUF];

/* ---- a writer of the plane code ------------------------------------------------------------------------- */

typedef struct W {
    uint8_t b[70000];
    uint32_t n, flagpos, nbits;
} W;

static void w_start(W *w)
{
    w->flagpos = w->n;
    w->b[w->n++] = 0;
    w->b[w->n++] = 0;
    w->nbits = 0;
}

static void w_byte(W *w, uint32_t v)
{
    w->b[w->n++] = (uint8_t)v;
}

/* a flag bit; the next flag word is placed as soon as this one is full (the decoder refills at once) */
static void w_bit(W *w, uint32_t bit)
{
    if (bit) {
        w->b[w->flagpos + (w->nbits >> 3)] = (uint8_t)(w->b[w->flagpos + (w->nbits >> 3)] | 1u << (w->nbits & 7u));
    }
    if (++w->nbits == 16u) {
        w_start(w);
    }
}

static void w_lit(W *w, uint32_t v)
{
    w_bit(w, 1u);
    w_byte(w, v);
}

static void w_short(W *w, uint32_t count, uint32_t back)       /* count 2..5, back 1..256 */
{
    w_bit(w, 0u);
    w_bit(w, 0u);
    w_bit(w, (count - 2u) >> 1);
    w_bit(w, (count - 2u) & 1u);
    w_byte(w, 256u - back);
}

/* count 3..9 in the word, else (byte) 2..255 + 1 in the extra byte; back 1..8192; byte 0 = the end, 1 = the step */
static void w_long(W *w, uint32_t count, uint32_t back, int extra, uint32_t byte)
{
    uint32_t off = 65536u - back;
    w_bit(w, 0u);
    w_bit(w, 1u);
    w_byte(w, off & 0xFFu);
    w_byte(w, ((off >> 8) & 0x1Fu) << 3 | (extra ? 0u : count - 2u));
    if (extra) {
        w_byte(w, byte);
    }
}

static void w_end(W *w)
{
    w_long(w, 0u, 1u, 1, 0u);
}

/* a plane of `len` bytes of v: a literal, then copies of 256 from 1 back, then the rest */
static void w_fill(W *w, uint32_t v, uint32_t len)
{
    uint32_t done = 1u;
    w_lit(w, v);
    while (len - done >= 256u) {
        w_long(w, 256u, 1u, 1, 255u);
        done += 256u;
    }
    if (len - done >= 3u) {
        w_long(w, len - done, 1u, 1, len - done - 1u);
        done = len;
    }
    while (done < len) {
        w_lit(w, v);
        done++;
    }
}

static W g_w;

/* the header: signature, 38h, w, h and a palette of entry i = (i, 15 - i, i / 2) */
static void pic_header(W *w, uint32_t sig, uint32_t width, uint32_t height)
{
    uint32_t i;
    w->n = 0;
    w_byte(w, sig & 0xFFu);
    w_byte(w, sig >> 8);
    w_byte(w, 0x38u);
    w_byte(w, 0u);
    w_byte(w, width & 0xFFu);
    w_byte(w, width >> 8);
    w_byte(w, height & 0xFFu);
    w_byte(w, height >> 8);
    for (i = 0; i < 16u; i++) {
        w_byte(w, i);
        w_byte(w, 15u - i);
        w_byte(w, i / 2u);
    }
}

/* a chunk: the length word, then the plane's code from `make`; len_adjust changes the length word */
static void pic_chunk(W *w, void (*make)(W *, uint32_t), uint32_t arg, int32_t len_adjust)
{
    uint32_t at = w->n, len;
    w->n += 2u;
    w_start(w);
    make(w, arg);
    len = (uint32_t)((int32_t)(w->n - at - 2u) + len_adjust);
    w->b[at] = (uint8_t)(len & 0xFFu);
    w->b[at + 1u] = (uint8_t)(len >> 8);
}

static void make_fill(W *w, uint32_t v)
{
    w_fill(w, v, PDOS_P98_PLANE);
    w_end(w);
}

/* 1 2 3, a short copy (1 2 3), a long copy of 5 from 2 back (2 3 2 3 2), the step, a long copy with the count
 * byte (12 bytes from 5 back), then 7s to the end */
static void make_ops(W *w, uint32_t unused)
{
    (void)unused;
    w_lit(w, 1u);
    w_lit(w, 2u);
    w_lit(w, 3u);
    w_short(w, 3u, 3u);
    w_long(w, 5u, 2u, 0, 0u);
    w_long(w, 0u, 1u, 1, 1u);
    w_long(w, 0u, 5u, 1, 11u);
    w_fill(w, 7u, PDOS_P98_PLANE - 23u);
    w_end(w);
}

static void make_before(W *w, uint32_t unused)
{
    (void)unused;
    w_short(w, 2u, 1u);
    w_end(w);
}

static void make_short(W *w, uint32_t unused)
{
    (void)unused;
    w_fill(w, 5u, 100u);
    w_end(w);
}

static void test_pictures(void)
{
    static const uint8_t ops[23] = {1, 2, 3, 1, 2, 3, 2, 3, 2, 3, 2, 2, 3, 2, 3, 2, 2, 3, 2, 3, 2, 2, 3};
    PdosP98Pic pic;
    uint32_t x, bad = 0;
    int r;

    /* four planes of FFh, 0Fh, 00h, AAh: colour 1 | (x & 7 >= 4) << 1 | (x even) << 3 */
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 0xFFu, 0);
    pic_chunk(&g_w, make_fill, 0x0Fu, 0);
    pic_chunk(&g_w, make_fill, 0x00u, 0);
    pic_chunk(&g_w, make_fill, 0xAAu, 0);
    r = pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf);
    CHECK(r == PDOS_D_OK && pic.px == g_buf && pic.overrun == 0u, "constant planes decode (%d)", r);
    for (x = 0; x < PDOS_P98_PX && r == PDOS_D_OK; x++) {
        uint32_t c = 1u | ((x & 7u) >= 4u ? 2u : 0u) | ((x & 1u) == 0u ? 8u : 0u);
        bad += g_buf[x] != c;
    }
    CHECK(r == PDOS_D_OK && bad == 0u, "constant planes: every pixel's colour (%u wrong)", bad);
    CHECK(pic.rgb4[0][0] == 0u && pic.rgb4[0][1] == 15u && pic.rgb4[15][0] == 15u && pic.rgb4[15][1] == 0u &&
          pic.rgb4[15][2] == 7u, "the palette: red, green, blue of each entry in order");

    /* the code's operations, plane 0 read back from the buffer's planes */
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_ops, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    r = pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf);
    CHECK(r == PDOS_D_OK && memcmp(g_buf + PDOS_P98_PX, ops, sizeof ops) == 0 &&
          g_buf[PDOS_P98_PX + 23u] == 7u && g_buf[PDOS_P98_PX + PDOS_P98_PLANE - 1u] == 7u,
          "literals, a short copy, a long copy, the step, the count byte (%d)", r);
    CHECK(r == PDOS_D_OK && g_buf[0] == 0u && g_buf[7] == 1u && g_buf[14] == 1u && g_buf[15] == 0u,
          "plane 0's bits are colour bit 0, most significant bit leftmost");

    /* the last plane past its length word: decoded, flagged; any other: refused */
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 1u, 0);
    pic_chunk(&g_w, make_fill, 2u, 0);
    pic_chunk(&g_w, make_fill, 3u, 0);
    pic_chunk(&g_w, make_fill, 4u, -6);
    r = pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf);
    CHECK(r == PDOS_D_OK && pic.overrun == 1u, "the last plane runs to the file's end, flagged (%d)", r);
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 1u, -6);
    pic_chunk(&g_w, make_fill, 2u, 0);
    pic_chunk(&g_w, make_fill, 3u, 0);
    pic_chunk(&g_w, make_fill, 4u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_CHUNK, "plane 0 past its length word: refused");

    /* the header's refusals */
    pic_header(&g_w, 0x4801u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_CHUNK, "another signature: refused");
    pic_header(&g_w, 0x4800u, 320u, 200u);
    pic_chunk(&g_w, make_fill, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_SIZE, "320 x 200: refused");
    CHECK(pdos_p98_pic_decode(g_w.b, 40u, &pic, g_buf) == PDOS_D_TRUNC, "a cut header: refused");

    /* the planes' refusals */
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_before, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_LZW, "a copy from before the plane: refused");
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_short, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_SIZE, "a plane of 100 bytes: refused");
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n, &pic, g_buf) == PDOS_D_TRUNC, "one plane only: refused");
    pic_header(&g_w, 0x4800u, 640u, 400u);
    pic_chunk(&g_w, make_fill, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    pic_chunk(&g_w, make_fill, 0u, 0);
    CHECK(pdos_p98_pic_decode(g_w.b, g_w.n - 3u, &pic, g_buf) == PDOS_D_TRUNC, "the last plane cut: refused");
}

/* ---- sprite files --------------------------------------------------------------------------------------- */

static const uint8_t g_spc[] = {
    2, 0, 1, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,             /* two sprites, at 10h and 30h */
    10, 0, 2, 0,                                                /* sprite 0: 10 x 2 */
    2, 0, 0, 0, 0x80, 0x40, 0x20, 0x10, 0xA0, 0x80, 0xC0, 0xC0, /* row 0: 2 bytes from column 0 */
    0, 0, 0, 0,                                                 /* row 1: empty */
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    3, 0, 1, 0,                                                 /* sprite 1: 3 x 1 */
    1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF,                         /* row 0: one byte, all 15 */
};

static void test_sprites(void)
{
    uint8_t surf[4 * 12];
    uint8_t bad[64];
    PdosP98Spc s;
    uint16_t w, h;
    int r = pdos_p98_spc_open(g_spc, (uint32_t)sizeof g_spc, &s);

    CHECK(r == PDOS_D_OK && s.count == 2u, "a sprite file opens (%d)", r);
    pdos_p98_spc_size(&s, 0u, &w, &h);
    CHECK(w == 10u && h == 2u, "sprite 0 is 10 x 2 (%u x %u)", w, h);
    pdos_p98_spc_size(&s, 2u, &w, &h);
    CHECK(w == 0u && h == 0u, "sprite 2 does not exist");

    memset(surf, 0xEE, sizeof surf);
    pdos_p98_spc_draw(&s, 0u, surf, 12, 12, 4, 1, 1);
    CHECK(surf[13] == 2u && surf[14] == 1u && surf[15] == 8u && surf[16] == 4u,
          "the plane bytes: red, blue, intensity, green (%u %u %u %u)", surf[13], surf[14], surf[15], surf[16]);
    CHECK(surf[17] == 0xEEu && surf[19] == 0xEEu && surf[20] == 0xEEu, "colour 0 is transparent");
    CHECK(surf[8 + 13] == 15u && surf[9 + 13] == 12u && surf[10 + 13] == 0xEEu,
          "the second byte: column 8 all planes, column 9 intensity and green; column 10 (red) past the width");
    CHECK(surf[0] == 0xEEu && surf[12] == 0xEEu && surf[25] == 0xEEu, "nothing outside the sprite");

    memset(surf, 0xEE, sizeof surf);
    pdos_p98_spc_draw(&s, 1u, surf, 12, 12, 4, -1, 3);
    CHECK(surf[36] == 15u && surf[37] == 15u && surf[38] == 0xEEu, "the width and the surface's left edge clip");
    pdos_p98_spc_draw(&s, 1u, surf, 12, 12, 4, 0, 4);
    pdos_p98_spc_draw(&s, 5u, surf, 12, 12, 4, 0, 0);
    CHECK(surf[0] == 0xEEu, "below the surface and a missing sprite: nothing drawn");

    memcpy(bad, g_spc, 16);
    bad[0] = 0;
    CHECK(pdos_p98_spc_open(bad, 16u, &s) == PDOS_D_SIZE, "no sprite: refused");
    CHECK(pdos_p98_spc_open(g_spc, 3u, &s) == PDOS_D_TRUNC, "the table past the file: refused");
    CHECK(pdos_p98_spc_open(g_spc, (uint32_t)sizeof g_spc - 1u, &s) == PDOS_D_TRUNC, "a row past the file: refused");
    memcpy(bad, g_spc, sizeof g_spc);
    bad[16] = 0;
    bad[17] = 0;
    CHECK(pdos_p98_spc_open(bad, (uint32_t)sizeof g_spc, &s) == PDOS_D_SIZE, "a sprite of width 0: refused");
}

/* ---- the PC-98 edition's files ---------------------------------------------------------------------------- */

typedef struct PicRef {
    const char *name;
    const char *px, *pal;
} PicRef;

static const PicRef g_pics[] = {
    {"LOGO.PIC", "508c6740929ad62f7f906f17a11036a1a61cdd72fe1ca54a9e3458899429b4e3",
     "9940da51979e77df63d10ce42cccf7ddcd6cfd12fd7d78710c96bbc8c62bda95"},
    {"BIRTH0.PIC", "a7a82cbbf710ff32e43f94f04f56082f1fe796414c1e92364fe9c4ad5a33b9fd",
     "067f1bc8a8d03b499c5732cc7f2de22a8dad33ae072a69cc02d11f2080d9437e"},
    {"ARCH.PIC", "3e3bee5e69d1c5d68740da3ead3fcdbbf9a766fa3825baef44603d24bda78292",
     "55fa4cd69764695c79098508feaba13081c0771cb18ad6e8a2b139757968cbce"},
    {"MAP.PIC", "d1026119bd2af2441eaee8322ddb1933fa3573c788e69d51d0a24427af469b31",
     "54247b92fd2872471c908c78b78155bca3244f3551fbf8ab9a920504b7cd1ccb"},
};

typedef struct SprRef {
    const char *name;
    uint32_t index;
    uint16_t w, h;
    const char *px;          /* the sprite on FFh, w x h */
} SprRef;

static const SprRef g_sprs[] = {
    {"BASE1.SPC", 0u, 32u, 32u, "9755e239d8cc016361ecf00067258ca87cd54c9597b7c69133110b1a84f3f9a2"},
    {"BASE1.SPC", 105u, 28u, 31u, "6ae88acc9d200764036d3a5910c1bbb61be27d646159312446c940ddca9a89ab"},
    {"BASE1.SPC", 118u, 32u, 31u, "9fd48dd81cdcf9f570d05798037cb48b57c06bd46bcd4165996e5bd5ff941233"},
    {"BIRTH1.SPC", 0u, 113u, 63u, "1968f9d8dd5b080ad1a0fb9c2b73e9c16c54b4395cb776f02dae2c3a7a6e5db1"},
    {"BIRTH1.SPC", 1u, 51u, 43u, "dbeb8f131a0efa9c693fe8eaf80809dd5eb187e92b1e207a8c1e03dcf5ef0958"},
    {"BIRTH1.SPC", 2u, 33u, 31u, "140d3bb856922e104f4e46933db9d9acd5b689ce898d82cf1b111ccd9d798718"},
    {"ARMY1.SPC", 2u, 28u, 31u, "c2f09303fb9841fb7f375505ee5c25edad3000f71eac8d76b45e166ce341bd02"},
    {"ARMY1.SPC", 111u, 32u, 32u, "abf4c2d9532ad7f9aba1723e1debb50f09fbed80c89823f7d9849ae586dc9e51"},
};

static int ends_with(const char *s, const char *tail)
{
    size_t n = strlen(s), m = strlen(tail);
    return n >= m && _stricmp(s + n - m, tail) == 0;
}

/* ---- OPT-GFX-PC98-03: the store (pdos_p98st.h) and the PC-98 intro (pdos_intro_p98_prog) ---------------------- */

typedef struct ZipRead {
    const ZipArchive *z;
    const char *refuse;               /* a name read as missing (the all-or-nothing check), or NULL */
} ZipRead;

/* the store's reader (PdosP98Read) over the ZIP */
static int zip_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    const ZipRead *r = (const ZipRead *)ctx;
    char err[300];
    int i = zip_find(r->z, name);
    if (i < 0 || (r->refuse != NULL && _stricmp(name, r->refuse) == 0)) {
        return -1;
    }
    if (buf == NULL) {
        return (int)r->z->entries[i].usize;
    }
    if (capacity < r->z->entries[i].usize || zip_extract(r->z, (uint32_t)i, buf, err, sizeof err) != 0) {
        return -1;
    }
    return (int)r->z->entries[i].usize;
}

#define SLOG_MAX 40000
typedef struct SLog {
    int n;
    int over;
    PdosLogStep s[SLOG_MAX];
} SLog;
static SLog g_log, g_klog;

static void slog_sink(void *ctx, const PdosLogStep *st)
{
    SLog *l = (SLog *)ctx;
    if (l->n < SLOG_MAX) {
        l->s[l->n++] = *st;
    } else {
        l->over = 1;
    }
}

static int slog_count(const SLog *l, const char *op)
{
    int i, n = 0;
    for (i = 0; i < l->n; i++) {
        n += strcmp(l->s[i].op, op) == 0;
    }
    return n;
}

static const PdosLogStep *slog_find(const SLog *l, const char *op, int nth)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0 && nth-- == 0) {
            return &l->s[i];
        }
    }
    return NULL;
}

static uint64_t at_frame(uint64_t t0, uint32_t k)
{
    PdosGrid g;
    g.t0_us = t0;
    return pdos_frame_us(&g, k);
}

/* the band of the shown page (rows 24..375) against the two copies of the column at PC-98 x (4.2): the pixels that
 * differ, how many are not 14 or 15 (the credit's colours), and the differing columns' span */
static uint32_t band_text(const PdosMach *m, int x, uint32_t *other, int *x0, int *x1)
{
    const PdosSurf *s = &m->page[m->shown], *a = &m->page[2], *b = &m->page[3];
    uint32_t diff = 0u;
    int px, py;
    *other = 0u;
    *x0 = 640;
    *x1 = -1;
    for (py = 24; py < 376; py++) {
        for (px = 0; px < 640; px++) {
            uint8_t want = px < 640 - x ? a->px[py * a->stride + px + x] : b->px[py * b->stride + px - (640 - x)];
            uint8_t got = s->px[py * s->stride + px];
            if (got != want) {
                diff++;
                *other += got != 14u && got != 15u;
                *x0 = px < *x0 ? px : *x0;
                *x1 = px > *x1 ? px : *x1;
            }
        }
    }
    return diff;
}

static void test_intro(void)
{
    static PdosMach m, mk;
    static PdosTl tl, tk;
    static PdosTlSession ses, sk;
    static PdosIntroCtx ctx, ck;
    const uint64_t t0 = 1000000u;
    const PdosP98Pic *logo = pdos_p98_pic("LOGO.PIC");
    const PdosLogStep *a, *b;
    uint32_t diff, other;
    int i, x0, x1, ok, k;
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    CHECK(m.p98 == 1u && m.page[0].w == 640 && m.page[3].h == 400 && m.page[0].k == 2u && m.port[2].k == 2u &&
              m.port[0].maxx == 319 && m.port[0].maxy == 199,
          "PC-98 machine: pages of 640 x 400, ports with k = 2 over DOS's 320 x 200 coordinates");
    pdos_tl_session_init(&ses);
    pdos_intro_bind(&tl, &m, &ses, &ctx);
    CHECK(tl.prog == pdos_intro_p98_prog, "PC-98 machine: pdos_intro_bind binds the PC-98 program");
    g_log.n = g_log.over = 0;
    pdos_tl_set_log(&tl, slog_sink, &g_log);
    pdos_intro_start(&tl, t0);
    CHECK(ctx.p98_lines == 31, "CREDITS.TXT: 31 records before 1Ah (%d)", (int)ctx.p98_lines);
    /* frames 0..15 the fade out, 16..31 the fade in, column k (x = 2k) at frame 32 + 10k */
    pdos_tl_run(&tl, at_frame(t0, 133u));
    a = slog_find(&g_log, "column", 10);
    diff = band_text(&m, 20, &other, &x0, &x1);
    CHECK(a != NULL && a->frame == 132u && a->arg == 20 && slog_find(&g_log, "column", 11) == NULL,
          "pan: column x = 20 (the 11th) at frame 132 (%u)", a != NULL ? (unsigned)a->frame : 0u);
    CHECK(diff > 200u && other == 0u && (x0 + x1) / 2 >= 312 && (x0 + x1) / 2 <= 328,
          "pan at x = 20: the band is the two copies but the first record, in 14 and 15, centred on 320 (%u pixels, "
          "%u in another colour, columns %d..%d)", (unsigned)diff, (unsigned)other, x0, x1);
    pdos_tl_run(&tl, at_frame(t0, 183u));
    diff = band_text(&m, 30, &other, &x0, &x1);
    CHECK(diff == 0u, "pan at x = 30: the line cleared (cue 30), the band exactly the two copies (%u)", (unsigned)diff);
    pdos_tl_run(&tl, at_frame(t0, 20000u));
    a = slog_find(&g_log, "logo", 0);
    b = slog_find(&g_log, "title", 0);
    CHECK(!g_log.over && pdos_intro_at_title(&tl) && pdos_intro_preselect(&tl) == PDOS_INTRO_PRE_KEY && a != NULL &&
              b != NULL && a->frame == 3248u && b->frame == 3513u,
          "PC-98 intro: the logo at frame 3248 (32 + 320 columns x 10 + 16), the title at 3513 (+ 16 + 119 + 11 + "
          "119) (%u, %u)", a != NULL ? (unsigned)a->frame : 0u, b != NULL ? (unsigned)b->frame : 0u);
    CHECK(slog_count(&g_log, "fade_out") == 32 && slog_count(&g_log, "fade_in") == 32 &&
              slog_count(&g_log, "column") == 320 && slog_count(&g_log, "gleam") == 11 &&
              slog_count(&g_log, "clear") == 4 && slog_count(&g_log, "line") == 33 && slog_count(&g_log, "font") == 1,
          "PC-98 intro: 2 x 16 fade passes each way, 320 columns, 11 gleam steps, 4 clears, 33 reads, font 5 once");
    ok = 1;
    for (i = 0; i < 320; i++) {
        a = slog_find(&g_log, "column", i);
        ok &= a != NULL && a->arg == 2 * i && a->frame == 32u + 10u * (uint32_t)i;
    }
    CHECK(ok, "pan: column k at x = 2k, frame 32 + 10k (the port's pace, P98_STEP_FRAMES)");
    ok = 1;
    for (i = 0; i < 33; i++) {
        a = slog_find(&g_log, "line", i);
        ok &= a != NULL && a->arg == (i < 31 ? i + 1 : 0);
    }
    CHECK(ok, "credits: reads 1..31, the last two at the end of the file");
    ok = logo != NULL && m.shown == 0u && memcmp(m.page[0].px, logo->px, PDOS_P98_PX) == 0;
    for (i = 0; logo != NULL && i < 16; i++) {
        for (k = 0; k < 3; k++) {
            static const uint8_t gold[7][3] = {{9, 6, 5}, {10, 7, 5}, {11, 8, 6}, {12, 9, 6},
                                               {13, 10, 7}, {14, 11, 7}, {15, 12, 8}};
            uint8_t v = i >= 4 && i <= 10 ? gold[i - 4][k] : logo->rgb4[i][k];
            ok &= m.dac.v[i][k] == (uint8_t)((63u * v + 7u) / 15u) && ctx.p98_pal[i][k] == v;
        }
    }
    CHECK(ok, "logo: LOGO.PIC on page 0, shown; DAC 0..15 its palette with entries 4..10 the gleam's gold ramp, which "
          "is written back");
    /* a key in the pan ends the pan only; one in the hold changes nothing (wait(n) tests no key) */
    pdos_mach_init(&mk);
    pdos_mach_set_p98(&mk, 1);
    pdos_tl_session_init(&sk);
    pdos_intro_bind(&tk, &mk, &sk, &ck);
    g_klog.n = g_klog.over = 0;
    pdos_tl_set_log(&tk, slog_sink, &g_klog);
    pdos_intro_start(&tk, t0);
    pdos_tl_key(&tk, at_frame(t0, 500u), PDOS_KEY_ANY);
    pdos_tl_key(&tk, at_frame(t0, 600u), PDOS_KEY_ANY);
    pdos_tl_run(&tk, at_frame(t0, 20000u));
    a = slog_find(&g_klog, "logo", 0);
    b = slog_find(&g_klog, "title", 0);
    CHECK(!g_klog.over && pdos_intro_at_title(&tk) && slog_count(&g_klog, "column") == 47 && a != NULL &&
              a->frame == 516u && b != NULL && b->frame == 781u && slog_count(&g_klog, "gleam") == 11,
          "a key at frame 500: 47 columns, the fade out at once, the logo at 516 and in full, the title at 781; the "
          "key at 600 changes nothing (%d columns, %u, %u)", slog_count(&g_klog, "column"),
          a != NULL ? (unsigned)a->frame : 0u, b != NULL ? (unsigned)b->frame : 0u);
    pdos_mach_free(&mk);
    pdos_mach_free(&m);
}

/* the steps `op` that share a frame with the step before them of the same op */
static int slog_same_frame(const SLog *l, const char *op)
{
    int i, n = 0;
    uint32_t last = 0xFFFFFFFFu;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0) {
            n += l->s[i].frame == last;
            last = l->s[i].frame;
        }
    }
    return n;
}

/* the frame of the first step `op` with argument arg, or 0xFFFFFFFF */
static uint32_t slog_frame(const SLog *l, const char *op, int32_t arg)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->s[i].op, op) == 0 && l->s[i].arg == arg) {
            return l->s[i].frame;
        }
    }
    return 0xFFFFFFFFu;
}

/* page `page` against a picture: the pixels that differ, and those outside the rectangle (x, y, w, h) */
static uint32_t page_diff(const PdosMach *m, int page, const PdosP98Pic *q, int x, int y, int w, int h, uint32_t *outside)
{
    const PdosSurf *s = &m->page[page];
    uint32_t diff = 0u;
    int px, py;
    *outside = 0u;
    for (py = 0; py < 400; py++) {
        for (px = 0; px < 640; px++) {
            if (s->px[py * s->stride + px] != q->px[py * 640 + px]) {
                diff++;
                *outside += px < x || px >= x + w || py < y || py >= y + h;
            }
        }
    }
    return diff;
}

/* a Birth on a PC-98 machine from the title's screen (LOGO.PIC): bound, started at t0 and run in steps of 500 frames
 * to frame `end`, with the world done (and the program woken) at frame `world` (0: from the start) and a key at frame
 * `key` (0: none) */
static void birth_run(PdosMach *m, PdosTl *tl, PdosTlSession *ses, PdosBirthCtx *ctx, SLog *log, uint64_t t0,
                      uint32_t world, uint32_t key, uint32_t end)
{
    uint32_t f;
    pdos_mach_init(m);
    pdos_mach_set_p98(m, 1);
    (void)pdos_load_p98_pic(m, 0, pdos_p98_pic("LOGO.PIC"), 1, 1);
    pdos_show_page(m, 0);
    pdos_tl_session_init(ses);
    memset(ctx, 0, sizeof *ctx);
    ctx->world_done = world == 0u;
    pdos_birth_bind(tl, m, ses, ctx);
    log->n = log->over = 0;
    pdos_tl_set_log(tl, slog_sink, log);
    pdos_birth_start(tl, t0);
    if (key != 0u) {
        pdos_tl_key(tl, at_frame(t0, key), PDOS_KEY_ANY);
    }
    for (f = 500u; f <= end; f += 500u) {
        if (world != 0u && world > f - 500u && world <= f) {
            pdos_tl_run(tl, at_frame(t0, world));
            ctx->world_done = 1u;
            pdos_tl_wake(tl, at_frame(t0, world));
        }
        pdos_tl_run(tl, at_frame(t0, f));
    }
}

static void test_birth(void)
{
    static PdosMach m, mk, ms;
    static PdosTl tl, tk, ts, tq;
    static PdosTlSession ses, sk, ss;
    static PdosBirthCtx ctx, ck, cs;
    const uint64_t t0 = 2000000u;
    const PdosP98Pic *b1 = pdos_p98_pic("BIRTH1.PIC");
    const uint8_t *spf;
    PdosP98Spc spc;
    PdosDac ega;
    uint8_t reg[PDOS_EGA_REGS];
    uint16_t sw = 0u, sh = 0u;
    uint32_t recs = pdos_text_count(PDOS_F_STORY_TXT), pics = 0u, texts = 0u, i, n = 0u, diff = 0u, outside = 0u, f;
    int ok, k, scenes;
    for (i = 0; i < recs; i++) {
        uint32_t len = 0u, c = 0u;
        const uint8_t *r = pdos_text_line(PDOS_F_STORY_TXT, i, &len);
        while (r != NULL && c < len && r[c] != 0u) {
            c++;
        }
        pics += c <= 3u;
        texts += c > 3u;
    }
    CHECK(pics == 8u && texts > 40u, "Birth: STORY.TXT has 8 picture markers and %u text lines", (unsigned)texts);
    spf = pdos_p98_file("BIRTH1.SPC", &n);
    memset(&spc, 0, sizeof spc);
    CHECK(b1 != NULL && spf != NULL && pdos_p98_spc_open(spf, n, &spc) == PDOS_D_OK, "Birth: BIRTH1.PIC and .SPC open");
    pdos_p98_spc_size(&spc, 1u, &sw, &sh);
    if (b1 == NULL) {
        return;
    }
    pdos_set_sound_div(0u);                         /* the PC-98 driver's tick (pdos_profile's reset sets it) */
    /* the world done at frame 12000, after the story; no key */
    birth_run(&m, &tl, &ses, &ctx, &g_log, t0, 12000u, 0u, 0u);
    CHECK(tl.prog == pdos_birth_p98_prog, "Birth: pdos_birth_bind binds the PC-98 program for a PC-98 machine");
    pdos_tl_run(&tl, at_frame(t0, 45u));
    CHECK(slog_frame(&g_log, "tune", 1) == 0u && slog_frame(&g_log, "picture", 1) == 13u &&
              slog_frame(&g_log, "show_picture", 1) == 29u && slog_count(&g_log, "fade_out") == 16 &&
              slog_count(&g_log, "fade_in") == 16 && slog_frame(&g_log, "fade_in", 16) == 44u &&
              slog_frame(&g_log, "tune", 4) == 45u && slog_frame(&g_log, "anim", 1) == 45u,
          "Birth: S#1(1) at 0; picture 1 at 13 (wait(5), wait(10): 4 + 9 frames), shown at 29 after 16 passes, faded "
          "in by 44; scene 1's first step at 45 with S#1(4) (%u, %u, %u)", slog_frame(&g_log, "picture", 1),
          slog_frame(&g_log, "show_picture", 1), slog_frame(&g_log, "anim", 1));
    ok = 1;
    for (k = 0; k < 48; k++) {
        ok &= m.dac.v[k / 3][k % 3] == (uint8_t)((63u * b1->rgb4[k / 3][k % 3] + 7u) / 15u);
    }
    diff = page_diff(&m, m.shown, b1, 412, 276, sw, sh, &outside);
    /* P from page 0: the picture event's three toggles (1ADF, 1B2E, 1B5A) show it on page 1; scene 1's flip draws
     * on the other page, 0, and shows it (1E25) */
    CHECK(ok && m.shown == 0u && m.cur->s == &m.page[0] && memcmp(m.page[2].px, b1->px, PDOS_P98_PX) == 0 &&
              diff > 0u && outside == 0u,
          "Birth at 45: the DAC BIRTH1's palette; page 0 shown and drawn on (the flip from page 1); page 2 BIRTH1.PIC; "
          "the shown page BIRTH1 with sprite 1 at (412, 276) only (DAC %d, shown %u, cur page %d, page 2 %d; %u "
          "pixels, %u outside)", ok, (unsigned)m.shown, (int)(m.cur->s - m.page),
          memcmp(m.page[2].px, b1->px, PDOS_P98_PX) == 0, (unsigned)diff, (unsigned)outside);
    pdos_tl_run(&tl, at_frame(t0, 58u));
    {
        const PdosSurf *s = &m.page[m.shown], *p2 = &m.page[2];
        uint32_t lit = 0u, stash = 1u;
        int px, py;
        for (py = 318; py < 338; py++) {
            for (px = 0; px < 640; px++) {
                uint8_t c = s->px[py * s->stride + px];
                lit += (c == 14u || c == 15u) && c != b1->px[py * 640 + px];
            }
        }
        for (py = 0; py < 18; py++) {
            stash &= memcmp(p2->px + (382 + py) * p2->stride, s->px + (320 + py) * s->stride, 640) == 0;
        }
        CHECK(slog_frame(&g_log, "text_line", 1) == 58u && lit > 300u && stash,
              "Birth: text line 1 at 58 (its event at 45, wait(5), wait(10)) in 14 and 15 at rows 318.., stashed in "
              "page 2 rows 382..399 (frame %u, %u pixels)", slog_frame(&g_log, "text_line", 1), (unsigned)lit);
    }
    pdos_tl_run(&tl, at_frame(t0, 250u));
    CHECK(slog_frame(&g_log, "text_line", 2) == 250u,
          "Birth: text line 2 at 250: due T[1] = 192 ticks after S#1(4) at 45, then 4 + 9 frames (%u)",
          slog_frame(&g_log, "text_line", 2));
    pdos_mach_free(&m);
    birth_run(&m, &tl, &ses, &ctx, &g_log, t0, 12000u, 0u, 14000u);
    CHECK(!g_log.over, "Birth: the log holds every step (%d)", g_log.n);
    CHECK(pdos_birth_at_setup(&tl) && slog_count(&g_log, "picture") == 8 && slog_count(&g_log, "show_picture") == 8 &&
              slog_count(&g_log, "text_line") == (int)texts && slog_count(&g_log, "fade_out") == 9 * 16 &&
              slog_count(&g_log, "fade_in") == 8 * 16 && slog_count(&g_log, "skip") == 0 &&
              slog_count(&g_log, "building") == 0,
          "Birth: 8 pictures, %u text lines, 8 fades each way and the end's fade out, no skip, no BUILDING without a "
          "key; at the setup", (unsigned)texts);
    scenes = 0;
    for (k = 1; k <= 8; k++) {
        scenes += slog_frame(&g_log, "anim", k) != 0xFFFFFFFFu;
    }
    CHECK(scenes == 8 && slog_same_frame(&g_log, "anim") == 0,
          "Birth: every scene 1..8 animated, never twice in a frame (%d scenes)", scenes);
    f = slog_frame(&g_log, "story_end", -1);
    CHECK(f != 0xFFFFFFFFu && f < 12000u && slog_count(&g_log, "story_end") > 1,
          "Birth: the story ends at %u (wait(120) at the end of the file) and, the world not done, ends again",
          (unsigned)f);
    ok = 1;
    for (i = 0; i < 400u * 640u; i++) {
        ok &= m.page[0].px[i] == 0u;
    }
    (void)pdos_ega_regs_root(reg);
    pdos_ega_dac(&ega, reg);
    for (k = 0; k < 48; k++) {
        ok &= m.dac.v[k / 3][k % 3] == ega.v[k / 3][k % 3];
    }
    CHECK(ok && m.shown == 0u && m.cur->s == &m.page[0] && m.cur->font == 1u && tl.v.birth.f_setup > 12000u,
          "Birth's end: page 0 cleared and shown, P on it with font 1, the DAC DOS EGA's root colours (port choice), "
          "the setup at %u", (unsigned)tl.v.birth.f_setup);
    /* a key after the story, the world not done: BUILDING (the key test is the opposite of DOS's) */
    birth_run(&mk, &tk, &sk, &ck, &g_klog, t0, 13000u, 11000u, 15000u);
    CHECK(!g_klog.over && slog_count(&g_klog, "building_clear") == 1 && slog_count(&g_klog, "building") >= 30 &&
              slog_frame(&g_klog, "building", 15) != 0xFFFFFFFFu && slog_frame(&g_klog, "building", 3) != 0xFFFFFFFFu &&
              pdos_birth_at_setup(&tk),
          "Birth: a key with the story ended: states 3..5, the clear once, BUILDING in 15 and 3 until the world's end, "
          "then the setup (%d)", slog_count(&g_klog, "building"));
    /* a key with the world done: the skip at the next event */
    birth_run(&ms, &ts, &ss, &cs, &g_klog, t0, 0u, 300u, 2000u);
    CHECK(slog_count(&g_klog, "skip") == 1 && slog_count(&g_klog, "picture") < 8 && pdos_birth_at_setup(&ts),
          "Birth: a key with the world done skips at the next event, then the setup (%d pictures)",
          slog_count(&g_klog, "picture"));
    /* the post-Birth steps alone (C.8.8) on a second timeline */
    pdos_birth_bind(&tq, &ms, &ss, &cs);
    pdos_birth_post_start(&tq, at_frame(t0, 3000u));
    pdos_tl_run(&tq, at_frame(t0, 3100u));
    CHECK(tq.prog == pdos_birth_p98_prog && pdos_birth_in_post(&tq) && pdos_birth_at_setup(&tq),
          "Birth: the post-Birth steps alone reach the setup");
    pdos_set_sound_div(PDOS_SOUND_DIV);
    pdos_mach_free(&ms);
    pdos_mach_free(&mk);
    pdos_mach_free(&m);
}

/* ---- OPT-GFX-PC98-03: the setup on the PC-98 driver (docs/pc98-graphics-record.md 4.3) ------------------------- */
static PdosSetupEdit g_sedit;
static PdosInitCore g_sinit;

static int s_edit(uint16_t edit, PdosSetupEdit *out)
{
    (void)edit;
    *out = g_sedit;
    return 1;
}

static int s_init(PdosInitCore *out)
{
    *out = g_sinit;
    return 1;
}

static int s_ctl(uint16_t dlg, PdosSetupCtl *out)
{
    (void)dlg;
    memset(out, 0, sizeof *out);
    return 0;
}

/* the colour of PC-98 pixel (x, y) of page 0 */
static uint8_t q0(const PdosMach *m, int x, int y)
{
    return m->page[0].px[(size_t)y * (size_t)m->page[0].stride + (size_t)x];
}

/* PC-98 pixels of colour k in the w x h from (x, y) of page 0 */
static int q0_count(const PdosMach *m, int x, int y, int w, int h, uint8_t k)
{
    int n = 0;
    int i, j;
    for (j = y; j < y + h; j++) {
        for (i = x; i < x + w; i++) {
            n += q0(m, i, j) == k;
        }
    }
    return n;
}

static void test_setup98(void)
{
    PdosMach *m = pdos_mn();
    const PdosP98Pic *dp = pdos_p98_pic("DIFFS.PIC");
    const PdosMenuBox *b;
    PdosNameField f;
    PdosCore c;
    uint64_t t = 5000000u;
    int ok, k, x, y, bad, n, other, w;
    pdos_mach_set_p98(m, 1);
    pdos_compose_reset();
    pdos_shadow_reset();
    pdos_setup_reset();
    pdos_setup_set_query(s_ctl);
    memset(&c, 0, sizeof c);
    c.scene = PDOS_CS_BIRTH;
    c.setup_mz_result = -1;
    c.mz_sel = -1;
    c.mz_goback = -1;
    pdos_setup_handover(&c, ++t);
    ok = dp != NULL && memcmp(m->page[1].px, dp->px, PDOS_P98_PX) == 0;
    for (k = 0; ok && k < 48; k++) {
        ok = m->dac.v[k / 3][k % 3] == (uint8_t)((63u * dp->rgb4[k / 3][k % 3] + 7u) / 15u);
    }
    CHECK(pdos_setup_shown() && pdos_setup_step() == 0 && ok,
          "setup on the PC-98 driver: the difficulty page; page 1 the PC-98 DIFFS.PIC, the DAC its palette");
    if (dp == NULL) {
        pdos_mach_set_p98(m, 0);
        return;
    }

    /* the tribe page of seven civilizations (the core's 15 items: Custom. and two names a civilization) */
    c.scene = PDOS_CS_SETUP;
    c.mz_active = 1u;
    c.mz_ready = 1u;
    c.mz_kind = PDOS_MZ_SETUP;
    c.mz_sel = 1;
    c.mz_items = 15u;
    c.mz_dlg = 0x0710u;
    c.setup_step = 2u;
    pdos_setup_sync(&c, ++t, 1);
    b = pdos_ui_box(PDOS_BOX_SETUP);
    bad = 0;
    n = 0;
    for (y = 230; y < 390; y++) {
        for (x = 300; x < 620; x++) {
            int in = b != NULL && x >= 2 * b->x - 2 && x <= 2 * b->right + 2 && y >= 2 * b->y - 2 &&
                     y <= 2 * b->bottom + 2;
            if (!in) {
                n++;
                bad += q0(m, x, y) != dp->px[(size_t)(y - 30) * PDOS_P98_WIDTH + (size_t)x];
            }
        }
    }
    CHECK(pdos_setup_step() == 2 && b != NULL && n > 0 && bad == 0,
          "the tribe page of 7 civilizations: page 2's PC-98 (300, 200, 320, 160) also at (300, 230) outside the box "
          "(OVL07 03D9..0400; %d of %d differ)", bad, n);

    /* the leader name over the tribe's result screen */
    memset(&g_sedit, 0, sizeof g_sedit);
    pdos_setup_set_edit_query(s_edit);
    c.mz_active = 0u;
    c.mz_ready = 0u;
    c.text_active = 1u;
    c.setup_step = 4u;
    c.edit_wnd = 0x0794u;
    c.edit_focus = 1u;
    c.edit_events++;
    c.edit_t_us = t + 1u;
    pdos_setup_sync(&c, ++t, 1);
    memset(&f, 0, sizeof f);
    (void)pdos_setup_name_field(&f);
    w = pdos_char_width(PDOS_SETUP_FONT, ' ');
    CHECK(pdos_setup_phase() == PDOS_SP_TEXT && f.n == PDOS_NAME98_MAX && f.cur_on && f.cur_x == PDOS_NAME98_FIELD_X + 2,
          "the leader name page: a field of the PC-98's 15 cells at x 113 (OVL07 092C..0934), the cursor on");
    CHECK(q0(m, 216, 126) == PDOS_NAME98_OUTLINE && q0(m, 500, 186) == PDOS_NAME98_OUTLINE &&
              q0(m, 358, 126) == PDOS_NAME98_OUTLINE && q0(m, 500, 150) == PDOS_NAME98_OUTLINE &&
              q0(m, 217, 127) == PDOS_NAME98_BOX_COLOUR && q0(m, 499, 185) == PDOS_NAME98_BOX_COLOUR &&
              q0(m, 501, 150) == 0u && q0(m, 358, 187) == 0u,
          "the box: PC-98 (216, 126, 284, 60) in colour 13, its one-pixel outline to (500, 186) in colour 12 (OVL07 "
          "08C6..08F6), black beyond it (the result screen's x >= 300)");
    CHECK(q0(m, 226, 154) == PDOS_NAME98_FIELD_OUTLINE && q0(m, 226 + 16 * 15 + 16, 180) == PDOS_NAME98_FIELD_OUTLINE &&
              q0(m, 227, 155) == PDOS_NAME98_BOX_COLOUR && q0(m, 226 + 16 * 15 + 17, 170) == PDOS_NAME98_BOX_COLOUR,
          "the field: its PC-98 outline (226, 154, 256, 26) in colour 12 (OVL23 0234..0251)");
    n = q0_count(m, 216, 126, 285, 61, PDOS_NAME98_CURSOR);
    other = 0;
    for (y = 126; y <= 186; y++) {
        for (x = 216; x <= 500; x++) {
            uint8_t v = q0(m, x, y);
            other += v != PDOS_NAME98_BOX_COLOUR && v != PDOS_NAME98_OUTLINE && v != PDOS_NAME98_CURSOR && v != 0u;
        }
    }
    CHECK(n == 2 * w * 20 && q0_count(m, 2 * f.cur_x - 1, 158, 2 * w, 20, PDOS_NAME98_CURSOR) == n && other == 0 &&
              q0_count(m, 226, 130, 260, 20, 0u) > 0,
          "the cursor: PC-98 (x_c - 1, 158, w_c, 20) recoloured 13 -> 8 (OVL23 02C5; %d pixels); the prompt in "
          "colour 0; no other colour in the box (%d)", n, other);

    /* the introduction text (dialog 151) */
    memset(&g_sinit, 0, sizeof g_sinit);
    g_sinit.human = 1;
    g_sinit.difficulty = 3;
    snprintf(g_sinit.leader, sizeof g_sinit.leader, "%s", "Lqv");
    snprintf(g_sinit.plural, sizeof g_sinit.plural, "%s", "Pjkw");
    pdos_init_set_query(s_init);
    c.text_active = 0u;
    c.dlg_intro_text = 0x07A0u;
    pdos_setup_sync(&c, ++t, 1);
    ok = 1;
    for (x = 0; x < 9; x++) {
        uint8_t want = x == 3 || x == 4 || x == 6 ? 15u : 14u;     /* the rectangles' left edges 3, 4, 6 */
        ok &= q0(m, x, 200) == want && q0(m, 639 - x, 200) == (x == 2 || x == 3 || x == 5 ? 15u : 14u);
        ok &= q0(m, 320, x) == want && q0(m, 320, 399 - x) == (x == 2 || x == 3 || x == 5 ? 15u : 14u);
    }
    bad = 0;
    for (y = 0; y < 400; y++) {
        for (x = 0; x < 640; x++) {
            uint8_t v = q0(m, x, y);
            bad += (x < 9 || x >= 631 || y < 9 || y >= 391) && v != 14u && v != 15u;
        }
    }
    n = q0_count(m, 176, 162, 640 - 176 - 16, 400 - 162 - 16, 15u);
    other = 0;
    for (y = 0; y < 94; y++) {
        for (x = 0; x < 106; x++) {
            other += q0(m, 268 + x, 40 + y) != dp->px[(size_t)(2 * (0x23 * 3 + 6) + y) * PDOS_P98_WIDTH + 160 + x];
        }
    }
    CHECK(pdos_init_shown() && ok && bad == 0 && n > 0 && other == 0,
          "the introduction text: colour 14, three one-pixel rectangles in colour 15 at PC-98 3, 4 and 6 from each "
          "edge (root 154C:2D4A) and no tile border (%d other), the portrait at PC-98 (268, 40), white text (%d "
          "pixels) (OVL07 0837..0890; portrait %d differ)", bad, n, other);
    c.dlg_intro_text = 0u;
    c.scene = PDOS_CS_PLAY;
    pdos_setup_sync(&c, ++t, 1);
    pdos_init_set_query(NULL);
    pdos_setup_set_edit_query(NULL);
    pdos_setup_set_query(NULL);
    pdos_setup_reset();
    pdos_mach_set_p98(m, 0);
}

/* ---- OPT-GFX-PC98-04: the PC-98 map sprites as the DOS shape families (docs/pc98-graphics-record.md 4.5) ---------- */
static const PdosShape *ent98(const PdosShapeStore *s, int family, int index)
{
    uint32_t base = 0u;
    int f;
    for (f = 0; f < family; f++) {
        base += (uint32_t)pdos_shape_count(f);
    }
    return s->entry[base + (uint32_t)index];
}

static void test_shapes98(void)
{
    const PdosShapeStore *s;
    const PdosP98Pic *bp = pdos_p98_pic("BASE.PIC");
    uint32_t bad = 0u, i, px = 0u, odd = 0u, sized = 1u;
    int ok, k;
    CHECK(pdos_shapes98_open(&bad) == PDOS_D_OK && (s = pdos_shapes98_store()) != NULL,
          "PC-98 shapes: the set opens from BASE1/2.SPC and ARMY1/2.SPC (row %u)", bad);
    s = pdos_shapes98_store();
    if (s == NULL) {
        return;
    }
    CHECK(s->filled == 564u && s->nshapes == 544u,
          "PC-98 shapes: 564 entries (OVL07 18C0..21C8's tables) of 486 sprites, the 42 building icons and BASE2 "
          "181..196 (%u, %u)",
          s->filled, s->nshapes);
    CHECK(pdos_shapes98_base2(180) == NULL && pdos_shapes98_base2(197) == NULL && pdos_shapes98_base2(181) != NULL &&
              pdos_shapes98_base2(181)->w == 22u && pdos_shapes98_base2(181)->h == 22u &&
              pdos_shapes98_base2(189) != NULL && pdos_shapes98_base2(189)->w == 7u &&
              pdos_shapes98_base2(189)->h == 8u && pdos_shapes98_base2(196) != NULL &&
              pdos_shapes98_base2(196)->w == 6u && pdos_shapes98_base2(196)->h == 7u,
          "PC-98 shapes: BASE2 181..196, the portraits (44 x 44), the bulbs (14 x 16) and the discs (12 x 13 last)");
    CHECK(pdos_shapes98_building(1) != NULL && pdos_shapes98_building(21) != NULL &&
              pdos_shapes98_building(22) == NULL && pdos_shapes98_building(24) == NULL &&
              pdos_shapes98_building(25) != NULL && pdos_shapes98_building(45) != NULL &&
              pdos_shapes98_building(46) == NULL && pdos_shapes98_building(1)->w == 18u &&
              pdos_shapes98_building(1)->h == 10u,
          "PC-98 shapes: building icons 1..21 and 25..45 (OVL01 1000:693E), 18 x 10 DOS cells at 2x");
    for (i = 0u; i < s->nshapes; i++) {
        const PdosShape *o = &s->shapes[i];
        uint32_t j;
        sized &= o->k == 2u && o->w > 0u && o->h > 0u;
        for (j = 0u; j < 4u * o->w * o->h; j++) {
            px += o->px[j] != 0u;
            odd += o->px[j] != 0u && (o->px[j] < PDOS_P98_MAP_DAC || o->px[j] > PDOS_P98_MAP_DAC + 15u);
        }
    }
    CHECK(sized && px > 0u && odd == 0u,
          "PC-98 shapes: k = 2 at full resolution, every colour 0 or 16..31 (%u pixels, %u outside)", px, odd);
    ok = 1;
    for (k = 0; k < 160; k++) {
        const PdosShape *o = ent98(s, PDOS_SH_TERRAIN, k);
        ok &= o != NULL && o->w == 16u && o->h == 16u;
    }
    CHECK(ok && ent98(s, PDOS_SH_TERRAIN, 16 + 5) == ent98(s, PDOS_SH_TERRAIN, 16 + 1) &&
              ent98(s, PDOS_SH_TERRAIN, 5) != ent98(s, PDOS_SH_TERRAIN, 1) &&
              ent98(s, PDOS_SH_TERRAIN, 160) == NULL,
          "PC-98 shapes: terrain rows 0..9 of 32 x 32 sprites, Plains' m 5 the copy of m 1, Desert's its own, no row 10");
    CHECK(ent98(s, PDOS_SH_RIVER, 16 + 3) == ent98(s, PDOS_SH_RIVER, 3) && ent98(s, PDOS_SH_RIVER, 0) != NULL &&
              ent98(s, PDOS_SH_CITYTILE, 0) == ent98(s, PDOS_SH_ICON, 3) &&
              ent98(s, PDOS_SH_GRASS, 0) == ent98(s, PDOS_SH_ICON, 15),
          "PC-98 shapes: 7EF4 = 7ED4 (entry 0 the land base), CITYTILE icon 3, GRASS icon 15 (1CB9, 1EB9, 1EC0)");
    CHECK(ent98(s, PDOS_SH_ICON, 64 + 3) != NULL && ent98(s, PDOS_SH_ICON, 64) == NULL &&
              ent98(s, PDOS_SH_ICON, 7) == NULL && ent98(s, PDOS_SH_ICON, 64 + 32 * 7 + 27) != NULL &&
              ent98(s, PDOS_SH_ICON, 64 + 32 + 27) != ent98(s, PDOS_SH_ICON, 64 + 64 + 27) &&
              ent98(s, PDOS_SH_REPORT, 0) == NULL && ent98(s, PDOS_SH_TORCH, 0) == NULL,
          "PC-98 shapes: the barbarians' nine units only, no icon 7, civ 7's last unit (ARMY2 118), each civ its own "
          "sprites, no report portrait or torch");
    pdos_ega_select(1);
    CHECK(pdos_shape(PDOS_SH_TERRAIN, 3) == ent98(s, PDOS_SH_TERRAIN, 3) &&
              pdos_shape(PDOS_SH_ICON, 64) != NULL && pdos_shape(PDOS_SH_ICON, 64) != ent98(s, PDOS_SH_ICON, 64) &&
              pdos_shape(PDOS_SH_ICON, 64)->k != 2u,
          "PC-98 shapes: pdos_shape answers from the set, and from the EGA set where it holds none");
    ok = bp != NULL;
    pdos_ega_set_p98(ok ? bp->rgb4 : NULL);
    for (k = 0; ok && k < 48; k++) {
        ok = pdos_ma()->dac.v[PDOS_P98_MAP_DAC + (uint32_t)(k / 3)][k % 3] ==
             (uint8_t)((63u * bp->rgb4[k / 3][k % 3] + 7u) / 15u);
    }
    CHECK(ok, "PC-98 shapes: the A machine's entries 16..31 take BASE.PIC's palette");
    pdos_ega_set_p98(NULL);
    CHECK(pdos_ma()->dac.v[PDOS_P98_MAP_DAC + 13u][0] == 0u, "PC-98 shapes: without it entries 16..31 are black");
    pdos_ega_select(0);
    pdos_shapes98_close();
    CHECK(pdos_shapes98_store() == NULL && pdos_shape(PDOS_SH_TERRAIN, 3) != ent98(s, PDOS_SH_TERRAIN, 3),
          "PC-98 shapes: closed, pdos_shape is DOS's again");
}

/* the sprite's size (0 x 0: the file missing or the index out of range) */
static int spr98_ok(const PdosCv98Spr *s)
{
    PdosP98Spc spc;
    uint32_t n = 0u;
    uint16_t w = 0u, h = 0u;
    const uint8_t *p = s->file != NULL ? pdos_p98_file(s->file, &n) : NULL;
    if (p == NULL || pdos_p98_spc_open(p, n, &spc) != PDOS_D_OK) {
        return 0;
    }
    pdos_p98_spc_size(&spc, (uint32_t)(uint16_t)s->index, &w, &h);
    return w > 0u && h > 0u;
}

static void test_cityview98(void)
{
    static const struct {
        const char *name;
        uint16_t count;
    } files[] = {{"CITYPIX1.SPC", 52u}, {"CITYPIX2.SPC", 24u}, {"CITYPIX3.SPC", 24u}, {"WONDERS1.SPC", 8u},
                 {"WONDERS2.SPC", 14u}, {"POP.SPC", 18u},      {"INVADERS.SPC", 10u}, {"INVADER2.SPC", 10u},
                 {"INVADER3.SPC", 10u}, {"RIOT.SPC", 10u},     {"RIOT2.SPC", 10u},    {"LOVE1.SPC", 5u},
                 {"LOVE1B.SPC", 5u},    {"LOVE2.SPC", 5u},     {"LOVE2B.SPC", 5u},    {"SETTLERS.SPC", 4u}};
    static const int ids[7] = {0xD10, 0xD11, 0xD12, 0xD0E, 0xD0F, 0xD0C, 0xD0D};
    PdosCvCell c;
    PdosCv98Spr s;
    unsigned i;
    int k, bad = 0, named = 0;
    const PdosP98Pic *hill = pdos_p98_pic("HILL.PIC");
    CHECK(hill != NULL && hill->rgb4[15][0] == 15u && hill->rgb4[0][0] == 0u,
          "PC-98 city view: HILL.PIC decodes, its palette 0 black and 15 white");
    for (i = 0u; i < sizeof files / sizeof files[0]; i++) {
        PdosP98Spc spc;
        uint32_t n = 0u;
        const uint8_t *p = pdos_p98_file(files[i].name, &n);
        CHECK(p != NULL && pdos_p98_spc_open(p, n, &spc) == PDOS_D_OK && spc.count == files[i].count,
              "PC-98 city view: %s opens with %u sprites", files[i].name, files[i].count);
    }
    memset(&c, 0, sizeof c);
    for (k = 0; k < 16; k++) {                       /* roads, both sets */
        c.kind = PDOS_CV_ROAD;
        c.slot = (int16_t)k;
        named += 2;
        bad += !(pdos_cv98_cell(&c, 0, 0, &s) && spr98_ok(&s));
        bad += !(pdos_cv98_cell(&c, 0, 1, &s) && spr98_ok(&s));
    }
    for (k = 0; k < 32; k++) {                       /* houses (b 0..7, a 0..3), both building sets */
        c.kind = PDOS_CV_HOUSE;
        c.slot = (int16_t)k;
        named += 2;
        bad += !(pdos_cv98_cell(&c, 0, 0, &s) && spr98_ok(&s));
        bad += !(pdos_cv98_cell(&c, 1, 0, &s) && spr98_ok(&s));
    }
    for (k = 1; k < PDOS_CV_WONDERS; k++) {
        named++;
        bad += !(pdos_cv98_wonder(k, &s) && spr98_ok(&s));
    }
    for (k = 0; k < 7 * 10; k++) {
        named++;
        bad += !(pdos_cv98_anim_sprite(ids[k / 10], k % 10, &s) && spr98_ok(&s));
    }
    for (k = 0; k < 9; k++) {                        /* the citizens' cells in both POP sets */
        s.file = "POP.SPC";
        s.index = (int16_t)k;
        named++;
        bad += !spr98_ok(&s);
        s.index = (int16_t)(k + 9);
        named++;
        bad += !spr98_ok(&s);
    }
    CHECK(bad == 0, "PC-98 city view: every sprite the rules name is in its file (%d of %d missing)", bad, named);
}

/* OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.11): the Civilopedia's pages with the PC-98 files and the DOS
 * tables (no emulated memory: the human 0): each category's palette, the picture's cell from its PC-98 picture;
 * every page written to <out> as pedia98-<category>-<page>.bmp for a look */
static const char *g_out = ".";

static uint32_t no_read(uint32_t vptr, void *dst, uint32_t n)
{
    (void)vptr;
    (void)dst;
    (void)n;
    return 0u;
}

static void pedia98_bmp(const PdosMach *m, const char *name)
{
    char path[1100];
    uint8_t rgb[768];
    pdos_dac_to_rgb8(&m->dac, rgb);
    snprintf(path, sizeof path, "%s\\pedia98-%s.bmp", g_out, name);
    if (m->page[0].stride == m->page[0].w) {
        (void)hh_write_bmp(path, m->page[0].px, (int)m->page[0].w, (int)m->page[0].h, rgb);
    }
}

/* the page of (cat, item): base, A (when shown) and B written; 1 when the DAC's 0..15 hold pal's palette */
static int pedia98_page(PdosMach *m, int cat, int item, const char *name, const char *pal)
{
    static PdosPediaData d;
    static PdosPediaPage pg;
    char nm[64];
    PdosRand r;
    uint8_t iface[48];
    uint8_t rgb4[16][3];
    const PdosP98Pic *q = pdos_p98_pic(pal);
    int same;
    memset(iface, 0, sizeof iface);
    pdos_fx_rand(&r, "border", 0u);
    (void)pdos_pedia_data(&d, cat == 0 ? item : -1);
    pdos_pedia_page_base(m, &d, cat, item, 0, 1, iface, &r, &pg);
    pdos_p98_rgb4_of_dac(&m->dac, rgb4);
    same = q != NULL && memcmp(rgb4, q->rgb4, sizeof rgb4) == 0;
    if (pdos_pedia_page_a(m, &pg)) {
        snprintf(nm, sizeof nm, "%s-a", name);
        pedia98_bmp(m, nm);
    }
    pdos_pedia_page_b(m, &d, &pg);
    snprintf(nm, sizeof nm, "%s-b", name);
    pedia98_bmp(m, nm);
    return same;
}

/* the page's pixel at the cell's (40, 40) is the PC-98 picture's */
static int pedia98_cell(const PdosMach *m, int cat, int item, int table)
{
    uint32_t len = 0u;
    const uint8_t *tab = pdos_table(table, &len);
    PdosPediaCell c;
    const PdosP98Pic *q;
    if (!pdos_pedia_cell_rect98(cat, pdos_pedia_cell(tab, len, item), &c) || (q = pdos_p98_pic(c.name98)) == NULL) {
        return 0;
    }
    return m->page[0].px[(size_t)(c.dy + 40) * (size_t)m->page[0].stride + (size_t)(c.dx + 40)] ==
           q->px[(size_t)(c.sy + 40) * PDOS_P98_WIDTH + (size_t)(c.sx + 40)];
}

static void test_pedia98(void)
{
    static PdosMach m;
    PdosPediaQ q;
    uint32_t len = 0u;
    const uint8_t *adv = pdos_table(PDOS_T_ICONPG_ADVANCE, &len);
    const uint8_t *unit = pdos_table(PDOS_T_ICONPG_UNIT, &len);
    const uint8_t *terr = pdos_table(PDOS_T_ICONPG_TERRAIN, &len);
    int a = adv != NULL ? (int)(int8_t)adv[4] : 0;
    int u = unit != NULL ? (int)(int8_t)unit[2] : 0;
    int t = terr != NULL ? (int)(int8_t)terr[1] : 0;
    memset(&q, 0, sizeof q);
    q.read = no_read;
    pdos_pedia_set_query(&q);
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    CHECK(pedia98_page(&m, 0, a, "advance", "ICONPG1.PIC"), "PC-98 Civilopedia: an advance in ICONPG1.PIC's palette");
    CHECK(pedia98_page(&m, 2, u, "unit", "ICONPGA.PIC") && pedia98_cell(&m, 2, u, PDOS_T_ICONPG_UNIT),
          "PC-98 Civilopedia: a unit in ICONPGA.PIC's palette, its cell from the PC-98 picture");
    CHECK(pedia98_page(&m, 3, t, "terrain", "ICONPGT1.PIC") && pedia98_cell(&m, 3, t, PDOS_T_ICONPG_TERRAIN),
          "PC-98 Civilopedia: a terrain in ICONPGT1.PIC's palette, its cell");
    CHECK(pedia98_page(&m, 1, 5, "improvement", "HILL.PIC"), "PC-98 Civilopedia: an improvement in HILL.PIC's palette");
    CHECK(pedia98_page(&m, 4, 0, "concept", "ICONPG1.PIC"), "PC-98 Civilopedia: a concept in ICONPG1.PIC's palette");
    {
        static PdosPediaData d;
        static PdosPediaIdx ix;
        const PdosP98Pic *base = pdos_p98_pic("BASE.PIC");
        (void)pdos_pedia_data(&d, -1);
        pdos_pedia_index_build98(&d, -1, 0, &ix);
        if (base != NULL) {
            pdos_p98_dac(&m.dac, base);
        }
        pdos_pedia_index_draw(&m, &d, &ix);
        pedia98_bmp(&m, "index");
        CHECK(ix.n == 66 && ix.more, "PC-98 Civilopedia: the complete index's first page holds 66 entries, MORE");
    }
    pdos_mach_free(&m);
    pdos_pedia_set_query(NULL);
    pdos_pedia_reset();
}

/* OPT-GFX-PC98-05 (docs/pc98-graphics-record.md 4.12): the leader screen with the PC-98 files and the DOS tables:
 * BACK's palette in 0..15 and 16..31, the body and a figure from their sprite files, a frame; written to <out> as
 * leader98-<tribe>.bmp */
static int leader98_screen(PdosMach *m, int tribe, int dos_portrait, const char *name)
{
    PdosLeaderScene sc;
    char g[16], b[16], k[16], a[16];
    const PdosP98Pic *back;
    uint8_t rgb4[16][3];
    uint8_t rgb[768];
    char path[1100];
    int p = pdos_leader_portrait98(tribe, dos_portrait);
    int last = -1;
    int ok;
    sc.civ = 3;
    sc.tribe = (int16_t)tribe;
    sc.portrait = (int16_t)dos_portrait;
    sc.style = 0;
    sc.rank = 7;
    if (!pdos_leader_files98(p, g, b, k, a) || (back = pdos_p98_pic(b)) == NULL || !pdos_leader_compose(m, &sc)) {
        return 0;
    }
    pdos_p98_rgb4_of_dac(&m->dac, rgb4);
    ok = memcmp(rgb4, back->rgb4, sizeof rgb4) == 0 && memcmp(m->dac.v[0], m->dac.v[16], 48u) == 0;
    pdos_leader_frame(m, &sc, 2, 9, 1, &last);
    ok = ok && last == 1;
    pdos_dac_to_rgb8(&m->dac, rgb);
    snprintf(path, sizeof path, "%s\\leader98-%s.bmp", g_out, name);
    if (m->page[0].stride == m->page[0].w) {
        (void)hh_write_bmp(path, m->page[0].px, (int)m->page[0].w, (int)m->page[0].h, rgb);
    }
    return ok;
}

static void test_leader98(void)
{
    static PdosMach m;
    const uint8_t *kb;
    uint32_t len = 0u;
    PdosP98Spc king;
    uint16_t w = 0u, h = 0u;
    const PdosLeaderDiag *d;
    pdos_leader_set_query(NULL);
    pdos_leader_reset();
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    d = pdos_leader_diag();
    CHECK(leader98_screen(&m, 3, 12, "frederick"),
          "PC-98 leader: Frederick in BACK1M's palette (0..15 and 16..31), a frame drawn");
    kb = pdos_p98_file("KING12.SPC", &len);
    if (kb != NULL && pdos_p98_spc_open(kb, len, &king) == PDOS_D_OK) {
        pdos_p98_spc_size(&king, 0u, &w, &h);
    }
    CHECK(w == 278u && h == 254u && d->composed == 1u && d->figures == 4u && d->attendants == 4u && d->faces == 2u &&
              d->pic_missing == 0u && d->frame_bad == 0u,
          "the body 278 x 254, four figures (rank 7), four attendant frames, two expression halves (%u %u %u %u)",
          (unsigned)d->figures, (unsigned)d->attendants, (unsigned)d->faces, (unsigned)d->pic_missing);
    CHECK(leader98_screen(&m, 10, 3, "tribe10") && leader98_screen(&m, 5, 4, "lincoln") &&
              leader98_screen(&m, 1, 10, "caesar") && leader98_screen(&m, 9, 8, "stalin") &&
              leader98_screen(&m, 15, 5, "genghis") && leader98_screen(&m, 2, 7, "hammurabi") &&
              leader98_screen(&m, 14, 0, "elizabeth"),
          "PC-98 leader: the seven courts (3M, 2M, 2A, 3A, 0A, 1A, 1M) compose");
    pdos_mach_free(&m);
    pdos_leader_reset();
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.13): the palace with the PC-98 files: the human (civ 1) of tribe
 * g_pal_tribe; each culture's palace of a state composed on page 1, the prompt, the labels and the preview on page 0;
 * written to <out> as palace98-<name>.bmp */
static int g_pal_tribe;

static uint32_t pal_read(uint32_t vptr, void *dst, uint32_t n)
{
    uint8_t *b = (uint8_t *)dst;
    uint16_t v;
    if (n != 2u) {
        return 0u;
    }
    if (vptr == 0x12D84300u) {                      /* g_humanPlayer */
        v = 1u;
    } else if (vptr == 0x12D84454u + 2u) {          /* g_playerCivId[1] */
        v = (uint16_t)g_pal_tribe;
    } else {
        return 0u;
    }
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
    return 2u;
}

static void palace98_bmp(const PdosMach *m, int page, const char *name)
{
    char path[1100];
    uint8_t rgb[768];
    pdos_dac_to_rgb8(&m->dac, rgb);
    snprintf(path, sizeof path, "%s\\palace98-%s.bmp", g_out, name);
    if (m->page[page].stride == m->page[page].w) {
        (void)hh_write_bmp(path, m->page[page].px, (int)m->page[page].w, (int)m->page[page].h, rgb);
    }
}

/* the palace of tribe, levels lv[0..11] composed and written; 1 when composed with every piece present */
static int palace98_one(PdosMach *m, int tribe, const int16_t lv[12], const char *name)
{
    PdosPalaceState st;
    char a[16], b[16], c[16];
    const PdosPalaceDiag *d = pdos_palace_diag();
    uint32_t none0 = d->piece_none, miss0 = d->pic_missing, pieces0 = d->pieces;
    int i, ok;
    g_pal_tribe = tribe;
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        st.level[i] = lv[i];
        st.variant[i] = 0;
    }
    ok = pdos_palace_compose(m, &st, 0);
    if (pdos_palace_files98(pdos_palace_culture98(tribe), a, b, c) && pdos_p98_pic(c) != NULL) {
        pdos_p98_dac(&m->dac, pdos_p98_pic(c));
    }
    palace98_bmp(m, 1, name);
    return ok && d->piece_none == none0 && d->pic_missing == miss0 && d->pieces > pieces0;
}

static void test_palace98(void)
{
    static PdosMach m;
    static const int16_t full[12] = {-1, 1, 2, 3, 3, 3, 2, 1, -1, 2, 3, 3};
    static const int16_t small[12] = {-1, -1, -1, 0, 0, 0, -1, -1, -1, 0, 0, 0};
    static const int16_t mid[12] = {-1, -1, 1, 2, 2, 1, 0, -1, -1, 1, 1, 0};
    static const int16_t top[12] = {-1, 4, 4, 4, 4, 4, 4, 4, -1, 3, 3, 3};
    PdosPalaceQ q;
    PdosPalaceState st;
    int i;
    memset(&q, 0, sizeof q);
    q.read = pal_read;
    pdos_palace_set_query(&q);
    pdos_palace_reset();
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    CHECK(palace98_one(&m, 3, full, "e-full") && palace98_one(&m, 1, full, "g-full") &&
              palace98_one(&m, 2, full, "a-full") && palace98_one(&m, 13, full, "j-full"),
          "PC-98 palace: the four cultures' palaces of every section at levels 1..3 with the gardens and the strip");
    CHECK(palace98_one(&m, 14, small, "e-small") && palace98_one(&m, 4, mid, "g-mid") &&
              palace98_one(&m, 10, top, "j-top"),
          "PC-98 palace: the first palace, a middle one, the core's level 4 drawn as 3");
    for (i = 0; i < PDOS_PALACE_SECTIONS; i++) {
        st.level[i] = mid[i];
        st.variant[i] = 0;
    }
    g_pal_tribe = 4;
    (void)pdos_palace_compose(&m, &st, 0);
    for (i = 0; i < m.page[0].h; i++) {
        memcpy(m.page[0].px + (size_t)i * (size_t)m.page[0].stride, m.page[1].px + (size_t)i * (size_t)m.page[1].stride,
               (size_t)m.page[0].w);
    }
    pdos_p98_dac(&m.dac, pdos_p98_pic("GCASTLE.PIC"));
    pdos_palace_prompt(&m);
    pdos_palace_label(&m, (const uint8_t *)"2", 60, 144, 14u);
    pdos_palace_label(&m, (const uint8_t *)"B", 160, 160, 14u);
    palace98_bmp(&m, 0, "g-prompt");
    CHECK(pdos_palace_diag()->prompts == 1u && pdos_palace_diag()->pic_missing == 0u,
          "PC-98 palace: the prompt in the palace's words, the labels at the PC-98's places");
    CHECK(pdos_palace_preview(&m, &st, 6) == 1 && pdos_palace_diag()->previews == 1u,
          "PC-98 palace: the style choice's preview of section 6 (a wing pair)");
    palace98_bmp(&m, 0, "g-preview");
    CHECK(pdos_palace_preview(&m, &st, 4) == 1 && pdos_palace_preview(&m, &st, 7) == 1, "the centre's, the right end's");
    palace98_bmp(&m, 0, "g-preview7");
    pdos_mach_free(&m);
    pdos_palace_set_query(NULL);
    pdos_palace_reset();
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.14): New Cabinet on the PC-98 driver's machine: the newspaper's
 * strip without its edge, the lower half with the PC-98's advisors (BASE2 181..184) centred in DOS's cells, in
 * BASE.PIC's palette; written to <out> as cabinet98.bmp */
static void test_cabinet98(void)
{
    static PdosMach m;
    static const uint8_t titles[4][40] = {"Defense Minister:", "Domestic Advisor:", "Foreign Minister:",
                                          "Science Advisor:"};
    const PdosP98Pic *base = pdos_p98_pic("BASE.PIC");
    const PdosShape *sh;
    uint32_t before = pdos_news_diag()->cabinet98_portraits, bad = 0u;
    PdosNews n;
    PdosPort p;
    char path[1100];
    uint8_t rgb[768];
    int x, y, sx = -1, sy = -1, ok;
    CHECK(pdos_shapes98_open(&bad) == PDOS_D_OK, "PC-98 New Cabinet: the shape set opens (row %u)", bad);
    sh = pdos_shapes98_base2(PDOS_NEWS_CABINET98_SPRITE);
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    memset(m.page[0].px, 9, (size_t)m.page[0].stride * (size_t)m.page[0].h);
    memset(&n, 0, sizeof n);
    n.cabinet = 1u;
    (void)snprintf((char *)n.headline, sizeof n.headline, "Romans adopt\nnew government!");
    (void)snprintf((char *)n.name, sizeof n.name, "THE ROMAN TIMES");
    (void)snprintf((char *)n.tag, sizeof n.tag, "FINAL");
    (void)snprintf((char *)n.price, sizeof n.price, "10 cents");
    (void)snprintf((char *)n.date, sizeof n.date, "1250 AD");
    (void)snprintf((char *)n.slogan, sizeof n.slogan, "All the news that fits");
    p = *pdos_mach_port(&m, 0);
    (void)pdos_news_draw(&p, &n, NULL, NULL);
    pdos_news_cabinet(&m, NULL, (const uint8_t *)"New Cabinet:", titles);
    if (base != NULL) {
        pdos_p98_dac(&m.dac, base);
    }
    pdos_dac_to_rgb8(&m.dac, rgb);
    snprintf(path, sizeof path, "%s\\cabinet98.bmp", g_out);
    if (m.page[0].stride == m.page[0].w) {
        (void)hh_write_bmp(path, m.page[0].px, (int)m.page[0].w, (int)m.page[0].h, rgb);
    }
    CHECK(pdos_news_diag()->cabinet98_portraits == before + 4u, "PC-98 New Cabinet: the four PC-98 advisors drawn");
    ok = sh != NULL && sh->k == 2u && sh->w == 22u && sh->h == 22u;
    for (y = 0; ok && sy < 0 && y < 2 * (int)sh->h; y++) {
        for (x = 0; sx < 0 && x < 2 * (int)sh->w; x++) {
            if (sh->px[(size_t)y * 2u * sh->w + (size_t)x] != 0u) {
                sx = x;
                sy = y;
            }
        }
    }
    CHECK(ok && sx >= 0 &&
              m.page[0].px[(size_t)(2 * (118 + 19) + sy) * (size_t)m.page[0].stride + (size_t)(2 * (20 + 9) + sx)] ==
                  (sh->px[(size_t)sy * 2u * sh->w + (size_t)sx] & 15u) &&
              m.page[0].px[(size_t)399 * (size_t)m.page[0].stride + 600u] == 15u &&
              m.page[0].px[(size_t)194 * (size_t)m.page[0].stride + 600u] == 0u,
          "PC-98 New Cabinet: BASE2 181 (44 x 44) at PC-98 pixel (58, 274), the lower half white to row 399, the "
          "strip's line at 194");
    pdos_mach_free(&m);
    pdos_shapes98_close();
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.16): the discovery on the PC-98 driver's machine: DISCOVR<n>.PIC
 * with its palette, the text box, the cell of advance cell `cell` from the PC-98's ICONPG<n>.PIC; written to <out> as
 * disc98-<name>.bmp; 1 when the PC-98's pixels are there */
static int disc98_page(PdosMach *m, int two, int cell, const char *name)
{
    const PdosPic *disc = pdos_pic(pdos_file_id(two ? "DISCOVR2.PIC" : "DISCOVR1.PIC"));
    const PdosP98Pic *q = pdos_p98_pic(two ? "DISCOVR2.PIC" : "DISCOVR1.PIC");
    const PdosP98Pic *qc;
    PdosNewsCell c;
    char path[1100];
    uint8_t rgb[768], want[16][3];
    int ok;
    memset(&c, 0, sizeof c);
    ok = disc != NULL && q != NULL && pdos_news_cell_rect(cell, PDOS_DISC_CX, (int16_t)(two ? 87 : 96), &c);
    qc = ok ? pdos_p98_pic_for(pdos_pic(c.file)) : NULL;
    if (!ok || qc == NULL) {
        return 0;
    }
    (void)pdos_news_disc_page(m, disc, two, (const uint8_t *)"Roman wise men discover\nthe secret of\nBronze Working!",
                              pdos_pic(c.file), &c);
    pdos_dac_to_rgb8(&m->dac, rgb);
    snprintf(path, sizeof path, "%s\\disc98-%s.bmp", g_out, name);
    if (m->page[0].stride == m->page[0].w) {
        (void)hh_write_bmp(path, m->page[0].px, (int)m->page[0].w, (int)m->page[0].h, rgb);
    }
    pdos_p98_rgb4_of_dac(&m->dac, want);
    /* DOS's rectangle doubled at DOS's place doubled (narrowed and centred as O8:16F7 for the third column) */
    return memcmp(want, q->rgb4, sizeof want) == 0 &&
           m->page[0].px[(size_t)(2 * c.dy + 60) * (size_t)m->page[0].stride +
                         (size_t)(2 * c.dx + 100)] ==
               qc->px[(size_t)(2 * c.sy + 60) * PDOS_P98_WIDTH + (size_t)(2 * c.sx + 100)] &&
           m->page[0].px[(size_t)390 * (size_t)m->page[0].stride + 10u] == q->px[(size_t)390 * PDOS_P98_WIDTH + 10u];
}

static void test_disc98(void)
{
    static PdosMach m;
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    CHECK(disc98_page(&m, 0, 5, "1"),
          "PC-98 discovery: DISCOVR1.PIC with its palette, a third-column cell narrowed and centred at y 124");
    CHECK(disc98_page(&m, 1, 40, "2"), "PC-98 discovery: DISCOVR2.PIC with its palette, the cell at (238, 106)");
    pdos_mach_free(&m);
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.17): the spaceship screen as OVL18 0196 draws it on the PC-98
 * driver's machine (DOS's layout doubled, a made-up ship): D:4B5C's palette, the bar and panel in civ 1's D:1A2A
 * colour, the one-pixel lines, DOCKER.SPC's sprites at DOS's places doubled, an unconnected frame, the mass, LAUNCH and
 * the stars; written to <out> as space98-ship.bmp */
static void test_space98(void)
{
    /* DOCKER.SPC's sizes as the file holds them (P98 pixels; DOS's 16 x 16, 32 x 16 and 32 x 32 doubled, give or take
       a row or column) */
    static const uint16_t sw[PDOS_SPACE_PARTS] = {32u, 32u, 32u, 60u, 33u, 64u, 64u, 64u, 64u, 64u};
    static const uint16_t sh[PDOS_SPACE_PARTS] = {32u, 32u, 32u, 33u, 33u, 65u, 65u, 65u, 65u, 65u};
    /* the made-up ship: type, column, row */
    static const int ship[][3] = {
        {6, 2, 2}, {7, 4, 2}, {8, 6, 2}, {9, 8, 2}, {0, 2, 4}, {1, 3, 4}, {2, 4, 4}, {0, 5, 4}, {1, 6, 4}, {2, 7, 4},
        {0, 8, 4}, {1, 9, 4}, {3, 2, 5}, {3, 4, 5}, {3, 6, 5}, {3, 8, 5}, {4, 2, 6}, {4, 3, 6}, {4, 4, 6}, {4, 5, 6},
        {4, 6, 6}, {4, 7, 6}, {4, 8, 6}, {4, 9, 6}, {4, 3, 9},
    };
    static const char *const stats[][2] = {
        {"Population:", "0"},       {"120,000", "0"},     {"Support: 100%", "0"}, {"Energy: 80%", "12"},
        {"", ""},                   {"Mass:", "0"},       {"2,900 tons", "0"},    {"Fuel: 100%", "0"},
        {"Flight time:", "0"},      {"15.9 years", "0"},  {"", ""},               {"Probability of", "0"},
        {"success:", "0"},          {"--- 80% ---", "0"},
    };
    static PdosMach m;
    PdosSpaceStars st;
    PdosRand r;
    PdosPort p;
    PdosP98Spc spc;
    uint8_t pal[16][3], rgb[768];
    const uint8_t *b;
    uint32_t len = 0u;
    char path[1100];
    int i, bad = 0, drawn = 0, nonzero = 0, x, y;
    b = pdos_p98_file("DOCKER.SPC", &len);
    CHECK(b != NULL && pdos_p98_spc_open(b, len, &spc) == PDOS_D_OK && spc.count == PDOS_SPACE_PARTS,
          "PC-98 spaceship: DOCKER.SPC opens with 10 sprites (%u bytes)", len);
    if (b == NULL || pdos_p98_spc_open(b, len, &spc) != PDOS_D_OK) {
        return;
    }
    for (i = 0; i < PDOS_SPACE_PARTS; i++) {
        uint16_t w = 0u, h = 0u;
        pdos_p98_spc_size(&spc, (uint32_t)i, &w, &h);
        bad += w != sw[i] || h != sh[i];
    }
    CHECK(bad == 0, "PC-98 spaceship: the sprites' sizes (0..2 32 x 32, 3 60 x 33, 4 33 x 33, 5..9 64 x 65)");
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    for (i = 0; i < 16; i++) {
        pdos_space_pal98(i, pal[i]);
    }
    pdos_p98_dac_rgb4(&m.dac, (const uint8_t(*)[3])pal);
    p = *pdos_mach_port(&m, 0);
    p.font = 1u;
    pdos_fill_rect(&p, 0, 0, 320, 200, 0u);                                  /* OVL18 0196: FillRect black */
    pdos_fill_rect(&p, 0, 0, 320, 8, pdos_space_civ_colour98(1));            /* the bar, D:1A2A[1] */
    pdos_text_centred(&p, (const uint8_t *)"Babylonian SpaceShip: B.S.S. Hammurabi", 160, 1, 0u);
    bad = 0;
    for (i = 0; i < (int)(sizeof ship / sizeof ship[0]); i++) {
        int16_t dx, dy;
        pdos_space_cell_xy(ship[i][1], ship[i][2], &dx, &dy);
        bad += !pdos_space_shape98(&p, ship[i][0], dx, dy);
    }
    pdos_space_frame98(&p, 3, 9, 1, 1);                                      /* the last part unconnected */
    bad += !pdos_space_shape98(&p, PDOS_SPACE_MASS_PART, 152, 88);           /* the mass at (304, 176) */
    pdos_fill_rect(&p, 240, 8, 80, 192, pdos_space_civ_colour98(1));         /* the panel */
    pdos_p98_fill(&p, 0, 16, 1, 384, pdos_space_civ_colour98(1));            /* the lines, one pixel wide */
    pdos_p98_fill(&p, 0, 399, 481, 1, pdos_space_civ_colour98(1));
    for (i = 0; i < (int)(sizeof stats / sizeof stats[0]); i++) {
        if (stats[i][0][0] != '\0') {
            (void)pdos_text_t(&p, (const uint8_t *)stats[i][0], 242, (int16_t)(16 + 8 * i),
                              (uint16_t)atoi(stats[i][1]));
        }
    }
    pdos_space_launch_label98(&p);
    memset(&st, 0, sizeof st);
    pdos_srand(&r, 77u);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        st.x[i] = (uint8_t)(1 + pdos_random(&r, 0xEE));
        st.y[i] = (uint8_t)(8 + pdos_random(&r, 0xC0));
    }
    pdos_space_stars_step(&st, &p, &r);
    for (i = 0; i < PDOS_SPACE_STARS; i++) {
        drawn += st.drawn[i] != 0u;
    }
    pdos_dac_to_rgb8(&m.dac, rgb);
    snprintf(path, sizeof path, "%s\\space98-ship.bmp", g_out);
    if (m.page[0].stride == m.page[0].w) {
        (void)hh_write_bmp(path, m.page[0].px, (int)m.page[0].w, (int)m.page[0].h, rgb);
    }
    CHECK(bad == 0, "PC-98 spaceship: every part and the mass drawn from DOCKER.SPC");
    /* each part's sprite pixels inside its place: a 2-cell part (6..9) spans (2x .. 2x + 63, 2y .. 2y + 64) */
    for (y = 2 * 40; y < 2 * 40 + 65; y++) {
        for (x = 2 * 16; x < 2 * 16 + 64; x++) {
            nonzero += m.page[0].px[(size_t)y * (size_t)m.page[0].stride + (size_t)x] != 0u;
        }
    }
    CHECK(nonzero > 0 && m.page[0].px[(size_t)399 * (size_t)m.page[0].stride + 480u] == 13u &&
              m.page[0].px[(size_t)398 * (size_t)m.page[0].stride + 240u] != 13u &&
              m.page[0].px[(size_t)376 * (size_t)m.page[0].stride + 484u] == 0u && drawn > 0,
          "PC-98 spaceship: part 6 at (32, 80), the bottom line one pixel at 399, LAUNCH's frame, the stars (%d)",
          drawn);
    pdos_mach_free(&m);
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.19): page 0 with the DAC to <out>\end98-<name>.bmp */
static void end98_bmp(const PdosMach *m, const char *name)
{
    uint8_t rgb[768];
    char path[1100];
    pdos_dac_to_rgb8(&m->dac, rgb);
    snprintf(path, sizeof path, "%s\\end98-%s.bmp", g_out, name);
    if (m->page[0].stride == m->page[0].w) {
        (void)hh_write_bmp(path, m->page[0].px, (int)m->page[0].w, (int)m->page[0].h, rgb);
    }
}

static PdosFameEntry end98_fame(int16_t score, int16_t diff, int16_t year, int16_t pop, const char *ldr,
                                const char *civ)
{
    PdosFameEntry e;
    memset(&e, 0, sizeof e);
    e.score = score;
    e.difficulty = diff;
    e.year = year;
    e.population = pop;
    memcpy(e.leader, ldr, strlen(ldr) < PDOS_FAME_NAME ? strlen(ldr) : PDOS_FAME_NAME);
    memcpy(e.civ, civ, strlen(civ) < PDOS_FAME_NAME ? strlen(civ) : PDOS_FAME_NAME);
    return e;
}

/* OPT-GFX-PC98-06: the endings' PC-98 files and screens.  SLAM1.PIC (640 x 400, its greys: entry 7 888, 15 0f0,
 * made fff by the leader screen: OVL11 11C9..11D3), SLAM2.SPC (14 trophies), a conquered leader (victim 1, portrait
 * 5: sprite 4 at (566, 96) on page 2, then page 0), the conqueror's final lines and the Hall of Fame; written as
 * end98-*.bmp */
static void test_end98(void)
{
    static PdosMach m;
    const PdosP98Pic *slam1 = pdos_p98_pic("SLAM1.PIC");
    PdosP98Spc spc;
    PdosFameEntry fe[PDOS_FAME_ENTRIES];
    uint8_t pal[16][3], now[16][3];
    const uint8_t *b;
    uint32_t len = 0u;
    int i, bad = 0, in = 0, out = 0, same = 1, x, y;
    CHECK(slam1 != NULL && slam1->rgb4[7][0] == 8u && slam1->rgb4[7][1] == 8u && slam1->rgb4[7][2] == 8u &&
              slam1->rgb4[15][0] == 0u && slam1->rgb4[15][1] == 15u && slam1->rgb4[15][2] == 0u,
          "PC-98 endings: SLAM1.PIC decodes 640 x 400; its palette's entry 7 888 (the panel), 15 0f0");
    b = pdos_p98_file("SLAM2.SPC", &len);
    CHECK(b != NULL && pdos_p98_spc_open(b, len, &spc) == PDOS_D_OK && spc.count == PDOS_CONQ98_SPRITES,
          "PC-98 endings: SLAM2.SPC opens with 14 sprites (%u bytes)", len);
    if (slam1 == NULL || b == NULL || pdos_p98_spc_open(b, len, &spc) != PDOS_D_OK) {
        return;
    }
    for (i = 0; i < PDOS_CONQ98_SPRITES; i++) {
        uint16_t w = 0u, h = 0u;
        pdos_p98_spc_size(&spc, (uint32_t)i, &w, &h);
        bad += h != 66u || w != (i == 2 || i == 9 ? 50u : 54u);
    }
    CHECK(bad == 0, "PC-98 endings: the trophies 54 x 66, 2 and 9 50 x 66");
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    CHECK(pdos_conq98_slam1(&m, slam1, pal) && pal[15][0] == 15u && pal[15][1] == 15u && pal[15][2] == 15u &&
              memcmp(pal, slam1->rgb4, 15u * 3u) == 0 && m.page[2].stride == 640u &&
              memcmp(m.page[2].px, slam1->px, (size_t)640 * 400) == 0,
          "PC-98 endings: SLAM1 into page 2; the fade-in's target its palette with entry 15 fff");
    pdos_p98_dac_rgb4(&m.dac, (const uint8_t(*)[3])pal);
    pdos_p98_rgb4_of_dac(&m.dac, now);
    pdos_conq98_bg(&m);
    pdos_conq98_lines(&m, "Babylonian civilization", "destroyed by Romans!", 0);
    CHECK(pdos_conq98_strip(&m, &spc, 5, 1), "PC-98 endings: portrait 5's trophy (sprite 4) drawn for victim 1");
    for (y = 0; y < 266; y++) {
        for (x = 0; x < 640; x++) {
            size_t k = (size_t)y * 640u + (size_t)x;
            int diff = m.page[2].px[k] != slam1->px[k];
            if (x >= 566 && x < 566 + 54 && y >= 96 && y < 96 + 66) {
                in += diff;
            } else {
                out += diff;
            }
        }
    }
    CHECK(in > 0 && out == 0 && now[15][0] == 15u,
          "PC-98 endings: on page 2 the trophy within (566, 96, 54, 66), the rest SLAM1's above the strip (%d, %d)", in,
          out);
    pdos_conq98_bg(&m);
    for (y = 0; y < 400 && same; y++) {
        same = memcmp(m.page[0].px + (size_t)y * m.page[0].stride, m.page[2].px + (size_t)y * m.page[2].stride, 640u)
               == 0;
    }
    CHECK(same && m.page[0].px[(size_t)310 * m.page[0].stride + 40u] == 7u,
          "PC-98 endings: page 2 to page 0: the trophy shown, the panel in 7 kept by the strip");
    end98_bmp(&m, "leader");
    (void)pdos_conq98_strip(&m, &spc, 0, 0);
    (void)pdos_conq98_strip(&m, &spc, 13, 6);
    pdos_conq98_bg(&m);
    pdos_conq98_lines(&m, "Hail, Hammurabi of the Babylonians!", "Conqueror of the world!", 1);
    end98_bmp(&m, "final");
    for (i = 0; i < PDOS_FAME_ENTRIES; i++) {
        fe[i] = end98_fame(0, 0, 0, 0, "", "");
    }
    fe[0] = end98_fame(1234, 3, 1850, 2400, "Hammurabi", "Babylonians");
    fe[1] = end98_fame(812, 2, 1990, 1105, "Caesar", "Romans");
    if (pdos_p98_pic("BASE.PIC") != NULL) {     /* the record's O5: BASE's palette (port choice) */
        pdos_p98_dac_rgb4(&m.dac, (const uint8_t(*)[3])pdos_p98_pic("BASE.PIC")->rgb4);
    }
    pdos_fame_draw98(pdos_mach_port(&m, 0), fe, 1, 0);
    end98_bmp(&m, "fame");
    pdos_mach_free(&m);
}

/* OPT-GFX-PC98-06 (docs/pc98-graphics-record.md 4.20): NUKE1.SPC's 28 frames (OVL22 1000:09F6) in BASE's palette, 7
 * a row over the map's ocean colour; written as nuke98-frames.bmp */
static void test_nuke98(void)
{
    static PdosMach m;
    const PdosP98Pic *base = pdos_p98_pic("BASE.PIC");
    PdosP98Spc spc;
    const uint8_t *b;
    uint32_t len = 0u;
    int i;
    b = pdos_p98_file("NUKE1.SPC", &len);
    CHECK(b != NULL && pdos_p98_spc_open(b, len, &spc) == PDOS_D_OK && spc.count == 28u && base != NULL,
          "PC-98 nuke: NUKE1.SPC opens with 28 sprites (%u bytes)", len);
    if (b == NULL || pdos_p98_spc_open(b, len, &spc) != PDOS_D_OK || base == NULL) {
        return;
    }
    pdos_mach_init(&m);
    pdos_mach_set_p98(&m, 1);
    pdos_p98_dac_rgb4(&m.dac, base->rgb4);
    memset(m.page[0].px, 1, (size_t)m.page[0].stride * (size_t)m.page[0].h);
    for (i = 0; i < 28; i++) {
        pdos_p98_sprite(&m.page[0], &spc, (uint32_t)i, 4 + 90 * (i % 7), 4 + 90 * (i / 7));
    }
    end98_bmp(&m, "nuke");
    pdos_mach_free(&m);
}

static void test_store(const ZipArchive *z, const char *gamedata)
{
    char dos[1100], full[1100];
    const char *bad = NULL;
    const uint8_t *txt;
    uint32_t n = 0u;
    ZipRead r;
    r.z = z;
    r.refuse = "CREDITS.TXT";
    CHECK(pdos_p98_store_open(zip_read, &r, &bad) == 0 && !pdos_p98_store_ready() && bad != NULL &&
              strcmp(bad, "CREDITS.TXT") == 0 && pdos_p98_pic("LOGO.PIC") == NULL,
          "store: CREDITS.TXT missing leaves the whole store closed (%s)", bad != NULL ? bad : "-");
    r.refuse = NULL;
    if (!pdos_p98_store_open(zip_read, &r, &bad)) {
        CHECK(0, "store: Civ-PC98.zip's %u pinned files open (%s)", PDOS_P98_PINS, bad != NULL ? bad : "-");
        return;
    }
    txt = pdos_p98_file("credits.txt", &n);
    CHECK(txt != NULL && n == 531u && txt[n - 1u] == 0x1Au, "store: CREDITS.TXT as read, 531 bytes ending 1Ah (%u)", n);
    CHECK(pdos_p98_pic("Logo.Pic") != NULL && pdos_p98_file("BASE1.SPC", &n) != NULL && n > 0u,
          "store: a picture by its name in any case, a sprite file's bytes");
    snprintf(dos, sizeof dos, "%s\\..\\dosdata", gamedata);
    if (_fullpath(full, dos, sizeof full) != NULL) {
        snprintf(dos, sizeof dos, "%s", full);
    }
    if (hh_set_dos_source(dos) != 0 || pdos_assets_open() != PDOS_OK) {
        printf("SKIP: PC-98 intro: the DOS copy %s does not open (FONTS.CV): %s\n", dos, pdos_assets_message());
    } else {
        CHECK(pdos_p98_pic_for(pdos_pic(pdos_file_id("BIRTH0.PIC"))) == pdos_p98_pic("BIRTH0.PIC") &&
                  pdos_p98_pic_for(pdos_pic(pdos_file_id("SP257.PIC"))) == NULL &&
                  pdos_p98_pic_for(pdos_pic(pdos_file_id("CUSTOM.PIC"))) == pdos_p98_pic("CHANGE.PIC") &&
                  pdos_p98_pic("CHANGE.PIC") != NULL,
              "store: a DOS picture's PC-98 picture by its name; none for SP257 (record 5); CHANGE.PIC for Customize "
              "World's CUSTOM.PIC (record 4.3)");
        test_intro();
        test_birth();
        test_setup98();
        test_shapes98();
        test_cityview98();
        test_pedia98();
        test_leader98();
        test_palace98();
        test_cabinet98();
        test_disc98();
        test_space98();
        test_end98();                   /* OPT-GFX-PC98-06 */
        test_nuke98();
        pdos_assets_close();
    }
    pdos_p98_store_close();
    CHECK(!pdos_p98_store_ready(), "store: closed");
}

static void test_edition(const char *gamedata)
{
    char path[1200], err[600], hex[65];
    static uint8_t spr[200 * 200];
    ZipArchive z;
    uint8_t *zip = NULL;
    long n = 0;
    uint32_t i, pics = 0, spcs = 0, overruns = 0, refused = 0;
    FILE *f;

    snprintf(path, sizeof path, "%s\\..\\pc98data\\Civ-PC98.zip", gamedata);
    f = fopen(path, "rb");
    if (f == NULL) {
        printf("SKIP: PC-98: no %s (gen/gamedata.py --pc98 makes it)\n", path);
        return;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        zip = (uint8_t *)malloc((size_t)n);
        if (zip != NULL && fread(zip, 1, (size_t)n, f) != (size_t)n) {
            free(zip);
            zip = NULL;
        }
    }
    fclose(f);
    if (zip == NULL || zip_open(&z, zip, (uint32_t)n, err, sizeof err) != 0) {
        CHECK(0, "PC-98: %s opens as a ZIP", path);
        free(zip);
        return;
    }
    for (i = 0; i < z.count; i++) {
        const char *name = z.entries[i].name;
        uint8_t *d;
        uint32_t k;
        if (!ends_with(name, ".PIC") && !ends_with(name, ".SPC")) {
            continue;
        }
        d = (uint8_t *)malloc(z.entries[i].usize ? z.entries[i].usize : 1u);
        if (d == NULL || zip_extract(&z, i, d, err, sizeof err) != 0) {
            CHECK(0, "PC-98: %s extracts", name);
            free(d);
            continue;
        }
        if (ends_with(name, ".PIC")) {
            PdosP98Pic pic;
            int r = pdos_p98_pic_decode(d, z.entries[i].usize, &pic, g_buf);
            pics++;
            CHECK(r == PDOS_D_OK, "PC-98: %s decodes (%s)", name, pdos_decode_reason(r));
            if (r == PDOS_D_OK && pic.overrun) {
                overruns++;
                CHECK(_stricmp(name, "ARCH.PIC") == 0, "PC-98: %s's last plane runs past its length word", name);
            }
            for (k = 0; k < sizeof g_pics / sizeof g_pics[0]; k++) {
                if (r == PDOS_D_OK && _stricmp(name, g_pics[k].name) == 0) {
                    sha256_hex(pic.px, PDOS_P98_PX, hex);
                    CHECK(strcmp(hex, g_pics[k].px) == 0, "PC-98: %s's pixels (%s)", name, hex);
                    sha256_hex(&pic.rgb4[0][0], 48u, hex);
                    CHECK(strcmp(hex, g_pics[k].pal) == 0, "PC-98: %s's palette (%s)", name, hex);
                }
            }
        } else {
            PdosP98Spc s;
            int r = pdos_p98_spc_open(d, z.entries[i].usize, &s);
            spcs++;
            if (_stricmp(name, "SAD.SPC") == 0) {
                refused += r != PDOS_D_OK;
                CHECK(r != PDOS_D_OK, "PC-98: SAD.SPC is not a sprite file of this layout: refused");
            } else {
                CHECK(r == PDOS_D_OK && s.count > 0u, "PC-98: %s opens (%s)", name, pdos_decode_reason(r));
            }
            for (k = 0; k < sizeof g_sprs / sizeof g_sprs[0]; k++) {
                uint16_t w, h;
                if (r != PDOS_D_OK || _stricmp(name, g_sprs[k].name) != 0) {
                    continue;
                }
                pdos_p98_spc_size(&s, g_sprs[k].index, &w, &h);
                CHECK(w == g_sprs[k].w && h == g_sprs[k].h, "PC-98: %s sprite %u is %u x %u (%u x %u)", name,
                      g_sprs[k].index, g_sprs[k].w, g_sprs[k].h, w, h);
                memset(spr, 0xFF, sizeof spr);
                pdos_p98_spc_draw(&s, g_sprs[k].index, spr, w, w, h, 0, 0);
                sha256_hex(spr, (size_t)w * h, hex);
                CHECK(strcmp(hex, g_sprs[k].px) == 0, "PC-98: %s sprite %u's pixels (%s)", name, g_sprs[k].index, hex);
            }
        }
        free(d);
    }
    CHECK(pics == 50u && spcs == 81u, "PC-98: 50 pictures and 81 sprite files (%u, %u)", pics, spcs);
    CHECK(overruns == 1u && refused == 1u, "PC-98: one overrun (ARCH.PIC) and one refusal (SAD.SPC) (%u, %u)",
          overruns, refused);
    test_store(&z, gamedata);
    zip_close(&z);
    free(zip);
}

/* OPT-GFX-PC98-05: constructed surfaces, no byte of the release */
static void test_units(void)
{
    PdosSurf a;
    PdosSurf p;
    PdosSurf c;
    int32_t x;
    int32_t y;
    int ok = 1;
    pdos_surf_init(&a, 4, 3, 0);
    pdos_surf_init(&p, 16, 12, 0);
    pdos_surf_init(&c, 4, 3, 0);
    p.k = 2u;
    for (y = 0; y < 3; y++) {
        for (x = 0; x < 4; x++) {
            a.px[(size_t)y * (size_t)a.stride + (size_t)x] = (uint8_t)(1 + 4 * y + x);
        }
    }
    (void)pdos_surf_take_damage(&p);
    CHECK(pdos_surf_copy_units(&p, 2, 1, &a, 0, 0, 4, 3) == 0 && p.px[2 * 16 + 4] == 1u && p.px[3 * 16 + 5] == 1u &&
              p.px[2 * 16 + 6] == 2u && p.px[7 * 16 + 11] == 12u && p.px[1 * 16 + 4] == 0u && p.px[2 * 16 + 3] == 0u &&
              pdos_surf_unit_get(&p, 5, 3) == 12u,
          "units: a k 1 surface onto k 2 at DOS (2, 1): each pixel 2 x 2 from (4, 2)");
    {
        PresentRect d = pdos_surf_take_damage(&p);
        CHECK(d.l == 4 && d.t == 2 && d.r == 12 && d.b == 8, "units: the damage in the page's pixels (%d %d %d %d)",
              (int)d.l, (int)d.t, (int)d.r, (int)d.b);
    }
    CHECK(pdos_surf_copy_units(&c, 0, 0, &p, 2, 1, 6, 4) == 0 && memcmp(c.px, a.px, 4u) == 0 &&
              memcmp(c.px + c.stride, a.px + a.stride, 4u) == 0 && memcmp(c.px + 2 * c.stride, a.px + 2 * a.stride, 4u) == 0,
          "units: k 2 back onto k 1: each block's top-left pixel");
    pdos_surf_unit_put(&p, 0, 0, 9u);
    CHECK(p.px[0] == 9u && p.px[1] == 9u && p.px[16] == 9u && p.px[17] == 9u && p.px[2] == 0u,
          "units: a DOS pixel put as its 2 x 2 block");
    CHECK(pdos_surf_copy_units(&p, 6, 5, &a, 0, 0, 4, 3) == 1 && pdos_surf_unit_get(&p, 7, 5) == 2u &&
              pdos_surf_copy_units(&p, -1, 0, &a, 0, 0, 4, 3) == 1 && pdos_surf_unit_get(&p, 0, 0) == 2u,
          "units: clipped at the page's right, bottom and left edges");
    memset(c.px, 0, (size_t)c.stride * 3u);
    CHECK(pdos_surf_copy_units(&c, 1, 1, &a, 0, 0, 2, 2) == 0 && c.px[c.stride + 1] == 1u && c.px[2 * c.stride + 2] == 6u,
          "units: equal k copies the rows");
    for (y = 0; y < 12 && ok; y++) {
        for (x = 0; x < 16; x++) {
            ok &= p.px[(size_t)y * 16u + (size_t)(x & ~1)] == p.px[(size_t)y * 16u + (size_t)(x | 1)];
        }
    }
    CHECK(ok, "units: the page's pixels stay in 2 x 2 blocks");
    pdos_surf_free(&a);
    pdos_surf_free(&p);
    pdos_surf_free(&c);
}

int main(int argc, char **argv)
{
    long live0;
    if (argc < 3) {
        printf("usage: test_pdos_p98 <gamedata> <outdir>\n");
        return 2;
    }
    pdos_compose_reset();               /* the N machine and the shadows live to the end (test_setup98 uses them) */
    (void)pdos_mn();
    pdos_shadow_reset();
    live0 = hh_live_allocs;
    g_out = argv[2];
    test_units();
    test_pictures();
    test_sprites();
    test_edition(argv[1]);
    CHECK(hh_live_allocs == live0, "host allocations at the end: %ld", hh_live_allocs - live0);
    return pdos_check_finish("test_pdos_p98");
}
