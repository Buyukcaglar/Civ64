/*
 * pmsk.h - the Modern graphics' game-style overlays (MODERN-19; docs/modern-style-conformance-20261103.md).
 *
 * The user accepted one picture as the Modern game style (2026-11-03): a charcoal menu bar with gold engraved icons
 * and capital labels, a docked stone sidebar (the World Map in an ornate gold frame, the Status panel with an
 * hourglass, a coin stack, the research bulb, the unit's portrait in a gold frame beside large serif text and an
 * embossed laurel), and the map under smoky fog.  The pack's other sections replace the core's pixels one for one;
 * this module paints what has no core pixel of its own over the composed view, after pmod_compose:
 *  - the menu bar of the CIV window: the stone, a gold rule, and inside each item's own rectangle its icon and its
 *    label (the core's own menu text in capitals, named as the DOS graphics name the menu where they rename it:
 *    File reads GAME; MODERN-19b, the user's decision D1) with gold dividers between items;
 *  - the captions of the World Map, Status and CIV windows: stone with the title in capitals;
 *  - the Status window: its text lines as the core drew them (read back from the GLYPH provenance words: the face,
 *    the character and the cell position of every glyph pixel, so no text is derived from the game state) laid out
 *    as the sample does, with the hourglass, the coins and the core's research bulb (its state picture, beside the
 *    rates: the user's decision D5), the unit's portrait from the pack and the laurel;
 *  - the World Map window's gold corners;
 *  - the city screen's panels and buttons, its units' state letters (MODERN-47: no unit cards);
 *  - MODERN-30: the boxes' options (the core's RanDoMRadio controls) as rows like the setup pages' options: the box's
 *    own ground, the selected row filled, the row under the pointer lit, the label in ivory.
 * The sample shows the windowless display style (MODERN-19b, the user's decision D2): on the windowless canvas
 * (wl.h) each element is painted where the canvas shows its window (the menu bar across the canvas, the docked World
 * Map and Status pieces, the floats), through the canvas's own translation of each piece and float; the windowed
 * styles keep the elements at their windows.
 * Presentation only: it reads the mirror's words, the window list and the menu items (read inside the observer's
 * guard by pmsk_on_present), never the simulation; it writes only the view.  Every item and window keeps its own
 * rectangle, so a click lands where it lands without the pack.  Without a pack, with Modern off or without the pack's
 * `startup` roles "style/..." it does nothing.  Portable C.
 */
#ifndef CIV_PRESENT_MODERN_PMSK_H
#define CIV_PRESENT_MODERN_PMSK_H

#include <stdint.h>

#include "frame.h"

struct PresentLayout;

/* present.c layer(), right after each pmod_compose with the same arguments: paints the overlays into view (the
 * client, cw x ch XRGB) where they meet the frame's damage, growing *out by what it writes.  A no-op unless
 * present_modern_active() and the pack holds the style roles. */
void pmsk_compose(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                  PresentRect *out);
/* MODERN-27: before pmsk_compose with the same arguments: 1 with *need (client pixels) when an overlay would paint
 * beyond *out (its signature changed: it paints its whole rectangle, alpha over what the view holds), so the caller
 * composes *need again first (an overlay twice over the same composite shows stronger); nothing painted or kept */
int pmsk_need(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
              const PresentRect *out, PresentRect *need);
/* MODERN-28: while on, pmsk_compose paints an element whose signature changed only where *out meets it, as one that
 * did not change, and keeps its signature (the caller's pass composes the element's other pixels later, each part with
 * pmsk_compose after it, so each pixel shows the overlay once) */
void pmsk_clip_changed(int on);
/* MODERN-48: pmsk_compose for the popup layer's magnified compose (present.c pop_sharp: layout L at n times the view's
 * scale, into a picture of its own): the popups' elements only (captions, the city screen, the option rows), where *out
 * meets them, the view's signatures untouched */
void pmsk_compose_aside(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch, const struct PresentLayout *L,
                        PresentRect *out);
/* MODERN-56: pmsk_compose_aside for the World Map's and the Status window's magnified compose (present.c pop_sharp of a
 * tool layer): also the Status panel and the minimap's decorations (the menu bar still left out) */
void pmsk_compose_aside_tool(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                             const struct PresentLayout *L, PresentRect *out);
/* DISPLAY-69 (N): pmsk_compose_aside_tool for the menu bar's magnified compose (present.c's POP_L_BAR): the menu bar's
 * decorations too */
void pmsk_compose_aside_bar(const PresentFrame *f, uint32_t *view, int32_t cw, int32_t ch,
                            const struct PresentLayout *L, PresentRect *out);
/* MODERN-44 (F6): the mirror's words in frame rectangle [l, r) x [t, b) changed (pmod_comp.c, at a core frame): the Status
 * panel's raster reads them for a popup's chrome over the pixels it owns */
void pmsk_mirror_changed(int32_t l, int32_t t, int32_t r, int32_t b);
/* inside the observer's guard, where pmod_ui_on_present runs: the window list and the CIV window's menu bar items
 * (rectangles in screen pixels and their labels) read for the next compose.  A no-op without a pack. */
void pmsk_on_present(void);
/* MODERN-30: inside the observer's guard at a tick (present.c), with Modern showing: the option rows' hover (the
 * pointer over an enabled row) and keyboard focus read again; 1 when either changed since the last read (the
 * tick's overlays paint the rows again).  Presentation only: the core's controls take the input as before. */
int pmsk_poll(void);
/* the module's state forgotten (a new pack, a new run) */
void pmsk_reset(void);

/* ---- pure parts (tests/test_pmsk.c) ----------------------------------------------------------------------------- */
/* One line of text the core drew, read back from glyph words: the characters in order, each glyph's cell origin
 * (screen pixels) and the face. */
#define PMSK_LINE_MAX 64
typedef struct PmskLine {
    int32_t x, y;                       /* the first glyph's cell origin */
    int32_t x1;                         /* the right edge of the last glyph's cell */
    int32_t face;
    int32_t n;
    uint8_t ch[PMSK_LINE_MAX];
} PmskLine;
/* word(ctx, x, y) gives the provenance word at screen (x, y).  The lines of glyphs whose cell origins lie inside the
 * rectangle l, t .. r, b (exclusive) and some of whose ink lies inside it too (a map label under a frameless
 * window's border is not the window's text), in reading order (top to bottom, then left to right), at most max: a glyph
 * belongs to the line of the same origin row whose last glyph's ink ends within gap pixels of its ink; four or more
 * clear columns between two inks, or (between two letters) three or more between the last ink and the next glyph's
 * cell origin, read as a space.  Returns the count. */
typedef uint32_t (*PmskWordFn)(void *ctx, int32_t x, int32_t y);
int pmsk_read_lines(PmskWordFn word, void *ctx, int32_t l, int32_t t, int32_t r, int32_t b, int32_t gap,
                    PmskLine *lines, int max);
/* the label of a menu item as shown: the '&' mnemonic markers removed ("&&" a literal '&'), a tab and what follows it
 * dropped, letters in capitals (Windows-1252); out holds at most n - 1 characters and a NUL */
void pmsk_menu_label(const char *in, char *out, int n);
/* MODERN-19b (the user's decision D1: the menus are named as the DOS graphics name them): the DOS menu bar's title of
 * the core menu whose popup's first command is first_cmd (resources.md MENU 128 by the command's hundreds; pdos_menu.h:
 * 1xx GAME, 3xx ORDERS, 4xx ADVISORS, 5xx WORLD, 6xx CIVILOPEDIA), NULL for a menu DOS has no title for (Edit, City,
 * Help) */
const char *pmsk_dos_title(int first_cmd);

/* MODERN-30 (the user's request of 2026-11-06: "Menu's like these -diamond radio button menus- shall be changed to
 * modern style, eg. like title screen on game setup ones."): the core's RanDoMRadio options (MenuZ's items 500 + k:
 * the boxes of options) drawn as the setup pages' options (pmst_draw.c option()), each over its control's own
 * rectangle widened to its column.  A radio control's rectangle (screen pixels) and its parent window. */
typedef struct PmskRadio {
    uint16_t parent;
    int32_t l, t, r, b;
} PmskRadio;
/* the rows of n controls in[0..n): each one's rectangle with its right edge the widest's of its column (the controls
 * of the same parent and the same left edge), so a box's rows are of one width */
void pmsk_radio_rows(const PmskRadio *in, int n, PmskRadio *rows);
/* a row's look (pmst_draw.c option()): the fill (selected PMST_SELECTED, else hovered PMST_HOVER, else PMST_STONE)
 * and the edge (focused PMST_GOLD, else selected PMST_SELECTED, else PMST_HOVER); 1 when the row shows them, 0 when
 * it shows the box's own ground */
int pmsk_radio_look(int selected, int hovered, int focused, uint32_t *fill, uint32_t *edge);
/* a radio's label as shown: the '&' mnemonic markers removed ("&&" a literal '&'), a tab and what follows it dropped,
 * the spaces at both ends trimmed, the letters as they are; out holds at most n - 1 characters and a NUL */
void pmsk_radio_label(const char *in, char *out, int n);

/* MODERN-32 (the user's report of 2026-11-06 UTC: "I cannot distinguish difference between idle unit and sentry unit
 * in the city view"): what the core drew over a unit of the city window (DrawUnitAt 1110:0FF6), read from the words of
 * its rectangle l, t .. r, b (exclusive): sentry 1 when a picture claim of the unit's figure (kind 1) shows only
 * through two substitutions (pmod_verify's 2 against index(ctx, x, y): its civ's colours greyed, status bit 1), fort 1
 * when a claim of the walls drawn over a fortified unit (kind 2: DrawMapSprite 0x1D, pic200's city-walls frame; status
 * bit 8) lies in it, letter the first capital or '?' of the glyphs in it (the order letter: fortifying F, goto G, the
 * Settlers' work R I ? M F P), else 0.  kind(ctx, w) classifies a PIC word: 1 the figure, 2 the walls, 0 else. */
typedef struct PmskCard {
    int sentry, fort, letter;
} PmskCard;
typedef uint8_t (*PmskIndexFn)(void *ctx, int32_t x, int32_t y);
typedef int (*PmskKindFn)(void *ctx, uint32_t w);
void pmsk_card_state(PmskWordFn word, PmskIndexFn index, PmskKindFn kind, void *ctx, int32_t l, int32_t t, int32_t r,
                     int32_t b, PmskCard *out);
/* MODERN-47 (the lead's decision of 2026-11-09 UTC, after the user's "every unit is seen with a rectangle around them
 * from the city window, that rectangle shall not present"): the letter the overlay writes at a city-window unit's lower
 * right instead of a frame: 'F' fortified (the composite leaves the core's walls out there), 'S' sentried (besides its
 * grey), 0 when the core wrote its own order letter over the unit (st->letter: that one shows) or neither */
int pmsk_unit_mark(const PmskCard *st);

/* MODERN-32: the Status panel's portrait.  pmsk_status_unit: the unit the status lines name (the first line with a face
 * and stat[i] 0 that begins with a unit's name, whole or followed by ' ' or '('), its index in the core's order
 * (UNIT.TXT), -1 none.  pmsk_status_file: the portrait's file for unit k: figure[k] (its map figure), else
 * portrait[k]; for k -1, pic (the picture the core drew in the panel: DrawUnitInfoPanel 11F0:4D25/4D5B draws the
 * square's OTHER units, never the active one) */
int pmsk_status_unit(const PmskLine *lines, int nlines, const int *stat);
int32_t pmsk_status_file(int k, const int32_t *figure, const int32_t *portrait, int32_t pic);

#endif /* CIV_PRESENT_MODERN_PMSK_H */
