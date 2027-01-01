/*
 * prov.h - the provenance planes of the Win16 emulation (portable C; MODERN-02a, the w16 planes of
 * docs/modern-provenance-design.md sections 3 and 4 "GDI"; D3 of
 * docs/graphics-mods-modern-custom-plan-20261102.md).
 *
 * Beside every 8-bit pixel w16 draws (the virtual screen, colour memory bitmaps) and every byte of an
 * emulated GlobalAlloc block, the planes keep a 32-bit word saying which source drew it: `top` the
 * pixel itself, `below` the layer under a keyed (transparent-colour) draw.  The Modern compositor
 * (MODERN-03) reads the screen's planes and checks each word against the screen's index byte
 * before it substitutes art (design 4 "Verification"); a stale or missing word costs only the Modern
 * art of that pixel.
 *
 * The word (design 3).  Bits 31..29 give the kind; the fields are packed below it, low-aligned:
 *   NONE      0  every other bit 0
 *   PIC       1  picture index 28..21 (8 bits; a fixed table of the 199 ids), x 20..10 (11), y 9..0 (10)
 *   TILE      2  dictionary id 28..10 (19 bits), x 9..5 (5), y 4..0 (5)
 *   GLYPH     3  face 24..19 (6 bits; w16_font_prov_face), char 18..11 (8), gx 10..6 (5), gy 5..0 (6);
 *                bits 28..25 are 0
 *   MATERIAL  4  physical palette index 7..0 (8 bits); bits 28..8 are 0
 *   CHROME    5  window-manager element 28..23 (6 bits; W16_CHROME_* below), x 22..11 (12), y 10..0 (11):
 *                the pixel's place inside the element's rectangle (the element's origin is the pixel's
 *                screen point minus (x, y); its extent is the run of words of the same element)
 *   CURSOR    6  reserved (not written yet): cursor id 28..10 (19 bits), x 9..5 (5), y 4..0 (5)
 *   EXT       7  an extension word: payload 28..0 (29 bits) indexes a side table, for kinds added later
 * (docs/modern-pack-format.md, the user's rule of 2026-11-02: a pack can replace every visual
 * resource, so every kind of pixel has a kind here; this phase writes NONE, PIC/TILE only through
 * blits and block shadows, GLYPH, MATERIAL and CHROME.)
 * The pack helpers mask each field to its width; callers that can exceed a width test it first (a
 * glyph cell beyond 32 x 64 pixels records NONE, gdi_font.c draw_run; a chrome position beyond its
 * field is clamped to the field's largest value).
 *
 * Chrome elements (user_wnd.c, user_menutrack.c, user_ctl.c; the manifest's `chrome` section names
 * them, w16_prov_chrome_name).  Wherever the window manager draws a known element (with either skin,
 * the Windows 3.1 look or the System 7 skin) its fills record CHROME(element, x, y) instead of
 * MATERIAL, so a pack can replace the chrome itself; text on it records GLYPH (the chrome's face: the
 * system font, or Chicago under the System 7 skin); a fill outside a known element records MATERIAL,
 * and an explicit-RGB fill outside one NONE:
 *    1 desktop             the desktop's fill (origin the screen's)
 *    2 frame.active        3 frame.inactive      the border, dialog or sizing frame and what the caption,
 *                                                menu bar and scroll bars leave of the non-client area
 *                                                (origin the window rectangle's)
 *    4 caption.active      5 caption.inactive    the title bar with its line below
 *    6 sysbox              7 sysbox.open         the system-menu box (open: its menu selected)
 *    8 minbox              9 minbox.pressed
 *   10 maxbox             11 maxbox.pressed
 *   12 restorebox         13 restorebox.pressed
 *   14 menubar            15 menubar.hilite      the bar; a selected bar item's rectangle
 *   16 vscroll.track      17 vscroll.up          18 vscroll.up.pressed
 *   19 vscroll.down       20 vscroll.down.pressed 21 vscroll.thumb
 *   22 hscroll.track      23 hscroll.left        24 hscroll.left.pressed
 *   25 hscroll.right      26 hscroll.right.pressed 27 hscroll.thumb   (track: the whole bar under its parts)
 *   28 sizebox            the box where the two scroll bars meet (System 7 skin)
 *   29 icon               a minimized window's icon rectangle
 *   30 icontitle.active   31 icontitle.inactive
 *   32 popup              a popup menu's frame (the rectangle under its items)
 *   33 popup.item         34 popup.item.hilite   35 popup.separator    36 popup.shadow
 *   37 button.push        38 button.push.pressed 39 button.default     40 button.default.pressed
 *   41 edit.frame         an EDIT control's frame
 *   42 checkbox           43 radio               (reserved: the game creates no such controls)
 *   44 listbox.hilite     a LISTBOX's selected item (its rectangle, the focus dots on it included; MODERN-54)
 *   45 listbox.focus      the focus rectangle's ring on an item that is not selected (MODERN-54)
 *   46..63                reserved
 * Element 0 is never written ("no element").
 *
 * The rules of this phase (design 4 "GDI"):
 *  - an opaque write sets `below` to NONE: solid fills, lines and SetPixel write MATERIAL(index),
 *    a pattern brush of one index MATERIAL(index) too (MODERN-11b), a pattern of several indices
 *    NONE, glyph pixels GLYPH and an opaque text background MATERIAL(bg); the window
 *    manager's fills CHROME inside a known element (below), else MATERIAL(index), and an explicit-RGB
 *    fill (w16_nc_fill_rgb) outside an element NONE; a dither outside an element NONE;
 *  - BitBlt SRCCOPY copies `top` and `below` from the source (NONE from a source without planes or a
 *    monochrome source); a monochrome destination records nothing; SRCAND and SRCINVERT, and the
 *    other read-modify-write writers (the caret's and the move outline's inversions), leave the planes;
 *  - CreateBitmap(lpvBits), SetBitmapBits and CreateDIBitmap import each pixel's words from the block
 *    shadow at its byte; GetBitmapBits exports them (row padding NONE);
 *  - keyed draws are the core's (MODERN-02b probes), so `below` is only copied here, never derived.
 *
 * P0 (absolute).  Nothing here reads or changes emulated memory, the virtual clock, the message queue
 * or any 8-bit pixel: the planes are host memory beside them, so a run with the switch on draws the
 * same pixels and the same core frame trace as with it off (tests/test_prov.c compares the screen
 * hashes).  With the switch off nothing is allocated (no table, no plane) and each primitive pays one
 * branch: the surface's `prov` is NULL (w16_dc_target sets it only while on).
 *
 * Enabling (design 3).  w16_prov_enable(1) before the core runs (present_profiles_init when a
 * Modern pack is found); provenance depends on the drawing history, so a late switch on only starts
 * from NONE.  w16_prov_enable(0) frees every plane and shadow.
 *
 * Memory (design 8): the screen planes are created at the largest screen (W16_SCREEN_MAX_W x
 * W16_SCREEN_MAX_H words, 17.4 MB each) on their first word other than NONE, `below` only when a blit
 * copies a non-NONE below; a bitmap's planes w*h words each, a block's its size in words, likewise
 * lazily.  A block shadow is a host copy of nothing: it only describes the block's bytes.
 */
#ifndef CIV_W16_PROV_H
#define CIV_W16_PROV_H

#include <stdint.h>

#include "vm.h"
#include "w16_int.h"

/* ---- the word (design 3) ------------------------------------------------------------------------ */
#define W16_PROV_NONE 0u
#define W16_PROV_PIC 1u
#define W16_PROV_TILE 2u
#define W16_PROV_GLYPH 3u
#define W16_PROV_MATERIAL 4u
#define W16_PROV_CHROME 5u
#define W16_PROV_CURSOR 6u             /* reserved */
#define W16_PROV_EXT 7u
#define W16_PROV_KIND_SHIFT 29

/* chrome elements (header) */
enum {
    W16_CHROME_NONE = 0,
    W16_CHROME_DESKTOP = 1,
    W16_CHROME_FRAME_ACTIVE = 2,
    W16_CHROME_FRAME_INACTIVE = 3,
    W16_CHROME_CAPTION_ACTIVE = 4,
    W16_CHROME_CAPTION_INACTIVE = 5,
    W16_CHROME_SYSBOX = 6,
    W16_CHROME_SYSBOX_OPEN = 7,
    W16_CHROME_MINBOX = 8,
    W16_CHROME_MINBOX_PRESSED = 9,
    W16_CHROME_MAXBOX = 10,
    W16_CHROME_MAXBOX_PRESSED = 11,
    W16_CHROME_RESTOREBOX = 12,
    W16_CHROME_RESTOREBOX_PRESSED = 13,
    W16_CHROME_MENUBAR = 14,
    W16_CHROME_MENUBAR_HILITE = 15,
    W16_CHROME_VSCROLL_TRACK = 16,
    W16_CHROME_VSCROLL_UP = 17,
    W16_CHROME_VSCROLL_UP_PRESSED = 18,
    W16_CHROME_VSCROLL_DOWN = 19,
    W16_CHROME_VSCROLL_DOWN_PRESSED = 20,
    W16_CHROME_VSCROLL_THUMB = 21,
    W16_CHROME_HSCROLL_TRACK = 22,
    W16_CHROME_HSCROLL_LEFT = 23,
    W16_CHROME_HSCROLL_LEFT_PRESSED = 24,
    W16_CHROME_HSCROLL_RIGHT = 25,
    W16_CHROME_HSCROLL_RIGHT_PRESSED = 26,
    W16_CHROME_HSCROLL_THUMB = 27,
    W16_CHROME_SIZEBOX = 28,
    W16_CHROME_ICON = 29,
    W16_CHROME_ICONTITLE_ACTIVE = 30,
    W16_CHROME_ICONTITLE_INACTIVE = 31,
    W16_CHROME_POPUP = 32,
    W16_CHROME_POPUP_ITEM = 33,
    W16_CHROME_POPUP_ITEM_HILITE = 34,
    W16_CHROME_POPUP_SEPARATOR = 35,
    W16_CHROME_POPUP_SHADOW = 36,
    W16_CHROME_BUTTON_PUSH = 37,
    W16_CHROME_BUTTON_PUSH_PRESSED = 38,
    W16_CHROME_BUTTON_DEFAULT = 39,
    W16_CHROME_BUTTON_DEFAULT_PRESSED = 40,
    W16_CHROME_EDIT_FRAME = 41,
    W16_CHROME_CHECKBOX = 42,
    W16_CHROME_RADIO = 43,
    W16_CHROME_LISTBOX_HILITE = 44,    /* MODERN-54 */
    W16_CHROME_LISTBOX_FOCUS = 45,     /* MODERN-54 */
    W16_CHROME_COUNT = 46              /* ids below 64; 46..63 reserved */
};
/* the element's manifest name ("caption.active"; NULL for 0 and the reserved ids) */
const char *w16_prov_chrome_name(uint32_t element);

#define W16_PROV_PIC_IDS 199u          /* the picture table's size (MODERN-02b fills it) */
#define W16_PROV_GLYPH_W 32            /* a glyph cell's largest encodable width (gx 5 bits) */
#define W16_PROV_GLYPH_H 64            /* and height (gy 6 bits) */
#define W16_PROV_FACE_CHROME 63        /* GLYPH's face of the System 7 chrome's Chicago */
#define W16_PROV_FACE_NONE 0xFF        /* a face without an id: its glyphs record NONE */

static inline uint32_t w16_prov_kind(uint32_t w)
{
    return w >> W16_PROV_KIND_SHIFT;
}

static inline uint32_t w16_prov_pic(uint32_t id, uint32_t x, uint32_t y)
{
    return (W16_PROV_PIC << W16_PROV_KIND_SHIFT) | ((id & 0xFFu) << 21) | ((x & 0x7FFu) << 10) | (y & 0x3FFu);
}
static inline uint32_t w16_prov_pic_id(uint32_t w)
{
    return (w >> 21) & 0xFFu;
}
static inline uint32_t w16_prov_pic_x(uint32_t w)
{
    return (w >> 10) & 0x7FFu;
}
static inline uint32_t w16_prov_pic_y(uint32_t w)
{
    return w & 0x3FFu;
}

static inline uint32_t w16_prov_tile(uint32_t dict, uint32_t x, uint32_t y)
{
    return (W16_PROV_TILE << W16_PROV_KIND_SHIFT) | ((dict & 0x7FFFFu) << 10) | ((x & 0x1Fu) << 5) | (y & 0x1Fu);
}
static inline uint32_t w16_prov_tile_dict(uint32_t w)
{
    return (w >> 10) & 0x7FFFFu;
}
static inline uint32_t w16_prov_tile_x(uint32_t w)
{
    return (w >> 5) & 0x1Fu;
}
static inline uint32_t w16_prov_tile_y(uint32_t w)
{
    return w & 0x1Fu;
}

static inline uint32_t w16_prov_glyph(uint32_t face, uint32_t ch, uint32_t gx, uint32_t gy)
{
    return (W16_PROV_GLYPH << W16_PROV_KIND_SHIFT) | ((face & 0x3Fu) << 19) | ((ch & 0xFFu) << 11) |
           ((gx & 0x1Fu) << 6) | (gy & 0x3Fu);
}
static inline uint32_t w16_prov_glyph_face(uint32_t w)
{
    return (w >> 19) & 0x3Fu;
}
static inline uint32_t w16_prov_glyph_char(uint32_t w)
{
    return (w >> 11) & 0xFFu;
}
static inline uint32_t w16_prov_glyph_x(uint32_t w)
{
    return (w >> 6) & 0x1Fu;
}
static inline uint32_t w16_prov_glyph_y(uint32_t w)
{
    return w & 0x3Fu;
}

static inline uint32_t w16_prov_material(uint32_t index)
{
    return (W16_PROV_MATERIAL << W16_PROV_KIND_SHIFT) | (index & 0xFFu);
}
static inline uint32_t w16_prov_material_index(uint32_t w)
{
    return w & 0xFFu;
}

static inline uint32_t w16_prov_chrome(uint32_t element, uint32_t x, uint32_t y)
{
    return (W16_PROV_CHROME << W16_PROV_KIND_SHIFT) | ((element & 0x3Fu) << 23) | ((x & 0xFFFu) << 11) |
           (y & 0x7FFu);
}
static inline uint32_t w16_prov_chrome_element(uint32_t w)
{
    return (w >> 23) & 0x3Fu;
}
static inline uint32_t w16_prov_chrome_x(uint32_t w)
{
    return (w >> 11) & 0xFFFu;
}
static inline uint32_t w16_prov_chrome_y(uint32_t w)
{
    return w & 0x7FFu;
}

static inline uint32_t w16_prov_cursor(uint32_t id, uint32_t x, uint32_t y)
{
    return (W16_PROV_CURSOR << W16_PROV_KIND_SHIFT) | ((id & 0x7FFFFu) << 10) | ((x & 0x1Fu) << 5) | (y & 0x1Fu);
}
static inline uint32_t w16_prov_cursor_id(uint32_t w)
{
    return (w >> 10) & 0x7FFFFu;
}
static inline uint32_t w16_prov_cursor_x(uint32_t w)
{
    return (w >> 5) & 0x1Fu;
}
static inline uint32_t w16_prov_cursor_y(uint32_t w)
{
    return w & 0x1Fu;
}

static inline uint32_t w16_prov_ext(uint32_t payload)
{
    return (W16_PROV_EXT << W16_PROV_KIND_SHIFT) | (payload & 0x1FFFFFFFu);
}
static inline uint32_t w16_prov_ext_payload(uint32_t w)
{
    return w & 0x1FFFFFFFu;
}

/* ---- the switch ------------------------------------------------------------------------------- */
extern int w16_prov_on;                 /* read once per primitive (through the surface's prov) */
void w16_prov_enable(int on);           /* 0 frees every plane and shadow */

/* ---- stores (W16ProvStore, w16_int.h) ----------------------------------------------------------- */
/* the plane, created (n words of NONE) when absent; NULL when the store is NULL */
uint32_t *w16_prov_store_top(W16ProvStore *st);
uint32_t *w16_prov_store_below(W16ProvStore *st);
void w16_prov_store_free(W16ProvStore *st);          /* both planes; n stays */

/* ---- surface writes (surface coordinates inside the surface; nothing when s->prov is NULL) ------- */
/* an opaque write of `word` over r: top = word, below = NONE */
void w16_prov_fill(const W16Surf *s, const W16Rect *r, uint32_t word);
/* the same for one pixel */
void w16_prov_put(const W16Surf *s, int32_t x, int32_t y, uint32_t word);
/* an opaque write of chrome `element` over r whose origin (surface coordinates) is (ox, oy): each
 * pixel CHROME(element, x - ox, y - oy), clamped to the fields; below NONE */
void w16_prov_fill_chrome(const W16Surf *s, const W16Rect *r, uint32_t element, int32_t ox, int32_t oy);

/* ---- the screen's planes (gdi_pal.c; design 3 "The screen") ------------------------------------- */
/* the screen's store while the switch is on, else NULL (w16_dc_target and USER's screen writers) */
W16ProvStore *w16_prov_screen_store(void);
/* For the presentation, read only: the planes, rows W16_SCREEN_W words apart, or NULL when the switch
 * is off or the plane holds only NONE. */
const uint32_t *w16_prov_screen_top(void);
const uint32_t *w16_prov_screen_below(void);
/* USER's direct screen writers (user_wnd.c): an opaque write of `word` over r (screen coordinates,
 * clipped to the screen); nothing while the switch is off */
void w16_prov_screen_fill(const W16Rect *r, uint32_t word);
/* the same with CHROME(element, x - ox, y - oy) (w16_prov_fill_chrome) */
void w16_prov_screen_chrome(const W16Rect *r, uint32_t element, int32_t ox, int32_t oy);
/* MODERN-11b: inside r (screen coordinates, clipped to the screen), every `top` word that is NONE becomes
 * MATERIAL(the screen's index byte there) (a relabelling: `below` is left as it is); claimed words stay.  For a core drawer whose whole
 * output is palette fills written byte by byte (the small map's DrawSmTiles and PlotSmMapSquare: pmod_probe.c, at
 * their exits); nothing while the switch is off */
void w16_prov_screen_claim_fills(const W16Rect *r);
/* the menu loop's bits under a popup (user_menutrack.c): a host copy of both planes in r (2 words per
 * pixel, top then below, rows r's width apart), NULL when the switch is off or there are no planes; its
 * restore inside c (a part of r) puts them back, every word NONE from a NULL copy */
uint32_t *w16_prov_screen_save(const W16Rect *r);
void w16_prov_screen_restore(const uint32_t *save, const W16Rect *r, const W16Rect *c);

/* ---- block shadows (design 3 "Block shadows") --------------------------------------------------- */
/* Per vm block, indexed by its first selector: `top` and `below` of block_size bytes rounded to the
 * block's allocation, created lazily, freed with the block (vm_block_free) and at vm_init/vm_shutdown.
 * The byte at sel:off of a block whose first selector is first has the index
 * ((sel - first) / 8) * 0x10000 + off. */
uint32_t w16_prov_get(vptr_t p, int below);                         /* NONE: no shadow or not a block */
void w16_prov_set(vptr_t p, uint32_t top, uint32_t below);          /* nothing outside a block */
uint32_t w16_prov_block_get(uint16_t first_sel, uint32_t index, int below);
void w16_prov_block_set(uint16_t first_sel, uint32_t index, uint32_t top, uint32_t below);
/* The block's plane for bulk work (MODERN-02b's probes): NULL when there is none and `create` is 0,
 * or when first_sel is not a live block's first selector; *n its words. */
uint32_t *w16_prov_block_plane(uint16_t first_sel, int below, int create, uint32_t *n);
/* the block and index of an emulated address: 0, or -1 when p is not in a live block */
int w16_prov_addr(vptr_t p, uint16_t *first_sel, uint32_t *index);
/* MODERN-02b, the memory movers (design 4 "Core", correction 10.2): the words of n bytes copied from
 * src to dst as the bytes were (memmove order: overlapping ranges give the source's words), opaque:
 * top and below both copied.  huge 1: the addresses cross 64 KB tiles as hmemcpy's (AHINCR, the
 * block's index continues); 0: a far copy whose offset wraps inside its tile (memcpy, movedata,
 * movmem).  A source outside a block or without a shadow gives NONE; a destination outside a block
 * records nothing.  Called by hmemcpy (kernel_misc.c) and the runtime's movers (rt_mem.c) after the
 * bytes moved, only while the switch is on. */
void w16_prov_copy(vptr_t dst, vptr_t src, uint32_t n, int huge);
/* the same for a fill of n bytes at dst (far, the offset wrapping): top = word, below = NONE
 * (setmem/_fsetmem and so memset: MATERIAL(value)) */
void w16_prov_fill_bytes(vptr_t dst, uint32_t n, uint32_t word);
/* vm.c: a block is released / every block is forgotten */
void w16_prov_block_freed(uint16_t first_sel);
void w16_prov_vm_reset(void);

/* ---- the other stores, for w16_prov_enable(0) and tests ------------------------------------------ */
void w16_prov_screen_free(void);        /* gdi_pal.c */
/* gdi_pal.c, MODERN-11b: while the screen holds only the reset's desktop fill (nothing drawn since), its
 * words become CHROME(DESKTOP, x, y); w16_prov_enable(1) calls it, so a switch on after the reset and
 * before the first draw still claims the desktop */
void w16_prov_screen_desktop(void);
void w16_prov_bitmaps_free(void);       /* gdi_obj.c: every bitmap's planes */
/* tests: the number of block shadows that hold at least one plane */
uint32_t w16_prov_block_count(void);

/* ---- the presentation's names (MODERN-02b/03) ------------------------------------------------------ */
/* present/ names nothing w16_ but the w16q_ queries (tests/harness/obs_lint.py); the planes are presentation
 * memory beside the emulation (the core never reads them), so the Modern probes and compositor reach them through
 * these aliases.  w16q_prov_enable is the host's (present_modern_prepare, outside the observer's guard). */
static inline int w16q_prov_on(void) { return w16_prov_on; }
static inline void w16q_prov_enable(int on) { w16_prov_enable(on); }
static inline uint32_t w16q_prov_kind(uint32_t w) { return w16_prov_kind(w); }
static inline uint32_t w16q_prov_pic(uint32_t id, uint32_t x, uint32_t y) { return w16_prov_pic(id, x, y); }
static inline uint32_t w16q_prov_pic_id(uint32_t w) { return w16_prov_pic_id(w); }
static inline uint32_t w16q_prov_pic_x(uint32_t w) { return w16_prov_pic_x(w); }
static inline uint32_t w16q_prov_pic_y(uint32_t w) { return w16_prov_pic_y(w); }
static inline uint32_t w16q_prov_tile(uint32_t d, uint32_t x, uint32_t y) { return w16_prov_tile(d, x, y); }
static inline uint32_t w16q_prov_tile_dict(uint32_t w) { return w16_prov_tile_dict(w); }
static inline uint32_t w16q_prov_tile_x(uint32_t w) { return w16_prov_tile_x(w); }
static inline uint32_t w16q_prov_tile_y(uint32_t w) { return w16_prov_tile_y(w); }
static inline uint32_t w16q_prov_material(uint32_t index) { return w16_prov_material(index); }
static inline uint32_t w16q_prov_material_index(uint32_t w) { return w16_prov_material_index(w); }
static inline uint32_t w16q_prov_glyph_face(uint32_t w) { return w16_prov_glyph_face(w); }
static inline uint32_t w16q_prov_glyph_char(uint32_t w) { return w16_prov_glyph_char(w); }
static inline uint32_t w16q_prov_glyph_x(uint32_t w) { return w16_prov_glyph_x(w); }
static inline uint32_t w16q_prov_glyph_y(uint32_t w) { return w16_prov_glyph_y(w); }
static inline uint32_t w16q_prov_chrome_element(uint32_t w) { return w16_prov_chrome_element(w); }
static inline uint32_t w16q_prov_chrome_x(uint32_t w) { return w16_prov_chrome_x(w); }
static inline uint32_t w16q_prov_chrome_y(uint32_t w) { return w16_prov_chrome_y(w); }
static inline uint32_t w16q_prov_glyph(uint32_t f, uint32_t c, uint32_t x, uint32_t y) { return w16_prov_glyph(f, c, x, y); }
static inline uint32_t w16q_prov_chrome(uint32_t e, uint32_t x, uint32_t y) { return w16_prov_chrome(e, x, y); }
static inline const char *w16q_prov_chrome_name(uint32_t element) { return w16_prov_chrome_name(element); }
static inline const uint32_t *w16q_prov_screen_top(void) { return w16_prov_screen_top(); }
static inline const uint32_t *w16q_prov_screen_below(void) { return w16_prov_screen_below(); }
static inline void w16q_prov_screen_claim_fills(const W16Rect *r) { w16_prov_screen_claim_fills(r); }
static inline uint32_t *w16q_prov_block_plane(uint16_t first_sel, int below, int create, uint32_t *n)
{
    return w16_prov_block_plane(first_sel, below, create, n);
}
static inline int w16q_prov_addr(vptr_t p, uint16_t *first_sel, uint32_t *index)
{
    return w16_prov_addr(p, first_sel, index);
}

#endif /* CIV_W16_PROV_H */
