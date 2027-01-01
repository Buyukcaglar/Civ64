/*
 * test_prov.c - the provenance planes of the Win16 emulation (platform/w16 prov.c and the GDI/USER
 * writers; MODERN-02a, docs/modern-provenance-design.md 3, 4 "GDI", 9 item 1).  Hand-written vectors
 * follow the rules in prov.h:
 * - the word: every kind's pack and unpack at its fields' limits, the kind bits;
 * - the switch off: a whole drawing fixture allocates no plane, no shadow and no table (the stores'
 *   pointers stay NULL);
 * - block shadows: words set by address read back by address and by block + index, across a 64 KB
 *   tile; GlobalFree drops the shadow; a tagged block imported by CreateBitmap (16-bit padded rows,
 *   the padding skipped), by SetBitmapBits (a shadowless block overwrites with NONE) and by
 *   CreateDIBitmap (32-bit padded, bottom-up rows);
 * - GetBitmapBits exports a bitmap's words into a block shadow (padding NONE) and SetBitmapBits from
 *   that block gives them back; a monochrome bitmap's export clears;
 * - BitBlt SRCCOPY copies top and below (memory -> memory, memory -> screen, overlapping), a planeless
 *   source and a mono -> colour blit give NONE, colour -> mono records nothing, SRCAND and SRCINVERT
 *   leave the planes, except the masked draw's XOR after a mask's SRCAND (MODERN-11b: the opaque pixels
 *   take the image's words over the old ones);
 * - FillRect (solid and one-index pattern MATERIAL, a two-index pattern NONE), FrameRect, LineTo and
 *   SetPixel; below NONE after them;
 * - TextOut (opaque: GLYPH on glyph pixels, MATERIAL(bg) behind; transparent: the background keeps
 *   its words) with the system face's id 0, and the chrome's Chicago (face 63) through w16_font_text;
 * - w16_screen_resize keeps the rows' words (wider, taller, narrower) and adds NONE, or CHROME(DESKTOP, x, y)
 *   with the desktop's colour; the reset's desktop fill is CHROME(DESKTOP, x, y) with the switch on, or when
 *   the switch comes on before anything was drawn (MODERN-11b);
 * - the window manager's chrome: an explicit-RGB fill NONE outside an element, CHROME(element, x, y)
 *   from the element's origin inside one, the uncovered desktop CHROME(DESKTOP, x, y); every kind's
 *   word (CHROME, CURSOR, EXT) and every chrome element's name;
 * - P0: the same fixture with the switch off and on gives the same 8-bit screen, bitmap bits,
 *   emulated block bytes, virtual clock and queue (SHA-256), and the on run did record words;
 * - w16_prov_enable(0) frees every store.
 * The file holds no original bytes: colours are matched at run time against the static colours that
 * build/gamedata/civ.exe supplies.
 *
 * Usage: test_prov <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/clock.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/prov.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

#define SRCCOPY 0x00CC0020u
#define SRCAND 0x008800C6u
#define SRCINVERT 0x00660046u
#define GHND 0x0042u
#define RGB_RED 0x0000FFu
#define RGB_GREEN 0x00FF00u
#define RGB_BLUE 0xFF0000u
#define RGB_WHITE 0xFFFFFFu
#define RGB_BLACK 0x000000u
#define RGB_YELLOW 0x00FFFFu

#define MAT(v) w16_prov_material(v)

/* ---- helpers ----------------------------------------------------------------------------------- */

static void fresh(void)
{
    w16_clock_reset(0u);
    w16_queue_reset();
    w16_reset();
}

static uint8_t phys(uint32_t rgb)
{
    return w16_color_phys(NULL, rgb);
}

static W16Bitmap *bmp(uint16_t h)
{
    W16Obj *o = w16_obj_kind(h, GO_BITMAP);
    return o != NULL ? &o->u.bmp : NULL;
}

static uint32_t btop(uint16_t h, int x, int y)
{
    const W16Bitmap *b = bmp(h);
    return (b != NULL && b->prov.top != NULL) ? b->prov.top[y * b->w + x] : W16_PROV_NONE;
}

static uint32_t bbelow(uint16_t h, int x, int y)
{
    const W16Bitmap *b = bmp(h);
    return (b != NULL && b->prov.below != NULL) ? b->prov.below[y * b->w + x] : W16_PROV_NONE;
}

static uint32_t stop(int x, int y)
{
    const uint32_t *p = w16_prov_screen_top();
    return p != NULL ? p[y * W16_SCREEN_W + x] : W16_PROV_NONE;
}

static uint32_t sbelow(int x, int y)
{
    const uint32_t *p = w16_prov_screen_below();
    return p != NULL ? p[y * W16_SCREEN_W + x] : W16_PROV_NONE;
}

/* a GHND block of n bytes, locked: its handle in *h */
static vptr_t block(uint32_t n, uint16_t *h)
{
    *h = w16_GlobalAlloc(GHND, n);
    return w16_GlobalLock(*h);
}

/* unlock and free a block() (GlobalFree: vm_block_free drops its shadow) */
static void unblock(uint16_t h)
{
    (void)w16_GlobalUnlock(h);
    (void)w16_GlobalFree(h);
}

static vptr_t rect_in(vptr_t buf, int l, int t, int r, int b)
{
    mem_wr16(buf, (uint16_t)(int16_t)l);
    mem_wr16(fp_add(buf, 2u), (uint16_t)(int16_t)t);
    mem_wr16(fp_add(buf, 4u), (uint16_t)(int16_t)r);
    mem_wr16(fp_add(buf, 6u), (uint16_t)(int16_t)b);
    return buf;
}

/* a memory DC with a new w x h bitmap (bpp 1 or 8, no bits) selected */
static uint16_t mem_dc(int w, int h, uint16_t bpp, uint16_t *hbm)
{
    uint16_t hdc = w16_CreateCompatibleDC(0u);
    *hbm = w16_CreateBitmap((int16_t)w, (int16_t)h, 1u, bpp, 0u);
    (void)w16_SelectObject(hdc, *hbm);
    return hdc;
}

static void free_mem_dc(uint16_t hdc, uint16_t hbm)
{
    (void)w16_DeleteDC(hdc);
    (void)w16_DeleteObject(hbm);
}

static uint32_t pic(uint32_t k)
{
    return w16_prov_pic(17u + k % 50u, (k * 7u) % 2048u, (k * 3u) % 1024u);
}

/* ---- the word ---------------------------------------------------------------------------------------- */

static void test_word(void)
{
    uint32_t w;
    CHECK(W16_PROV_NONE == 0u && w16_prov_kind(0u) == W16_PROV_NONE, "NONE is the zero word");
    w = w16_prov_pic(198u, 2047u, 1023u);
    CHECK(w16_prov_kind(w) == W16_PROV_PIC && w16_prov_pic_id(w) == 198u && w16_prov_pic_x(w) == 2047u &&
              w16_prov_pic_y(w) == 1023u,
          "PIC packs id 8, x 11, y 10 bits (%08X)", (unsigned)w);
    w = w16_prov_pic(0u, 0u, 0u);
    CHECK(w == 0x20000000u, "PIC(0, 0, 0) is the kind bits only (%08X)", (unsigned)w);
    w = w16_prov_tile(0x7FFFFu, 31u, 31u);
    CHECK(w16_prov_kind(w) == W16_PROV_TILE && w16_prov_tile_dict(w) == 0x7FFFFu && w16_prov_tile_x(w) == 31u &&
              w16_prov_tile_y(w) == 31u && w == 0x5FFFFFFFu,
          "TILE packs dictionary 19, x 5, y 5 bits (%08X)", (unsigned)w);
    w = w16_prov_glyph(63u, 255u, 31u, 63u);
    CHECK(w16_prov_kind(w) == W16_PROV_GLYPH && w16_prov_glyph_face(w) == 63u && w16_prov_glyph_char(w) == 255u &&
              w16_prov_glyph_x(w) == 31u && w16_prov_glyph_y(w) == 63u && (w & 0x1E000000u) == 0u,
          "GLYPH packs face 6, char 8, gx 5, gy 6 bits, bits 28..25 zero (%08X)", (unsigned)w);
    w = w16_prov_glyph(5u, 'A', 3u, 9u);
    CHECK(w16_prov_glyph_face(w) == 5u && w16_prov_glyph_char(w) == 'A' && w16_prov_glyph_x(w) == 3u &&
              w16_prov_glyph_y(w) == 9u,
          "GLYPH round trip");
    w = w16_prov_material(0xF7u);
    CHECK(w16_prov_kind(w) == W16_PROV_MATERIAL && w16_prov_material_index(w) == 0xF7u && w == 0x800000F7u,
          "MATERIAL packs the index in bits 7..0 (%08X)", (unsigned)w);
    CHECK(w16_prov_pic(256u + 3u, 2048u + 5u, 1024u + 6u) == w16_prov_pic(3u, 5u, 6u) &&
              w16_prov_tile(0x80000u + 1u, 33u, 34u) == w16_prov_tile(1u, 1u, 2u),
          "the pack helpers mask each field to its width");
    w = w16_prov_chrome(63u, 0xFFFu, 0x7FFu);
    CHECK(w16_prov_kind(w) == W16_PROV_CHROME && w16_prov_chrome_element(w) == 63u && w16_prov_chrome_x(w) == 0xFFFu &&
              w16_prov_chrome_y(w) == 0x7FFu && w == 0xBFFFFFFFu,
          "CHROME packs element 6, x 12, y 11 bits (%08X)", (unsigned)w);
    w = w16_prov_chrome(W16_CHROME_CAPTION_ACTIVE, 2725u, 17u);
    CHECK(w16_prov_chrome_element(w) == W16_CHROME_CAPTION_ACTIVE && w16_prov_chrome_x(w) == 2725u &&
              w16_prov_chrome_y(w) == 17u,
          "CHROME holds an x across the widest screen (2726)");
    w = w16_prov_cursor(0x7FFFFu, 31u, 31u);
    CHECK(w16_prov_kind(w) == W16_PROV_CURSOR && w16_prov_cursor_id(w) == 0x7FFFFu && w16_prov_cursor_x(w) == 31u &&
              w16_prov_cursor_y(w) == 31u && w == 0xDFFFFFFFu,
          "CURSOR packs id 19, x 5, y 5 bits (%08X)", (unsigned)w);
    w = w16_prov_ext(0x1FFFFFFFu);
    CHECK(w16_prov_kind(w) == W16_PROV_EXT && w16_prov_ext_payload(w) == 0x1FFFFFFFu && w == 0xFFFFFFFFu &&
              w16_prov_ext_payload(w16_prov_ext(0x20000005u)) == 5u,
          "EXT packs a 29-bit payload (%08X)", (unsigned)w);
    CHECK(w16_prov_chrome_name(W16_CHROME_NONE) == NULL && w16_prov_chrome_name(W16_CHROME_COUNT) == NULL &&
              strcmp(w16_prov_chrome_name(W16_CHROME_DESKTOP), "desktop") == 0 &&
              strcmp(w16_prov_chrome_name(W16_CHROME_RADIO), "radio") == 0 &&
              strcmp(w16_prov_chrome_name(W16_CHROME_POPUP_SHADOW), "popup.shadow") == 0 &&
              W16_CHROME_COUNT <= 64,
          "the chrome element names: none for 0 and past the last, every id fits 6 bits");
    {
        uint32_t e;
        uint32_t missing = 0u;
        for (e = 1u; e < (uint32_t)W16_CHROME_COUNT; e++) {
            missing += w16_prov_chrome_name(e) == NULL;
        }
        CHECK(missing == 0u, "every chrome element has a name (%u missing)", (unsigned)missing);
    }
}

/* ---- a drawing fixture: every writer once; returns the SHA-256 of what the core can see ---------- */

static void fixture(uint8_t hash[32], int *recorded)
{
    static const char text[] = "Prov!";
    Sha256 c;
    uint16_t hs;
    uint16_t hb1;
    uint16_t hb2;
    uint16_t hstr;
    uint16_t b8;
    uint16_t b8b;
    uint16_t bm;
    uint16_t bpat;
    uint16_t hd8;
    uint16_t hdm;
    uint16_t red;
    uint16_t pat;
    vptr_t p1;
    vptr_t p2;
    vptr_t s;
    uint32_t i;
    uint64_t clock;
    uint32_t queue;
    fresh();
    hs = w16_GetDC(0u);
    p1 = block(0x2000u, &hb1);
    p2 = block(0x2000u, &hb2);
    s = block(0x100u, &hstr);
    /* a tagged 40 x 20 picture in block 1 (the shadow is host memory: written also when off) */
    for (i = 0; i < 40u * 20u; i++) {
        mem_wr8(fp_add(p1, i), (uint8_t)(10u + (i * 7u) % 200u));
        w16_prov_set(fp_add(p1, i), pic(i), (i % 5u) == 0u ? MAT(i & 0xFFu) : W16_PROV_NONE);
    }
    for (i = 0; i < sizeof text; i++) {
        mem_wr8(fp_add(s, i), (uint8_t)text[i]);
    }
    b8 = w16_CreateBitmap(40, 20, 1u, 8u, p1);
    hd8 = w16_CreateCompatibleDC(0u);
    (void)w16_SelectObject(hd8, b8);
    /* fills, lines, pixels on the screen */
    red = w16_CreateSolidBrush(RGB_RED);
    (void)w16_FillRect(hs, rect_in(fp_add(s, 0x40u), 10, 10, 200, 120), red);
    (void)w16_FrameRect(hs, rect_in(fp_add(s, 0x40u), 5, 5, 300, 200), red);
    bpat = w16_CreateBitmap(8, 8, 1u, 8u, p1);
    pat = w16_CreatePatternBrush(bpat);
    (void)w16_FillRect(hs, rect_in(fp_add(s, 0x40u), 220, 10, 300, 60), pat);
    (void)w16_MoveTo(hs, 0, 300);
    (void)w16_LineTo(hs, 400, 330);
    (void)w16_SetPixel(hs, 3, 3, RGB_GREEN);
    /* text, opaque and transparent */
    (void)w16_TextOut(hs, 20, 140, s, (int16_t)(sizeof text - 1u));
    (void)w16_SetBkMode(hs, 1);
    (void)w16_TextOut(hs, 20, 170, s, (int16_t)(sizeof text - 1u));
    /* blits: memory -> screen, the three raster operations, mono both ways */
    (void)w16_BitBlt(hs, 300, 220, 40, 20, hd8, 0, 0, SRCCOPY);
    (void)w16_BitBlt(hs, 320, 230, 40, 20, hd8, 0, 0, SRCAND);
    (void)w16_BitBlt(hs, 330, 240, 40, 20, hd8, 0, 0, SRCINVERT);
    hdm = mem_dc(40, 20, 1u, &bm);
    (void)w16_BitBlt(hdm, 0, 0, 40, 20, hs, 300, 220, SRCCOPY);
    (void)w16_BitBlt(hs, 400, 220, 40, 20, hdm, 0, 0, SRCCOPY);
    (void)w16_BitBlt(hd8, 5, 5, 20, 10, hd8, 0, 0, SRCCOPY);
    (void)w16_BitBlt(hd8, 0, 0, 40, 20, hs, 5, 5, SRCCOPY);
    /* bits out and back in */
    (void)w16_GetBitmapBits(b8, 40 * 20, p2);
    b8b = w16_CreateBitmap(40, 20, 1u, 8u, 0u);
    (void)w16_SetBitmapBits(b8b, 40u * 20u, p2);
    (void)w16_GetBitmapBits(bm, 0x100, fp_add(p2, 0x1000u));
    /* the screen grows and shrinks back */
    w16_screen_resize(700, 500, 3u);
    w16_screen_resize(640, 480, 3u);
    *recorded = w16_prov_screen_top() != NULL && bmp(b8)->prov.top != NULL;
    /* what the core sees */
    clock = w16_clock_us();
    queue = w16_queue_input_count();
    sha256_init(&c);
    sha256_update(&c, w16_screen(), (size_t)W16_SCREEN_W * (size_t)W16_SCREEN_H);
    sha256_update(&c, bmp(b8)->bits, 40u * 20u);
    sha256_update(&c, bmp(b8b)->bits, 40u * 20u);
    sha256_update(&c, bmp(bm)->bits, 40u * 20u);
    for (i = 0; i < 0x2000u; i++) {
        uint8_t v[2];
        v[0] = mem_rd8(fp_add(p1, i));
        v[1] = mem_rd8(fp_add(p2, i));
        sha256_update(&c, v, 2u);
    }
    sha256_update(&c, (const uint8_t *)&clock, sizeof clock);
    sha256_update(&c, (const uint8_t *)&queue, sizeof queue);
    sha256_final(&c, hash);
    free_mem_dc(hdm, bm);
    free_mem_dc(hd8, b8);
    (void)w16_DeleteObject(b8b);
    (void)w16_DeleteObject(red);
    (void)w16_DeleteObject(pat);
    (void)w16_DeleteObject(bpat);
    (void)w16_ReleaseDC(0u, hs);
    unblock(hb1);
    unblock(hb2);
    unblock(hstr);
}

/* with the switch off: nothing allocated, every store pointer NULL */
static void test_off(uint8_t hash_off[32])
{
    int rec = 0;
    uint16_t hd;
    uint16_t hb;
    uint16_t h;
    vptr_t p;
    w16_prov_enable(0);
    fixture(hash_off, &rec);
    CHECK(!rec && w16_prov_screen_top() == NULL && w16_prov_screen_below() == NULL &&
              w16_prov_screen_store() == NULL && w16_prov_block_count() == 0u,
          "switch off: the fixture leaves no screen plane, no store and no block shadow");
    /* a bitmap drawn on while off keeps NULL planes; the address helpers record nothing */
    hd = mem_dc(16, 8, 8u, &hb);
    (void)w16_FillRect(hd, rect_in(w16_scratch_alloc(8u), 0, 0, 16, 8), w16_GetStockObject(W16_BLACK_BRUSH));
    (void)w16_SetPixel(hd, 1, 1, RGB_RED);
    p = block(0x100u, &h);
    w16_prov_set(p, MAT(1u), MAT(2u));
    (void)w16_SetBitmapBits(hb, 0x80u, p);
    (void)w16_GetBitmapBits(hb, 0x80, p);
    CHECK(bmp(hb)->prov.top == NULL && bmp(hb)->prov.below == NULL && w16_prov_get(p, 0) == W16_PROV_NONE &&
              w16_prov_block_plane((uint16_t)VM_SEL(p), 0, 1, NULL) == NULL && w16_prov_block_count() == 0u,
          "switch off: drawing, Set/GetBitmapBits and w16_prov_set allocate nothing");
    free_mem_dc(hd, hb);
    unblock(h);
}

/* ---- block shadows ----------------------------------------------------------------------------------- */

static void test_blocks(void)
{
    uint16_t h;
    uint16_t first;
    uint32_t idx;
    uint32_t n = 0u;
    vptr_t base = block(0x18000u, &h);
    vptr_t q = hp_add(base, 0x10004);
    uint32_t before;
    CHECK(VM_SEL(q) == VM_SEL(base) + 8u && VM_OFF(q) == 4u, "the test block spans two tiles");
    CHECK(w16_prov_get(base, 0) == W16_PROV_NONE && w16_prov_block_count() == 0u,
          "a new block has no shadow and reads NONE");
    w16_prov_set(q, w16_prov_tile(77u, 3u, 4u), MAT(9u));
    CHECK(w16_prov_addr(q, &first, &idx) == 0 && first == VM_SEL(base) && idx == 0x10004u,
          "an address in the second tile maps to ((sel - first) / 8) * 0x10000 + off");
    CHECK(w16_prov_get(q, 0) == w16_prov_tile(77u, 3u, 4u) && w16_prov_get(q, 1) == MAT(9u) &&
              w16_prov_block_get(first, 0x10004u, 0) == w16_prov_tile(77u, 3u, 4u) &&
              w16_prov_block_get(first, 0x10004u, 1) == MAT(9u) && w16_prov_get(base, 0) == W16_PROV_NONE,
          "words set by address read back by address and by block + index");
    CHECK(w16_prov_block_plane(first, 0, 0, &n) != NULL && n >= 0x18000u && n < 0x18000u + 32u &&
              w16_prov_block_count() == 1u,
          "the shadow covers the block's allocation (%u words)", (unsigned)n);
    CHECK(w16_prov_addr(VM_PTR(VM_SEL_DGROUP, 0x10u), &first, &idx) != 0 &&
              w16_prov_get(VM_PTR(VM_SEL_DGROUP, 0x10u), 0) == W16_PROV_NONE,
          "a data segment is not a block: no shadow");
    before = w16_prov_block_count();
    unblock(h);
    CHECK(w16_prov_block_count() == before - 1u && w16_prov_get(q, 0) == W16_PROV_NONE,
          "GlobalFree (vm_block_free) drops the block's shadow");
}

/* CreateBitmap, SetBitmapBits and CreateDIBitmap import the words; GetBitmapBits exports them */
static void test_bits(void)
{
    uint16_t h1;
    uint16_t h2;
    uint16_t h3;
    uint16_t hbi;
    uint16_t b5;
    uint16_t b5b;
    uint16_t bw;
    uint16_t bdib;
    uint16_t hdm;
    uint16_t bm;
    vptr_t p1 = block(0x18000u, &h1);
    vptr_t p2 = block(0x1000u, &h2);
    vptr_t p3 = block(0x1000u, &h3);
    vptr_t pi = block(40u + 1024u, &hbi);
    vptr_t img = hp_add(p1, 0xFFE0);          /* rows of a 16 x 4 picture cross the tile boundary */
    uint32_t bad = 0u;
    int x;
    int y;
    uint32_t k;
    fresh();
    /* a 5 x 3 picture: rows of 6 bytes (16-bit padding), the padding byte tagged to see it skipped */
    for (k = 0; k < 18u; k++) {
        mem_wr8(fp_add(p2, k), (uint8_t)(20u + k));
        w16_prov_set(fp_add(p2, k), pic(k), k % 3u == 0u ? MAT(k) : W16_PROV_NONE);
    }
    b5 = w16_CreateBitmap(5, 3, 1u, 8u, p2);
    for (y = 0; y < 3; y++) {
        for (x = 0; x < 5; x++) {
            uint32_t k6 = (uint32_t)(y * 6 + x);
            if (btop(b5, x, y) != pic(k6) || bbelow(b5, x, y) != (k6 % 3u == 0u ? MAT(k6) : W16_PROV_NONE)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "CreateBitmap(lpvBits) takes top and below from the block shadow per byte, the row "
                     "padding skipped (%u pixels wrong)", (unsigned)bad);
    /* a 16 x 4 picture across the 64 KB tile boundary (hp_add's carry) */
    for (k = 0; k < 64u; k++) {
        vptr_t p = hp_add(img, (int32_t)k);
        mem_wr8(p, (uint8_t)k);
        w16_prov_set(p, w16_prov_tile(k, k & 31u, 1u), W16_PROV_NONE);
    }
    bw = w16_CreateBitmap(16, 4, 1u, 8u, img);
    bad = 0u;
    for (k = 0; k < 64u; k++) {
        if (btop(bw, (int)(k % 16u), (int)(k / 16u)) != w16_prov_tile(k, k & 31u, 1u)) {
            bad++;
        }
    }
    CHECK(bad == 0u && bmp(bw)->prov.below == NULL,
          "an import across a tile boundary follows the huge pointer (%u wrong); no below plane for NONE",
          (unsigned)bad);
    /* GetBitmapBits exports into a fresh block (shadow created), SetBitmapBits imports it back */
    (void)w16_GetBitmapBits(b5, 18, p3);
    bad = 0u;
    for (k = 0; k < 18u; k++) {
        uint32_t want = (k % 6u) < 5u ? pic(k) : W16_PROV_NONE;
        uint32_t wantb = ((k % 6u) < 5u && k % 3u == 0u) ? MAT(k) : W16_PROV_NONE;
        if (w16_prov_get(fp_add(p3, k), 0) != want || w16_prov_get(fp_add(p3, k), 1) != wantb) {
            bad++;
        }
    }
    CHECK(bad == 0u, "GetBitmapBits exports top and below to the destination's shadow, padding NONE "
                     "(%u bytes wrong)", (unsigned)bad);
    b5b = w16_CreateBitmap(5, 3, 1u, 8u, 0u);
    CHECK(bmp(b5b)->prov.top == NULL, "a bitmap created without bits has no planes");
    (void)w16_SetBitmapBits(b5b, 18u, p3);
    bad = 0u;
    for (y = 0; y < 3; y++) {
        for (x = 0; x < 5; x++) {
            if (btop(b5b, x, y) != btop(b5, x, y) || bbelow(b5b, x, y) != bbelow(b5, x, y)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "SetBitmapBits from that block gives the same words back (%u pixels wrong)", (unsigned)bad);
    /* SetBitmapBits from a block without a shadow: the bits are new, the words NONE */
    {
        uint16_t h4;
        vptr_t p4 = block(0x100u, &h4);
        (void)w16_SetBitmapBits(b5b, 18u, p4);
        CHECK(btop(b5b, 0, 0) == W16_PROV_NONE && btop(b5b, 4, 2) == W16_PROV_NONE &&
                  bbelow(b5b, 0, 0) == W16_PROV_NONE,
              "SetBitmapBits from a shadowless block overwrites the words with NONE");
        unblock(h4);
    }
    /* a monochrome bitmap's export clears the shadow there */
    hdm = mem_dc(16, 2, 1u, &bm);
    (void)w16_GetBitmapBits(bm, 4, p3);
    CHECK(w16_prov_get(p3, 0) == W16_PROV_NONE && w16_prov_get(fp_add(p3, 3u), 0) == W16_PROV_NONE &&
              w16_prov_get(fp_add(p3, 3u), 1) == W16_PROV_NONE && w16_prov_get(fp_add(p3, 4u), 0) == pic(4u),
          "GetBitmapBits of a monochrome bitmap writes NONE over its bytes only");
    CHECK(bmp(bm)->prov.n == 0u && bmp(bm)->prov.top == NULL, "a monochrome bitmap has no store");
    /* CreateDIBitmap: an 8-bit 3 x 2 DIB, rows padded to 4 bytes, bottom-up */
    mem_wr32(pi, 40u);
    mem_wr32(fp_add(pi, 4u), 3u);
    mem_wr32(fp_add(pi, 8u), 2u);
    mem_wr16(fp_add(pi, 12u), 1u);
    mem_wr16(fp_add(pi, 14u), 8u);
    for (k = 0; k < 8u; k++) {
        w16_prov_set(fp_add(p2, 0x100u + k), w16_prov_pic(100u, k, 0u), W16_PROV_NONE);
    }
    bdib = w16_CreateDIBitmap(0u, pi, 4u, fp_add(p2, 0x100u), pi, 0u);
    CHECK(bdib != 0u && btop(bdib, 0, 1) == w16_prov_pic(100u, 0u, 0u) && btop(bdib, 2, 1) == w16_prov_pic(100u, 2u, 0u) &&
              btop(bdib, 0, 0) == w16_prov_pic(100u, 4u, 0u) && btop(bdib, 2, 0) == w16_prov_pic(100u, 6u, 0u),
          "CreateDIBitmap imports through 32-bit padded bottom-up rows");
    free_mem_dc(hdm, bm);
    (void)w16_DeleteObject(b5);
    (void)w16_DeleteObject(b5b);
    (void)w16_DeleteObject(bw);
    (void)w16_DeleteObject(bdib);
    unblock(h1);
    unblock(h2);
    unblock(h3);
    unblock(hbi);
}

/* ---- BitBlt ------------------------------------------------------------------------------------------- */

static void test_blit(void)
{
    uint16_t hb;
    uint16_t hsrc;
    uint16_t bsrc;
    uint16_t hdst;
    uint16_t bdst;
    uint16_t hpl;
    uint16_t bpl;
    uint16_t hmono;
    uint16_t bmono;
    uint16_t hs;
    uint16_t blue;
    vptr_t p = block(0x1000u, &hb);
    uint32_t bad = 0u;
    uint32_t *below;
    int x;
    int y;
    uint32_t k;
    fresh();
    hs = w16_GetDC(0u);
    for (k = 0; k < 16u * 8u; k++) {
        mem_wr8(fp_add(p, k), (uint8_t)(30u + k));
        w16_prov_set(fp_add(p, k), pic(k), W16_PROV_NONE);
    }
    hsrc = w16_CreateCompatibleDC(0u);
    bsrc = w16_CreateBitmap(16, 8, 1u, 8u, p);
    (void)w16_SelectObject(hsrc, bsrc);
    below = w16_prov_store_below(&bmp(bsrc)->prov);   /* a keyed layer as MODERN-02b's probes leave it */
    for (k = 0; k < 16u * 8u; k++) {
        below[k] = MAT(k);
    }
    hdst = mem_dc(32, 16, 8u, &bdst);
    blue = w16_CreateSolidBrush(RGB_BLUE);
    (void)w16_FillRect(hdst, rect_in(w16_scratch_alloc(8u), 0, 0, 32, 16), blue);
    (void)w16_BitBlt(hdst, 4, 2, 16, 8, hsrc, 0, 0, SRCCOPY);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 32; x++) {
            int in = x >= 4 && x < 20 && y >= 2 && y < 10;
            uint32_t k2 = (uint32_t)((y - 2) * 16 + (x - 4));
            uint32_t wt = in ? pic(k2) : MAT(phys(RGB_BLUE));
            uint32_t wb = in ? MAT(k2) : W16_PROV_NONE;
            if (btop(bdst, x, y) != wt || bbelow(bdst, x, y) != wb) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "BitBlt SRCCOPY copies top and below; the rest keeps its MATERIAL (%u wrong)", (unsigned)bad);
    /* SRCAND and SRCINVERT change pixels, not words */
    (void)w16_FillRect(hsrc, rect_in(w16_scratch_alloc(8u), 0, 0, 16, 8), blue);
    (void)w16_BitBlt(hdst, 4, 2, 16, 8, hsrc, 0, 0, SRCAND);
    (void)w16_BitBlt(hdst, 4, 2, 16, 8, hsrc, 0, 0, SRCINVERT);
    CHECK(btop(bdst, 4, 2) == pic(0u) && bbelow(bdst, 4, 2) == MAT(0u) && btop(bdst, 19, 9) == pic(127u),
          "SRCAND and SRCINVERT leave the planes");
    /* memory -> screen, and an overlapping blit on one surface (the original words) */
    (void)w16_BitBlt(hs, 100, 100, 32, 16, hdst, 0, 0, SRCCOPY);
    CHECK(stop(104, 102) == pic(0u) && sbelow(104, 102) == MAT(0u) && stop(100, 100) == MAT(phys(RGB_BLUE)),
          "BitBlt to the screen copies the planes");
    (void)w16_BitBlt(hdst, 5, 2, 16, 8, hdst, 4, 2, SRCCOPY);
    CHECK(btop(bdst, 5, 2) == pic(0u) && btop(bdst, 6, 2) == pic(1u) && btop(bdst, 20, 9) == pic(127u),
          "an overlapping blit copies the original words");
    /* a planeless source gives NONE (its pixels were never written with the switch on) */
    hpl = mem_dc(8, 8, 8u, &bpl);
    CHECK(bmp(bpl)->prov.top == NULL, "a bitmap nothing wrote has no planes");
    (void)w16_BitBlt(hdst, 4, 2, 8, 8, hpl, 0, 0, SRCCOPY);
    CHECK(btop(bdst, 4, 2) == W16_PROV_NONE && bbelow(bdst, 4, 2) == W16_PROV_NONE &&
              btop(bdst, 11, 9) == W16_PROV_NONE && btop(bdst, 12, 2) == pic(7u),
          "BitBlt from a source without planes writes NONE");
    /* mono -> colour clears, colour -> mono records nothing */
    hmono = mem_dc(8, 8, 1u, &bmono);
    (void)w16_BitBlt(hmono, 0, 0, 8, 8, hdst, 12, 2, SRCCOPY);
    CHECK(bmp(bmono)->prov.top == NULL && bmp(bmono)->prov.below == NULL,
          "colour -> monochrome records nothing");
    (void)w16_BitBlt(hdst, 12, 2, 8, 8, hmono, 0, 0, SRCCOPY);
    CHECK(btop(bdst, 12, 2) == W16_PROV_NONE && bbelow(bdst, 13, 3) == W16_PROV_NONE && btop(bdst, 20, 2) == pic(15u),
          "monochrome -> colour writes NONE");
    (void)w16_DeleteObject(blue);
    free_mem_dc(hmono, bmono);
    free_mem_dc(hpl, bpl);
    free_mem_dc(hdst, bdst);
    free_mem_dc(hsrc, bsrc);
    (void)w16_ReleaseDC(0u, hs);
    unblock(hb);
}

/* MODERN-11b: the masked transparent draw (Superimpose 1030:925B: XOR image, AND monochrome mask, XOR image) over a
 * MATERIAL fill: the image's opaque pixels take its words with the fill's below, its transparent ones keep the fill's;
 * a SRCINVERT that does not follow such a SRCAND leaves the planes */
static void test_masked(void)
{
    uint16_t hi;
    uint16_t bi;
    uint16_t hm;
    uint16_t bm;
    uint16_t hd;
    uint16_t bd;
    uint16_t hbi;
    uint16_t hbm;
    uint16_t fill;
    vptr_t pi = block(64u, &hbi);
    vptr_t pm = block(16u, &hbm);
    uint32_t bad = 0u;
    uint32_t k;
    int x;
    int y;
    fresh();
    /* an 8 x 8 image: the key 0xF5 where x + y is odd, else 40 + k; its words PIC; the mask 1 on the key */
    for (k = 0; k < 64u; k++) {
        int key = ((k % 8u) + (k / 8u)) & 1u;
        mem_wr8(fp_add(pi, k), (uint8_t)(key ? 0xF5u : 40u + k));
        w16_prov_set(fp_add(pi, k), pic(k), W16_PROV_NONE);
    }
    for (y = 0; y < 8; y++) {
        mem_wr8(fp_add(pm, (uint32_t)y * 2u), (uint8_t)((y & 1) ? 0xAAu : 0x55u));   /* the bits of the odd x + y */
    }
    hi = w16_CreateCompatibleDC(0u);
    bi = w16_CreateBitmap(8, 8, 1u, 8u, pi);
    (void)w16_SelectObject(hi, bi);
    hm = w16_CreateCompatibleDC(0u);
    bm = w16_CreateBitmap(8, 8, 1u, 1u, pm);
    (void)w16_SelectObject(hm, bm);
    hd = mem_dc(16, 16, 8u, &bd);
    fill = w16_CreateSolidBrush(RGB_BLUE);
    (void)w16_FillRect(hd, rect_in(w16_scratch_alloc(8u), 0, 0, 16, 16), fill);
    (void)w16_SetTextColor(hd, RGB_BLACK);
    (void)w16_SetBkColor(hd, RGB_WHITE);
    (void)w16_BitBlt(hd, 4, 4, 8, 8, hi, 0, 0, SRCINVERT);
    (void)w16_BitBlt(hd, 4, 4, 8, 8, hm, 0, 0, SRCAND);
    (void)w16_BitBlt(hd, 4, 4, 8, 8, hi, 0, 0, SRCINVERT);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int in = x >= 4 && x < 12 && y >= 4 && y < 12;
            uint32_t k2 = (uint32_t)((y - 4) * 8 + (x - 4));
            int opaque = in && !(((x - 4) + (y - 4)) & 1);
            uint8_t want = opaque ? (uint8_t)(40u + k2) : phys(RGB_BLUE);
            if (bmp(bd)->bits[y * 16 + x] != want || btop(bd, x, y) != (opaque ? pic(k2) : MAT(phys(RGB_BLUE))) ||
                bbelow(bd, x, y) != (opaque ? MAT(phys(RGB_BLUE)) : W16_PROV_NONE)) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "the masked draw: opaque pixels PIC over the fill below, transparent ones the fill (%u wrong)",
          (unsigned)bad);
    /* a lone SRCINVERT (not after the mask's SRCAND) changes pixels, not words */
    (void)w16_FillRect(hd, rect_in(w16_scratch_alloc(8u), 0, 0, 16, 16), w16_GetStockObject(W16_BLACK_BRUSH));
    (void)w16_BitBlt(hd, 4, 4, 8, 8, hi, 0, 0, SRCINVERT);
    CHECK(bmp(bd)->bits[4 * 16 + 4] == 40u && btop(bd, 4, 4) == MAT(phys(RGB_BLACK)),
          "a SRCINVERT without the mask's SRCAND before it leaves the planes");
    (void)w16_DeleteObject(fill);
    free_mem_dc(hd, bd);
    free_mem_dc(hm, bm);
    free_mem_dc(hi, bi);
    unblock(hbm);
    unblock(hbi);
}

/* ---- fills, lines, pixels ---------------------------------------------------------------------------- */

static void test_fills(void)
{
    uint16_t hd;
    uint16_t bd;
    uint16_t hsrc;
    uint16_t bsrc;
    uint16_t red;
    uint16_t pat;
    uint16_t bpat;
    uint16_t pen;
    uint32_t bad = 0u;
    vptr_t r = w16_scratch_alloc(8u);
    int x;
    int y;
    fresh();
    hd = mem_dc(16, 16, 8u, &bd);
    /* a below layer to see the opaque writes clear it */
    hsrc = mem_dc(16, 16, 8u, &bsrc);
    {
        uint32_t *t = w16_prov_store_top(&bmp(bsrc)->prov);
        uint32_t *b = w16_prov_store_below(&bmp(bsrc)->prov);
        uint32_t k;
        for (k = 0; k < 256u; k++) {
            t[k] = pic(k);
            b[k] = MAT(k);
        }
    }
    (void)w16_BitBlt(hd, 0, 0, 16, 16, hsrc, 0, 0, SRCCOPY);
    red = w16_CreateSolidBrush(RGB_RED);
    (void)w16_FillRect(hd, rect_in(r, 0, 0, 8, 4), red);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int in = x < 8 && y < 4;
            uint32_t k = (uint32_t)(y * 16 + x);
            if (btop(bd, x, y) != (in ? MAT(phys(RGB_RED)) : pic(k)) ||
                bbelow(bd, x, y) != (in ? W16_PROV_NONE : MAT(k))) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "FillRect with a solid brush writes MATERIAL(index), below NONE (%u wrong)", (unsigned)bad);
    /* MODERN-11b: a pattern brush of one index (CreateBrushForColorIndex's 8 x 8 of one palette entry)
     * writes MATERIAL(index); a pattern of two indices (a dither) NONE */
    {
        uint16_t hb;
        vptr_t pb = block(64u, &hb);
        uint16_t pat2;
        uint32_t k;
        for (k = 0; k < 64u; k++) {
            mem_wr8(fp_add(pb, k), 0x20u);
        }
        bpat = w16_CreateBitmap(8, 8, 1u, 8u, pb);
        pat = w16_CreatePatternBrush(bpat);
        (void)w16_FillRect(hd, rect_in(r, 0, 4, 4, 8), pat);
        bad = 0u;
        for (y = 4; y < 8; y++) {
            for (x = 0; x < 4; x++) {
                if (btop(bd, x, y) != MAT(0x20u) || bbelow(bd, x, y) != W16_PROV_NONE) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0u && btop(bd, 4, 4) == pic(68u) && bmp(bd)->bits[5 * 16 + 2] == 0x20u,
              "FillRect with a pattern brush of one index writes MATERIAL(index), below NONE (%u wrong)", (unsigned)bad);
        mem_wr8(fp_add(pb, 41u), 0x21u); /* the pattern's (1, 5) */
        (void)w16_DeleteObject(bpat);
        bpat = w16_CreateBitmap(8, 8, 1u, 8u, pb);
        pat2 = w16_CreatePatternBrush(bpat);
        (void)w16_FillRect(hd, rect_in(r, 0, 4, 4, 8), pat2);
        CHECK(btop(bd, 0, 4) == W16_PROV_NONE && btop(bd, 3, 7) == W16_PROV_NONE && bbelow(bd, 3, 7) == W16_PROV_NONE &&
                  btop(bd, 4, 4) == pic(68u) && bmp(bd)->bits[5 * 16 + 1] == 0x21u,
              "FillRect with a pattern brush of two indices (a dither) writes NONE");
        (void)w16_DeleteObject(pat2);
        unblock(hb);
    }
    /* FrameRect: the frame only */
    (void)w16_FrameRect(hd, rect_in(r, 8, 8, 12, 12), red);
    CHECK(btop(bd, 8, 8) == MAT(phys(RGB_RED)) && btop(bd, 11, 11) == MAT(phys(RGB_RED)) &&
              btop(bd, 9, 9) == pic(9u * 16u + 9u),
          "FrameRect writes MATERIAL on the frame only");
    /* LineTo: the line's pixels, end point omitted */
    pen = w16_CreatePen(0, 1, RGB_GREEN);
    (void)w16_SelectObject(hd, pen);
    (void)w16_MoveTo(hd, 12, 0);
    (void)w16_LineTo(hd, 16, 0);
    CHECK(btop(bd, 12, 0) == MAT(phys(RGB_GREEN)) && btop(bd, 15, 0) == MAT(phys(RGB_GREEN)) &&
              bbelow(bd, 13, 0) == W16_PROV_NONE && btop(bd, 12, 1) == pic(28u),
          "LineTo writes MATERIAL on the line's pixels");
    (void)w16_SelectObject(hd, w16_GetStockObject(W16_BLACK_PEN));
    (void)w16_SetPixel(hd, 14, 14, RGB_YELLOW);
    CHECK(btop(bd, 14, 14) == MAT(phys(RGB_YELLOW)) && bbelow(bd, 14, 14) == W16_PROV_NONE &&
              btop(bd, 13, 14) == pic(14u * 16u + 13u),
          "SetPixel writes MATERIAL");
    /* a monochrome target: nothing */
    {
        uint16_t bm;
        uint16_t hm = mem_dc(8, 8, 1u, &bm);
        (void)w16_FillRect(hm, rect_in(r, 0, 0, 8, 8), red);
        (void)w16_SetPixel(hm, 1, 1, RGB_WHITE);
        CHECK(bmp(bm)->prov.top == NULL, "fills on a monochrome bitmap record nothing");
        free_mem_dc(hm, bm);
    }
    free_mem_dc(hsrc, bsrc);
    free_mem_dc(hd, bd);
    (void)w16_DeleteObject(red);
    (void)w16_DeleteObject(pat);
    (void)w16_DeleteObject(bpat);
    (void)w16_DeleteObject(pen);
}

/* ---- text ---------------------------------------------------------------------------------------------- */

static void test_text(void)
{
    static const char text[] = "Ag";
    uint16_t hd;
    uint16_t bd;
    uint16_t h;
    vptr_t s = block(0x100u, &h);
    int sys = w16_font_system_face();
    uint8_t fg;
    uint8_t bg;
    uint32_t bad = 0u;
    uint32_t glyphs = 0u;
    int32_t width;
    int16_t height;
    int x;
    int y;
    uint32_t k;
    fresh();
    sys = w16_font_system_face();
    for (k = 0; k < sizeof text; k++) {
        mem_wr8(fp_add(s, k), (uint8_t)text[k]);
    }
    hd = mem_dc(64, 32, 8u, &bd);
    (void)w16_SetTextColor(hd, RGB_RED);
    (void)w16_SetBkColor(hd, RGB_YELLOW);
    fg = phys(RGB_RED);
    bg = phys(RGB_YELLOW);
    CHECK(fg != bg, "distinct text colours");
    if (sys >= 0) {
        CHECK(w16_font_prov_face(sys) == 0, "the system face's provenance id is 0 (%d)", w16_font_prov_face(sys));
        width = w16_font_width(sys, (const uint8_t *)text, 2);
        height = w16_font_height(sys);
        (void)w16_TextOut(hd, 2, 3, s, 2);
        for (y = 3; y < 3 + height && y < 32; y++) {
            int32_t pen = 2;
            for (k = 0; k < 2u; k++) {
                int32_t cw = w16_font_width(sys, (const uint8_t *)text + k, 1);
                for (x = pen; x < pen + cw && x < 64; x++) {
                    uint8_t v = bmp(bd)->bits[y * 64 + x];
                    uint32_t want = v == fg ? w16_prov_glyph(0u, (uint8_t)text[k], (uint32_t)(x - pen), (uint32_t)(y - 3))
                                            : MAT(bg);
                    glyphs += v == fg;
                    if (btop(bd, x, y) != want || bbelow(bd, x, y) != W16_PROV_NONE) {
                        bad++;
                    }
                }
                pen += cw;
            }
        }
        CHECK(bad == 0u && glyphs > 0u && width > 0,
              "opaque TextOut: GLYPH(0, char, gx, gy) on %u glyph pixels, MATERIAL(bg) behind (%u wrong)",
              (unsigned)glyphs, (unsigned)bad);
        /* transparent: the background keeps its words */
        (void)w16_SetBkMode(hd, 1);
        (void)w16_SetPixel(hd, 40, 3, RGB_BLUE);
        (void)w16_FillRect(hd, rect_in(w16_scratch_alloc(8u), 38, 3, 64, 32), w16_GetStockObject(W16_WHITE_BRUSH));
        (void)w16_TextOut(hd, 38, 3, s, 1);
        bad = 0u;
        glyphs = 0u;
        for (y = 3; y < 3 + height && y < 32; y++) {
            for (x = 38; x < 38 + w16_font_width(sys, (const uint8_t *)text, 1) && x < 64; x++) {
                uint8_t v = bmp(bd)->bits[y * 64 + x];
                uint32_t want = v == fg ? w16_prov_glyph(0u, 'A', (uint32_t)(x - 38), (uint32_t)(y - 3))
                                        : MAT(phys(RGB_WHITE));
                glyphs += v == fg;
                if (btop(bd, x, y) != want) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0u && glyphs > 0u, "transparent TextOut: GLYPH on glyph pixels, the background keeps its "
                                        "words (%u wrong)", (unsigned)bad);
        /* a byte outside the face's range records the character drawn (the default character) */
        mem_wr8(s, 0x01u);
        (void)w16_TextOut(hd, 2, 3, s, 1);
        bad = 0u;
        for (y = 3; y < 3 + height && y < 32; y++) {
            for (x = 2; x < 34; x++) {
                uint32_t w = btop(bd, x, y);
                if (w16_prov_kind(w) == W16_PROV_GLYPH && w16_prov_glyph_char(w) == 0x01u) {
                    bad++;
                }
            }
        }
        CHECK(bad == 0u, "GLYPH names the glyph drawn, not a byte outside the face (%u)", (unsigned)bad);
    } else {
        printf("test_prov: no system font (vgasys.fon): TextOut's GLYPH checks skipped\n");
    }
    /* the chrome's Chicago through the rasteriser: face 63 */
    {
        W16Target t;
        W16Rect ch;
        uint32_t any = 0u;
        bad = 0u;
        (void)w16_FillRect(hd, rect_in(w16_scratch_alloc(8u), 0, 0, 64, 32), w16_GetStockObject(W16_WHITE_BRUSH));
        CHECK(w16_dc_target(hd, &t) == 0 && t.s.prov == &bmp(bd)->prov && t.s.pstride == 64,
              "w16_dc_target gives a colour bitmap's store");
        (void)w16_font_text(&t, W16_FONT_CHROME, 0, 0, (const uint8_t *)"W", 1, 0, fg, bg, &ch);
        for (k = 0; k < 64u * 32u; k++) {
            uint32_t w = bmp(bd)->prov.top[k];
            if (bmp(bd)->bits[k] == fg) {
                any++;
                if (w16_prov_kind(w) != W16_PROV_GLYPH || w16_prov_glyph_face(w) != 63u || w16_prov_glyph_char(w) != 'W') {
                    bad++;
                }
            }
        }
        CHECK(any > 0u && bad == 0u, "the chrome's Chicago records GLYPH face 63 (%u of %u wrong)", (unsigned)bad,
              (unsigned)any);
    }
    free_mem_dc(hd, bd);
    unblock(h);
}

/* ---- the screen ---------------------------------------------------------------------------------------- */

static void test_resize(void)
{
    uint16_t hs;
    uint16_t br[4];
    uint32_t *snap;
    uint32_t bad = 0u;
    vptr_t r = w16_scratch_alloc(8u);
    int x;
    int y;
    int i;
    fresh();
    hs = w16_GetDC(0u);
    br[0] = w16_CreateSolidBrush(RGB_RED);
    br[1] = w16_CreateSolidBrush(RGB_GREEN);
    br[2] = w16_CreateSolidBrush(RGB_BLUE);
    br[3] = w16_CreateSolidBrush(RGB_YELLOW);
    /* a pattern of words that differs by row and by column */
    for (i = 0; i < 48; i++) {
        (void)w16_FillRect(hs, rect_in(r, 0, i * 10, 640, i * 10 + 10), br[i & 3]);
    }
    for (i = 0; i < 64; i++) {
        (void)w16_FillRect(hs, rect_in(r, i * 10, (i * 7) % 480, i * 10 + 5, (i * 7) % 480 + 9), br[(i + 1) & 3]);
    }
    snap = (uint32_t *)malloc(640u * 480u * sizeof *snap);
    for (y = 0; y < 480; y++) {
        for (x = 0; x < 640; x++) {
            snap[y * 640 + x] = stop(x, y);
        }
    }
    w16_screen_resize(900, 600, 3u);
    for (y = 0; y < 600; y++) {
        for (x = 0; x < 900; x++) {
            uint32_t want = (x < 640 && y < 480) ? snap[y * 640 + x] : W16_PROV_NONE;
            if (stop(x, y) != want) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "a wider and taller screen keeps the rows' words and adds NONE (%u wrong)", (unsigned)bad);
    /* MODERN-11b: what a resize with the desktop's colour adds is the desktop, CHROME(DESKTOP, x, y) */
    w16_screen_resize(640, 480, 3u);
    w16_screen_resize(900, 600, phys(w16_desktop_rgb));
    bad = 0u;
    for (y = 0; y < 600; y++) {
        for (x = 0; x < 900; x++) {
            uint32_t want = (x < 640 && y < 480) ? snap[y * 640 + x]
                                                 : w16_prov_chrome(W16_CHROME_DESKTOP, (uint32_t)x, (uint32_t)y);
            if (stop(x, y) != want || sbelow(x, y) != W16_PROV_NONE) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "a resize with the desktop's colour adds CHROME(DESKTOP, x, y) (%u wrong)", (unsigned)bad);
    w16_screen_resize(500, 400, 3u);
    bad = 0u;
    for (y = 0; y < 400; y++) {
        for (x = 0; x < 500; x++) {
            if (stop(x, y) != snap[y * 640 + x]) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u, "a narrower and shorter screen keeps the rows' words (%u wrong)", (unsigned)bad);
    w16_screen_resize(640, 480, 3u);
    free(snap);
    for (i = 0; i < 4; i++) {
        (void)w16_DeleteObject(br[i]);
    }
    (void)w16_ReleaseDC(0u, hs);
}

/* MODERN-11b: the reset's desktop fill is CHROME(DESKTOP, x, y), at the reset with the switch on, and when the
 * switch comes on after the reset before anything was drawn; not after a draw (a late switch starts from NONE) */
static void test_desktop(void)
{
    uint32_t bad = 0u;
    int x;
    int y;
    fresh();
    for (y = 0; y < 480; y++) {
        for (x = 0; x < 640; x++) {
            if (stop(x, y) != w16_prov_chrome(W16_CHROME_DESKTOP, (uint32_t)x, (uint32_t)y) ||
                sbelow(x, y) != W16_PROV_NONE) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u && w16_screen()[123 * W16_SCREEN_W + 456] == phys(w16_desktop_rgb),
          "a reset with the switch on: the desktop's fill is CHROME(DESKTOP, x, y) (%u wrong)", (unsigned)bad);
    w16_prov_enable(0);
    fresh();
    w16_prov_enable(1);
    CHECK(stop(0, 0) == w16_prov_chrome(W16_CHROME_DESKTOP, 0u, 0u) &&
              stop(639, 479) == w16_prov_chrome(W16_CHROME_DESKTOP, 639u, 479u),
          "the switch on after the reset, nothing drawn: the desktop is claimed");
    w16_prov_enable(0);
    fresh();
    {
        uint16_t hs = w16_GetDC(0u);
        (void)w16_FillRect(hs, rect_in(w16_scratch_alloc(8u), 0, 0, 8, 8), w16_GetStockObject(W16_BLACK_BRUSH));
        (void)w16_ReleaseDC(0u, hs);
    }
    w16_prov_enable(1);
    CHECK(stop(0, 0) == W16_PROV_NONE && stop(320, 240) == W16_PROV_NONE,
          "the switch on after a draw: the screen starts from NONE");
}

/* MODERN-11b: w16_prov_screen_claim_fills (the small map's probes) relabels NONE words as MATERIAL(the screen's byte)
 * and keeps every claim, inside the rectangle only */
static void test_claim_fills(void)
{
    W16Rect r = { 10, 10, 30, 20 };
    W16Rect off = { 630, 470, 700, 500 };
    W16Rect pr = { 12, 12, 14, 14 };
    uint32_t bad = 0u;
    int x;
    int y;
    fresh();
    w16_prov_screen_free();                   /* every word NONE */
    for (y = 0; y < 40; y++) {
        for (x = 0; x < 40; x++) {
            w16_screen()[y * W16_SCREEN_W + x] = (uint8_t)(10 + x + y);
        }
    }
    w16_prov_screen_fill(&pr, w16_prov_pic(3u, 4u, 5u));
    w16_prov_screen_claim_fills(&r);
    w16_prov_screen_claim_fills(&off);
    for (y = 0; y < 40; y++) {
        for (x = 0; x < 40; x++) {
            int in = x >= 10 && x < 30 && y >= 10 && y < 20;
            int pic = x >= 12 && x < 14 && y >= 12 && y < 14;
            uint32_t want = pic ? w16_prov_pic(3u, 4u, 5u) : in ? MAT((uint32_t)(10 + x + y)) : W16_PROV_NONE;
            bad += stop(x, y) != want;
        }
    }
    CHECK(bad == 0u && stop(635, 475) == MAT(w16_screen()[475 * W16_SCREEN_W + 635]),
          "claim_fills: NONE inside the rectangle becomes MATERIAL(byte), claims and the outside stay (%u wrong)",
          (unsigned)bad);
}

/* ---- the window manager's chrome ------------------------------------------------------------------------ */

/* w16_nc_fill_rgb outside an element NONE, inside one CHROME(element, x, y) from the element's origin; the
 * uncovered desktop CHROME(DESKTOP, x, y) from the screen origin (w16_set_screen_size exposes it) */
static void test_chrome(void)
{
    W16Rgn *vis = (W16Rgn *)malloc(sizeof *vis);
    W16Rect el = { 100, 50, 140, 70 };
    uint16_t hs;
    uint32_t bad = 0u;
    int x;
    int y;
    fresh();
    hs = w16_GetDC(0u);
    (void)w16_FillRect(hs, rect_in(w16_scratch_alloc(8u), 90, 40, 160, 90), w16_GetStockObject(W16_BLACK_BRUSH));
    vis->n = 1;
    vis->r[0].l = 0;
    vis->r[0].t = 0;
    vis->r[0].r = 640;
    vis->r[0].b = 480;
    w16_nc_fill_rgb(vis, 90, 40, 100, 50, RGB_WHITE);
    CHECK(stop(90, 40) == W16_PROV_NONE && stop(99, 49) == W16_PROV_NONE && stop(100, 50) == MAT(phys(RGB_BLACK)),
          "an explicit-RGB chrome fill outside an element records NONE");
    w16_nc_element(W16_CHROME_POPUP_ITEM, &el);
    w16_nc_fill_rgb(vis, el.l, el.t, el.r, el.b, RGB_WHITE);
    w16_nc_element(W16_CHROME_NONE, NULL);
    for (y = el.t; y < el.b; y++) {
        for (x = el.l; x < el.r; x++) {
            if (stop(x, y) != w16_prov_chrome(W16_CHROME_POPUP_ITEM, (uint32_t)(x - el.l), (uint32_t)(y - el.t)) ||
                sbelow(x, y) != W16_PROV_NONE) {
                bad++;
            }
        }
    }
    CHECK(bad == 0u && stop(140, 70) == MAT(phys(RGB_BLACK)),
          "inside an element a chrome fill records CHROME(element, x, y) from the element's origin (%u wrong)",
          (unsigned)bad);
    w16_nc_fill_rgb(vis, 150, 80, 160, 90, RGB_WHITE);
    CHECK(stop(150, 80) == W16_PROV_NONE, "ending the element returns to NONE");
    /* the uncovered desktop */
    w16_set_screen_size(800, 600);
    CHECK(W16_SCREEN_W == 800 && stop(700, 500) == w16_prov_chrome(W16_CHROME_DESKTOP, 700u, 500u) &&
              stop(0, 0) == w16_prov_chrome(W16_CHROME_DESKTOP, 0u, 0u) && sbelow(700, 500) == W16_PROV_NONE,
          "the uncovered desktop records CHROME(DESKTOP, x, y) from the screen origin (%08X)",
          (unsigned)stop(700, 500));
    w16_set_screen_size(640, 480);
    (void)w16_ReleaseDC(0u, hs);
    free(vis);
}

/* ---- P0 and the switch's off ---------------------------------------------------------------------------- */

static void test_same_pixels(const uint8_t hash_off[32])
{
    uint8_t hash_on[32];
    int rec = 0;
    char a[65];
    char b[65];
    int i;
    w16_prov_enable(1);
    fixture(hash_on, &rec);
    for (i = 0; i < 32; i++) {
        snprintf(a + 2 * i, 3, "%02x", hash_off[i]);
        snprintf(b + 2 * i, 3, "%02x", hash_on[i]);
    }
    CHECK(rec, "the fixture with the switch on records words on the screen and in a bitmap");
    CHECK(memcmp(hash_on, hash_off, 32u) == 0,
          "P0: the screen, bitmaps, blocks, clock and queue are the same with the switch off and on "
          "(off %s, on %s)", a, b);
    printf("test_prov: fixture SHA-256 %s (switch off and on)\n", a);
}

static void test_disable(void)
{
    uint16_t hd;
    uint16_t bd;
    uint16_t h;
    vptr_t p;
    w16_prov_enable(1);
    hd = mem_dc(8, 8, 8u, &bd);
    (void)w16_SetPixel(hd, 1, 1, RGB_RED);
    p = block(0x100u, &h);
    w16_prov_set(p, MAT(3u), W16_PROV_NONE);
    (void)w16_FillRect(w16_GetDC(0u), rect_in(w16_scratch_alloc(8u), 0, 0, 8, 8), w16_GetStockObject(W16_BLACK_BRUSH));
    CHECK(bmp(bd)->prov.top != NULL && w16_prov_block_count() == 1u && w16_prov_screen_top() != NULL,
          "with the switch on the stores exist");
    w16_prov_enable(0);
    CHECK(bmp(bd)->prov.top == NULL && bmp(bd)->prov.below == NULL && w16_prov_block_count() == 0u &&
              w16_prov_screen_top() == NULL && w16_prov_get(p, 0) == W16_PROV_NONE,
          "w16_prov_enable(0) frees every bitmap plane, block shadow and screen plane");
    free_mem_dc(hd, bd);
    unblock(h);
}

int main(int argc, char **argv)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint8_t hash_off[32];
    if (argc < 3) {
        fprintf(stderr, "usage: test_prov <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return 1;
    }
    free(data);
    test_word();
    fresh();
    test_off(hash_off);
    w16_prov_enable(1);
    test_blocks();
    test_bits();
    test_blit();
    test_masked();
    test_fills();
    test_text();
    test_resize();
    test_desktop();
    test_claim_fills();
    test_chrome();
    test_same_pixels(hash_off);
    test_disable();
    w16_prov_enable(0);
    vm_shutdown();
    printf("test_prov: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
