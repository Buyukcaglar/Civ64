/*
 * pmst_draw.c - the Modern startup screens (MODERN-16; pmst_int.h), drawn as Civ1RE's
 * src/civ_modern_presentation.c draws them (civ_modern_render_startup, civ_modern_render_new_game): the full-screen
 * Intro (the panorama's pan, the twenty credits, the plasma motion once the pan arrives, the title's reveal in 80
 * strips and the 4 x 4 dissolve to the menu stone), the title menu, the five setup and name pages with the ruler's
 * portrait of the selected tribe, the Birth's eight scenes and the briefing.  GDI's primitives are kept as Civ1RE
 * used them: Rectangle (a one-pixel edge around the fill), LineTo (the end point not drawn) and DrawText
 * (pmst_text.c).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bs/pbs_assets.h"
#include "modern/pmst_int.h"

#define TITLE_Y_OFFSET (-23)            /* the title's place from its first Intro strip through the menu */
#define STRIP_W (2 * PMST_W)

/* the credits (civ_modern_presentation.c modern_credits, EV-181: twenty lines), UTF-8 */
const char *const pmst_credit[PMST_CREDIT_COUNT] = {
    "A MICROPROSE PRESENTATION", "Designed by SID MEIER", "with BRUCE SHELLEY", "Original Graphics by",
    "MICHAEL HAIRE, HARRY TEASLEY", "BARBARA BENTS, TODD BRIZZI", "ERROLL ROBERTS, CHRIS SOARES",
    "NICHOLAS RUSKO BERGER", "STACEY CLARK, BRIAN MARTEL", "Original Music by", "JEFFERY L. BRIGGS",
    "Quality Assurance by", "AL ROIREAU, MIKE CORCORAN", "TIM TRAIN, MICHAEL REA", "CHRIS CLARK",
    "MICHAEL CRAIGHEAD", "NICK YURAN, PAUL MURPHY", "Modern Reconstruction by",
    "ONUR B\xc3\x9c" "Y\xc3\x9c" "K\xc3\x87" "A\xc4\x9e" "LAR", "with OPEN AI CODEX assistance"};
/* the setup headings (phase_title) */
const char *const pmst_heading[5] = {"Difficulty Level...", "Level of Competition...", "Pick your tribe...",
                                     "Name of your Tribe...", "Your Name..."};
/* civ_startup_menu.c and civ_new_game.c */
static const char *const k_menu[PMST_MENU_ITEMS] = {"Start a New Game", "Load a Saved Game", "Play on EARTH",
                                                    "Customize World", "View Hall of Fame", "Quit"};
static const char *const k_difficulty[5] = {"Chieftain (easiest)", "Warlord", "Prince", "King",
                                            "Emperor (toughest)"};
static const char *const k_competition[5] = {"7 Civilizations", "6 Civilizations", "5 Civilizations",
                                             "4 Civilizations", "3 Civilizations"};
/* the names inside the records: as separate literals, Asan's 32-byte string slots matched the DOS game's own name
 * layout (nodos.py, D2) */
static const struct {
    int id;
    char singular[12];
} k_tribes[14] = {{1, "Roman"},   {2, "Babylonian"}, {3, "German"}, {4, "Egyptian"}, {5, "American"},
                  {6, "Greek"},   {7, "Indian"},     {9, "Russian"}, {10, "Zulu"},    {11, "French"},
                  {12, "Aztec"},  {13, "Chinese"},   {14, "English"}, {15, "Mongol"}};

static const PmstRect k_canvas = {0, 0, PMST_W, PMST_H};

const char *pmst_menu_label(int i)
{
    return i >= 0 && i < PMST_MENU_ITEMS ? k_menu[i] : "";
}

int pmst_option_count(int page, int competition)
{
    if (page == PMST_PAGE_DIFFICULTY || page == PMST_PAGE_COMPETITION) {
        return 5;
    }
    if (page == PMST_PAGE_TRIBE) {
        return 1 + 2 * (7 - (competition >= 0 && competition <= 4 ? competition : 0));
    }
    return 0;
}

int pmst_tribe_of_option(int competition, int i)
{
    int n = 7 - (competition >= 0 && competition <= 4 ? competition : 0);
    if (i <= 0) {
        return 0;
    }
    return i <= n ? i : 8 + i - n;
}

const char *pmst_option_label(int page, int competition, int i)
{
    int k, id;
    if (page == PMST_PAGE_DIFFICULTY) {
        return i >= 0 && i < 5 ? k_difficulty[i] : "";
    }
    if (page == PMST_PAGE_COMPETITION) {
        return i >= 0 && i < 5 ? k_competition[i] : "";
    }
    id = pmst_tribe_of_option(competition, i);
    if (id == 0) {
        return "Custom";
    }
    for (k = 0; k < 14; k++) {
        if (k_tribes[k].id == id) {
            return k_tribes[k].singular;
        }
    }
    return "";
}

int pmst_portrait_slot(int tribe)
{
    static const int ids[15] = {1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 0};
    int i;
    for (i = 0; i < 15; i++) {
        if (ids[i] == tribe) {
            return i;
        }
    }
    return 14;
}

int pmst_page_portrait(const PmstPage *p)
{
    if (p->page == PMST_PAGE_TRIBE) {
        return pmst_tribe_of_option(p->competition, p->selected);   /* the portrait follows the selection */
    }
    if (p->page == PMST_PAGE_TRIBE_NAME || p->page == PMST_PAGE_LEADER_NAME) {
        return p->custom ? 0 : p->tribe;
    }
    return -1;
}

/* ---- hits ------------------------------------------------------------------------------------------------------ */
PmstRect pmst_button_rect(int id)
{
    PmstRect r = {0, 0, 0, 0};
    if (id == PMST_BTN_TITLE_OK) {
        r.l = PMST_MENU_OK_L, r.t = PMST_MENU_OK_T, r.r = PMST_MENU_OK_R, r.b = PMST_MENU_OK_B;
    } else if (id == PMST_BTN_BACK) {
        r.l = PMST_BUTTON_L, r.t = PMST_BACK_T, r.r = PMST_BUTTON_R, r.b = PMST_BACK_B;
    } else if (id == PMST_BTN_OK) {
        r.l = PMST_BUTTON_L, r.t = PMST_OK_T, r.r = PMST_BUTTON_R, r.b = PMST_OK_B;
    }
    return r;
}

int pmst_menu_hit(int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < PMST_MENU_ITEMS; i++) {
        if (pmst_contains(pmst_menu_item_rect(i), x, y)) {
            return i;
        }
    }
    return -1;
}

int pmst_page_hit(const PmstPage *p, int32_t x, int32_t y)
{
    int i;
    for (i = 0; i < p->count; i++) {
        if (pmst_contains(pmst_option_rect(i, p->page == PMST_PAGE_TRIBE), x, y)) {
            return i;
        }
    }
    return -1;
}

int pmst_button_enabled(const PmstPage *p, int id)
{
    if (id == PMST_BTN_BACK) {
        return p->page != PMST_PAGE_DIFFICULTY;
    }
    if (id == PMST_BTN_OK) {
        return (p->page != PMST_PAGE_TRIBE_NAME && p->page != PMST_PAGE_LEADER_NAME) || p->name_n != 0u;
    }
    return id == PMST_BTN_TITLE_OK;
}

/* ---- GDI's primitives ------------------------------------------------------------------------------------------ */
/* Rectangle with a one-pixel pen: the edge on the outline of [l, r) x [t, b), the fill inside */
static void rect(uint32_t *px, PmstRect r, uint32_t fill, uint32_t edge)
{
    int32_t x, y;
    for (y = r.t; y < r.b; y++) {
        uint32_t *row = px + (size_t)y * PMST_W;
        for (x = r.l; x < r.r; x++) {
            row[x] = (y == r.t || y == r.b - 1 || x == r.l || x == r.r - 1) ? edge : fill;
        }
    }
}

/* MoveToEx and LineTo of a horizontal or vertical line: the end point is not drawn */
static void line(uint32_t *px, int32_t x, int32_t y, int32_t x2, int32_t y2, uint32_t c)
{
    if (y == y2) {
        for (; x < x2; x++) {
            px[(size_t)y * PMST_W + x] = c;
        }
    } else {
        for (; y < y2; y++) {
            px[(size_t)y * PMST_W + x] = c;
        }
    }
}

static void frame_lines(uint32_t *px, PmstRect b, uint32_t c)
{
    line(px, b.l, b.t, b.r - 1, b.t, c);
    line(px, b.l, b.b - 1, b.r - 1, b.b - 1, c);
    line(px, b.l, b.t, b.l, b.b - 1, c);
    line(px, b.r - 1, b.t, b.r - 1, b.b - 1, c);
}

static void text(uint32_t *px, int font, PmstRect r, const char *s, uint32_t colour, unsigned flags)
{
    uint32_t cp[256];
    size_t n = pmst_utf8(s, cp, 256);
    pmst_text_draw(px, k_canvas, &pmst_art.font[font], r, cp, n, colour, flags);
}

/* Civ1RE wrapped(): the body size when the whole text fits, else the small one, word broken */
static void wrapped(uint32_t *px, PmstRect r, const uint32_t *cp, size_t n, uint32_t colour, unsigned flags)
{
    int fonts[2] = {PMST_FONT_BODY, PMST_FONT_SMALL}, i, chosen = PMST_FONT_SMALL;
    for (i = 0; i < 2; i++) {
        int32_t widest = 0, h = pmst_text_measure(&pmst_art.font[fonts[i]], cp, n, r.r - r.l, flags | PMST_WORDBREAK,
                                                  &widest);
        if (h > 0 && h <= r.b - r.t && widest <= r.r - r.l) {
            chosen = fonts[i];
            break;
        }
    }
    pmst_text_draw(px, k_canvas, &pmst_art.font[chosen], r, cp, n, colour, flags | PMST_WORDBREAK);
}

static void background(uint32_t *px, const uint32_t *src, unsigned brightness)
{
    size_t i;
    if (brightness == 40u) {
        memcpy(px, src, PMST_PIXELS * sizeof(uint32_t));
        return;
    }
    for (i = 0; i < PMST_PIXELS; i++) {
        uint32_t p = src[i];
        px[i] = ((((p >> 16) & 255u) * brightness / 40u) << 16) | ((((p >> 8) & 255u) * brightness / 40u) << 8) |
                ((p & 255u) * brightness / 40u);
    }
}

static unsigned bounded(int v)
{
    return v < 0 ? 0u : v > 255 ? 255u : (unsigned)v;
}

/* the title over px: its gold highlights travel through it at the source's period 14 / count 16 (phase 0 unchanged),
 * added over the pixels under it (premultiplied) */
static void branding(uint32_t *px, int shift, int reveal, uint64_t cycle_ms)
{
    static const int wave[16] = {0, 2, 4, 6, 8, 6, 4, 2, 0, -2, -4, -6, -8, -6, -4, -2};
    unsigned phase = (unsigned)((cycle_ms * 701u / 10000u / 14u) % 16u);
    const uint32_t *title = pmst_art.img[PMST_IMG_TITLE].px;
    int y, x;
    for (y = 0; y < PMST_H; y++) {
        int sy = y - shift;
        if (sy < 0 || sy >= PMST_H) {
            continue;
        }
        for (x = 0; x < reveal; x++) {
            size_t at = (size_t)y * PMST_W + (size_t)x;
            uint32_t p = title[(size_t)sy * PMST_W + (size_t)x], under;
            unsigned alpha = p >> 24, group, pr, pg, pb, r, g, b;
            int delta;
            if (alpha == 0u) {
                continue;               /* premultiplied: nothing to add, the pixel kept */
            }
            group = (2u * ((p >> 16) & 255u) + ((p >> 8) & 255u)) / 16u % 16u;
            delta = wave[(group + phase) % 16u] - wave[group];
            pr = bounded((int)((p >> 16) & 255u) + delta * (int)alpha / 255);
            pg = bounded((int)((p >> 8) & 255u) + delta * (int)alpha / 255);
            pb = bounded((int)(p & 255u) + delta * (int)alpha / 510);
            p = ((pr > alpha ? alpha : pr) << 16) | ((pg > alpha ? alpha : pg) << 8) | (pb > alpha ? alpha : pb);
            under = pmst_mix(px[at], 0u, alpha);
            r = ((under >> 16) & 255u) + ((p >> 16) & 255u);
            g = ((under >> 8) & 255u) + ((p >> 8) & 255u);
            b = (under & 255u) + (p & 255u);
            px[at] = ((r > 255u ? 255u : r) << 16) | ((g > 255u ? 255u : g) << 8) | (b > 255u ? 255u : b);
        }
    }
}

/* a source rectangle of r contained in bounds, centred, pixel-centre bilinear (crop) */
static void crop(uint32_t *px, const PmstRaster *r, PmstRect s, PmstRect b)
{
    double sw = s.r - s.l, sh = s.b - s.t, bw = b.r - b.l, bh = b.b - b.t;
    double scale = bw / sw < bh / sh ? bw / sw : bh / sh, w = sw * scale, h = sh * scale;
    int left = b.l + (int)((bw - w) / 2.0), top = b.t + (int)((bh - h) / 2.0), x, y;
    for (y = top; y < top + (int)h; y++) {
        for (x = left; x < left + (int)w; x++) {
            if (x >= 0 && x < PMST_W && y >= 0 && y < PMST_H) {
                px[(size_t)y * PMST_W + x] =
                    pmst_sample(r, s.l + (x - left + 0.5) / scale - 0.5, s.t + (y - top + 0.5) / scale - 0.5) &
                    0xFFFFFFu;
            }
        }
    }
}

static void difficulty(uint32_t *px, int i, PmstRect b)
{
    static const PmstRect crops[5] = {{120, 24, 375, 256}, {410, 183, 663, 416}, {120, 330, 375, 564},
                                      {410, 480, 664, 720}, {120, 650, 375, 899}};
    if (i >= 0 && i < 5) {
        crop(px, &pmst_art.img[PMST_IMG_DIFFICULTY], crops[i], b);
    }
}

/* fill: trim the portrait to the frame's shape rather than fit it with bands (a taller one loses height, a quarter of
 * the trim from the top so the face stays; a wider one loses its sides evenly) */
static void portrait_in(uint32_t *px, int id, PmstRect b, int fill)
{
    static const int lefts[5] = {2, 310, 617, 924, 1231}, rights[5] = {306, 613, 920, 1226, 1534};
    static const int tops[3] = {2, 344, 672}, bottoms[3] = {339, 667, 1022};
    int slot = pmst_portrait_slot(id);
    PmstRect s;
    s.l = lefts[slot % 5];
    s.r = rights[slot % 5];
    s.t = tops[slot / 5];
    s.b = bottoms[slot / 5];
    if (fill && b.r > b.l && b.b > b.t) {
        int h = (int)((int64_t)(s.r - s.l) * (b.b - b.t) / (b.r - b.l));
        int w = (int)((int64_t)(s.b - s.t) * (b.r - b.l) / (b.b - b.t));
        if (h < s.b - s.t) {
            s.t += (s.b - s.t - h) / 4;
            s.b = s.t + h;
        } else if (w < s.r - s.l) {
            s.l += (s.r - s.l - w) / 2;
            s.r = s.l + w;
        }
    }
    crop(px, &pmst_art.img[PMST_IMG_PORTRAITS], s, b);
}

static void portrait(uint32_t *px, int id, PmstRect b)
{
    portrait_in(px, id, b, 0);
}

/* the portrait's panel: the 256 x 128 stone repeated, a gold line around */
static void panel(uint32_t *px, PmstRect b)
{
    int32_t x, y;
    for (y = b.t; y < b.b; y++) {
        for (x = b.l; x < b.r; x++) {
            px[(size_t)y * PMST_W + x] = pmst_art.panel.px[(size_t)(y % 128) * 256u + (size_t)(x % 256)];
        }
    }
    frame_lines(px, b, PMST_GOLD);
}

/* a selection panel: the prepared stone at canvas coordinates (no repeated edges), a gold line around */
static void selection_panel(uint32_t *px, PmstRect b)
{
    int32_t y;
    for (y = b.t; y < b.b; y++) {
        memcpy(px + (size_t)y * PMST_W + b.l, pmst_art.selection + (size_t)y * PMST_W + b.l,
               (size_t)(b.r - b.l) * sizeof(uint32_t));
    }
    frame_lines(px, b, PMST_GOLD);
}

static void option(uint32_t *px, PmstRect b, const char *label, int selected, int hovered, int pressed, int focused,
                   int compact)
{
    PmstRect t = b;
    t.l += PMST_ROW_TEXT_L;
    t.r -= PMST_ROW_TEXT_R;
    if (selected || hovered || pressed || focused) {
        rect(px, b, pressed ? PMST_STONE : selected ? PMST_SELECTED : hovered ? PMST_HOVER : PMST_STONE,
             focused ? PMST_GOLD : selected ? PMST_SELECTED : PMST_HOVER);
    }
    if (pressed) {
        t.l++;
        t.t++;
    }
    text(px, compact ? PMST_FONT_SMALL : PMST_FONT_BODY, t, label, PMST_IVORY, PMST_LEFT | PMST_VCENTER | PMST_SINGLE);
}

static void button(uint32_t *px, int id, const char *label, int enabled, const PmstControls *v)
{
    PmstRect b = pmst_button_rect(id);
    int focused = enabled && v != NULL && v->armed_button == id, pressed = focused && v->inside;
    int hover = enabled && v != NULL && pmst_contains(b, v->mx, v->my);
    rect(px, b, pressed ? PMST_SELECTED : hover ? PMST_HOVER : PMST_STONE,
         focused ? PMST_TURQUOISE : enabled ? PMST_GOLD : PMST_DISABLED);
    if (pressed) {
        b.l++;
        b.t++;
    }
    text(px, PMST_FONT_SMALL, b, label, enabled ? PMST_IVORY : PMST_DISABLED, PMST_CENTER | PMST_VCENTER | PMST_SINGLE);
}

/* ---- the Intro ------------------------------------------------------------------------------------------------- */
static void panorama(uint32_t *px, int32_t position)
{
    int32_t offset = position * 4 - PMST_W, y;
    memset(px, 0, PMST_PIXELS * sizeof(uint32_t));
    for (y = 48; y < 752; y++) {
        int32_t x0 = offset < 0 ? -offset : 0, x1 = STRIP_W - offset < PMST_W ? STRIP_W - offset : PMST_W;
        if (x1 > x0) {
            memcpy(px + (size_t)y * PMST_W + x0, pmst_art.strip + (size_t)y * STRIP_W + (size_t)(x0 + offset),
                   (size_t)(x1 - x0) * sizeof(uint32_t));
        }
    }
}

void pmst_draw_intro(uint32_t *px, const PmstIntro *a)
{
    uint32_t tick = a->tick;
    panorama(px, a->background_x);
    if (a->background_x == 640) {
        /* once the panorama arrives its plasma keeps cycling through the title's reveal and hold */
        uint32_t held = tick > PMST_CLEAR ? PMST_CLEAR : tick;
        (void)pmst_motion_apply(&pmst_art.intro_motion, (uint64_t)(held - PMST_PAN_END) * 1000u / 60u, 40u, px);
    }
    if (tick >= PMST_CLEAR) {
        uint32_t cleared = (tick - PMST_CLEAR) * 64000u / (PMST_MENU - PMST_CLEAR);
        const uint32_t *stone = pmst_art.img[PMST_IMG_MENU].px;
        int x, y;
        for (y = 0; y < PMST_H; y++) {
            for (x = 0; x < PMST_W; x++) {
                if (pmst_art.clear_order[(size_t)(y / 4) * 320u + (size_t)(x / 4)] < cleared) {
                    px[(size_t)y * PMST_W + x] = stone[(size_t)y * PMST_W + x];
                }
            }
        }
    }
    if (tick >= PMST_TRANSITION) {
        /* the original's 80 four-pixel strips: one, then the source's 70.1 Hz callbacks from the 60 Hz tick */
        uint32_t held = tick > PMST_CLEAR ? PMST_CLEAR : tick;
        uint32_t strips = (tick - PMST_TRANSITION) * 701u / 600u + 1u;
        int reveal = tick >= PMST_TITLE || strips >= 80u ? PMST_W : (int)strips * 16;
        branding(px, TITLE_Y_OFFSET, reveal, (uint64_t)(held - PMST_TRANSITION) * 1000u / 60u);
    } else {
        int cue = pmst_intro_credit(a);
        if (cue < PMST_CREDIT_COUNT) {
            int f = pmst_art.credit_font[cue];
            int32_t h = pmst_art.font[f].height;
            PmstRect r;
            r.l = 120;
            r.r = 1160;
            r.t = 325 - h / 2;
            r.b = 325 + (h + 1) / 2;
            text(px, f, r, pmst_credit[cue], PMST_IVORY, PMST_CENTER | PMST_SINGLE);
        }
    }
}

/* ---- the title menu -------------------------------------------------------------------------------------------- */
void pmst_draw_menu_base(uint32_t *px)
{
    PmstRect b = {PMST_MENU_PANEL_L, PMST_MENU_PANEL_T, PMST_MENU_PANEL_R, PMST_MENU_PANEL_B};
    background(px, pmst_art.img[PMST_IMG_MENU].px, 40u);
    branding(px, TITLE_Y_OFFSET, PMST_W, (uint64_t)(PMST_CLEAR - PMST_TRANSITION) * 1000u / 60u);
    selection_panel(px, b);
}

void pmst_draw_menu(uint32_t *px, int selected, const PmstControls *v)
{
    int i;
    memcpy(px, pmst_art.menu_base, PMST_PIXELS * sizeof(uint32_t));
    for (i = 0; i < PMST_MENU_ITEMS; i++) {
        PmstRect b = pmst_menu_item_rect(i);
        option(px, b, k_menu[i], i == selected, v != NULL && pmst_contains(b, v->mx, v->my),
               v != NULL && v->pressed_option == i, v != NULL && v->focused && i == selected, 0);
    }
    button(px, PMST_BTN_TITLE_OK, "OK", 1, v);
}

/* ---- the setup and name pages ---------------------------------------------------------------------------------- */
static void name_input(uint32_t *px, const PmstPage *p)
{
    PmstRect face = {PMST_NAME_L, PMST_NAME_T, PMST_NAME_R, PMST_NAME_B};
    PmstRect b = {PMST_NAME_L + PMST_NAME_TEXT_X, PMST_NAME_T + PMST_NAME_TEXT_Y, PMST_NAME_R - PMST_NAME_TEXT_X,
                  PMST_NAME_B - PMST_NAME_TEXT_Y};
    const PmstFont *f = &pmst_art.font[PMST_FONT_BODY];
    int focused = p->caret_on;
    int32_t extent = pmst_text_width(f, p->name, p->name_n), bw = b.r - b.l;
    int right = extent > bw - 5;
    int32_t origin = right ? b.r - extent : b.l;
    size_t a = p->sel_a < p->sel_b ? p->sel_a : p->sel_b, z = p->sel_a < p->sel_b ? p->sel_b : p->sel_a;
    rect(px, face, PMST_INK, focused ? PMST_GOLD : PMST_DISABLED);
    if (z > a && p->name_n != 0u) {
        PmstRect s = b;
        if (a == 0u && z >= p->name_n) {
            /* select all (Civ1RE name_select_all): from the left to the text's end and 6 more */
            if (extent < bw) {
                s.r = b.l + extent + 6;
            }
        } else {
            s.l = origin + pmst_text_width(f, p->name, a);
            s.r = origin + pmst_text_width(f, p->name, z) + 2;
        }
        if (s.l < b.l) s.l = b.l;
        if (s.r > b.r) s.r = b.r;
        if (s.r > s.l) {
            rect(px, s, focused ? PMST_SELECTED : PMST_HOVER, focused ? PMST_SELECTED : PMST_HOVER);
        }
    }
    pmst_text_draw(px, b, f, b, p->name, p->name_n, PMST_IVORY,
                   PMST_SINGLE | PMST_VCENTER | (right ? PMST_RIGHT : PMST_LEFT));
    if (focused && z == a && (p->caret_ms / 530u) % 2u == 0u) {
        int32_t x = origin + pmst_text_width(f, p->name, p->caret < p->name_n ? p->caret : p->name_n) + 2;
        if (x > b.r - 2) {
            x = b.r - 2;
        }
        line(px, x, b.t + 3, x, b.b - 3, PMST_TURQUOISE);
    }
}

void pmst_draw_page(uint32_t *px, const PmstPage *p, const PmstControls *v)
{
    PmstRect sp = {PMST_SETUP_PANEL_L, PMST_SETUP_PANEL_T, PMST_SETUP_PANEL_R, PMST_SETUP_PANEL_B};
    PmstRect hr = {PMST_SETUP_CONTENT_L, PMST_SETUP_HEADING_T, PMST_SETUP_CONTENT_R, PMST_SETUP_HEADING_B};
    background(px, pmst_art.img[PMST_IMG_MENU].px, 40u);
    if (p->page == PMST_PAGE_DIFFICULTY) {
        static const PmstRect places[5] = {{98, 20, 302, 207}, {331, 148, 535, 336}, {98, 267, 302, 456},
                                           {331, 388, 535, 581}, {98, 525, 302, 726}};
        int i;
        for (i = 0; i < 5; i++) {
            difficulty(px, i, places[i]);
        }
    } else if (p->page == PMST_PAGE_COMPETITION) {
        PmstRect r = {68, 335, 270, 524};
        difficulty(px, p->difficulty, r);
    } else {
        PmstRect pr = {97, 225, 434, 606}, pi = {104, 232, 427, 599};
        panel(px, pr);
        portrait(px, pmst_page_portrait(p), pi);
    }
    selection_panel(px, sp);
    text(px, pmst_art.heading_font, hr, pmst_heading[p->page], PMST_IVORY, PMST_LEFT | PMST_SINGLE);
    if (p->page == PMST_PAGE_TRIBE_NAME || p->page == PMST_PAGE_LEADER_NAME) {
        name_input(px, p);
    } else {
        int i;
        for (i = 0; i < p->count; i++) {
            PmstRect b = pmst_option_rect(i, p->page == PMST_PAGE_TRIBE);
            option(px, b, pmst_option_label(p->page, p->competition, i), i == p->selected,
                   v != NULL && pmst_contains(b, v->mx, v->my), v != NULL && v->pressed_option == i,
                   v != NULL && v->focused && i == p->selected, p->page == PMST_PAGE_TRIBE);
        }
    }
    button(px, PMST_BTN_BACK, "Go Back", pmst_button_enabled(p, PMST_BTN_BACK), v);
    button(px, PMST_BTN_OK, "OK", pmst_button_enabled(p, PMST_BTN_OK), v);
}

/* ---- the Birth ------------------------------------------------------------------------------------------------- */
void pmst_draw_birth(uint32_t *px, uint64_t elapsed_ms, const uint32_t *transition)
{
    PmstStory s;
    uint64_t first, last, cycle = 0u, now = elapsed_ms * 1000u;
    pmst_story_at(elapsed_ms, &s);
    background(px, pmst_art.img[PMST_IMG_BIRTH + s.picture].px, s.brightness);
    if (pmst_story_cycle_window(s.picture, &first, &last) && now > first) {
        cycle = ((now < last ? now : last) - first) / 1000u;
    }
    (void)pmst_motion_apply(&pmst_art.motion[s.picture], cycle, s.brightness, px);
    if (s.text_visible) {
        const uint8_t *str = NULL;
        uint32_t n = 0u;
        if (pbs_text((int16_t)(s.line + 1), &str, &n) == 0 && str != NULL && n != 0u) {
            uint32_t cp[256];
            size_t k = pmst_macroman(str, n, cp, 256);
            PmstRect r = {60, 610, 1220, 728};
            wrapped(px, r, cp, k, PMST_TURQUOISE, PMST_CENTER);
        }
    }
    if (elapsed_ms < 400u && transition != NULL) {
        /* two legs through black: from the menu that was shown, then into the first scene */
        unsigned e = (unsigned)elapsed_ms;
        size_t i;
        for (i = 0; i < PMST_PIXELS; i++) {
            px[i] = e < 200u ? pmst_mix(transition[i], 0u, e * 255u / 200u) : pmst_mix(0u, px[i], (e - 200u) * 255u / 200u);
        }
    }
}

/* ---- the briefing ---------------------------------------------------------------------------------------------- */
/* MODERN-17 (the user's direction): the frame shows the human's tribe's ruler, not the difficulty's portrait (Civ1RE
 * showed the difficulty): the core's own choice, g_humanPlayer's slot and its g_altCivSetMask bit (the slot + 8 when
 * set, as 1180:0148 writes g_playerCivId), so any reassignment by the core is followed; Custom shows its own slot */
int pmst_briefing_tribe(int human, int alt_mask, int custom, int chosen)
{
    if (custom) {
        return 0;
    }
    if (human >= 1 && human <= 7) {
        return ((unsigned)alt_mask >> human & 1u) ? human + 8 : human;
    }
    return chosen >= 0 && chosen <= 15 && chosen != 8 ? chosen : 0;
}

/* the user's follow-up: a nine-patch gold frame around the ruler.  The patches are the bevelled gold frame that the
 * difficulty art paints around its Chieftain (difficulty-reference.png 120,24..375,256, 12 pixels wide: the frame
 * this screen showed before), its corners kept whole and its edges drawn along the length, at t pixels wide */
PmstRect pmst_briefing_portrait_rect(void)
{
    PmstRect r = {542, 77, 739, 293};   /* 173 x 192 inside a 12-pixel frame: the portraits' shape, 22 above the text */
    return r;
}

static double patch(int32_t d, int32_t n, int32_t t, double lo, double hi, double edge)
{
    double k = edge / t;
    if (d < t) {
        return lo + (d + 0.5) * k - 0.5;
    }
    if (d >= n - t) {
        return hi - (n - d - 0.5) * k - 0.5;
    }
    return lo + edge + (d - t + 0.5) * (hi - lo - 2.0 * edge) / (double)(n - 2 * t) - 0.5;
}

static void gold_frame(uint32_t *px, PmstRect o, int32_t t)
{
    static const PmstRect s = {120, 24, 375, 256};
    int32_t x, y, w = o.r - o.l, h = o.b - o.t;
    if (w <= 2 * t || h <= 2 * t) {
        return;
    }
    for (y = o.t; y < o.b; y++) {
        for (x = o.l; x < o.r; x++) {
            int32_t dx = x - o.l, dy = y - o.t;
            if ((dx >= t && dx < w - t && dy >= t && dy < h - t) || x < 0 || x >= PMST_W || y < 0 || y >= PMST_H) {
                continue;
            }
            px[(size_t)y * PMST_W + x] = pmst_sample(&pmst_art.img[PMST_IMG_DIFFICULTY], patch(dx, w, t, s.l, s.r, 12.0),
                                                     patch(dy, h, t, s.t, s.b, 12.0)) & 0xFFFFFFu;
        }
    }
}

void pmst_draw_briefing(uint32_t *px, int tribe, const uint32_t *cp, size_t n)
{
    PmstRect d = pmst_briefing_portrait_rect(), t = {375, 315, 905, 704}, in;
    background(px, pmst_art.img[PMST_IMG_BRIEFING].px, 40u);
    in.l = d.l + 12;
    in.t = d.t + 12;
    in.r = d.r - 12;
    in.b = d.b - 12;
    portrait_in(px, tribe, in, 1);
    gold_frame(px, d, 12);
    wrapped(px, t, cp, n, PMST_IVORY, PMST_CENTER);
}

/* ---- MODERN-17: the other title branches, in the setup pages' language ---------------------------------------- */
static const char *const k_custom_group[PMST_CUSTOM_GROUPS] = {"Land Mass", "Temperature", "Climate", "Age (years)"};
static const char *const k_custom_item[PMST_CUSTOM_GROUPS][PMST_CUSTOM_ITEMS] = {
    {"Small", "Normal", "Large"}, {"Cool", "Temperate", "Warm"}, {"Arid", "Normal", "Wet"},
    {"3 billion", "4 billion", "5 billion"}};

const char *pmst_custom_group_label(int q)
{
    return q >= 0 && q < PMST_CUSTOM_GROUPS ? k_custom_group[q] : "";
}

const char *pmst_custom_item_label(int q, int i)
{
    return q >= 0 && q < PMST_CUSTOM_GROUPS && i >= 0 && i < PMST_CUSTOM_ITEMS ? k_custom_item[q][i] : "";
}

PmstRect pmst_custom_label_rect(int q)
{
    PmstRect r;
    r.l = PMST_SETUP_CONTENT_L;
    r.r = PMST_SETUP_CONTENT_R;
    r.t = PMST_CUSTOM_TOP + q * PMST_CUSTOM_PITCH;
    r.b = r.t + PMST_CUSTOM_LABEL_H;
    return r;
}

/* three cells of 126 side by side with one-pixel gaps across the 380-pixel content */
PmstRect pmst_custom_cell(int q, int i)
{
    PmstRect r;
    r.l = PMST_SETUP_CONTENT_L + i * 127;
    r.r = i == PMST_CUSTOM_ITEMS - 1 ? PMST_SETUP_CONTENT_R : r.l + 126;
    r.t = PMST_CUSTOM_TOP + q * PMST_CUSTOM_PITCH + PMST_CUSTOM_CELL_T;
    r.b = r.t + PMST_CUSTOM_CELL_H;
    return r;
}

int pmst_custom_hit(int32_t x, int32_t y)
{
    int q, i;
    for (q = 0; q < PMST_CUSTOM_GROUPS; q++) {
        for (i = 0; i < PMST_CUSTOM_ITEMS; i++) {
            if (pmst_contains(pmst_custom_cell(q, i), x, y)) {
                return 3 * q + i;
            }
        }
    }
    return -1;
}

/* the portrait frame of a branch page: its art cropped in, or the portrait panel's stone alone */
static void branch_art(uint32_t *px, int img)
{
    PmstRect pr = {97, 225, 434, 606}, pi = {104, 232, 427, 599};
    const PmstRaster *a = &pmst_art.img[img];
    panel(px, pr);
    if (a->px != NULL && a->w > 0 && a->h > 0) {
        PmstRect s;
        s.l = 0;
        s.t = 0;
        s.r = a->w;
        s.b = a->h;
        crop(px, a, s, pi);
    }
}

static void branch_heading(uint32_t *px, const char *s)
{
    PmstRect hr = {PMST_SETUP_CONTENT_L, PMST_SETUP_HEADING_T, PMST_SETUP_CONTENT_R, PMST_SETUP_HEADING_B};
    text(px, pmst_art.heading_font, hr, s, PMST_IVORY, PMST_LEFT | PMST_SINGLE);
}

void pmst_draw_custom(uint32_t *px, const PmstCustom *c, const PmstControls *v)
{
    PmstRect sp = {PMST_SETUP_PANEL_L, PMST_SETUP_PANEL_T, PMST_SETUP_PANEL_R, PMST_SETUP_PANEL_B};
    int q, i;
    background(px, pmst_art.img[PMST_IMG_MENU].px, 40u);
    branch_art(px, PMST_IMG_UI_CUSTOM);
    selection_panel(px, sp);
    branch_heading(px, "Customize World...");
    for (q = 0; q < PMST_CUSTOM_GROUPS; q++) {
        text(px, PMST_FONT_SMALL, pmst_custom_label_rect(q), k_custom_group[q], PMST_GOLD,
             PMST_LEFT | PMST_VCENTER | PMST_SINGLE);
        for (i = 0; i < PMST_CUSTOM_ITEMS; i++) {
            PmstRect b = pmst_custom_cell(q, i), t = b;
            int selected = c->sel[q] == i, hovered = v != NULL && pmst_contains(b, v->mx, v->my);
            int pressed = v != NULL && v->pressed_option == 3 * q + i, focused = v != NULL && v->focused &&
                                                                              c->focus == q && selected;
            rect(px, b, pressed ? PMST_STONE : selected ? PMST_SELECTED : hovered ? PMST_HOVER : PMST_STONE,
                 focused ? PMST_GOLD : selected ? PMST_SELECTED : PMST_HOVER);
            if (pressed) {
                t.l++;
                t.t++;
            }
            text(px, PMST_FONT_SMALL, t, k_custom_item[q][i], PMST_IVORY, PMST_CENTER | PMST_VCENTER | PMST_SINGLE);
        }
    }
    button(px, PMST_BTN_BACK, "Go Back", 1, v);
    button(px, PMST_BTN_OK, "OK", 1, v);
}

static void put_ascii(uint32_t *cp, size_t *n, size_t cap, const char *s)
{
    while (*s != '\0' && *n < cap) {
        cp[(*n)++] = (uint8_t)*s++;
    }
}

static void put_cps(uint32_t *cp, size_t *n, size_t cap, const uint32_t *s, size_t k)
{
    size_t i;
    for (i = 0; i < k && *n < cap; i++) {
        cp[(*n)++] = s[i];
    }
}

static void put_int(uint32_t *cp, size_t *n, size_t cap, long v)
{
    char b[24];
    int k = 0;
    unsigned long u = v < 0 ? (unsigned long)(-v) : (unsigned long)v;
    do {
        b[k++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u != 0u && k < 23);
    if (v < 0 && *n < cap) {
        cp[(*n)++] = '-';
    }
    while (k > 0 && *n < cap) {
        cp[(*n)++] = (uint8_t)b[--k];
    }
}

void pmst_draw_fame(uint32_t *px, const PmstFameEntry *e, int n)
{
    static const char *const level[5] = {"Chieftain", "Warlord", "Prince", "King", "Emperor"};
    PmstRect h = {375, 160, 905, 210};
    int k, shown = 0;
    background(px, pmst_art.img[pmst_art.img[PMST_IMG_UI_FAME].px != NULL ? PMST_IMG_UI_FAME : PMST_IMG_BRIEFING].px,
               40u);
    text(px, pmst_art.heading_font, h, "Hall of Fame", PMST_IVORY, PMST_CENTER | PMST_SINGLE);
    for (k = 0; k < n && k < PMST_FAME_ENTRIES; k++) {
        uint32_t cp[160];
        size_t m = 0;
        PmstRect a, b;
        if (e[k].nleader == 0u) {
            continue;
        }
        a.l = b.l = 375;
        a.r = b.r = 905;
        a.t = 226 + shown * 78;
        a.b = a.t + 30;
        b.t = a.b;
        b.b = b.t + 28;
        put_cps(cp, &m, 160, e[k].leader, e[k].nleader);
        if (e[k].nciv != 0u) {
            put_ascii(cp, &m, 160, " of the ");
            put_cps(cp, &m, 160, e[k].civ, e[k].nciv);
        }
        pmst_text_draw(px, k_canvas, &pmst_art.font[PMST_FONT_BODY], a, cp, m, PMST_IVORY,
                       PMST_CENTER | PMST_VCENTER | PMST_SINGLE);
        m = 0;
        put_ascii(cp, &m, 160, "Score ");
        put_int(cp, &m, 160, e[k].score);
        if (e[k].difficulty >= 0 && e[k].difficulty < 5) {
            put_ascii(cp, &m, 160, ", ");
            put_ascii(cp, &m, 160, level[e[k].difficulty]);
        }
        put_ascii(cp, &m, 160, ", ");
        put_int(cp, &m, 160, e[k].year < 0 ? -(long)e[k].year : (long)e[k].year);
        put_ascii(cp, &m, 160, e[k].year < 0 ? " BC" : " AD");
        pmst_text_draw(px, k_canvas, &pmst_art.font[PMST_FONT_SMALL], b, cp, m, PMST_GOLD,
                       PMST_CENTER | PMST_VCENTER | PMST_SINGLE);
        shown++;
    }
    if (shown == 0) {
        PmstRect r = {375, 400, 905, 440};
        text(px, PMST_FONT_BODY, r, "The Hall of Fame is empty.", PMST_IVORY, PMST_CENTER | PMST_VCENTER | PMST_SINGLE);
    }
}

void pmst_draw_slots(uint32_t *px, const PmstSlots *s, int focused)
{
    PmstRect sp = {PMST_SETUP_PANEL_L, PMST_SETUP_PANEL_T, PMST_SETUP_PANEL_R, PMST_SETUP_PANEL_B};
    PmstControls v;
    int i, can_ok = s->sel >= 0 && s->sel < PMST_SLOTS && (s->file[s->sel][0] != '\0' || (s->save && s->free_name[0]));
    memset(&v, 0, sizeof v);
    v.mx = focused ? s->mx : -1;
    v.my = focused ? s->my : -1;
    v.armed_button = s->armed_button;
    v.inside = s->inside;
    background(px, pmst_art.img[PMST_IMG_MENU].px, 40u);
    branch_art(px, PMST_IMG_UI_SLOTS);
    selection_panel(px, sp);
    branch_heading(px, s->save ? "Save Game..." : "Load a Saved Game...");
    for (i = 0; i < PMST_SLOTS; i++) {
        PmstRect b = pmst_slot_rect(i), t = b;
        int selected = i == s->sel, hovered = pmst_contains(b, v.mx, v.my);
        int pressed = s->armed_row == i && pmst_contains(b, s->mx, s->my);
        if (selected || hovered || pressed || (focused && selected)) {
            rect(px, b, pressed ? PMST_STONE : selected ? PMST_SELECTED : PMST_HOVER,
                 focused && selected ? PMST_GOLD : selected ? PMST_SELECTED : PMST_HOVER);
        }
        t.l += PMST_ROW_TEXT_L;
        t.r -= PMST_ROW_TEXT_R;
        if (pressed) {
            t.l++;
            t.t++;
        }
        if (s->file[i][0] == '\0') {
            text(px, PMST_FONT_SMALL, t, "(Empty)", PMST_DISABLED,
                 PMST_LEFT | PMST_VCENTER | PMST_SINGLE);
            continue;
        }
        if (s->nyear[i] != 0u) {
            PmstRect yr = t;
            int32_t yw = pmst_text_width(&pmst_art.font[PMST_FONT_SMALL], s->year[i], s->nyear[i]);
            pmst_text_draw(px, k_canvas, &pmst_art.font[PMST_FONT_SMALL], yr, s->year[i], s->nyear[i], PMST_IVORY,
                           PMST_RIGHT | PMST_VCENTER | PMST_SINGLE);
            t.r -= yw + 12;
        }
        pmst_text_draw(px, t, &pmst_art.font[PMST_FONT_SMALL], t, s->text[i], s->ntext[i], PMST_IVORY,
                       PMST_LEFT | PMST_VCENTER | PMST_SINGLE);
    }
    button(px, PMST_BTN_BACK, "Go Back", 1, &v);
    button(px, PMST_BTN_OK, "OK", can_ok, &v);
}
