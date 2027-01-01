/*
 * pdos_ui.h - the DOS program's drawing helpers above the driver (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 4.3): outline, bevel, box, texture, panel and the ornamental
 * border, transcribed from the root listing.  They draw on a PdosPort of a machine; the tiles of the
 * texture and the border are copied from page 2, whose art the machine holds from its start
 * (O5:1484..14A4: G#20 of SP299.PIC's rectangle 160, 50, 160 x 150 to page 2; E.9.2).  The menu box
 * model (R:1D05:0031, 0475; draft B 4.4) is extension D4b2b2's.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_UI_H
#define PDOS_UI_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_draw.h"
#include "pdos_rand.h"

/* R:1DC4:007C: v limited to lo..hi (signed) */
int16_t pdos_clamp16(int16_t v, int16_t lo, int16_t hi);

/* R:1D05:0A05 outline: the rectangle (x, y) .. (x + w, y + h), inclusive, in four lines (top,
 * bottom, right, left) of colour c */
void pdos_outline(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c);
/* R:1D05:0A66 bevel: top c2 (x, y)..(x + w, y), bottom c1 (x, y + h)..(x + w, y + h), right c2
 * (x + w, y)..(x + w, y + h), left c1 (x, y + 1)..(x, y + h) */
void pdos_bevel(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c1, uint16_t c2);
/* R:1DC4:03CE texture: with the machine's vga (DGROUP:D762) 0 a fill of colour 7; else the 32 x 16
 * stone tile at page 2 (288, 120) copied over (x, y, w, h) in strips of at most 16 rows and 32
 * columns */
void pdos_texture(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h);
/* R:0238:1BB2 panel: texture, then bevel (x, y, w - 1, h - 1, 15, 8) */
void pdos_panel(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h);
/* R:1D05:096C box: fill (x + 1, y + 1) w x h with c (the texture when c is 7 and the machine's
 * box_texture, DGROUP:2F98, is not 0), p->bg = c, bevel (x + 1, y + 1, w, h, 15, 8), black
 * outline (x, y, w + 2, h + 2) */
void pdos_box(PdosMach *m, PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c);
/* R:0866:260E ornamental border: random(2) picks the tile set at page 2 (192 or 224, 120); four
 * corner tiles and the 23 + 23 side and 38 + 38 top and bottom 8 x 8 tiles on the whole screen
 * (the rectangle 0, 0, 320, 200) */
void pdos_border(PdosMach *m, PdosPort *p, PdosRand *rng);

/* ---- the menu box model R:1D05:0031 / 0475 (draft B 4.4, C's B-3; extension D4b2b2) ------------------
 * One pure model for every DOS menu box: the boxes a C program draws with no core control behind it
 * (the title box, C.7; the T4 setup page, B 11.5) and, later, the R re-skins of core menus (B 11.2).
 * The text is given as lines (each a NUL-terminated DOS-drawable byte string without its line feed:
 * the listing's string with every line ended by 0Ah).  A line whose first byte is a space or '_' is an
 * item (R:1D05:04EF..04F5), its hotkey the byte after it (R:1D05:04FD..0508, first 32 items); other
 * lines are headers.  Widths and heights come from the DOS metrics of the port's font (G#4, G#12),
 * never from the core's sizes.  Not modelled (no caller needs them yet): the OK form's drawing (DGROUP:8066,
 * R:1D05:0799) and the EGA flash.  Extension D7f: the help line (DGROUP:2FA0, R:1D05:05BA..05C1, 075B..0796)
 * through `help`.  Extension D7g: the report and advisor header (DGROUP:2F9E >= 0, R:1D05:0613..0758) through
 * `header`.
 * Extension D6f: the '^' marks of DGROUP:D7F2 (R:1D05:0939..0951: an item whose bit is set is drawn with 5Eh as its line's first byte; the DOS check
 * mark of the GAME menu's Options, R:1C84:014B..014E; restored at R:1D05:0843) through `marks`. */
#define PDOS_MENUBOX_KEYS 32         /* DGROUP:DC4A: the hotkeys of the first 32 items (R:1D05:04B5..04C9) */
#define PDOS_MENUBOX_NOKEY 0xFFu     /* R:1D05:04BD: no hotkey */
#define PDOS_MENUBOX_LINE 128        /* extension D6f: a marked line's copy (bytes with the NUL; longer is cut) */
typedef struct PdosMenuBox {
    int16_t x, y;                    /* the call's position */
    int16_t right, bottom;           /* DGROUP:DE0E = x + W + 8 (R:1D05:059D..05A7); y + nlines * h + 6
                                        (R:1D05:05AA..05B7; extension D7f: + 2 with the help line, 05BA..05C1) */
    int16_t w, h;                    /* W: DGROUP:D4C8, the widest line in pixels (each byte's G#4, the
                                        leading space included); h: DGROUP:2FA4, FontLineHeight with 9 -> 8,
                                        and 8 whenever h8 is set (R:1D05:0494..04B5) */
    uint8_t h8;                      /* input (kept by the layout): 1 when DGROUP:3936 != -1 (RV2-11) */
    uint8_t font;                    /* the port's font at the layout */
    uint8_t framed;                  /* the box is drawn: y even (R:1D05:05E4) */
    int16_t nlines;                  /* DGROUP:658E: lines drawn, clamped to 0..(192 - y) / h (R:1D05:057D..059A) */
    int16_t first_item;              /* DGROUP:B1EC: the line of item 0, -1 none (R:1D05:050C..0516) */
    int16_t nitems;                  /* DGROUP:D208 (R:1D05:05DE) */
    uint8_t ok_form;                 /* DGROUP:8066: 0 (not modelled; the row query honours it) */
    uint32_t disabled;               /* input (kept by the layout): DGROUP:B276 bits by item */
    uint32_t marks;                  /* input (kept by the layout; extension D6f): DGROUP:D7F2 bits by item, the
                                        '^' marks (R:1D05:0939..0951; a 16-bit shl: items 16 on have none) */
    int8_t sel;                      /* the highlighted item ([bp-2] of R:1D05:0031), -1 none */
    uint8_t bar;                     /* [bp-0Ch]: 7 framed or at y 139; frameless: the screen pixel at (x, y) */
    int16_t bar2;                    /* [bp-0Eh]: 22 (16h), 8 at y 139, -1 frameless or not VGA */
    uint8_t hdr;                     /* DGROUP:654C: header colour, 3 on a bar of 15, else 15 (R:1D05:00F1..00FF) */
    uint8_t key[PDOS_MENUBOX_KEYS];  /* DGROUP:DC4A */
    uint8_t help;                    /* input (kept by the layout; extension D7f): DGROUP:2FA0, the help line "(HELP
                                        AVAILABLE)" below the lines (the production menu, R:0ADE:144E) */
    uint8_t header;                  /* input (kept by the layout; extension D7g): DGROUP:2F9E + 1, so a box cleared
                                        to 0 has none: 0 none (-1), 1..7 the header 0..6 (PDOS_MENUBOX_HEADER) */
    int16_t title_w;                 /* extension D7g: [bp-58h], the header title's width (R:1D05:0644), 0 none */
    uint8_t p98;                     /* input (kept by the layout; OPT-GFX-PC98-05): 0 DOS's routine; else the PC-98's
                                        (2243:0048, 03A2, 0914) in the colour words PDOS_P98W_* (below), on a port of k 2
                                        (the layout sets 0 on another port) */
    uint8_t p98_modern;              /* input (kept; OPT-GFX-PC98-05): advance 14h known (OVL07 21CA): the header's
                                        portraits BASE2 185..188, else 181..184 */
    int16_t x98, y98;                /* OPT-GFX-PC98-05: the PC-98's geometry in PC-98 pixels of the port: (2x, 2y), */
    int16_t w98, h98;                /* W (twice DOS's: CharWidth 1000:233C) and h (FontLineHeight 1000:239C) */
    int16_t right98, bottom98;       /* [C626] = x98 + w98 + 12; y98 + nlines h98 + 10 (+ 12 with the help line) */
} PdosMenuBox;
/* ---- OPT-GFX-PC98-05: the PC-98's menu routine (docs/pc98-graphics-record.md 4.8) ----
 * PdosMenuBox.p98 picks the colour words the PC-98 program sets for its boxes: [C330] the box and the bar's ground,
 * [7BE2] the bar, [BBF0] the text, [9CF2] the frame and the disabled text.  The layout in PC-98 pixels (2243:03A2):
 * h = FontLineHeight (16 with h8), the lines clamped to (390 - y) / h, right = x + W + 12, bottom = y + n h + 10 (+ 12
 * with the help line), frameless when (y & 2) (DOS's odd y doubled); right, bottom (DOS pixels) are right98, bottom98
 * halved upward.  The box 2243:0914(x, y, w, h, c): FillRect (x + 1, y + 1, w, h, c), the bevel 2243:0A20(x + 1, y + 1,
 * w, h, [C330], [9CF2]), DrawRect (x, y, w + 2, h + 2, [9CF2]); every line one PC-98 pixel.  The lines at (x + 5, y + 5
 * + i h) in [BBF0] (disabled [9CF2]), a header line also at y + 6.  The header: the box (x - 42, y - 16, right - x + 42,
 * clamp(bottom - y + 8, 61, 999)), the advisor's portrait BASE2 181 + 4 modern + n - 3 at (x - 40, y) for n >= 3 (none
 * for n <= 2: D:C33C..C340 are never written), the title at (x + 10, y - 14) in [BBF0], its rule (x + 10, y + 4) ..
 * (x + 10 + its width, y + 4) in colour 9; right reaches x + the title's width + 16.  The bar (x + 3, y + 4 + (row +
 * first) h, W + 5, h): [C330] -> [7BE2], back [7BE2] -> [C330]; the confirmation always: [7BE2] -> [9CF2], then
 * [BBF0] -> [7BE2].  Colours are drawn as PDOS_P98_MAP_DAC + c (pdos_p98_fill: c on a page of the PC-98 driver).
 * Port choices: DOS's English item rule (a line starting with ' ' or '_'), the help line's English words in font 2 at
 * (right - 148, bottom - 18) in [BBF0] (the PC-98's Japanese words at right - 102). */
#define PDOS_P98W_TITLE 1u           /* root 1000:02D7..02E9: 10, 12, 3, 4 (the title, Customize World) */
#define PDOS_P98W_SETUP 2u           /* OVL07 1000:002D..003F: 13, 8, 0, 12 (the setup pages, DIFFS.PIC) */
#define PDOS_P98W_PLAY 3u            /* root 1358:1E78: 2, 14, 0, 1 (play, BASE.PIC) */
#define PDOS_P98W_FILE 4u            /* OVL12 1000:066C..067E: 13, 14, 0, 4 (Load and Save, on the screen filled in 13) */
/* OVL08 1000:2664 (docs/pc98-graphics-record.md 4.12): the leader text strip in court v 0..7: [C330] / [7BE2] 7 / 9
 * (v 0), 3 / 0 (v 1, 2, 4, 7), 0 / 11 (v 3), 2 / 11 (v 5), 1 / 11 (v 6); [BBF0] 15 and [9CF2] 7 (1000:1A02, 1D9F) */
#define PDOS_P98W_COURT(v) ((uint8_t)(5u + (unsigned)(v)))
#define PDOS_P98W_PALACE 13u         /* OVL17 1000:00D7..00E3 (4.13): 15, 14 (play's, left), 0, 0 (the palace prompt) */
#define PDOS_P98W_QUIZ 14u           /* OVL16 1000:00F8..010A (4.15): 0, 12, 15, 10 (the quiz's answers) */
#define PDOS_P98W_DISC2 15u          /* port choice (4.16): play's, the text in 11 (DISCOVR2's black; 0 is white) */
#define PDOS_P98W_SPACE 16u          /* OVL18 0F40 (4.17): play's with [7BE2] 13 (the spaceship's boxes) */
#define PDOS_P98W_LAST PDOS_P98W_SPACE
/* the colour word w (0 [C330], 1 [7BE2], 2 [BBF0], 3 [9CF2]) of set `set` (PDOS_P98W_*) as drawn (PDOS_P98_MAP_DAC +
 * it); 0 for another set */
uint8_t pdos_menubox_p98_word(int set, int w);
/* the box 2243:0914(x, y, w, h, [C330]) at PC-98 pixels of a port of k 2 in the colour words of `set` (above) */
void pdos_p98_box(PdosPort *p, int set, int32_t x, int32_t y, int32_t w, int32_t h);
/* ---- extension D7g: the header variant (R:1D05:0613..0758, a framed box with DGROUP:2F9E >= 0) ----
 * The title: REPORT_CAPTIONS (DGROUP:2FA6) entry n, for n <= 2 with REPORT_SUFFIX (DGROUP:2FB4) appended
 * (R:1D05:0613..063D); the box's right edge reaches at least x + its width + 8 (R:1D05:0644..065D).  Drawn in place of
 * the plain frame: the box R:1D05:096C(x - 42, y - 8, right - x + 42, clamp(bottom - y + 8, 61, 999), 7)
 * (R:1D05:0661..0699); for n <= 2 the report icon DGROUP:DF62[n] (SP299's, PDOS_SH_REPORT) through G#32 at
 * (x - 40, y - 5) (R:1D05:06AC..06C8), for n >= 3 the advisor portrait of page 2 (40 n + 40, 140, 40 x 60: the
 * government's portraits there, O5:1B68) through G#20 at (x - 40, y - 6 + max(bottom - y - 53, 0)) (R:1D05:06D2..
 * 070D); the title through R:0182:005C at (x + 5, y - 4) in colour 15 (R:1D05:0715..072B) and the line R:0182:000A
 * from (x + 5, y + 3) to (x + 5 + the title's width, y + 3) in colour 11 (R:1D05:0733..0753).  A frameless box (y
 * odd) has no header (R:1D05:05E4 -> 075B). */
#define PDOS_MENUBOX_HEADER(n) ((uint8_t)((n) + 1))   /* PdosMenuBox.header of DGROUP:2F9E = n (0..6) */
#define PDOS_MENUBOX_HEADERS 7       /* REPORT_CAPTIONS' entries (DGROUP:2FA6..2FB3) */
#define PDOS_MENUBOX_HDR_DX 42       /* R:1D05:0691..0694: the header box's x - 2Ah */
#define PDOS_MENUBOX_HDR_DY 8        /* R:1D05:068A..068D: its y - 8 */
#define PDOS_MENUBOX_TITLE 48        /* the title's bytes with its NUL ([bp-50h], 50h bytes on DOS's stack) */
/* the title of header n (0..6) into out (NUL-terminated, cut at cap - 1): DOS bytes from the registry (or the tests'
 * texts, pdos_menubox_set_header_texts); its length, or -1 (n out of range, no DOS data: the box has no title) */
int pdos_menubox_header_title(int n, uint8_t *out, size_t cap);
/* the tests' texts (caps[0..6], suffix; NULL: the registry's REPORT_CAPTIONS and REPORT_SUFFIX) */
void pdos_menubox_set_header_texts(const uint8_t *const *caps, const uint8_t *suffix);
/* the rectangle the box draws (l, t inclusive; r, b exclusive): the plain box (x, y) .. (right + 3, bottom + 3); with
 * the header (x - 42, y - 8) .. (right + 3, max(bottom + 3, y - 8 + clamp(bottom - y + 8, 61, 999) + 3)).
 * OPT-GFX-PC98-05: the PC-98's box's rectangle in PC-98 pixels (with the header from (x98 - 42, y98 - 16)), in DOS
 * pixels covering it */
void pdos_menubox_extent(const PdosMenuBox *b, int16_t *l, int16_t *t, int16_t *r, int16_t *bt);
/* 1 when the box is drawn with its header (header set, a title, framed) */
int pdos_menubox_has_header(const PdosMenuBox *b);
/* ---- end of extension D7g ---- */
/* R:1D05:0031's set-up (R:1D05:0081..0109) and R:1D05:0475's measuring part (04B5..05E1): the model of
 * the box at (x, y) for `lines` in p's font; the bar colours read the screen (page 0 of m) as G#14 does.
 * Draws nothing; b->h8, b->disabled, b->marks (D6f), b->help (D7f) and b->header (D7g) are inputs set before the
 * call and kept; sel is -1; with a header the right edge reaches the title (D7g).  Returns nitems. */
int pdos_menubox_layout(PdosMenuBox *b, const PdosMach *m, const PdosPort *p, const uint8_t *const *lines,
                        int n, int16_t x, int16_t y);
/* R:1D05:0475's drawing part: the box R:1D05:096C(x, y, right - x, bottom - y, 7) when framed
 * (R:1D05:05F4..060D; extension D7g: with a header its variant, above), the help line when b->help (extension D7f, pdos_menubox_help_line; R:1D05:075B, framed
 * or not), then the nlines lines at (x + 5, y + 5 + i h) through R:0182:005C: headers in
 * hdr with a colour-0 copy one pixel lower when h > 9 (R:1D05:0849..08CB), items in 0 or, disabled, 3
 * (R:1D05:088E..08A1), a marked item with 5Eh in place of its first byte (D6f; R:1D05:0939..0951, the caller's
 * line unchanged); the port's colour word is hdr afterwards (R:1D05:07F6..07FD) */
void pdos_menubox_draw(PdosMach *m, PdosPort *p, const PdosMenuBox *b, const uint8_t *const *lines);
/* extension D7f: R:1D05:075B..0796, the help line of a box with DGROUP:2FA0 set: the port's font saved, font 2,
 * "(HELP AVAILABLE)" (DGROUP:2FBD, DOS bytes from the registry) through R:0182:005C at (right - 74, bottom - 4) in
 * colour 10, the font restored.  Shared: the production menu (D7f) and the help boxes of dialogs 136 and 145 (D7g) */
void pdos_menubox_help_line(PdosPort *p, const PdosMenuBox *b);
/* the tests' text of the help line (NULL: the registry's DGROUP:2FBD) */
void pdos_menubox_set_help_text(const uint8_t *text);
/* R:1D05:0238..0332: the highlight moves to `item` (-1: none): the old row's RecolourRect 11 -> bar and
 * 3 -> bar2, the new row's bar -> 11 and bar2 -> 3, each over (x + 3, y + 4 + (row + first_item) h,
 * W + 5, h); nothing when item is already selected */
void pdos_menubox_select(PdosPort *p, PdosMenuBox *b, int item);
/* R:1D05:034E..0435, after a choice and before the wait(20) (TIMING 5.4): on EGA only (DGROUP:D762 = 0) the chosen
 * item's row recoloured 11 -> hdr (DGROUP:654C), or 11 -> 11 with the help flag DGROUP:2F9C set, over the rectangle
 * pdos_menubox_select uses; nothing on VGA or for item -1 (OPT-GFX-EGA-03) */
void pdos_menubox_confirm(PdosMach *m, PdosPort *p, const PdosMenuBox *b, int item, int help);
/* R:1D05:018A..01BF and 0217..0233: the item under the point (mx, my) (frame-1 coordinates of the box's
 * screen), -1 for none: trunc((my - y - 4) / h) - first_item (signed), -1 when mx < x or mx > right,
 * below 0, at least nitems, or in the OK form (DGROUP:D206 taken as 0, Open OB10).  *disabled (may be
 * NULL) gets the item's bit; the caller keeps the previous row for a disabled item. */
int pdos_menubox_row(const PdosMenuBox *b, int16_t mx, int16_t my, int *disabled);
/* R:1D05:03FD..03E0 and 01C8: the hotkey search for a typed byte: items from `from` + 1 up to 31, the
 * first whose hotkey matches on the low 5 bits; -1 when none (no wrap).  The listing only selects that
 * item (R:1D05:01C8 sets [bp-4]); it does not choose it. */
int pdos_menubox_hotkey(const PdosMenuBox *b, int from, int key);

/* The art page 2 holds: the rectangle (160, 50, 160 x 150) of a 320 x 200 picture (SP299.PIC) copied
 * to the same place of page 2 (O5:1484..14A4).  `px` is w * h = 64000 indices. */
void pdos_page2_art(PdosMach *m, const uint8_t *px);
/* the same from the asset store's SP299.PIC: 1, or 0 when the store is closed */
int pdos_page2_from_store(PdosMach *m);

#endif /* PDOS_UI_H */
